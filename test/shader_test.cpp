// gfx3d: custom vertex and span shaders (shader.hpp, SHAPOGFX3D_SHADER)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>

#include "check.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;

#ifndef SHAPOGFX3D_CORRECT_PERSPECTIVE  // mirror the library defaults
#define SHAPOGFX3D_CORRECT_PERSPECTIVE 1
#endif
#ifndef SHAPOGFX3D_FIXED_POINT
#define SHAPOGFX3D_FIXED_POINT 0
#endif
#ifndef SHAPOGFX3D_GOURAUD_STEP
#define SHAPOGFX3D_GOURAUD_STEP 1
#endif

static constexpr int W = 96, H = 64;
alignas(8) static uint8_t arena[256 * 1024];

using Pf = g3::PixelFormat;
static constexpr Pf TARGET = SHAPOGFX_FORMAT_RGB565_SWAPPED ? Pf::RGB565_SWAPPED
                             : SHAPOGFX_FORMAT_RGB565       ? Pf::RGB565
                                                            : Pf::RGB444;

static uint16_t tex16[16 * 16], texA[16 * 16];
static const g3::Texture T16 = {Pf::RGB565_SWAPPED, 16, 16, 32, tex16};
static const g3::Texture TA = {Pf::ARGB4444, 16, 16, 32, texA};

static void vsStandard(const g3::VertexShaderContext &ctx, const g3::VertexIn &in,
                       uint16_t, g3::VertexOut &out) {
  out.color = ctx.shade(in);
  if (ctx.material.flags & g3::MaterialFlags::ENV_MAP) {
    out.uv = ctx.environmentUV(in);
  }
}
static void fsStandard(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  ctx.drawStandard(a);
}
// The same in pieces
static void fsPieces(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  while (a.n > 0) {
    const int k = std::min(a.n, 5);
    ctx.drawStandard(a.first(k));
    a.advance(k);
  }
}
[[maybe_unused]] static void fsUser(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const g2::Color c = *(const g2::Color *)a.user;
  for (int i = 0; i < a.n; i++) g3::writePixel(a, i, c);
}

static g3::Material material(const g3::Shader *shader,
                             const g3::Texture *tex = nullptr,
                             g3::BlendMode blend = g3::BlendMode::NONE,
                             uint32_t flags = 0) {
  g3::Material m = {{0.9f, 0.7f, 0.5f, 0.6f},
                    {0.5f, 0.6f, 0.9f, 1},
                    tex,
                    blend,
                    0,
                    0,
                    0,
                    flags | (tex ? g3::MaterialFlags::TEXTURE : 0)};
  m.shader = shader;
  return m;
}

static void build(g3::Graphics3D &r, const g3::Material &mat) {
  static const g3::Material other = material(nullptr);
  r.setPerspectiveProjection(1.0f, (float)W / H, 0.3f, 50.0f);
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  r.beginScene();
  r.lookAt({1, 2, 4}, {0, 0, 0});
  r.enableParallelLight({-0.5f, -1, -0.5f}, {1, 1, 1, 1});
  r.enableEnvironmentLight({0.3f, 0.3f, 0.3f, 1});
  r.setMaterial(other);
  r.putCube({-1.2f, 0, 0}, {1, 1, 1});
  r.setMaterial(mat);
  r.putCube({0.8f, 0, 0}, {1.2f, 1.2f, 1.2f});
  r.putTorus({0, 0, 0}, 1.2f, 0.4f);
  r.endScene();
}
static void draw(g3::Graphics3D &r, g2::OwnedSurface &dst) {
  r.beginRender();
  r.render(0, 0, W, H, dst);
  r.endRender();
}

// The number of pixels with a channel off by more
// than `tol`
static int differing(const g2::OwnedSurface &a, const g2::OwnedSurface &b,
                     int tol) {
  g2::Graphics2D ga(a.surface()), gb(b.surface());
  int n = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const g2::Color p = ga.getPixel(x, y), q = gb.getPixel(x, y);
      const int d = std::max({std::abs(g2::colorR(p) - g2::colorR(q)),
                              std::abs(g2::colorG(p) - g2::colorG(q)),
                              std::abs(g2::colorB(p) - g2::colorB(q))});
      n += d > tol;
    }
  }
  return n;
}

struct Case {
  const g3::Texture *tex;
  g3::BlendMode blend;
  uint32_t flags;
};
static const Case CASES[] = {
    {nullptr, g3::BlendMode::NONE, 0},
    {nullptr, g3::BlendMode::ALPHA, 0},
    {nullptr, g3::BlendMode::ADD, g3::MaterialFlags::VERTEX_COLOR},
    {&T16, g3::BlendMode::NONE, 0},
    {&T16, g3::BlendMode::ALPHA, g3::MaterialFlags::DOUBLE_SIDED},
    {&TA, g3::BlendMode::NONE, 0},
    {&T16, g3::BlendMode::NONE, g3::MaterialFlags::ENV_MAP},
};

// Shaders that do what the renderer does draw what it draws
static void testPassThrough() {
  static const g3::Shader both = {vsStandard, fsStandard};
  static const g3::Shader vertex = {vsStandard, nullptr};
  static const g3::Shader span = {nullptr, fsStandard};
  static const g3::Shader pieces = {nullptr, fsPieces};
  for (Pf format : {Pf::RGB565_SWAPPED, Pf::RGB565, Pf::RGB444}) {
    if (!g2::isFormatEnabled(format)) continue;
    g3::Graphics3D r;
    r.init(W, H, arena, sizeof(arena));
    g2::OwnedSurface ref = g2::createSurface(format, W, H);
    g2::OwnedSurface out = g2::createSurface(format, W, H);
    for (const Case &c : CASES) {
      build(r, material(nullptr, c.tex, c.blend, c.flags));
      const size_t bytes = r.getStats().triBytes;
      draw(r, ref);
      for (const g3::Shader *s : {&both, &vertex, &span, &pieces}) {
        const g3::Material m = material(s, c.tex, c.blend, c.flags);
        build(r, m);
        CHECK_EQ(r.getStats().triBytes, bytes);  // no larger records
        CHECK_EQ(r.getStats().shadersDropped, 0);
        draw(r, out);
        // The fixed-point stage rounds elsewhere than the shader's floats;
        // at level 2 a shaded span is corrected at its ends only, and
        // pieces restart the steps of the color
        const bool exact =
            !(SHAPOGFX3D_SHADER &&
              ((s->vertex && SHAPOGFX3D_FIXED_POINT) ||
               (s->span && c.tex && SHAPOGFX3D_CORRECT_PERSPECTIVE == 2) ||
               (s == &pieces && SHAPOGFX3D_GOURAUD_STEP > 1) ||
               (s == &pieces && !SHAPOGFX3D_GOURAUD)));
        if (exact && s == &pieces && !c.tex && c.blend == g3::BlendMode::NONE) {
          // Pieces also restart the blocks of a color that changes slowly:
          // one step of a channel at most
          CHECK_EQ(differing(ref, out, format == Pf::RGB444 ? 0 : 9), 0);
        } else if (exact) {
          CHECK(std::memcmp(ref.pixels(), out.pixels(), ref.bytes()) == 0);
        } else {
          CHECK(differing(ref, out, 40) < W * H / 25);
        }
      }
    }
  }
}

#if SHAPOGFX3D_SHADER

// Records what a span shader is given
static struct {
  int pixels, calls;
  uint8_t count[H][W];
  bool ok;
} seen;
static void fsCount(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  seen.calls++;
  seen.ok &= a.n >= 1 && a.screenX >= 0 && a.screenX + a.n <= W &&
             a.screenY >= 0 && a.screenY < H && a.texture == nullptr &&
             a.blend == g3::BlendMode::NONE && a.format == TARGET &&
             a.x == a.screenX - 8 + 3;  // the render() call below
  for (int i = 0; i < a.n; i++) seen.count[a.screenY][a.screenX + i]++;
  seen.pixels += a.n;
  a.setColor(g2::makeColor(255, 0, 255));
  ctx.drawStandard(a);
}

// Every visible pixel of the material is shaded exactly once, and only those
static void testCoverage() {
  static const g3::Shader count = {nullptr, fsCount};
  static const g2::Color magenta = g2::makeColor(255, 0, 255);
  static const g3::Shader fill = {nullptr, fsUser, (void *)&magenta};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface whole = g2::createSurface(TARGET, W, H);
  g2::OwnedSurface part = g2::createSurface(TARGET, W, H);
  build(r, material(&fill));
  draw(r, whole);
  build(r, material(&count));
  std::memset(&seen, 0, sizeof(seen));
  seen.ok = true;
  r.beginRender();
  r.render(8, 4, 70, 50, part, 3, 2);
  r.endRender();
  CHECK(seen.ok && seen.calls > 50);
  g2::Graphics2D gw(whole.surface()), gp(part.surface());
  bool same = true, once = true;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const bool in = x >= 8 && x < 78 && y >= 4 && y < 54;
      const bool m = gw.getPixel(x, y) == magenta;
      once &= seen.count[y][x] == (in && m ? 1 : 0);
      if (in) same &= gw.getPixel(x, y) == gp.getPixel(x - 5, y - 2);
    }
  }
  CHECK(once);
  CHECK(same);
}

// Two contexts on two threads draw what one draws
static void fsGradient(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  for (int i = 0; i < a.n; i++, a.r += a.dr) {
    g3::writePixel(a, i, g2::makeColor((a.r >> 16) & 255, (a.screenX + i) * 2,
                                       a.screenY * 4));
  }
}
static void testContexts() {
  static const g3::Shader s = {nullptr, fsGradient};
  g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
  cfg.renderContexts = 2;
  g3::Graphics3D r;
  r.init(cfg);
  g2::OwnedSurface one = g2::createSurface(TARGET, W, H);
  g2::OwnedSurface two = g2::createSurface(TARGET, W, H);
  build(r, material(&s));
  draw(r, one);
  r.beginRender();
  std::thread t([&] { r.render(1, 0, H / 2, W, H / 2, two, 0, H / 2); });
  r.render(0, 0, 0, W, H / 2, two, 0, 0);
  t.join();
  r.endRender();
  CHECK(std::memcmp(one.pixels(), two.pixels(), one.bytes()) == 0);
}

// A quad over the whole screen in an orthographic view of W x H units,
// y down the screen; z in view space
static void putScreenQuad(g3::Graphics3D &r, const g3::Material &m, float z,
                          const float *zs = nullptr) {
  g3::Vertex v[4];
  for (int i = 0; i < 4; i++) {
    const float x = (i == 1 || i == 2) ? W : 0, y = i >= 2 ? H : 0;
    v[i] = {{x, -y, zs ? zs[i] : z}, {0, 0, 1}, {x / W, y / H}, g3::VERTEX_WHITE};
  }
  static const uint16_t idx[4] = {0, 3, 2, 1};
  const g3::VertexBuffer vb = {4, v};
  r.putPrimitive({g3::PrimitiveType::TRIANGLE_FAN, 0, 4, &vb, idx, &m});
}
static void beginScreen(g3::Graphics3D &r) {
  r.setOrthographicProjection(0, W, -H, 0, 1, 11);
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.setClearColor({0, 0, 0, 1});
  r.beginScene();
}

#if SHAPOGFX3D_TEXTURE
// The vertex shader's own coordinates reach the span shader as they are
static void vsPosition(const g3::VertexShaderContext &, const g3::VertexIn &in,
                       uint16_t, g3::VertexOut &out) {
  out.uv = {in.position.x * 10 - 300, in.position.y * 10};
}
static void fsPosition(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  seen.calls++;
  for (int i = 0; i < a.n; i++) {
    const float u = (float)g3::SpanArgs::step(a.u, a.du, i) / 65536;
    const float v = (float)g3::SpanArgs::step(a.v, a.dv, i) / 65536;
    seen.ok &= std::fabs(u - ((a.screenX + i + 0.5f) * 10 - 300)) < 0.1f &&
               std::fabs(v + (a.screenY + 0.5f) * 10) < 0.1f;
  }
  seen.ok &= a.texture == nullptr;
  seen.pixels += a.n;
}
// ... and so do the buffer's without one
static void fsBufferUv(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  for (int i = 0; i < a.n; i++) {
    const float u = (float)g3::SpanArgs::step(a.u, a.du, i) / 65536;
    const float v = (float)g3::SpanArgs::step(a.v, a.dv, i) / 65536;
    seen.ok &= std::fabs(u - (a.screenX + i + 0.5f) / W) < 0.01f &&
               std::fabs(v - (a.screenY + 0.5f) / H) < 0.01f;
  }
  seen.pixels += a.n;
}
static void testUvFlag() {
  static const g3::Shader s = {vsPosition, fsPosition, nullptr,
                               g3::ShaderFlags::UV};
  static const g3::Shader noSpan = {vsPosition, nullptr, nullptr,
                                    g3::ShaderFlags::UV};
  const g3::Material m = material(&s), m2 = material(&noSpan);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  beginScreen(r);
  putScreenQuad(r, m, -5);
  CHECK_EQ(r.getStats().triCount, 2);
  CHECK_EQ(r.getStats().triBytes, 2 * r.primitiveBytes(true, false, true));
  std::memset(&seen, 0, sizeof(seen));
  seen.ok = true;
  draw(r, out);
  CHECK(seen.ok);
  CHECK_EQ(seen.pixels, W * H);
  static const g3::Shader noVertex = {nullptr, fsBufferUv, nullptr,
                                      g3::ShaderFlags::UV};
  const g3::Material m3 = material(&noVertex);
  beginScreen(r);
  putScreenQuad(r, m3, -5);
  std::memset(&seen, 0, sizeof(seen));
  seen.ok = true;
  draw(r, out);
  CHECK(seen.ok);
  CHECK_EQ(seen.pixels, W * H);
  // Without a span shader nobody needs them
  beginScreen(r);
  putScreenQuad(r, m2, -5);
  CHECK_EQ(r.getStats().triBytes, 2 * r.primitiveBytes(true, false, false));
}

[[maybe_unused]] static void fsSwapTexture(const g3::SpanShaderContext &ctx,
                                           g3::SpanArgs &a) {
  a.setTexture((const g3::Texture *)a.user);
  ctx.drawStandard(a);
}
// The same texels in half the size: the size of the new texture counts
// Metaballs plan for records with coordinates: as coarse as with a texture
// where the buffer is small, not coarser after a try that did not fit
static void testUvMetaballs() {
  static const g3::Shader s = {nullptr, fsBufferUv, nullptr,
                               g3::ShaderFlags::UV};
  const g3::Material m = material(&s);
  g3::Material textured = material(nullptr);
  textured.texture = &T16;
  g3::Metaball balls[4];
  for (int i = 0; i < 4; i++) balls[i] = {{10 + i * 4.0f, -12, -6}, 3};
  g3::MetaballParams p;
  p.cellSize = 0.25f;
  g3::Graphics3D r;
  bool coarser = false;
  for (size_t kb = 24; kb <= 96; kb += 8) {
    r.init(W, H, arena, std::min(sizeof(arena), kb * 1024));
    float used[2];
    for (int i = 0; i < 2; i++) {
      beginScreen(r);
      r.setMaterial(i ? m : textured);
      used[i] = r.putMetaballs(balls, 4, p);
      r.endScene();
      CHECK_EQ(r.getStats().triDropped, 0);
    }
    CHECK(used[0] > 0 && used[0] == used[1]);
    coarser |= used[0] > p.cellSize;
  }
  CHECK(coarser);
}

static void testSetTexture() {
#if SHAPOGFX_FORMAT_RGB565_SWAPPED
  static uint16_t half[8 * 8];
  for (int i = 0; i < 64; i++) half[i] = tex16[(i / 8) * 16 + i % 8];
  static const g3::Texture small = {Pf::RGB565_SWAPPED, 8, 8, 16, half};
  static const g3::Shader s = {nullptr, fsSwapTexture, (void *)&small};
  g3::Material m = material(&s, &T16);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  beginScreen(r);
  m.diffuse = {1, 1, 1, 1};
  putScreenQuad(r, m, -5);
  draw(r, out);
  g2::Graphics2D g(out.surface());
  bool ok = true;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const int tu = (int)((x + 0.5f) / W * 16) & 7;
      const int tv = (int)((y + 0.5f) / H * 16) & 7;
      const g2::Color t = g2::rgb565ToColor(g2::bswap16(half[tv * 8 + tu]));
      const float fu = (x + 0.5f) / W * 16, fv = (y + 0.5f) / H * 16;
      if (std::fabs(fu - std::round(fu)) < 0.02f ||
          std::fabs(fv - std::round(fv)) < 0.02f)
        continue;
      ok &= std::abs(g2::colorG(g.getPixel(x, y)) - g2::colorG(t)) <= 16;
    }
  }
  CHECK(ok);
#endif
}
#endif

// Position, view offset, color and the index of the vertex
static void vsMove(const g3::VertexShaderContext &ctx, const g3::VertexIn &in,
                   uint16_t index, g3::VertexOut &out) {
  const int *const mode = (const int *)ctx.user;
  seen.ok &= index < 4 && in.position.x == ((index == 1 || index == 2) ? W : 0);
  seen.calls++;
  out.position = in.position * g3::scalar(0.5f);  // the upper left quarter
  if (*mode == 1) out.viewOffset = {W / 2, -H / 2, 0};
  if (*mode == 2) out.position.z = 0;  // in front of the near plane
  out.color = {2, -1, 1};              // limited to 0..1
}
static void testVertexShader() {
  static int mode;
  static const g3::Shader s = {vsMove, nullptr, &mode};
  const g3::Material m = material(&s);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  g2::Graphics2D g(out.surface());
  for (mode = 0; mode < 3; mode++) {
    beginScreen(r);
    std::memset(&seen, 0, sizeof(seen));
    seen.ok = true;
    putScreenQuad(r, m, -5);
    CHECK(seen.ok);
    CHECK_EQ(seen.calls, 4);  // through the vertex cache
    draw(r, out);
    bool ok = true;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        const bool upper = x < W / 2 && y < H / 2;
        const bool lower = x >= W / 2 && y >= H / 2;
        const bool in = mode == 0 ? upper : (mode == 1 ? lower : false);
        ok &= g.getPixel(x, y) ==
              (in ? g2::makeColor(255, 0, 255) : g2::makeColor(0, 0, 0));
      }
    }
    CHECK(ok);
  }
}

// The tangents of the buffer being drawn (VertexBuffer::tangents), and none
// for a buffer without them; the color shows them
static g3::vec3s gotTangent[4];
static g3::scalar gotHandedness[4];
static void vsTangent(const g3::VertexShaderContext &ctx, const g3::VertexIn &,
                      uint16_t index, g3::VertexOut &out) {
  using namespace g3::literals;
  if (index < 4) gotTangent[index] = ctx.tangent(index, &gotHandedness[index]);
  const g3::vec3s t = ctx.tangent(index);
  out.color = {0.5_s + 0.5_s * t.x, 0.5_s + 0.5_s * t.y, 0.5_s + 0.5_s * t.z};
}
static void testTangents() {
  static const g3::Shader s = {vsTangent, nullptr, nullptr};
  const g3::Material m = material(&s);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  g2::Graphics2D g(out.surface());
  static const g3::PackedTangent tangents[4] = {
      {{127, 0, 0}, 127}, {{0, 127, 0}, -127}, {{0, 0, -127}, 127}, {{-127, 0, 0}, -127}};
  for (int withTangents = 0; withTangents < 2; withTangents++) {
    g3::Vertex v[4];
    for (int i = 0; i < 4; i++) {
      const float x = (i == 1 || i == 2) ? W : 0, y = i >= 2 ? H : 0;
      v[i] = {{x, -y, -5}, {0, 0, 1}, {x / W, y / H}, g3::VERTEX_WHITE};
    }
    static const uint16_t idx[4] = {0, 3, 2, 1};
    g3::VertexBuffer vb = {4, v};
    if (withTangents) vb.tangents = tangents;
    beginScreen(r);
    std::memset(gotTangent, 0x7f, sizeof(gotTangent));
    r.putPrimitive({g3::PrimitiveType::TRIANGLE_FAN, 0, 4, &vb, idx, &m});
    draw(r, out);
    for (int i = 0; i < 4; i++) {
      const g3::vec3f want = withTangents ? g3::vec3f{tangents[i].xyz[0] / 127.0f, tangents[i].xyz[1] / 127.0f,
                                                      tangents[i].xyz[2] / 127.0f}
                                          : g3::vec3f{0, 0, 0};
      // (1/127 is a little off in 16.16)
      const g3::vec3f got = g3::toVec3f(gotTangent[i]);
      const float tol = SHAPOGFX3D_FIXED_POINT ? 1e-3f : 0.0f;
      CHECK(std::fabs(got.x - want.x) <= tol && std::fabs(got.y - want.y) <= tol &&
            std::fabs(got.z - want.z) <= tol);
      CHECK_EQ(g3::toFloat(gotHandedness[i]), withTangents && tangents[i].w < 0 ? -1.0f : 1.0f);
    }
    // Without tangents the color is mid grey all over; with them it runs
    // from vertex to vertex
    const g2::Color mid = g.getPixel(W / 2, H / 2);
    CHECK_EQ(withTangents ? 1 : 0, g.getPixel(1, 1) != mid ? 1 : 0);
  }
}

// Depth as passed to the shader, and a layer without it
static void fsDepth(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const bool depth = *(const bool *)a.user;
  for (int i = 0; i < a.n; i++) {
    // z = -2 .. -10 from left to right in a range of 1 .. 11
    const float zv = 2 + 8 * (a.screenX + i + 0.5f) / W;
    const float want = depth ? (zv - 1) / 10 * 2 - 1 : 0;
    const float z =
        (float)g3::SpanArgs::step(a.z, a.dz, i) / (float)(1 << 24);
    seen.ok &= std::fabs(z - want) < 0.005f;
  }
  seen.pixels += a.n;
}
static void testDepth() {
  static bool depth;
  static const g3::Shader s = {nullptr, fsDepth, &depth};
  const g3::Material m = material(&s);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  for (int k = 0; k < 2; k++) {
    depth = k == 0;
    beginScreen(r);
    r.beginLayer(depth ? 0 : g3::LayerFlags::NO_DEPTH);
    const float zs[4] = {-2, -10, -10, -2};
    putScreenQuad(r, m, 0, zs);
    std::memset(&seen, 0, sizeof(seen));
    seen.ok = true;
    draw(r, out);
    CHECK(seen.ok);
    CHECK_EQ(seen.pixels, W * H);
  }
}

// Seven span shaders fit in a scene; vertex shaders take no place
static void testHandles() {
  static g2::Color colors[g3::SPAN_SHADER_MAX + 1];
  static g3::Shader shaders[g3::SPAN_SHADER_MAX + 1];
  static const g3::Shader vertexOnly = {vsStandard, nullptr};
  g3::Material mats[g3::SPAN_SHADER_MAX + 1];
  const int n = g3::SPAN_SHADER_MAX + 1;
  for (int i = 0; i < n; i++) {
    colors[i] = g2::makeColor(i & 1 ? 255 : 0, i & 2 ? 255 : 0, i & 4 ? 255 : 0);
    shaders[i] = {nullptr, fsUser, &colors[i]};
    mats[i] = material(&shaders[i]);
  }
  const g3::Material vm = material(&vertexOnly);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  g2::Graphics2D g(out.surface());
  for (int frame = 0; frame < 2; frame++) {  // beginScene() empties the table
    beginScreen(r);
    putScreenQuad(r, vm, -9);
    for (int rep = 0; rep < 2; rep++) {
      for (int i = 0; i < n; i++) {
        r.pushState();
        r.translate(i * 10.0f, 0, rep * 0.1f);
        r.scale(8.0f / W, 1, 1);
        putScreenQuad(r, mats[i], -5);
        r.popState();
      }
    }
    CHECK_EQ(r.getStats().shadersDropped, 2);
    draw(r, out);
    for (int i = 0; i < n - 1; i++) {
      CHECK_EQ(g.getPixel(i * 10 + 4, H / 2), colors[i]);
    }
    CHECK(g.getPixel((n - 1) * 10 + 4, H / 2) != colors[n - 1]);
  }
}

// drawStandard() into a buffer of the application in another format, with a
// blend mode of its own
static void fsBuffer(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  static uint8_t buf[W * 2];
  g3::SpanArgs b = a;
  b.row = buf;
  b.x = 0;
  b.format = SHAPOGFX_FORMAT_RGB444 ? Pf::RGB444 : a.format;
  b.setColor(g2::makeColor(255, 0, 0));
  b.blend = g3::BlendMode::NONE;
  ctx.drawStandard(b);
  b.setColor(g2::makeColor(0, 255, 0));
  b.blend = g3::BlendMode::ADD;
  ctx.drawStandard(b);
  b.n = 0;
  ctx.drawStandard(b);  // nothing
  for (int i = 0; i < a.n; i++) g3::writePixel(a, i, g3::readPixel(b, i));
}
static void testBuffer() {
  static const g3::Shader s = {nullptr, fsBuffer};
  const g3::Material m = material(&s);
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  g2::Graphics2D g(out.surface());
  beginScreen(r);
  putScreenQuad(r, m, -5);
  draw(r, out);
  CHECK_EQ(g.getPixel(W / 2, H / 2), SHAPOGFX3D_BLEND
                                         ? g2::makeColor(255, 255, 0)
                                         : g2::makeColor(0, 255, 0));
}

#endif  // SHAPOGFX3D_SHADER

// texelAt() against the pixels the 2D renderer reads
static void testTexelAt() {
  for (Pf f : {Pf::GRAY1, Pf::RGB444, Pf::ARGB4444, Pf::RGB565_SWAPPED,
               Pf::RGB565}) {
    if (!g2::isFormatEnabled(f)) continue;
    g2::OwnedSurface s = g2::createSurface(f, 16, 8);
    g2::Graphics2D g(s.surface());
    g3::SpanArgs a = {};
    const g3::Texture t = {f, 16, 8, s.surface().stride, s.pixels()};
    a.setTexture(&t);
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 16; x++) {
        g.setPixel(x, y, g2::makeColor(x * 17, y * 36, (x ^ y) * 17));
      }
    }
    bool ok = true;
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 16; x++) {
        ok &= g3::texelAt(a, (x - 16) * 65536 + 99, (y + 8) * 65536 + 99) ==
              g.getPixel(x, y);
      }
    }
    CHECK(ok);
  }
}

void testShader() {
  for (int i = 0; i < 256; i++) {
    const int x = i & 15, y = i >> 4;
    tex16[i] = g2::bswap16(
        g2::colorToRgb565(g2::makeColor(x * 17, y * 17, (x ^ y) & 4 ? 255 : 0)));
    texA[i] = g2::makeArgb4444((uint32_t)(x + y) / 2, 15, (uint32_t)x, 4);
  }
  testPassThrough();
  testTexelAt();
#if SHAPOGFX3D_SHADER
  testCoverage();
  testContexts();
  testVertexShader();
  testTangents();
  testDepth();
  testHandles();
  testBuffer();
#if SHAPOGFX3D_TEXTURE
  testUvFlag();
  testUvMetaballs();
  testSetTexture();
#endif
#endif
}
