#include "snowy_mountain.hpp"

#include <algorithm>

#include "model/snowy_mountain.hpp"
#include "model/snowy_mountain_constants.hpp"
#include "shapoco/gfx2d/noise.hpp"

namespace demo3d {

namespace {

namespace M = snowy_mountain_model;
using Uniforms = SnowyMountain::Uniforms;

// Red and blue, and green 16 bits higher: blended in one go
constexpr uint32_t FIELDS = 0x07e0f81f;
inline uint32_t spread(uint32_t rgb888) {
  // (rounded: the middle of the dither)
  const uint32_t c = toRgb565((int)(rgb888 >> 16), (int)(rgb888 >> 8 & 255), (int)(rgb888 & 255), 1, 0);
  return (c | c << 16) & FIELDS;
}
// a to b by k / 32
inline uint32_t mixFields(uint32_t a, uint32_t b, uint32_t k) { return ((a * (32 - k) + b * k) >> 5) & FIELDS; }
inline uint16_t packFields(uint32_t c) { return (uint16_t)(c | c >> 16); }

// A camera move over the time of a showing (kilometers)
struct Take {
  vec3f eye0, eye1;  // from .. to
  vec3f at0, at1;    // looking at
  float fov0, fov1;  // vertical, radians
};
constexpr float MOVE_SECONDS = 20.0f;
constexpr Take TAKES[] = {
    // Panning to the right
    {{0.00f, 0.047f, 1.00f}, {0.05f, 0.049f, 0.96f}, {-4.5f, 3.0f, -20.0f}, {1.0f, 3.0f, -20.0f}, 0.62f, 0.58f},
    // Closing in on the main peak
    {{0.00f, 0.047f, 1.00f}, {0.03f, 0.050f, 0.97f}, {-1.2f, 3.0f, -20.0f}, {-1.5f, 4.9f, -23.0f}, 0.66f, 0.36f},
    // From the right, panning to the left and widening
    {{0.25f, 0.060f, 0.95f}, {-0.25f, 0.054f, 0.93f}, {1.5f, 3.0f, -20.0f}, {-5.0f, 3.0f, -20.0f}, 0.58f, 0.70f},
};
constexpr int TAKE_COUNT = sizeof(TAKES) / sizeof(TAKES[0]);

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

// The noise (64 x 64 values 0..15 that repeat) at texel x, y
inline uint32_t noiseAt(int x, int y) {
  x &= 63;
  return (uint32_t)(M::NOISE[((y & 63) << 5) | (x >> 1)] >> ((x & 1) << 2)) & 15;
}

// ---------------------------------------------------------------------------
// The sky: one color a row, by the height above the horizon that the row
// looks at, with a dither

// The sky's color on a row, as the fields of RGB565 << 16 (Dither565)
struct SkyRow {
  uint32_t r, g, b;
  SkyRow(const Uniforms &u, int screenY) {
    const float e = clampf(u.skyAt + u.skyPerRow * (float)screenY, 0.0f, 62.99f);
    const int i = (int)e, f = (int)((e - (float)i) * 256.0f);
    const uint32_t p = u.sky[i], q = u.sky[i + 1];
    auto channel = [&](int shift, uint32_t field) {  // 8.8, to the field << 16
      const uint32_t x = (p >> shift & 255) * (uint32_t)(256 - f) + (q >> shift & 255) * (uint32_t)f;
      return x * field >> 8;
    };
    r = channel(16, toField5(1)), g = channel(8, toField6(1)), b = channel(0, toField5(1));
  }
};

void skySpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const SkyRow sky(uniformsOf(a), a.screenY);
  Row16 row(a);
  const Dither565 dither(a.screenX, a.screenY);
  for (int k = 0; k < a.n; k++) row.put(k, dither.pack(k, sky.r, sky.g, sky.b));
}

// ---------------------------------------------------------------------------
// The ground. Its vertices carry their light (red) and how well the snow lies
// there (green: up to 191; from 192 the glacier, 255 its middle); the vertex
// shader adds the haze (blue).

void groundVertex(const g3::VertexShaderContext &ctx, const g3::Vertex &in, uint16_t, g3::VertexOut &out) {
  const Uniforms &u = uniformsOf(ctx);
  const vec3f d = in.position - u.eye;
  const float dist = squareRoot(dot(d, d));
  // Thicker far away, and low down: the air is clear high up
  const float low = clamp01(1.0f - in.position.y * (1.0f / 7.5f));
  const float haze = clamp01(dist / (dist + 9.0f) * low * low * 1.3f);
  out.color = {(float)g2::colorR(in.color) * (1.0f / 255), (float)g2::colorG(in.color) * (1.0f / 255), haze};
}

// Rock, snow or ice by the noise (two sizes, at the place given by uv)
// against the snow of the vertices. The noise is drawn out along v, which
// runs down the slopes (the height on the range, across the valley), into
// gullies and ribs; it is coarser where it would be finer than the pixels.
// The glacier has crevasses across it (u runs along it), bowed into arcs, more
// along its edges; they are drawn however far, where they run together into
// a light blue sheen. The colors, in the light and the haze, are worked out
// every 8 pixels (in the same columns on every row): what changes in between
// is lost in the noise.
void groundSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  Row16 row(a);
  int32_t s = a.u, t = a.v, snow = a.g;
  constexpr int RUN = 8;
  constexpr int32_t PER_UNIT = 9;  // crevasses, VALLEY_UV km
  // The sizes of the noise: 256 texels a unit along u (the finer noise) at
  // the least, fewer if that is more than two a pixel
  const int32_t rate = (a.du < 0 ? -a.du : a.du) + (a.dv < 0 ? -a.dv : a.dv);
  int lod = 8;
  while (lod < 12 && rate > (2 << lod)) lod++;
  for (int i = 0, n; i < a.n; i += n) {
    n = std::min(RUN - ((a.screenX + i) & (RUN - 1)), a.n - i);
    const int m = i + (n >> 1);
    const int32_t lit = g3::SpanArgs::step(a.r, a.dr, m) >> 19;  // 0..31
    uint32_t k = ((uint32_t)(g3::SpanArgs::step(a.b, a.db, m) >> 16) + 4) >> 3;
    if (k > 32) k = 32;
    uint16_t colors[8];  // rock in 4 steps, snow, ice, crevasse, darker ice
    for (int j = 0; j < 4; j++) {
      const int32_t r = lit + j * 3 - 5;
      colors[j] = packFields(mixFields(u.rock[r < 0 ? 0 : (r > 31 ? 31 : r)], u.haze, k));
    }
    colors[4] = packFields(mixFields(u.snow[lit], u.haze, k));
    colors[5] = packFields(mixFields(u.ice[lit], u.haze, k));
    colors[6] = packFields(mixFields(u.crevasse[lit], u.haze, k));
    colors[7] = packFields(mixFields(u.ice[lit > 3 ? lit - 3 : 0], u.haze, k));
    for (int j = i; j < i + n; j++, s += a.du, t += a.dv, snow += a.dg) {
      const int32_t n1 = (int32_t)noiseAt(s >> (lod + 1), t >> (lod + 2));
      const int32_t n2 = (int32_t)noiseAt(s >> lod, t >> (lod + 1));
      const int32_t lies = snow >> 16, grain = n1 * 2 + n2 - 22;  // -22..23
      int c;
      if (lies < 192) {
        c = lies + (lies >> 2) + grain * 4 >= 128 ? 4 : n2 >> 2;
      } else if ((lies - 192) * 4 + grain * 5 < 64) {
        c = 4;  // the snow at the glacier's edge
      } else {
        // Crevasses: wider in places, and towards the edges
        const int32_t across = t < 0 ? -t : t;  // 65536 a VALLEY_UV km from the middle
        const int32_t width = (int32_t)noiseAt(s >> 13, 9) * 0x200 + 0x800 + (255 - lies) * 0x100;
        // (bowed forwards in arcs, broken where the finer noise is low)
        const int32_t phase = (s * PER_UNIT + (across >> 8) * (across >> 8) * 2 + n1 * 0x700) & 0xffff;
        c = phase < width && n2 > 4 ? 6 : (n1 + n2 > 17 ? 7 : 5);
      }
      row.put(j, colors[c]);
    }
  }
}

// ---------------------------------------------------------------------------
// The clouds: banks whose density (green) the noise of two sizes eats away
// at, the sizes drifting at their own speeds; lit (red) from above, darker
// where they are thin

void cloudVertex(const g3::VertexShaderContext &, const g3::Vertex &in, uint16_t, g3::VertexOut &out) {
  out.color = {(float)g2::colorR(in.color) * (1.0f / 255), (float)g2::colorG(in.color) * (1.0f / 255), 0};
}

void cloudSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  const uint8_t *bayer = &BAYER[(a.screenY & 3) * 4];
  Row16 row(a);
  int32_t s = a.u, t = a.v, light = a.r, dense = a.g;
  const int32_t drift0 = u.cloudDrift[0], drift1 = u.cloudDrift[1];
  for (int i = 0; i < a.n; i++, s += a.du, t += a.dv, light += a.dr, dense += a.dg) {
    // (the places are shifted by the dither, up to a texel, which blurs the
    // edges of the texels)
    const int32_t jx = bayer[(a.screenX + i) & 3] << 6, jy = bayer[(a.screenX + i + 2) & 3] << 6;
    const int32_t n1 = (int32_t)noiseAt((s + drift0 + jx) >> 10, (t + jy) >> 10);
    const int32_t n2 = (int32_t)noiseAt((s * 2 + drift1 + jy) >> 10, (t * 2 + jx) >> 10);
    const int32_t d = n1 * 12 + n2 * 6 + (dense >> 16) - 235 + bayer[(a.screenX + i) & 3];
    if (d <= 0) continue;
    const uint32_t alpha = d >= 64 ? 32 : (uint32_t)d >> 1;
    // Lit from above: lighter where the cloud thins out upwards (the top of a
    // billow), darker under one
    const int32_t above = (int32_t)noiseAt((s + drift0 + jx) >> 10, ((t + jy) >> 10) - 3);
    int32_t k = (light >> 19) + (n1 - above) * 2 + (n2 >> 1) - 4;
    const uint32_t c = u.cloud[k < 0 ? 0 : (k > 31 ? 31 : k)];
    uint32_t p = row.get(i);
    p = (p | p << 16) & FIELDS;
    row.put(i, packFields(mixFields(p, c, alpha)));
  }
}

// Fill a table of 32 colors from dark to light (0xRRGGBB): through the stops
// at 0, at the middle and at `full` (0..1), then that color on to the end
void ramp(uint32_t (&out)[32], uint32_t dark, uint32_t middle, uint32_t light, float full = 1.0f) {
  for (int i = 0; i < 32; i++) {
    const float k = std::min(1.0f, (float)i * (1.0f / 31) / full);
    out[i] = spread(k < 0.5f ? mixRgb(dark, middle, k * 2) : mixRgb(middle, light, k * 2 - 1));
  }
}

}  // namespace

// ---------------------------------------------------------------------------

void SnowyMountain::start(int width, int height, int take) {
  width_ = width, height_ = height, take_ = take;
  Uniforms &u = u_;

  // The sky by the height above the horizon (degrees): pale at the horizon,
  // a deep blue high up where the air is thin
  struct Stop {
    float degrees;
    uint32_t rgb;
  };
  constexpr Stop SKY[] = {{-4, rgb(190, 208, 232)}, {1, rgb(166, 194, 230)}, {6, rgb(112, 156, 216)},
                          {13, rgb(66, 114, 198)},  {25, rgb(36, 80, 174)},  {42, rgb(22, 56, 146)},
                          {60, rgb(14, 40, 116)}};
  for (int i = 0; i < 64; i++) {
    const float deg = (float)i - 4.0f;
    int k = 0;
    while (k < 5 && SKY[k + 1].degrees < deg) k++;
    u.sky[i] = mixRgb(SKY[k].rgb, SKY[k + 1].rgb, (deg - SKY[k].degrees) / (SKY[k + 1].degrees - SKY[k].degrees));
  }
  // White: the sunlit snow stays #FFFFFF however far
  const uint32_t haze = rgb(255, 255, 255);
  u.haze = spread(haze);
  // The snow and the ice white where the sun is on them
  ramp(u.rock, rgb(24, 28, 40), rgb(74, 74, 86), rgb(176, 170, 168));
  ramp(u.snow, rgb(104, 128, 180), rgb(196, 214, 242), rgb(255, 255, 255), 0.6f);
  ramp(u.ice, rgb(92, 124, 170), rgb(182, 210, 238), rgb(238, 248, 255), 0.8f);
  ramp(u.crevasse, rgb(40, 96, 150), rgb(84, 168, 214), rgb(150, 220, 246));
  ramp(u.cloud, rgb(132, 146, 176), rgb(206, 216, 234), rgb(255, 255, 255));

  skyShader_ = {nullptr, skySpan, &u_, 0};
  groundShader_ = {groundVertex, groundSpan, &u_, g3::ShaderFlags::UV};
  cloudShader_ = {cloudVertex, cloudSpan, &u_, g3::ShaderFlags::UV};
  const g3::colorf white = {1, 1, 1, 1};
  using g3::BlendMode;
  namespace F = g3::MaterialFlags;
  skyMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, F::DOUBLE_SIDED, &skyShader_};
  groundMat_ = {white, white, nullptr, BlendMode::NONE, 0, 0, 0, 0, &groundShader_};
  cloudMat_ = {white, white, nullptr, BlendMode::ALPHA, 0, 0, 0, F::DOUBLE_SIDED, &cloudShader_};
  dustMat_ = {white, white, nullptr, BlendMode::ADD, 0, 0, 0, F::VERTEX_COLOR, nullptr};
  dustBuffer_ = {DUST_COUNT, dust_};
}

// Diamond dust: crystals of ice that drift down in the air near the camera
// and flash now and then as they turn to the sun
void SnowyMountain::putDust(g3::Graphics3D &r) {
  static constexpr uint16_t INDICES[DUST_COUNT] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13,
                                                   14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27,
                                                   28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39};
  const float t = u_.time;
  const vec3f &eye = u_.eye;
  // A box of air before the camera (km), in which they wrap around
  constexpr float BOX_X = 0.06f, BOX_Y = 0.04f, BOX_Z = 0.09f;
  auto wrap = [](float v, float size) {  // to -size/2 .. size/2
    v *= 1.0f / size;
    v -= (float)(int)(v + (v < 0 ? -0.5f : 0.5f));
    return v * size;
  };
  int brightCount = 0;
  for (int i = 0; i < DUST_COUNT; i++) {
    const uint32_t h = g2::hash32((uint32_t)i + 977u);
    const float fx = (float)(h & 255) * (1.0f / 255), fy = (float)(h >> 8 & 255) * (1.0f / 255);
    const float fz = (float)(h >> 16 & 255) * (1.0f / 255), fp = (float)(h >> 24) * (2 * PI / 255);
    // Drifting with the air to the right, sinking slowly, swaying
    const vec3f p = {fx * BOX_X + t * 0.0012f + 0.002f * wave(t * 0.5f + fp),
                     fy * BOX_Y - t * (0.0004f + 0.0004f * fz), fz * BOX_Z + 0.0015f * wave(t * 0.4f + fp * 2)};
    dust_[i].position = {eye.x + wrap(p.x - eye.x, BOX_X), eye.y + wrap(p.y - eye.y, BOX_Y),
                         eye.z - 0.012f - BOX_Z * 0.5f + wrap(p.z - eye.z, BOX_Z)};
    // A flash: short and seldom
    const float w = wave(t * (1.3f + 1.4f * fz) + fp * 5.0f);
    const float flash = w > 0.9f ? (w - 0.9f) * 10.0f : 0.0f;
    const int v = (int)(flash * flash * 255.0f);
    if (flash > 0.6f) bright_[brightCount++] = (uint16_t)i;
    dust_[i].color = g2::makeColor(v, v, std::min(255, v + v / 8));
  }
  const g3::Primitive dust = {g3::PrimitiveType::POINTS, 0, DUST_COUNT, &dustBuffer_, INDICES, &dustMat_};
  r.putPrimitive(dust);
  // The brightest a size larger
  r.setPointSize(height_ >= 400 ? 3 : 2);
  const g3::Primitive bright = {g3::PrimitiveType::POINTS, 0, (uint16_t)brightCount, &dustBuffer_, bright_, &dustMat_};
  if (brightCount > 0) r.putPrimitive(bright);
}

void SnowyMountain::build(g3::Graphics3D &r, float t) {
  Uniforms &u = u_;
  u.time = t;
  // The clouds drift to the right, the small ones faster (65536 a repeat)
  u.cloudDrift[0] = -(int32_t)(t * 260.0f);
  u.cloudDrift[1] = -(int32_t)(t * 700.0f);

  // The camera
  const Take &take = TAKES[((take_ % TAKE_COUNT) + TAKE_COUNT) % TAKE_COUNT];
  const float k = ease(t * (1.0f / MOVE_SECONDS)) * 0.6f + clamp01(t * (1.0f / MOVE_SECONDS)) * 0.4f;
  u.eye = lerp(take.eye0, take.eye1, k);
  const vec3f at = lerp(take.at0, take.at1, k);
  const float fov = take.fov0 + (take.fov1 - take.fov0) * k;

  // The sky's rows: the height above the horizon of the middle row, and how
  // much less each row below it
  const vec3f dir = unit(at - u.eye);
  const float pitch = std::atan2(dir.y, squareRoot(dir.x * dir.x + dir.z * dir.z));
  const float perRow = std::tan(fov * 0.5f) / ((float)height_ * 0.5f);  // radians, near the middle
  constexpr float DEGREES = 180.0f / PI;
  u.skyPerRow = -perRow * DEGREES;
  u.skyAt = (pitch + perRow * (float)height_ * 0.5f) * DEGREES + 4.0f;

  r.beginScene();
  r.setClearColor({1, 1, 1, 1});
  r.setPerspectiveProjection(fov, (float)width_ / (float)height_, 0.004f, 80.0f);
  r.loadIdentity();
  r.lookAt(u.eye, at);
  r.setPointSize(height_ >= 400 ? 2 : 1);
  r.disableParallelLight();
  r.disableEnvironmentLight();

  // Back to front: the sky, the range, the far clouds over its foot, the
  // valley with the near clouds, the dust
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  put(r, M::node_Sky, skyMat_);
  r.beginLayer();
  put(r, M::node_Range, groundMat_);
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  put(r, M::node_CloudFar, cloudMat_);
  r.beginLayer();
  put(r, M::node_Valley, groundMat_);
  put(r, M::node_CloudNear, cloudMat_);
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  putDust(r);
  r.endScene();
}

}  // namespace demo3d
