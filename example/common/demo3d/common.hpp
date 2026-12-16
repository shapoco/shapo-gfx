#ifndef DEMO3D_COMMON_HPP
#define DEMO3D_COMMON_HPP

// Small helpers shared by the scenes of demo3d

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace demo3d {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::clamp01;
using g3::clampf;
using g3::cross;
using g3::dot;
using g3::lerp;
using g3::mat4f;
using g3::vec2f;
using g3::vec3f;

constexpr float PI = 3.14159265358979f;

// 1 / x and 1 / sqrt(x) for positive x, as exact as a picture needs. The FPU
// of the ESP32 has no such instructions, only one that gives the first
// digits, to be refined; the library call takes several times as long.
#if defined(__XTENSA__) && defined(__XTENSA_SOFT_FLOAT__) == 0
inline float inverse(float x) {
  float y;
  __asm__("recip0.s %0, %1" : "=f"(y) : "f"(x));
  y = y * (2.0f - x * y);
  return y * (2.0f - x * y);
}
inline float inverseSqrt(float x) {
  float y;
  __asm__("rsqrt0.s %0, %1" : "=f"(y) : "f"(x));
  const float h = 0.5f * x;
  y = y * (1.5f - h * y * y);
  return y * (1.5f - h * y * y);
}
#else
inline float inverse(float x) { return 1.0f / x; }
inline float inverseSqrt(float x) { return 1.0f / std::sqrt(x); }
#endif
// (std::fmax() and std::fmin() are calls on many cores)
inline float larger(float a, float b) { return a > b ? a : b; }
inline float smaller(float a, float b) { return a < b ? a : b; }
inline float squareRoot(float x) { return x > 1e-12f ? x * inverseSqrt(x) : 0.0f; }
// v must not be 0
inline vec3f unit(const vec3f &v) { return v * inverseSqrt(dot(v, v)); }
// 3 t^2 - 2 t^3 of t limited to 0..1
inline float ease(float t) {
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  return t * t * (3 - 2 * t);
}

// The sine of x radians to about 0.001, for motion: the library's takes
// hundreds of cycles on a small core, and thousands once x is large
inline float wave(float x) {
  // To -0.5..0.5 turns
  float turns = x * (1.0f / (2 * PI));
  turns -= (float)(int)(turns + (turns < 0 ? -0.5f : 0.5f));
  const float y = turns * (8.0f - 16.0f * std::fabs(turns));  // a parabola per half turn
  return y * (0.775f + 0.225f * std::fabs(y));
}

// 8 bits per channel to 16 with an ordered dither, which hides the steps of
// a gradient; x and y are the pixel's place on the screen
constexpr uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
inline uint16_t toRgb565(int r, int g, int b, int x, int y) {
  const int d = BAYER[(y & 3) * 4 + (x & 3)];
  return (uint16_t)(((r * 498 >> 8) + d) >> 4 << 11 | ((g * 1012 >> 8) + d) >> 4 << 5 | ((b * 498 >> 8) + d) >> 4);
}

// The same for colors that run along a span, with less to do per pixel: the
// channels are kept as the fields of RGB565 with 16 bits of fraction (red and
// blue 0..31 << 16, green 0..63 << 16), and the dither of the row is added
// as a fraction before they are cut off.
struct Dither565 {
  uint32_t d[4];  // by the pixel's x & 3
  Dither565(int screenX, int screenY) {
    const uint8_t *row = &BAYER[(screenY & 3) * 4];
    for (int i = 0; i < 4; i++) d[i] = (uint32_t)row[(screenX + i) & 3] << 12;
  }
  // The i-th pixel of the span
  uint16_t pack(int i, uint32_t r, uint32_t g, uint32_t b) const {
    const uint32_t k = d[i & 3];
    return (uint16_t)((r + k) >> 16 << 11 | (g + k) >> 16 << 5 | (b + k) >> 16);
  }
};
// 0..255 to such a field: times 31 / 255 or 63 / 255, << 16
constexpr uint32_t toField5(int v) { return (uint32_t)v * 7967u; }
constexpr uint32_t toField6(int v) { return (uint32_t)v * 16191u; }

// The pixels of a span in a 16-bit target, whichever byte order it has
struct Row16 {
  uint16_t *p;
  bool swapped;
  explicit Row16(const g3::SpanArgs &a)
      : p((uint16_t *)a.row + a.x), swapped(a.format == g3::PixelFormat::RGB565_SWAPPED) {}
  void put(int i, uint16_t rgb565) { p[i] = swapped ? g2::bswap16(rgb565) : rgb565; }
  uint16_t get(int i) const { return swapped ? g2::bswap16(p[i]) : p[i]; }
};

// A color in 8 bits per channel, packed 0xRRGGBB
constexpr uint32_t rgb(int r, int g, int b) { return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }
inline uint32_t mixRgb(uint32_t a, uint32_t b, float t) {
  const int k = (int)(clamp01(t) * 256);
  auto ch = [k](uint32_t x, uint32_t y, int s) {
    const int p = (int)(x >> s) & 255, q = (int)(y >> s) & 255;
    return (uint32_t)(p + ((q - p) * k >> 8)) << s;
  };
  return ch(a, b, 16) | ch(a, b, 8) | ch(a, b, 0);
}

}  // namespace demo3d

#endif
