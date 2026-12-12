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

float World::cloudShadow(float x, float z, float windPhase) {
  const float n = valueNoise(x / 180.0f - windPhase * 0.08f, z / 180.0f + 1000.0f, 5);
  // 0 = no shadow, which is most of the field (the near ground is then drawn
  // by the renderer's plain texture copy)
  return smoothstep(0.5f, 0.72f, n);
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
  // Trees: a jittered 48 m grid, kept where a noise mask says woods, never
  // in the water
  treeCount_ = 0;
  const float cell = 48.0f;
  const int n = (int)(WORLD_HALF * 2 / cell);
  for (int iz = 0; iz < n && treeCount_ < TREE_MAX; iz++) {
    for (int ix = 0; ix < n && treeCount_ < TREE_MAX; ix++) {
      const float px = -WORLD_HALF + (ix + 0.15f + 0.7f * hash2(ix, iz, 1)) * cell;
      const float pz = -WORLD_HALF + (iz + 0.15f + 0.7f * hash2(ix, iz, 2)) * cell;
      if (hash2(ix, iz, 3) > 0.62f) continue;
      const float h = heightAt(px, pz);
      if (h < waterLevel_ + 1.0f) continue;
      Tree &t = trees_[treeCount_++];
      t.pos = {px, h - 0.1f, pz};
      t.scale = 0.7f + 0.8f * hash2(ix, iz, 4);
      t.kind = hash2(ix, iz, 5) < 0.5f ? 0 : 1;
    }
  }
  // Rocks: a 20 m grid, grouped by a mask into karst fields
  rockCount_ = 0;
  const float rcell = 20.0f;
  const int rn = (int)(WORLD_HALF * 2 / rcell);
  for (int iz = 0; iz < rn && rockCount_ < ROCK_MAX; iz++) {
    for (int ix = 0; ix < rn && rockCount_ < ROCK_MAX; ix++) {
      const float px = -WORLD_HALF + (ix + 0.1f + 0.8f * hash2(ix, iz, 11)) * rcell;
      const float pz = -WORLD_HALF + (iz + 0.1f + 0.8f * hash2(ix, iz, 12)) * rcell;
      const float field = valueNoise(px / 90.0f + 7.0f, pz / 90.0f, 13);
      if (field < 0.56f || hash2(ix, iz, 14) > 0.75f) continue;
      Rock &r = rocks_[rockCount_++];
      const float s = 0.5f + 2.2f * hash2(ix, iz, 15) * hash2(ix, iz, 16);
      r.size = {s * (0.8f + 0.5f * hash2(ix, iz, 17)), s * (0.6f + 0.6f * hash2(ix, iz, 18)),
                s * (0.8f + 0.5f * hash2(ix, iz, 19))};
      r.pos = {px, heightAt(px, pz) - r.size.y * 0.35f, pz};
      r.yaw = hash2(ix, iz, 20) * 2 * PI;
      r.variant = (uint8_t)(hash2u(ix, iz, 21) % ROCK_VARIANTS);
    }
  }
}

}  // namespace grassland3d
