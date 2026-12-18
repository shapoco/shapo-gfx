#include "nightmare_city.hpp"

#include <algorithm>

#include "model/nightmare_city.hpp"
#include "model/nightmare_city_constants.hpp"
#include "shapoco/gfx2d/noise.hpp"

namespace demo3d {

namespace {

namespace M = nightmare_city_model;
using Uniforms = NightmareCity::Uniforms;

// Red and blue, and green 16 bits higher: blended in one go
constexpr uint32_t FIELDS = 0x07e0f81f;
inline uint32_t spread(uint32_t rgb888) {
  // (rounded: the middle of the dither)
  const uint32_t c = toRgb565((int)(rgb888 >> 16), (int)(rgb888 >> 8 & 255), (int)(rgb888 & 255), 1, 0);
  return (c | c << 16) & FIELDS;
}
// a to b by k / 32
inline uint32_t mixFields(uint32_t a, uint32_t b, uint32_t k) { return ((a * (32 - k) + b * k) >> 5) & FIELDS; }
// The same before the division: fields times 32, for a dither to be added
inline uint32_t mixWide(uint32_t a, uint32_t b, uint32_t k) { return a * (32 - k) + b * k; }
// c times k / 32 (k <= 32)
inline uint32_t scaleFields(uint32_t c, uint32_t k) { return (c * k >> 5) & FIELDS; }
// a + b, each channel limited to its largest value
inline uint32_t addFields(uint32_t a, uint32_t b) {
  const uint32_t s = a + b, carry = s & 0x08010020u;
  return (s | (carry >> 5) * 31u) & FIELDS;
}
inline uint32_t toFields(uint16_t c) { return (c | (uint32_t)c << 16) & FIELDS; }
inline uint16_t packFields(uint32_t c) { return (uint16_t)(c | c >> 16); }
// Fields times 32 with a dither (Dither32) to RGB565
inline uint16_t packWide(uint32_t wide, uint32_t dither) { return packFields(((wide + dither) >> 5) & FIELDS); }
inline int32_t absInt(int32_t v) { return v < 0 ? -v : v; }

// The ordered dither of a row as a fraction of 1/32 in each field, by x & 3
struct Dither32 {
  uint32_t d[4];
  Dither32(int screenX, int screenY) {
    const uint8_t *row = &BAYER[(screenY & 3) * 4];
    for (int i = 0; i < 4; i++) d[i] = (uint32_t)row[(screenX + i) & 3] * 2u * 0x00200801u;
  }
  uint32_t operator[](int i) const { return d[i & 3]; }
};

// A camera move over the time of a showing (meters)
struct Take {
  vec3f eye0, eye1;  // from .. to
  vec3f at0, at1;    // looking at
  float fov0, fov1;  // vertical, radians
};
constexpr float MOVE_SECONDS = 20.0f;
constexpr Take TAKES[] = {
    // Walking up the passage
    {{0.4f, 1.6f, 4.0f}, {0.1f, 1.6f, -10.0f}, {0.0f, 95.0f, -700.0f}, {0.0f, 125.0f, -700.0f}, 1.0f, 0.92f},
    // From the water up to the towers
    {{0.6f, 1.45f, 0.5f}, {0.4f, 1.5f, -1.5f}, {0.2f, -3.0f, -12.0f}, {0.0f, 210.0f, -760.0f}, 0.95f, 0.85f},
    // Across the passage, from its left side to its right
    {{-4.5f, 1.6f, -3.0f}, {4.5f, 1.6f, -4.0f}, {-20.0f, 110.0f, -700.0f}, {20.0f, 110.0f, -700.0f}, 0.95f, 0.95f},
};
constexpr int TAKE_COUNT = sizeof(TAKES) / sizeof(TAKES[0]);

// The depth ranges of the two parts of the scene (meters): far away the
// overcast and the towers, near the passage
constexpr float FAR_NEAR = 40.0f, FAR_FAR = 40000.0f;
constexpr float NEAR_NEAR = 0.3f, NEAR_FAR = 2000.0f;

inline const Uniforms &uniformsOf(const g3::SpanArgs &a) { return *(const Uniforms *)a.user; }
inline const Uniforms &uniformsOf(const g3::VertexShaderContext &ctx) { return *(const Uniforms *)ctx.user; }

// Put the mesh of a node of the model with a material of the scene
void put(g3::Graphics3D &r, const g3::Node &node, const g3::Material &mat) {
  const g3::Mesh &mesh = *node.mesh;
  for (int i = 0; i < mesh.primitiveCount; i++) {
    g3::Primitive p = mesh.primitives[i];
    p.material = &mat;
    r.putPrimitive(p);
  }
}

// e^-x for x >= 0, to a few percent (enough for fog)
template <typename S>
inline S expNeg(S x) {
  if (x > S(16)) return S(0);
  return inverse(S(1) + x * (S(1) + x * (S(0.5f) + x * (S(1.0f / 6) + x * S(1.0f / 24)))));
}
// The fog between the eye and p: thick down low, thin high up. (For the
// scene's floats and for the vertex shaders' numbers.)
template <typename V>
inline auto hazeOf(const V &eye, const V &p) {
  using S = decltype(p.y);
  const S dist = lengthOf(p - eye);
  const S y = p.y > S(0) ? p.y : S(0);
  return S(1) - expNeg(dist * S(M::FOG_DENSITY) * expNeg(y * S(1.0f / M::FOG_HEIGHT)));
}
// The haze of a span (blue) at pixel m, 0..32
inline uint32_t hazeAt(const g3::SpanArgs &a, int m) {
  const uint32_t k = ((uint32_t)(g3::SpanArgs::step(a.b, a.db, m) >> 16) + 4) >> 3;
  return k > 32 ? 32 : k;
}

// The noise (64 x 64 values that repeat, 0..255) at texel x, y
inline uint32_t noiseAt(int32_t x, int32_t y) { return M::NOISE[(y & 63) << 6 | (x & 63)]; }
// The same between the texels: x, y in 8.8 texels
inline int32_t smoothNoise(int32_t x, int32_t y) {
  const int x0 = (x >> 8) & 63, y0 = (y >> 8) & 63, x1 = (x0 + 1) & 63, y1 = (y0 + 1) & 63;
  const int32_t fx = x & 255, fy = y & 255;
  const int32_t a = M::NOISE[y0 << 6 | x0], b = M::NOISE[y0 << 6 | x1];
  const int32_t c = M::NOISE[y1 << 6 | x0], d = M::NOISE[y1 << 6 | x1];
  const int32_t top = (a << 8) + (b - a) * fx, bottom = (c << 8) + (d - c) * fx;
  return ((top << 8) + (bottom - top) * fy) >> 16;
}
// The grain of the asphalt (white noise that repeats, 0..255) at texel x, y
inline uint32_t grainAt(int32_t x, int32_t y) { return M::GRAIN[(y & 63) << 6 | (x & 63)]; }

// ---------------------------------------------------------------------------
// The overcast: noise of two sizes that drifts, lit from below by the city
// (red) and hazy far away (blue)

void ceilingVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  // (dist / (dist + 7000), of halves: the far rim is beyond 25000 m, and the
  // sum would leave the range of a 16.16 number)
  const scalar half = lengthOf(in.position - u.vsEye) / 2;
  out.color = {byteToUnit(g2::colorR(in.color)), 0, half / (half + 3500_s)};
  out.uv = {in.uv.x * 1.5_s, in.uv.y * 1.5_s};
}

void ceilingSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  const uint8_t *bayer = &BAYER[(a.screenY & 3) * 4];
  const Dither32 dither(a.screenX, a.screenY);
  Row16 row(a);
  // 64 texels a unit; coarser where that is more than two a pixel
  const int32_t rate = absInt(a.du) + absInt(a.dv);
  int lod = 10;
  while (lod < 15 && rate > (2 << lod)) lod++;
  int32_t s = a.u, t = a.v, glow = a.r;
  const int32_t drift0 = u.cloudDrift[0], drift1 = u.cloudDrift[1];
  constexpr int RUN = 8;
  for (int i = 0, n; i < a.n; i += n) {
    n = std::min(RUN - ((a.screenX + i) & (RUN - 1)), a.n - i);
    const uint32_t k = hazeAt(a, i + (n >> 1)), fog = u.horizon * k;
    s = g3::SpanArgs::step(a.u, a.du, i), t = g3::SpanArgs::step(a.v, a.dv, i), glow = g3::SpanArgs::step(a.r, a.dr, i);
    // (a pixel in two: the clouds are soft)
    for (int j = i; j < i + n; j += 2, s += a.du * 2, t += a.dv * 2, glow += a.dr * 2) {
      // (the places are shifted by the dither, up to a texel, which blurs
      // the edges of the texels)
      const int32_t jx = bayer[(a.screenX + j) & 3] << (lod - 4), jy = bayer[(a.screenX + j + 2) & 3] << (lod - 4);
      const int32_t n1 = (int32_t)noiseAt((s + drift0 + jx) >> lod, (t + jy) >> lod) >> 4;
      const int32_t n2 = (int32_t)noiseAt((s * 2 + drift1 + jy) >> lod, (t * 2 + jx) >> lod) >> 4;
      int32_t c = ((glow >> 16) * (n1 * 2 + n2 + 14)) >> 9;
      if (c > 31) c = 31;
      const uint32_t wide = u.cloud[c] * (32 - k) + fog;
      row.put(j, packWide(wide, dither[j]));
      if (j + 1 < i + n) row.put(j + 1, packWide(wide, dither[j + 1]));
    }
  }
}

// ---------------------------------------------------------------------------
// The towers: red, the class of the top's height (32 m) and a seed; green,
// the style, whether the crown is lit (16) and a shade; blue, the distance
// (TOWER_DISTANCE m); uv: bays across, floors up (the top is floor
// TOWER_TOP)

void towerVertex(const g3::VertexShaderContext &, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  out.color = {byteToUnit(g2::colorR(in.color)), byteToUnit(g2::colorG(in.color)), byteToUnit(g2::colorB(in.color))};
  out.uv = {in.uv.x * scalar(M::FACADE_UV_DIV), in.uv.y * scalar(M::FACADE_UV_DIV)};
}

// Texture coordinates along a span, corrected for the perspective: the
// renderer gives them exact at both ends of a span and linear in between,
// which bends the lines of a long span across a face seen at a slant. The
// depth (NDC) is linear on the screen, and with it 1/w, as A - z, where
// A = (far + near) / (far - near) of the projection.
struct Perspective {
#if SHAPOGFX3D_FIXED_POINT
  // (In integers: no float operation per run where float is a library call.
  // The weights of the two ends are taken to 24 bits, as a float has, or the
  // floors far away would change by rows at a time.)
  int32_t u0, v0, du, dv;
  uint32_t w0, w1;
  int last;
  bool on;
  Perspective(const g3::SpanArgs &a, float near, float far) : on(a.n > 8 && a.dz != 0) {
    if (!on) return;
    const int32_t k = (int32_t)((far + near) / (far - near) * 16777216.0f);
    const int32_t wa = k - a.z, wb = k - g3::SpanArgs::step(a.z, a.dz, a.n - 1);
    on = wa > 0 && wb > 0;
    if (!on) return;
    // (so that a weight times the pixels of the span fits 32 bits)
    int down = 0;
    while (((uint32_t)(wa | wb) >> down) * (uint32_t)a.n >= 0x40000000u) down++;
    w0 = (uint32_t)wa >> down, w1 = (uint32_t)wb >> down;
    if (w0 == 0 || w1 == 0) w0 |= 1, w1 |= 1;
    last = a.n - 1;
    u0 = a.u, v0 = a.v;
    du = g3::SpanArgs::step(a.u, a.du, last) - a.u, dv = g3::SpanArgs::step(a.v, a.dv, last) - a.v;
  }
  // At pixel j of the span
  void at(int j, int32_t &s, int32_t &t) const {
    // The weight of the far end, q / sum: 0..1 in 24 bits. (One pixel beyond
    // the span, where the runs end, it is 1 + w0 / sum.)
    const bool beyond = j > last;
    uint32_t q = w1 * (uint32_t)j, sum = beyond ? q - w0 : w0 * (uint32_t)(last - j) + q;
    if (beyond) q = q > 2 * w0 ? w0 : 0;
    while (sum >= 0x1000000u) sum >>= 1, q >>= 1;
    uint32_t k = 0;
    for (int digit = 0; digit < 3; digit++) {  // (three digits of 8 bits)
      q <<= 8;
      const uint32_t d = q / sum;
      k = k << 8 | d, q -= d * sum;
    }
    if (beyond) k += 1u << 24;
    auto part = [k](int32_t d) { return (int32_t)(((int64_t)d * (int32_t)k) >> 24); };
    s = u0 + part(du), t = v0 + part(dv);
  }
#else
  float u0, v0, u1, v1, w0, w1, step;
  bool on;
  Perspective(const g3::SpanArgs &a, float near, float far) : on(a.n > 8 && a.dz != 0) {
    if (!on) return;
    const float k = (far + near) / (far - near) * 16777216.0f;
    w0 = k - (float)a.z, w1 = k - (float)g3::SpanArgs::step(a.z, a.dz, a.n - 1);
    on = w0 > 0 && w1 > 0;
    u0 = (float)a.u, v0 = (float)a.v;
    u1 = (float)g3::SpanArgs::step(a.u, a.du, a.n - 1), v1 = (float)g3::SpanArgs::step(a.v, a.dv, a.n - 1);
    step = 1.0f / (float)(a.n - 1);
  }
  // At pixel j of the span
  void at(int j, int32_t &s, int32_t &t) const {
    const float k = (float)j * step, p = w0 * (1.0f - k), q = w1 * k, d = inverse(p + q);
    s = (int32_t)((u0 * p + u1 * q) * d), t = (int32_t)((v0 * p + v1 * q) * d);
  }
#endif
};

// How much of a pixel `h` high (in bands, 16.16) at f (0..1 of a band, 16.16)
// the dark line at the foot of each band, `line` high, leaves lit: 0..32
inline uint32_t litCover(int32_t f, int32_t h, int32_t invH, int32_t line) {
  if (h >= 65536) return (uint32_t)(32 - (line >> 11));
  const int32_t lo = f - (h >> 1), hi = lo + h;
  int32_t dark = 0;
  for (int32_t a0 = -65536; a0 <= 65536; a0 += 65536) {
    const int32_t o = std::min(hi, a0 + line) - std::max(lo, a0);
    if (o > 0) dark += o;
  }
  return (uint32_t)(32 - ((dark * invH) >> 16));
}

// The floors (or bands of them, far away) with a dark line between them, the
// windows of each lit or not 4 bays at a time by a hash, a floor dark now and
// then; the crowns lit or dark. The colors, in the haze, are worked out every
// 16 pixels, and so are the texture coordinates (Perspective).
void towerSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Perspective persp(a, FAR_NEAR, FAR_FAR);
  const Uniforms &u = uniformsOf(a);
  const Dither32 dither(a.screenX, a.screenY);
  Row16 row(a);
  const uint32_t red = (uint32_t)(a.r >> 16) & 255, g = (uint32_t)(a.g >> 16) & 255;
  const uint32_t seed = (red & 15) * 977u + 13u, style = (g >> 5) & 3;
  const int top = (int)(red >> 4) * 32 + 16;
  const bool crownLit = (g & 16) != 0;
  const int dc = (int)((a.b >> 18) & 63);
  const int lod = u.towerLod[dc];
  const int32_t h = u.towerRow[dc], invH = u.towerInvRow[dc], line = u.towerLine[style];
  const uint32_t share = u.towerLit[style];
  const uint32_t slab = scaleFields(u.towerSlab, (g & 15) + 20);
  constexpr int32_t CROWN = (int32_t)((M::TOWER_TOP - M::CROWN_FLOORS) * 65536.0f);
  constexpr int TOP = (int)M::TOWER_TOP;
  constexpr int RUN = 16;
  int32_t s = a.u, t = a.v, ds = a.du, dt = a.dv;
  for (int i = 0, n; i < a.n; i += n) {
    n = std::min(RUN - ((a.screenX + i) & (RUN - 1)), a.n - i);
    if (persp.on) {
      int32_t s1, t1;
      persp.at(i, s, t), persp.at(i + n, s1, t1);
      ds = (s1 - s) / n, dt = (t1 - t) / n;
    }
    const int32_t tm = t + dt * (n >> 1);
    int y = (((tm >> 16) - TOP) * 4 + top) >> 4;
    y = y < 0 ? 0 : (y > 31 ? 31 : y);
    const uint32_t k = u.towerHaze[dc][y], fog = u.towerFog * k;
    if (tm >= CROWN) {
      const uint32_t c = (crownLit ? u.towerCrown : slab) * (32 - k) + fog;
      for (int j = i; j < i + n; j++) row.put(j, packWide(c, dither[j]));
      s += ds * n, t += dt * n;
      continue;
    }
    const int32_t bands = tm >> lod, band = bands >> 16;
    const uint32_t cover = litCover(bands & 0xffff, h, invH, line);
    const uint32_t lit = mixFields(slab, u.towerWindow, cover) * (32 - k) + fog;
    const uint32_t dark = mixFields(slab, u.towerGlass, cover) * (32 - k) + fog;
    const bool floorOff = (g2::hash32(band, (int)seed, 7u) & 7) == 0;
    int32_t lastGroup = 0x7fffffff;
    bool on = false;
    for (int j = i; j < i + n; j++, s += ds, t += dt) {
      const int32_t group = s >> 18;
      if (group != lastGroup) lastGroup = group, on = !floorOff && (g2::hash32(group, band, seed) & 255) < share;
      row.put(j, packWide(on ? lit : dark, dither[j]));
    }
  }
}

// ---------------------------------------------------------------------------
// The road. Its place in meters (u = x, v = -z); the haze (blue).

void roadVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  out.color = {0, 0, hazeOf(u.vsEye, in.position)};
  out.uv = {in.position.x, -in.position.z};
}

// (a * b of the shaders' fixed-point numbers, as wide as it gets)
#if SHAPOGFX3D_FIXED_POINT
inline int64_t wideProduct(scalar a, scalar b) { return g2::mulWide(a, b).raw >> 16; }
#endif

// Where the water mirrors the far city: the place in the picture ENV
// (16.16 texels) of the reflection at ground point (x, z) (16.16 meters)
struct EnvPlace {
  int32_t col, row;
};
#if SHAPOGFX3D_FIXED_POINT
// (In the shaders' fixed-point numbers. The distances along the passage are
// beyond what a square takes, so they are lengths and quotients.)
inline EnvPlace envPlace(const Uniforms &u, int32_t su, int32_t tv) {
  const scalar hx = scalar::fromRaw(su) - u.vsEye.x, hz = -scalar::fromRaw(tv) - u.vsEye.z;
  const scalar dist = g3::length(vec3s{hx, 0, hz});
  constexpr scalar ROW_MAX = 200_s;
  const scalar row = dist < 0.01_s ? ROW_MAX : smaller(u.vsEye.y * scalar(M::ENV_H / M::ENV_Y) / dist, ROW_MAX);
  const scalar ahead = -hz > 0.5_s ? -hz : 0.5_s;
  // (the picture is 1.125 of ENV_X to either side)
  const scalar across = g3::clamp(hx / ahead, -2_s, 2_s);
  const scalar col = g3::clamp((across * scalar(1.0f / M::ENV_X) + 1_s) * (M::ENV_W / 2), -8_s, scalar(M::ENV_W + 8));
  return {col.raw, row.raw};
}
#else
inline EnvPlace envPlace(const Uniforms &u, int32_t su, int32_t tv) {
  const float hx = (float)su * (1.0f / 65536) - u.eye.x, hz = -(float)tv * (1.0f / 65536) - u.eye.z;
  const float inv = inverseSqrt(hx * hx + hz * hz + 1e-4f);
  float row = u.eye.y * inv * (M::ENV_H / M::ENV_Y);
  if (row > 200.0f) row = 200.0f;
  const float ahead = -hz > 0.5f ? -hz : 0.5f;
  float col = (hx * inverse(ahead) * (1.0f / M::ENV_X) + 1.0f) * (M::ENV_W / 2);
  col = clampf(col, -8.0f, M::ENV_W + 8.0f);
  return {(int32_t)(col * 65536), (int32_t)(row * 65536)};
}
#endif
// How bright the picture is at texel (col, row), 0..15
inline uint32_t envAt(int32_t col, int32_t row) {
  col = col < 0 ? 0 : (col > M::ENV_W - 1 ? M::ENV_W - 1 : col);
  row = row < 0 ? 0 : (row > M::ENV_H - 1 ? M::ENV_H - 1 : row);
  const int i = row * M::ENV_W + col;
  return (uint32_t)(M::ENV[i >> 1] >> ((i & 1) << 2)) & 15;
}
// The row of the picture below which the water at (x, z) mirrors the wall
// it looks at (16.16), or 0 where it looks along the passage
#if SHAPOGFX3D_FIXED_POINT
inline int32_t wallCut(const Uniforms &u, int32_t su, int32_t tv) {
  const scalar px = scalar::fromRaw(su), pz = -scalar::fromRaw(tv);
  const scalar hx = px - u.vsEye.x, hz = pz - u.vsEye.z;
  if (hx > -0.02_s && hx < 0.02_s) return 0;
  const int side = hx > 0 ? 1 : 0;
  const scalar k = (scalar(side ? M::STREET_HALF : -M::STREET_HALF) - px) / hx;
  if (k <= 0) return 0;
  // Where the ray meets the wall, along the passage (it may be far beyond
  // the numbers' range: in 64 bits, and limited)
  constexpr int64_t LIMIT = 0x7fffffff;
  int64_t back = (int64_t)scalar(M::Z_NEAR).raw - (pz.raw + ((wideProduct(k, hz))));
  back = back > LIMIT ? LIMIT : (back < -LIMIT ? -LIMIT : back);
  constexpr int32_t STEP = (int32_t)(M::WALL_STEP * 65536);
  const int i = back <= -STEP ? -1 : (back < 0 ? 0 : (int)((int32_t)back / STEP));
  const int h = i < 0 ? 0 : (i >= M::WALL_COUNT ? 16 : (int)M::WALL_HEIGHT[side * M::WALL_COUNT + i]);
  int64_t across = wideProduct(k, g3::length(vec3s{hx, 0, hz})) + scalar(0.01f).raw;
  if (across > LIMIT) across = LIMIT;
  // (h x ENV_H / ENV_Y / across, at most 200: where the quotient would be
  // more, across is below h x 128 / 200)
  constexpr int ROWS = (int)(M::ENV_H / M::ENV_Y);
  if (across <= (int64_t)h * (ROWS * 65536 / 200 + 1)) return (200_s).raw;
  return smaller(scalar(h * ROWS) / scalar::fromRaw((int32_t)across), 200_s).raw;
}
#else
inline int32_t wallCut(const Uniforms &u, int32_t su, int32_t tv) {
  const float px = (float)su * (1.0f / 65536), pz = -(float)tv * (1.0f / 65536);
  const float hx = px - u.eye.x, hz = pz - u.eye.z;
  if (hx > -0.02f && hx < 0.02f) return 0;
  const int side = hx > 0 ? 1 : 0;
  const float k = ((side ? M::STREET_HALF : -M::STREET_HALF) - px) * inverse(hx);
  if (k <= 0) return 0;
  const float z = pz + k * hz;
  const int i = (int)((M::Z_NEAR - z) * (1.0f / M::WALL_STEP));
  const float h = i < 0 ? 0.0f : (i >= M::WALL_COUNT ? 16.0f : (float)M::WALL_HEIGHT[side * M::WALL_COUNT + i]);
  const float across = k * squareRoot(hx * hx + hz * hz);
  const float row = h * inverse(across + 0.01f) * (M::ENV_H / M::ENV_Y);
  return (int32_t)(std::min(row, 200.0f) * 65536);
}
#endif

// The level of the water at v (16.16 meters along the passage), against the
// height of the ground (see roadSpan())
inline int32_t waterLevel(int32_t v) { return 34 + (smoothNoise(37 << 8, v >> 9) * 3 >> 2); }

// The grain of the asphalt for pixels `rate` meters apart: M::GRAIN (1.6
// and 3 cm) near, coarser and fainter further (u.grainShade), none further
// still. Its value at (s, t) (16.16 meters), and the shade of it (0..3, 4 a
// stone).
struct Grain {
  int shift;  // of s, t to texels; 0: none
  const uint8_t *shade;
  Grain(const Uniforms &u, int32_t rate)
      : shift(rate < 0x300 ? 10 : (rate < 0x900 ? 11 : (rate < 0x1800 ? 12 : 0))),
        shade(u.grainShade[shift > 0 ? shift - 10 : 0]) {}
  uint32_t at(int32_t s, int32_t t) const { return shift ? grainAt(s >> shift, t >> shift) : 128u; }
};

// The ground is sunk in the middle and uneven (noise of two sizes); where
// it lies below the water level (which changes along the passage) there is
// water. The water mirrors the far city, or the walls. The rest is wet asphalt that mirrors a little, darker by
// the water and dark by the walls. The lights are mirrored as streaks on top.
void roadSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  const Dither32 dither(a.screenX, a.screenY);
  Row16 row(a);
  const int32_t rate = absInt(a.du) + absInt(a.dv);  // meters a pixel
  // The streaks on this row, with their strength here
  struct Active {
    int32_t x, water, wet, invWater, invWet;
    uint32_t color;
  } act[8];
  int na = 0;
  for (int i = 0; i < u.streakCount && na < 8; i++) {
    const NightmareCity::Streak &k = u.streaks[i];
    const int dy = a.screenY - k.y;
    if (dy < -k.up || dy > k.down) continue;
    const int reach = (k.wet >> 8) + 1;
    if (k.x + reach < a.screenX || k.x - reach > a.screenX + a.n) continue;
    const int len = dy < 0 ? k.up : k.down;
    const int ady = dy < 0 ? -dy : dy;
    const uint32_t f = (uint32_t)(32 - ady * 32 / (len + 1));
    act[na++] = {(int32_t)k.x << 8, k.water, k.wet, (32 << 16) / (k.water + 1), (32 << 16) / (k.wet + 1),
                 scaleFields(k.color, f * f >> 5)};
  }
  const Grain grain(u, rate);
  const bool near = grain.shift != 0;
  uint32_t water[32];  // a bit a pixel where there is water, for the streaks (spans up to 1024)
  if (na > 0) std::fill(water, water + ((a.n + 31) >> 5), 0u);
  // (the colors are worked out a run of pixels at a time: near, where
  // the ground moves little a pixel, longer runs)
  const int RUN = rate < 0x600 ? 16 : 8;
  constexpr int32_t HALF = (int32_t)(M::STREET_HALF * 65536);
  int32_t s = a.u, t = a.v;
  EnvPlace e0 = envPlace(u, s, t);
  int32_t level0 = waterLevel(t) << 8, bump0 = smoothNoise(s >> 6, t >> 6) << 8;
  for (int i = 0, n; i < a.n; i += n) {
    n = std::min(RUN - ((a.screenX + i) & (RUN - 1)), a.n - i);
    const int m = i + (n >> 1);
    const int32_t sm = g3::SpanArgs::step(a.u, a.du, m), tm = g3::SpanArgs::step(a.v, a.dv, m);
    const uint32_t k = hazeAt(a, m), fog = u.fog * k;
    const int32_t sEnd = g3::SpanArgs::step(a.u, a.du, i + n), tEnd = g3::SpanArgs::step(a.v, a.dv, i + n);
    const EnvPlace e1 = envPlace(u, sEnd, tEnd);
    const int32_t dCol = (e1.col - e0.col) / n, dRow = (e1.row - e0.row) / n;
    int32_t col = e0.col, rowE = e0.row;
    const int32_t cut = wallCut(u, sm, tm);
    // Darker by the walls (a quarter meter a step from them)
    int wi = (HALF - absInt(sm)) >> 14;
    const uint32_t edge = u.edge[wi < 0 ? 0 : (wi > 31 ? 31 : wi)];
    // How much the water mirrors: most at a glance, little looking down
    // (the row of the picture is the tan of the angle, 128 a unit)
    const int32_t steep = (rowE + dRow * (n >> 1)) >> 16;
    const uint32_t mirror = steep < 8 ? 30 : (steep > 120 ? 9 : (uint32_t)(30 - (steep - 8) * 21 / 112));
    // The water level (along the passage) and the larger bumps, at the ends
    // of the run, and linear between
    const int32_t level1 = waterLevel(tEnd) << 8, bump1 = smoothNoise(sEnd >> 6, tEnd >> 6) << 8;
    const int32_t dLevel = (level1 - level0) / n, dBump = (bump1 - bump0) / n;
    int32_t level = level0, bump = bump0;
    // The wet asphalt mirrors a blur of the same
    const uint32_t sheen = u.wet[(rowE + dRow * (n >> 1)) < cut ? 1 : envAt((col + dCol * (n >> 1)) >> 16, (rowE + dRow * (n >> 1)) >> 16)];
    const uint32_t keep = (32 - k) * edge >> 5, keepMirror = keep * mirror >> 5;
    // A run surely dry and away from the water (the grain only raises the
    // ground) is the asphalt in its shades
    if ((s ^ sEnd) >= 0) {
      const int32_t lo0 = (level0 >> 8) - (absInt(s) >> 10) - ((bump0 >> 8) * 3 >> 2);
      const int32_t lo1 = (level1 >> 8) - (absInt(sEnd) >> 10) - ((bump1 >> 8) * 3 >> 2);
      if (lo0 <= -28 && lo1 <= -28) {
        // (the grain hides the steps of the colors: no dither)
        if (near) {
          uint16_t dry[5];
          for (int q = 0; q < 5; q++) dry[q] = packWide(addFields(u.asphalt[q], sheen) * keep + fog, 16u * 0x00200801u);
          const uint8_t *shade = grain.shade;
          for (int j = i; j < i + n; j++, s += a.du, t += a.dv) row.put(j, dry[shade[grain.at(s, t)]]);
        } else {
          const uint32_t c = addFields(u.asphalt[2], sheen) * keep + fog;
          for (int j = i; j < i + n; j++) row.put(j, packWide(c, dither[j]));
          s += a.du * n, t += a.dv * n;
        }
        e0 = e1;
        level0 = level1, bump0 = bump1;
        continue;
      }
    }
    uint32_t inRun = 0;  // (the run's bits of water[])
    for (int j = i; j < i + n; j++, s += a.du, t += a.dv, col += dCol, rowE += dRow, level += dLevel, bump += dBump) {
      const int32_t ax = s < 0 ? -s : s;
      const uint32_t gr = grain.at(s, t);
      const int32_t ground = (ax >> 10) + ((bump >> 8) * 3 >> 2) + (int32_t)(gr >> 2);
      const int32_t depth = (level >> 8) - ground;
      uint32_t c, f = keep;
      bool inWater = depth > 0;
      if (inWater) {
        // (wavering: the noise shifts it a little)
        const int32_t wobble = near ? (int32_t)noiseAt(s >> 13, t >> 11) - 128 : 0;
        c = rowE < cut ? u.mirroredWall
                       : u.water[envAt((col + (wobble << 9)) >> 16, (rowE + (wobble << 8)) >> 16)];
        f = keepMirror;
      } else {
        c = addFields(u.asphalt[grain.shade[gr]], depth > -28 ? addFields(sheen, sheen) : sheen);
      }
      inRun |= (uint32_t)inWater << (j - i);
      row.put(j, packWide(c * f + fog, dither[j]));
    }
    if (na > 0 && inRun) {
      const int w = i >> 5, sh = i & 31;
      water[w] |= inRun << sh;
      if (sh + n > 32) water[w + 1] |= inRun >> (32 - sh);
    }
    e0 = e1;
    level0 = level1, bump0 = bump1;
  }
  // The streaks, added where they reach (in the haze of the span's middle)
  const uint32_t k = 32 - hazeAt(a, a.n >> 1);
  for (int q = 0; q < na; q++) {
    const Active &l = act[q];
    const uint32_t color = scaleFields(l.color, k);
    const int x = (l.x >> 8) - a.screenX, reach = (l.wet >> 8) + 1;
    for (int j = std::max(0, x - reach), end = std::min(a.n, x + reach + 1); j < end; j++) {
      int32_t dx = ((a.screenX + j) << 8) - l.x;
      dx = dx < 0 ? -dx : dx;
      uint32_t f;
      if (water[j >> 5] >> (j & 31) & 1) {
        if (dx >= l.water) continue;
        f = 32 - (uint32_t)((dx * l.invWater) >> 16);
      } else {
        if (dx >= l.wet) continue;
        f = (32 - (uint32_t)((dx * l.invWet) >> 16)) >> 2;
      }
      row.put(j, packFields(addFields(toFields(row.get(j)), scaleFields(color, f))));
    }
  }
}

// ---------------------------------------------------------------------------
// Glow: light added, the color of the vertices, in a shape that the middle
// of u tells (M::GLOW_*): a soft disc (u -1..1), a lamp (a bright middle in
// a halo; u about 4), a lit rectangle with a glow round it (u about 8, the
// rectangle within 1 of the middle, the glow to BLOOM) or the same lit at
// its edge, like a tube of neon (u about 12). A quad that the vertex shader
// turns to the camera where the normal's x gives a radius (its y: the
// middle of u).

void glowVertex(const g3::VertexShaderContext &, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  out.color = {byteToUnit(g2::colorR(in.color)), byteToUnit(g2::colorG(in.color)), byteToUnit(g2::colorB(in.color))};
  out.uv = in.uv;
  if (in.normal.x > 0_s) out.viewOffset = {(in.uv.x - in.normal.y) * in.normal.x, in.uv.y * in.normal.x, 0};
}

// The lit windows of the model: their light in the haze
void windowVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const scalar keep = 1_s - hazeOf(u.vsEye, in.position) * 0.85_s;
  out.color = {byteToUnit(g2::colorR(in.color), keep), byteToUnit(g2::colorG(in.color), keep),
               byteToUnit(g2::colorB(in.color), keep)};
}

void glowSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  Row16 row(a);
  const uint32_t c = spread(rgb(a.r >> 16 & 255, a.g >> 16 & 255, a.b >> 16 & 255));
  const int mode = (int)(((g3::SpanArgs::step(a.u, a.du, a.n >> 1) >> 16) + 2) >> 2);
  const int32_t middle = mode << 18;
  if (mode >= 2) {
    // A rectangle: lit within 1 of the middle (at the edge for neon), the
    // glow beyond falling off on both axes
    const bool neon = mode == 3;
    int32_t s = a.u - middle, t = a.v;
    for (int j = 0; j < a.n; j++, s += a.du, t += a.dv) {
      const int32_t x = absInt(s), y = absInt(t);
      uint32_t f;
      if (x < 65536 && y < 65536) {
        f = neon ? (x > 0xdc00 || y > 0xec00 ? 32 : 15) : 28;
      } else {
        const int32_t ix = x < 65536 ? 0 : (x - 65536) * 107 >> 16, iy = y < 65536 ? 0 : (y - 65536) * 107 >> 16;
        if (ix > 63 || iy > 63) continue;
        f = (uint32_t)u.bloom[ix] * u.bloom[iy] * 9 >> 10;
        if (f == 0) continue;
      }
      row.put(j, packFields(addFields(toFields(row.get(j)), scaleFields(c, f))));
    }
    return;
  }
  const uint8_t *table = mode ? u.lamp : u.glow;
  // Only where the span crosses the square around the disc that glows (the
  // tables are 0 from a radius of 0.8 on): the pixels j with |v0 + j dv| < 0.8
  // on both axes, in integers
  int j0 = 0, j1 = a.n;
  auto within = [&](int32_t v0, int32_t dv) {
    constexpr int64_t R = 52429;  // 0.8
    int64_t lo = -R - v0, hi = R - v0;  // lo < j dv < hi
    if (dv == 0) return lo < 0 && hi > 0;
    if (dv < 0) {
      const int64_t l = -hi;
      hi = -lo, lo = l, dv = -dv;
    }
    if (hi <= 0 || lo >= (int64_t)dv * a.n) return false;
    if (lo >= 0) j0 = std::max(j0, (int)((uint32_t)lo / (uint32_t)dv) + 1);
    if (hi < (int64_t)dv * a.n) j1 = std::min(j1, (int)((uint32_t)(hi - 1) / (uint32_t)dv) + 1);
    return true;
  };
  if (!within(a.u - middle, a.du) || !within(a.v, a.dv)) return;
  int32_t s = g3::SpanArgs::step(a.u - middle, a.du, j0), t = g3::SpanArgs::step(a.v, a.dv, j0);
  for (int j = j0; j < j1; j++, s += a.du, t += a.dv) {
    const int32_t x = s >> 8, y = t >> 8;
    const int32_t d2 = x * x + y * y;
    if (d2 >= 65536) continue;
    const uint32_t f = table[d2 >> 8];
    if (f == 0) continue;
    row.put(j, packFields(addFields(toFields(row.get(j)), scaleFields(c, f))));
  }
}

// ---------------------------------------------------------------------------

// Fill a table of n colors from dark to light (0xRRGGBB) through 3 stops
template <int N>
void ramp(uint32_t (&out)[N], uint32_t dark, uint32_t middle, uint32_t light) {
  for (int i = 0; i < N; i++) {
    const float k = (float)i / (float)(N - 1);
    out[i] = spread(k < 0.5f ? mixRgb(dark, middle, k * 2) : mixRgb(middle, light, k * 2 - 1));
  }
}

constexpr uint32_t FOG_RGB = rgb(M::FOG_RGB[0], M::FOG_RGB[1], M::FOG_RGB[2]);
constexpr uint32_t HORIZON_RGB = rgb(54, 58, 68);
constexpr uint32_t LAMP_RGB[3] = {rgb(255, 160, 80), rgb(214, 228, 255), rgb(218, 240, 234)};
constexpr uint32_t SIGN_RGB[4] = {rgb(238, 242, 255), rgb(168, 204, 255), rgb(255, 176, 92), rgb(205, 222, 255)};
constexpr float CLOSEST_FOV = 0.85f;  // the vertical fov of the takes' closest framing, for the towers' bands

// How a lamp or sign that fails shines now, 0..1
float flicker(int mode, float t, uint32_t seed) {
  if (mode == 0) return 1.0f;
  if (mode == 1) {
    // Steady for a while, then a burst of flashes
    const uint32_t burst = g2::hash32((uint32_t)(int)(t * 1.3f) * 7u + seed);
    if ((burst & 3) != 0) return 1.0f;
    const uint32_t f = g2::hash32((uint32_t)(int)(t * 24.0f) + seed * 101u);
    return (f & 1) ? 1.0f : ((f >> 1 & 1) ? 0.06f : 0.4f);
  }
  // Dying: dim, pulsing, now and then nearly out
  const uint32_t f = g2::hash32((uint32_t)(int)(t * 7.0f) + seed * 31u);
  return (f & 15) == 0 ? 0.1f : 0.42f + 0.16f * wave(t * 2.3f + (float)seed);
}

// The aircraft about the towers: from, to (meters) in `period` seconds and
// again, or round a circle (to = its middle, from.x = its radius)
struct Craft {
  vec3f from, to;
  float period, offset;
  bool circle;
};
constexpr Craft CRAFT[] = {
    {{-2600.0f, 560.0f, -2900.0f}, {2600.0f, 500.0f, -2300.0f}, 170.0f, 0.3f, false},
    {{300.0f, 0.0f, 0.0f}, {150.0f, 330.0f, -1050.0f}, 80.0f, 0.1f, true},
    {{2900.0f, 620.0f, -5400.0f}, {-1800.0f, 430.0f, -4300.0f}, 230.0f, 0.6f, false},
};
constexpr int CRAFT_COUNT = sizeof(CRAFT) / sizeof(CRAFT[0]);

}  // namespace

// ---------------------------------------------------------------------------

void NightmareCity::start(int width, int height, int take) {
  width_ = width, height_ = height, take_ = take;
  Uniforms &u = u_;
  // The glow: a soft disc, and a lamp: its bright middle in a halo
  for (int i = 0; i < 256; i++) {
    const float r2 = ((float)i + 0.5f) / 256.0f, k = 1.0f - r2;
    u.glow[i] = (uint8_t)(32.0f * k * k * k + 0.5f);
    const float core = 32.0f * expNeg(r2 * 160.0f);
    u.lamp[i] = (uint8_t)smaller(32.0f, core + 9.0f * k * k * k + 0.5f);
  }
  for (int i = 0; i < 64; i++) {
    const float k = 1.0f - (float)i / 64.0f;
    u.bloom[i] = (uint8_t)(32.0f * k * k + 0.5f);
  }

  u.fog = spread(FOG_RGB);
  u.horizon = spread(HORIZON_RGB);
  ramp(u.cloud, rgb(13, 15, 21), rgb(42, 46, 56), rgb(96, 102, 116));

  // The towers. The haze by their distance (32 m a step) and height (16 m):
  // thinning slower with the height than the fog does, as the glow of the
  // city fills the air around them
  constexpr float TOWER_FOG_HEIGHT = 150.0f;
  const float far = (float)height * 0.5f * inverse(std::tan(CLOSEST_FOV * 0.5f));
  for (int d = 0; d < 64; d++) {
    const float dist = ((float)d + 0.5f) * 4.0f * M::TOWER_DISTANCE;
    for (int y = 0; y < 32; y++) {
      const float h = ((float)y + 0.5f) * 16.0f;
      const float haze = 1.0f - expNeg(dist * M::FOG_DENSITY * expNeg(h * (1.0f / TOWER_FOG_HEIGHT)));
      u.towerHaze[d][y] = (uint8_t)(haze * 32.0f + 0.5f);
    }
    // Floors a band: at least 3 pixels, at the closest framing
    const float px = M::TOWER_FLOOR * far * inverse(dist);
    int lod = 0;
    while (lod < 5 && px * (float)(1 << lod) < 3.0f) lod++;
    u.towerLod[d] = (uint8_t)lod;
  }
  constexpr uint16_t LIT[4] = {120, 150, 110, 0};
  constexpr float LINE[4] = {0.34f, 0.22f, 0.3f, 0};
  for (int i = 0; i < 4; i++) u.towerLit[i] = LIT[i], u.towerLine[i] = (int32_t)(LINE[i] * 65536);
  u.towerWindow = spread(rgb(206, 216, 236));
  u.towerGlass = spread(rgb(24, 28, 38));
  u.towerSlab = spread(rgb(12, 14, 19));
  u.towerCrown = spread(rgb(170, 180, 200));
  u.towerFog = spread(rgb(34, 38, 47));

  // The road: what the water mirrors, by how bright (0..15), a little darker
  // than what it mirrors; the wet asphalt mirrors a little of it
  {
    struct Stop {
      int at;
      uint32_t rgb;
    };
    constexpr Stop WATER[] = {{0, rgb(4, 5, 7)},         {3, rgb(22, 24, 30)},     {6, rgb(52, 56, 66)},
                              {9, rgb(100, 106, 120)}, {12, rgb(166, 172, 188)}, {15, rgb(218, 224, 238)}};
    for (int i = 0; i < 16; i++) {
      int k = 0;
      while (k < 4 && WATER[k + 1].at < i) k++;
      const uint32_t c =
          mixRgb(WATER[k].rgb, WATER[k + 1].rgb, (float)(i - WATER[k].at) / (float)(WATER[k + 1].at - WATER[k].at));
      u.water[i] = spread(c);
      u.wet[i] = spread(mixRgb(0, c, 0.16f));
    }
    u.mirroredWall = 0;  // (black)
    u.asphalt[0] = spread(rgb(13, 14, 16)), u.asphalt[1] = spread(rgb(18, 19, 22));
    u.asphalt[2] = spread(rgb(23, 24, 27)), u.asphalt[3] = spread(rgb(29, 30, 34));
    u.asphalt[4] = spread(rgb(44, 45, 49));
    // The grain's shades: near, all of it; further, less (and no stones)
    for (int v = 0; v < 256; v++) {
      u.grainShade[0][v] = (uint8_t)(v == 255 ? 4 : v >> 6);
      const int w = v == 255 ? 254 : v;
      u.grainShade[1][v] = (uint8_t)((128 + (w - 128) * 3 / 4) >> 6);
      u.grainShade[2][v] = (uint8_t)((128 + (w - 128) / 2) >> 6);
    }
    for (int i = 0; i < 32; i++) u.edge[i] = (uint8_t)(3.0f + 29.0f * ease((float)i / 9.0f) + 0.5f);
  }

  ceilingShader_ = {ceilingVertex, ceilingSpan, &u_, g3::ShaderFlags::UV};
  towerShader_ = {towerVertex, towerSpan, &u_, g3::ShaderFlags::UV};
  roadShader_ = {roadVertex, roadSpan, &u_, g3::ShaderFlags::UV};
  glowShader_ = {glowVertex, glowSpan, &u_, g3::ShaderFlags::UV};
  windowShader_ = {windowVertex, glowSpan, &u_, g3::ShaderFlags::UV};
  const g3::colorf white = {1, 1, 1, 1};
  using g3::BlendMode;
  namespace F = g3::MaterialFlags;
  ceilingMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::DOUBLE_SIDED, &ceilingShader_};
  towerMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &towerShader_};
  // (the walls black, the clutter in the haze in the model, as the wires: no
  // shader)
  wallMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::VERTEX_COLOR, nullptr};
  clutterMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::DOUBLE_SIDED | F::VERTEX_COLOR, nullptr};
  wireMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::VERTEX_COLOR, nullptr};
  roadMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &roadShader_};
  windowMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::DOUBLE_SIDED, &windowShader_};
  glowMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::DOUBLE_SIDED, &glowShader_};
  rainMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::VERTEX_COLOR, nullptr};
  for (int i = 0; i < GLOW_MAX; i++) {
    static constexpr uint16_t QUAD[6] = {0, 1, 2, 0, 2, 3};
    for (int k = 0; k < 6; k++) glowIndices_[i * 6 + k] = (uint16_t)(i * 4 + QUAD[k]);
  }
  for (int i = 0; i < RAIN_MAX * 2; i++) rainIndices_[i] = (uint16_t)i;
  for (int i = 0; i < POINT_MAX; i++) pointIndices_[i] = (uint16_t)i;
  glowBuffer_ = {GLOW_MAX * 4, glow_};
  rainBuffer_ = {RAIN_MAX * 2, rain_};
  pointBuffer_ = {POINT_MAX, point_};
}

// A quad of glow, the color rgb times k, centered at c, in the shape `mode`
// (M::GLOW_*): reaching du and dv (for a rectangle: its lit part, the glow
// beyond), or as a billboard, a radius of `billboard` meters turned to the
// camera. `front`: drawn over everything (halos, which would be cut where
// they cross a wall), else in the passage's depth. Near the camera it is cut
// into pieces along du (a triangle with a vertex behind the near plane is
// dropped whole).
void NightmareCity::addQuad(const vec3f &c, const vec3f &du, const vec3f &dv, uint32_t rgb888, float k, float mode,
                            bool front, float billboard) {
  k = clamp01(k);
  if (k < 0.01f) return;
  int pieces = 1;
  if (billboard == 0) {
    const vec3f d = c - u_.eye;
    if (dot(d, d) < 14.0f * 14.0f) pieces = 3;
  }
  const float reach = mode >= M::GLOW_RECT ? M::BLOOM : 1.0f;
  const g2::Color color = g2::makeColor((int)((float)(rgb888 >> 16) * k), (int)((float)(rgb888 >> 8 & 255) * k),
                                        (int)((float)(rgb888 & 255) * k));
  for (int p = 0; p < pieces; p++) {
    if (glowCount_ >= frontStart_) return;
    const int q = front ? --frontStart_ : glowCount_++;
    const float s0 = -1.0f + 2.0f * (float)p / (float)pieces, s1 = -1.0f + 2.0f * (float)(p + 1) / (float)pieces;
    const float us[4] = {s0, s1, s1, s0}, vs[4] = {-1, -1, 1, 1};
    g3::Vertex *v = &glow_[q * 4];
    for (int i = 0; i < 4; i++) {
      v[i].position = billboard > 0 ? c : c + du * (us[i] * reach) + dv * (vs[i] * reach);
      v[i].normal = {billboard, mode, 0};
      v[i].uv = {mode + us[i] * reach, vs[i] * reach};
      v[i].color = color;
    }
  }
}

// A light mirrored on the wet ground: a streak below its mirror image
void NightmareCity::addStreak(const Light &l, float size) {
  if (u_.streakCount >= STREAK_MAX) return;
  const vec3f mirror = {l.p.x, -l.p.y, l.p.z};
  const vec3f d = mirror - u_.eye;
  const float z = dot(d, fwd_);
  if (z < 1.0f) return;
  const float invZ = inverse(z);
  const float sx = (float)width_ * 0.5f + dot(d, right_) * invZ * focal_;
  const float sy = (float)height_ * 0.5f - dot(d, up_) * invZ * focal_;
  const float k = l.bright * (1.0f - hazeOf(u_.eye, l.p)) * 0.8f;
  if (k < 0.03f || sx < -60 || sx > (float)width_ + 60 || sy > (float)height_ + 40) return;
  const float half = larger(0.8f, size * focal_ * invZ);
  Streak &s = u_.streaks[u_.streakCount++];
  s.x = (int16_t)sx, s.y = (int16_t)sy;
  s.up = (int16_t)larger(2.0f, half * 2.0f);
  s.down = (int16_t)larger(4.0f, smaller((float)height_ * 0.4f, (float)height_ - sy));
  s.water = (int16_t)(half * 256.0f);
  s.wet = (int16_t)smaller(32000.0f, (half * 3.0f + 1.5f) * 256.0f);
  s.color = scaleFields(spread(l.rgb), (uint32_t)(k * 32.0f));
}

// The lamps and signs of the frame: how bright, their glow and streaks
void NightmareCity::lights(float t) {
  glowCount_ = 0, frontStart_ = GLOW_MAX;
  u_.streakCount = 0;
  const vec3f eye = u_.eye;
  for (int i = 0; i < M::LAMP_COUNT; i++) {
    const M::Lamp &lamp = M::LAMPS[i];
    const float b = flicker(lamp.flicker, t, (uint32_t)i * 17u + 3u);
    level_[i] = b;
    const vec3f p = {lamp.x, lamp.y, lamp.z};
    const uint32_t c = LAMP_RGB[lamp.kind];
    const float haze = hazeOf(eye, p);
    const float side = lamp.x < 0 ? -1.0f : 1.0f;
    // The lamp in its halo, over everything
    addQuad(p, {}, {}, c, b * (1.0f - haze * 0.55f), M::GLOW_LAMP, true, 1.6f);
    // Its light on the ground and on the wall below it, not far away (a
    // little off the surfaces, which they would fight for the depth)
    const vec3f d = p - eye;
    if (dot(d, d) < 45.0f * 45.0f) {
      addQuad({lamp.x * 0.55f, 0.1f, lamp.z}, {0, 0, -4.5f}, {4.5f, 0, 0}, c, b * 0.3f * (1.0f - haze), M::GLOW_SOFT,
              false);
      addQuad({side * (M::STREET_HALF - 0.2f), lamp.y - 0.6f, lamp.z}, {0, 0, -4.2f}, {0, 4.0f, 0}, c,
              b * 0.26f * (1.0f - haze), M::GLOW_SOFT, false);
    }
    addStreak({p, c, b}, 0.22f);
  }
  for (int i = 0; i < M::SIGN_COUNT; i++) {
    const M::Sign &sg = M::SIGNS[i];
    const vec3f p = {sg.x, sg.y, sg.z};
    const float haze = hazeOf(eye, p);
    const uint32_t c = SIGN_RGB[sg.color];
    if (sg.style == 2) {
      // A vending machine (lit in the model): its halo
      const float side = sg.x < 0 ? -1.0f : 1.0f;
      addQuad({sg.x - side * 0.3f, 1.0f, sg.z}, {}, {}, c, 0.2f * (1.0f - haze), M::GLOW_SOFT, true, 1.5f);
      addStreak({p, c, 0.45f}, sg.halfW);
      level_[M::LAMP_COUNT + i] = 1.0f;
      continue;
    }
    const float b = sg.flicker ? (flicker(1, t * 0.7f, (uint32_t)i * 29u + 7u) > 0.5f ? 1.0f : 0.12f) : 1.0f;
    level_[M::LAMP_COUNT + i] = b;
    addQuad({sg.x, sg.y, sg.z + 0.03f}, {sg.halfW, 0, 0}, {0, sg.halfH, 0}, c, b * 0.8f * (1.0f - haze * 0.7f),
            sg.style == 0 ? M::GLOW_FRAME : M::GLOW_RECT, false);
    addQuad({sg.x, sg.y, sg.z + 0.1f}, {}, {}, c, b * 0.22f * (1.0f - haze * 0.6f), M::GLOW_SOFT, true,
            larger(sg.halfW, sg.halfH) * 1.3f);
    addStreak({p, c, b * 0.7f}, sg.halfW);
  }
}

// A drizzle, seen only in the light: drops falling round the lamps, the
// signs, the vending machines and the lit windows nearest the camera, in the
// color of the light, brightest by it
void NightmareCity::putRain(g3::Graphics3D &r) {
  static_assert(M::LAMP_COUNT + M::SIGN_COUNT <= LEVEL_MAX, "level_ is too small");
  const float t = u_.time;
  const vec3f &eye = u_.eye;
  constexpr float REACH = 35.0f;   // m: further, the drops would be lost
  constexpr float FALL = 15.0f;    // m/s
  constexpr float LENGTH = 0.68f;  // m, a drop's streak
  constexpr float BRIGHT = 1.0f;   // of the light's color, by the light
  // A light the rain is seen in: its middle, color and how bright, the
  // reach of its light across, up and down, how many drops
  struct Source {
    vec3f p;
    uint32_t rgb;
    float k, across, up, down, dist2;
    int drops;
  };
  Source src[RAIN_SOURCES];
  int ns = 0;
  // (kept nearest first, the furthest left out when there are too many)
  auto offer = [&](const vec3f &p, uint32_t c, float k, float across, float up, float down, int drops) {
    const vec3f d = p - eye;
    const float dist2 = dot(d, d);
    if (k < 0.05f || dist2 > REACH * REACH || dot(d, fwd_) < -across) return;
    int at = ns < RAIN_SOURCES ? ns++ : RAIN_SOURCES - 1;
    if (at == RAIN_SOURCES - 1 && ns == RAIN_SOURCES && src[at].dist2 < dist2 && src[at].drops > 0) return;
    while (at > 0 && src[at - 1].dist2 > dist2) src[at] = src[at - 1], at--;
    src[at] = {p, c, k * (1.0f - hazeOf(eye, p) * 0.7f), across, up, down, dist2, drops};
  };
  for (int i = 0; i < M::LAMP_COUNT; i++) {
    const M::Lamp &l = M::LAMPS[i];
    offer({l.x, l.y, l.z}, LAMP_RGB[l.kind], level_[i], 1.6f, 0.5f, 3.6f, 12);
  }
  for (int i = 0; i < M::SIGN_COUNT; i++) {
    const M::Sign &g = M::SIGNS[i];
    const float side = g.x < 0 ? -1.0f : 1.0f;
    if (g.style == 2) {
      offer({g.x - side * 0.3f, 1.0f, g.z}, SIGN_RGB[g.color], 0.7f, 1.1f, 1.0f, 1.0f, 6);
    } else {
      offer({g.x, g.y, g.z}, SIGN_RGB[g.color], level_[M::LAMP_COUNT + i] * 0.75f, larger(g.halfW, g.halfH) + 0.5f,
            g.halfH + 0.4f, g.halfH + 1.0f, 6);
    }
  }
  for (int i = 0; i < M::WINDOW_LIGHT_COUNT; i++) {
    const M::WindowLight &w = M::WINDOW_LIGHTS[i];
    const float side = w.x < 0 ? -1.0f : 1.0f;
    offer({w.x - side * 0.3f, w.y, w.z}, rgb(w.rgb[0], w.rgb[1], w.rgb[2]), 0.9f, 0.9f, 0.9f, 1.3f, 4);
  }

  // The drops: each falls down its light's column over and over, a hash
  // giving its place and when it starts
  int n = 0;
  for (int q = 0; q < ns && n < RAIN_MAX; q++) {
    const Source &l = src[q];
    const float side = l.p.x < 0 ? -1.0f : 1.0f, column = l.up + l.down;
    const float r = (float)(l.rgb >> 16 & 255), g = (float)(l.rgb >> 8 & 255), b = (float)(l.rgb & 255);
    const uint32_t seed = g2::hash32((int)(l.p.z * 16.0f), (int)(l.p.y * 16.0f), 4111u);
    // (the divisions of a light, not of each of its drops)
    const float invColumn = inverse(column), invAcross = inverse(l.across);
    const float invUp = inverse(l.up + 0.3f), invDown = inverse(l.down);
    for (int k = 0; k < l.drops && n < RAIN_MAX; k++, n++) {
      const uint32_t h = g2::hash32(seed + (uint32_t)k * 0x9e3779b9u);
      const float fx = (float)(h & 255) * (1.0f / 255), fz = (float)(h >> 8 & 255) * (1.0f / 255);
      const float fy = (float)(h >> 16 & 1023) * (1.0f / 1023);
      // (out from the wall, never into it)
      float x = l.p.x - side * (fx * l.across * 1.2f - 0.2f * l.across);
      if (x > M::STREET_HALF - 0.05f) x = M::STREET_HALF - 0.05f;
      if (x < -M::STREET_HALF + 0.05f) x = -M::STREET_HALF + 0.05f;
      const float z = l.p.z + (fz * 2.0f - 1.0f) * l.across;
      float fall = (t * FALL + fy * column) * invColumn;
      fall -= (float)(int)fall;
      const float y = l.p.y + l.up - fall * column;
      // How bright at each end: by how far it is from the light
      const float ax = (x - l.p.x) * invAcross, az = (z - l.p.z) * invAcross;
      g3::Vertex *v = &rain_[n * 2];
      for (int e = 0; e < 2; e++) {
        const float ye = y + (float)e * LENGTH, dy = ye - l.p.y;
        const float ay = dy * (dy > 0 ? invUp : invDown);
        float f = 1.0f - (ax * ax + ay * ay + az * az);
        f = f > 0 ? f * l.k * BRIGHT : 0.0f;
        v[e].position = {x + (float)e * 0.03f, ye, z};
        v[e].color = g2::makeColor((int)(r * f), (int)(g * f), (int)(b * f));
      }
    }
  }
  if (n == 0) return;
  const g3::Primitive rain = {g3::PrimitiveType::LINES, 0, (uint16_t)(n * 2), &rainBuffer_, rainIndices_, &rainMat_};
  r.putPrimitive(rain);
}

// The facades near the camera (black), cut where they would reach behind the
// near plane (with a little to spare)
void NightmareCity::putNearWalls(g3::Graphics3D &r) {
  const vec3f &e = u_.eye, &f = fwd_;
  constexpr float SPARE = NEAR_NEAR + 0.15f;
  int n = 0;
  for (int i = 0; i < M::NEAR_WALL_COUNT && n < NEAR_MAX; i++) {
    const M::NearWall &w = M::NEAR_WALLS[i];
    float z0 = w.z0;
    if (f.z < -0.05f) {
      const float across = (w.x - e.x) * f.x + smaller((w.y0 - e.y) * f.y, (w.y1 - e.y) * f.y);
      z0 = smaller(z0, e.z + (SPARE - across) * inverse(f.z));
    }
    if (z0 < w.z1 + 0.05f) continue;
    const bool left = w.x < 0;
    // (a its left end seen from the passage)
    const float za = left ? z0 : w.z1, zb = left ? w.z1 : z0;
    constexpr g2::Color BLACK = g2::makeColor(0, 0, 0);
    g3::Vertex *v = &nearWall_[n * 4];
    v[0] = {{w.x, w.y0, za}, {}, {}, BLACK};
    v[1] = {{w.x, w.y0, zb}, {}, {}, BLACK};
    v[2] = {{w.x, w.y1, zb}, {}, {}, BLACK};
    v[3] = {{w.x, w.y1, za}, {}, {}, BLACK};
    n++;
  }
  nearWallBuffer_ = {(uint16_t)(n * 4), nearWall_};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 6), &nearWallBuffer_, glowIndices_,
                           &wallMat_};
  if (n > 0) r.putPrimitive(p);
}

// The warning lights on the towers, slowly fading in and out, and the lights
// of the aircraft
void NightmareCity::putPoints(g3::Graphics3D &r) {
  const float t = u_.time;
  int n = 0;
  for (int i = 0; i < M::WARNING_COUNT && n < POINT_MAX - CRAFT_COUNT * 2; i++) {
    const vec3f p = {M::WARNING[i][0], M::WARNING[i][1], M::WARNING[i][2]};
    float ph = t * (1.0f / 3.4f) + (float)(g2::hash32((uint32_t)i >> 1) & 255) * (1.0f / 256);
    ph -= (float)(int)ph;
    const float b = ph < 0.4f ? wave(ph * (PI / 0.4f)) : 0.0f;
    const float k = b * b * (1.0f - hazeOf(u_.eye, p) * 0.7f);
    point_[n].position = p;
    point_[n++].color = g2::makeColor((int)(255 * k), (int)(36 * k), (int)(26 * k));
  }
  for (int i = 0; i < CRAFT_COUNT; i++) {
    const Craft &c = CRAFT[i];
    float ph = (t + (float)take_ * 37.0f) * inverse(c.period) + c.offset;
    ph -= (float)(int)ph;
    vec3f p;
    if (c.circle) {
      const float a = ph * 2 * PI;
      p = {c.to.x + c.from.x * wave(a), c.to.y, c.to.z + c.from.x * wave(a + PI * 0.5f)};
    } else {
      p = lerp(c.from, c.to, ph);
    }
    float beat = t * 1.1f + (float)i * 0.37f;
    beat -= (float)(int)beat;
    point_[n].position = p;
    point_[n++].color = g2::makeColor(170, 180, 205);
    point_[n].position = {p.x, p.y - 4.0f, p.z};
    point_[n++].color = beat < 0.12f ? g2::makeColor(255, 40, 30) : g2::makeColor(0, 0, 0);
  }
  const g3::Primitive pts = {g3::PrimitiveType::POINTS, 0, (uint16_t)n, &pointBuffer_, pointIndices_, &rainMat_};
  r.putPrimitive(pts);
}

void NightmareCity::build(g3::Graphics3D &r, float t) {
  Uniforms &u = u_;
  u.time = t;
  u.cloudDrift[0] = -(int32_t)(t * 180.0f);
  u.cloudDrift[1] = -(int32_t)(t * 420.0f);

  // The camera
  const Take &take = TAKES[((take_ % TAKE_COUNT) + TAKE_COUNT) % TAKE_COUNT];
  const float k = ease(t * (1.0f / MOVE_SECONDS)) * 0.6f + clamp01(t * (1.0f / MOVE_SECONDS)) * 0.4f;
  u.eye = lerp(take.eye0, take.eye1, k);
  u.vsEye = toVec3s(u.eye);
  // (turning from one direction to the other, not moving the point looked at)
  fwd_ = unit(lerp(unit(take.at0 - take.eye0), unit(take.at1 - take.eye1), k));
  const vec3f at = u.eye + fwd_ * 100.0f;
  const float fov = take.fov0 + (take.fov1 - take.fov0) * k;
  right_ = unit(cross(fwd_, {0, 1, 0}));
  up_ = cross(right_, fwd_);
  focal_ = (float)height_ * 0.5f * inverse(std::tan(fov * 0.5f));
  // The towers' bands a row of pixels, at this framing
  for (int d = 0; d < 64; d++) {
    const float dist = ((float)d + 0.5f) * 4.0f * M::TOWER_DISTANCE;
    const float bandPx = M::TOWER_FLOOR * focal_ * inverse(dist) * (float)(1 << u.towerLod[d]);
    u.towerRow[d] = (int32_t)(65536.0f * inverse(bandPx));
    u.towerInvRow[d] = u.towerRow[d] >= 65536 ? 0 : (int32_t)((32u << 16) / (uint32_t)u.towerRow[d]);
  }
  lights(t);

  const float aspect = (float)width_ / (float)height_;
  r.beginScene();
  r.setClearColor({54.0f / 255, 58.0f / 255, 68.0f / 255, 1});
  r.loadIdentity();
  r.lookAt(u.eye, at);
  r.setPointSize(height_ >= 400 ? 3 : 2);
  r.disableParallelLight();
  r.disableEnvironmentLight();

  // Far away: the overcast, the towers (their own depth range)
  r.setPerspectiveProjection(fov, aspect, FAR_NEAR, FAR_FAR);
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  put(r, M::node_Ceiling, ceilingMat_);
  r.beginLayer();
  put(r, M::node_Towers, towerMat_);
  putPoints(r);
  // The passage
  r.setPerspectiveProjection(fov, aspect, NEAR_NEAR, NEAR_FAR);
  r.beginLayer();
  put(r, M::node_Street, wallMat_);
  putNearWalls(r);
  put(r, M::node_Clutter, clutterMat_);
  put(r, M::node_Wires, wireMat_);
  put(r, M::node_ClutterFar, clutterMat_);
  put(r, M::node_WiresFar, wireMat_);
  put(r, M::node_Road, roadMat_);
  put(r, M::node_Windows, windowMat_);
  if (glowCount_ > 0) {
    const g3::Primitive glow = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(glowCount_ * 6), &glowBuffer_,
                                glowIndices_, &glowMat_};
    r.putPrimitive(glow);
  }
  putRain(r);
  // Over everything: the halos
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  if (frontStart_ < GLOW_MAX) {
    const g3::Primitive halos = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)((GLOW_MAX - frontStart_) * 6),
                                 &glowBuffer_, glowIndices_ + frontStart_ * 6, &glowMat_};
    r.putPrimitive(halos);
  }
  r.endScene();
}

}  // namespace demo3d
