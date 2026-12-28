#ifndef SHAPOGFX3D_ARCH_GENERIC_HPP
#define SHAPOGFX3D_ARCH_GENERIC_HPP

// Portable implementations of the architecture hooks (see arch.hpp). An
// architecture header may replace a hook by defining its SHAPOGFX3D_ARCH_HAS_*
// macro before this point; everything not replaced falls back to these.

#include <cstdint>

namespace shapoco::gfx3d::arch::generic {

// a * b as 64 bits
static inline int64_t mul64(int32_t a, int32_t b) { return (int64_t)a * b; }

// (a * b) >> sh for 2^15 <= b < 2^16 and 0 <= sh <= 15, the result fitting 32
// bits; an implementation may leave its 2 low bits 0. As the high word of one
// product, because a 64-bit shift by a variable takes a dozen instructions:
// |a| < 2^(16 + sh) as b >= 2^15, so neither factor overflows.
static inline int32_t mulShiftU16(int32_t a, uint32_t b, int sh) {
  const int32_t x = (int32_t)((uint32_t)a << (15 - sh));
  const int32_t hi = (int32_t)(((int64_t)x * (int32_t)(b << 15)) >> 32);
  return (int32_t)((uint32_t)hi << 2);
}

// n / d. The setup relies on equal operands giving equal quotients, whichever
// triangle they come from: that keeps shared edges watertight.
static inline float divf(float n, float d) { return n / d; }

// v converted towards zero, a value out of range to the nearest that fits (or
// up to 2^7 below it). A NaN gives some value.
static inline int32_t truncSat(float v) {
  constexpr float LIM = 2147483520.0f;  // the largest float below 2^31
  return (int32_t)(v < LIM ? (v > -LIM ? v : -LIM) : LIM);
}

// Leading zeros of v, which is not 0
static inline int clz32(uint32_t v) { return __builtin_clz(v); }

// n texels of 16 bits as stored, along (u, v) in 16.16 texels: from a texture
// of 2^log2w x 2^log2h texels whose rows are 2^log2s bytes apart (1 to 16).
// S is SpanTex of gfx3d.cpp.
template <typename S>
__attribute__((always_inline)) static inline void copyTexels(uint16_t *out,
                                                             int n,
                                                             const S &st) {
  const uint8_t *const p = (const uint8_t *)st.tex->pixels;
  const int rowShift = 16 - st.log2s;
  const uint32_t colMask = ((1u << st.log2w) - 1) << 1;
  const uint32_t rowMask = ((1u << st.log2h) - 1) << st.log2s;
  uint32_t u = (uint32_t)st.u, v = (uint32_t)st.v;
  const uint32_t du = (uint32_t)st.du, dv = (uint32_t)st.dv;
  for (uint16_t *const end = out + n; out < end; out++) {
    *out = *(const uint16_t *)(p + ((v >> rowShift) & rowMask) +
                               ((u >> 15) & colMask));
    u += du;
    v += dv;
  }
}

// Red and green of an untextured, smoothly shaded RGB565 span: r and g are
// 8.16 (0..255) stepped by dr and dg per pixel, next() returns
// (r5 << 11) | (g6 << 5) of the current pixel and steps to the next one
struct GouraudRG {
  int32_t r, g, dr, dg;
  void init(int32_t r0, int32_t g0, int32_t dr0, int32_t dg0) {
    r = r0, g = g0, dr = dr0, dg = dg0;
  }
  inline uint32_t next() {
    const uint32_t v =
        (((uint32_t)r >> 8) & 0xF800u) | (((uint32_t)g >> 13) & 0x07E0u);
    r += dr;
    g += dg;
    return v;
  }
};

// Hardware state render() has to preserve for the caller
struct RenderState {
  void begin() {}
  void end() {}
};

}  // namespace shapoco::gfx3d::arch::generic

#endif
