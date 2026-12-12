#include "envmap.hpp"

namespace grassland3d {

namespace {
constexpr float GROUND_REACH = 1500.0f;  // the terrain is marched this far, flat ground beyond
constexpr float MARCH_STEP = 4.0f;        // near; farther the step grows with the texel's footprint
constexpr float MARCH_GROWTH = 0.02f;     // step per meter of distance (about half the texel's footprint)
constexpr colorf GRASS = {0.30f, 0.62f, 0.16f, 1};  // as terrain.cpp
constexpr colorf DEEP = {0.05f, 0.20f, 0.28f, 1};   // the water's own color, as water.cpp
constexpr colorf CROWN = {0.40f, 0.64f, 0.28f, 1};  // between the crowns' dark and light greens
constexpr colorf ROCK = {0.93f, 0.91f, 0.87f, 1};   // as flora.cpp
constexpr colorf CLOUD = {0.97f, 0.97f, 1.0f, 1};

// The water's share of mirrored sky at an elevation below the horizon, as
// water.cpp
float reflectance(float el) {
  const float c = 1.0f - std::sin(el);
  return 0.18f + 0.82f * c * c * c;
}

// The area of the overlap of two discs of radii r1 and r2 whose centers are
// d apart
float discOverlap(float r1, float r2, float d) {
  if (d >= r1 + r2) return 0;
  const float rmin = std::fmin(r1, r2);
  if (d <= std::fabs(r1 - r2)) return PI * rmin * rmin;
  const float a1 = std::acos(clampf((d * d + r1 * r1 - r2 * r2) / (2 * d * r1), -1, 1));
  const float a2 = std::acos(clampf((d * d + r2 * r2 - r1 * r1) / (2 * d * r2), -1, 1));
  const float k = (-d + r1 + r2) * (d + r1 - r2) * (d - r1 + r2) * (d + r1 + r2);
  return r1 * r1 * a1 + r2 * r2 * a2 - 0.5f * std::sqrt(std::fmax(k, 0.0f));
}
}  // namespace

struct EnvMap::Object {
  vec3f center;
  vec3f radii;   // half extents along its axes
  float yaw;     // rotation about Y of the axes
  float dist;    // from the eye to the center
  vec3f toward;  // unit vector from the eye to the center
  float angular; // the angular radius of its mean radius, radians
  float cosNear; // cos(angular + the widest texel cone): a ray outside misses it
  colorf color;
  float cover;   // cloud shadow over it
};

bool EnvMap::init(Pool &pool) {
  tex_ = pool.array<uint16_t>((size_t)N * N);
  if (!tex_) return false;
  for (int i = 0; i < N * N; i++) tex_[i] = g2::packRgb565Swapped(0.6f, 0.75f, 0.95f);
  texture_ = {g3::PixelFormat::RGB565_SWAPPED, N, N, N * 2, tex_};
  return true;
}

vec2f EnvMap::uvOf(const vec3f &d) {
  const float m = 2.0f * std::sqrt(d.x * d.x + d.z * d.z + (1.0f - d.y) * (1.0f - d.y));
  if (m < 1e-5f) return {0.5f, 1.0f};  // the zenith: anywhere on the rim
  return {0.5f + d.x / m, 0.5f + d.z / m};
}

vec3f EnvMap::dirOf(float u, float v) {
  const float px = u - 0.5f, pz = v - 0.5f;
  const float r = std::sqrt(px * px + pz * pz);
  if (r >= 0.5f) return {0, 1, 0};
  if (r < 1e-6f) return {0, -1, 0};
  // r = sin(theta / 2) / 2 for the angle theta from straight down
  const float theta = 2.0f * std::asin(2.0f * r);
  const float s = std::sin(theta);
  return {s * px / r, -std::cos(theta), s * pz / r};
}

void EnvMap::render(const Frame &f, const World &world, const Sky &sky, const vec3f &eye) {
  // The highest ground within reach: a ray is above it until it comes down
  // to that height, so the march starts there
  groundMax_ = -1e9f;
  for (float z = -GROUND_REACH; z <= GROUND_REACH; z += 20.0f) {
    for (float x = -GROUND_REACH; x <= GROUND_REACH; x += 20.0f) {
      groundMax_ = std::fmax(groundMax_, World::heightAt(x, z));
    }
  }
  groundMax_ += 1.5f;  // the finest bumps between the samples

  // The widest cone of a texel: at the rim (the geometric mean of the
  // extents in u and v, see below)
  float coneMax = 0;
  for (int i = 0; i < N; i++) {
    const float u = (i + 0.5f) / N;
    for (int j = 0; j < N; j += N - 1) {
      const float v = (j + 0.5f) / N;
      const vec3f d = dirOf(u, v), du = dirOf(u + 1.0f / N, v), dv = dirOf(u, v + 1.0f / N);
      const float au = std::acos(clampf(g3::dot(d, du), -1, 1));
      const float av = std::acos(clampf(g3::dot(d, dv), -1, 1));
      coneMax = std::fmax(coneMax, 0.5f * std::sqrt(au * av));
    }
  }

  // The objects: the crowns of the trees (the trunks are too thin to show
  // from 200 m up) and the rocks, in the shade of the clouds over them
  static Object objs[OBJECTS_MAX];
  int objCount = 0;
  auto add = [&](const vec3f &c, const vec3f &radii, float yaw, const colorf &color, float cover) {
    Object &o = objs[objCount++];
    o.center = c;
    o.radii = radii;
    o.yaw = yaw;
    const vec3f to = c - eye;
    o.dist = g3::length(to);
    o.toward = to * (1.0f / o.dist);
    const float rMean = std::cbrt(radii.x * radii.y * radii.z);
    o.angular = std::asin(clampf(rMean / o.dist, 0, 1));
    o.cosNear = std::cos(o.angular + coneMax);
    o.color = color;
    o.cover = cover;
  };
  for (int i = 0; i < world.treeCount(); i++) {
    const Tree &t = world.tree(i);
    // flora.cpp: the crown is an ellipsoid of radii (2.7, 2.3, 2.7) around a
    // point 4.5 to 4.9 m up on a tree of scale 1; a shrub's crown is
    // centered on the ground
    const float up = t.shrub ? 0.0f : 4.7f * t.scale;
    add({t.pos.x, t.pos.y + up, t.pos.z}, vec3f{2.7f, 2.3f, 2.7f} * t.scale, 0.0f, CROWN,
        World::cloudShadow(t.pos.x, t.pos.z, f.windPhase));
  }
  for (int i = 0; i < world.rockCount(); i++) {
    const Rock &k = world.rock(i);
    add(k.pos, k.size, k.yaw, ROCK, World::cloudShadow(k.pos.x, k.pos.z, f.windPhase));
  }

  for (int j = 0; j < N; j++) {
    for (int i = 0; i < N; i++) {
      const float u = (i + 0.5f) / N, v = (j + 0.5f) / N;
      const vec3f d = dirOf(u, v);
      // The texel's cone: half its angular extent (the geometric mean of
      // the two directions; beyond the rim the sky alone)
      const vec3f du = dirOf(u + 1.0f / N, v), dv = dirOf(u, v + 1.0f / N);
      const float au = std::acos(clampf(g3::dot(d, du), -1, 1));
      const float av = std::acos(clampf(g3::dot(d, dv), -1, 1));
      const float coneHalf = 0.5f * std::sqrt(std::fmax(au * av, 1e-8f));
      const colorf c = trace(f, sky, eye, d, coneHalf, objs, objCount);
      tex_[j * N + i] = g2::packRgb565Swapped(clampf(c.r, 0, 1), clampf(c.g, 0, 1), clampf(c.b, 0, 1));
    }
  }
}

colorf EnvMap::trace(const Frame &f, const Sky &sky, const vec3f &eye, const vec3f &d,
                     float coneHalf, const Object *objs, int objCount) const {
  colorf c;
  float tHit = 1e30f;  // where the ray meets the ground or the water
  if (d.y >= 0) {
    // The sky: the gradient, warmer and brighter towards the sun, the sun
    // as a soft disc, the clouds over it all
    const float el = std::asin(clampf(d.y, 0, 1));
    const float toSun = std::fmax(0.0f, g3::dot(d, f.sunDir));
    const float glow = std::pow(toSun, 6.0f) * 0.25f + std::pow(toSun, 24.0f) * 0.35f;
    c = lerpc(Sky::rowColor(el), {1.0f, 0.95f, 0.85f, 1}, glow);
    const float ang = std::acos(clampf(toSun, -1, 1));
    const float disc = smoothstep(0.030f, 0.012f, ang);  // 1.7 to 0.7 degrees
    const float halo = 0.6f * std::pow(toSun, 200.0f);
    c = lerpc(c, {1.0f, 1.0f, 0.96f, 1}, clampf(disc + halo, 0, 1));
    c = lerpc(c, CLOUD, sky.cover(d) * 0.92f);
  } else {
    // The ground: the ray marched from where it comes down to the highest
    // ground, in steps, then the crossing narrowed by bisection; past the
    // reach the ground is flat, by then all haze anyway
    const float t0 = std::fmax(0.0f, (eye.y - groundMax_) / -d.y);
    float t = t0, tPrev = t0;
    bool hit = false;
    for (; t < GROUND_REACH; tPrev = t, t += std::fmax(MARCH_STEP, t * MARCH_GROWTH)) {
      const vec3f p = eye + d * t;
      if (World::heightAt(p.x, p.z) >= p.y) {
        hit = true;
        break;
      }
    }
    if (hit) {
      float lo = tPrev, hi = t;
      for (int k = 0; k < 7; k++) {
        const float mid = 0.5f * (lo + hi);
        const vec3f p = eye + d * mid;
        if (World::heightAt(p.x, p.z) >= p.y) hi = mid; else lo = mid;
      }
      tHit = 0.5f * (lo + hi);
    } else {
      tHit = (eye.y - groundMax_ * 0.5f) / -d.y;
    }
    const vec3f p = eye + d * tHit;
    // Water first? The ray crosses the water level before the ground where
    // the ground there lies under it
    const float tWater = (f.waterLevel - eye.y) / d.y;
    if (tWater > 0 && tWater < tHit) {
      const vec3f w = eye + d * tWater;
      if (World::heightAt(w.x, w.z) < f.waterLevel) {
        const float el = std::asin(clampf(-d.y, 0, 1));  // the elevation the surface mirrors
        const colorf mirrored = lerpc(DEEP, Sky::rowColor(el), reflectance(el));
        return lerpc(mirrored, f.hazeColor, f.haze(tWater));
      }
    }
    const vec3f n = hit ? World::normalAt(p.x, p.z) : vec3f{0, 1, 0};
    const float var = 0.9f + 0.2f * valueNoise(p.x / 40.0f, p.z / 40.0f, 51);
    const float fl = World::flowerDensity(p.x, p.z) * 0.35f;
    const colorf base = {GRASS.r * var + fl * 0.5f, GRASS.g * var + fl * 0.15f, GRASS.b * var, 1};
    c = f.shade(base, n, tHit, World::cloudShadow(p.x, p.z, f.windPhase));
  }

  // The objects (all under the horizon from up here): each covers a share
  // of the texel's cone, the nearest painted last; one hidden behind a hill
  // (the ground met before it) is left out
  if (d.y >= 0.0f) return c;
  for (int pass = 0; pass < 2; pass++) {
    // Far ones first, so that a near one paints over them: two passes split
    // at the middle of the range in a cheap stand-in for a sort
    for (int i = 0; i < objCount; i++) {
      const Object &o = objs[i];
      if ((pass == 0) != (o.dist > 400.0f)) continue;
      const float dt = g3::dot(d, o.toward);
      if (dt <= o.cosNear) continue;
      if (dt <= std::cos(coneHalf + o.angular)) continue;
      if (o.dist - o.radii.y > tHit) continue;  // behind the ground
      const float beta = std::acos(clampf(dt, -1, 1));
      const float cover = discOverlap(coneHalf, o.angular, beta) / (PI * coneHalf * coneHalf);
      if (cover <= 0.002f) continue;
      // Lit as an ellipsoid at the point under the ray: the surface point
      // nearest the ray on the near side, in the object's frame (the ray
      // offset at the center's depth, the near side at the height of the
      // sphere there), and the ellipsoid's normal at it
      const float cy = std::cos(o.yaw), sy = std::sin(o.yaw);
      const vec3f off = (d - o.toward) * o.dist;
      const float rMean = std::cbrt(o.radii.x * o.radii.y * o.radii.z);
      const float rho = clampf(g3::length(off) / rMean, 0, 1);
      const vec3f q = off - d * (rMean * std::sqrt(1.0f - rho * rho));
      const vec3f ql = {q.x * cy - q.z * sy, q.y, q.x * sy + q.z * cy};
      const vec3f nl = g3::normalize({ql.x / (o.radii.x * o.radii.x), ql.y / (o.radii.y * o.radii.y),
                                      ql.z / (o.radii.z * o.radii.z)});
      const vec3f n = {nl.x * cy + nl.z * sy, nl.y, -nl.x * sy + nl.z * cy};
      const colorf lit = f.shade(o.color, n, o.dist, o.cover);
      c = lerpc(c, lit, clampf(cover, 0, 1));
    }
  }
  return c;
}

}  // namespace grassland3d
