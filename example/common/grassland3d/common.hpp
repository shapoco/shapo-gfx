#ifndef GRASSLAND3D_COMMON_HPP
#define GRASSLAND3D_COMMON_HPP

// Shared pieces of the grassland3d scene: namespaces, the memory pool the
// scene carves its buffers from (the scene never calls malloc), the camera
// and the per-frame state every part reads.

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/noise.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace grassland3d {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::colorf;
using g3::mat4f;
using g3::vec2f;
using g3::vec3f;

constexpr float PI = 3.14159265358979f;

using g2::clampf;
using g2::fbm;
using g2::hash01;
using g2::hash32;
using g2::lerp;
using g2::Rng;
using g2::smoothstep;
using g2::valueNoise;

// sin(x) of an x that grows with the time. The C library's sinf() needs about
// 200 cycles on an ESP32-P4 up to an x of 200 or so, and 2400 above that, so
// whole turns are taken off first.
inline float sinOfTime(float x) {
  return std::sin(x - (2 * PI) * (float)(int)(x * (1.0f / (2 * PI))));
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

 private:
  uint8_t *base_ = nullptr;
  size_t size_ = 0, used_ = 0;
};

// Value noise at (x, y), both 0..1, of `cells` x `cells` cells, whose opposite
// edges match
inline float tileNoise(float x, float y, int cells, uint32_t seed) {
  const float fx = x * cells, fy = y * cells;
  const int i = (int)fx, j = (int)fy;
  const float tx = smoothstep(0, 1, fx - i), ty = smoothstep(0, 1, fy - j);
  auto at = [&](int p, int q) { return hash01(p % cells, q % cells, seed); };
  return lerp(lerp(at(i, j), at(i + 1, j), tx), lerp(at(i, j + 1), at(i + 1, j + 1), tx), ty);
}

// ---------------------------------------------------------------------------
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
  // Apply the camera to a renderer whose matrix is the identity
  void apply(g3::Graphics3D &r) const {
    r.setPerspectiveProjection(fovY, aspect, zNear, zFar);
    r.loadIdentity();
    r.transform(view);
    r.setEnvironmentMapAxes();
  }
  // Screen position (pixels, origin top-left) of a world point; false when
  // the point is behind the camera. The result may lie outside the screen.
  bool project(const vec3f &p, int w, int h, float &sx, float &sy) const {
    vec2f s;
    if (!g3::projectToScreen(viewProj, p, w, h, s)) return false;
    sx = s.x;
    sy = s.y;
    return true;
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
  // The focal length in pixels of a frame h pixels high
  float focal(int h) const { return h * 0.5f / std::tan(fovY * 0.5f); }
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
  colorf shadowTint(float cover) const { return lerp({1, 1, 1, 1}, shadowColor, cover); }
  // Light the unit normal n at a distance: ambient + diffuse, in the cloud
  // shadow (cover 0..1, from World::cloudShadow), then haze
  colorf shade(const colorf &base, const vec3f &n, float dist, float cover = 0.0f) const {
    const float d = std::fmax(0.0f, g3::dot(n, sunDir));
    const colorf t = shadowTint(cover);
    colorf c = {base.r * (ambientColor.r + lightColor.r * d) * t.r,
                base.g * (ambientColor.g + lightColor.g * d) * t.g,
                base.b * (ambientColor.b + lightColor.b * d) * t.b, 1};
    return lerp(c, hazeColor, haze(dist));
  }
  void applyLights(g3::Graphics3D &r) const {
    r.enableParallelLight(-sunDir, lightColor);
    r.enableEnvironmentLight(ambientColor);
  }
  // The wind at a point: how far the top of a plant of unit height leans
  // (horizontal, in meters), two travelling waves and a gust field
  vec2f sway(float x, float z) const {
    const float along = x * windDir.x + z * windDir.y;
    const float w = sinOfTime(windPhase * 1.6f - along * 0.45f) * 0.6f +
                    sinOfTime(windPhase * 2.7f - along * 1.3f + x * 0.4f) * 0.25f;
    const float gust = 0.5f + valueNoise(x / 9.0f - windPhase * 0.35f, z / 9.0f, 61);
    const float a = (0.35f + w) * gust * 0.11f * windStrength;
    return {windDir.x * a, windDir.y * a};
  }
};

// Span shader: one color per row of the screen. The shader's user pointer is
// the table of them, RGB565_SWAPPED (the camera never rolls, so the sky and
// the level water depend on the row alone).
inline void shadeRows(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  const uint16_t *rowColors = (const uint16_t *)a.user;
  a.setColor(g2::rgb565ToColor(g2::bswap16(rowColors[a.screenY])));
  ctx.drawStandard(a);  // a plain fill
}

}  // namespace grassland3d

#endif
