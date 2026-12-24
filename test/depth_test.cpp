// gfx3d: fog (SHAPOGFX3D_FOG), depth output (SHAPOGFX3D_DEPTH_OUTPUT),
// depth maps (SHAPOGFX3D_DEPTH_MAP) and depthOfField()

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "check.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;

namespace {

constexpr int W = 64, H = 48;
alignas(8) uint8_t arena[128 * 1024];

using Pf = g3::PixelFormat;
constexpr Pf TARGET = SHAPOGFX_FORMAT_RGB565_SWAPPED ? Pf::RGB565_SWAPPED
                      : SHAPOGFX_FORMAT_RGB565       ? Pf::RGB565
                                                     : Pf::RGB444;

uint16_t texWhite[4 * 4], texWhiteA[4 * 4];
const g3::Texture T_WHITE = {Pf::RGB565_SWAPPED, 4, 4, 8, texWhite};
const g3::Texture T_WHITE_A = {Pf::ARGB4444, 4, 4, 8, texWhiteA};

g3::Material material(g3::colorf c, const g3::Texture *tex = nullptr,
                      g3::BlendMode blend = g3::BlendMode::NONE) {
  g3::Material m = {c, {0, 0, 0, 1}, tex, blend, 0, 0, 0,
                    (tex ? g3::MaterialFlags::TEXTURE : 0u) |
                        g3::MaterialFlags::DOUBLE_SIDED};
  return m;
}

// A quad facing the camera at view-space z, covering the screen
void putFacingQuad(g3::Graphics3D &r, const g3::Material &m, float z,
                   float half = 100.0f) {
  static g3::Vertex v[4];
  const float s = half;
  const g3::vec3f p[4] = {{-s, -s, z}, {s, -s, z}, {s, s, z}, {-s, s, z}};
  const g3::vec2f uv[4] = {{0, 0}, {4, 0}, {4, 4}, {0, 4}};
  for (int i = 0; i < 4; i++) v[i] = {p[i], {0, 0, 1}, uv[i], g3::VERTEX_WHITE};
  static const g3::VertexBuffer vb = {4, v};
  static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &m};
  r.putPrimitive(prim);
}

void begin(g3::Graphics3D &r) {
  r.init(W, H, arena, sizeof(arena));
  r.setPerspectiveProjection(1.0f, (float)W / H, 0.5f, 100.0f);
  r.setClearColor({0, 0, 0, 1});
}

void render(g3::Graphics3D &r, g2::OwnedSurface &out,
            const g3::DepthOutput *depth = nullptr) {
  r.beginRender();
  r.render(0, 0, 0, W, H, out.surface(), 0, 0, depth);
  r.endRender();
}

g2::Color centerPixel(const g2::OwnedSurface &s) {
  g2::Graphics2D g(s.surface());
  return g.getPixel(W / 2, H / 2);
}

bool near(g2::Color c, int r, int g, int b, int tol) {
  return std::abs(g2::colorR(c) - r) <= tol &&
         std::abs(g2::colorG(c) - g) <= tol &&
         std::abs(g2::colorB(c) - b) <= tol;
}

// A white quad at distance 10 under blue fog from 0 to 20: half way
g2::Color fogged(const g3::Material &m, float z, bool noDepth = false,
                 bool exp = false) {
  g3::Graphics3D r;
  begin(r);
  if (exp) {
    r.enableFogExp({0, 0, 1, 1}, 0.0693147f);  // half at 10
  } else {
    r.enableFog({0, 0, 1, 1}, 0.0f, 20.0f);
  }
  r.beginScene();
  if (noDepth) r.beginLayer(g3::LayerFlags::NO_DEPTH);
  putFacingQuad(r, m, z);
  r.endScene();
  g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
  render(r, out);
  return centerPixel(out);
}

void testFog() {
  const g3::Material white = material({1, 1, 1, 1});
#if SHAPOGFX3D_FOG
  CHECK(near(fogged(white, -10), 128, 128, 255, 9));
  CHECK(near(fogged(white, -10, false, true), 128, 128, 255, 9));
  CHECK(near(fogged(white, -2), 230, 230, 255, 9));   // f = 0.1
  CHECK(near(fogged(white, -30), 0, 0, 255, 0));      // lost in the fog
  CHECK(near(fogged(white, -10, true), 255, 255, 255, 0));  // NO_DEPTH
#if SHAPOGFX3D_TEXTURE
  CHECK(near(fogged(material({1, 1, 1, 1}, &T_WHITE), -10), 128, 128, 255, 9));
  CHECK(near(fogged(material({1, 1, 1, 1}, &T_WHITE_A), -10), 128, 128, 255, 9));
#endif
#if SHAPOGFX3D_BLEND
  // Additive: faded by the fog, over the black background
  CHECK(near(fogged(material({1, 1, 1, 1}, nullptr, g3::BlendMode::ADD), -10),
             128, 128, 128, 9));
  // Translucent: the fogged color, blended
  CHECK(near(fogged(material({1, 1, 1, 0.5f}, nullptr, g3::BlendMode::ALPHA),
                    -10),
             64, 64, 128, 9));
#endif
  // A plane along the view axis: the fog grows with the distance, smoothly
  {
    g3::Graphics3D r;
    begin(r);
    r.enableFog({0, 0, 0, 1}, 1.0f, 40.0f);
    r.beginScene();
    static g3::Vertex v[4] = {{{-50, -1, -1}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{50, -1, -1}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{50, -1, -80}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{-50, -1, -80}, {0, 1, 0}, {}, g3::VERTEX_WHITE}};
    static const g3::VertexBuffer vb = {4, v};
    static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
    const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx,
                                &white};
    r.putPrimitive(prim);
    r.endScene();
    g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
    render(r, out);
    g2::Graphics2D g(out.surface());
    int prev = 0;
    bool ok = true;
    for (int y = H / 2 + 1; y < H; y++) {  // nearer and nearer
      const int v = g2::colorR(g.getPixel(W / 2, y));
      ok &= v + 8 >= prev;
      prev = v;
    }
    CHECK(ok);
    CHECK(prev > 200);
    CHECK(g2::colorR(g.getPixel(W / 2, H / 2 + 1)) < 100);
  }
#else
  CHECK(near(fogged(white, -10), 255, 255, 255, 0));  // ignored
#endif
}

void testDepthOutput() {
#if SHAPOGFX3D_DEPTH_OUTPUT
  const g3::Material white = material({1, 1, 1, 1});
  static uint16_t depth[(H + 8) * W];
  for (int proj = 0; proj < 2; proj++) {
    g3::Graphics3D r;
    begin(r);
    if (proj) r.setOrthographicProjection(-4, 4, -3, 3, 0.5f, 100.0f);
    r.beginScene();
    putFacingQuad(r, white, -10.0f, 2.0f);  // in the middle of the screen
    r.endScene();
    g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
    g2::OwnedSurface ref = g2::createSurface(TARGET, W, H);
    render(r, ref);
    std::fill(depth, depth + (H + 8) * W, (uint16_t)0x1234);
    g3::DepthOutput d;
    d.pixels = depth;
    d.stride = W;
    d.x = 0;
    d.y = -4;  // rows -4 .. H + 3: beyond the screen are not written
    d.rows = H + 8;
    d.scale = 256.0f;
    render(r, out, &d);
    // The picture is not changed by the depth output
    CHECK(std::memcmp(out.surface().pixels, ref.surface().pixels,
                      (size_t)out.surface().stride * H) == 0);
    const uint16_t *row = depth + 4 * W;  // screen row 0
    const int c = row[(H / 2) * W + W / 2];
    CHECK(std::abs(c - 2560) <= 26);
    CHECK_EQ(row[0], 0xFFFF);                 // background
    CHECK_EQ(depth[0], 0x1234);               // above the screen
    CHECK_EQ(depth[(H + 4) * W], 0x1234);     // below it
    // Depth alone, and rows outside the region of the call
    std::fill(depth, depth + (H + 8) * W, (uint16_t)0);
    r.beginRender();
    g3::DepthOutput d2 = d;
    d2.y = 0;
    d2.rows = H;
    r.render(0, 0, H / 2, W, 2, g3::Surface{}, 0, 0, &d2);
    r.endRender();
    CHECK_EQ(depth[(H / 2) * W + W / 2], c);
    CHECK_EQ(depth[(H / 2 - 3) * W + W / 2], c);  // a row above the region
    CHECK_EQ(depth[0], 0xFFFF);
  }
  // A tilted plane: the depth is linear in the distance
  {
    g3::Graphics3D r;
    begin(r);
    r.beginScene();
    static g3::Vertex v[4] = {{{-50, -1, -1}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{50, -1, -1}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{50, -1, -80}, {0, 1, 0}, {}, g3::VERTEX_WHITE},
                              {{-50, -1, -80}, {0, 1, 0}, {}, g3::VERTEX_WHITE}};
    static const g3::VertexBuffer vb = {4, v};
    static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
    const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx,
                                &white};
    r.putPrimitive(prim);
    r.endScene();
    g3::DepthOutput d;
    d.pixels = depth;
    d.stride = W;
    d.rows = H;
    d.scale = 64.0f;
    r.beginRender();
    r.render(0, 0, 0, W, H, g3::Surface{}, 0, 0, &d);
    r.endRender();
    // Row y sees the ground at distance 1 / tan(angle below the axis)
    const float f = 1.0f / std::tan(0.5f);  // fovY = 1
    bool ok = true;
    for (int y = H / 2 + 2; y < H; y++) {
      const float ndcY = 1.0f - 2.0f * ((float)y + 0.5f) / H;
      const float dist = 1.0f / (-ndcY / f);
      if (dist > 80.0f) continue;
      ok &= std::fabs(depth[y * W + 5] - dist * 64.0f) <= dist * 64.0f * 0.02f + 2;
    }
    CHECK(ok);
  }
#endif
}

#if SHAPOGFX3D_DEPTH_MAP && SHAPOGFX3D_SHADER
// Ground pixels: red where in the shadow of the map's light, green in it
void fsShadow(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  const g3::DepthMap &map = *(const g3::DepthMap *)a.user;
  g3::DepthMapWalker w(map, a, 64);
  int lit;
  while (int k = w.next(lit)) {
    g3::SpanArgs part = a.first(k);
    part.setColor(lit ? 0xFF00FF00u : 0xFFFF0000u);
    ctx.drawStandard(part);
    a.advance(k);
  }
}
#endif

#if SHAPOGFX3D_DEPTH_MAP && SHAPOGFX3D_SHADER
// The runs of a walker cover the span, also when its last pixel starts a run
// of its own: a map of 1 row where every other texel hides the pixel
void testDepthMapWalkerRuns() {
  static uint16_t texels[8];
  for (int i = 0; i < 8; i++) texels[i] = i & 1 ? 0 : 0xFFFF;
  g3::DepthMap map;
  map.pixels = texels;
  map.width = 8, map.height = 1;
  // pixel x -> texel x (pixel centers), row 0, depth 1000
  map.screenToMap[0] = 1;
  map.screenToMap[13] = 0.5f;
  map.screenToMap[14] = 1000;
  map.screenToMap[15] = 1;
  bool ok = true;
  for (int n = 1; n <= 8; n++) {
    g3::SpanArgs a = {};
    a.n = n;
    g3::DepthMapWalker w(map, a, 0);
    int lit, sum = 0, runs = 0, last = -1;
    while (int k = w.next(lit)) sum += k, runs++, last = lit;
    ok &= sum == n && runs == n;
    ok &= last == ((n - 1) & 1 ? 0 : g3::DepthMapWalker::LIT_MAX);
  }
  CHECK(ok);
}

// With DepthMap::tiles the walker gives the same levels as without, pixel by
// pixel: a map of blocks and noise, spans across it at random slopes
void testDepthMapWalkerTiles() {
  constexpr int MW = 45, MH = 29;
  static uint16_t texels[MW * MH];
  uint32_t seed = 7;
  auto rnd = [&seed]() {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
  };
  for (int y = 0; y < MH; y++) {
    for (int x = 0; x < MW; x++) {
      uint16_t v = 0xFFFF;                                 // open
      if (x >= 10 && x < 26 && y >= 6 && y < 20) v = 20000;  // a block
      if (x >= 30 && y >= 3 && y < 9) v = (uint16_t)(30000 + rnd() % 2000);
      if (x < 16 && y >= 24) v = 15000;  // whole tiles at the edge
      texels[y * MW + x] = v;
    }
  }
  g3::DepthMap plain;
  plain.pixels = texels;
  plain.width = MW, plain.height = MH;
  g3::DepthMap tiled = plain;
  static uint16_t tiles[2 * 6 * 4];
  CHECK(tiled.tileBytes() <= sizeof(tiles));
  tiled.tiles = tiles;
  const int cols = tiled.tileColumns();
  for (int ty = 0; ty < tiled.tileRows(); ty++) {
    for (int tx = 0; tx < cols; tx++) {
      int lo = 0xFFFF, hi = 0;
      for (int y = ty * 8; y < std::min(MH, ty * 8 + 8); y++) {
        for (int x = tx * 8; x < std::min(MW, tx * 8 + 8); x++) {
          lo = std::min(lo, (int)texels[y * MW + x]);
          hi = std::max(hi, (int)texels[y * MW + x]);
        }
      }
      tiles[(ty * cols + tx) * 2] = (uint16_t)lo;
      tiles[(ty * cols + tx) * 2 + 1] = (uint16_t)hi;
    }
  }
  bool same = true;
  int uniformPixels = 0;
  for (int trial = 0; trial < 2000; trial++) {
    // pixel x -> texel (a x + c, b x + e), depth d0 + dd x, a mild w slope
    // (depths near those of the map, where the tiles must not decide)
    static const float DEPTHS[] = {20000, 31000, 33000, 60000, 10000, 18000};
    float m[16] = {};
    m[0] = (float)(int)(rnd() % 2000 - 1000) / 500.0f;
    m[1] = (float)(int)(rnd() % 2000 - 1000) / 1000.0f;
    m[2] = (float)(int)(rnd() % 2000 - 1000) / 30.0f;
    m[3] = (float)(int)(rnd() % 1000) / 1e5f;
    m[12] = (float)(int)(rnd() % (MW * 2)) - MW / 2;
    m[13] = (float)(int)(rnd() % (MH * 2)) - MH / 2;
    m[14] = DEPTHS[rnd() % 6] + (float)(int)(rnd() % 800 - 400);
    m[15] = 1;
    for (int i = 0; i < 16; i++) plain.screenToMap[i] = tiled.screenToMap[i] = m[i];
    g3::SpanArgs a = {};
    a.n = 1 + (int)(rnd() % 90);
    for (int filter = 0; filter < 2; filter++) {
      g3::DepthMapWalker wp(plain, a, 16, filter != 0);
      g3::DepthMapWalker wt(tiled, a, 16, filter != 0);
      int lp[96], lt[96], np = 0, nt = 0, lit;
      while (int k = wp.next(lit)) {
        for (int i = 0; i < k && np < 96; i++) lp[np++] = lit;
      }
      while (int k = wt.next(lit)) {
        for (int i = 0; i < k && nt < 96; i++) lt[nt++] = lit;
      }
      same &= np == a.n && nt == a.n;
      for (int i = 0; i < std::min(np, nt); i++) {
        same &= lp[i] == lt[i];
        uniformPixels += lp[i] == 0 || lp[i] == g3::DepthMapWalker::LIT_MAX;
      }
    }
  }
  CHECK(same);
  CHECK(uniformPixels > 0);
}
#endif

void testDepthMap() {
#if SHAPOGFX3D_DEPTH_MAP && SHAPOGFX3D_SHADER
  testDepthMapWalkerRuns();
  testDepthMapWalkerTiles();
#endif
#if SHAPOGFX3D_DEPTH_MAP
  static uint16_t pixels[32 * 32];
  static g3::DepthMap map;
  static uint16_t tiles[4 * 4 * 2];
  map.pixels = pixels;
  map.width = map.height = 32;
  map.tiles = tiles;
  map.matrix = g3::mat4f::orthographic(-5, 5, -5, 5, 1, 20) *
               g3::mat4f::lookAt({0, 10, 0}, {0, 0, 0}, {0, 0, -1});
  const g3::Material white = material({1, 1, 1, 1});
#if SHAPOGFX3D_SHADER
  static const g3::Shader shadow = {nullptr, fsShadow, &map};
  g3::Material ground = material({1, 1, 1, 1});
  ground.shader = &shadow;
#else
  const g3::Material &ground = white;
#endif
  for (int k = 0; k < 2; k++) {
    const bool mapOnly = k == 1;
    g3::Graphics3D r;
    begin(r);
    r.beginScene();
    r.lookAt({0, 6, 8}, {0, 0, 0});
    r.beginDepthMap(map);
    r.setMaterial(ground);
    r.putPlane({0, 0, 0}, 10, 10);
    const int before = r.getStats().triCount;
    if (mapOnly) r.setDepthMapFlags(g3::DepthMapFlags::DEFAULT |
                                    g3::DepthMapFlags::MAP_ONLY);
    r.setMaterial(white);
    r.putPlane({0, 2, 0}, 2, 2);
    r.endScene();
    const g3::Stats st = r.getStats();
    CHECK_EQ(st.depthMapTriangles, 4);
    CHECK_EQ(st.triCount - before, mapOnly ? 0 : 2);
    // ndc z of view z -8 and -10 under orthographic(1, 20), to 0..65535
    auto expect = [](float zv) {
      const float ndc = -2.0f / 19.0f * zv - 21.0f / 19.0f;
      return (ndc + 1.0f) * 32767.5f;
    };
    CHECK(std::fabs(pixels[16 * 32 + 16] - expect(-8)) < 40);
    CHECK(std::fabs(pixels[2 * 32 + 2] - expect(-10)) < 40);
#if SHAPOGFX3D_SHADER
    g2::OwnedSurface out = g2::createSurface(TARGET, W, H);
    std::fill(tiles, tiles + 32, (uint16_t)0x1234);
    render(r, out);
    // beginRender() filled in the tiles: nearest and farthest of 8 x 8
    bool tilesOk = true;
    for (int t = 0; t < 16; t++) {
      int lo = 0xFFFF, hi = 0;
      for (int y = t / 4 * 8; y < t / 4 * 8 + 8; y++) {
        for (int x = t % 4 * 8; x < t % 4 * 8 + 8; x++) {
          lo = std::min(lo, (int)pixels[y * 32 + x]);
          hi = std::max(hi, (int)pixels[y * 32 + x]);
        }
      }
      tilesOk &= tiles[t * 2] == lo && tiles[t * 2 + 1] == hi;
    }
    CHECK(tilesOk);
    g2::Graphics2D g(out.surface());
    const g3::mat4f vp = g3::mat4f::perspective(1.0f, (float)W / H, 0.5f, 100.0f) *
                         g3::mat4f::lookAt({0, 6, 8}, {0, 0, 0}, {0, 1, 0});
    g3::vec2f s;
    // under the occluder seen past it: (0, 0, 0.8) is behind it from the
    // camera, so look at a point beside: the shadow falls straight down
    if (mapOnly) {
      CHECK(g3::projectToScreen(vp, {0, 0, 0}, W, H, s));
      CHECK(near(g.getPixel((int)s.x, (int)s.y), 255, 0, 0, 8));
    }
    CHECK(g3::projectToScreen(vp, {3.5f, 0, 3.5f}, W, H, s));
    CHECK(near(g.getPixel((int)s.x, (int)s.y), 0, 255, 0, 8));
#endif
  }
#endif
}

void testDepthOfField() {
  if (TARGET == Pf::RGB444) return;
  constexpr bool SWAPPED = TARGET == Pf::RGB565_SWAPPED;
  auto logical = [](uint16_t raw) { return SWAPPED ? g2::bswap16(raw) : raw; };
  // Regions at an odd column of rows of SW pixels; the margins in
  // another buffer than the region, as a renderer of strips gives them
  constexpr int WMAX = 37, HMAX = 11, X0 = 3, SW = 45, MMAX = 8;
  static uint16_t region[HMAX * SW], margins[2 * MMAX * SW], before[(HMAX + 2 * MMAX) * SW];
  alignas(4) static uint16_t depth[HMAX * (WMAX + 1)];
  static uint32_t work[4096];
  uint32_t seed = 7;
  auto rnd = [&]() { return seed = seed * 1664525u + 1013904223u, seed >> 8; };
  bool exact = true, flatOk = true, unread = true;
  // (a stride of the depth equal to the width and a larger one; then an even
  // height, an even width, both)
  for (int pass = 0; pass < 15; pass++) {
    const int kind = pass / 3, size = 1 + pass % 3;
    const int RW = kind >= 3 ? WMAX - 1 : WMAX, RH = kind == 2 || kind == 4 ? HMAX - 1 : HMAX;
    const int DS = kind == 0 ? RW : RW + 1;
    g3::DepthOfField dof;
    dof.size = size;
    dof.focus = 10, dof.aperture = 2, dof.scale = 256;
    dof.prepare();
    const int n = 1 << size, m = dof.margin(), half = n / 2;
    CHECK_EQ(m, n);
    CHECK(dof.workBytes(RW, RH) <= sizeof(work));
    CHECK(dof.weights[(10 * 256) >> g3::DepthOfField::LUT_SHIFT] <= 2);  // (the middle of its depths)
    CHECK_EQ(dof.weights[g3::DepthOfField::LUT_SIZE - 1], 64);
    {
      g3::DepthOfField z = dof;
      z.zone = 0.2f;  // sharp from 8.33 to 12.5
      z.prepare();
      CHECK_EQ(z.weights[(9 * 256) >> g3::DepthOfField::LUT_SHIFT], 0);
      CHECK_EQ(z.weights[(12 * 256) >> g3::DepthOfField::LUT_SHIFT], 0);
      CHECK(z.weights[(14 * 256) >> g3::DepthOfField::LUT_SHIFT] > 0);
    }
    uint16_t *rows[HMAX + 2 * MMAX];
    for (int i = 0; i < RH + 2 * m; i++) {
      rows[i] = i < m ? margins + i * SW : (i < m + RH ? region + (i - m) * SW : margins + (i - RH) * SW);
    }
    for (int i = 0; i < RH * SW; i++) region[i] = (uint16_t)rnd();
    for (int i = 0; i < 2 * MMAX * SW; i++) margins[i] = (uint16_t)rnd();
    for (int i = 0; i < RH * DS; i++) depth[i] = (uint16_t)(rnd() & 0x3FFF);  // up to 64 units
    for (int i = 0; i < RH * DS; i += 5) depth[i] = 10 * 256;                // in focus
    depth[1] = 0xFFFF;
    for (int i = 0; i < RH + 2 * m; i++) std::memcpy(before + i * SW, rows[i], SW * 2);
    g3::depthOfField(dof, TARGET, rows, X0, RW, RH, depth, DS, work);

    // The reference, by the definition
    auto px = [&](int x, int i) {  // logical, row i of rows[], the columns clamped
      x = std::min(std::max(x, X0), X0 + RW - 1);
      return logical(before[i * SW + x]);
    };
    const int hw = (RW + 1) / 2, hh = (RH + 2 * m + 1) / 2;
    static int h1[64][32][3];
    for (int hy = 0; hy < hh; hy++)
      for (int hx = 0; hx < hw; hx++)
        for (int c = 0; c < 3; c++) {
          int sum = 0;
          for (int k = -half; k < half; k++) {
            const int cx = std::min(std::max(hx + k, 0), hw - 1);
            const uint16_t p = px(X0 + 2 * cx, 2 * hy);
            sum += c == 0 ? p >> 11 : (c == 1 ? (p >> 5) & 63 : p & 31);
          }
          h1[hy][hx][c] = (sum + n / 2) / n;
        }
    auto blurAt = [&](int x, int y) {
      const int hy = (y + m) / 2, hx = x / 2;
      int v[3];
      for (int c = 0; c < 3; c++) {
        int sum = 0;
        for (int k = -half; k < half; k++) sum += h1[hy + k][hx][c];
        v[c] = (sum + n / 2) / n;
      }
      return (uint16_t)((v[0] << 11) | (v[1] << 5) | v[2]);
    };
    for (int i = 0; i < RH + 2 * m; i++)
      for (int x = 0; x < SW; x++) {
        const bool inRegion = i >= m && i < m + RH && x >= X0 && x < X0 + RW;
        uint16_t want = before[i * SW + x];
        if (inRegion) {
          const int ry = i - m, rx = x - X0;
          const uint32_t a = dof.weights[depth[ry * DS + rx] >> g3::DepthOfField::LUT_SHIFT];
          const uint16_t own = logical(want);
          const uint16_t c = a >= 64 ? blurAt(rx, ry) : g2::blendAlphaRgb565<6>(own, blurAt(rx, ry), a);
          if (a) want = logical(c);
        }
        if (rows[i][x] != want) exact = false;
      }
    // Rows it does not read: the margins' odd ones, those from readRows() on
    {
      static uint16_t result[HMAX * SW];
      std::memcpy(result, region, sizeof(region));
      for (int i = 0; i < RH + 2 * m; i++) std::memcpy(rows[i], before + i * SW, SW * 2);
      const int readRows = dof.readRows(RH);
      CHECK(readRows <= RH + 2 * m);
      for (int i = 0; i < RH + 2 * m; i++) {
        const bool margin = i < m || i >= m + RH;
        if (margin && ((i & 1) || i >= readRows)) {
          for (int x = 0; x < SW; x++) rows[i][x] = (uint16_t)rnd();
        }
      }
      g3::depthOfField(dof, TARGET, rows, X0, RW, RH, depth, DS, work);
      for (int y = 0; y < RH; y++)
        for (int x = X0; x < X0 + RW; x++)
          if (region[y * SW + x] != result[y * SW + x]) unread = false;
    }
    // A plain color stays
    for (int i = 0; i < RH * SW; i++) region[i] = 0x5A3C;
    for (int i = 0; i < 2 * MMAX * SW; i++) margins[i] = 0x5A3C;
    g3::depthOfField(dof, TARGET, rows, X0, RW, RH, depth, DS, work);
    for (int i = 0; i < RH * SW; i++)
      if (region[i] != 0x5A3C) flatOk = false;
  }
  CHECK(exact);
  CHECK(unread);
  CHECK(flatOk);
}

}  // namespace

void testDepthFeatures() {
  for (int i = 0; i < 16; i++) {
    texWhite[i] = 0xFFFF;
    texWhiteA[i] = 0xFFFF;
  }
  testFog();
  testDepthOutput();
  testDepthMap();
  testDepthOfField();
}
