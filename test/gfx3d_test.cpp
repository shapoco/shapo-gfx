// gfx3d: banded rendering, output formats, transparent clear, texture formats

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "check.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;

#ifndef SHAPOGFX3D_LAYER_MAX  // mirrors the library default
#define SHAPOGFX3D_LAYER_MAX 8
#endif

static constexpr int W = 96, H = 64;
static uint8_t arena[256 * 1024];

static uint16_t tex565[16 * 16];
static uint16_t tex4444[16 * 16];
static uint8_t texG1[16 * 2];
static uint8_t tex444[24 * 16];
static const g3::Texture T565 = {g3::PixelFormat::RGB565_SWAPPED, 16, 16, 32,
                                 tex565};
static const g3::Texture T4444 = {g3::PixelFormat::ARGB4444, 16, 16, 32,
                                  tex4444};
static const g3::Texture TG1 = {g3::PixelFormat::GRAY1, 16, 16, 2, texG1};
static uint16_t tex565n[16 * 16];  // tex565 in native byte order
static const g3::Texture T565N = {g3::PixelFormat::RGB565, 16, 16, 32, tex565n};
static const g3::Texture T444 = {g3::PixelFormat::RGB444, 16, 16, 24, tex444};

static const g3::Material M_RED = {{0.9f, 0.1f, 0.1f, 1},
                                   {0.9f, 0.1f, 0.1f, 1},
                                   nullptr,
                                   g3::BlendMode::NONE,
                                    0, 0, 0, 0};
static const g3::Material M_GLASS = {{0.2f, 0.4f, 1.0f, 0.5f},
                                     {0.2f, 0.4f, 1.0f, 1},
                                     nullptr,
                                     g3::BlendMode::ALPHA,
                                      0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
static const g3::Material M_TEX565 = {{1, 1, 1, 1},
                                      {1, 1, 1, 1},
                                      &T565,
                                      g3::BlendMode::NONE,
                                       0, 0, 0, g3::MaterialFlags::TEXTURE};
static const g3::Material M_TEX4444 = {{1, 1, 1, 1},
                                       {1, 1, 1, 1},
                                       &T4444,
                                       g3::BlendMode::NONE,
                                        0, 0, 0, g3::MaterialFlags::TEXTURE};
static const g3::Material M_TEX565N = {{1, 1, 1, 1},
                                       {1, 1, 1, 1},
                                       &T565N,
                                       g3::BlendMode::NONE,
                                        0, 0, 0, g3::MaterialFlags::TEXTURE};
static const g3::Material M_TEXG1 = {{1, 1, 1, 1},
                                     {1, 1, 1, 1},
                                     &TG1,
                                     g3::BlendMode::NONE,
                                      0, 0, 0, g3::MaterialFlags::TEXTURE};
static const g3::Material M_TEX444 = {{1, 1, 1, 1},
                                      {1, 1, 1, 1},
                                      &T444,
                                      g3::BlendMode::NONE,
                                       0, 0, 0, g3::MaterialFlags::TEXTURE};

static void genTextures() {
  for (int y = 0; y < 16; y++) {
    g2::CursorGray1 c1;
    c1.init(texG1 + y * 2, 0);
    g2::CursorRgb444 c4;
    c4.init(tex444 + y * 24, 0);
    for (int x = 0; x < 16; x++) {
      bool on = ((x >> 2) ^ (y >> 2)) & 1;
      tex565[y * 16 + x] =
          g2::packRgb565Swapped(on ? 1.0f : 0.2f, 0.5f, on ? 0.2f : 1.0f);
      tex565n[y * 16 + x] = g2::bswap16(tex565[y * 16 + x]);
      tex4444[y * 16 + x] =
          g2::makeArgb4444(on ? 15 : 0, 15, 8, 2);  // alpha holes
      c1.write(on);
      c1.next();
      c4.write(g2::makeRgb444(on ? 15 : 3, 8, on ? 3 : 15));
      c4.next();
    }
  }
}

static void buildScene(g3::Graphics3D &r, const g3::Material *mat, float t) {
  r.setPerspectiveProjection(1.0f, (float)W / H, 0.3f, 50.0f);
  r.beginScene();
  r.translate(0, 0, -4);
  r.rotate(0.5f, 1, 0, 0);
  r.enableParallelLight({-0.5f, -1, -0.5f}, {1, 1, 1, 1});
  r.enableEnvironmentLight({0.3f, 0.3f, 0.3f, 1});
  r.pushState();
  r.rotate(t, 0.3f, 1, 0);
  r.setMaterial(*mat);
  r.putCube({0, 0, 0}, {1.5f, 1.5f, 1.5f});
  r.popState();
  r.pushState();
  r.translate(1.2f, 0, 0.5f);
  r.rotate(t * 1.3f, 1, 0.5f, 0);
  r.setMaterial(M_GLASS);
  r.putCube({0, 0, 0}, {1.0f, 1.0f, 1.0f});
  r.popState();
  r.endScene();
}

static g2::Color pixelAt(const g2::Surface &s, int x, int y) {
  g2::Graphics2D g(s);
  return g.getPixel(x, y);
}

static void testBandsAndClear() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  CHECK(r.isInitialized());
  g2::OwnedSurface whole =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::OwnedSurface banded =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  buildScene(r, &M_RED, 0.7f);
  r.beginRender();
  r.render(0, 0, W, H, whole);
  for (int y = 0; y < H; y += 10) r.render(0, y, W, 10, banded, 0, y);
  r.endRender();
  CHECK(std::memcmp(whole.pixels(), banded.pixels(), whole.bytes()) == 0);
  g3::Stats st = r.getStats();
  CHECK(st.triCount > 0 && st.triDropped == 0 && st.spanDropped == 0);

  // Rendering only a sub-rectangle into an offset target
  g2::OwnedSurface part =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::Graphics2D gp(part);
  gp.clear(g2::Colors::MAGENTA);
  r.beginRender();
  r.render(10, 10, 30, 20, part, 12, 14);
  r.endRender();
  for (int y = 0; y < 20; y++) {
    for (int x = 0; x < 30; x++) {
      CHECK_EQ(pixelAt(part, 12 + x, 14 + y), pixelAt(whole, 10 + x, 10 + y));
    }
  }
  CHECK_EQ(pixelAt(part, 11, 14), g2::Colors::MAGENTA);
  CHECK_EQ(pixelAt(part, 12, 13), g2::Colors::MAGENTA);
  CHECK_EQ(pixelAt(part, 42, 14), g2::Colors::MAGENTA);

  // A region reaching past the screen on both sides: only the screen's
  // columns are drawn (and cleared), at their place in the target
  g2::OwnedSurface wide =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W + 40, H);
  g2::Graphics2D gw(wide);
  gw.clear(g2::Colors::MAGENTA);
  r.beginRender();
  r.render(-10, 0, W + 20, H, wide, 5, 0);
  r.endRender();
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W + 40; x++) {
      const int sx = x - 15;  // screen column of target column x
      if (sx >= 0 && sx < W) {
        CHECK_EQ(pixelAt(wide, x, y), pixelAt(whole, sx, y));
      } else {
        CHECK_EQ(pixelAt(wide, x, y), g2::Colors::MAGENTA);
      }
    }
  }

  // Transparent clear keeps the background where nothing is drawn
  g2::OwnedSurface bg =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::Graphics2D gb(bg);
  gb.clear(g2::Colors::GREEN);
  r.disableClear();
  CHECK(!r.isClearEnabled());
  r.beginRender();
  r.render(0, 0, W, H, bg);
  r.endRender();
  const g2::Color clearCol = pixelAt(whole, 0, 0);
  int kept = 0, drawn = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      g2::Color a = pixelAt(whole, x, y), b = pixelAt(bg, x, y);
      if (a == clearCol) {
        CHECK_EQ(b, g2::Colors::GREEN);
        kept++;
      } else if (a == b) {
        drawn++;
      }
    }
  }
  CHECK(kept > 0 && drawn > 0);
  r.deinit();
  CHECK(!r.isInitialized());
}

static void testOutputFormats() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  const g3::Material *mats[] = {&M_RED, &M_TEX565, &M_TEX4444, &M_TEXG1,
                                &M_TEX444};
  for (const g3::Material *m : mats) {
    g2::OwnedSurface s565 =
        g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
    g2::OwnedSurface s444 = g2::createSurface(g2::PixelFormat::RGB444, W, H);
    buildScene(r, m, 0.4f);
    r.beginRender();
    r.render(0, 0, W, H, s565);
    // odd offsets exercise the nibble alignment of RGB444
    for (int y = 0; y < H; y += 7) r.render(1, y, W - 2, 7, s444, 1, y);
    r.endRender();
    CHECK_EQ(r.getStats().triDropped, 0);
    int differing = 0;
    for (int y = 0; y < H; y++) {
      for (int x = 1; x < W - 1; x++) {
        g2::Color a = pixelAt(s565, x, y), b = pixelAt(s444, x, y);
        if (std::abs(g2::colorR(a) - g2::colorR(b)) > 24 ||
            std::abs(g2::colorG(a) - g2::colorG(b)) > 24 ||
            std::abs(g2::colorB(a) - g2::colorB(b)) > 24) {
          differing++;
        }
      }
    }
    // A few pixels may differ where blending rounds differently
    CHECK(differing < W * H / 100);
  }
#if SHAPOGFX_FORMAT_RGB565
  // Native RGB565 output and textures: the same pixels as RGB565_SWAPPED,
  // byte-swapped. The BE-textured scene into a native target, the
  // native-textured one into a BE target.
  for (const g3::Material *m : {&M_RED, &M_TEX565, &M_GLASS}) {
    g2::OwnedSurface be =
        g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
    g2::OwnedSurface nat = g2::createSurface(g2::PixelFormat::RGB565, W, H);
    g2::OwnedSurface beN =
        g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
    buildScene(r, m, 0.4f);
    r.beginRender();
    r.render(0, 0, W, H, be);
    r.render(0, 0, W, H, nat);
    r.endRender();
    buildScene(r, m == &M_TEX565 ? &M_TEX565N : m, 0.4f);
    r.beginRender();
    r.render(0, 0, W, H, beN);
    r.endRender();
    int bad = 0;
    const uint16_t *pb = (const uint16_t *)be.pixels();
    const uint16_t *pn = (const uint16_t *)nat.pixels();
    for (int i = 0; i < W * H; i++) bad += (pn[i] != g2::bswap16(pb[i]));
    CHECK_EQ(bad, 0);
    CHECK(std::memcmp(be.pixels(), beN.pixels(), be.bytes()) == 0);
  }
#endif

  // Unsupported output format is ignored without touching the buffer
  g2::OwnedSurface gray = g2::createSurface(g2::PixelFormat::GRAY1, W, H);
  std::memset(gray.pixels(), 0xFF, gray.bytes());
  r.beginRender();
  r.render(0, 0, W, H, gray);
  r.endRender();
  CHECK_EQ(((uint8_t *)gray.pixels())[0], 0xFF);
}

#if SHAPOGFX3D_TEXTURE && SHAPOGFX3D_BLEND
static void testTextureAlpha() {
  // Holes in an ARGB4444 texture show the background
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0, 1, 0, 1});
  r.setOrthographicProjection(-1, 1, -1, 1, 0.1f, 10);
  r.beginScene();
  r.translate(0, 0, -2);
  r.setMaterial(M_TEX4444);
  r.putCube({0, 0, 0}, {1.6f, 1.6f, 0.2f});
  r.endScene();
  r.beginRender();
  r.render(0, 0, W, H, s);
  r.endRender();
  int green = 0, other = 0;
  for (int y = H / 4; y < H * 3 / 4; y++) {
    for (int x = W / 4; x < W * 3 / 4; x++) {
      if (pixelAt(s, x, y) == g2::Colors::GREEN)
        green++;
      else
        other++;
    }
  }
  CHECK(green > 0 && other > 0);
}
#endif  // SHAPOGFX3D_TEXTURE && SHAPOGFX3D_BLEND

// Every shape must render identically with and without back-face culling:
// otherwise its winding is wrong (the culled version would show the inside).
static void testShapeWinding() {
  static const g3::Material M_CULL = {{0.8f, 0.8f, 0.8f, 1},
                                      {0.8f, 0.8f, 0.8f, 1},
                                      nullptr,
                                      g3::BlendMode::NONE,
                                       0, 0, 0, 0};
  static const g3::Material M_BOTH = {{0.8f, 0.8f, 0.8f, 1},
                                      {0.8f, 0.8f, 0.8f, 1},
                                      nullptr,
                                      g3::BlendMode::NONE,
                                       0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
  struct ShapeCase {
    const char *name;
    void (*put)(g3::Graphics3D &);
  };
  const ShapeCase cases[] = {
      {"cube",
       [](g3::Graphics3D &g) { g.putCube({0, 0, 0}, {1.2f, 1.2f, 1.2f}, 2); }},
      {"plane",
       [](g3::Graphics3D &g) { g.putPlane({0, -0.3f, 0}, 1.5f, 1.5f, 2, 3); }},
      {"disk", [](g3::Graphics3D &g) { g.putDisk({0, -0.3f, 0}, 0.9f, 20); }},
      {"sphere",
       [](g3::Graphics3D &g) { g.putSphereUV({0, 0, 0}, 0.9f, 20, 10); }},
      {"icosphere",
       [](g3::Graphics3D &g) { g.putIcosphere({0, 0, 0}, 0.9f, 2); }},
      {"cylinder",
       [](g3::Graphics3D &g) { g.putCylinder({0, 0, 0}, 0.6f, 1.4f, 18, 2); }},
      {"cone",
       [](g3::Graphics3D &g) {
         g.putCone({0, 0, 0}, 0.8f, 0.2f, 1.4f, 18, 3);
       }},
      {"cone-apex",
       [](g3::Graphics3D &g) {
         g.putCone({0, 0, 0}, 0.8f, 0.0f, 1.4f, 12, 1);
       }},
      {"torus",
       [](g3::Graphics3D &g) { g.putTorus({0, 0, 0}, 0.7f, 0.25f, 20, 10); }},
  };
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  for (const ShapeCase &sc : cases) {
    g2::OwnedSurface a =
        g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
    g2::OwnedSurface b =
        g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
    for (int pass = 0; pass < 2; pass++) {
      r.setPerspectiveProjection(1.0f, (float)W / H, 0.3f, 50.0f);
      r.beginScene();
      r.lookAt({2.2f, 1.6f, 2.6f}, {0, 0, 0});
      r.enableParallelLight({-0.3f, -1, -0.4f}, {1, 1, 1, 1});
      r.enableEnvironmentLight({0.2f, 0.2f, 0.2f, 1});
      r.setMaterial(pass == 0 ? M_CULL : M_BOTH);
      sc.put(r);
      r.endScene();
      r.beginRender();
      r.render(0, 0, W, H, pass == 0 ? a : b);
      r.endRender();
      CHECK_EQ(r.getStats().triDropped, 0);
      CHECK_EQ(r.getStats().badIndices, 0);
    }
    bool same = std::memcmp(a.pixels(), b.pixels(), a.bytes()) == 0;
    if (!same) std::printf("  winding mismatch: %s\n", sc.name);
    CHECK(same);
    // Something must have been drawn
    int drawn = 0;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        if (pixelAt(a, x, y) != g2::Colors::BLACK) drawn++;
      }
    }
    CHECK(drawn > 100);  // flat shapes are foreshortened at this camera angle
  }
}

// Vertex colors modulate the lit color; out-of-range indices are counted and
// dropped
static void testVertexColorAndIndices() {
  static const g3::Vertex verts[4] = {
      {{-1, -1, 0}, {0, 0, 1}, {0, 1}, 0xFFFF0000u},
      {{1, -1, 0}, {0, 0, 1}, {1, 1}, 0xFFFF0000u},
      {{1, 1, 0}, {0, 0, 1}, {1, 0}, 0xFFFF0000u},
      {{-1, 1, 0}, {0, 0, 1}, {0, 0}, 0xFFFF0000u},
  };
  static const g3::VertexBuffer vb = {4, verts};
  static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  static const uint16_t badIdx[6] = {0, 1, 2, 0, 2, 9};
  static const g3::Material M_VC = {{1, 1, 1, 1},
                                    {1, 1, 1, 1},
                                    nullptr,
                                    g3::BlendMode::NONE,
                                     0, 0, 0, g3::MaterialFlags::VERTEX_COLOR};
  static const g3::Material M_NOVC = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE,  0, 0, 0, 0};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  r.setOrthographicProjection(-2, 2, -2, 2, 0.1f, 10);
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  for (int pass = 0; pass < 3; pass++) {
    r.beginScene();
    r.translate(0, 0, -3);
    r.enableEnvironmentLight({1, 1, 1, 1});
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb,
                          pass == 2 ? badIdx : idx,
                          pass == 0 ? &M_VC : &M_NOVC};
    r.putPrimitive(prim);
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    g2::Color c = pixelAt(s, W / 2, H / 2);
    if (pass == 0) {
      CHECK(g2::colorR(c) > 200 && g2::colorG(c) < 20 &&
            g2::colorB(c) < 20);  // red
    } else if (pass == 1) {
      CHECK_EQ(c, g2::Colors::WHITE);
      CHECK_EQ(r.getStats().badIndices, 0);
    } else {
      CHECK_EQ(r.getStats().badIndices, 1);
      CHECK_EQ(r.getStats().triCount, 1);  // the second triangle was dropped
    }
  }
}

// Triangles wholly beside, above or below the screen take no record, those
// reaching into it do
static void testOffscreenTriangles() {
  static const g3::Vertex verts[4] = {
      {{-1, -1, 0}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu},
      {{1, -1, 0}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu},
      {{1, 1, 0}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu},
      {{-1, 1, 0}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu},
  };
  static const g3::VertexBuffer vb = {4, verts};
  static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  static const g3::Material M = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setOrthographicProjection(-2, 2, -2, 2, 0.1f, 10);
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  // The quad 2 units wide in a view 4 units wide: centered 3.5 units off,
  // it lies beside the screen (on its rows) or above or below it; 2.5 units
  // off, it reaches half a unit into it
  const float off[4][2] = {{-3.5f, 0}, {3.5f, 0}, {0, -3.5f}, {0, 3.5f}};
  for (int k = 0; k < 8; k++) {
    const float f = k < 4 ? 1.0f : 2.5f / 3.5f;
    r.beginScene();
    r.translate(off[k % 4][0] * f, off[k % 4][1] * f, -3);
    r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &M});
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    const g3::Stats &st = r.getStats();
    CHECK_EQ(st.triCount, k < 4 ? 0 : 2);
    if (k < 4) CHECK_EQ(st.triBytes, (size_t)0);
  }
}

// Vertices of one triangle that share an entry of the vertex cache (their
// indices differ by a multiple of its size) must not replace each other
static void testVertexCacheConflicts() {
  static g3::Vertex verts[257];
  static const uint16_t slots[2][4] = {{0, 1, 2, 3}, {0, 64, 256, 128}};
  static const g3::vec3f corners[4] = {
      {-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}};
  static const g3::Material mat = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
  static const g3::PrimitiveType types[3] = {g3::PrimitiveType::TRIANGLES,
                                             g3::PrimitiveType::TRIANGLE_STRIP,
                                             g3::PrimitiveType::TRIANGLE_FAN};
  static const uint8_t order[3][6] = {
      {0, 1, 2, 0, 2, 3}, {0, 1, 3, 2, 0, 0}, {0, 1, 2, 3, 0, 0}};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  r.setOrthographicProjection(-2, 2, -2, 2, 0.1f, 10);
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  for (int type = 0; type < 3; type++) {
    int covered[2] = {0, 0};
    for (int far = 0; far < 2; far++) {
      uint16_t idx[6];
      for (int i = 0; i < 6; i++) idx[i] = slots[far][order[type][i]];
      for (int i = 0; i < 4; i++) {
        verts[slots[far][i]] = {corners[i], {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE};
      }
      const g3::VertexBuffer vb = {257, verts};
      r.beginScene();
      r.translate(0, 0, -3);
      r.enableEnvironmentLight({1, 1, 1, 1});
      r.putPrimitive({types[type], 0, (uint16_t)(type == 0 ? 6 : 4), &vb, idx, &mat});
      r.endScene();
      CHECK_EQ(r.getStats().triCount, 2);
      r.beginRender();
      r.render(0, 0, W, H, s);
      r.endRender();
      for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) covered[far] += pixelAt(s, x, y) == g2::Colors::WHITE;
      }
    }
    CHECK(covered[0] > 0);
    CHECK_EQ(covered[0], covered[1]);
  }
}

#if SHAPOGFX3D_LINES && SHAPOGFX3D_POINTS
// Points and lines: Bresenham-like coverage, end points, hidden-line removal,
// point size, near-plane clipping, depth bias
static void testPointsAndLines() {
  static const g3::Material M_LINE = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE,  0, 0, 0, 0};
  static const g3::Material M_SOLID = {{0.5f, 0.5f, 0.5f, 1},
                                       {0.5f, 0.5f, 0.5f, 1},
                                       nullptr,
                                       g3::BlendMode::NONE,
                                        0, 0, 0, 0};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  auto render = [&]() {
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
  };
  auto countWhite = [&]() {
    int n = 0;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        if (pixelAt(s, x, y) == g2::Colors::WHITE) n++;
    return n;
  };
  // Orthographic view: x in [-1, 1] spans the width, y scaled by the aspect
  // ratio
  const float ay = (float)H / W;
  auto ortho = [&]() {
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.translate(0, 0, -2);
    r.setMaterial(M_LINE);
  };
  auto sx = [&](float x) { return (int)((x * 0.5f + 0.5f) * W); };
  auto sy = [&](float y) { return (int)((0.5f - y / ay * 0.5f) * H); };

  // Shallow line across the screen: every column has exactly one white pixel
  ortho();
  r.putLine({-0.9f, -0.2f, 0}, {0.9f, 0.3f, 0});
  r.endScene();
  render();
  int badCols = 0, cols = 0;
  for (int x = 0; x < W; x++) {
    int n = 0;
    for (int y = 0; y < H; y++)
      if (pixelAt(s, x, y) == g2::Colors::WHITE) n++;
    if (n == 1)
      cols++;
    else if (n > 1)
      badCols++;
  }
  CHECK(badCols <= 2);  // the end point rows may add one pixel each
  CHECK(cols >= (int)(W * 0.9f) - 2);
  CHECK_EQ(pixelAt(s, sx(-0.9f), sy(-0.2f)),
           g2::Colors::WHITE);  // end points drawn
  CHECK_EQ(pixelAt(s, sx(0.9f), sy(0.3f)), g2::Colors::WHITE);

  // Steep line: exactly one pixel per row over its extent
  ortho();
  r.putLine({-0.1f, -0.5f, 0}, {0.2f, 0.5f, 0});
  r.endScene();
  render();
  int rows = 0, badRows = 0;
  for (int y = 0; y < H; y++) {
    int n = 0;
    for (int x = 0; x < W; x++)
      if (pixelAt(s, x, y) == g2::Colors::WHITE) n++;
    if (n == 1)
      rows++;
    else if (n > 1)
      badRows++;
  }
  CHECK_EQ(badRows, 0);
  CHECK(rows > H / 2);

  // LINE_LOOP closes the loop: a rectangle has pixels on all four edges
  ortho();
  {
    static const g3::Vertex v[4] = {
        {{-0.5f, -0.3f, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
        {{0.5f, -0.3f, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
        {{0.5f, 0.3f, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE},
        {{-0.5f, 0.3f, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE}};
    static const g3::VertexBuffer vb = {4, v};
    static const uint16_t idx[4] = {0, 1, 2, 3};
    g3::Primitive loop = {g3::PrimitiveType::LINE_LOOP, 0, 4, &vb, idx, nullptr};
    r.putPrimitive(loop);
  }
  r.endScene();
  render();
  CHECK(countWhite() > W / 2);
  CHECK_EQ(pixelAt(s, W / 2, sy(0.3f)), g2::Colors::WHITE);   // top edge
  CHECK_EQ(pixelAt(s, W / 2, sy(-0.3f)), g2::Colors::WHITE);  // bottom edge
  CHECK_EQ(pixelAt(s, sx(-0.5f), H / 2), g2::Colors::WHITE);  // left edge
  CHECK_EQ(pixelAt(s, sx(0.5f), H / 2), g2::Colors::WHITE);   // right edge

  // Hidden-line removal: a cube in front hides the middle of the line
  ortho();
  r.putLine({-0.9f, 0, -1}, {0.9f, 0, -1});
  r.setMaterial(M_SOLID);
  r.putCube({0, 0, 0}, {0.6f, 0.6f, 0.6f});
  r.endScene();
  render();
  CHECK(pixelAt(s, W / 2, H / 2) != g2::Colors::WHITE);  // covered by the cube
  CHECK_EQ(pixelAt(s, W / 10, H / 2), g2::Colors::WHITE);  // visible part

  // Points: size 1 draws one pixel, size 3 draws nine
  {
    static const g3::Vertex v[1] = {
        {{0.11f, 0.07f, 0}, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE}};
    static const g3::VertexBuffer vb = {1, v};
    static const uint16_t idx[1] = {0};
    g3::Primitive pts = {g3::PrimitiveType::POINTS, 0, 1, &vb, idx, nullptr};
    ortho();
    r.setPointSize(1);
    r.putPrimitive(pts);
    r.endScene();
    render();
    CHECK_EQ(countWhite(), 1);
    ortho();
    r.setPointSize(3);
    r.putPrimitive(pts);
    r.endScene();
    render();
    CHECK_EQ(countWhite(), 9);
    r.setPointSize(1);
  }

  // Near-plane clipping: a line ending behind the camera is drawn partially
  ortho();
  r.putLine({-0.5f, 0, -1},
            {0.5f, 0, 5});  // second end is behind the camera (view z > -zNear)
  r.endScene();
  render();
  CHECK(countWhite() >= 1);
  CHECK_EQ(r.getStats().triDropped, 0);

  // Depth bias: a line coplanar with a quad is visible with a negative bias,
  // hidden with a positive one
  for (int pass = 0; pass < 2; pass++) {
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.translate(0, 0, -2);
    r.rotate(1.5707963f, 1, 0, 0);  // the plane's +Y now points at the camera
    r.setMaterial(M_SOLID);
    r.putPlane({0, 0, 0}, 1.6f, 1.0f);
    r.setMaterial(M_LINE);
    r.setDepthBias(pass == 0 ? -0.01f : 0.01f);
    r.putLine({-0.7f, 0, 0.3f}, {0.7f, 0, -0.3f});  // in the plane (y = 0)
    r.setDepthBias(0.0f);
    r.endScene();
    render();
    int n = countWhite();
    if (pass == 0) {
      CHECK(n > W / 2);
    } else {
      CHECK_EQ(n, 0);
    }
  }
  CHECK_EQ(r.getStats().badIndices, 0);
}
#endif  // SHAPOGFX3D_LINES && SHAPOGFX3D_POINTS

// Layers, the record layouts and the configurable span pool
static void testLayersAndConfig() {
  static const g3::Material M_BLUE = {{0.1f, 0.2f, 0.9f, 1},
                                      {0.1f, 0.2f, 0.9f, 1},
                                      nullptr,
                                      g3::BlendMode::NONE,
                                       0, 0, 0, 0};
  g3::Graphics3D r;
  g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
  cfg.spanCapacity = 48;
  r.init(cfg);
  CHECK(r.isInitialized());
  CHECK_EQ(r.getStats().spanCapacity, 48);

  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0, 0, 0, 1});
  const float ay = (float)H / W;
  // near: a small blue cube, far: a large red one behind it
  enum Which { FAR_ONLY, NEAR_ONLY, BOTH, BOTH_LAYERED, BOTH_NO_DEPTH };
  auto build = [&](Which which) {
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.disableParallelLight();
    r.enableEnvironmentLight({1, 1, 1, 1});
    if (which == BOTH_NO_DEPTH) r.beginLayer(g3::LayerFlags::NO_DEPTH);
    if (which != FAR_ONLY) {
      r.setMaterial(M_BLUE);
      r.putCube({0, 0, -2}, {0.5f, 0.5f, 0.5f});
    }
    if (which == BOTH_LAYERED) r.beginLayer();
    if (which != NEAR_ONLY) {
      r.setMaterial(M_RED);
      r.putCube({0, 0, -3}, {1.0f, 1.0f, 1.0f});
    }
    r.endScene();
  };
  auto center = [&]() {
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    return pixelAt(s, W / 2, H / 2);
  };

  build(FAR_ONLY);
  const g2::Color colFar = center();
  build(NEAR_ONLY);
  const g2::Color colNear = center();
  CHECK(colFar != colNear);
  CHECK(colFar != g2::Colors::BLACK && colNear != g2::Colors::BLACK);

  // One layer: the depth test puts the near cube in front
  build(BOTH);
  CHECK_EQ(center(), colNear);
  CHECK_EQ(r.getStats().layerCount, 1);
  CHECK_EQ(r.getStats().triDropped, 0);
  CHECK_EQ(r.getStats().spanDropped, 0);
  const size_t bytesWithDepth = r.getStats().triBytes;

#if SHAPOGFX3D_LAYER_MAX >= 2
  // The far cube in a later layer is drawn in front of the near one
  build(BOTH_LAYERED);
  CHECK_EQ(center(), colFar);
  CHECK_EQ(r.getStats().layerCount, 2);
#endif

  // Without depth the primitive added later wins, and its records are smaller
  build(BOTH_NO_DEPTH);
  CHECK_EQ(center(), colFar);
  CHECK_EQ(r.getStats().layerCount, 1);
  const g3::Stats stNoDepth = r.getStats();
  CHECK(stNoDepth.triBytes < bytesWithDepth);
  // 12 bytes of depth plane per primitive (more where the alignment of a
  // 64-bit host rounds the records up)
  const size_t saved = bytesWithDepth - stNoDepth.triBytes;
  CHECK(saved >= 8u * (size_t)stNoDepth.triCount);
  CHECK_EQ(saved % (size_t)stNoDepth.triCount, 0u);

  // beginScene() opens a layer implicitly; beyond the table the calls are
  // counted and the primitives stay in the current layer
  r.beginScene();
  for (int i = 0; i < 200; i++) {
    r.beginLayer();
    r.setMaterial(M_RED);
    r.putCube({0, 0, -3}, {0.2f, 0.2f, 0.2f});
  }
  r.endScene();
  const g3::Stats stMany = r.getStats();
  CHECK(stMany.layerCount >= 1);
  CHECK_EQ(stMany.layersDropped, 200 - stMany.layerCount);
  CHECK_EQ(stMany.triDropped, 0);

  // A flat untextured primitive needs a smaller record than a textured one
  auto bytesPerTri = [&](const g3::Material &m) {
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.disableParallelLight();
    r.enableEnvironmentLight({1, 1, 1, 1});
    r.setMaterial(m);
    r.putCube({0, 0, -3}, {1.0f, 1.0f, 1.0f});
    r.endScene();
    const g3::Stats st = r.getStats();
    CHECK(st.triCount > 0);
    return (double)st.triBytes / st.triCount;
  };
  const double plain = bytesPerTri(M_RED);
#if SHAPOGFX3D_TEXTURE
  CHECK(bytesPerTri(M_TEX565) > plain);
#endif
  CHECK(plain < (double)(sizeof(float) * 32));
  // primitiveBytes() is what a primitive really costs: the lit cube is flat
  // (equal vertex colors) with depth, the textured one flat with depth and
  // texture coordinates
  CHECK_EQ(plain, (double)r.primitiveBytes(true, false, false));
#if SHAPOGFX3D_TEXTURE
  CHECK_EQ(bytesPerTri(M_TEX565), (double)r.primitiveBytes(true, false, true));
#endif
  CHECK(r.primitiveBytes(false, false, false) <
        r.primitiveBytes(true, false, false));
  {
    // Each further render context adds a 2-byte link per primitive
    g3::Config cfg2 = cfg;
    cfg2.renderContexts = 2;
    g3::Graphics3D r2;
    r2.init(cfg2);
    CHECK_EQ(r2.primitiveBytes(true, false, false),
             r.primitiveBytes(true, false, false) + 2);
  }

  // A span pool too small for the scene drops spans instead of overflowing
  cfg.spanCapacity = 1;
  r.init(cfg);
  r.setClearColor({0, 0, 0, 1});
  build(BOTH);
  r.beginRender();
  r.render(0, 0, W, H, s);
  r.endRender();
  CHECK(r.getStats().spanDropped > 0);

  // A screen beyond SHAPOGFX_COORD_MAX is refused
#if SHAPOGFX_COORD_MAX < 32767
  r.init((int16_t)(SHAPOGFX_COORD_MAX + 1), 8, arena, sizeof(arena));
  CHECK(!r.isInitialized());
#endif
  r.init((int16_t)SHAPOGFX_COORD_MAX, 8, arena, sizeof(arena));
  CHECK(r.isInitialized());
}

// Triangles sharing an edge leave no pixel between them: every row of a
// convex silhouette made of many triangles is one unbroken run
static void testWatertight() {
  static const g3::Material M_W = {{1, 1, 1, 1},
                                   {1, 1, 1, 1},
                                   nullptr,
                                   g3::BlendMode::NONE,
                                    0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({1, 0, 1, 1});
  const g2::Color clear = g2::makeColor(255, 0, 255);
  int gaps = 0, lit = 0;
  for (int i = 0; i < 12; i++) {
    const float t = 0.37f * (float)i;
    r.setPerspectiveProjection(1.0f, (float)W / H, 0.3f, 50.0f);
    r.beginScene();
    r.translate(0, 0, -3.2f);
    r.rotate(0.4f + t, 1, 0.2f, 0);
    r.rotate(t * 1.7f, 0, 1, 0);
    r.enableEnvironmentLight({0.3f, 0.3f, 0.3f, 1});
    r.enableParallelLight({-0.5f, -1, -0.5f}, {1, 1, 1, 1});
    r.setMaterial(M_W);
    if (i & 1) {
      r.putIcosphere({0, 0, 0}, 1.2f, 3);
    } else {
      r.putPlane({0, 0, 0}, 2.0f, 2.0f, 13, 11);
    }
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    for (int y = 0; y < H; y++) {
      int x0 = W, x1 = -1;
      for (int x = 0; x < W; x++) {
        if (pixelAt(s, x, y) != clear) {
          x0 = std::min(x0, x);
          x1 = std::max(x1, x);
        }
      }
      for (int x = x0 + 1; x < x1; x++) {
        if (pixelAt(s, x, y) == clear) gaps++;
      }
      if (x1 >= x0) lit += x1 - x0 + 1;
    }
  }
  CHECK_EQ(gaps, 0);
  CHECK(lit > W * H);
}

// A smooth triangle whose colors change too fast for its record (a sliver) is
// stored flat, in the color of its first vertex and in no more memory than a
// flat one, and the triangles around it are not disturbed
[[maybe_unused]] static void testSteepColors() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  r.enableEnvironmentLight({1, 1, 1, 1});
  // Pixels, y up, origin in the middle of the screen
  r.setOrthographicProjection(-W / 2, W / 2, -H / 2, H / 2, 0.1f, 10);
  g3::Material m = {};
  m.diffuse = m.ambient = {1, 1, 1, 1};
  m.blendMode = g3::BlendMode::NONE;
  m.flags = g3::MaterialFlags::DOUBLE_SIDED | g3::MaterialFlags::VERTEX_COLOR;
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  size_t bytes[2];
  for (int smooth = 0; smooth < 2; smooth++) {
    r.beginScene();
    r.translate(0, 0, -2);
    // Before and after it, a flat triangle on the left and on the right
    for (int k = 0; k < 3; k++) {
      const float x = (k - 1) * 20.0f;
      const g2::Color c = k == 1 ? 0xFF00FF00u : 0xFFFF0000u;
      g3::Vertex v[3] = {{{x + 0.3f, -20, 0}, {0, 0, 1}, {0, 0}, c},
                         {{x + 0.3f, 20, 0}, {0, 0, 1}, {0, 0}, c},
                         {{x + 0.7f, 0, 0}, {0, 0, 1}, {0, 0}, c}};
      if (k != 1) {
        v[2].position.x = x + 8;
      } else if (smooth) {
        v[1].color = v[2].color = 0xFFFF00FFu;  // 0.4 px from the green
      }
      const g3::VertexBuffer vb = {3, v};
      static const uint16_t idx[3] = {0, 1, 2};
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, &m});
    }
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    bytes[smooth] = r.getStats().triBytes;
    CHECK_EQ(r.getStats().triCount, 3);
    CHECK_EQ(pixelAt(s, W / 2, H / 2), 0xFF00FF00u);
    CHECK_EQ(pixelAt(s, W / 2 - 20 + 2, H / 2), 0xFFFF0000u);
    CHECK_EQ(pixelAt(s, W / 2 + 20 + 2, H / 2), 0xFFFF0000u);
  }
  CHECK_EQ(bytes[0], bytes[1]);
}

// The setup reads the vertices of a triangle that lies within the guard band
// from the vertex stage and those of a clipped one from the pieces the
// clipping made. Depth, colors and texture coordinates must arrive either way:
// a triangle reaching far beyond the guard band, and a small one on the same
// plane with the same attributes there, give the same picture (float build,
// see testFarVertex()).
[[maybe_unused]] static void testClippedAttributes() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  r.enableEnvironmentLight({1, 1, 1, 1});
  const float ay = (float)H / W;
  r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
  const float px[3] = {-400, 400, 0}, py[3] = {-300, -300, 500};
  g2::OwnedSurface pic[2] = {
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H),
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H)};
  // Flat or smooth, textured or not, with and without a depth plane
  for (int variant = 0; variant < 8; variant++) {
    const bool smooth = variant & 1, textured = variant & 2;
    g3::Material m = {};
    m.diffuse = m.ambient = {1, 1, 1, 1};
    m.blendMode = g3::BlendMode::NONE;
    m.flags =
        g3::MaterialFlags::DOUBLE_SIDED | g3::MaterialFlags::VERTEX_COLOR;
    if (textured) {
      m.texture = &T565;
      m.flags |= g3::MaterialFlags::TEXTURE;
    }
    for (int k = 0; k < 2; k++) {  // reaching beyond the guard band, or not
      r.beginScene();
      if (variant & 4) r.beginLayer(g3::LayerFlags::NO_DEPTH);
      r.translate(0, 0, -2);
      r.setMaterial(M_RED);
      r.putCube({0, 0, -0.5f}, {4, 4, 1});  // its front face is at z = 0
      g3::Vertex v[3];
      for (int i = 0; i < 3; i++) {
        const float x = px[i] * (k ? 0.01f : 1), y = py[i] * (k ? 0.01f : 1);
        const auto channel = [](float c) { return (uint32_t)(c + 0.5f); };
        const uint32_t red = smooth ? channel(120 + 0.25f * x) : 120;
        const uint32_t green = smooth ? channel(100 + 0.3f * y) : 100;
        const uint32_t blue = smooth ? channel(200 - 0.1f * x) : 200;
        // In front of the box on the right half of the screen
        v[i] = {{x, y, 0.002f * x},
                {0, 0, 1},
                {0.3f * x + 0.1f * y + 0.5f, 0.2f * y - 0.1f * x + 0.5f},
                0xFF000000u | (red << 16) | (green << 8) | blue};
      }
      const g3::VertexBuffer vb = {3, v};
      static const uint16_t idx[3] = {0, 1, 2};
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, &m});
      r.endScene();
      r.beginRender();
      r.render(0, 0, W, H, pic[k]);
      r.endRender();
      CHECK_EQ(r.getStats().triDropped, 0);
    }
    int wrong = 0, box = 0;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        const uint32_t a = pixelAt(pic[0], x, y), b = pixelAt(pic[1], x, y);
        for (int sh = 0; sh < 24; sh += 8) {
          // (a step of RGB565)
          if (std::abs((int)(a >> sh & 255) - (int)(b >> sh & 255)) > 9) {
            wrong++;
            break;
          }
        }
        if (b == pixelAt(pic[1], 0, 0)) box++;
      }
    }
    // At the borders of texels some pixels (1 to 2.5%) fall on the other side
    CHECK(wrong <= (textured ? W * H / 25 : 0));
    if (!(variant & 4) && !textured) {
      CHECK(std::abs(box - W * H / 2) <= H);
    }
  }
}

// A vertex far beyond the screen (and the guard band of the setup): the
// float build clips the triangle to the guard band in screen space, so its
// coverage stays exact; the fixed-point build clamps the vertex, which bends
// the edges (only checked for the float build)
static void testFarVertex() {
  static const g3::Material M_F = {{1, 1, 1, 1},
                                   {1, 1, 1, 1},
                                   nullptr,
                                   g3::BlendMode::NONE,
                                    0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0, 0, 0, 1});
  const float ay = (float)H / W;
  // Orthographic: x in [-1, 1] spans the width
  const float px[3] = {-0.5f, -0.3f, 400.0f}, py[3] = {0.2f, 0.5f, -150.0f};
  r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
  r.beginScene();
  r.translate(0, 0, -2);
  r.setMaterial(M_F);
  {
    g3::Vertex v[3];
    for (int i = 0; i < 3; i++) {
      v[i] = {{px[i], py[i], 0}, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE};
    }
    const g3::VertexBuffer vb = {3, v};
    static const uint16_t idx[3] = {0, 1, 2};
    r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, nullptr});
  }
  r.endScene();
  r.beginRender();
  r.render(0, 0, W, H, s);
  r.endRender();
  // Exact coverage of the pixel centers, by edge functions in screen space
  float sxv[3], syv[3];
  for (int i = 0; i < 3; i++) {
    sxv[i] = (px[i] * 0.5f + 0.5f) * W;
    syv[i] = (0.5f - py[i] / ay * 0.5f) * H;
  }
  int wrong = 0, inside = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const double cx = x + 0.5, cy = y + 0.5;
      double e[3];
      bool in = true, near = false;
      for (int k = 0; k < 3; k++) {
        const int j = (k + 1) % 3;
        const double ex = sxv[j] - sxv[k], ey = syv[j] - syv[k];
        e[k] = ((cx - sxv[k]) * ey - (cy - syv[k]) * ex) /
               std::sqrt(ex * ex + ey * ey);
        if (std::fabs(e[k]) < 0.01) near = true;
      }
      const bool pos = e[0] > 0 && e[1] > 0 && e[2] > 0;
      const bool neg = e[0] < 0 && e[1] < 0 && e[2] < 0;
      in = pos || neg;
      if (in) inside++;
      if (!near && in != (pixelAt(s, x, y) != g2::Colors::BLACK)) wrong++;
    }
  }
  CHECK(inside > W * H / 8);
#if SHAPOGFX3D_FIXED_POINT
  (void)wrong;  // clamped: see spec/12_rendering_pipeline.md, "Fixed-point vertex stage"
#else
  CHECK_EQ(wrong, 0);
#endif
}

// Two render contexts: the halves of the frame rendered at the same time on
// two threads match a render in one call byte for byte
// Opaque triangles parallel to the screen, each at its own depth, so that the
// nearest one at a pixel is certain: a row of many spans must equal the
// triangles drawn one by one, farthest first, also when the region is cut
// into columns (the hints of a span search belong to one call)
static void testManySpans() {
  constexpr int SW = 240, SH = 24, N = 90;
  g3::Graphics3D r;
  r.init(SW, SH, arena, sizeof(arena));
  CHECK(r.isInitialized());
  r.disableParallelLight();
  r.disableEnvironmentLight();
  g2::OwnedSurface whole = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, SW, SH);
  g2::OwnedSurface painted = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, SW, SH);
  g2::OwnedSurface columns = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, SW, SH);
  std::vector<g3::Vertex> v(N * 3);
  std::vector<g3::Material> m(N);
  const uint16_t tri[3] = {0, 1, 2};
  uint32_t seed = 1;
  auto rnd = [&](int n) { return (int)((seed = seed * 1664525u + 1013904223u) >> 16) % n; };
  auto begin = [&] {
    r.beginScene();
    r.loadIdentity();
    r.setPerspectiveProjection(1.0f, (float)SW / SH, 0.5f, 100.0f);
  };
  auto put = [&](int i) {
    const g3::VertexBuffer vb = {3, &v[i * 3]};
    r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, tri, &m[i]});
  };
  for (int round = 0; round < 24; round++) {
    // From many narrow triangles to few wide ones
    const int width = 6 << (round % 6);
    for (int i = 0; i < N; i++) {  // the higher i, the farther
      const float z = 2.0f + 0.25f * (float)i;
      const float s = z * std::tan(0.5f) * 2 / SH;  // units per pixel
      const int cx = rnd(SW + 20) - 10, cy = rnd(SH);
      for (int k = 0; k < 3; k++) {
        g3::Vertex &p = v[i * 3 + k];
        p = {};
        p.position = {((float)(cx + rnd(width) - width / 2) - SW / 2) * s, ((float)(cy + rnd(SH * 2) - SH) - SH / 2) * s, -z};
        p.normal = {0, 0, 1};
      }
      m[i] = {};
      m[i].blendMode = g3::BlendMode::NONE;
      m[i].diffuse = {(float)(i % 5) / 4, (float)(i / 5 % 5) / 4, (float)(i / 25) / 4, 1};
      m[i].ambient = m[i].diffuse;
      m[i].flags = g3::MaterialFlags::DOUBLE_SIDED;
    }
    r.setClearColor({0.5f, 0.5f, 0.5f, 1});
    begin();
    for (int i = 0; i < N; i++) put((i * 37 + round) % N);
    r.endScene();
    r.beginRender();
    r.render(0, 0, SW, SH, whole);
    static const int CUTS[] = {240, 170, 101, 90, 37, 0};  // right to left
    for (int c = 1; c < 6; c++) {
      r.render((int16_t)CUTS[c], 0, (int16_t)(CUTS[c - 1] - CUTS[c]), SH, columns, (int16_t)CUTS[c], 0);
    }
    r.endRender();
    const g3::Stats st = r.getStats();
    CHECK(st.triDropped == 0 && st.spanDropped == 0);
    CHECK(std::memcmp(whole.pixels(), columns.pixels(), whole.bytes()) == 0);
    for (int i = N - 1; i >= 0; i--) {
      if (i == N - 2) r.disableClear();
      begin();
      put(i);
      r.endScene();
      r.beginRender();
      r.render(0, 0, SW, SH, painted);
      r.endRender();
    }
    CHECK(std::memcmp(whole.pixels(), painted.pixels(), whole.bytes()) == 0);
  }
}

// Two surfaces that pass through each other: a red one facing the viewer and a
// green one tilted through it, whose line of intersection is known
static void testIntersections() {
  g3::Graphics3D r;
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g3::Material red = {}, green = {};
  red.flags = green.flags = g3::MaterialFlags::DOUBLE_SIDED;
  red.diffuse = red.ambient = {1, 0, 0, 1};
  green.diffuse = green.ambient = {0, 1, 0, 1};
  constexpr float Z = -5, DX = 0.8f, DY = 0.3f;  // green: z = Z + DX x + DY y
  const uint16_t idx[6] = {0, 1, 2, 2, 1, 3};
  enum { RED = 1, GREEN = 2, LAYERS = 4 };
  // The surfaces of `what`, red first or last
  auto draw = [&](int what, bool redFirst) {
    r.setClearColor({0, 0, 0, 1});
    r.beginScene();
    r.loadIdentity();
    r.setPerspectiveProjection(0.6f, (float)W / H, 0.5f, 50.0f);
    for (int k = 0; k < 2; k++) {
      const bool isRed = (k == 0) == redFirst;
      if (!(what & (isRed ? RED : GREEN))) continue;
      if (what & LAYERS) r.beginLayer();
      g3::Vertex v[4] = {};
      for (int i = 0; i < 4; i++) {
        const float x = (i & 1) ? 3.0f : -3.0f, y = (i & 2) ? 3.0f : -3.0f;
        v[i].position = {x, y, isRed ? Z : Z + DX * x + DY * y};
        v[i].normal = {0, 0, 1};
      }
      const g3::VertexBuffer vb = {4, v};
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, isRed ? &red : &green});
    }
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    return pixelAt(s, W / 2, H / 2);
  };
  // The part of the screen that both cover, less 1.5 pixels beside the line,
  // against the color on either side: the pixels that are wrong
  auto wrong = [&](g2::Color redNear, g2::Color greenNear) {
    const float unit = 2 * 5 * std::tan(0.3f) / H;  // of a pixel at Z
    const float margin = 1.5f * unit * std::sqrt(DX * DX + DY * DY);
    int n = 0;
    for (int y = 8; y < H - 8; y++) {
      for (int x = 24; x < W - 24; x++) {
        const float d = DX * ((float)x + 0.5f - W / 2) * unit - DY * ((float)y + 0.5f - H / 2) * unit;
        if (std::fabs(d) < margin) continue;
        n += pixelAt(s, x, y) != (d > 0 ? greenNear : redNear);
      }
    }
    return n;
  };

  r.init(W, H, arena, sizeof(arena));
  r.enableEnvironmentLight({1, 1, 1, 1});
  const g2::Color R = draw(RED, true), G = draw(GREEN, true);
  CHECK(R != G);
  // The later layer is in front, crossing or not
  draw(RED | GREEN | LAYERS, true);
  CHECK_EQ(wrong(G, G), 0);
  draw(RED | GREEN | LAYERS, false);
  CHECK_EQ(wrong(R, R), 0);
  for (int first = 0; first < 2; first++) {
    draw(RED | GREEN, first);
#if SHAPOGFX3D_INTERSECT
    CHECK_EQ(wrong(R, G), 0);
    CHECK_EQ(r.getStats().spanDropped, 0);
#else
    CHECK(wrong(R, G) > 0);
#endif
  }
#if SHAPOGFX3D_INTERSECT && SHAPOGFX3D_BLEND
  // One of them translucent: blended where it is in front, else hidden
  green.diffuse.a = 0.5f;
  green.blendMode = g3::BlendMode::ALPHA;
  const g2::Color GR = draw(RED | GREEN | LAYERS, true);
  CHECK(GR != R && GR != G);
  for (int first = 0; first < 2; first++) {
    draw(RED | GREEN, first);
    CHECK_EQ(wrong(R, GR), 0);
  }
  green.diffuse.a = 1;
  green.blendMode = g3::BlendMode::NONE;
#endif
  // A pool too small for the pieces drops spans and nothing worse
  for (int cap = 1; cap < 5; cap++) {
    g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
    cfg.spanCapacity = cap;
    r.init(cfg);
    r.enableEnvironmentLight({1, 1, 1, 1});
    draw(RED | GREEN, cap & 1);
    CHECK(r.getStats().spanPeak <= cap);
  }
}

// Rectangles in one plane, where only the order they were added in decides
static void testEqualDepths() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.setClearColor({0, 0, 0, 1});
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g3::Material m[3] = {};
  for (int i = 0; i < 3; i++) {
    m[i].blendMode = g3::BlendMode::NONE;
    m[i].flags = g3::MaterialFlags::DOUBLE_SIDED;
  }
  m[0].diffuse = m[0].ambient = {1, 0, 0, 1};
  m[1].diffuse = m[1].ambient = {0, 1, 0, 1};
  m[2].diffuse = m[2].ambient = {0, 0, 1, 0.5f};
  m[2].blendMode = g3::BlendMode::ALPHA;
  // The color at the center with the rectangles of these materials
  auto draw = [&](std::vector<int> order, uint32_t flags) {
    r.beginScene();
    r.loadIdentity();
    r.setPerspectiveProjection(1.0f, (float)W / H, 0.5f, 100.0f);
    r.beginLayer(flags);
    for (int k : order) {
      g3::Vertex v[4] = {};
      for (int i = 0; i < 4; i++) {
        v[i].position = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, -3};
        v[i].normal = {0, 0, 1};
      }
      const g3::VertexBuffer vb = {4, v};
      const uint16_t idx[6] = {0, 1, 2, 2, 1, 3};
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &m[k]});
    }
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    return pixelAt(s, W / 2 + 3, H / 2 - 5);
  };
  const g2::Color red = draw({0}, 0), green = draw({1}, 0);
  CHECK(red != green);
  CHECK_EQ(draw({0, 1}, 0), red);
  CHECK_EQ(draw({1, 0}, 0), green);
  CHECK_EQ(draw({0, 1}, g3::LayerFlags::NO_DEPTH), green);
#if SHAPOGFX3D_BLEND
  const g2::Color decal = draw({0, 2}, 0);
  CHECK(decal != red);
  int uneven = 0;  // the same all over the spans, whichever way they are drawn
  for (int y = H / 2 - 12; y < H / 2 + 12; y++) {
    for (int x = W / 2 - 14; x < W / 2 + 14; x++) uneven += pixelAt(s, x, y) != decal;
  }
  CHECK_EQ(uneven, 0);
  CHECK_EQ(draw({2, 0}, 0), red);
  CHECK_EQ(draw({0, 2, 1}, 0), decal);
  CHECK_EQ(draw({0, 2}, g3::LayerFlags::NO_DEPTH), decal);
  CHECK_EQ(draw({2, 0}, g3::LayerFlags::NO_DEPTH), red);
#endif
}

static void testRenderContexts() {
  g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
  cfg.renderContexts = 2;
  g3::Graphics3D r;
  r.init(cfg);
  CHECK(r.isInitialized());
  g2::OwnedSurface whole =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::OwnedSurface split =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  for (int i = 0; i < 4; i++) {
    buildScene(r, &M_RED, 0.3f + 0.9f * (float)i);
    r.beginRender();
    r.render(0, 0, W, H, whole);
    std::thread t1(
        [&] { r.render(1, 0, H / 2, W, H - H / 2, split, 0, H / 2); });
    r.render(0, 0, 0, W, H / 2, split);
    t1.join();
    r.render(2, 0, 0, W, H, split);  // no such context: draws nothing
    r.endRender();
    CHECK(std::memcmp(whole.pixels(), split.pixels(), whole.bytes()) == 0);
  }
  CHECK(r.getStats().spanPeak > 0);
  CHECK_EQ(r.getStats().spanDropped, 0);
}

// A frame built and rendered in bands (setBuildRows()) is that of the whole
// scene byte for byte, and each band holds fewer primitives
static void testBuildRows() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  g2::OwnedSurface whole =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::OwnedSurface bands =
      g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  auto build = [&](int i) {
    r.beginScene();
    r.setPerspectiveProjection(1.0f, (float)W / H, 0.1f, 20.0f);
    r.translate(0, 0, -2.5f);
    r.enableEnvironmentLight({0.3f, 0.3f, 0.3f, 1});
    r.enableParallelLight({-0.4f, -0.7f, -0.5f}, {0.7f, 0.7f, 0.7f, 1});
    r.rotate(0.3f + 0.7f * (float)i, 0.5f, 1, 0.2f);
    r.setMaterial(M_RED);
    r.putTorus({0, 0, 0}, 0.8f, 0.3f);
    r.putCube({0.2f, 0.1f, 0}, {0.9f, 0.9f, 0.9f}, 2);
    // (reaches beyond the guard band: clipped)
    r.putPlane({0, -0.8f, 0}, 400, 400);
    r.setMaterial(M_GLASS);
    r.putSphereUV({-0.2f, 0.3f, 0.6f}, 0.5f);
#if SHAPOGFX3D_LINES
    r.putWireCube({0, 0, 0}, {1.9f, 1.9f, 1.9f});
#endif
#if SHAPOGFX3D_POINTS
    static g3::Vertex dots[40];
    static uint16_t dotIndices[40];
    for (int k = 0; k < 40; k++) {
      const float a = 0.7f * (float)k;
      dots[k] = {{1.1f * std::cos(a), -1.0f + 0.05f * (float)k,
                  1.1f * std::sin(a)}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu};
      dotIndices[k] = (uint16_t)k;
    }
    const g3::VertexBuffer dotBuffer = {40, dots};
    r.setPointSize(1 + i);
    r.putPrimitive({g3::PrimitiveType::POINTS, 0, 40, &dotBuffer, dotIndices,
                    &M_RED});
#endif
    r.endScene();
  };
  for (int i = 0; i < 6; i++) {
    r.setBuildRows(0, H);
    build(i);
    r.beginRender();
    r.render(0, 0, W, H, whole);
    r.endRender();
    const int all = r.getStats().triCount;
    for (int rows : {H / 2, 7, 1}) {
      std::memset(bands.pixels(), 0x55, bands.bytes());
      int most = 0;
      for (int y = 0; y < H; y += rows) {
        r.setBuildRows(y, rows);
        build(i);
        r.beginRender();
        r.render(0, (int16_t)y, W, (int16_t)rows, bands, 0, (int16_t)y);
        r.endRender();
        most = std::max(most, r.getStats().triCount);
      }
      CHECK(std::memcmp(whole.pixels(), bands.pixels(), whole.bytes()) == 0);
      CHECK(most < all);
    }
  }
  // Rows beyond the screen: nothing is kept
  r.setBuildRows(H, 10);
  build(0);
  CHECK_EQ(r.getStats().triCount, 0);
  // init() returns to the whole screen
  r.init(W, H, arena, sizeof(arena));
  build(0);
  CHECK(r.getStats().triCount > 0);
}

// The bounds of n indices
static g3::MeshCluster clusterOf(const g3::Vertex *v, const uint16_t *idx,
                                 int n) {
  g3::MeshCluster m = {};
  g3::vec3f lo = v[idx[0]].position, hi = lo, axis = {0, 0, 0};
  auto normalOf = [&](int i) {
    const g3::vec3f a = v[idx[i]].position;
    return g3::normalize(g3::cross(v[idx[i + 1]].position - a,
                                   v[idx[i + 2]].position - a));
  };
  for (int i = 0; i < n; i++) {
    const g3::vec3f q = v[idx[i]].position;
    lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
    hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
    if (i % 3 == 0) axis = axis + normalOf(i);
  }
  m.center = (lo + hi) * 0.5f;
  for (int i = 0; i < n; i++) {
    const g3::vec3f d = v[idx[i]].position - m.center;
    m.radius = std::max(m.radius, std::sqrt(g3::dot(d, d)));
  }
  axis = g3::normalize(axis);
  m.axis[0] = (int8_t)std::lround(axis.x * 127);
  m.axis[1] = (int8_t)std::lround(axis.y * 127);
  m.axis[2] = (int8_t)std::lround(axis.z * 127);
  const g3::vec3f q = g3::normalize(
      g3::vec3f{(float)m.axis[0], (float)m.axis[1], (float)m.axis[2]});
  float least = 1;
  for (int i = 0; i < n; i += 3) {
    least = std::min(least, g3::dot(q, normalOf(i)));
  }
  const float sine = std::sqrt(std::max(0.0f, 1 - least * least));
  m.cutoff = least <= 0.05f
                 ? 127
                 : (int8_t)std::min(127.0f, std::ceil(sine * 127 + 1));
  m.indexCount = (uint16_t)n;
  return m;
}

// Clusters (Primitive::clusters) change what is computed, never the picture:
// the same records as without them, over random meshes, matrices (mirrored
// and sheared ones too), projections and rows
static void testClusters() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  g2::OwnedSurface a = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::OwnedSurface b = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  uint32_t seed = 1;
  auto rnd = [&](float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 8) / 16777216.0f;
  };
  // Patches of a sphere, each a small fan of triangles with its bounds
  constexpr int N = 48, PER = 6;
  static g3::Vertex vtx[N * (PER + 2)];
  static uint16_t idx[N * PER * 3 + 3];
  static g3::MeshCluster cl[N];
  int differ = 0, drawn = 0;
  for (int trial = 0; trial < 401; trial++) {  // (the last mesh has narrow cones)
    const float bump = trial % 3 == 0 ? 0.3f : 0.02f;
    // Steps: two parallel patches apart from each other in one cluster, whose
    // cone is narrow and whose sphere is large
    const bool steps = trial % 3 == 2;
    g3::vec3f n = {0, 0, 1};
    for (int c = 0; c < N; c++) {
      const bool second = steps && (c & 1);
      if (!second) {
        n = g3::normalize(
            g3::vec3f{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1) + 1e-3f});
      }
      const float height = second ? 0.3f : 1.0f;
      const g3::vec3f u = g3::normalize(g3::cross(
          n, std::fabs(n.x) < 0.7f ? g3::vec3f{1, 0, 0} : g3::vec3f{0, 1, 0}));
      const g3::vec3f v = g3::cross(n, u);
      g3::Vertex *p = &vtx[c * (PER + 2)];
      for (int k = 0; k < PER + 2; k++) {
        const float t = 6.2831853f * (float)(k - 1) / PER;
        const float s = k ? 0.25f : 0.0f;
        p[k] = {};
        p[k].position = n * (height + rnd(-bump, bump)) + u * (s * std::cos(t)) +
                        v * (s * std::sin(t));
        p[k].normal = n;
        p[k].color = 0xFFFFFFFFu;
      }
      p[PER + 1].position = p[1].position;
      for (int k = 0; k < PER; k++) {
        const uint16_t f[3] = {(uint16_t)(c * (PER + 2)),
                               (uint16_t)(c * (PER + 2) + k + 1),
                               (uint16_t)(c * (PER + 2) + k + 2)};
        for (int j = 0; j < 3; j++) idx[(c * PER + k) * 3 + j] = f[j];
      }
    }
    for (int c = 0; c < N; c++) {
      cl[c] = clusterOf(vtx, &idx[c * PER * 3], PER * 3);
      if (!steps) continue;
      cl[c] = clusterOf(vtx, &idx[c * PER * 3], PER * 3 * 2);
      cl[++c] = {{0, 0, 0}, 0, {0, 0, 0}, 127, 0};
    }
    // Indices after those of the clusters are drawn too
    for (int j = 0; j < 3; j++) idx[N * PER * 3 + j] = (uint16_t)j;
    const g3::Material mat = {
        {0.9f, 0.7f, 0.5f, 1},
        {0.9f, 0.7f, 0.5f, 1},
        nullptr,
        g3::BlendMode::NONE,
        0, 0, 0,
        trial % 5 == 4 ? (uint32_t)g3::MaterialFlags::DOUBLE_SIDED : 0u};
    g3::VertexBuffer vb = {};
    vb.vertexCount = N * (PER + 2);
    vb.vertices = vtx;
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0,
                          N * PER * 3 + 3, &vb, idx, &mat};
    const float ang = rnd(0, 6), dist = rnd(0.2f, 5), shear = rnd(-0.6f, 0.6f);
    const g3::vec3f ax = {rnd(-1, 1), rnd(-1, 1), 1.1f};
    const g3::vec3f off = {rnd(-1, 1), rnd(-1, 1), -dist};
    const g3::vec3f sc = {rnd(0.4f, 1.5f), rnd(0.4f, 1.5f),
                          rnd(0.4f, 1.5f) * (trial & 1 ? -1.0f : 1.0f)};
    const int y = (int)rnd(0, H / 2), rows = trial % 4 ? H : (int)rnd(1, H / 2);
    int count[2];
    for (int k = 0; k < 2; k++) {
      prim.clusters = k ? cl : nullptr;
      prim.clusterCount = k ? N : 0;
      r.setBuildRows(trial % 4 ? 0 : y, rows);
      r.beginScene();
      if (trial % 7 == 6) {
        r.setOrthographicProjection(-1.2f, 1.2f, -1, 1, 0.1f, 20);
      } else {
        r.setPerspectiveProjection(1.0f, (float)W / H, 0.1f, 20.0f);
      }
      r.enableEnvironmentLight({0.3f, 0.3f, 0.3f, 1});
      r.enableParallelLight({-0.4f, -0.7f, -0.5f}, {0.7f, 0.7f, 0.7f, 1});
      r.translate(off);
      r.rotate(ang, ax);
      r.scale(sc);
      g3::mat4f sh = g3::mat4f::identity();
      sh.m[4] = shear;
      r.transform(sh);
      r.putPrimitive(prim);
      r.endScene();
      r.beginRender();
      r.render(0, 0, W, H, k ? b : a);
      r.endRender();
      count[k] = r.getStats().triCount;
    }
    differ += count[0] != count[1] ||
              std::memcmp(a.pixels(), b.pixels(), a.bytes()) != 0;
    drawn += count[1];
  }
  CHECK_EQ(differ, 0);
  CHECK(drawn > 1000);
  // ... and they do skip: indices out of range are only counted where read
  for (uint16_t &i : idx) i = 0xFFF0;
  g3::VertexBuffer vb = {};
  vb.vertexCount = 1;
  vb.vertices = vtx;
  const g3::Primitive bad = {g3::PrimitiveType::TRIANGLES, 0, N * PER * 3,
                             &vb, idx, &M_RED, cl, N};
  r.setBuildRows(0, H);
  r.beginScene();
  r.setPerspectiveProjection(1.0f, (float)W / H, 0.1f, 20.0f);
  r.translate(0, 0, -4);
  r.putPrimitive(bad);
  r.endScene();
  const int visited = r.getStats().badIndices;
  r.beginScene();
  r.translate(0, 0, 4);  // behind the viewer
  r.putPrimitive(bad);
  r.endScene();
  const int hidden = r.getStats().badIndices;
  CHECK(visited > 0);
  CHECK(visited < N * PER * 3 * 3 / 4);
  CHECK_EQ(hidden, 0);
}

#if SHAPOGFX3D_SHADER
static void moveBack(const g3::VertexShaderContext &, const g3::VertexIn &in,
                     uint16_t, g3::VertexOut &out) {
  out.position = in.position;
  out.position.x = out.position.x - g3::scalar(20);
}
#endif

// A cluster far beside the screen is skipped, but not where its vertices end
// up elsewhere (skinning, a vertex shader) or a depth map takes it too
static void testClustersKept() {
  static const g3::Vertex v[4] = {
      {{19.5f, -0.5f, -3}, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE},
      {{20.5f, -0.5f, -3}, {0, 0, 1}, {1, 0}, g3::VERTEX_WHITE},
      {{20.5f, 0.5f, -3}, {0, 0, 1}, {1, 1}, g3::VERTEX_WHITE},
      {{19.5f, 0.5f, -3}, {0, 0, 1}, {0, 1}, g3::VERTEX_WHITE}};
  static const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  static const g3::MeshCluster cluster = clusterOf(v, idx, 6);
  g3::VertexBuffer vb = {4, v};
  g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &M_RED,
                     &cluster, 1};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setPerspectiveProjection(1.0f, (float)W / H, 0.1f, 20.0f);
  r.beginScene();
  r.putPrimitive(p);
  r.endScene();
  CHECK_EQ(r.getStats().triCount, 0);
#if SHAPOGFX3D_SKIN
  static const g3::SkinVertex weights[4] = {{{0, 0, 0, 0}, {255, 0, 0, 0}},
                                            {{0, 0, 0, 0}, {255, 0, 0, 0}},
                                            {{0, 0, 0, 0}, {255, 0, 0, 0}},
                                            {{0, 0, 0, 0}, {255, 0, 0, 0}}};
  const g3::mat4f joint = g3::mat4f::translation(-20, 0, 0);
  vb.weights = weights;
  r.beginScene();
  r.setSkin(&joint, 1);
  r.putPrimitive(p);
  r.endScene();
  CHECK_EQ(r.getStats().triCount, 2);
  vb.weights = nullptr;
#endif
#if SHAPOGFX3D_SHADER
  g3::Shader shader = {};
  shader.vertex = moveBack;
  g3::Material mat = M_RED;
  mat.shader = &shader;
  p.material = &mat;
  r.beginScene();
  r.putPrimitive(p);
  r.endScene();
  CHECK_EQ(r.getStats().triCount, 2);
  p.material = &M_RED;
#endif
#if SHAPOGFX3D_DEPTH_MAP
  static uint16_t texels[16 * 16];
  g3::DepthMap map;
  map.pixels = texels;
  map.width = map.height = 16;
  map.matrix = g3::mat4f::orthographic(18, 22, -2, 2, 0.1f, 10);
  r.beginScene();
  r.beginDepthMap(map);
  r.putPrimitive(p);
  r.endDepthMap();
  r.endScene();
  CHECK_EQ(r.getStats().depthMapTriangles, 2);
  CHECK_EQ(r.getStats().triCount, 0);
#endif
}

// A panel for the strip queue: send() queues the strip as a driver would (or
// takes one at a time), and a thread that stands for the DMA copies it to the
// frame, checks that the strips arrive in the order of their rows and
// reports it sent.
struct FakePanel {
  g2::StripQueue *queue = nullptr;
  g2::Surface frame = {};
  int maxInFlight = 1;
  std::mutex lockMutex;  // the port's critical section
  std::mutex m;          // the driver's own
  std::condition_variable cv;
  std::deque<g2::Strip> pending;
  bool stop = false;
  int inFlight = 0, expectY = 0, frameEndY = 0, sentCount = 0, orderErrors = 0, flightErrors = 0;
  bool first = true;

  static void lock(void *u) { ((FakePanel *)u)->lockMutex.lock(); }
  static void unlock(void *u) { ((FakePanel *)u)->lockMutex.unlock(); }
  static void wait(void *) { std::this_thread::yield(); }
  static void send(void *u, const g2::Strip &s) {
    FakePanel &p = *(FakePanel *)u;
    std::lock_guard<std::mutex> g(p.m);
    if (++p.inFlight > p.maxInFlight) p.flightErrors++;
    p.pending.push_back(s);
    p.cv.notify_one();
  }
  void copy(const g2::Strip &s) {
    if (s.first != first || (!s.first && s.y != expectY)) orderErrors++;
    for (int r = 0; r < s.target.height; r++) {
      std::memcpy(frame.linePtr(s.y + r) + s.x * 2, s.target.linePtr(r), (size_t)s.target.width * 2);
    }
    expectY = s.y + s.target.height;
    first = s.last;
    sentCount++;
  }
  void run() {
    for (;;) {
      g2::Strip s;
      {
        std::unique_lock<std::mutex> g(m);
        cv.wait(g, [&] { return stop || !pending.empty(); });
        if (pending.empty()) return;
        s = pending.front();
        pending.pop_front();
      }
      copy(s);
      {
        std::lock_guard<std::mutex> g(m);
        inFlight--;
      }
      queue->sent();
    }
  }
  g2::StripPort port() {
    g2::StripPort p;
    p.lock = lock, p.unlock = unlock, p.send = send, p.wait = wait;
    p.user = this;
    p.maxInFlight = maxInFlight;
    return p;
  }
};

static void streamMark(void *user, const g2::Strip &s) {
  // (the hook's user pointer is the caller's: a row counter per thread)
  *(int *)user += s.target.height;
  ((uint16_t *)s.target.linePtr(0))[0] = 0x1234;
}

// A frame streamed through a StripQueue by two threads matches render() in
// one call byte for byte, with a driver that queues and with one that takes
// a strip at a time; the strips reach the panel in the order of their rows
static void testStream() {
  g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
  cfg.renderContexts = 2;
  g3::Graphics3D r;
  r.init(cfg);
  CHECK(r.isInitialized());
  g2::OwnedSurface whole = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g2::OwnedSurface streamed = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0.1f, 0.2f, 0.3f, 1});
  const struct {
    int rows, strips, maxInFlight;
  } cases[] = {{4, 4, 1}, {4, 4, 4}, {3, 2, 1}, {1, 8, 8}, {7, 32, 5}};
  for (const auto &c : cases) {
    std::vector<uint8_t> pixels(g2::StripQueue::pixelBytes(g2::PixelFormat::RGB565_SWAPPED, W, c.rows, c.strips));
    g2::StripQueue q;
    FakePanel panel;
    panel.queue = &q;
    panel.frame = streamed.surface();
    panel.maxInFlight = c.maxInFlight;
    CHECK(q.init({g2::PixelFormat::RGB565_SWAPPED, W, (int16_t)c.rows, (int16_t)c.strips, pixels.data(), panel.port()}));
    std::thread dma([&] { panel.run(); });
    for (int i = 0; i < 3; i++) {
      buildScene(r, &M_RED, 0.3f + 0.9f * (float)i);
      r.beginRender();
      r.render(0, 0, W, H, whole);
      std::memset(streamed.pixels(), 0xAA, streamed.bytes());
      g3::StreamConfig sc;
      sc.queue = &q;
      CHECK(r.beginStream(sc));
      std::thread t1([&] { r.finishStream(1); });
      r.finishStream(0);
      t1.join();
      CHECK(r.stepStream(0) == g3::StreamStatus::DONE);
      r.endRender();
      q.flush();
      CHECK(q.idle());
      CHECK(std::memcmp(whole.pixels(), streamed.pixels(), whole.bytes()) == 0);
    }
    // A region of the screen, with a hook: only its pixels change, and the
    // hook has seen every row once
    {
      const int rx = 5, ry = 7, rw = W - 11, rh = H - 20;
      buildScene(r, &M_RED, 0.5f);
      r.beginRender();
      r.render(0, 0, W, H, whole);
      std::memset(streamed.pixels(), 0xAA, streamed.bytes());
      g3::StreamConfig sc;
      sc.queue = &q;
      sc.x = rx, sc.y = ry, sc.w = rw, sc.h = rh;
      sc.overlay = streamMark;
      CHECK(r.beginStream(sc));
      int rows0 = 0, rows1 = 0;
      std::thread t1([&] { r.finishStream(1, &rows1); });
      r.finishStream(0, &rows0);
      t1.join();
      r.endRender();
      q.flush();
      CHECK_EQ(rows0 + rows1, rh);
      int wrong = 0;
      for (int y = 0; y < H; y++) {
        const uint16_t *a = (const uint16_t *)whole.surface().linePtr(y);
        const uint16_t *b = (const uint16_t *)streamed.surface().linePtr(y);
        for (int x = 0; x < W; x++) {
          const bool in = x >= rx && x < rx + rw && y >= ry && y < ry + rh;
          const bool mark = in && x == rx && (y - ry) % c.rows == 0;
          wrong += b[x] != (mark ? 0x1234 : in ? a[x] : 0xAAAA);
        }
      }
      CHECK_EQ(wrong, 0);
      // Wider than the queue, or no queue: nothing to stream
      sc.x = 0, sc.w = 0;
      g2::StripQueue narrow;
      CHECK(narrow.init({g2::PixelFormat::RGB565_SWAPPED, (int16_t)(W - 1), 4, 2, pixels.data(), panel.port()}));
      sc.queue = &narrow;
      CHECK(!r.beginStream(sc));
      CHECK(r.stepStream(0) == g3::StreamStatus::DONE);
      sc.queue = nullptr;
      CHECK(!r.beginStream(sc));
    }
    {
      std::lock_guard<std::mutex> g(panel.m);
      panel.stop = true;
      panel.cv.notify_one();
    }
    dma.join();
    CHECK_EQ(panel.orderErrors, 0);
    CHECK_EQ(panel.flightErrors, 0);
    CHECK(panel.sentCount > 0);
  }

  // One thread, no lock, a transfer that blocks: send() reports the strip
  // sent before it returns
  {
    struct Sync {
      g2::StripQueue q;
      g2::Surface frame;
      static void send(void *u, const g2::Strip &s) {
        Sync &me = *(Sync *)u;
        for (int r = 0; r < s.target.height; r++) {
          std::memcpy(me.frame.linePtr(s.y + r), s.target.linePtr(r), (size_t)s.target.width * 2);
        }
        me.q.sent();
      }
    } sync;
    sync.frame = streamed.surface();
    std::vector<uint8_t> pixels(g2::StripQueue::pixelBytes(g2::PixelFormat::RGB565_SWAPPED, W, 5, 2));
    g2::StripPort port;
    port.send = Sync::send;
    port.user = &sync;
    CHECK(sync.q.init({g2::PixelFormat::RGB565_SWAPPED, W, 5, 2, pixels.data(), port}));
    buildScene(r, &M_RED, 1.1f);
    r.beginRender();
    r.render(0, 0, W, H, whole);
    std::memset(streamed.pixels(), 0xAA, streamed.bytes());
    g3::StreamConfig sc;
    sc.queue = &sync.q;
    CHECK(r.beginStream(sc));
    int steps = 0;
    while (r.stepStream() == g3::StreamStatus::DREW) steps++;
    r.endRender();
    CHECK_EQ(steps, (H + 4) / 5);
    CHECK(sync.q.idle());
    CHECK(std::memcmp(whole.pixels(), streamed.pixels(), whole.bytes()) == 0);
    // Bad configurations
    g2::StripQueue bad;
    CHECK(!bad.init({g2::PixelFormat::RGB565_SWAPPED, W, 5, 1, pixels.data(), port}));
    CHECK(!bad.init({g2::PixelFormat::RGB565_SWAPPED, W, 5, 2, nullptr, port}));
    port.send = nullptr;
    CHECK(!bad.init({g2::PixelFormat::RGB565_SWAPPED, W, 5, 2, pixels.data(), port}));
    g2::Strip s;
    CHECK(bad.acquire(s) == g2::StripStatus::DONE);
  }
}

#if SHAPOGFX3D_GOURAUD
// A vertex-colored fan with a bright center and a black rim (an aura): no
// pixel may come out brighter than the center in any channel. The rounding
// of the color gradients must not step the rim end of a span below 0, where
// it would wrap around to full intensity.
static void testSmoothFanRim() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0, 0, 0, 1});
  const float ay = (float)H / W;
  uint32_t seed = 1;
  auto rnd = [&] {
    seed = seed * 1103515245u + 12345u;
    return (float)((seed >> 8) & 0xFFFF) / 65535.0f;
  };
  int bad = 0;
  for (int it = 0; it < 200; it++) {
    const g3::Material m = {{1, 1, 1, 1},
                            {1, 1, 1, 1},
                            nullptr,
                            (it & 1) ? g3::BlendMode::ADD : g3::BlendMode::NONE,
                             0, 0, 0, g3::MaterialFlags::VERTEX_COLOR};
    const int cr = (int)(rnd() * 255), cg = (int)(rnd() * 60),
              cb = (int)(rnd() * 255);
    const float cx = rnd() * 2 - 1, cy = (rnd() * 2 - 1) * ay;
    const float rad = 0.1f + rnd() * 0.5f;
    constexpr int SEG = 16;
    g3::Vertex v[SEG + 2] = {};
    uint16_t idx[SEG + 2];
    v[0].position = {cx, cy, 0};
    v[0].color = g2::makeColor(cr, cg, cb);
    idx[0] = 0;
    for (int k = 0; k <= SEG; k++) {
      const float a = (float)k * 6.2831853f / SEG;
      v[k + 1].position = {cx + std::cos(a) * rad, cy + std::sin(a) * rad, 0};
      v[k + 1].color = g2::makeColor(0, 0, 0);
      idx[k + 1] = (uint16_t)(k + 1);
    }
    const g3::VertexBuffer vb = {SEG + 2, v};
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.translate(0, 0, -2);
    r.putPrimitive({g3::PrimitiveType::TRIANGLE_FAN, 0, SEG + 2, &vb, idx, &m});
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    const int lim[3] = {cr * 31 / 255 + 1, cg * 63 / 255 + 1,
                        cb * 31 / 255 + 1};
    const uint16_t *px = (const uint16_t *)s.pixels();
    bool wrong = false;
    for (int i = 0; i < W * H && !wrong; i++) {
      const uint16_t p = g2::bswap16(px[i]);
      const int c[3] = {p >> 11, (p >> 5) & 63, p & 31};
      for (int k = 0; k < 3; k++) wrong |= c[k] > lim[k];
    }
    bad += wrong;
  }
  CHECK_EQ(bad, 0);
}
#endif

#if SHAPOGFX3D_GOURAUD
// Smoothly shaded spans of every length and of slow and steep color changes
// against the exact colors: a span that changes slowly is drawn in blocks of
// a few pixels, which may show a color no more than two pixels away.
static void testSmoothSpans() {
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({0, 0, 0, 1});
  const g3::Material m = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr,
                          g3::BlendMode::NONE, 0, 0, 0,
                          g3::MaterialFlags::VERTEX_COLOR |
                              g3::MaterialFlags::DOUBLE_SIDED};
  // Change per pixel along x and y, in 1/255
  static const float SLOPE[][3] = {{0.3f, -0.4f, 0.0f},  {1.5f, 0.5f, -1.0f},
                                   {-1.9f, 1.9f, 1.2f},  {2.6f, -0.2f, 0.4f},
                                   {-2.6f, 2.2f, -2.4f}, {0.0f, 0.0f, 0.0f}};
  for (auto fmt :
       {g2::PixelFormat::RGB565_SWAPPED, g2::PixelFormat::RGB565}) {
    if (!g2::isFormatEnabled(fmt)) continue;
    g2::OwnedSurface s = g2::createSurface(fmt, W, H);
    for (const float *d : SLOPE) {
      // A triangle whose rows are 1 to 90 pixels long, in pixels
      const float px[3] = {3.2f, 93.4f, 3.7f}, py[3] = {1.1f, 2.3f, 62.8f};
      auto at = [&](int k, double x, double y) {
        return 127.5 + d[k] * (x - W / 2) * 0.98 + d[(k + 1) % 3] * 0.3 *
                                                       (y - H / 2);
      };
      g3::Vertex v[3] = {};
      double c[3][3];
      for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) {
          c[i][k] = std::floor(
              std::min(255.0, std::max(0.0, at(k, px[i], py[i]))));
        }
        v[i].position = {px[i], H - py[i], 0};
        v[i].color = g2::makeColor((int)c[i][0], (int)c[i][1], (int)c[i][2]);
      }
      const g3::VertexBuffer vb = {3, v};
      static const uint16_t idx[3] = {0, 1, 2};
      r.setOrthographicProjection(0, W, 0, H, 0.1f, 10);
      r.beginScene();
      r.translate(0, 0, -2);
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, &m});
      r.endScene();
      r.beginRender();
      r.render(0, 0, W, H, s);
      r.endRender();
      const double det = (px[1] - px[0]) * (py[2] - py[0]) -
                         (px[2] - px[0]) * (py[1] - py[0]);
      int drawn = 0, bad = 0;
      for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
          uint16_t p = ((const uint16_t *)s.pixels())[y * W + x];
          if (fmt == g2::PixelFormat::RGB565_SWAPPED) p = g2::bswap16(p);
          const double cx = x + 0.5 - px[0], cy = y + 0.5 - py[0];
          const double w1 =
              (cx * (py[2] - py[0]) - (px[2] - px[0]) * cy) / det;
          const double w2 =
              ((px[1] - px[0]) * cy - cx * (py[1] - py[0])) / det;
          if (w1 < 0.02 || w2 < 0.02 || w1 + w2 > 0.98) continue;
          drawn++;
          const int got[3] = {p >> 11, (p >> 5) & 63, p & 31};
          for (int k = 0; k < 3; k++) {
            const double dx = ((c[1][k] - c[0][k]) * (py[2] - py[0]) -
                               (c[2][k] - c[0][k]) * (py[1] - py[0])) /
                              det;
            const double e = c[0][k] + w1 * (c[1][k] - c[0][k]) +
                             w2 * (c[2][k] - c[0][k]);
            const double tol = std::min(2 * std::abs(dx), 4.5) + 1;
            const int step = k == 1 ? 4 : 8;
            bad += got[k] < (int)std::floor((e - tol) / step) ||
                   got[k] > (int)std::floor((e + tol) / step);
          }
        }
      }
      CHECK(drawn > 2000);
      CHECK_EQ(bad, 0);
    }
  }
}
#endif

#if SHAPOGFX3D_TEXTURE && !(defined(SHAPOGFX3D_CORRECT_PERSPECTIVE) && \
                            SHAPOGFX3D_CORRECT_PERSPECTIVE == 0)
// The texels at the two ends of the spans of a tilted triangle in perspective,
// where the coordinates are exact (at level 2 the last ones follow from a
// division a few pixels before), by a texture that holds the number of each
// texel. Rows without a gap, with one, and of a stride that is
// no power of two.
static void testTexelAddresses() {
  constexpr int TW = 128, TH = 64;
#if defined(SHAPOGFX3D_CORRECT_PERSPECTIVE) && \
    SHAPOGFX3D_CORRECT_PERSPECTIVE == 2
  constexpr double TOL = 0.5;
#else
  constexpr double TOL = 0.1;
#endif
  static const int STRIDE[] = {TW, TW * 2, TW + 20};
  const float th = std::tan(0.5f), asp = (float)W / H;
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setClearColor({1, 1, 1, 1});
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  for (int stride : STRIDE) {
    std::vector<uint16_t> map((size_t)stride * TH, 0xFFFF);
    for (int y = 0; y < TH; y++) {
      for (int x = 0; x < TW; x++) map[y * stride + x] = (uint16_t)(y * TW + x);
    }
    const g3::Texture tex = {g3::PixelFormat::RGB565_SWAPPED, TW, TH,
                             (uint16_t)(stride * 2), map.data()};
    const g3::Material m = {{1, 1, 1, 1}, {1, 1, 1, 1}, &tex,
                            g3::BlendMode::NONE, 0, 0, 0,
                            g3::MaterialFlags::TEXTURE |
                                g3::MaterialFlags::DOUBLE_SIDED};
    for (int it = 0; it < 6; it++) {
      // From facing the camera to a depth ratio of 4 across the width
      const float tilt = (it - 2) * 0.25f, far = 1 + std::abs(tilt) * 3;
      const float zl = tilt > 0 ? 2.0f : 2.0f * far;
      const float zr = tilt > 0 ? 2.0f * far : 2.0f;
      const double p[3][3] = {{-0.9 * th * asp * zl, 0.9 * th * zl, -zl},
                              {0.9 * th * asp * zr, 0.8 * th * zr, -zr},
                              {-0.8 * th * asp * zl, -0.9 * th * zl, -zl}};
      const double uv[3][2] = {{0.05, 0.06}, {0.93, 0.1}, {0.08, 0.95}};
      g3::Vertex v[3] = {};
      for (int i = 0; i < 3; i++) {
        v[i].position = {(float)p[i][0], (float)p[i][1], (float)p[i][2]};
        v[i].normal = {0, 0, 1};
        v[i].uv = {(float)uv[i][0], (float)uv[i][1]};
      }
      const g3::VertexBuffer vb = {3, v};
      static const uint16_t idx[3] = {0, 1, 2};
      r.setPerspectiveProjection(1.0f, asp, 0.3f, 50.0f);
      r.beginScene();
      r.enableEnvironmentLight({1, 1, 1, 1});
      r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, &m});
      r.endScene();
      r.beginRender();
      r.render(0, 0, W, H, s);
      r.endRender();
      double worst = 0;
      int ends = 0;
      for (int y = 0; y < H; y++) {
        const uint16_t *row = (const uint16_t *)s.pixels() + y * W;
        int x0 = 0, x1 = W - 1;
        while (x0 < W && row[x0] == 0xFFFF) x0++;
        while (x1 > x0 && row[x1] == 0xFFFF) x1--;
        if (x0 >= W) continue;
        for (int x : {x0, x1}) {
          // Where the ray through the pixel meets the plane: l d = P0 + a A + b B
          const double d[3] = {((x + 0.5) / W * 2 - 1) * th * asp,
                               (1 - (y + 0.5) / H * 2) * th, -1};
          double A[3], B[3];
          for (int k = 0; k < 3; k++) {
            A[k] = p[1][k] - p[0][k], B[k] = p[2][k] - p[0][k];
          }
          auto det3 = [](const double *a, const double *b, const double *c) {
            return a[0] * (b[1] * c[2] - b[2] * c[1]) -
                   a[1] * (b[0] * c[2] - b[2] * c[0]) +
                   a[2] * (b[0] * c[1] - b[1] * c[0]);
          };
          const double q = det3(A, B, d);
          const double a = -det3(p[0], B, d) / q, b = -det3(A, p[0], d) / q;
          const double u = TW * (uv[0][0] + a * (uv[1][0] - uv[0][0]) +
                                 b * (uv[2][0] - uv[0][0]));
          const double w = TH * (uv[0][1] + a * (uv[1][1] - uv[0][1]) +
                                 b * (uv[2][1] - uv[0][1]));
          // The distance to the texel, 0 inside it
          auto off = [](double c, int t) {
            return std::max(0.0, std::max(t - c, c - (t + 1)));
          };
          worst = std::max(worst, std::max(off(u, row[x] % TW),
                                           off(w, row[x] / TW)));
          ends++;
        }
      }
      CHECK(ends > H);
      CHECK(worst < TOL);
    }
  }
}
#endif

#if SHAPOGFX3D_GOURAUD
// A vertex-colored triangle that reaches thousands of pixels beyond the
// screen (a wall beside the camera): the colors of a record are a plane with
// rounded gradients, which must not drift over the distance from where the
// plane is anchored to the pixels on the screen. The colors differ little
// across the triangle, so a gradient rounded to 0 shifts them by up to the
// whole difference (and differently in each channel: a tint).
static void testSmoothFarReference() {
  static const g3::Material M_V = {
      {1, 1, 1, 1},
      {1, 1, 1, 1},
      nullptr,
      g3::BlendMode::NONE,
      0,
      0,
      0,
      g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  r.setClearColor({0, 0, 0, 1});
  const float ay = (float)H / W;
  int worst = 0, tested = 0;
  for (int side = 0; side < 2; side++) {
    // Orthographic: x in [-1, 1] spans the width (48 pixels a unit). The
    // long edge stands 160 units (7680 pixels) to one side.
    const float far = side ? 160.0f : -160.0f;
    const float px[3] = {far, side ? -0.9f : 0.9f, far}, py[3] = {100, 0, -100};
    const int col[3][3] = {{100, 120, 100}, {116, 104, 116}, {100, 120, 100}};
    r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
    r.beginScene();
    r.translate(0, 0, -2);
    g3::Vertex v[3];
    for (int i = 0; i < 3; i++) {
      v[i] = {{px[i], py[i], 0},
              {0, 0, 1},
              {0, 0},
              g2::makeColor(col[i][0], col[i][1], col[i][2])};
    }
    const g3::VertexBuffer vb = {3, v};
    static const uint16_t idx[3] = {0, 1, 2};
    r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, idx, &M_V});
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s);
    r.endRender();
    // The exact colors, by barycentric weights in screen space
    double sx[3], sy[3];
    for (int i = 0; i < 3; i++) {
      sx[i] = (px[i] * 0.5 + 0.5) * W;
      sy[i] = (0.5 - py[i] / ay * 0.5) * H;
    }
    const double det =
        (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    const uint16_t *pix = (const uint16_t *)s.pixels();
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        const double cx = x + 0.5, cy = y + 0.5;
        const double w1 =
            ((cx - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (cy - sy[0])) /
            det;
        const double w2 =
            ((sx[1] - sx[0]) * (cy - sy[0]) - (cx - sx[0]) * (sy[1] - sy[0])) /
            det;
        // Inside, a pixel or more from every edge
        bool in = true;
        for (int k = 0; k < 3; k++) {
          const int j = (k + 1) % 3;
          const double ex = sx[j] - sx[k], ey = sy[j] - sy[k];
          const double e = ((cx - sx[k]) * ey - (cy - sy[k]) * ex) /
                           std::sqrt(ex * ex + ey * ey);
          in &= (det < 0 ? e : -e) > 1.0;
        }
        if (!in) continue;
        tested++;
        const uint16_t p = g2::bswap16(pix[y * W + x]);
        const int got[3] = {(p >> 11) * 255 / 31, ((p >> 5) & 63) * 255 / 63,
                            (p & 31) * 255 / 31};
        for (int k = 0; k < 3; k++) {
          const double want = col[0][k] + (col[1][k] - col[0][k]) * w1 +
                              (col[2][k] - col[0][k]) * w2;
          worst = std::max(worst, (int)std::fabs(got[k] - want));
        }
      }
    }
  }
  // A 565 step is 8 levels of red and blue (it was 15 off before the fix)
  CHECK(tested > W * H / 2);
  CHECK(worst <= 6);
}
#endif

// A triangle buffer beyond 256 KB: the record offsets switch to a wider unit,
// so a scene whose records fill more than 256 KB is stored (no drops) and the
// primitive stored last, at the lowest address, still draws where it should.
// 2 render contexts, so that the entry size differs from the default too.
static void testLargeTriangleBuffer() {
  static const g3::Material M_GREEN = {{0.1f, 0.9f, 0.1f, 1},
                                       {0.1f, 0.9f, 0.1f, 1},
                                       nullptr,
                                       g3::BlendMode::NONE,
                                        0, 0, 0, 0};
  static uint8_t big[640 * 1024];
  g3::Graphics3D r;
  g3::Config cfg = g3::defaultConfig(W, H, big, sizeof(big));
  cfg.renderContexts = 2;
  cfg.spanCapacity = 64;
  r.init(cfg);
  CHECK(r.isInitialized());
  CHECK(r.getStats().triBytesTotal > 512 * 1024);
  const size_t per = r.primitiveBytes(true, false, false);
  // 8-byte unit records + a 10-byte entry (offset, two links, row range)
  CHECK(per % 8 == (2 + 2 * 2 + 4) % 8);

  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  const float ay = (float)H / W;
  r.setClearColor({0, 0, 0, 1});
  r.setOrthographicProjection(-1, 1, -ay, ay, 0.1f, 10);
  r.beginScene();
  r.disableParallelLight();
  r.enableEnvironmentLight({1, 1, 1, 1});
  // Red cubes stacked at the same place until the records pass 256 KB
  r.setMaterial(M_RED);
  int cubes = 0;
  while (r.getStats().triBytes < 300 * 1024) {
    r.putCube({-0.5f, 0, -3}, {0.4f, 0.4f, 0.4f});
    cubes++;
  }
  // The green cube is stored last (lowest record address) and nearest
  r.setMaterial(M_GREEN);
  r.putCube({0.5f, 0, -1}, {0.4f, 0.4f, 0.4f});
  r.endScene();
  const g3::Stats st = r.getStats();
  CHECK(cubes > 300);
  CHECK_EQ(st.triDropped, 0);
  CHECK(st.triBytes > 256 * 1024);

  r.beginRender();
  r.render(0, 0, 0, W, H / 2, s.surface(), 0, 0);
  r.render(1, 0, H / 2, W, H - H / 2, s.surface(), 0, H / 2);
  r.endRender();
  g2::Graphics2D g(s.surface());
  const g2::Color left = g.getPixel(W / 4, H / 2);
  const g2::Color right = g.getPixel(W * 3 / 4, H / 2);
  CHECK(g2::colorR(left) > 180 && g2::colorG(left) < 60);
  CHECK(g2::colorG(right) > 180 && g2::colorR(right) < 60);
}

// The projection of the environment maps and its inverse
static void testEnvMapProjection() {
  auto near = [](const g3::vec3f &a, const g3::vec3f &b) {
    return g3::length(a - b) < 1e-3f;
  };
#if !SHAPOGFX3D_ENV_MAP_DISC
  CHECK(near(g3::envMapDir(0.5f, 0.5f), {1, 0, 0}));
  CHECK(near(g3::envMapDir(0.75f, 0.5f), {0, 0, 1}));
  CHECK(near(g3::envMapDir(0.25f, 0.5f), {0, 0, -1}));
  CHECK(near(g3::envMapDir(0.0f, 0.5f), {-1, 0, 0}));
  CHECK(near(g3::envMapDir(1.0f, 0.5f), {-1, 0, 0}));
  CHECK(near(g3::envMapDir(0.3f, 0.0f), {0, 1, 0}));
  CHECK(near(g3::envMapDir(0.3f, 1.0f), {0, -1, 0}));
  CHECK(std::fabs(g3::envMapUV({0, 1, 0}).y) < 1e-4f);
  CHECK(std::fabs(g3::envMapUV({0, -1, 0}).y - 1.0f) < 1e-4f);
#else
  CHECK(near(g3::envMapDir(0.5f, 0.5f), {0, -1, 0}));
  CHECK(near(g3::envMapDir(0.0f, 0.0f), {0, 1, 0}));
  const g3::vec2f right = g3::envMapUV({1, 0, 0}), up = g3::envMapUV({0, 1, 0});
  CHECK(std::fabs(right.x - 0.85355f) < 1e-4f &&
        std::fabs(right.y - 0.5f) < 1e-4f);
  CHECK(std::fabs(std::hypot(up.x - 0.5f, up.y - 0.5f) - 0.5f) < 1e-4f);
#endif
  bool ok = true;
  for (int i = 0; i < 200; i++) {
    const float el = -1.5f + 3.0f * (i % 20) / 19.0f, az = i * 0.7f;
    const g3::vec3f d = {std::cos(el) * std::cos(az), std::sin(el),
                         std::cos(el) * std::sin(az)};
    const g3::vec2f uv = g3::envMapUV(d);
    ok &= near(g3::envMapDir(uv.x, uv.y), d);
  }
  CHECK(ok);
}

#if SHAPOGFX3D_TEXTURE
// ENV_MAP reflects the world: what a mirror shows depends on where the world's
// axes are, the far side of the world is not mistaken for the near one, and
// no triangle near the zenith cuts through the ground
static void testEnvironmentMap() {
  constexpr int N = 64;
  static uint16_t map[N * N];
  // Red: north (-Z), green: south, blue: east / west; black under the horizon
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const g3::vec3f d = g3::envMapDir((x + 0.5f) / N, (y + 0.5f) / N);
      const bool ns = std::fabs(d.z) > std::fabs(d.x);
      map[y * N + x] =
          d.y < -0.1f ? 0
                      : g2::packRgb565Swapped(ns && d.z < 0, ns && d.z > 0, !ns);
    }
  }
  const g3::Texture tex = {g3::PixelFormat::RGB565_SWAPPED, N, N, N * 2, map};
  const g3::Material mat = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, &tex, g3::BlendMode::NONE, 0, 0, 0,
      g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP};
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setPerspectiveProjection(0.6f, (float)W / H, 0.1f, 50);
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  auto render = [&]() {
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s.surface());
    r.endRender();
  };
  auto isColor = [&](int x, int y, int cr, int cg, int cb) {
    const g2::Color c = pixelAt(s.surface(), x, y);
    return (g2::colorR(c) > 128) == (cr != 0) &&
           (g2::colorG(c) > 128) == (cg != 0) &&
           (g2::colorB(c) > 128) == (cb != 0);
  };
  // A wall across the view mirrors what is behind the camera, whichever way
  // the camera looks; lookAt() sets the axes by itself
  const float dirs[4][2] = {{0, -1}, {0, 1}, {1, 0}, {-1, 0}};
  for (const auto &d : dirs) {
    r.beginScene();
    r.lookAt({-d[0] * 3, 0.1f, -d[1] * 3}, {0, 0.1f, 0});
    r.setMaterial(mat);
    r.putCube({0, 0, 0}, {2, 2, 2});
    render();
    CHECK(isColor(W / 2, H / 2, d[1] > 0, d[1] < 0, d[1] == 0));
  }
  // The same through the matrix functions and setEnvironmentMapAxes()
  r.beginScene();
  r.translate(0, -0.1f, -3);
  r.rotate(1.5707963f, 0, 1, 0);  // looking along +X
  r.setEnvironmentMapAxes();
  r.setMaterial(mat);
  r.pushState();
  r.rotate(3.14159265f, 1, 0, 0);  // the object's own pose changes nothing
  r.putCube({0, 0, 0}, {2, 2, 2});
  r.popState();
  render();
  CHECK(isColor(W / 2, H / 2, 0, 0, 1));
  // A mirror at 45 degrees shows what lies beyond the far side of the view:
  // looking north at a slope that faces up and south reflects the sky, one
  // turned just past it the north, not the south behind the camera
  static const g3::Vertex slope[4] = {
      {{-1, -1, 0}, {0, 0.94f, 0.342f}, {0, 0}, g3::VERTEX_WHITE},
      {{1, -1, 0}, {0, 0.94f, 0.342f}, {0, 0}, g3::VERTEX_WHITE},
      {{1, 1, -1}, {0, 0.94f, 0.342f}, {0, 0}, g3::VERTEX_WHITE},
      {{-1, 1, -1}, {0, 0.94f, 0.342f}, {0, 0}, g3::VERTEX_WHITE}};
  static const uint16_t fan[4] = {0, 1, 2, 3};
  const g3::VertexBuffer vb = {4, slope};
  const g3::Primitive prim = {
      g3::PrimitiveType::TRIANGLE_FAN, 0, 4, &vb, fan, nullptr};
  r.beginScene();
  r.lookAt({0, 0, 3}, {0, 0, 0});
  r.setMaterial(mat);
  r.putPrimitive(prim);
  render();
  CHECK(isColor(W / 2, H / 2, 1, 0, 0));

  // A coarse sphere from above reflects nothing but sky around its top, even
  // in the triangles on the zenith
  bool sky = true;
  for (int k = 0; k < 24; k++) {
    const float a = k * 0.27f;
    r.beginScene();
    r.lookAt({3 * std::sin(a), 2.5f, 3 * std::cos(a)}, {0, 1, 0});
    r.setMaterial(mat);
    r.putSphereUV({0, 0, 0}, 1, 12, 8);
    render();
    for (int y = H / 2; y < H / 2 + 12; y++) {
      for (int x = W / 2 - 10; x <= W / 2 + 10; x++) {
        const g2::Color c = pixelAt(s.surface(), x, y);
        sky &= g2::colorR(c) > 128 || g2::colorG(c) > 128 || g2::colorB(c) > 128;
      }
    }
  }
  CHECK(sky);
}

// What a sphere mirrors, against the reflection computed per pixel: all
// around the horizon (the seam of the map is in there) and at both poles
static void testEnvironmentMapAccuracy() {
  constexpr int TW = 256, TH = SHAPOGFX3D_ENV_MAP_DISC ? 256 : 128;
  static uint16_t map[TW * TH];
  // Smooth in every direction, so that the difference of the colors is one of
  // the directions
  auto color = [](const g3::vec3f &d, int k) {
    return 0.5f + 0.45f * (k == 0 ? d.x : k == 1 ? d.y : d.z);
  };
  for (int y = 0; y < TH; y++) {
    for (int x = 0; x < TW; x++) {
      const g3::vec3f d = g3::envMapDir((x + 0.5f) / TW, (y + 0.5f) / TH);
      map[y * TW + x] =
          g2::packRgb565Swapped(color(d, 0), color(d, 1), color(d, 2));
    }
  }
  const g3::Texture tex = {g3::PixelFormat::RGB565_SWAPPED, TW, TH, TW * 2, map};
  const g3::Material mat = {
      {1, 1, 1, 1}, {1, 1, 1, 1}, &tex, g3::BlendMode::NONE, 0, 0, 0,
      g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP};
  constexpr float FOV = 0.6f;
  g3::Graphics3D r;
  r.init(W, H, arena, sizeof(arena));
  r.setPerspectiveProjection(FOV, (float)W / H, 0.1f, 50);
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  double sum = 0;
  int count = 0, bad = 0;
  for (int view = 0; view < 24; view++) {
    const float az = view * 0.81f, el = -1.4f + 2.8f * view / 23;
    const g3::vec3f eye = {4 * std::cos(el) * std::cos(az), 4 * std::sin(el),
                           4 * std::cos(el) * std::sin(az)};
    r.beginScene();
    r.lookAt(eye, {0, 0, 0});
    r.setMaterial(mat);
    r.putSphereUV({0, 0, 0}, 1, 32, 24);
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s.surface());
    r.endRender();
    const g3::vec3f fw = g3::normalize(-eye);
    const g3::vec3f right = g3::normalize(g3::cross(fw, {0, 1, 0}));
    const g3::vec3f up = g3::cross(right, fw);
    const float t = std::tan(FOV / 2);
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        const g3::vec3f d = g3::normalize(
            fw + right * (((x + 0.5f) / W * 2 - 1) * t * W / H) +
            up * ((1 - (y + 0.5f) / H * 2) * t));
        const float b = g3::dot(eye, d), disc = b * b - g3::dot(eye, eye) + 1;
        if (disc < 0.15f) continue;  // (the rim, where a pixel sees much)
        const g3::vec3f n = eye + d * (-b - std::sqrt(disc));
        const g3::vec3f m = d - n * (2 * g3::dot(d, n));
        const g2::Color c = pixelAt(s.surface(), x, y);
        const float e = std::max({std::fabs(g2::colorR(c) / 255.0f - color(m, 0)),
                                  std::fabs(g2::colorG(c) / 255.0f - color(m, 1)),
                                  std::fabs(g2::colorB(c) / 255.0f - color(m, 2))});
        sum += e;
        count++;
        bad += e > 0.25f;
      }
    }
  }
  CHECK(count > 1000);
  CHECK(sum / count < (SHAPOGFX3D_ENV_MAP_DISC ? 0.06 : 0.03));
  if (!SHAPOGFX3D_ENV_MAP_DISC) CHECK(bad * 1000 < count);
  if (std::getenv("SHAPOGFX_TEST_VERBOSE")) {
    std::printf("environment map: mean error %.4f, %d of %d over 0.25\n",
                sum / count, bad, count);
  }
}
#endif

// Metaballs: the surface, what is skipped, and the memory it borrows
static void testMetaballs() {
  static uint8_t small[24 * 1024];
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, W, H);
  g3::Graphics3D r;
  auto start = [&](void *mem, size_t bytes) {
    r.init(W, H, mem, bytes);
    r.setPerspectiveProjection(0.8f, (float)W / H, 0.1f, 50);
    r.setClearColor({0, 0, 0, 1});
  };
  auto begin = [&]() {
    r.beginScene();
    r.lookAt({0, 0, 4}, {0, 0, 0});
    r.setMaterial(M_RED);
  };
  std::vector<uint8_t> image;  // red, by pixel
  auto shoot = [&]() {
    r.endScene();
    r.beginRender();
    r.render(0, 0, W, H, s.surface());
    r.endRender();
    image.assign(W * H, 0);
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) image[y * W + x] = (uint8_t)g2::colorR(pixelAt(s.surface(), x, y));
    }
    return image;
  };
  auto covered = [](const std::vector<uint8_t> &v) {
    int n = 0;
    for (uint8_t c : v) n += c != 0;
    return n;
  };
  auto different = [](const std::vector<uint8_t> &a, const std::vector<uint8_t> &b, int more) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i++) n += std::abs(a[i] - b[i]) > more;
    return n;
  };

  // A ball alone is the sphere of its radius, whatever the reach and the
  // lattice, with the sphere's normals (its light) and nothing turned inside out
  start(arena, sizeof(arena));
  r.enableEnvironmentLight({0.2f, 0.2f, 0.2f, 1});
  begin();
  r.enableParallelLight({-1, -1, -1}, {0.8f, 0.8f, 0.8f, 1});
  r.putIcosphere({0.1f, 0.05f, 0}, 1, 4);
  const auto sphere = shoot();
  for (float reach : {1.3f, 2.0f, 3.5f}) {
    const g3::Metaball ball = {{0.1f, 0.05f, 0}, 1};
    g3::MetaballParams p;
    p.cellSize = 0.13f;
    p.reach = reach;
    begin();
    CHECK(r.putMetaballs(&ball, 1, p) == 0.13f);
    const auto v = shoot();
#if SHAPOGFX3D_GOURAUD  // (facets differ in where they lie)
    CHECK(different(v, sphere, 255 / 8) <= covered(sphere) / 40);
#endif
    CHECK(std::abs(covered(v) - covered(sphere)) <= covered(sphere) / 40);
  }

  // Facets: the same outline, other light, smaller records
  const g3::Metaball two[] = {{{-0.55f, 0, 0}, 0.6f}, {{0.55f, 0, 0}, 0.6f}};
  g3::MetaballParams p;
  p.cellSize = 0.2f;
  begin();
  CHECK(r.putMetaballs(two, 2, p) > 0);
  const auto smooth = shoot();
  const g3::Stats smoothStats = r.getStats();
  p.flat = true;
  begin();
  CHECK(r.putMetaballs(two, 2, p) > 0);
  const auto flat = shoot();
  CHECK_EQ(covered(flat), covered(smooth));
#if SHAPOGFX3D_GOURAUD
  CHECK(different(flat, smooth, 0) > 0);
  CHECK(r.getStats().triBytes < smoothStats.triBytes);
#endif
  CHECK_EQ(r.getStats().triCount, smoothStats.triCount);
  p.flat = false;
  // They have flowed together; a negative one between them parts them again
  CHECK(smooth[H / 2 * W + W / 2] != 0);
  const g3::Metaball dented[] = {two[0], two[1], {{0, 0, 0}, 0.6f, -1}};
  begin();
  CHECK(r.putMetaballs(dented, 3, p) > 0);
  CHECK_EQ(shoot()[H / 2 * W + W / 2], 0);

  // Gaps in the array are skipped, whatever else is in them
  const float nan = std::nanf("");
  const g3::Metaball gaps[] = {{{0, 9, 0}, 0},    two[0], {{nan, 0, 0}, -1},
                               {{0, 0, 0}, nan}, {{nan, 0, 0}, 1}, two[1],
                               {{0, 0, 0}, 1, 0}};
  begin();
  CHECK(r.putMetaballs(gaps, 7, p) > 0);
  CHECK(shoot() == smooth);
  // Nothing to draw is no failure
  begin();
  CHECK(r.putMetaballs(gaps, 1, p) == 0);
  CHECK(r.putMetaballs(&dented[2], 1, p) == 0);
  CHECK(r.putMetaballs(nullptr, 3, p) == 0);
  CHECK(r.putMetaballs(two, 0, p) == 0);
  r.endScene();
  CHECK_EQ(r.getStats().triCount, 0);
  CHECK_EQ(r.getStats().triDropped, 0);

  // Too small an arena, or one that is nearly full: larger cells, but no
  // holes, and what was there before is as it was. Every fill level is tried,
  // so the estimate is wrong now and then and the surface is put again.
  start(small, sizeof(small));
  int coarser = 0, none = 0;
  float last = 0;
  for (int before = 0; before < 400; before += 7) {
    auto scene = [&](bool balls) {
      begin();
      g3::vec3f at = {-1.4f, 0.9f, 0};
      for (int i = 0; i < before; i++) {
        const g3::Vertex v[3] = {{at, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE},
                                 {at + g3::vec3f{0.1f, 0, 0}, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE},
                                 {at + g3::vec3f{0, 0.1f, 0}, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE}};
        const g3::VertexBuffer vb = {3, v};
        static const uint16_t IDX[3] = {0, 1, 2};
        r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 3, &vb, IDX, nullptr});
        at.x += 0.11f;
        if (at.x > 1.3f) at = {-1.4f, at.y - 0.02f, 0};
      }
      const g3::Stats st = r.getStats();
      if (st.triDropped) return -1.0f;  // full without them
      return balls ? r.putMetaballs(two, 2, {0.05f, 2, false}) : 0.0f;
    };
    if (scene(false) < 0) break;
    const auto without = shoot();
    const int count = r.getStats().triCount;
    const float cell = scene(true);
    const auto with = shoot();
    const g3::Stats st = r.getStats();
    if (cell > 0) {
      coarser += cell > 0.051f;
      CHECK_EQ(st.triDropped, 0);
      CHECK(st.triCount > count);
      // (within the outline of the fine one, as far as large cells go)
      if (cell < 0.3f) CHECK(with[H / 2 * W + W / 2] != 0);
      last = cell;
    } else {
      none++;
      CHECK_EQ(st.triDropped, 1);
      CHECK_EQ(st.triCount, count);
      CHECK(with == without);
    }
    CHECK(st.triBytes <= st.triBytesTotal);
    // The triangles before them are untouched (at the left edge no ball)
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < 12; x++) CHECK_EQ(with[y * W + x], without[y * W + x]);
    }
  }
  CHECK(coarser > 5);
  CHECK(none > 0);
  CHECK(last > 0.1f);

  // Absurd sizes come to an end
  begin();
  CHECK(r.putMetaballs(two, 2, {1e-9f, 2, false}) > 0);
  begin();
  CHECK(r.putMetaballs(two, 2, {nan, nan, false}) >= 0);
  begin();
  CHECK(r.putMetaballs(two, 2, {100, 2, false}) == 0);
  const g3::Metaball apart[] = {{{-1e6f, 0, 0}, 0.5f}, {{1e6f, 0, 0}, 0.5f}};
  begin();
  CHECK(r.putMetaballs(apart, 2) == 0);
}

void testGfx3D() {
  genTextures();
  testEnvMapProjection();
#if SHAPOGFX3D_TEXTURE
  testEnvironmentMap();
  testEnvironmentMapAccuracy();
#endif
  testLargeTriangleBuffer();
#if SHAPOGFX3D_LINES && SHAPOGFX3D_POINTS
  testPointsAndLines();
#endif
  testShapeWinding();
  testMetaballs();
  testVertexColorAndIndices();
  testOffscreenTriangles();
  testVertexCacheConflicts();
  testBandsAndClear();
  testOutputFormats();
  testLayersAndConfig();
  testWatertight();
  testFarVertex();
#if !SHAPOGFX3D_FIXED_POINT  // (which clamps the vertices instead)
  testClippedAttributes();
#endif
  testManySpans();
  testEqualDepths();
  testIntersections();
  testRenderContexts();
  testBuildRows();
  testClusters();
  testClustersKept();
  testStream();
#if SHAPOGFX3D_GOURAUD
  testSteepColors();
  testSmoothFanRim();
  testSmoothSpans();
  testSmoothFarReference();
#endif
#if SHAPOGFX3D_TEXTURE && !(defined(SHAPOGFX3D_CORRECT_PERSPECTIVE) && \
                            SHAPOGFX3D_CORRECT_PERSPECTIVE == 0)
  testTexelAddresses();
#endif
#if SHAPOGFX3D_TEXTURE && SHAPOGFX3D_BLEND
  testTextureAlpha();
#endif
}
