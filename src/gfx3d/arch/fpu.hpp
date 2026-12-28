#ifndef SHAPOGFX3D_ARCH_FPU_HPP
#define SHAPOGFX3D_ARCH_FPU_HPP

// Hooks of the float triangle setup for hardware FPUs. See arch.hpp.

#include <cstdint>

#if defined(__XTENSA__) && __has_include(<xtensa/config/core-isa.h>)
#include <xtensa/config/core-isa.h>
#endif

namespace shapoco::gfx3d::arch::fpu {

#if defined(__XTENSA__) && defined(XCHAL_HAVE_FP_DIV) && XCHAL_HAVE_FP_DIV
#define SHAPOGFX3D_ARCH_HAS_DIVF 1
// n / d, correctly rounded, for the ESP32 and the ESP32-S3. GCC calls
// __divsf3() for a float division although the FPU has instructions for its
// steps; this is the sequence of that function (in the ROM of the S3), so the
// result is the same bit for bit, without the call and the saving of the FPU
// registers around it.
__attribute__((always_inline)) static inline float divf(float n, float d) {
  float q, nn, dd, dm, y, e, t, r;
  asm("div0.s    %[y], %[d]\n\t"
      "nexp01.s  %[dm], %[d]\n\t"
      "const.s   %[e], 1\n\t"
      "maddn.s   %[e], %[dm], %[y]\n\t"
      "mov.s     %[r], %[y]\n\t"
      "mov.s     %[dd], %[d]\n\t"
      "nexp01.s  %[nn], %[n]\n\t"
      "maddn.s   %[r], %[e], %[r]\n\t"
      "const.s   %[e], 1\n\t"
      "const.s   %[q], 0\n\t"
      "neg.s     %[t], %[nn]\n\t"
      "maddn.s   %[e], %[dm], %[r]\n\t"
      "maddn.s   %[q], %[t], %[y]\n\t"
      "mkdadj.s  %[dd], %[n]\n\t"
      "maddn.s   %[r], %[e], %[r]\n\t"
      "maddn.s   %[t], %[dm], %[q]\n\t"
      "const.s   %[y], 1\n\t"
      "maddn.s   %[y], %[dm], %[r]\n\t"
      "maddn.s   %[q], %[t], %[r]\n\t"
      "neg.s     %[nn], %[nn]\n\t"
      "maddn.s   %[r], %[y], %[r]\n\t"
      "maddn.s   %[nn], %[dm], %[q]\n\t"
      "addexpm.s %[q], %[dd]\n\t"
      "addexp.s  %[r], %[dd]\n\t"
      "divn.s    %[q], %[nn], %[r]"
      : [q] "=&f"(q), [nn] "=&f"(nn), [dd] "=&f"(dd), [dm] "=&f"(dm),
        [y] "=&f"(y), [e] "=&f"(e), [t] "=&f"(t), [r] "=&f"(r)
      : [n] "f"(n), [d] "f"(d));
  return q;
}
#endif

// The conversions of these FPUs saturate, which the C++ cast does not promise
// (it is undefined out of range), so the instruction is written out
#if defined(__XTENSA__) && defined(XCHAL_HAVE_FP) && XCHAL_HAVE_FP
#define SHAPOGFX3D_ARCH_HAS_TRUNC_SAT 1
__attribute__((always_inline)) static inline int32_t truncSat(float v) {
  int32_t r;
  asm("trunc.s %0, %1, 0" : "=a"(r) : "f"(v));
  return r;
}
#elif defined(__arm__) && defined(__ARM_FP) && (__ARM_FP & 4)
#define SHAPOGFX3D_ARCH_HAS_TRUNC_SAT 1
__attribute__((always_inline)) static inline int32_t truncSat(float v) {
  int32_t r;
  asm("vcvt.s32.f32 %0, %1" : "=t"(r) : "t"(v));
  return r;
}
#elif defined(__riscv_flen) && !defined(__riscv_zfinx)
#define SHAPOGFX3D_ARCH_HAS_TRUNC_SAT 1
__attribute__((always_inline)) static inline int32_t truncSat(float v) {
  long r;
  asm("fcvt.w.s %0, %1, rtz" : "=r"(r) : "f"(v));
  return (int32_t)r;
}
#endif

// RISC-V without Zbb (the ESP32-P4) has no instruction to count leading zeros
// and calls __clzsi2(); the exponent of the value converted to float, rounded
// towards zero, is the position of its highest bit
#if defined(__riscv_flen) && !defined(__riscv_zfinx) && !defined(__riscv_zbb)
#define SHAPOGFX3D_ARCH_HAS_CLZ 1
__attribute__((always_inline)) static inline int clz32(uint32_t v) {
  float f;
  uint32_t bits;
  asm("fcvt.s.wu %0, %1, rtz" : "=f"(f) : "r"(v));
  asm("fmv.x.w %0, %1" : "=r"(bits) : "f"(f));
  return 158 - (int)(bits >> 23);
}
#endif

}  // namespace shapoco::gfx3d::arch::fpu

#endif
