#ifndef SHADER3D_COMMON_HPP
#define SHADER3D_COMMON_HPP

// Small helpers shared by the files of the shader3d sample

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace shader3d {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::clamp01;
using g3::clampf;
using g3::cross;
using g3::dot;
using g3::lerp;
using g3::smoothstep;
using g3::vec2f;
using g3::vec3f;

constexpr float PI = 3.14159265358979f;

// 1 / x and 1 / sqrt(x) for positive x, as exact as a picture needs. The FPU
// of the ESP32 and ESP32-S3 has no such instructions, only one that gives
// the first digits, to be refined; the library call takes several times as
// long.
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
// (std::fmax() is a call on many cores)
inline float larger(float a, float b) { return a > b ? a : b; }
inline float squareRoot(float x) { return x > 1e-12f ? x * inverseSqrt(x) : 0.0f; }
inline float lengthOf(const vec3f &v) { return squareRoot(dot(v, v)); }
// The natural logarithm of a positive x, to about 0.005. (A union, which the
// compilers of this library allow: memcpy() is a real call on the ESP32.)
inline float logarithm(float x) {
  union {
    float f;
    uint32_t i;
  } v = {x};
  const int exponent = (int)(v.i >> 23) - 127;
  v.i = (v.i & 0x7fffff) | 0x3f800000;
  const float m = v.f - 1;  // 0..1
  return (exponent + m * (1.3465f - 0.3465f * m)) * 0.693147f;
}
// v must not be 0
inline vec3f unit(const vec3f &v) { return v * inverseSqrt(dot(v, v)); }

// Memory of the application, handed out once and never freed. It may come in
// several blocks, for devices whose RAM is in pieces.
class Pool {
 public:
  static constexpr int BLOCKS = 4;
  void add(void *mem, size_t bytes) {
    if (!mem || count_ == BLOCKS) return;
    uint8_t *const end = (uint8_t *)mem + bytes;
    blocks_[count_++] = {(uint8_t *)(((uintptr_t)mem + 7) & ~(uintptr_t)7), end};
  }
  // From the fullest block it fits into; nullptr when there is none
  template <class T>
  T *take(size_t count) {
    const size_t bytes = (sizeof(T) * count + 7) & ~(size_t)7;
    Block *best = nullptr;
    for (int i = 0; i < count_; i++) {
      Block &b = blocks_[i];
      if (b.left() >= bytes && (!best || b.left() < best->left())) best = &b;
    }
    if (!best) return nullptr;
    T *p = (T *)best->next;
    best->next += bytes;
    return p;
  }
  size_t left() const {
    size_t sum = 0;
    for (int i = 0; i < count_; i++) sum += blocks_[i].left();
    return sum;
  }

 private:
  struct Block {
    uint8_t *next, *end;
    size_t left() const { return next < end ? (size_t)(end - next) : 0; }
  };
  Block blocks_[BLOCKS] = {};
  int count_ = 0;
};

// The gray squares behind the model: also what water and ice refract, so this is
// a function of the position on the screen rather than a picture
struct Backdrop {
  static constexpr uint8_t DARK = 76, LIGHT = 150;
  int cell = 20;  // pixels
  bool isLight(int x, int y) const {
    // (positions left of and above the screen occur in refractions)
    const int bias = 1024;
    return ((((x + bias * cell) / cell) ^ ((y + bias * cell) / cell)) & 1) != 0;
  }
  // The same out of focus, 0 (dark) .. 1 (light); `blur` is the width of a
  // transition, up to 1 cell
  float softAt(float x, float y, float blur) const {
    const float k = inverse((float)cell), sharp = inverse(blur);
    auto wave = [sharp](float v) {
      const float at = v + 1024;
      const int i = (int)at;
      const float f = at - i, edge = (f < 0.5f ? f : 1 - f) * 2 * sharp;  // 0 at the edges
      const float w = edge < 1 ? edge * (1.5f - 0.5f * edge * edge) : 1.0f;
      return i & 1 ? -w : w;
    };
    return 0.5f - 0.5f * wave(x * k) * wave(y * k);
  }
};

}  // namespace shader3d

#endif
