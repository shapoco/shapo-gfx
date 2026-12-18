#include "plant_by_the_window.hpp"

#include <algorithm>

#include "model/plant_by_the_window.hpp"
#include "model/plant_by_the_window_constants.hpp"
#include "shapoco/gfx2d/noise.hpp"

namespace demo3d {

namespace {

namespace M = plant_by_the_window_model;
using Uniforms = PlantByTheWindow::Uniforms;

// ---------------------------------------------------------------------------
// The room

// The pot's foot on the sill
constexpr float POT_X = 0.14f, POT_Z = 0.165f;

// The way the sunlight travels: in through the window from the upper left
constexpr vec3f SUNLIGHT = {0.262f, -0.868f, 0.422f};
// What it moves along the sill for each meter it comes down
constexpr float SHADOW_X = SUNLIGHT.x / -SUNLIGHT.y, SHADOW_Z = SUNLIGHT.z / -SUNLIGHT.y;
// How far from the pot's foot the sill is darker around it, and how far its
// shadow reaches at all
constexpr float POT_REACH = 0.135f, POT_SHADE_REACH = 0.19f;

// A camera move over the time of a showing
struct Take {
  vec3f eye0, eye1;  // from .. to
  vec3f at0, at1;    // looking at
  float fov;         // vertical, radians
};
constexpr float MOVE_SECONDS = 20.0f;
constexpr Take TAKES[] = {
    // Along the window from above, as in the sketch, panning to the right
    {{0.74f, 0.50f, 0.70f}, {0.64f, 0.47f, 0.76f}, {0.04f, 0.17f, 0.12f}, {0.17f, 0.16f, 0.14f}, 0.66f},
    // Close to the leaves, drifting down to the pot
    {{0.50f, 0.42f, 0.60f}, {0.56f, 0.30f, 0.64f}, {0.10f, 0.27f, 0.15f}, {0.13f, 0.14f, 0.16f}, 0.62f},
    // From the other side, low, panning to the left
    {{-0.36f, 0.22f, 0.86f}, {-0.24f, 0.25f, 0.92f}, {0.26f, 0.21f, 0.13f}, {0.08f, 0.19f, 0.13f}, 0.66f},
};
constexpr int TAKE_COUNT = sizeof(TAKES) / sizeof(TAKES[0]);

// A stalk with its leaflets, by the pot's foot
struct Umbrella {
  vec3f base;         // where the stalk leaves the stem
  float yaw, rise;    // the stalk's direction: around +Y from +X, and above level (radians)
  float length;       // of the stalk
  int leaflets;
  float leafLength;
  float droop;        // of the leaflets below the plane of the umbrella
  float tone;         // lighter (young) or darker
};
constexpr vec3f trunkPoint(const float p[3]) { return {p[0], p[1], p[2]}; }
constexpr Umbrella UMBRELLAS[] = {
    {trunkPoint(M::TRUNK_A[3]), 1.20f, 1.25f, 0.050f, 7, 0.120f, 0.26f, 0.05f},   // the crown
    {trunkPoint(M::TRUNK_A[2]), 2.55f, 0.52f, 0.150f, 7, 0.118f, 0.16f, 0.00f},   // into the room, to the left
    {trunkPoint(M::TRUNK_A[2]), 6.02f, 0.60f, 0.145f, 6, 0.114f, 0.14f, -0.02f},  // along the window, to the right
    {trunkPoint(M::TRUNK_A[1]), 0.95f, 0.42f, 0.130f, 6, 0.110f, 0.18f, -0.03f},  // towards the room
    {trunkPoint(M::TRUNK_B[2]), 1.45f, 1.00f, 0.070f, 6, 0.104f, 0.22f, 0.04f},   // the second stem's top
    {trunkPoint(M::TRUNK_A[1]), 3.60f, 0.70f, 0.135f, 6, 0.108f, 0.14f, -0.04f},  // along the window, to the left
};
constexpr int UMBRELLA_COUNT = sizeof(UMBRELLAS) / sizeof(UMBRELLAS[0]);
static_assert(UMBRELLA_COUNT <= PlantByTheWindow::UMBRELLA_MAX, "more umbrellas than blobs");
constexpr float STALK_RADIUS = 0.0026f;

// Drops of water on a leaflet, in its own space (the model's make_leaflet()):
// where they sit and how large they are. Each is a billboard over the leaf.
struct DropPlace {
  float x, z, radius;
};
constexpr DropPlace DROP_PLACES[] = {{0.060f, 0.34f, 0.026f}, {-0.072f, 0.56f, 0.022f}, {0.035f, 0.78f, 0.018f},
                                     {-0.030f, 0.24f, 0.020f}};
constexpr float leafletY(float z) { return -M::LEAFLET_SAG * z * z; }
// Which of them a leaflet has (most have none)
constexpr uint8_t DROP_SETS[][2] = {{0, 0}, {1, 0}, {0, 0}, {3, 0}, {0, 0}, {0, 0},
                                    {2, 0}, {0, 0}, {0, 0}, {1, 2}, {0, 0}, {0, 0}};
constexpr uint8_t DROP_COUNTS[] = {0, 1, 0, 1, 0, 0, 1, 0, 0, 2, 0, 0};
constexpr int DROP_SET_COUNT = sizeof(DROP_COUNTS) / sizeof(DROP_COUNTS[0]);
// A billboard: a square of radius 1 facing the viewer, uv -1..1
constexpr g3::Vertex BILLBOARD[] = {{{-1, -1, 0}, {0, 0, 1}, {-1, -1}, g3::VERTEX_WHITE},
                                    {{1, -1, 0}, {0, 0, 1}, {1, -1}, g3::VERTEX_WHITE},
                                    {{1, 1, 0}, {0, 0, 1}, {1, 1}, g3::VERTEX_WHITE},
                                    {{-1, 1, 0}, {0, 0, 1}, {-1, 1}, g3::VERTEX_WHITE}};
constexpr g3::VertexBuffer BILLBOARD_BUFFER = {4, BILLBOARD};
constexpr uint16_t BILLBOARD_INDICES[6] = {0, 1, 2, 0, 2, 3};
// Two in five drops catch the sun now and then
constexpr int GLINTING_IN_5 = 2;

// The midrib: a line along the middle of a leaflet, over the surface of its
// strip of triangles (which is flat across, so the line lies on it between
// the stations of the outline)
constexpr float S1 = M::LEAFLET_STATIONS[1][0], S2 = M::LEAFLET_STATIONS[2][0];
constexpr float MIDRIB_END = 0.93f;
constexpr g3::Vertex MIDRIB[] = {
    {{0, 0, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
    {{0, leafletY(S1), S1}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
    {{0, leafletY(S2), S2}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
    {{0, leafletY(S2) + (leafletY(1) - leafletY(S2)) * (MIDRIB_END - S2) / (1 - S2), MIDRIB_END},
     {0, 1, 0},
     {0, 0},
     g3::VERTEX_WHITE},
};
constexpr g3::VertexBuffer MIDRIB_BUFFER = {4, MIDRIB};
constexpr uint16_t MIDRIB_INDICES[] = {0, 1, 1, 2, 2, 3};

constexpr uint16_t DUST_INDICES[PlantByTheWindow::DUST_COUNT] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11,
                                                                 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};

// Spots of light in the garden, out of focus: on its plane, x, y, radius, and
// the color at its brightest
struct Spot {
  float x, y, radius;
  vec3f color;
  float rate, phase;
};
constexpr Spot SPOTS[] = {
    {-7.2f, 1.3f, 0.36f, {0.24f, 0.27f, 0.15f}, 1.3f, 0.0f}, {-5.9f, 0.5f, 0.30f, {0.22f, 0.26f, 0.13f}, 0.9f, 2.1f},
    {-5.0f, 1.7f, 0.42f, {0.20f, 0.25f, 0.12f}, 1.7f, 4.0f}, {-3.7f, 0.9f, 0.34f, {0.23f, 0.25f, 0.16f}, 1.1f, 1.2f},
    {-2.6f, 1.9f, 0.40f, {0.21f, 0.25f, 0.14f}, 0.8f, 3.3f}, {-1.4f, 0.7f, 0.28f, {0.19f, 0.24f, 0.11f}, 1.5f, 5.2f},
    {1.6f, 1.2f, 0.36f, {0.22f, 0.25f, 0.14f}, 1.2f, 0.7f},  {3.2f, 2.0f, 0.44f, {0.21f, 0.25f, 0.13f}, 1.0f, 2.8f},
    {4.9f, 1.0f, 0.34f, {0.22f, 0.26f, 0.14f}, 1.4f, 4.6f},
};

inline const Uniforms &uniformsOf(const g3::SpanArgs &a) { return *(const Uniforms *)a.user; }
inline Uniforms &uniformsOf(const g3::VertexShaderContext &ctx) { return *(Uniforms *)ctx.user; }

// The breeze, 0..1: 1/f noise, octaves of value noise of equal amplitude from
// a period of 16 seconds to 1 (equal power per octave is what makes the
// spectrum fall as 1/f), around 0.5
float breeze(float t, uint32_t seed) {
  float sum = 0, f = 1.0f / 16;
  for (int k = 0; k < 5; k++, f *= 2) sum += g2::valueNoise(t * f, (float)(k * 13), seed);
  return clamp01((sum * 0.2f - 0.5f) * 2.6f + 0.5f);
}

// Put the mesh of a node of the model with a material of the scene
void put(g3::Graphics3D &r, const g3::Node &node, const g3::Material &mat) {
  const g3::Mesh &mesh = *node.mesh;
  for (int i = 0; i < mesh.primitiveCount; i++) {
    g3::Primitive p = mesh.primitives[i];
    p.material = &mat;
    r.putPrimitive(p);
  }
}

// The matrix that puts the origin at `at` and +Y along the unit vector `axis`
mat4f standingOn(const vec3f &at, const vec3f &axis) {
  const vec3f x = unit(cross(axis, std::fabs(axis.z) < 0.9f ? vec3f{0, 0, 1} : vec3f{1, 0, 0}));
  const vec3f z = cross(x, axis);
  mat4f m = mat4f::identity();
  m.m[0] = x.x, m.m[1] = x.y, m.m[2] = x.z;
  m.m[4] = axis.x, m.m[5] = axis.y, m.m[6] = axis.z;
  m.m[8] = z.x, m.m[9] = z.y, m.m[10] = z.z;
  m.m[12] = at.x, m.m[13] = at.y, m.m[14] = at.z;
  return m;
}

// a * b of two matrices without perspective (rows 0, 0, 0, 1): a third of
// the products of the general one, which count where float is a library call
mat4f placed(const mat4f &a, const mat4f &b) {
  mat4f r;
  for (int col = 0; col < 4; col++) {
    const float x = b.m[col * 4], y = b.m[col * 4 + 1], z = b.m[col * 4 + 2];
    for (int row = 0; row < 3; row++) {
      r.m[col * 4 + row] = a.m[row] * x + a.m[4 + row] * y + a.m[8 + row] * z + (col == 3 ? a.m[12 + row] : 0.0f);
    }
    r.m[col * 4 + 3] = col == 3 ? 1.0f : 0.0f;
  }
  return r;
}
// The cosine and the sine of an angle as wave() has them (to about 0.001)
struct Turn {
  float c, s;
  explicit Turn(float angle) : c(wave(angle + PI / 2)), s(wave(angle)) {}
};

// 1 / n for the steps between two knots of a span
constexpr int32_t RECIPROCAL[9] = {0, 65536, 32768, 21845, 16384, 13107, 10923, 9362, 8192};

// ---------------------------------------------------------------------------
// The garden: a small picture, enlarged without edges. Its texels are blended
// every 8 pixels and the colors run straight in between, which is all the
// same for a picture that is 10 pixels per texel and more; the dither hides
// the steps of 16 bits.

void gardenSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  const g2::Texture &tex = *a.texture;
  const int maskX = tex.width - 1, maskY = tex.height - 1;
  // The trees move a little
  const int sway = u.sine[(int)(u.time * 23.0f + (float)a.screenY * 0.4f) & 255] >> 3;
  auto knot = [&](int i, int32_t c[3]) {
    // 24.8 texels, the middle of a texel being its own color
    const int32_t s = (g3::SpanArgs::step(a.u, a.du, i) >> 8) - 128 + sway;
    const int32_t t = (g3::SpanArgs::step(a.v, a.dv, i) >> 8) - 128;
    const int x0 = (s >> 8) & maskX, y0 = (t >> 8) & maskY;
    const int x1 = x0 < maskX ? x0 + 1 : x0, y1 = y0 < maskY ? y0 + 1 : y0;
    const int fx = s & 255, fy = t & 255;
    const uint16_t *top = (const uint16_t *)((const uint8_t *)tex.pixels + (size_t)y0 * tex.stride);
    const uint16_t *bottom = (const uint16_t *)((const uint8_t *)tex.pixels + (size_t)y1 * tex.stride);
    const uint32_t p00 = g2::bswap16(top[x0]), p10 = g2::bswap16(top[x1]);
    const uint32_t p01 = g2::bswap16(bottom[x0]), p11 = g2::bswap16(bottom[x1]);
    auto blend = [&](int shift, int mask) {
      const int a0 = (int)(p00 >> shift) & mask, b0 = (int)(p10 >> shift) & mask;
      const int a1 = (int)(p01 >> shift) & mask, b1 = (int)(p11 >> shift) & mask;
      const int up = a0 * 256 + (b0 - a0) * fx, down = a1 * 256 + (b1 - a1) * fx;
      return up * 256 + (down - up) * fy;  // the field << 16
    };
    c[0] = blend(11, 31), c[1] = blend(5, 63), c[2] = blend(0, 31);
  };
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  constexpr int RUN = 8;
  int32_t c[3], end[3];
  knot(0, c);
  for (int i = 0; i < a.n; i += RUN) {
    const int n = std::min(RUN, a.n - i);
    knot(i + n, end);
    // (the fields are below 2^22, and a step times RECIPROCAL >> 4 in 32 bits)
    const int32_t k = RECIPROCAL[n] >> 4;
    const int32_t dr = ((end[0] - c[0]) >> 4) * k >> 8, dg = ((end[1] - c[1]) >> 4) * k >> 8;
    const int32_t db = ((end[2] - c[2]) >> 4) * k >> 8;
    for (int j = 0; j < n; j++) {
      row.put(i + j, dither.pack(i + j, (uint32_t)c[0], (uint32_t)c[1], (uint32_t)c[2]));
      c[0] += dr, c[1] += dg, c[2] += db;
    }
    c[0] = end[0], c[1] = end[1], c[2] = end[2];
  }
}

// ---------------------------------------------------------------------------
// The sill: white paint in the sun. Its texture coordinates are the place on
// it, so the shadows are formulas: what stands between a point and the sun
// is found where the ray back to the sun passes the window (the frame's
// bars), by the distance to the pot's shadow, a capsule, and in the round
// blots of the groups of leaves, which move with them.

// (In the shaders' numbers, like the vertex shaders: no float operation per
// point where the library works in fixed point.)

// 0..1 for d from -0.5 to 0.5
inline scalar edge(scalar d) { return d < -0.5_s ? 0_s : (d > 0.5_s ? 1_s : d + 0.5_s); }

// What of the plant can shade the points of a span: found once for the span,
// so that most points have little to ask
struct SillShade {
  const PlantByTheWindow::Blob *blobs[PlantByTheWindow::UMBRELLA_MAX];
  int blobCount;
  bool pot;
};

inline scalar sunOnSill(const Uniforms &u, const SillShade &shade, scalar x, scalar z) {
  // Where the ray to the sun passes the plane of the window's frame. The
  // shadow of an edge gets softer the farther it falls.
  const scalar back = z - scalar(M::BAR_FRONT);
  const scalar xw = x - back * scalar(SUNLIGHT.x / SUNLIGHT.z), yw = back * scalar(-SUNLIGHT.y / SUNLIGHT.z);
  const scalar sharp = inverse(0.006_s + back * 0.05_s);
  scalar sun = edge((yw - scalar(M::RAIL_HEIGHT)) * sharp);
  sun *= edge((absolute(xw - scalar(M::MULLION_X)) - scalar(M::BAR * 0.5f)) * sharp);
  sun *= edge((xw - scalar(M::WINDOW_LEFT + M::BAR)) * sharp) * edge((scalar(M::WINDOW_RIGHT - M::BAR) - xw) * sharp);
  // The leaves
  if (shade.blobCount > 0) {
    scalar dark = 0;
    for (int i = 0; i < shade.blobCount; i++) {
      const PlantByTheWindow::Blob &b = *shade.blobs[i];
      const scalar bx = x - b.x, bz = z - b.z;
      const scalar f = 1_s - (bx * bx + bz * bz) * b.invR2;
      if (f > 0) dark += f * f;
    }
    sun *= 1_s - smaller(dark * 1.1_s, 0.82_s);
  }
  if (!shade.pot) return sun;
  // The pot: its shadow reaches as far as it is high
  constexpr float AX = M::POT_HEIGHT * SHADOW_X, AZ = M::POT_HEIGHT * SHADOW_Z;
  constexpr float INV_LENGTH2 = 1.0f / (AX * AX + AZ * AZ);
  const scalar px = x - u.potX, pz = z - u.potZ;
  const scalar along = clamp01((px * scalar(AX) + pz * scalar(AZ)) * scalar(INV_LENGTH2));
  const scalar dx = px - scalar(AX) * along, dz = pz - scalar(AZ) * along;
  const scalar d2 = dx * dx + dz * dz;
  constexpr float R = 0.5f * (M::POT_RIM_RADIUS + M::SAUCER_RADIUS);
  if (d2 < scalar((R + 0.02f) * (R + 0.02f))) sun *= edge((squareRoot(d2) - scalar(R)) * 70_s);
  // Around the saucer's foot it is darker than open shade: -0.35 there
  const scalar around = 1_s - (px * px + pz * pz) * scalar(1.0f / (POT_REACH * POT_REACH));
  return around > 0 ? sun - 0.35_s * around * around : sun;
}

void sillSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // (16.16 texture units to meters)
  auto meters = [](int32_t uv) { return fromQ16(uv) * scalar(1.0f / M::SILL_UV_PER_METER); };
  // The part of the sill the span crosses, and what shades it
  const scalar xa = meters(a.u), za = meters(a.v);
  const scalar xb = meters(g3::SpanArgs::step(a.u, a.du, a.n));
  const scalar zb = meters(g3::SpanArgs::step(a.v, a.dv, a.n));
  const scalar xMin = smaller(xa, xb), xMax = larger(xa, xb), zMin = smaller(za, zb), zMax = larger(za, zb);
  auto distance2 = [&](scalar x, scalar z) {  // from the part to a point
    const scalar dx = larger(larger(xMin - x, x - xMax), 0_s), dz = larger(larger(zMin - z, z - zMax), 0_s);
    return dx * dx + dz * dz;
  };
  SillShade shade;
  shade.blobCount = 0;
  for (int i = 0; i < u.blobCount; i++) {
    const PlantByTheWindow::Blob &b = u.blobs[i];
    if (distance2(b.x, b.z) * b.invR2 < 1) shade.blobs[shade.blobCount++] = &b;
  }
  shade.pot = distance2(u.potX, u.potZ) < scalar(POT_SHADE_REACH * POT_SHADE_REACH);

  // The color of a point: from the deep shade at the pot's foot (-0.35) over
  // open shade (0), bluish, to the warm white in the sun (1)
  struct Color {
    int32_t r, g, b;  // as the fields of RGB565 << 16
  };
  auto knot = [&](int i) {
    const scalar x = meters(g3::SpanArgs::step(a.u, a.du, i)), z = meters(g3::SpanArgs::step(a.v, a.dv, i));
    const scalar sun = sunOnSill(u, shade, x, z);
    if (sun < 0) {
      const int v = floorInt(larger(90_s * (1_s + sun * scalar(1.0f / 0.35f)), 0_s));
      return Color{(int32_t)toField5(100 + v), (int32_t)toField6(108 + v), (int32_t)toField5(134 + v)};
    }
    const int w = floorInt(sun * 256);
    return Color{(int32_t)toField5(190 + (w * 65 >> 8)), (int32_t)toField6(198 + (w * 54 >> 8)),
                 (int32_t)toField5(224 + (w * 16 >> 8))};
  };
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  auto fill = [&](int i, int n, Color c, const Color &end) {  // n pixels from i, c .. end
    const int32_t k = RECIPROCAL[n] >> 4;
    const int32_t dr = ((end.r - c.r) >> 4) * k >> 8, dg = ((end.g - c.g) >> 4) * k >> 8;
    const int32_t db = ((end.b - c.b) >> 4) * k >> 8;
    for (int j = 0; j < n; j++) {
      row.put(i + j, dither.pack(i + j, (uint32_t)c.r, (uint32_t)c.g, (uint32_t)c.b));
      c.r += dr, c.g += dg, c.b += db;
    }
  };
  // It is worked out every 8 pixels, in the same columns on every row, and
  // runs straight in between; where that crosses the edge of a shadow, for
  // every pixel, or the edge would be ragged
  constexpr int RUN = 8;
  constexpr int32_t EDGE = 5 << 16;  // of green's 63
  Color level = knot(0);
  for (int i = 0, n; i < a.n; i += n) {
    n = std::min(RUN - ((a.screenX + i) & (RUN - 1)), a.n - i);
    const Color end = knot(i + n);
    const int32_t change = end.g - level.g;
    if (n > 1 && (change > EDGE || change < -EDGE)) {
      for (int j = 1; j <= n; j++) {
        const Color next = j == n ? end : knot(i + j);
        fill(i + j - 1, 1, level, next);
        level = next;
      }
    } else {
      fill(i, n, level, end);
    }
    level = end;
  }
}

// ---------------------------------------------------------------------------
// The pot: terracotta. The vertex shader sends the light and the texture
// coordinates as the three channels of the color (an untextured, shaded
// triangle is the smallest that carries three values), and the span shader
// looks the clay up itself.

void clayVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const vec3s n = ctx.viewNormal(in.normal);
  // The sun, the sky through the window, the room, and the white sill below
  const scalar sun = larger(0_s, dot(n, u.sun));
  const scalar sky = 0.5_s + 0.5_s * dot(n, u.window);
  const scalar below = 0.5_s - 0.5_s * dot(n, u.up);
  const scalar low = clamp01(1_s - in.position.y * scalar(1.0f / M::POT_HEIGHT));
  const scalar shade = byteToUnit(g2::colorR(in.color));
  const scalar light = (0.34_s + 0.26_s * sky + 0.30_s * below * low) * shade + 0.72_s * sun;
  out.color = {light * 0.8_s, in.uv.x * 0.5_s, in.uv.y};
}

void claySpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  const g2::Texture &tex = *u.clay;  // 64 x 32, RGB565_SWAPPED
  const uint16_t *texels = (const uint16_t *)tex.pixels;
  Row16 row(a);
  int32_t light = a.r, s = a.g, t = a.b;
  for (int i = 0; i < a.n; i++) {
    // (s: 255 is twice around, 128 texels; t: 255 is the 32 rows)
    const uint32_t p = g2::bswap16(texels[(((t >> 19) & 31) << 6) | ((s >> 17) & 63)]);
    const int k = (light >> 16) * 5;  // 1020 is the clay's own color
    int r = (int)(p >> 11) * k >> 7, g = (int)((p >> 5) & 63) * k >> 8, b = (int)(p & 31) * k >> 7;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    row.put(i, (uint16_t)(r >> 3 << 11 | g >> 2 << 5 | b >> 3));  // (the clay is rough enough without a dither)
    light += a.dr, s += a.dg, t += a.db;
  }
}

// ---------------------------------------------------------------------------
// The leaves: thick and glossy. A leaf is lit from both sides: on the side
// the sun shines on it is green by how it faces the sun; on the other side
// the sun comes through it, yellower. That makes the place on a ramp of
// colors, and on top comes the gloss: the mirror image of the sun and, at a
// flat angle, of the sky. All of it is done for the vertices (there are many
// leaves and they are small, so their spans are drawn the standard way, in
// the colors that the vertex shader leaves). The midrib is a line over it,
// which putPlant() colors by the same light.

// The light on a leaf with the normal n, seen from toEye, in any space that
// sun and window are in: the place on the ramp, and the gloss
// (for the scene's floats, which shade the midribs, and for the vertex
// shader's numbers: V is vec3f or vec3s)
template <typename S>
struct LeafLight {
  S tone, gloss;
};
template <typename V>
inline auto leafLight(V n, const V &toEye, const V &sun, const V &window) {
  using S = decltype(n.x);
  S facing = dot(n, toEye);
  if (facing < S(0)) n = -n, facing = -facing;  // the side that shows
  const S lit = dot(n, sun);
  const S sky = S(0.5f) + S(0.5f) * dot(n, window);
  LeafLight<S> l = {S(0), S(0)};
  if (lit >= S(0)) {
    l.tone = S(0.20f) + S(0.20f) * sky + S(0.34f) * lit;
    // The sun's image: where the normal is halfway between it and the eye
    const S half = larger(S(0), dot(n, unit(sun + toEye)));
    const S h2 = half * half, h8 = h2 * h2 * h2 * h2;
    l.gloss = h8 * h8 * h8 * S(0.65f);
  } else {
    // Through the leaf, more so against the light
    const S against = larger(S(0), -dot(toEye, sun));
    l.tone = S(0.30f) + S(0.12f) * sky - lit * (S(0.40f) + S(0.30f) * against);
  }
  // The sky's image at a flat angle, if the mirrored line of sight goes to the window
  const S flat = S(1) - facing;
  const S mirrored = dot(n, window) * S(2) * facing - dot(toEye, window);
  l.gloss = smaller(l.gloss + flat * flat * flat * clamp01(S(0.3f) + mirrored) * S(0.50f), S(1));
  return l;
}

void leafVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const vec3s p = ctx.viewPosition(in.position);
  const LeafLight<scalar> l = leafLight(ctx.viewNormal(in.normal), unit(-p), u.sun, u.window);
  const uint32_t c = u.leafRamp[floorInt(clamp01(l.tone + u.leafTone) * 63_s)];
  const vec3s green = {byteToUnit((int)(c >> 16)), byteToUnit((int)(c >> 8 & 255)), byteToUnit((int)(c & 255))};
  // The gloss: towards the pale blue of the sky
  out.color = green + (vec3s{0.925_s, 0.965_s, 1_s} - green) * l.gloss;
}

// ---------------------------------------------------------------------------
// Drops of water on the leaves: billboards, a square that faces the viewer
// over the drop's middle, brought forward by its radius so that its own leaf
// does not cut it, added to what is behind (BlendMode::ADD). The span shader
// paints a small glass ball, coarsely: a light ring around it, the sun's image
// towards the half vector (in the view's own x and y) with a glow around it,
// and the light gathered on the opposite side, inside the ring; the rest lets
// the leaf through. The vertex shader sends where the image is and how much
// sun the leaf gets in the color.

void dropVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  out.position = u.dropAt;
  out.viewOffset = {in.position.x * u.dropSize, in.position.y * u.dropSize, u.dropSize};
  const vec3s p = ctx.viewPosition(u.dropAt);
  const vec3s h = unit(u.sun + unit(-p));
  const scalar sun = clamp01(dot(ctx.viewNormal({0, 1, 0}), u.sun) * 1.6_s + 0.25_s);
  out.color = {0.5_s + 0.35_s * h.x, 0.5_s + 0.35_s * h.y, sun};
}

void dropSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  constexpr uint32_t FIELDS = 0x07e0f81f;  // as in laceSpan()
  // The ring is as wide in pixels as on drops of twice the size: from 0.48
  // of the radius out (squared, in 1/256 of the radius)
  constexpr int32_t RING_IN2 = 15250;
  // In 1/256 of the radius: the sun's image, up and to the right of the
  // middle and moved by the half vector, and the light gathered opposite
  const int32_t ix = 56 + (((a.r >> 16) - 128) >> 1), iy = 56 + (((a.g >> 16) - 128) >> 1);
  const int32_t gx = -ix * 3 / 2, gy = -iy * 3 / 2;
  const uint32_t sun = (uint32_t)(a.b >> 16);  // 0..255
  // Of 32
  const uint32_t ring = 10 + (sun * 10 >> 8), gather = 3 + (sun * 6 >> 8);
  const uint32_t image = 14 + (sun * 18 >> 8), glow = 6 + (sun * 10 >> 8);
  Row16 row(a);
  int32_t x = a.u, y = a.v;
  for (int i = 0; i < a.n; i++, x += a.du, y += a.dv) {
    const int32_t px = x >> 8, py = y >> 8;
    const int32_t r2 = px * px + py * py;
    if (r2 >= 65536) continue;
    const int32_t qx = px - ix, qy = py - iy, q2 = qx * qx + qy * qy;
    uint32_t k;
    if (q2 < 2500) {
      k = image;  // the image itself
    } else if (r2 > RING_IN2) {
      k = ring * (uint32_t)(r2 - RING_IN2) * 19 >> 20;  // the ring, light at the edge
    } else if (q2 < 10000) {
      k = glow * (uint32_t)(10000 - q2) >> 13;  // fading around it
    } else {
      const int32_t cx = px - gx, cy = py - gy;
      if (cx * cx + cy * cy >= 5000) continue;
      k = gather;
    }
    if (k == 0) continue;
    uint32_t d = row.get(i);
    d = (d | d << 16) & FIELDS;
    // Add white times k / 32, each field saturated
    const uint32_t sum = d + ((FIELDS * k >> 5) & FIELDS);
    const uint32_t cb = sum & 0x00010020, cg = sum & 0x08000000;
    d = (sum | (cb - (cb >> 5)) | (cg - (cg >> 6))) & FIELDS;
    row.put(i, (uint16_t)(d | d >> 16));
  }
}

// ---------------------------------------------------------------------------
// The lace curtains. The vertex shader blows the hanging sheet into the room,
// more the lower, in two waves that travel down and across it, and lights it:
// brightly where the sun reaches it through the window. The span shader
// makes the cloth: how dense it is comes from the picture of the lace times
// what the pleats do, which is a table over the place across the cloth: where
// a pleat turns away the threads stand closer, and its flanks are lighter and
// darker. The picture is no texture but an array of 4 bits a texel (the
// model's LACE: a quarter of an ARGB4444 texture, all of it thread), which
// the shader reads by the texture coordinates of an untextured material
// (ShaderFlags::UV, 64.0 = a repeat). Far away it reads a smaller copy, so
// that the lace does not glitter. Nothing of it is opaque, so the material
// blends (BlendMode::ALPHA) and the shader reads what is behind.

void laceVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const scalar across = byteToUnit(g2::colorR(in.color)), down = byteToUnit(g2::colorG(in.color));
  const bool right = in.position.x > scalar(POT_X);  // which half
  const scalar phase = right ? 0_s : 2.4_s;
  const scalar w1 = wave(u.vsTime * 1.15_s - down * 2.8_s + across * 2.1_s + phase);
  const scalar w2 = wave(u.vsTime * 2.05_s - down * 4.6_s - across * 3.3_s + phase * 1.7_s);
  // Loose at the hem, held at the top
  const scalar loose = down * squareRoot(down);
  const scalar push = loose * (0.020_s + 0.115_s * u.gust) * (1_s + 0.55_s * w1 + 0.22_s * w2);
  // Away from the window, and from the wall each half hangs before
  const vec3s p = {in.position.x + push * (right ? -0.55_s : 0.45_s), in.position.y + push * 0.18_s,
                   in.position.z + push};
  out.position = p;
  // The sun reaches the cloth where the way back to it leads through the
  // window; elsewhere it has the light of the sky, more where a wave turns
  // it to the window
  const scalar xw = p.x - p.z * scalar(SUNLIGHT.x / SUNLIGHT.z), yw = p.y + p.z * scalar(-SUNLIGHT.y / SUNLIGHT.z);
  const scalar sun = clamp01((scalar(M::WINDOW_TOP - M::BAR) - yw) * 2.5_s) *
                     clamp01((xw - scalar(M::WINDOW_LEFT)) * 6_s) * clamp01((scalar(M::WINDOW_RIGHT) - xw) * 6_s);
  const scalar turned = wave(u.vsTime * 1.15_s - down * 2.8_s + across * 2.1_s + phase + 1.3_s);
  const scalar light = 0.72_s + 0.10_s * loose * turned + 0.24_s * sun;
  out.color = {light, light, light};
  // 64 times the mesh's (1.0 = a repeat): the gradients of a span's
  // coordinates are whole steps of their format, and at 1.0 a repeat a step
  // a pixel is so much of a texel that the pattern jumped as the view moved
  out.uv = {in.uv.x * 64_s, in.uv.y * 64_s};
}

void laceSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // The lace of 128 x 128 texels or its copy of 64 or 32: by the texels a
  // pixel passes (s and t: 64 << 16 a repeat, 1 << 15 a texel of the largest)
  static_assert(M::LACE_SIZE == 128, "the shifts below");
  const int32_t pace = a.du < 0 ? -a.du : a.du;
  const int level = pace < 0x380 * 64 ? 0 : (pace < 0x700 * 64 ? 1 : 2);
  const int mask = 127 >> level, shift = 15 + level, rowShift = 6 - level;  // (64 bytes a row, 32, 16)
  const uint8_t *texels = M::LACE + (level == 0 ? 0 : (level == 1 ? 128 * 64 : 128 * 64 + 64 * 32));
  // The weave shows as a grain of the density: 0..3 of 32
  const uint8_t *bayer = &BAYER[(a.screenY & 3) * 4];
  const uint8_t grain[4] = {(uint8_t)(bayer[a.screenX & 3] >> 2), (uint8_t)(bayer[(a.screenX + 1) & 3] >> 2),
                            (uint8_t)(bayer[(a.screenX + 2) & 3] >> 2), (uint8_t)(bayer[(a.screenX + 3) & 3] >> 2)};
  // Red and blue, and green 16 bits higher, are blended in one go
  constexpr uint32_t FIELDS = 0x07e0f81f;
  Row16 row(a);
  int32_t s = a.u, t = a.v, light = a.r;
  for (int i = 0; i < a.n; i++) {
    const int x = (s >> shift) & mask;
    const uint32_t thread = texels[(((t >> shift) & mask) << rowShift) | (x >> 1)] >> ((x & 1) << 2) & 15;
    // (230 texels of cloth are once through the table)
    const uint32_t pleat = u.pleats[(((s >> 7) * 285) >> 16) & 255];
    const uint32_t alpha = ((thread * (pleat >> 8) * 30) >> 12) + grain[i & 3];  // 0..31 of 32
    const uint32_t cloth = u.laceColors[((pleat & 255) * (uint32_t)(light >> 16)) >> 11];
    uint32_t d = row.get(i);
    d = (d | d << 16) & FIELDS;
    d = (d + (((cloth - d) * alpha) >> 5)) & FIELDS;
    row.put(i, (uint16_t)(d | d >> 16));
    s += a.du, t += a.dv, light += a.dr;
  }
}

// ---------------------------------------------------------------------------
// Vertex shaders without a span shader

// Uniforms::tint times the mesh's own colors (white in the middle of a spot)
void tintVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  out.color = uniformsOf(ctx).tint * byteToUnit(g2::colorR(in.color));
}

// A glint: the star faces the viewer, as large as Uniforms::glint says, in
// Uniforms::tint times the mesh's own colors (white in the middle)
void glintVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  out.position = {0, 0, 0};
  out.viewOffset = {in.position.x * u.glint, in.position.y * u.glint, 0};
  const scalar k = byteToUnit(g2::colorR(in.color));
  out.color = u.tint * k;
}

}  // namespace

// ---------------------------------------------------------------------------

void PlantByTheWindow::start(int width, int height, int take) {
  width_ = width, height_ = height, take_ = take;
  Uniforms &u = u_;
  u.potX = scalar(POT_X), u.potZ = scalar(POT_Z);

  // Tables
  for (int i = 0; i < 256; i++) u.sine[i] = (int8_t)(std::sin((float)i * (2 * PI / 256)) * 127.0f);
  // The leaves' colors, from the shade over the lit green to the light that
  // comes through
  constexpr uint32_t STOPS[] = {rgb(8, 30, 16), rgb(20, 62, 26), rgb(42, 104, 34), rgb(84, 150, 40),
                                rgb(142, 192, 52), rgb(196, 224, 84), rgb(232, 244, 140)};
  constexpr int LAST = sizeof(STOPS) / sizeof(STOPS[0]) - 1;
  for (int i = 0; i < 64; i++) {
    const float at = (float)i * (1.0f / 63) * LAST;
    const int k = std::min((int)at, LAST - 1);
    u.leafRamp[i] = mixRgb(STOPS[k], STOPS[k + 1], at - k);
  }
  // Across the pleats, three of different sizes in the table: the cloth is
  // seen flat on a pleat's crest and in its trough and on edge in between,
  // where it is the densest; one flank is turned to the light
  for (int i = 0; i < 256; i++) {
    const float phase = (float)i * (2 * PI / 256);
    const float slope = std::cos(phase) + 0.9f * std::cos(2 * phase + 1.3f) + 0.9f * std::cos(3 * phase + 0.4f);
    const float onEdge = slope * slope * (1.0f / 4.0f);
    const float dense = 0.56f + 0.44f * onEdge / (0.45f + onEdge);
    const float lit = 0.74f + 0.26f * std::max(-1.0f, std::min(1.0f, slope * 0.6f));
    u.pleats[i] = (uint16_t)((int)(255.0f * dense) << 8 | (int)(255.0f * lit));
  }
  // The cloth: from a pale blue gray in the pleats to white
  for (int i = 0; i < 32; i++) {
    const uint32_t c = toRgb565(176 + i * 79 / 31, 184 + i * 71 / 31, 206 + i * 49 / 31, 0, 0);
    u.laceColors[i] = (c | c << 16) & 0x07e0f81f;
  }

  // Shaders and materials
  const g3::Material &garden = *M::node_Garden.mesh->primitives[0].material;
  u.clay = M::node_Pot.mesh->primitives[0].material->texture;
  gardenShader_ = {nullptr, gardenSpan, &u_, 0};
  sillShader_ = {nullptr, sillSpan, &u_, g3::ShaderFlags::UV};
  clayShader_ = {clayVertex, claySpan, &u_, 0};
  leafShader_ = {leafVertex, nullptr, &u_, 0};
  laceShader_ = {laceVertex, laceSpan, &u_, g3::ShaderFlags::UV};
  dropShader_ = {dropVertex, dropSpan, &u_, g3::ShaderFlags::UV};
  tintShader_ = {tintVertex, nullptr, &u_, 0};
  glintShader_ = {glintVertex, nullptr, &u_, 0};
  const g3::colorf white = {1, 1, 1, 1};
  using g3::BlendMode;
  namespace F = g3::MaterialFlags;
  gardenMat_ = {white, white, garden.texture, BlendMode::NONE, 0, 0, 0, F::TEXTURE | F::DOUBLE_SIDED, &gardenShader_};
  sillMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &sillShader_};
  clayMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &clayShader_};
  leafMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::DOUBLE_SIDED, &leafShader_};
  laceMat_ = {white, white, nullptr, BlendMode::ALPHA, 0, 0, 0, F::DOUBLE_SIDED, &laceShader_};
  spotMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::DOUBLE_SIDED, &tintShader_};
  glintMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::DOUBLE_SIDED, &glintShader_};
  dropMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::DOUBLE_SIDED, &dropShader_};
  // The midribs (lines, unlit): paler than the leaf in the same light
  for (int i = 0; i < MIDRIB_SHADES; i++) {
    const uint32_t c = mixRgb(u.leafRamp[std::min(63, i * 63 / (MIDRIB_SHADES - 1) + 8)], rgb(226, 238, 168), 0.35f);
    const g3::colorf rib = {(float)(c >> 16) * (1.0f / 255), (float)(c >> 8 & 255) * (1.0f / 255),
                            (float)(c & 255) * (1.0f / 255), 1};
    midribMats_[i] = {rib, rib, nullptr, BlendMode::NONE, 0, 0, 0, 0, nullptr};
  }
  dustMat_ = {{1.0f, 0.96f, 0.84f, 1.0f}, white, nullptr, BlendMode::ADD, 0, 0, 0, F::VERTEX_COLOR, nullptr};
  dustBuffer_ = {DUST_COUNT, dust_};
}

void PlantByTheWindow::putGarden(g3::Graphics3D &r) {
  put(r, M::node_Garden, gardenMat_);
  // Spots of light between the leaves of the trees, coming and going
  for (const Spot &s : SPOTS) {
    const float k = 0.5f + 0.5f * wave(u_.time * s.rate + s.phase);
    u_.tint = toVec3s(s.color * (0.35f + 0.65f * k * k));
    r.pushState();
    r.translate(s.x, s.y, M::GARDEN_Z + 0.05f);
    r.scale(s.radius, s.radius, 1);
    put(r, M::node_Hexagon, spotMat_);
    r.popState();
  }
}

void PlantByTheWindow::putPlant(g3::Graphics3D &r) {
  Uniforms &u = u_;
  const float t = u.time;
  const vec3f potAt = {POT_X, 0, POT_Z};
  r.pushState();
  r.translate(potAt.x, potAt.y, potAt.z);
  put(r, M::node_Pot, clayMat_);
  r.putNode(M::node_Soil);
  // (the stems and stalks are lit the standard way)
  r.putNode(M::node_Trunk);
  r.popState();

  u.blobCount = 0;
  glintCount_ = 0;
  for (int i = 0; i < UMBRELLA_COUNT; i++) {
    const Umbrella &d = UMBRELLAS[i];
    // The breeze reaches the plant a little after the curtains, each stalk at
    // its own time and with eddies of its own. It pushes the stalk into the
    // room by the square of its speed; the stalk swings slowly about where it
    // is pushed to, more the stronger it is pushed.
    const float wind = 0.8f * breeze(t - 0.35f - 0.07f * (float)i, 1) + 0.2f * breeze(t, 40 + (uint32_t)i);
    const float push = wind * wind;
    const float swing = wave(t * 1.05f + (float)i * 1.7f), swing2 = wave(t * 0.68f + (float)i * 2.9f + 1.0f);
    const float give = 0.02f + 0.20f * push;
    const Turn yaw(d.yaw), rise(d.rise);
    const vec3f dir = unit(vec3f{yaw.c * rise.c + give * (0.30f + 0.25f * swing2), rise.s,
                                 yaw.s * rise.c + give * (0.95f + 0.30f * swing)});
    const vec3f tip = d.base + dir * d.length;
    r.pushState();
    r.transform(standingOn(potAt + d.base, dir));
    r.scale(STALK_RADIUS, d.length, STALK_RADIUS);
    r.putNode(M::node_Petiole);
    r.popState();

    // The leaflets stand around the stalk's end like the ribs of an umbrella
    // that leans the way the stalk points. Their matrices are made here, so
    // that the glints can be put where their drops are, in a later layer.
    const vec3f axis = unit(vec3f{dir.x * 0.55f, 1.0f, dir.z * 0.55f});
    const mat4f umbrella = standingOn(potAt + tip, axis);
    for (int j = 0; j < d.leaflets; j++) {
      const uint32_t h = g2::hash32((uint32_t)(i * 16 + j + 1));
      const float around = ((float)j + 0.35f * (float)(h & 255) * (1.0f / 255)) * (2 * PI / (float)d.leaflets) + (float)i;
      // Each flutters in the breeze, in its own time
      const float flutter = (0.01f + 0.08f * push) * wave(t * 5.0f + (float)(h >> 8 & 63)) +
                            0.03f * push * wave(t * 21.0f + (float)(h >> 14 & 63));
      const float droop = d.droop + 0.20f * ((float)(h >> 16 & 255) * (1.0f / 255) - 0.5f) + flutter;
      const float size = d.leafLength * (0.86f + 0.24f * (float)(h >> 24) * (1.0f / 255));
      // Turned about the umbrella's axis (y), drooping (about x), 1 cm out
      // from the axis, and of its size: written out, not as the product of
      // the four matrices
      const Turn ar(around), dr(droop);
      mat4f local = mat4f::identity();
      local.m[0] = ar.c * size, local.m[2] = -ar.s * size;
      local.m[4] = ar.s * dr.s * size, local.m[5] = dr.c * size, local.m[6] = ar.c * dr.s * size;
      const vec3f out = {ar.s * dr.c, -dr.s, ar.c * dr.c};
      local.m[8] = out.x * size, local.m[9] = out.y * size, local.m[10] = out.z * size;
      local.m[12] = out.x * 0.010f, local.m[13] = out.y * 0.010f, local.m[14] = out.z * 0.010f;
      const mat4f leaf = placed(umbrella, local);
      r.pushState();
      r.transform(leaf);
      const float leafTone = d.tone + 0.06f * ((float)(h >> 4 & 15) * (1.0f / 15) - 0.5f);
      u.leafTone = toScalar(leafTone);
      put(r, M::node_Leaflet, leafMat_);

      // The midrib, in the light of the leaf's middle
      const vec3f middle = leaf.transformPoint({0, leafletY(0.5f), 0.5f});
      const vec3f normal = unit(leaf.transformDir({0, 1, 0}));
      const vec3f toEye = unit(eye_ - middle);
      const LeafLight<float> light = leafLight(normal, toEye, -SUNLIGHT, vec3f{0, 0, -1});
      const int shade = (int)(clamp01(light.tone + leafTone) * (float)(MIDRIB_SHADES - 1) + 0.5f);
      r.setDepthBias(-0.001f);
      const g3::Primitive midrib = {g3::PrimitiveType::LINES, 0, 6, &MIDRIB_BUFFER, MIDRIB_INDICES, &midribMats_[shade]};
      r.putPrimitive(midrib);

      // Drops of water on it, and the glints of the sun in some of them: each
      // has a direction of its own that the light comes back in, so they light
      // up one after another as the leaves and the camera move
      const int set = (int)((h >> 12) % DROP_SET_COUNT);
      for (int k = 0; k < DROP_COUNTS[set]; k++) {
        const int place = DROP_SETS[set][k];
        const DropPlace &at = DROP_PLACES[place];
        u.dropAt = toVec3s({at.x, leafletY(at.z) + 0.006f, at.z});
        u.dropSize = toScalar(at.radius * size);
        const g3::Primitive drop = {g3::PrimitiveType::TRIANGLES, 0, 6, &BILLBOARD_BUFFER, BILLBOARD_INDICES, &dropMat_};
        r.putPrimitive(drop);
        const uint32_t g = g2::hash32(h + (uint32_t)k * 977u);
        if ((int)(g >> 28) % 5 >= GLINTING_IN_5 || glintCount_ >= GLINT_MAX || dot(normal, toEye) <= 0) continue;
        const vec3f towards = {(float)(g & 255) * (1.0f / 128) - 1.0f, (float)(g >> 8 & 255) * (1.0f / 128) - 1.0f,
                               (float)(g >> 16 & 255) * (1.0f / 128) - 1.0f};
        const float s = wave((float)(g >> 24) + t * (0.7f + 0.6f * (float)(g & 15) * (1.0f / 15)) +
                             dot(towards, eye_) * 22.0f + flutter * 30.0f);
        if (s < 0.80f) continue;
        const float k1 = (s - 0.80f) * (1.0f / 0.20f);
        glints_[glintCount_++] = {leaf.transformPoint({at.x, leafletY(at.z) + 0.012f, at.z}), k1 * k1};
      }
      r.setDepthBias(0);
      r.popState();
    }

    // Where the umbrella shades the sill
    Blob &b = u.blobs[u.blobCount++];
    const float radius = d.leafLength * 0.92f;
    b = {toScalar(POT_X + tip.x + tip.y * SHADOW_X), toScalar(POT_Z + tip.z + tip.y * SHADOW_Z),
         toScalar(1.0f / (radius * radius))};
  }
}

// The glints of the drops: added on top of everything (they need no depth:
// what adds up is the same in any order)
void PlantByTheWindow::putGlints(g3::Graphics3D &r) {
  for (int i = 0; i < glintCount_; i++) {
    const Glint &g = glints_[i];
    r.pushState();
    r.translate(g.at.x, g.at.y, g.at.z);
    u_.glint = toScalar(0.007f + 0.021f * g.bright);
    u_.tint = toVec3s(vec3f{1.0f, 0.98f, 0.90f} * (0.18f + 0.32f * g.bright));
    put(r, M::node_Star, glintMat_);
    r.popState();
  }
}

// Dust in the sunlight: points that drift and turn in and out of the light
void PlantByTheWindow::putDust(g3::Graphics3D &r) {
  const float t = u_.time;
  for (int i = 0; i < DUST_COUNT; i++) {
    const uint32_t h = g2::hash32((uint32_t)i + 401u);
    const float fx = (float)(h & 255) * (1.0f / 255), fy = (float)(h >> 8 & 255) * (1.0f / 255);
    const float fz = (float)(h >> 16 & 255) * (1.0f / 255), fp = (float)(h >> 24) * (2 * PI / 255);
    // They sink slowly and start again at the top
    float y = fy - t * (0.006f + 0.006f * fx);
    y -= (float)(int)y;
    if (y < 0) y += 1;
    dust_[i].position = {-0.35f + 1.0f * fx + 0.04f * wave(t * 0.31f + fp), 0.04f + 0.72f * y,
                         0.05f + 0.75f * fz + 0.05f * wave(t * 0.23f + fp * 2)};
    const float glow = 0.5f + 0.5f * wave(t * (0.9f + fz) + fp * 3);
    const int v = (int)(glow * glow * glow * 150.0f);
    dust_[i].color = g2::makeColor(v, v, v);
  }
  const g3::Primitive dust = {g3::PrimitiveType::POINTS, 0, DUST_COUNT, &dustBuffer_, DUST_INDICES, &dustMat_};
  r.putPrimitive(dust);
}

void PlantByTheWindow::build(g3::Graphics3D &r, float t) {
  Uniforms &u = u_;
  u.time = t;
  // The breeze comes in gusts
  u.vsTime = shaderTime(t);
  u.gust = toScalar(breeze(t, 1));

  // The camera
  const Take &take = TAKES[((take_ % TAKE_COUNT) + TAKE_COUNT) % TAKE_COUNT];
  const float k = clamp01(t * (1.0f / MOVE_SECONDS));
  eye_ = lerp(take.eye0, take.eye1, k);
  const vec3f at = lerp(take.at0, take.at1, k);
  const mat4f view = mat4f::lookAt(eye_, at, {0, 1, 0});
  u.sun = toVec3s(view.transformDir(-SUNLIGHT));
  u.window = toVec3s(view.transformDir({0, 0, -1}));
  u.up = toVec3s(view.transformDir({0, 1, 0}));

  r.beginScene();
  r.setClearColor({1, 1, 1, 1});
  r.setPerspectiveProjection(take.fov, (float)width_ / (float)height_, 0.05f, 30.0f);
  r.loadIdentity();
  r.lookAt(eye_, at);
  r.setPointSize(height_ >= 400 ? 2 : 1);
  r.disableParallelLight();
  r.disableEnvironmentLight();

  // The garden and the room: the materials of the model, which need no
  // light, and the sill. (One layer: the garden is not drawn where the room
  // hides it.)
  r.beginLayer();
  putGarden(r);
  r.putNode(M::node_Wall);
  r.putNode(M::node_Frame);
  put(r, M::node_Sill, sillMat_);

  // The plant
  r.beginLayer();
  r.enableParallelLight(SUNLIGHT, {0.70f, 0.66f, 0.52f, 1});
  r.enableEnvironmentLight({0.62f, 0.64f, 0.60f, 1});
  putPlant(r);
  r.disableParallelLight();
  r.disableEnvironmentLight();

  // The curtains hang before all of it, the farther half first, and the
  // glints are over everything
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  const bool fromRight = eye_.x > POT_X;
  put(r, fromRight ? M::node_CurtainFar : M::node_CurtainNear, laceMat_);
  put(r, fromRight ? M::node_CurtainNear : M::node_CurtainFar, laceMat_);
  putDust(r);
  putGlints(r);
  r.endScene();
}

}  // namespace demo3d
