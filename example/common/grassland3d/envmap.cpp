#include "envmap.hpp"

#include <algorithm>

#include "grass.hpp"

namespace grassland3d {

namespace {
constexpr float GROUND_REACH = 1500.0f;  // the terrain is marched this far, flat ground beyond
constexpr float MARCH_SLOPE = 0.35f;     // of the ground, hardly ever exceeded: how far a step may go
constexpr float MARCH_GROWTH = 0.01f;    // the least step per meter of distance
// The projection has equal areas: each texel is a cone of 16 / N^2 sr
constexpr float CONE_HALF = 2.0f / EnvMap::N;
constexpr int TILE = 16;                 // the objects are looked up by tiles of this many texels
constexpr colorf DEEP = {0.05f, 0.20f, 0.28f, 1};   // the water's own color, as water.cpp
constexpr colorf CROWN = {0.40f, 0.64f, 0.28f, 1};  // between the crowns' dark and light greens
constexpr colorf ROCK = {0.52f, 0.49f, 0.43f, 1};   // the stone of flora.cpp, on average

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
  float cosNear; // cos(angular + CONE_HALF): a ray outside misses it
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

void EnvMap::render(const Frame &f, const World &world, const Sky &sky, const vec3f &eye,
                    void (*progress)(float)) {
  // The highest ground within reach: a ray is above it until it comes down
  // to that height, so the march starts there
  groundMax_ = -1e9f;
  for (float z = -GROUND_REACH; z <= GROUND_REACH; z += 20.0f) {
    for (float x = -GROUND_REACH; x <= GROUND_REACH; x += 20.0f) {
      groundMax_ = std::fmax(groundMax_, World::heightAt(x, z));
    }
  }
  groundMax_ += 1.5f;  // the finest bumps between the samples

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
    o.cosNear = std::cos(o.angular + CONE_HALF);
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

  // Far ones first, so that a near one paints over them
  std::sort(objs, objs + objCount, [](const Object &a, const Object &b) { return a.dist > b.dist; });

  static const Object *tile[OBJECTS_MAX];
  float ground = 0;
  for (int tj = 0; tj < N; tj += TILE) {
    if (progress) progress((float)tj / N);
    for (int ti = 0; ti < N; ti += TILE) {
      // The objects that reach into the tile, all of them under the horizon
      const vec3f mid = g3::envMapDir((ti + TILE * 0.5f) / N, (tj + TILE * 0.5f) / N);
      float reach = 1.0f, low = mid.y;
      for (int k = 0; k < 4; k++) {
        const vec3f d = g3::envMapDir((float)(ti + (k & 1) * TILE) / N, (float)(tj + (k >> 1) * TILE) / N);
        reach = std::fmin(reach, g3::dot(d, mid));
        low = std::fmin(low, d.y);
      }
      int count = 0;
      if (low < 0) {
        const float angle = 1.1f * std::acos(clampf(reach, -1, 1)) + CONE_HALF;
        for (int k = 0; k < objCount; k++) {
          if (g3::dot(mid, objs[k].toward) > std::cos(angle + objs[k].angular)) tile[count++] = &objs[k];
        }
      }
      for (int j = tj; j < tj + TILE; j++) {
        for (int i = ti; i < ti + TILE; i++) {
          const vec3f d = g3::envMapDir((i + 0.5f) / N, (j + 0.5f) / N);
          const colorf c = trace(f, sky, eye, d, tile, count, ground);
          tex_[j * N + i] = g2::packRgb565Swapped(clampf(c.r, 0, 1), clampf(c.g, 0, 1), clampf(c.b, 0, 1));
        }
      }
    }
  }
  if (progress) progress(1.0f);
}

colorf EnvMap::trace(const Frame &f, const Sky &sky, const vec3f &eye, const vec3f &d,
                     const Object *const *objs, int objCount, float &ground) const {
  colorf c;
  float tHit = 1e30f;  // where the ray meets the ground or the water
  if (d.y >= 0) {
    // The sky: the gradient, warmer and brighter towards the sun, the sun
    // as a soft disc, the clouds over it all
    const float el = std::asin(clampf(d.y, 0, 1));
    const float toSun = std::fmax(0.0f, g3::dot(d, f.sunDir));
    const float p2 = toSun * toSun, p6 = p2 * p2 * p2;
    const float glow = p6 * 0.25f + p6 * p6 * p6 * p6 * 0.35f;
    c = lerp(Sky::rowColor(el), {1.0f, 0.95f, 0.85f, 1}, glow);
    if (toSun > 0.97f) {
      const float ang = std::acos(clampf(toSun, -1, 1));
      const float disc = smoothstep(0.030f, 0.012f, ang);  // 1.7 to 0.7 degrees
      const float halo = 0.6f * std::pow(toSun, 200.0f);
      c = lerp(c, {1.0f, 1.0f, 0.96f, 1}, clampf(disc + halo, 0, 1));
    }
    // The clouds, averaged over the texel: at the angle a from straight down
    // it is narrower than a square one by cos(a / 2) and as much taller
    const float ca = std::sqrt(std::fmax(1e-4f, 0.5f * (1.0f - d.y)));  // cos(a / 2)
    c = sky.cloudsOver(c, d, {CONE_HALF * ca, CONE_HALF / ca}, f.sunDir);
  } else {
    // The ground. Past the reach it is flat, by then all haze anyway
    const float flat = std::sqrt(std::fmax(0.0f, 1.0f - d.y * d.y));
    float t = 0, h = 0;  // where the ray meets it, and its height there
    bool hit = false;
    if (-d.y > MARCH_SLOPE * flat) {
      // Steeper than any slope: there is but one place, found from the
      // height where the ray before came down
      t = (eye.y - ground) / -d.y;
      float rate = -d.y, tPrev = 0, overPrev = 0;
      for (int k = 0; k < 8; k++) {
        const vec3f p = eye + d * t;
        h = World::heightAt(p.x, p.z);
        const float over = p.y - h;
        if (std::fabs(over) < 0.0005f * t) break;
        if (k > 0 && t != tPrev) rate = clampf((overPrev - over) / (t - tPrev), -0.3f * d.y, -3.0f * d.y);
        tPrev = t, overPrev = over;
        t += over / rate;
      }
      hit = true;
    } else {
      // Marched from where it comes down to the highest ground, each step as
      // far as the height over the ground allows
      t = std::fmax(0.0f, (eye.y - groundMax_) / -d.y);
      float tPrev = t, overPrev = 0;
      while (!hit && t < GROUND_REACH) {
        vec3f p = eye + d * t;
        h = World::heightAt(p.x, p.z);
        const float over = p.y - h;
        hit = over < 0.0005f * t;
        if (over < 0) {  // between the last two
          t = lerp(tPrev, t, overPrev / (overPrev - over));
          p = eye + d * t;
          h = World::heightAt(p.x, p.z);
        }
        if (hit) break;
        tPrev = t, overPrev = over;
        t += std::fmax(over / (MARCH_SLOPE * flat - d.y), MARCH_GROWTH * t);
      }
      if (!hit) h = groundMax_ * 0.5f, t = (eye.y - h) / -d.y;
    }
    ground = h;
    tHit = t;
    const vec3f p = {eye.x + d.x * t, h, eye.z + d.z * t};
    // Water first?
    if (p.y < f.waterLevel) {
      const float tWater = (f.waterLevel - eye.y) / d.y;
      const float el = std::asin(clampf(-d.y, 0, 1));  // the elevation the surface mirrors
      const colorf mirrored = lerp(DEEP, Sky::rowColor(el), reflectance(el));
      return lerp(mirrored, f.hazeColor, f.haze(tWater));
    }
    vec3f n = {0, 1, 0};
    if (hit) {
      const float e = 0.004f * t;  // half a texel
      n = g3::normalize({h - World::heightAt(p.x + e, p.z), e, h - World::heightAt(p.x, p.z + e)});
    }
    const float var = 0.9f + 0.2f * valueNoise(p.x / 40.0f, p.z / 40.0f, 51);
    const float fl = World::flowerDensity(p.x, p.z) * 0.35f;
    const colorf g = Grass::averageColor(f, n, World::cloudShadow(p.x, p.z, f.windPhase),
                                         World::sandiness(p.x, p.z, p.y), Grass::patchAt(f, p));
    c = lerp({g.r * var + fl * 0.5f, g.g * var + fl * 0.15f, g.b * var, 1}, f.hazeColor, f.haze(tHit));
  }

  // The objects (all under the horizon from up here): each covers a share
  // of the texel's cone, the nearest painted last; one hidden behind a hill
  // (the ground met before it) is left out
  if (d.y >= 0.0f) return c;
  for (int i = 0; i < objCount; i++) {
    const Object &o = *objs[i];
    const float dt = g3::dot(d, o.toward);
    if (dt <= o.cosNear) continue;
    if (o.dist - o.radii.y > tHit) continue;  // behind the ground
    const float beta = std::acos(clampf(dt, -1, 1));
    const float cover = discOverlap(CONE_HALF, o.angular, beta) / (PI * CONE_HALF * CONE_HALF);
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
    c = lerp(c, lit, clampf(cover, 0, 1));
  }
  return c;
}

}  // namespace grassland3d
