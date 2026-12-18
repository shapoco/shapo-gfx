// Text outlines and shadows (setTextOutline(), setTextShadow()): against the
// glyph drawn at every offset of the outline's shape (the same pixels with
// opaque colors), in bands against the whole, scaled against unscaled, with
// LVGL fonts of 1 and 4 bits per pixel, compressed against plain.

#include <cstdint>
#include <cstring>
#include <vector>

#include "check.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/lvfonts.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"

namespace g2 = shapoco::gfx2d;

#if SHAPOGFX2D_TEXT_EFFECT

namespace {

constexpr int W = 200, H = 48;
constexpr g2::Color BACK = g2::makeColor(40, 40, 40);
const char *const TEXT = "Ag%W,j\nQy";

int halfWidth(g2::OutlineShape shape, int r, int dy) {
  const int ady = dy < 0 ? -dy : dy;
  if (shape == g2::OutlineShape::SQUARE) return r;
  if (shape == g2::OutlineShape::CROSS) return r - ady;
  int k = 0;
  while ((k + 1) * (k + 1) + ady * ady <= r * r) k++;
  return k;
}

struct Style {
  g2::Color fill, outline, shadow;
  int width;
  g2::OutlineShape shape;
  int sx, sy;
};

void applyStyle(g2::Graphics2D &g, const Style &s) {
  g.setTextColor(s.fill);
  g.setTextOutline(s.outline, s.width, s.shape);
  g.setTextShadow(s.shadow, s.sx, s.sy);
}

// The text with the effects at (x, y)
void drawEffect(g2::Graphics2D &g, g2::Font font, const Style &s, int x, int y) {
  g.setFont(font);
  applyStyle(g, s);
  g.drawString(x, y, TEXT);
}

// The same by drawing the text at every offset: the shadow, the outline,
// the text
void drawReference(g2::Graphics2D &g, g2::Font font, const Style &s, int x, int y) {
  g.setFont(font);
  g.clearTextEffects();
  const bool outline = g2::colorA(s.outline) != 0;
  const int r = outline ? s.width : 0;
  auto at = [&](g2::Color c, int ox, int oy, bool center) {
    g.setTextColor(c);
    for (int dy = -r; dy <= r; dy++) {
      const int hw = halfWidth(s.shape, r, dy);
      for (int dx = -hw; dx <= hw; dx++) {
        if (dx == 0 && dy == 0 && !center) continue;
        g.drawString(x + ox + dx, y + oy + dy, TEXT);
      }
    }
  };
  if (g2::colorA(s.shadow) != 0) at(s.shadow, s.sx, s.sy, true);
  if (outline) at(s.outline, 0, 0, false);
  g.setTextColor(s.fill);
  g.drawString(x, y, TEXT);
}

g2::OwnedSurface makeBack(int w = W, int h = H) {
  g2::OwnedSurface s = g2::createSurface(g2::PixelFormat::RGB565_SWAPPED, w, h);
  g2::Graphics2D g(s);
  g.clear(BACK);
  return s;
}

bool same(const g2::OwnedSurface &a, const g2::OwnedSurface &b) {
  return std::memcmp(a.pixels(), b.pixels(), a.bytes()) == 0;
}

// Opaque colors: the effects match the text drawn at every offset
void testAgainstOffsets(g2::Font font) {
  const g2::OutlineShape shapes[] = {g2::OutlineShape::CROSS, g2::OutlineShape::SQUARE, g2::OutlineShape::ROUND};
  const g2::Color red = g2::makeColor(255, 0, 0), blue = g2::makeColor(0, 0, 255), white = g2::makeColor(255, 255, 255);
  int wrong = 0;
  for (g2::OutlineShape shape : shapes) {
    for (int width = 1; width <= 3; width++) {
      for (int k = 0; k < 4; k++) {
        const Style s = {white, k == 3 ? g2::Colors::TRANSPARENT : red, k == 0 ? g2::Colors::TRANSPARENT : blue,
                         width, shape, k == 2 ? -3 : 2, k == 2 ? 4 : 1};
        g2::OwnedSurface a = makeBack(), b = makeBack();
        g2::Graphics2D ga(a), gb(b);
        drawEffect(ga, font, s, 6, 5);
        drawReference(gb, font, s, 6, 5);
        if (!same(a, b)) wrong++;
      }
    }
  }
  CHECK_EQ(wrong, 0);
}

const Style TRANSLUCENT = {g2::makeColor(255, 255, 255, 220), g2::makeColor(255, 40, 0, 150),
                           g2::makeColor(0, 0, 0, 120), 2, g2::OutlineShape::ROUND, 2, 2};

// Drawn in bands of 7 rows (a target per band, the text moved up), as the
// strips of a panel: the same as drawn whole
void testBands(g2::Font font, const Style &s, void *arena = nullptr, size_t arenaBytes = 0) {
  g2::OwnedSurface whole = makeBack(), banded = makeBack();
  g2::Graphics2D g;
  if (arena) g.init(arena, arenaBytes);
  g.setTarget(whole.surface());
  drawEffect(g, font, s, 6, 5);
  const g2::Surface &b = banded.surface();
  for (int y = 0; y < H; y += 7) {
    const int rows = std::min(7, H - y);
    g.setTarget({b.format, b.width, (int16_t)rows, b.stride, b.linePtr(y)});
    g.setTransform(g2::affine2f::translation(0.0f, (float)-y));
    drawEffect(g, font, s, 6, 5);
    g.resetTransform();
  }
  CHECK(same(whole, banded));
}

// Twice as large, with the room in the arena for the effect: every pixel
// of the unscaled picture becomes a block of 2 x 2
void testScaled(g2::Font font, const Style &s) {
  std::vector<uint8_t> arena(g2::Graphics2D::arenaBytes(g2::Graphics2D::glyphScratchBytes(font, s.width, s.sx, s.sy)));
  g2::Graphics2D g;
  CHECK(g.init(arena.data(), arena.size()));
  g2::OwnedSurface small = makeBack(), large = makeBack(2 * W, 2 * H);
  g.setTarget(small.surface());
  drawEffect(g, font, s, 6, 5);
  g.setTarget(large.surface());
  g.setTransform(g2::affine2f::scaling(2.0f, 2.0f));
  drawEffect(g, font, s, 6, 5);
  int wrong = 0;
  const g2::Surface &a = small.surface(), &b = large.surface();
  for (int y = 0; y < 2 * H; y++) {
    const uint16_t *pa = (const uint16_t *)a.linePtr(y / 2), *pb = (const uint16_t *)b.linePtr(y);
    for (int x = 0; x < 2 * W; x++) wrong += pa[x / 2] != pb[x];
  }
  CHECK_EQ(wrong, 0);
}

// Scaled without an arena, the glyph at every offset: the same pixels with
// opaque colors
void testScaledFallback(g2::Font font) {
  const Style s = {g2::makeColor(255, 255, 255), g2::makeColor(255, 0, 0), g2::makeColor(0, 0, 255), 1,
                   g2::OutlineShape::SQUARE, 1, 2};
  std::vector<uint8_t> arena(g2::Graphics2D::arenaBytes(g2::Graphics2D::glyphScratchBytes(font, s.width, s.sx, s.sy)));
  g2::Graphics2D with, without;
  CHECK(with.init(arena.data(), arena.size()));
  g2::OwnedSurface a = makeBack(2 * W, 2 * H), b = makeBack(2 * W, 2 * H);
  with.setTarget(a.surface());
  without.setTarget(b.surface());
  for (g2::Graphics2D *g : {&with, &without}) {
    g->setTransform(g2::affine2f::scaling(2.0f, 2.0f));
    drawEffect(*g, font, s, 6, 5);
  }
  CHECK(same(a, b));
}

// An antialiased font: no pixel the glyph covers fully is touched by its
// outline, the outline reaches the pixels next to the glyph; the compressed
// font gives the same pixels as the plain one
void testAntialiased() {
  const g2::Font plain = &g2::DejaVuSans16, compressed = &g2::DejaVuSans16Compressed;
  const Style outlineOnly = {g2::Colors::TRANSPARENT, g2::makeColor(255, 0, 0), g2::Colors::TRANSPARENT, 1,
                             g2::OutlineShape::CROSS, 0, 0};
  const Style fillOnly = {g2::makeColor(255, 255, 255), g2::Colors::TRANSPARENT, g2::Colors::TRANSPARENT, 1,
                          g2::OutlineShape::CROSS, 0, 0};
  g2::OwnedSurface o = makeBack(), f = makeBack();
  {
    g2::Graphics2D g(o);
    drawEffect(g, plain, outlineOnly, 6, 5);
    g.setTarget(f.surface());
    drawEffect(g, plain, fillOnly, 6, 5);
  }
  const g2::Color full = g2::Graphics2D(f).getPixel(0, 0);  // (the background)
  (void)full;
  g2::Graphics2D go(o), gf(f);
  int touched = 0, reached = 0, edges = 0;
  for (int y = 1; y < H - 1; y++) {
    for (int x = 1; x < W - 1; x++) {
      const g2::Color c = gf.getPixel(x, y);
      if (g2::colorR(c) == 255 && g2::colorG(c) == 255 && g2::colorB(c) == 255) {
        touched += go.getPixel(x, y) != gf.getPixel(0, 0);
      } else if (gf.getPixel(x, y) == gf.getPixel(0, 0)) {
        // Not covered at all: red when a neighbor is covered
        bool near = false;
        for (const auto &d : {std::pair<int, int>{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
          near |= gf.getPixel(x + d.first, y + d.second) != gf.getPixel(0, 0);
        }
        if (near) {
          edges++;
          reached += g2::colorR(go.getPixel(x, y)) > g2::colorR(BACK);
        }
      }
    }
  }
  CHECK_EQ(touched, 0);
  CHECK(edges > 50);
  CHECK_EQ(reached, edges);

  // Compressed (expanded into the arena) against plain
  std::vector<uint8_t> arena(g2::Graphics2D::arenaBytes(g2::Graphics2D::glyphScratchBytes(compressed, 2, 2, 2)));
  g2::Graphics2D g;
  CHECK(g.init(arena.data(), arena.size()));
  g2::OwnedSurface a = makeBack(), b = makeBack();
  g.setTarget(a.surface());
  drawEffect(g, plain, TRANSLUCENT, 6, 5);
  g.setTarget(b.surface());
  drawEffect(g, compressed, TRANSLUCENT, 6, 5);
  CHECK(same(a, b));
}

// Effects drawn at all, and drawChar() with them as drawString() does for a
// single glyph; clearTextEffects() leaves the plain text
void testApi() {
  g2::OwnedSurface a = makeBack(), b = makeBack();
  g2::Graphics2D g(a);
  g.setFont(&g2::ShapoSansP_s12c09a01w02);
  applyStyle(g, TRANSLUCENT);
  g.drawChar(10, 10, 'W');
  g.setTarget(b.surface());
  g.drawString(10, 10, "W");
  CHECK(same(a, b));
  CHECK_EQ(g.textState().outlineWidth, 2);
  g.setTextOutline(g2::makeColor(1, 2, 3), 9);
  CHECK_EQ(g.textState().outlineWidth, 3);  // clamped
  g.setTextShadow(g2::makeColor(1, 2, 3), -9, 9);
  CHECK_EQ(g.textState().shadowX, -4);
  CHECK_EQ(g.textState().shadowY, 4);
  g.clearTextEffects();
  g2::OwnedSurface c = makeBack(), d = makeBack();
  g.setTarget(c.surface());
  g.drawString(10, 10, "W");
  g2::Graphics2D plain(d);
  plain.setFont(&g2::ShapoSansP_s12c09a01w02);
  plain.setTextColor(TRANSLUCENT.fill);
  plain.drawString(10, 10, "W");
  CHECK(same(c, d));
  CHECK(!same(a, c));

  // A string outside the clip rectangle moves the cursor as a drawn one
  for (g2::Font font : {g2::Font(&g2::ShapoSansP_s12c09a01w02), g2::Font(&g2::DejaVuSans16)}) {
    g2::Graphics2D drawn(c), skipped(d);
    for (g2::Graphics2D *gg : {&drawn, &skipped}) {
      gg->setFont(font);
      applyStyle(*gg, TRANSLUCENT);
    }
    skipped.setClipRect(0, 0, W, 2);
    drawn.drawString(10, 30, TEXT);
    skipped.drawString(10, 30, TEXT);
    CHECK_EQ(drawn.cursor().x, skipped.cursor().x);
    CHECK_EQ(drawn.cursor().y, skipped.cursor().y);
    CHECK(drawn.cursor().y > 30);
  }
}

}  // namespace

void testTextEffect() {
  testApi();
  testAgainstOffsets(&g2::ShapoSansP_s12c09a01w02);
  testAgainstOffsets(&g2::Unscii8);
  testBands(&g2::ShapoSansP_s12c09a01w02, TRANSLUCENT);
  testBands(&g2::DejaVuSans16, TRANSLUCENT);
  {
    std::vector<uint8_t> arena(g2::Graphics2D::arenaBytes(g2::Graphics2D::glyphScratchBytes(&g2::DejaVuSans16Compressed, 2, 2, 2)));
    testBands(&g2::DejaVuSans16Compressed, TRANSLUCENT, arena.data(), arena.size());
  }
  testScaled(&g2::ShapoSansP_s12c09a01w02, TRANSLUCENT);
  testScaled(&g2::DejaVuSans16, TRANSLUCENT);
  testScaled(&g2::DejaVuSans16Compressed, TRANSLUCENT);
  testScaledFallback(&g2::ShapoSansP_s12c09a01w02);
  testAntialiased();
}

#else

void testTextEffect() {}

#endif
