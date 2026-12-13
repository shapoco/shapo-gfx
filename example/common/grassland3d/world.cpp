#include "world.hpp"

namespace grassland3d {

float World::waterLevel_ = -1e9f;

float World::heightAt(float x, float z) {
  return 14.0f * fbm(x / 210.0f, z / 210.0f, 2, 11) +
         4.4f * fbm(x / 62.0f + 3.1f, z / 62.0f, 2, 23) +
         0.7f * fbm(x / 14.0f, z / 14.0f + 7.7f, 2, 37);
}

vec3f World::normalAt(float x, float z) {
  const float e = 0.8f;
  const float hx = heightAt(x + e, z) - heightAt(x - e, z);
  const float hz = heightAt(x, z + e) - heightAt(x, z - e);
  return g3::normalize({-hx / (2 * e), 1.0f, -hz / (2 * e)});
}

float World::flowerNoise(float x, float z) {
  return valueNoise(x / 26.0f + 100.0f, z / 26.0f + 50.0f, 71);
}

float World::flowerDensity(float x, float z) { return smoothstep(0.58f, 0.8f, flowerNoise(x, z)); }

float World::sandiness(float x, float z, float h) {
  const float up = h - waterLevel_;
  if (up >= SAND_END * 1.4f) return 0.0f;
  if (up <= 0.0f) return 1.0f;
  const float k = 0.65f + 0.7f * valueNoise(x / 7.0f, z / 7.0f, 81);
  const float s = SAND_ALL * smoothstep(SAND_END * k, SAND_FULL * k, up);
  return s + (1.0f - SAND_ALL) * smoothstep(SAND_WET_END, 0.0f, up);
}

colorf World::sandy(const colorf &grass, float s) {
  return s <= SAND_ALL ? lerp(grass, SAND_DRY, s / SAND_ALL)
                       : lerp(SAND_DRY, SAND_WET, (s - SAND_ALL) / (1.0f - SAND_ALL));
}

float World::cloudShadow(float x, float z, float windPhase) {
  const float n = valueNoise(x / 180.0f - windPhase * 0.08f, z / 180.0f + 1000.0f, 5);
  // 0 = no shadow, which is most of the field (the near ground is then drawn
  // by the renderer's plain texture copy)
  return smoothstep(SHADOW_BEGIN, SHADOW_FULL, n);
}

// How much of the ground around a point lies higher than it: 0 on a hilltop,
// 1 in a hollow, about 0.5 on a slope. Each of 16 samples on two rings, 60
// and 120 m out, counts fully when it is 2 m or more above the point and
// not at all 2 m below it
float World::lowness(float x, float z, float h) {
  float sum = 0;
  for (int i = 0; i < 8; i++) {
    const float a = i * (PI / 4);
    const float h1 = heightAt(x + 60.0f * std::cos(a), z + 60.0f * std::sin(a));
    const float h2 = heightAt(x + 120.0f * std::cos(a + PI / 8), z + 120.0f * std::sin(a + PI / 8));
    sum += clampf(0.5f + (h1 - h) * 0.25f, 0, 1);
    sum += clampf(0.5f + (h2 - h) * 0.25f, 0, 1);
  }
  return sum / 16.0f;
}

bool World::insideObject(const vec3f &p, float margin) const {
  // Inside an ellipsoid of the radii grown by the margin?
  auto inEllipsoid = [&](const vec3f &d, const vec3f &radii) {
    const float x = d.x / (radii.x + margin), y = d.y / (radii.y + margin), z = d.z / (radii.z + margin);
    return x * x + y * y + z * z < 1.0f;
  };
  for (int i = 0; i < treeCount_; i++) {
    const Tree &t = trees_[i];
    const vec3f d = p - t.pos;
    if (std::fabs(d.x) > 4.0f * t.scale || std::fabs(d.z) > 4.0f * t.scale) continue;
    // The crown: the ellipsoid Flora builds (see Flora::buildTree), on the
    // ground for a shrub, 4.7 m up (at scale 1) for a tree over its trunk;
    // its lumps and loose triangles reach some 15% past the radii
    const vec3f radii = vec3f{2.7f, 2.3f, 2.7f} * (1.15f * t.scale);
    const float crownY = t.shrub ? 0.0f : 4.7f * t.scale;
    if (inEllipsoid(d - vec3f{0, crownY, 0}, radii)) return true;
    if (!t.shrub) {
      const float r = 0.4f * t.scale + margin;
      if (d.y > -1.0f && d.y < crownY && d.x * d.x + d.z * d.z < r * r) return true;
    }
  }
  for (int i = 0; i < rockCount_; i++) {
    const Rock &k = rocks_[i];
    const vec3f d = p - k.pos;
    const float big = std::fmax(k.size.x, std::fmax(k.size.y, k.size.z)) * 1.5f + margin;
    if (std::fabs(d.x) > big || std::fabs(d.z) > big || std::fabs(d.y) > big) continue;
    // Into the rock's frame (it is drawn rotated by yaw about y); the mesh
    // bulges up to 1.5 times the unit sphere
    const float c = std::cos(k.yaw), sn = std::sin(k.yaw);
    const vec3f local = {d.x * c - d.z * sn, d.y, d.x * sn + d.z * c};
    if (inEllipsoid(local, k.size * 1.5f)) return true;
  }
  return false;
}

bool World::lineClear(const vec3f &a, const vec3f &b, float step) {
  const vec3f d = b - a;
  const float len = g3::length(d);
  if (len < 1e-3f) return true;
  const int n = (int)(len / step) + 1;
  for (int i = 1; i < n; i++) {
    const float t = (float)i / (float)n;
    const vec3f p = a + d * t;
    if (heightAt(p.x, p.z) > p.y) return false;
  }
  return true;
}

void World::init() {
  // The water level, from the range of heights over the fields the camera
  // roams (sampled every 6 m)
  {
    float lo = 1e9f, hi = -1e9f;
    const float reach = WORLD_HALF;
    for (float z = -reach; z <= reach; z += 6.0f) {
      for (float x = -reach; x <= reach; x += 6.0f) {
        const float h = heightAt(x, z);
        lo = std::fmin(lo, h);
        hi = std::fmax(hi, h);
      }
    }
    waterLevel_ = lo + 0.2f * (hi - lo);
  }
  // Trees: a jittered 32 m grid, kept with a chance that favors the low
  // ground (hollows, valleys, the lake shores) and leaves the heights
  // nearly bare: a logistic curve of the share of higher ground around the
  // spot, 1 in 10 at 0.36, even on a slope, 9 in 10 at 0.64. Never in the
  // water; half of them shrubs.
  treeCount_ = 0;
  const float cell = 32.0f;
  const int n = (int)(WORLD_HALF * 2 / cell);
  for (int iz = 0; iz < n && treeCount_ < TREE_MAX; iz++) {
    for (int ix = 0; ix < n && treeCount_ < TREE_MAX; ix++) {
      const float px = -WORLD_HALF + (ix + 0.15f + 0.7f * hash01(ix, iz, 1)) * cell;
      const float pz = -WORLD_HALF + (iz + 0.15f + 0.7f * hash01(ix, iz, 2)) * cell;
      const float h = heightAt(px, pz);
      if (h < waterLevel_ + 1.0f) continue;
      const float low = lowness(px, pz, h);
      const float chance = 1.0f / (1.0f + std::exp(-16.0f * (low - 0.5f)));
      if (hash01(ix, iz, 3) > chance) continue;
      Tree &t = trees_[treeCount_++];
      t.pos = {px, h - 0.1f, pz};
      t.scale = 0.55f + 1.1f * hash01(ix, iz, 4);  // 4 to 12 m trees, the largest three times the smallest
      t.kind = hash01(ix, iz, 5) < 0.5f ? 0 : 1;
      t.shrub = hash01(ix, iz, 6) < 0.5f;
    }
  }
  // Rocks: a 20 m grid, grouped by a mask into karst fields
  rockCount_ = 0;
  const float rcell = 20.0f;
  const int rn = (int)(WORLD_HALF * 2 / rcell);
  for (int iz = 0; iz < rn && rockCount_ < ROCK_MAX; iz++) {
    for (int ix = 0; ix < rn && rockCount_ < ROCK_MAX; ix++) {
      const float px = -WORLD_HALF + (ix + 0.1f + 0.8f * hash01(ix, iz, 11)) * rcell;
      const float pz = -WORLD_HALF + (iz + 0.1f + 0.8f * hash01(ix, iz, 12)) * rcell;
      const float field = valueNoise(px / 90.0f + 7.0f, pz / 90.0f, 13);
      if (field < 0.56f || hash01(ix, iz, 14) > 0.75f) continue;
      Rock &r = rocks_[rockCount_++];
      const float s = 0.5f + 2.2f * hash01(ix, iz, 15) * hash01(ix, iz, 16);
      r.size = {s * (0.8f + 0.5f * hash01(ix, iz, 17)), s * (0.6f + 0.6f * hash01(ix, iz, 18)),
                s * (0.8f + 0.5f * hash01(ix, iz, 19))};
      r.pos = {px, heightAt(px, pz) - r.size.y * 0.35f, pz};
      r.yaw = hash01(ix, iz, 20) * 2 * PI;
      r.variant = (uint8_t)(hash32(ix, iz, 21) % ROCK_VARIANTS);
    }
  }
}

}  // namespace grassland3d
