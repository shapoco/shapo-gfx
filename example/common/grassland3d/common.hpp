#ifndef GRASSLAND3D_COMMON_HPP
#define GRASSLAND3D_COMMON_HPP

// Shared pieces of the grassland3d scene: namespaces, the memory pool the
// scene carves its buffers from (the scene never calls malloc), hashing and
// value noise, the camera and the per-frame state every part reads.

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"

namespace grassland3d {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::colorf;
using g3::mat4f;
using g3::vec2f;
using g3::vec3f;

constexpr float PI = 3.14159265358979f;

inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
inline float smoothstep(float e0, float e1, float x) {
  const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline colorf lerpc(const colorf &a, const colorf &b, float t) {
  return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t),
          lerpf(a.a, b.a, t)};
}
inline g2::Color toColor(const colorf &c) {
  return g2::makeColor((int)(clampf(c.r, 0, 1) * 255.0f + 0.5f),
                       (int)(clampf(c.g, 0, 1) * 255.0f + 0.5f),
                       (int)(clampf(c.b, 0, 1) * 255.0f + 0.5f));
}

// ---------------------------------------------------------------------------
// Memory pool: a bump allocator over the block the platform hands to the scene

class Pool {
 public:
  void init(void *base, size_t bytes) {
    base_ = (uint8_t *)base;
    size_ = bytes;
    used_ = 0;
  }
  void *alloc(size_t bytes, size_t align = 8) {
    size_t p = (used_ + align - 1) & ~(align - 1);
    if (!base_ || p + bytes > size_) return nullptr;
    used_ = p + bytes;
    return base_ + p;
  }
  template <typename T>
  T *array(size_t count) {
    return (T *)alloc(sizeof(T) * count, alignof(T) > 8 ? alignof(T) : 8);
  }
  size_t used() const { return used_; }
  size_t size() const { return size_; }

 private:
  uint8_t *base_ = nullptr;
  size_t size_ = 0, used_ = 0;
};

// ---------------------------------------------------------------------------
// Hashing and noise (deterministic: the world is the same on every run)

inline uint32_t hashU(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}
inline uint32_t hash2u(int x, int y, uint32_t seed = 0) {
  return hashU((uint32_t)x * 374761393u + (uint32_t)y * 668265263u +
               seed * 2246822519u);
}
// 0..1
inline float hash2(int x, int y, uint32_t seed = 0) {
  return (float)(hash2u(x, y, seed) & 0xffffff) / 16777216.0f;
}
inline float hash1(uint32_t x) { return (float)(hashU(x) & 0xffffff) / 16777216.0f; }

// Value noise, 0..1, smoothly interpolated
inline float valueNoise(float x, float y, uint32_t seed = 0) {
  const float fx0 = std::floor(x), fy0 = std::floor(y);
  const int xi = (int)fx0, yi = (int)fy0;
  float fx = x - fx0, fy = y - fy0;
  fx = fx * fx * (3 - 2 * fx);
  fy = fy * fy * (3 - 2 * fy);
  const float n00 = hash2(xi, yi, seed), n10 = hash2(xi + 1, yi, seed);
  const float n01 = hash2(xi, yi + 1, seed), n11 = hash2(xi + 1, yi + 1, seed);
  const float n0 = n00 + (n10 - n00) * fx;
  const float n1 = n01 + (n11 - n01) * fx;
  return n0 + (n1 - n0) * fy;
}
// Fractal sum of `octaves` value noises, roughly -1..1
inline float fbm(float x, float y, int octaves, uint32_t seed = 0) {
  float sum = 0, amp = 0.5f, norm = 0;
  for (int i = 0; i < octaves; i++) {
    sum += (valueNoise(x, y, seed + (uint32_t)i * 7919u) * 2 - 1) * amp;
    norm += amp;
    x = x * 2.03f + 17.1f;
    y = y * 1.97f + 31.7f;
    amp *= 0.5f;
  }
  return sum / norm;
}

// The cells of a grid visited nearest first, by square rings around the
// origin: the k-th cell (0 <= k < ringCells(ring)) of the ring of cells at
// Chebyshev distance `ring`
inline int ringCells(int ring) { return ring == 0 ? 1 : 8 * ring; }
inline void ringCell(int ring, int k, int &dx, int &dz) {
  if (ring == 0) {
    dx = dz = 0;
    return;
  }
  const int side = 2 * ring;
  if (k < side) {
    dx = -ring + k, dz = -ring;
  } else if (k < 2 * side) {
    dx = ring, dz = -ring + (k - side);
  } else if (k < 3 * side) {
    dx = ring - (k - 2 * side), dz = ring;
  } else {
    dx = -ring, dz = ring - (k - 3 * side);
  }
}

// A small xorshift generator for the parts that want a stream of randoms
class Rng {
 public:
  explicit Rng(uint32_t seed = 1) : s_(seed ? seed : 1) {}
  uint32_t next() {
    s_ ^= s_ << 13;
    s_ ^= s_ >> 17;
    s_ ^= s_ << 5;
    return s_;
  }
  float uniform() { return (float)(next() & 0xffffff) / 16777216.0f; }
  float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
  int below(int n) { return (int)(next() % (uint32_t)n); }

 private:
  uint32_t s_;
};

// ---------------------------------------------------------------------------
// Camera

struct Camera {
  vec3f eye = {0, 1.6f, 0};
  float yaw = 0;    // radians, 0 looks down -Z, positive turns towards -X
  float pitch = 0;  // radians, positive looks up
  float fovY = 55.0f * PI / 180.0f;
  float aspect = 1.0f;
  float zNear = 0.1f, zFar = 2500.0f;

  // Derived by update()
  vec3f forward, right, up;
  mat4f view, proj, viewProj;

  void update() {
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    forward = {-sy * cp, sp, -cy * cp};
    right = {cy, 0, -sy};
    up = g3::cross(right, forward);
    view = mat4f::lookAt(eye, eye + forward, {0, 1, 0});
    proj = mat4f::perspective(fovY, aspect, zNear, zFar);
    viewProj = proj * view;
  }
  // Set the camera from an explicit basis (the cube map faces)
  void setBasis(const vec3f &e, const vec3f &fwd, const vec3f &upHint, float fov, float asp) {
    eye = e;
    fovY = fov;
    aspect = asp;
    forward = g3::normalize(fwd);
    right = g3::normalize(g3::cross(forward, upHint));
    up = g3::cross(right, forward);
    view = mat4f::lookAt(eye, eye + forward, upHint);
    proj = mat4f::perspective(fovY, aspect, zNear, zFar);
    viewProj = proj * view;
  }
  // Apply the camera to a renderer whose matrix is the identity
  void apply(g3::Graphics3D &r) const {
    r.setPerspectiveProjection(fovY, aspect, zNear, zFar);
    r.loadIdentity();
    r.transform(view);
  }
  // Screen position (pixels, origin top-left) of a world point; false when
  // the point is behind the camera. The result may lie outside the screen.
  bool project(const vec3f &p, int w, int h, float &sx, float &sy) const {
    float cw;
    const vec3f c = viewProj.transformPoint4(p, cw);
    if (cw <= 1e-4f) return false;
    sx = (c.x / cw * 0.5f + 0.5f) * (float)w;
    sy = (0.5f - c.y / cw * 0.5f) * (float)h;
    return true;
  }
  // Direction (unit) of a view-space reflection vector in world space
  vec3f viewToWorldDir(const vec3f &v) const {
    return right * v.x + up * v.y - forward * v.z;
  }
  // Horizontal angle (radians) between the forward direction and a point,
  // for coarse culling of things on the ground
  float horizontalAngle(const vec3f &p) const {
    const float dx = p.x - eye.x, dz = p.z - eye.z;
    const float fx = forward.x, fz = forward.z;
    const float len = std::sqrt(dx * dx + dz * dz) * std::sqrt(fx * fx + fz * fz);
    if (len < 1e-6f) return 0.0f;
    const float c = clampf((dx * fx + dz * fz) / len, -1.0f, 1.0f);
    return std::acos(c);
  }
  // Whether a point is within the horizontal angle whose cosine is cosLimit
  // of the forward direction (the acos-free form of horizontalAngle)
  bool inHorizontalFov(const vec3f &p, float cosLimit) const {
    const float dx = p.x - eye.x, dz = p.z - eye.z;
    const float fx = forward.x, fz = forward.z;
    const float d = dx * fx + dz * fz;
    const float len2 = (dx * dx + dz * dz) * (fx * fx + fz * fz);
    if (len2 < 1e-12f) return true;
    // d >= cosLimit * sqrt(len2), squared to spare the square root
    if (cosLimit >= 0) return d >= 0 && d * d >= cosLimit * cosLimit * len2;
    return d >= 0 || d * d <= cosLimit * cosLimit * len2;
  }
  float fovX() const { return 2.0f * std::atan(std::tan(fovY * 0.5f) * aspect); }
  // cos of (half the horizontal field of view + margin radians)
  float cosHalfFovX(float margin) const { return std::cos(fovX() * 0.5f + margin); }
};

// Ground height, as the terrain mesh renders it (the terrain keeps the
// heights of its rings, which is far cheaper than the noise behind them)
struct HeightField {
  virtual ~HeightField() = default;
  virtual float heightAt(float x, float z) const = 0;
};

// ---------------------------------------------------------------------------
// Per-frame state shared by every part of the scene

struct Frame {
  float t = 0, dt = 0;  // seconds since start, since the previous frame
  Camera cam;
  const HeightField *ground = nullptr;  // set by the demo; the terrain
  float groundAt(float x, float z) const { return ground->heightAt(x, z); }
  int width = 0, height = 0;
  float waterLevel = -1e9f;  // the lakes' surface (World::waterLevel)
  vec3f sunDir = {0, 1, 0};  // unit vector towards the sun
  float sunCover = 0;        // 0..1 cloud cover in front of the sun
  float windPhase = 0;       // advances with time, scaled by the wind speed
  vec2f windDir = {1, 0};
  float windStrength = 1;
  // Shading parameters shared so that CPU-lit and renderer-lit surfaces match
  colorf lightColor = {1.0f, 0.97f, 0.9f, 1};
  colorf ambientColor = {0.42f, 0.46f, 0.52f, 1};
  colorf hazeColor = {0.72f, 0.82f, 0.95f, 1};
  float hazeDistance = 450.0f;  // haze reaches 63% at this distance
  // What a surface under a cloud is multiplied by (the sun is gone, the
  // blue of the sky remains): the color of the cloud shadows
  colorf shadowColor = {0.64f, 0.70f, 0.88f, 1};

  // Fraction of the haze color mixed in at a distance: about 1 - exp(-x)
  // for x = dist / hazeDistance, without the exp
  float haze(float dist) const {
    const float x = dist / hazeDistance;
    return 1.0f - 1.0f / (1.0f + x + 0.5f * x * x);
  }
  // The multiplier of a surface under `cover` (0..1) of cloud shadow
  colorf shadowTint(float cover) const { return lerpc({1, 1, 1, 1}, shadowColor, cover); }
  // Light the unit normal n at a distance: ambient + diffuse, in the cloud
  // shadow (cover 0..1, from World::cloudShadow), then haze
  colorf shade(const colorf &base, const vec3f &n, float dist, float cover = 0.0f) const {
    const float d = std::fmax(0.0f, g3::dot(n, sunDir));
    const colorf t = shadowTint(cover);
    colorf c = {base.r * (ambientColor.r + lightColor.r * d) * t.r,
                base.g * (ambientColor.g + lightColor.g * d) * t.g,
                base.b * (ambientColor.b + lightColor.b * d) * t.b, 1};
    return lerpc(c, hazeColor, haze(dist));
  }
  void applyLights(g3::Graphics3D &r) const {
    r.enableParallelLight(-sunDir, lightColor);
    r.enableEnvironmentLight(ambientColor);
  }
  // The wind at a point: how far the top of a plant of unit height leans
  // (horizontal, in meters), two travelling waves and a gust field
  vec2f sway(float x, float z) const {
    const float along = x * windDir.x + z * windDir.y;
    const float w = std::sin(windPhase * 1.6f - along * 0.45f) * 0.6f +
                    std::sin(windPhase * 2.7f - along * 1.3f + x * 0.4f) * 0.25f;
    const float gust = 0.5f + valueNoise(x / 9.0f - windPhase * 0.35f, z / 9.0f, 61);
    const float a = (0.35f + w) * gust * 0.11f * windStrength;
    return {windDir.x * a, windDir.y * a};
  }
};

}  // namespace grassland3d

#endif
