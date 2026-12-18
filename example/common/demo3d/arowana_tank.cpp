#include "arowana_tank.hpp"

#include <algorithm>

#include "model/arowana.hpp"
#include "model/arowana_tank.hpp"
#include "model/arowana_tank_constants.hpp"
#include "shapoco/gfx2d/noise.hpp"

namespace demo3d {

namespace {

namespace M = arowana_tank_model;
namespace F = arowana_model;
using Uniforms = ArowanaTank::Uniforms;
constexpr int SPINE = ArowanaTank::SPINE;

// The way to the ceiling's light (it is a panel over the whole tank: from
// above, a little from the front, where the cameras are)
constexpr vec3s LIGHT = {0_s, 0.958_s, 0.287_s};

// The fish: its snout at x = +FISH_FRONT of the model, FISH_LENGTH long
constexpr float FISH_FRONT = 0.30f, FISH_LENGTH = 0.60f;
// Its way round, a stadium (see the model's script)
constexpr float STRAIGHT = 2 * M::PATH_CX, TURN = PI * M::PATH_R, LAP = 2 * (STRAIGHT + TURN);

constexpr float MOVE_SECONDS = 20.0f;
constexpr int TAKE_COUNT = 3;
// Where on its way the fish is when a take begins, of a lap
constexpr float SWIM_FROM[TAKE_COUNT] = {0.0f, 0.62f, 0.40f};

// The lights of the room mirrored in the glass: the quad is GLOW_BLOOM times
// as large as the light, for the glow around it
constexpr float GLOW_BLOOM = 1.6f;

constexpr uint16_t QUAD_INDICES[6] = {0, 1, 2, 0, 2, 3};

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

// cos(x) by way of wave()
inline float waveCos(float x) { return wave(x + 0.5f * PI); }

// 8 bits per channel added to an RGB565 pixel, each saturated: red and blue,
// and green 16 bits higher, in one word
constexpr uint32_t FIELDS = 0x07e0f81f;
inline uint16_t addSaturated(uint16_t pixel, int r, int g, int b) {
  uint32_t d = (pixel | (uint32_t)pixel << 16) & FIELDS;
  uint32_t add = (uint32_t)(r >> 3) << 11 | (uint32_t)(g >> 2) << 5 | (uint32_t)(b >> 3);
  add = (add | add << 16) & FIELDS;
  const uint32_t sum = d + add;
  const uint32_t cb = sum & 0x00010020, cg = sum & 0x08000000;
  d = (sum | (cb - (cb >> 5)) | (cg - (cg >> 6))) & FIELDS;
  return (uint16_t)(d | d >> 16);
}

inline int limit255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

// The caustics at (u, v), meters << 16, a repeat being CAUSTIC_SPAN (0.25 m:
// 256 texels a meter, 64 a repeat)
static_assert(M::TILE == 64, "the shifts of the tiles");
inline uint32_t causticAt(int32_t u, int32_t v) {
  return M::CAUSTICS[((v >> 8) & 63) << 6 | ((u >> 8) & 63)];
}

// ---------------------------------------------------------------------------
// The ground: sand and rocks. The color says how much light comes from above
// (red), what it is (green: sand 0, rock 128, moss 255) and how much of the
// caustics reaches it (blue); the texture coordinates are where it is seen
// from above, in meters. The caustics are two tiles drifting against each
// other, of which the darker counts: their bright lines meet in a net that
// keeps changing. The grain is a tile that stays.

void groundSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  int32_t s = a.u, t = a.v, light = a.r, kind = a.g, reach = a.b;
  // The second tile is 5/4 as large, and drifts another way
  const int32_t u0 = u.causticU[0], v0 = u.causticV[0], u1 = u.causticU[1], v1 = u.causticV[1];
  for (int i = 0; i < a.n; i++) {
    const uint32_t c0 = causticAt(s + u0, t + v0);
    const uint32_t c1 = causticAt((s - (s >> 2)) + u1, (t - (t >> 2)) + v1);
    const int c = (int)(c0 < c1 ? c0 : c1);
    const int grain = (int)M::GRAIN[((t >> 8) & 63) << 6 | ((s >> 8) & 63)] - 128;
    const int l = light >> 16;
    const int lit = l + (c * (reach >> 16) >> 7);
    const uint8_t *base = u.ground[(kind >> 18) & 63];
    const int g = grain * l >> 8;
    const int r8 = limit255((base[0] * lit >> 8) + g), g8 = limit255((base[1] * lit >> 8) + g);
    const int b8 = limit255((base[2] * lit >> 8) + g);
    row.put(i, dither.pack(i, toField5(r8), toField6(g8), toField5(b8)));
    s += a.du, t += a.dv, light += a.dr, kind += a.dg, reach += a.db;
  }
}

// ---------------------------------------------------------------------------
// The walls: the water before the dark room, seen through the back and the
// sides. Darker downwards (a table by the height), above the water line the
// room, and shafts of light from the ceiling that slant a little and drift,
// fading downwards.

void wallSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  // The height in 64ths of the glass's, at the middle of the span (a row of
  // a wall has nearly one height)
  constexpr int32_t PER_LEVEL = (int32_t)(M::GLASS_TOP * 65536.0f / 64.0f);
  const int32_t vMid = g3::SpanArgs::step(a.v, a.dv, a.n >> 1);
  const int level = std::min(63, std::max(0, (int)(vMid / PER_LEVEL)));
  const uint8_t *c = u.water[level];
  const int bright = a.r >> 16;
  const int r0 = c[0] * bright >> 8, g0 = c[1] * bright >> 8, b0 = c[2] * bright >> 8;
  // The shafts: stronger towards the top, none above the water
  constexpr int WATER_LEVEL = (int)(M::WATER_Y / M::GLASS_TOP * 64.0f);
  const int fade = level >= WATER_LEVEL ? 0 : level * level * 3 >> 6;  // 0..~190
  int32_t s = a.u * 2 + (a.v >> 2) + u.rayShift;
  const int32_t ds = a.du * 2 + (a.dv >> 2);
  for (int i = 0; i < a.n; i++) {
    const int k = u.rays[(s >> 11) & 255] * fade >> 8;
    row.put(i, dither.pack(i, toField5(limit255(r0 + (k >> 1))), toField6(limit255(g0 + k)),
                           toField5(limit255(b0 + k))));
    s += ds;
  }
}

// ---------------------------------------------------------------------------
// The water's surface from below. Seen at a glance it mirrors the dark water
// (the light from below meets it too flat to pass); the steeper the eye looks
// up at it, the more of the lit ceiling it lets through, bent by the waves.
// The vertex shader works out how steep (red: the light that comes through a
// level surface); the span shader tilts that by the slope of the waves, three
// layers of one tile at sizes that do not divide each other, each drifting its
// own way, so that the pattern does not show where it repeats.

void surfaceVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const scalar steep = unit(in.position - u.vsEye).y;  // the sine of the look upwards
  out.color = {clamp01((steep - 0.06_s) * 32_s) * 0.55_s, 0, 0};
}

inline const int8_t *rippleAt(int32_t s, int32_t t) {
  return &M::RIPPLES[(((t >> 8) & 63) << 6 | ((s >> 8) & 63)) << 1];
}

void surfaceSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  // The layers: 0.44, 0.24 and 0.13 m a tile, the last turned a quarter
  const int p0 = 3, p1 = 5, p2 = 11;
  int32_t s0 = (a.u * p0 >> 4) + u.rippleU[0], t0 = (a.v * p0 >> 4) + u.rippleV[0];
  const int32_t ds0 = a.du * p0 >> 4, dt0 = a.dv * p0 >> 4;
  int32_t s1 = (a.u * p1 >> 4) + u.rippleU[1], t1 = (a.v * p1 >> 4) + u.rippleV[1];
  const int32_t ds1 = a.du * p1 >> 4, dt1 = a.dv * p1 >> 4;
  int32_t s2 = (a.v * p2 >> 4) + u.rippleU[2], t2 = (-a.u * p2 >> 4) + u.rippleV[2];
  const int32_t ds2 = a.dv * p2 >> 4, dt2 = -a.du * p2 >> 4;
  int32_t through = a.r;
  for (int i = 0; i < a.n; i++) {
    const int8_t *w0 = rippleAt(s0, t0), *w1 = rippleAt(s1, t1), *w2 = rippleAt(s2, t2);
    // Towards the eye (along z) the waves let more through; sideways less
    const int sz = w0[1] + 2 * w1[1] + w2[0], sx = w0[0] + 2 * w1[0] - w2[1];
    const int k = limit255((through >> 16) + (sz * 2 >> 3) - ((sx < 0 ? -sx : sx) >> 3));
    const uint8_t *c = u.surface[k];
    row.put(i, dither.pack(i, toField5(c[0]), toField6(c[1]), toField5(c[2])));
    s0 += ds0, t0 += dt0, s1 += ds1, t1 += dt1, s2 += ds2, t2 += dt2, through += a.dr;
  }
}

// ---------------------------------------------------------------------------
// The fish. The vertex shader bends it along its spine: a vertex at x of the
// model belongs to the point of the spine there, and the rest of its place
// is along that point's up and side axes; its normal and tangent turn with
// them. It sends the half vector between the light and the eye in the
// tangent space (red and green, -1..1 as 0..255) and the light (blue).
//
// The span shader reads the skin: the normal's x and y (z follows from them),
// and the color. Lit by how the normal faces the light, against the flat
// surface's (the bumps of the scales show), and the gloss by how near the
// normal comes to the half vector: a table that runs from violet over green
// to gold and white, which makes the scales shimmer as they turn. The
// caustics drift over it where the light falls.

void fishVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t index, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  scalar f = (scalar(FISH_FRONT) - in.position.x) * scalar((float)(SPINE - 1) / FISH_LENGTH);
  f = g3::clamp(f, 0_s, scalar((float)(SPINE - 1) - 0.001f));
  const int i = floorInt(f);
  const scalar k = f - scalar(i);
  const vec3s at = lerp(u.spineAt[i], u.spineAt[i + 1], k);
  const vec3s forward = lerp(u.spineForward[i], u.spineForward[i + 1], k);
  const vec3s side = lerp(u.spineSide[i], u.spineSide[i + 1], k);
  const vec3s up = lerp(u.spineUp[i], u.spineUp[i + 1], k);
  vec3s p = in.position;
  // The paired fins (by their places in the texture) beat, more at the tip
  const scalar tu = in.uv.x * scalar(M::SKIN_W), tv = in.uv.y * scalar(M::SKIN_H);
  if (tv > 90_s && tu < 156_s) {
    const bool pectoral = tu < 106_s;
    const scalar a = pectoral ? (tu - 4_s) * scalar(1.0f / 100) : (tu - 110_s) * scalar(1.0f / 44);
    const scalar swing = (1_s - clamp01(a)) * u.finBeat * (pectoral ? 1_s : 0.5_s);
    p.z += (p.z > 0_s ? 0.020_s : -0.020_s) * swing;
    p.y += 0.010_s * swing;
  }
  const vec3s world = at + up * p.y + side * p.z;
  const vec3s n = forward * in.normal.x + up * in.normal.y + side * in.normal.z;
  scalar w;
  const vec3s tm = ctx.tangent(index, &w);
  const vec3s t = forward * tm.x + up * tm.y + side * tm.z;
  const vec3s b = cross(n, t) * w;
  const vec3s h = unit(LIGHT + unit(u.vsEye - world));
  const scalar light = 0.34_s + 0.66_s * clamp01(0.45_s + 0.55_s * dot(n, LIGHT));
  out.position = world;
  out.color = {0.5_s + 0.5_s * dot(h, t), 0.5_s + 0.5_s * dot(h, b), light};
}

void fishSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  static_assert(M::SKIN_W == 256 && M::SKIN_H == 128, "the shifts below");
  // Where more than about a texel and a half pass a pixel, the copy of half
  // the size (the scales would flicker)
  const int32_t pace = (a.du < 0 ? -a.du : a.du) + (a.dv < 0 ? -a.dv : a.dv);
  const bool half = pace > 0x18000;
  const uint16_t *skin = half ? M::SKIN_HALF : M::SKIN;
  const int shift = half ? 17 : 16, rowShift = half ? 7 : 8, maskU = half ? 127 : 255, maskV = half ? 63 : 127;
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  int32_t s = a.u, t = a.v, hr = a.r, hg = a.g, lb = a.b;
  // The caustics, 2 texels of the skin a texel of theirs
  const int32_t cu = u.causticU[0] >> 1, cv = u.causticV[0] >> 1;
  // The gloss from cos 0.75 between the normal and the half vector
  constexpr int GLOSS_FROM = 127 * 127 * 3 / 4;
  for (int i = 0; i < a.n; i++) {
    const uint32_t texel = skin[((t >> shift) & maskV) << rowShift | ((s >> shift) & maskU)];
    const int xc = (int)(texel >> 11), yc = (int)(texel & 31);
    const int nx = u.slope[xc], ny = u.slope[yc], nz = u.normalZ[xc << 5 | yc];
    const int hx = (hr >> 16) - 128, hy = (hg >> 16) - 128;
    const int hz = u.halfZ[(hx * hx + hy * hy) >> 7];
    const int d = nx * hx + ny * hy + nz * hz;
    const int light = lb >> 16;
    // The bumps against the flat skin, and the caustics
    const int caustic = (int)causticAt(((s >> 1) & 0x7fffff) + cu, ((t >> 1) & 0x7fffff) + cv);
    int lit = light + ((d - (hz << 7)) >> 7) + (caustic * light >> 9);
    lit = lit < 0 ? 0 : lit;
    const uint8_t *c = u.palette[(texel >> 5) & 63];
    int r8 = c[0] * lit >> 8, g8 = c[1] * lit >> 8, b8 = c[2] * lit >> 8;
    if (d > GLOSS_FROM) {
      const uint8_t *gl = u.gloss[(d - GLOSS_FROM) >> 6 & 63];
      r8 += gl[0] * light >> 8, g8 += gl[1] * light >> 8, b8 += gl[2] * light >> 8;
    }
    row.put(i, dither.pack(i, toField5(limit255(r8)), toField6(limit255(g8)), toField5(limit255(b8))));
    s += a.du, t += a.dv, hr += a.dr, hg += a.dg, lb += a.db;
  }
}

// ---------------------------------------------------------------------------
// The plants sway in the water's current, more the higher above their roots
// (uv: the height, and a phase of their own); lit from above on either side

inline vec3s swayOf(scalar time, scalar height, scalar phase) {
  const scalar k = height * height * 9_s;
  const scalar s = k * (0.024_s * wave(time * 0.7_s + phase) + 0.008_s * wave(time * 1.9_s + phase * 1.7_s));
  return {s, -0.3_s * absolute(s), s * 0.4_s};
}

void plantVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  out.position = in.position + swayOf(u.vsTime, in.uv.x, in.uv.y);
  const scalar lit = absolute(dot(in.normal, LIGHT));
  const scalar back = 1_s - 0.22_s * (scalar(M::TANK_Z) - in.position.z) * scalar(0.5f / M::TANK_Z);
  // (the color's 0..255 times the light, then to 0..1)
  const scalar k = (0.42_s + 0.58_s * lit) * back;
  out.color = {byteToUnit(g2::colorR(in.color), k), byteToUnit(g2::colorG(in.color), k), byteToUnit(g2::colorB(in.color), k)};
}

// ---------------------------------------------------------------------------
// Bubbles: billboards added to what is behind, their texture coordinates
// -1..1 across; a ring, lighter at its edge, and a spot of the light at the
// upper left. The color says how bright.

void bubbleSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  Row16 row(a);
  const int bright = a.r >> 16;
  int32_t x = a.u, y = a.v;
  for (int i = 0; i < a.n; i++, x += a.du, y += a.dv) {
    const int32_t px = x >> 8, py = y >> 8;  // 1/256 of the radius
    const int32_t r2 = px * px + py * py;
    if (r2 >= 65536) continue;
    int k = r2 > 30000 ? (r2 - 30000) >> 8 : 6;  // the ring: 0..138
    const int32_t qx = px + 90, qy = py - 90;
    if (qx * qx + qy * qy < 2500) k = 220;  // the light's spot
    k = k * bright >> 8;
    row.put(i, addSaturated(row.get(i), k * 7 >> 3, k, k));
  }
}

// ---------------------------------------------------------------------------
// The lights of the room in the front glass: added, the color of the light;
// the texture coordinates are -1..1 over the light and run on to GLOW_BLOOM
// over its glow, which is cut where the glass ends

void glowSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  Row16 row(a);
  constexpr int32_t ONE = 1 << 16;
  constexpr int32_t BLOOM = (int32_t)(GLOW_BLOOM * 65536.0f);
  auto profile = [](int32_t c) {  // 0..256
    c = c < 0 ? -c : c;
    if (c <= ONE - (ONE >> 3)) return 256;
    if (c >= BLOOM) return 0;
    if (c <= ONE) return 256 - ((int)((c - (ONE - (ONE >> 3))) >> 6) * 3 >> 2);  // the edge: 256 .. 160
    const int f = (int)((BLOOM - c) >> 8) * 256 / (int)((BLOOM - ONE) >> 8);  // 256 .. 0 over the glow
    return f * f >> 11;  // 0..32
  };
  const int r = a.r >> 16, g = a.g >> 16, b = a.b >> 16;
  int32_t x = a.u;
  const int py = profile(a.v);  // (a row of the glass has one height)
  if (py == 0) return;
  for (int i = 0; i < a.n; i++, x += a.du) {
    const int k = profile(x) * py >> 8;
    if (k == 0) continue;
    row.put(i, addSaturated(row.get(i), r * k >> 8, g * k >> 8, b * k >> 8));
  }
}

}  // namespace

// ---------------------------------------------------------------------------

void ArowanaTank::start(int width, int height, int take) {
  width_ = width, height_ = height, take_ = take;
  Uniforms &u = u_;
  swimFrom_ = SWIM_FROM[((take % TAKE_COUNT) + TAKE_COUNT) % TAKE_COUNT] * LAP;

  // The ground by its kind: sand, rock (128), moss (255)
  constexpr uint32_t SAND = rgb(222, 204, 160), ROCK = rgb(112, 116, 118), MOSS = rgb(70, 118, 56);
  for (int i = 0; i < 64; i++) {
    const uint32_t c = i < 32 ? mixRgb(SAND, ROCK, (float)i * (1.0f / 32)) : mixRgb(ROCK, MOSS, (float)(i - 32) * (1.0f / 31));
    u.ground[i][0] = (uint8_t)(c >> 16), u.ground[i][1] = (uint8_t)(c >> 8), u.ground[i][2] = (uint8_t)c;
  }
  // The water by height: dark below, lighter towards the surface, and the
  // dark room above it
  const int waterLevel = (int)(M::WATER_Y / M::GLASS_TOP * 64.0f);
  for (int i = 0; i < 64; i++) {
    uint32_t c;
    if (i >= waterLevel) {
      c = rgb(16, 20, 26);
    } else {
      const float k = (float)i / (float)waterLevel;
      c = mixRgb(rgb(10, 22, 34), rgb(40, 76, 96), k * k);
    }
    u.water[i][0] = (uint8_t)(c >> 16), u.water[i][1] = (uint8_t)(c >> 8), u.water[i][2] = (uint8_t)c;
  }
  // The surface: the dark water mirrored, then through the waves the light
  // of the ceiling, sharp at the edge of what passes
  for (int i = 0; i < 256; i++) {
    float k = clamp01(((float)i - 120.0f) * (1.0f / 32));
    k = k * k * (3 - 2 * k);
    const uint32_t c = k < 0.5f ? mixRgb(rgb(21, 107, 122), rgb(128, 188, 206), k * 2)
                                : mixRgb(rgb(128, 188, 206), rgb(222, 251, 255), k * 2 - 1);
    u.surface[i][0] = (uint8_t)(c >> 16), u.surface[i][1] = (uint8_t)(c >> 8), u.surface[i][2] = (uint8_t)c;
  }
  // The shafts: a few soft bands of different widths
  for (int i = 0; i < 256; i++) {
    const float x = (float)i * (2 * PI / 256);
    const float v = 0.5f + 0.25f * std::sin(x * 3) + 0.15f * std::sin(x * 7 + 1.3f) + 0.10f * std::sin(x * 13 + 0.4f);
    const float k = clamp01((v - 0.55f) * 2.2f);
    u.rays[i] = (uint8_t)(k * k * 60.0f);
  }
  // The gloss, from cos 0.75 to 1 between the normal and the half vector
  struct Stop {
    float at;
    uint32_t color;
  };
  constexpr Stop GLOSS[] = {{0.00f, rgb(0, 0, 0)},       {0.35f, rgb(40, 16, 60)},   {0.55f, rgb(30, 60, 110)},
                            {0.70f, rgb(30, 120, 90)},   {0.82f, rgb(150, 150, 40)}, {0.92f, rgb(240, 190, 80)},
                            {1.00f, rgb(255, 250, 225)}};
  for (int i = 0; i < 64; i++) {
    const float at = (float)i / 63;
    int k = 0;
    while (k < (int)(sizeof(GLOSS) / sizeof(GLOSS[0])) - 2 && at > GLOSS[k + 1].at) k++;
    const uint32_t c = mixRgb(GLOSS[k].color, GLOSS[k + 1].color, (at - GLOSS[k].at) / (GLOSS[k + 1].at - GLOSS[k].at));
    u.gloss[i][0] = (uint8_t)(c >> 16), u.gloss[i][1] = (uint8_t)(c >> 8), u.gloss[i][2] = (uint8_t)c;
  }
  for (int i = 0; i <= 256; i++) u.halfZ[i] = (uint8_t)squareRoot(larger(0.0f, 127.0f * 127.0f - (float)(i << 7)));
  for (int i = 0; i < 32; i++) u.slope[i] = (int8_t)(M::NORMAL_SLOPE[i] * 127.0f);
  for (int x = 0; x < 32; x++) {
    for (int y = 0; y < 32; y++) {
      const float nx = M::NORMAL_SLOPE[x], ny = M::NORMAL_SLOPE[y];
      u.normalZ[x << 5 | y] = (uint8_t)(squareRoot(larger(0.0f, 1.0f - nx * nx - ny * ny)) * 127.0f);
    }
  }
  for (int i = 0; i < 64; i++) {
    for (int c = 0; c < 3; c++) u.palette[i][c] = M::SKIN_PALETTE[i][c];
  }

  // Shaders and materials
  groundShader_ = {nullptr, groundSpan, &u_, g3::ShaderFlags::UV};
  wallShader_ = {nullptr, wallSpan, &u_, g3::ShaderFlags::UV};
  surfaceShader_ = {surfaceVertex, surfaceSpan, &u_, g3::ShaderFlags::UV};
  fishShader_ = {fishVertex, fishSpan, &u_, 0};
  bubbleShader_ = {nullptr, bubbleSpan, &u_, g3::ShaderFlags::UV};
  glowShader_ = {nullptr, glowSpan, &u_, g3::ShaderFlags::UV};
  plantShader_ = {plantVertex, nullptr, &u_, 0};
  // (in a format every build draws: the shader reads the bits itself)
  skin_ = {g2::PixelFormat::RGB565_SWAPPED, (int16_t)M::SKIN_W, (int16_t)M::SKIN_H, (uint32_t)(M::SKIN_W * 2), M::SKIN};
  const g3::colorf white = {1, 1, 1, 1};
  using g3::BlendMode;
  namespace MF = g3::MaterialFlags;
  groundMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, MF::VERTEX_COLOR, &groundShader_};
  wallMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, MF::VERTEX_COLOR, &wallShader_};
  surfaceMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &surfaceShader_};
  fishMat_ = {white, white, &skin_, BlendMode::NONE, 0, 0, 0, MF::TEXTURE, &fishShader_};
  bubbleMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, MF::VERTEX_COLOR | MF::DOUBLE_SIDED, &bubbleShader_};
  glowMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, MF::VERTEX_COLOR | MF::DOUBLE_SIDED, &glowShader_};
  plantMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, MF::DOUBLE_SIDED, &plantShader_};
  stemMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, MF::VERTEX_COLOR, nullptr};

  for (int i = 0; i < BUBBLE_MAX * 6; i++) bubbleIndices_[i] = (uint16_t)(i / 6 * 4 + QUAD_INDICES[i % 6]);
  bubbleBuffer_ = {BUBBLE_MAX * 4, bubbles_};
  glowBuffer_ = {REFLECTION_MAX * 4, glows_};
  stemBuffer_ = {STEM_VERTEX_MAX, stems_};
}

// The fish's way round at s meters along it: where, and the way forward
// (level)
static void pathAt(float s, vec3f &at, vec3f &forward) {
  s -= (float)(int)(s * (1.0f / LAP)) * LAP;
  if (s < 0) s += LAP;
  const float height = M::PATH_Y + M::PATH_DY * wave(s * (4 * PI / LAP) + 0.7f);
  float x, z, fx, fz;
  if (s < STRAIGHT) {
    x = -M::PATH_CX + s, z = M::PATH_R, fx = 1, fz = 0;
  } else if ((s -= STRAIGHT) < TURN) {
    const float a = s * (1.0f / M::PATH_R), sa = wave(a), ca = waveCos(a);
    x = M::PATH_CX + M::PATH_R * sa, z = M::PATH_R * ca, fx = ca, fz = -sa;
  } else if ((s -= TURN) < STRAIGHT) {
    x = M::PATH_CX - s, z = -M::PATH_R, fx = -1, fz = 0;
  } else {
    s -= STRAIGHT;
    const float a = s * (1.0f / M::PATH_R), sa = wave(a), ca = waveCos(a);
    x = -M::PATH_CX - M::PATH_R * sa, z = -M::PATH_R * ca, fx = -ca, fz = sa;
  }
  at = {x, height, z};
  forward = {fx, 0, fz};
}

// The fish's spine for time t: along its way, with a wave that runs to the
// tail and grows towards it
void ArowanaTank::swim(float t) {
  Uniforms &u = u_;
  const float head = swimFrom_ + M::SWIM_SPEED * t;
  const float step = FISH_LENGTH / (float)(SPINE - 1);
  vec3f spine[SPINE];
  for (int i = 0; i < SPINE; i++) {
    vec3f at, forward;
    pathAt(head - step * (float)i, at, forward);
    const float along = (float)i * (1.0f / (SPINE - 1));
    const float swing = 0.016f * along * squareRoot(along) * wave(along * 5.0f - t * 2.4f);
    spine[i] = at + vec3f{forward.z, 0, -forward.x} * swing;
    u.spineAt[i] = toVec3s(spine[i]);
  }
  for (int i = 0; i < SPINE; i++) {
    const vec3f &a = spine[i > 0 ? i - 1 : 0], &b = spine[i < SPINE - 1 ? i + 1 : SPINE - 1];
    const vec3f forward = unit(a - b);
    const vec3f side = unit(cross(forward, vec3f{0, 1, 0}));
    u.spineForward[i] = toVec3s(forward);
    u.spineSide[i] = toVec3s(side);
    u.spineUp[i] = toVec3s(cross(side, forward));
  }
  u.finBeat = toScalar(wave(t * 3.1f) * (0.6f + 0.4f * wave(t * 0.37f)));
}

void ArowanaTank::putFish(g3::Graphics3D &r) {
  const g3::Primitive fish = {g3::PrimitiveType::TRIANGLES, 0, sizeof(F::mesh0Prim0Indices) / sizeof(uint16_t),
                              &F::mesh0Prim0Vb, F::mesh0Prim0Indices, &fishMat_};
  r.putPrimitive(fish);
}

// The stems are lines, which no vertex shader moves: they are moved here as
// the plants' vertex shader moves the leaves
void ArowanaTank::putStems(g3::Graphics3D &r) {
  const g3::Primitive &p = M::node_Stems.mesh->primitives[0];
  const g3::VertexBuffer &vb = *p.vertexBuffer;
  const int n = std::min((int)vb.vertexCount, (int)STEM_VERTEX_MAX);
  for (int i = 0; i < n; i++) {
    const g3::PackedVertex &v = vb.packed[i];
    const vec3f at = {v.position[0] * vb.scale.x + vb.bias.x, v.position[1] * vb.scale.y + vb.bias.y,
                      v.position[2] * vb.scale.z + vb.bias.z};
    stems_[i].position = at + toVec3f(swayOf(u_.vsTime, toScalar(v.uv[0] * g3::PACKED_UV_SCALE),
                                             toScalar(v.uv[1] * g3::PACKED_UV_SCALE)));
    stems_[i].normal = {0, 1, 0};
    stems_[i].color = g2::makeColor(v.color[0], v.color[1], v.color[2]);
  }
  stemBuffer_.vertexCount = (uint16_t)n;
  const g3::Primitive stems = {g3::PrimitiveType::LINES, 0, p.indexCount, &stemBuffer_, p.indices, &stemMat_};
  r.putPrimitive(stems);
}

// Bubbles from the air stone, wobbling as they rise. A billboard is at least
// a few pixels wide (`pixel`: meters a pixel at a meter's distance), so that
// far away it stays a dot.
void ArowanaTank::putBubbles(g3::Graphics3D &r, const vec3f &right, const vec3f &up, float pixel) {
  const float t = u_.time;
  bubbleCount_ = 0;
  const float rise = M::WATER_Y - M::STONE_Y - 0.01f;
  for (int i = 0; i < BUBBLE_MAX; i++) {
    const uint32_t h = g2::hash32((uint32_t)i * 7919u + 13u);
    const float speed = 0.16f + 0.06f * (float)(h & 255) * (1.0f / 255);
    float k = (t * speed + (float)(h >> 8 & 255) * (1.0f / 255) * rise) * (1.0f / rise);
    k -= (float)(int)k;
    const float phase = (float)(h >> 16 & 255) * (2 * PI / 255);
    const float y = M::STONE_Y + 0.01f + k * rise;
    const float spread = 0.004f + 0.02f * k;
    const vec3f c = {M::STONE_X + spread * wave(t * 4.1f + phase), y, M::STONE_Z + spread * waveCos(t * 3.3f + phase)};
    const float radius0 = 0.003f + 0.004f * (float)(h >> 24) * (1.0f / 255);
    const float radius = larger(radius0 * (1.0f + 0.4f * k), 1.6f * pixel * length(c - u_.eye));
    const int bright = (int)(200.0f * smaller(1.0f, (1.0f - k) * 12.0f));  // gone at the surface
    g3::Vertex *v = &bubbles_[bubbleCount_ * 4];
    const vec3f rx = right * radius, ry = up * radius;
    const g2::Color col = g2::makeColor(bright, bright, bright);
    v[0] = {c - rx - ry, {0, 0, 1}, {-1, -1}, col};
    v[1] = {c + rx - ry, {0, 0, 1}, {1, -1}, col};
    v[2] = {c + rx + ry, {0, 0, 1}, {1, 1}, col};
    v[3] = {c - rx + ry, {0, 0, 1}, {-1, 1}, col};
    bubbleCount_++;
  }
  const g3::Primitive bubbles = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(bubbleCount_ * 6), &bubbleBuffer_,
                                 bubbleIndices_, &bubbleMat_};
  r.putPrimitive(bubbles);
}

// The lights of the room in the front glass. The mirror image of a light is
// as far behind the glass as the light is in front of it; seen from the eye
// it lies on the glass where the line to it crosses the glass, which for a
// light that faces the glass is a rectangle again. It shows where the glass
// is, so it is cut to the glass.
void ArowanaTank::putReflections(g3::Graphics3D &r) {
  const vec3f eye = u_.eye;
  glowCount_ = 0;
  for (int i = 0; i < M::ROOM_LIGHT_COUNT && glowCount_ < REFLECTION_MAX; i++) {
    const float *l = M::ROOM_LIGHTS[i];
    const float zImage = 2 * M::TANK_Z - l[2];
    const float k = (M::TANK_Z - eye.z) / (zImage - eye.z);  // of the way to the image
    const float cx = eye.x + (l[0] - eye.x) * k, cy = eye.y + (l[1] - eye.y) * k;
    const float hw = l[3] * k * GLOW_BLOOM, hh = l[4] * k * GLOW_BLOOM;
    // Only where the light itself is on the glass, in its upper part (low
    // down a light looks like a stray box)
    if (cx < -M::TANK_X || cx > M::TANK_X || cy < 0.45f * M::GLASS_TOP || cy > M::GLASS_TOP) continue;
    float x0 = cx - hw, x1 = cx + hw, y0 = cy - hh, y1 = cy + hh;
    // The texture coordinates of the corners before they are cut
    auto uOf = [&](float x) { return (x - cx) / (hw / GLOW_BLOOM); };
    auto vOf = [&](float y) { return (y - cy) / (hh / GLOW_BLOOM); };
    x0 = larger(x0, -M::TANK_X), x1 = smaller(x1, M::TANK_X);
    y0 = larger(y0, 0.0f), y1 = smaller(y1, M::GLASS_TOP);
    if (x0 >= x1 || y0 >= y1) continue;
    // Dimmer the less straight it faces the glass
    const float facing = clampf((eye.z - M::TANK_Z) * inverseSqrt(dot(eye - vec3f{cx, cy, M::TANK_Z}, eye - vec3f{cx, cy, M::TANK_Z})), 0.0f, 1.0f);
    const int v = (int)(120.0f * (0.35f + 0.65f * facing));
    const g2::Color col = g2::makeColor(v * 5 / 6, v, v);
    const float z = M::TANK_Z + 0.001f;
    g3::Vertex *q = &glows_[glowCount_ * 4];
    q[0] = {{x0, y0, z}, {0, 0, 1}, {uOf(x0), vOf(y0)}, col};
    q[1] = {{x1, y0, z}, {0, 0, 1}, {uOf(x1), vOf(y0)}, col};
    q[2] = {{x1, y1, z}, {0, 0, 1}, {uOf(x1), vOf(y1)}, col};
    q[3] = {{x0, y1, z}, {0, 0, 1}, {uOf(x0), vOf(y1)}, col};
    glowCount_++;
  }
  if (glowCount_ == 0) return;
  const g3::Primitive glows = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(glowCount_ * 6), &glowBuffer_,
                               bubbleIndices_, &glowMat_};
  r.putPrimitive(glows);
}

void ArowanaTank::build(g3::Graphics3D &r, float t) {
  Uniforms &u = u_;
  u.time = t;
  u.vsTime = shaderTime(t);
  // The caustics drift, each tile its own way; the surface's ripples
  u.causticU[0] = (int32_t)(t * 0.021f * 65536.0f), u.causticV[0] = (int32_t)(t * 0.013f * 65536.0f);
  u.causticU[1] = (int32_t)(t * -0.016f * 65536.0f), u.causticV[1] = (int32_t)(t * 0.019f * 65536.0f);
  // The surface's waves, in texels of their tile a second
  constexpr float RIPPLE_DRIFT[3][2] = {{7.8f, -4.2f}, {-12.6f, 9.6f}, {18.0f, 14.4f}};
  for (int i = 0; i < 3; i++) {
    u.rippleU[i] = (int32_t)(t * RIPPLE_DRIFT[i][0] * 256.0f), u.rippleV[i] = (int32_t)(t * RIPPLE_DRIFT[i][1] * 256.0f);
  }
  u.rayShift = (int32_t)(t * 0.05f * 65536.0f);
  swim(t);

  // The camera
  const int kind = ((take_ % TAKE_COUNT) + TAKE_COUNT) % TAKE_COUNT;
  const bool other = ((take_ / TAKE_COUNT) & 1) != 0;  // every other showing, the other side
  const float k = ease(t * (1.0f / MOVE_SECONDS));
  vec3f eye, at;
  float fov;
  if (kind == 0) {
    const float *m = M::TAKE_FRONT;
    eye = lerp(vec3f{m[0], m[1], m[2]}, vec3f{m[3], m[4], m[5]}, k);
    at = {m[6], m[7], m[8]};
    fov = m[9] + (m[10] - m[9]) * k;
  } else if (kind == 1) {
    // From low at a front corner, looking up, zooming in
    const float *m = M::TAKE_LOW;
    const float sx = other ? -1.0f : 1.0f;
    eye = {m[0] * sx, m[1], m[2]};
    at = {m[6] * sx, m[7], m[8]};
    fov = m[9] + (m[10] - m[9]) * k;
  } else {
    // Round the front of the pillar, from one side to the other
    const float a = (other ? -1.0f : 1.0f) * M::ORBIT_AZIMUTH * (2.0f * k - 1.0f);
    eye = {M::ORBIT_RADIUS * wave(a), M::ORBIT_Y, M::ORBIT_RADIUS * waveCos(a)};
    at = {0, M::ORBIT_AT_Y, 0};
    fov = M::ORBIT_FOV;
  }
  u.eye = eye;
  u.vsEye = toVec3s(eye);
  const vec3f forward = unit(at - eye);
  const vec3f right = unit(cross(forward, {0, 1, 0})), up = cross(right, forward);
  // Meters a pixel at a meter's distance
  const float pixel = 2.0f * std::tan(fov * 0.5f) / (float)height_;

  r.beginScene();
  r.setClearColor({0.035f, 0.038f, 0.048f, 1});
  r.setPerspectiveProjection(fov, (float)width_ / (float)height_, 0.1f, 15.0f);
  r.loadIdentity();
  r.lookAt(eye, at);
  r.disableParallelLight();
  r.disableEnvironmentLight();

  r.beginLayer();
  r.putNode(M::node_Pillar);
  r.putNode(M::node_Ceiling);
  put(r, M::node_Surface, surfaceMat_);
  put(r, M::node_Walls, wallMat_);
  put(r, M::node_Sand, groundMat_);
  put(r, M::node_SandEdges, groundMat_);
  put(r, M::node_Rocks, groundMat_);
  put(r, M::node_Plants, plantMat_);
  putStems(r);
  putFish(r);
  putBubbles(r, right, up, pixel);
  r.setDepthBias(-0.002f);
  r.putNode(M::node_Glass);
  r.setDepthBias(0);

  // The lights of the room on the glass, over all of it
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  putReflections(r);
  r.endScene();
}

}  // namespace demo3d
