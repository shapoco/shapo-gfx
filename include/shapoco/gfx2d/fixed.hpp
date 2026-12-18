#ifndef SHAPOGFX2D_FIXED_HPP
#define SHAPOGFX2D_FIXED_HPP

// fixed<T, S>: a number held as an integer T with S fraction bits.
//
// - Same-format arithmetic reads like float: a + b, a - b, a * b, -a, a < b.
//   The product of two 32-bit values is taken in 64 bits and shifted back.
// - Whole numbers convert by themselves (x * 2, x + 1). A float converts
//   only when written out, fixed16q16(0.3f): a constant costs nothing, and a
//   run-time conversion (a soft-float call on a core without an FPU) shows.
// - Products of different formats keep every bit: mulWide(a, b) is a
//   fixed<int64_t, Sa + Sb>, to be summed and then narrowed once with
//   .to<F>() -- the idiom of a matrix row or a dot product.
// - No saturation and no division operator: both are written out where they
//   are wanted (the cost of a division should not hide in a '/').

#include <cstdint>
#include <type_traits>

namespace shapoco::gfx2d {

namespace detail {
// a * b in 64 bits. A core whose multiplier gives only the low 32 bits
// (Cortex-M0+) builds it from 16-bit halves inline; elsewhere one instruction.
constexpr int64_t mulWide32(int32_t a, int32_t b) {
#if defined(__ARM_ARCH_6M__)
  const int32_t ah = a >> 16, bh = b >> 16;
  const uint32_t al = (uint32_t)a & 0xFFFFu, bl = (uint32_t)b & 0xFFFFu;
  const int32_t hh = ah * bh;
  const int32_t m1 = ah * (int32_t)bl, m2 = (int32_t)al * bh;
  return (int64_t)(((uint64_t)(uint32_t)hh << 32) + ((uint64_t)((int64_t)m1 + m2) << 16) + (uint64_t)(al * bl));
#else
  return (int64_t)a * b;
#endif
}
}  // namespace detail

template <typename T, int S>
struct fixed {
  static_assert(std::is_integral<T>::value && std::is_signed<T>::value, "a signed integer");
  using raw_type = T;
  static constexpr int SHIFT = S;
  T raw;

  fixed() = default;  // (not initialized, like an int)
  constexpr fixed(int v) : raw((T)((T)v * ((T)1 << S))) {}
  explicit constexpr fixed(float v)
      : raw((T)(v * (float)((int64_t)1 << S) + (v < 0 ? -0.5f : 0.5f))) {}
  // From another format: the fraction bits are shifted, the rest must fit
  template <typename T2, int S2>
  explicit constexpr fixed(fixed<T2, S2> o)
      : raw(S2 >= S ? (T)(o.raw >> (S2 >= S ? S2 - S : 0)) : (T)((T)o.raw << (S >= S2 ? S - S2 : 0))) {}
  static constexpr fixed fromRaw(T r) {
    fixed f{};
    f.raw = r;
    return f;
  }
  template <typename F>
  constexpr F to() const { return F(*this); }

  constexpr float toFloat() const { return (float)raw * (1.0f / (float)((int64_t)1 << S)); }
  constexpr int toInt() const { return (int)(raw >> S); }  // towards minus infinity

  constexpr fixed operator-() const { return fromRaw((T)-raw); }
  constexpr fixed operator+(fixed o) const { return fromRaw((T)(raw + o.raw)); }
  constexpr fixed operator-(fixed o) const { return fromRaw((T)(raw - o.raw)); }
  constexpr fixed operator*(fixed o) const {
    if (sizeof(T) <= 4) return fromRaw((T)(detail::mulWide32((int32_t)raw, (int32_t)o.raw) >> S));
    return fromRaw((T)((raw * o.raw) >> S));
  }
  constexpr fixed operator<<(int n) const { return fromRaw((T)(raw << n)); }
  constexpr fixed operator>>(int n) const { return fromRaw((T)(raw >> n)); }
  fixed &operator+=(fixed o) { return raw += o.raw, *this; }
  fixed &operator-=(fixed o) { return raw -= o.raw, *this; }
  fixed &operator*=(fixed o) { return *this = *this * o; }
  constexpr bool operator==(fixed o) const { return raw == o.raw; }
  constexpr bool operator!=(fixed o) const { return raw != o.raw; }
  constexpr bool operator<(fixed o) const { return raw < o.raw; }
  constexpr bool operator<=(fixed o) const { return raw <= o.raw; }
  constexpr bool operator>(fixed o) const { return raw > o.raw; }
  constexpr bool operator>=(fixed o) const { return raw >= o.raw; }
};

// Whole numbers on either side (a plain 32-bit multiply, no shift)
template <typename T, int S>
constexpr fixed<T, S> operator*(fixed<T, S> a, int n) { return fixed<T, S>::fromRaw((T)(a.raw * n)); }
template <typename T, int S>
constexpr fixed<T, S> operator*(int n, fixed<T, S> a) { return a * n; }
template <typename T, int S>
constexpr fixed<T, S> operator+(int n, fixed<T, S> a) { return fixed<T, S>(n) + a; }
template <typename T, int S>
constexpr fixed<T, S> operator-(int n, fixed<T, S> a) { return fixed<T, S>(n) - a; }

// The exact product of two 32-bit formats
template <int SA, int SB>
constexpr fixed<int64_t, SA + SB> mulWide(fixed<int32_t, SA> a, fixed<int32_t, SB> b) {
  return fixed<int64_t, SA + SB>::fromRaw(detail::mulWide32(a.raw, b.raw));
}

template <typename T, int S>
constexpr fixed<T, S> abs(fixed<T, S> a) { return a.raw < 0 ? -a : a; }

using fixed16q16 = fixed<int32_t, 16>;  // +-32768, steps of 1/65536
using fixed8q24 = fixed<int32_t, 24>;
using fixed14q18 = fixed<int32_t, 18>;
using fixed2q30 = fixed<int32_t, 30>;

}  // namespace shapoco::gfx2d

#endif
