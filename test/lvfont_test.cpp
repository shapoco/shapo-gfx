// Tests of the LVGL fonts (lvfont.h, lvfont.cpp): the bundled fonts against
// their own data, compressed against plain, kerning, UTF-8, synthetic fonts
// for the other character maps / kerning tables / bit depths, the RLE
// decoder against an encoder written from the format, transforms, the
// arena, and the vg TEXT shape.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "check.hpp"
#include "data/font2cpp_test_font.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/gfx2d.hpp"
#include "shapoco/gfx2d/lvfonts.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"

using namespace shapoco::gfx2d;

namespace {

#if SHAPOGFX2D_LVGL_FONT

int countColor(const Graphics2D &g, Color c) {
  int n = 0;
  for (int y = 0; y < g.bounds().height; y++)
    for (int x = 0; x < g.bounds().width; x++)
      if (g.getPixel(x, y, false) == c) n++;
  return n;
}

int countLit(const Graphics2D &g) {
  int n = 0;
  for (int y = 0; y < g.bounds().height; y++)
    for (int x = 0; x < g.bounds().width; x++)
      if ((g.getPixel(x, y, false) & 0xFFFFFF) != 0) n++;
  return n;
}

bool samePixels(const Surface &a, const Surface &b) {
  if (a.width != b.width || a.height != b.height || a.format != b.format)
    return false;
  const size_t row = (size_t)bitsPerPixel(a.format) * (size_t)a.width / 8u;
  for (int y = 0; y < a.height; y++)
    if (std::memcmp(a.linePtr(y), b.linePtr(y), row) != 0) return false;
  return true;
}

[[maybe_unused]] bool near(int a, int b, int tol) { return std::abs(a - b) <= tol; }

// The color the renderer gives a pixel of `fg` at the coverage `level` over
// black: the same blend through fillRect(), so the comparisons are exact
Color refPixel(PixelFormat fmt, Color fg, int level) {
  OwnedSurface s = createSurface(fmt, 1, 1);
  Graphics2D g(s);
  g.clear(Colors::BLACK);
  const uint32_t v = (uint32_t)level * (uint32_t)colorA(fg) + 128u;
  g.fillRect(0, 0, 1, 1, colorWithAlpha(fg, (int)((v + (v >> 8)) >> 8)));
  return g.getPixel(0, 0);
}

// refPixel() for every coverage of a 4-bit glyph (level v * 17)
struct Ref16 {
  Color c[16];
  Ref16(PixelFormat fmt, Color fg) {
    for (int v = 0; v < 16; v++) c[v] = refPixel(fmt, fg, v * 17);
  }
  Color operator[](int level) const { return c[level / 17]; }
};

// Bits i .. i + n - 1 of a bit stream, MSB first
uint32_t bitsAt(const uint8_t *bits, uint32_t i, int n) {
  uint32_t v = 0;
  for (int k = 0; k < n; k++, i++)
    v = (v << 1) | ((bits[i >> 3] >> (7 - (i & 7))) & 1u);
  return v;
}

const lv_font_fmt_txt_dsc_t *dscOf(const lv_font_t &f) {
  return (const lv_font_fmt_txt_dsc_t *)f.dsc;
}

// Glyph id of a code point of a font whose cmaps are all FORMAT0_TINY (the
// bundled fonts)
uint32_t tinyGlyphId(const lv_font_t &f, uint32_t code) {
  const lv_font_fmt_txt_dsc_t *d = dscOf(f);
  for (int i = 0; i < d->cmap_num; i++) {
    const lv_font_fmt_txt_cmap_t &c = d->cmaps[i];
    CHECK(c.type == LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY);
    if (code >= c.range_start && code < c.range_start + c.range_length)
      return c.glyph_id_start + (code - c.range_start);
  }
  return 0;
}

// Coverage of pixel (x, y) of a plain glyph, read from the bit stream
int glyphLevel(const lv_font_t &f, uint32_t gid, int x, int y) {
  const lv_font_fmt_txt_dsc_t *d = dscOf(f);
  const lv_font_fmt_txt_glyph_dsc_t &g = d->glyph_dsc[gid];
  const uint32_t bi =
      g.bitmap_index * 8u + ((uint32_t)y * g.box_w + (uint32_t)x) * d->bpp;
  const uint32_t v = bitsAt(d->glyph_bitmap, bi, d->bpp);
  return d->bpp == 1 ? (v ? 255 : 0) : (int)(v * 255u / ((1u << d->bpp) - 1u));
}

// Top-left target pixel of the glyph of `code` drawn with its line box at
// (x, y)
void glyphOrigin(const Graphics2D &g, const lv_font_t &f, uint32_t gid, int x,
                 int y, int &gx, int &gy) {
  const lv_font_fmt_txt_glyph_dsc_t &gd = dscOf(f)->glyph_dsc[gid];
  gx = x + gd.ofs_x;
  gy = y + g.textState().ascent - (gd.box_h + gd.ofs_y);
}

// --- The bundled fonts -------------------------------------------------------

void testBundled() {
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 64, 24);
  Graphics2D g(s);
  // Font references
  Font none;
  CHECK(!none && none == nullptr);
  Font fu(&Unscii8);
  CHECK(fu && fu.lvgl() == &Unscii8 && fu.gfx() == nullptr);
  Font fg(&ShapoSansP_s08c07);
  CHECK(fg.gfx() == &ShapoSansP_s08c07 && fg.lvgl() == nullptr && fg != fu);
  CHECK_EQ(Graphics2D::glyphScratchBytes(fg), 0);

  // Unscii8: 1 bit per pixel, so it goes the way of a GFXfont glyph
  g.setFont(&Unscii8);
  CHECK(g.font() == &Unscii8);
  const TextMetrics a = g.charMetrics('A');
  CHECK_EQ(a.width, 8);
  CHECK_EQ(a.height, Unscii8.line_height);
  CHECK_EQ(a.ascent, Unscii8.line_height - Unscii8.base_line);
  CHECK_EQ(a.lineAdvance, Unscii8.line_height);
  CHECK_EQ(g.textMetrics("ABC").width, 24);
  CHECK_EQ(g.charMetrics(0x3042).width, 0);  // not in the font
  g.clear(Colors::BLACK);
  g.setTextColor(Colors::WHITE);
  g.drawString(3, 2, "A");
  const uint32_t gidA = tinyGlyphId(Unscii8, 'A');
  const lv_font_fmt_txt_glyph_dsc_t &da = dscOf(Unscii8)->glyph_dsc[gidA];
  int gx, gy;
  glyphOrigin(g, Unscii8, gidA, 3, 2, gx, gy);
  int lit = 0;
  for (int y = 0; y < da.box_h; y++)
    for (int x = 0; x < da.box_w; x++) {
      const bool set = glyphLevel(Unscii8, gidA, x, y) != 0;
      CHECK_EQ(g.getPixel(gx + x, gy + y), set ? Colors::WHITE : Colors::BLACK);
      lit += set;
    }
  CHECK(lit > 0);
  CHECK_EQ(countColor(g, Colors::WHITE), lit);
  // The cursor advanced
  CHECK_EQ(g.cursor().x, 3 + 8);

  // DejaVuSans16: 4 bits per pixel, blended by the coverage
  g.setFont(&DejaVuSans16);
  CHECK(Graphics2D::glyphScratchBytes(&DejaVuSans16) > 0);
  CHECK_EQ(g.textMetrics("").height, DejaVuSans16.line_height);
  g.clear(Colors::BLACK);
  g.drawString(2, 1, "g");
  const uint32_t gidG = tinyGlyphId(DejaVuSans16, 'g');
  const lv_font_fmt_txt_glyph_dsc_t &dg = dscOf(DejaVuSans16)->glyph_dsc[gidG];
  glyphOrigin(g, DejaVuSans16, gidG, 2, 1, gx, gy);
  const Ref16 refWhite(PixelFormat::RGB565_SWAPPED, Colors::WHITE);
  int grays = 0, whites = 0, bad = 0;
  for (int y = 0; y < dg.box_h; y++)
    for (int x = 0; x < dg.box_w; x++) {
      const int level = glyphLevel(DejaVuSans16, gidG, x, y);
      const Color c = g.getPixel(gx + x, gy + y);
      if (c != refWhite[level]) bad++;
      if (level == 255) whites++;
      if (level > 0 && level < 255) grays++;
    }
  CHECK_EQ(bad, 0);
  CHECK(whites > 0 && grays > 0);
  CHECK_EQ(countColor(g, Colors::WHITE), whites);
  // Nothing outside the glyph box
  int outside = 0;
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 64; x++)
      if ((x < gx || x >= gx + dg.box_w || y < gy || y >= gy + dg.box_h) &&
          g.getPixel(x, y) != Colors::BLACK)
        outside++;
  CHECK_EQ(outside, 0);

  // A background box of advance x line height per glyph, as for a GFXfont
  g.clear(Colors::BLACK);
  g.setTextColor(Colors::WHITE, Colors::BLUE);
  g.drawString(1, 1, "ab");
  const TextMetrics ab = g.textMetrics("ab");
  CHECK_EQ(countColor(g, Colors::BLACK), 64 * 24 - ab.width * ab.height);

  // A color with alpha, and the opacity, scale the coverage
  const Color half = makeColor(255, 255, 255, 128);
  const Ref16 refHalf(PixelFormat::RGB565_SWAPPED, half);
  g.setTextColor(half);
  g.clear(Colors::BLACK);
  g.drawString(2, 1, "g");
  glyphOrigin(g, DejaVuSans16, gidG, 2, 1, gx, gy);
  bad = 0;
  for (int y = 0; y < dg.box_h; y++)
    for (int x = 0; x < dg.box_w; x++) {
      const int level = glyphLevel(DejaVuSans16, gidG, x, y);
      if (g.getPixel(gx + x, gy + y) != refHalf[level]) bad++;
    }
  CHECK_EQ(bad, 0);
  CHECK(countColor(g, Colors::WHITE) == 0 && countLit(g) > 0);
  g.setTextColor(Colors::WHITE);

  // GRAY1: the coverage is thresholded at half
#if SHAPOGFX_FORMAT_GRAY1
  {
    OwnedSurface s1 = createSurface(PixelFormat::GRAY1, 32, 24);
    Graphics2D g1(s1);
    g1.clear(Colors::BLACK);
    g1.setFont(&DejaVuSans16);
    g1.setTextColor(Colors::WHITE);
    g1.drawString(2, 1, "g");
    glyphOrigin(g1, DejaVuSans16, gidG, 2, 1, gx, gy);
    for (int y = 0; y < dg.box_h; y++)
      for (int x = 0; x < dg.box_w; x++) {
        const int level = glyphLevel(DejaVuSans16, gidG, x, y);
        CHECK_EQ(g1.getPixel(gx + x, gy + y),
                 level >= 128 ? Colors::WHITE : Colors::BLACK);
      }
  }
#endif

  // Fonts the renderer cannot use leave the context without a font
  lv_font_t subpx = DejaVuSans16;
  subpx.subpx = LV_FONT_SUBPX_HOR;
  g.setFont(&subpx);
  CHECK(!g.font());
  g.setFont(&DejaVuSans16);
  g.setFont(nullptr);
  CHECK(!g.font());
}

// --- The ShapoFont fonts (2 bits per pixel, several cmaps) -------------------

// Every glyph of one of the 2-bit fonts against the bit stream: the exact
// blend of each coverage, nothing outside the glyph box, advances, and an
// advance of 0 with nothing drawn for code points the font lacks
void checkShapoFont(const lv_font_t &f, const char *all, int missing) {
  const lv_font_fmt_txt_dsc_t *d = dscOf(f);
  CHECK_EQ(d->bpp, 2);
  CHECK(d->kern_dsc == nullptr);
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 64, 56);
  Graphics2D g(s);
  g.setFont(&f);
  CHECK(g.font() == &f);
  CHECK(Graphics2D::glyphScratchBytes(&f) > 0);
  const TextMetrics m = g.textMetrics(all);
  CHECK_EQ(m.height, f.line_height);
  const Color ref[4] = {refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 0),
                        refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 85),
                        refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 170),
                        refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 255)};
  g.setTextColor(Colors::WHITE);
  int bad = 0, outside = 0, width = 0, levels[4] = {0, 0, 0, 0};
  for (const char *p = all; *p; p++) {
    const uint32_t gid = tinyGlyphId(f, (uint8_t)*p);
    CHECK(gid != 0);
    const lv_font_fmt_txt_glyph_dsc_t &gd = d->glyph_dsc[gid];
    const int adv = (gd.adv_w + 8) >> 4;
    CHECK_EQ(g.charMetrics((uint8_t)*p).width, adv);
    width += adv;
    g.clear(Colors::BLACK);
    CHECK_EQ(g.drawChar(20, 4, (uint8_t)*p), adv);
    int gx, gy;
    glyphOrigin(g, f, gid, 20, 4, gx, gy);
    CHECK(gx >= 0 && gy >= 0 && gx + gd.box_w <= 64 && gy + gd.box_h <= 56);
    for (int y = 0; y < gd.box_h; y++)
      for (int x = 0; x < gd.box_w; x++) {
        const int level = glyphLevel(f, gid, x, y);
        levels[level / 85]++;
        if (g.getPixel(gx + x, gy + y) != ref[level / 85]) bad++;
        g.setPixel(gx + x, gy + y, Colors::BLACK);  // checked: blank it
      }
    outside += countLit(g);
  }
  CHECK_EQ(bad, 0);
  CHECK_EQ(outside, 0);
  CHECK_EQ(m.width, width);
  CHECK(levels[1] > 0 && levels[2] > 0 && levels[3] > 0);

  // A code point without a glyph
  CHECK_EQ(tinyGlyphId(f, (uint32_t)missing), 0u);
  CHECK_EQ(g.charMetrics(missing).width, 0);
  g.clear(Colors::BLACK);
  CHECK_EQ(g.drawChar(20, 4, missing), 0);
  CHECK_EQ(countLit(g), 0);
}

void testShapoFont() {
  checkShapoFont(MameSansP_s15c12g02,
                 " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                 "[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~",
                 0xA9);
  checkShapoFont(MameSansP_s15c12w02g02, "The quick brown fox jumps over 13 lazy dogs?!",
                 0xE9);
  // Three FORMAT0_TINY cmaps (".", "0".."9", "A".."F"); "/" falls in between.
  // The period has an advance of 0 and a negative ofs_x: it is drawn into the
  // corner of the digit before it
  checkShapoFont(MameSeg7_s22c20w03g02, ".0123456789ABCDEF", '/');
  checkShapoFont(MameSeg7_s40c38w06g02, "0123456789.ABCDEF", '/');
  CHECK_EQ(dscOf(MameSeg7_s22c20w03g02)->cmap_num, 3);
  CHECK_EQ(MameSansP_s15c12g02.line_height, MameSansP_s15c12w02g02.line_height);
  // The gray MameSansP keeps the line height of the 1-bit GFXfont MameSansP
  CHECK_EQ(MameSansP_s15c12g02.line_height, (int)MameSansP_s15c12.yAdvance);
}

// --- Compressed fonts ---------------------------------------------------------

void testCompressed() {
  static uint8_t arena[8192];
  for (PixelFormat fmt : {PixelFormat::RGB565_SWAPPED, PixelFormat::ARGB4444,
                          PixelFormat::GRAY1}) {
    if (!isFormatEnabled(fmt)) continue;
    OwnedSurface sa = createSurface(fmt, 72, 24), sb = createSurface(fmt, 72, 24);
    Graphics2D ga(sa), gb(sb);
    CHECK(ga.init(arena, sizeof(arena)));
    ga.clear(Colors::BLACK);
    gb.clear(Colors::BLACK);
    ga.setFont(&DejaVuSans16Compressed);
    gb.setFont(&DejaVuSans16);
#if SHAPOGFX2D_LVGL_FONT_COMPRESSED
    const char *text = "Ag@\xC3\xA9";  // with a glyph of the Latin-1 range
    CHECK(ga.font() == &DejaVuSans16Compressed);
    CHECK_EQ(Graphics2D::glyphScratchBytes(&DejaVuSans16Compressed),
             Graphics2D::glyphScratchBytes(&DejaVuSans16));
    CHECK_EQ(ga.textMetrics(text).width, gb.textMetrics(text).width);
    ga.setTextColor(Colors::WHITE);
    gb.setTextColor(Colors::WHITE);
    ga.drawString(1, 2, text);
    gb.drawString(1, 2, text);
    CHECK(samePixels(sa, sb));
    CHECK(countLit(gb) > 50);
    // Without an arena the glyphs are skipped, the advance stays
    Graphics2D gc(sa);
    gc.clear(Colors::BLACK);
    gc.setFont(&DejaVuSans16Compressed);
    gc.setTextColor(Colors::WHITE);
    gc.drawString(1, 2, text);
    CHECK_EQ(countLit(gc), 0);
    CHECK_EQ(gc.cursor().x, 1 + gb.textMetrics(text).width);
    // With too little scratch memory likewise (the arena holds the stack
    // and a few bytes)
    Graphics2D gd(sa);
    CHECK(gd.init(arena, Graphics2D::arenaBytes(16)));
    gd.clear(Colors::BLACK);
    gd.setFont(&DejaVuSans16Compressed);
    gd.setTextColor(Colors::WHITE);
    gd.drawString(1, 2, text);
    CHECK_EQ(countLit(gd), 0);
    gd.deinit();
#else
    CHECK(!ga.font());  // compressed fonts are compiled out
#endif
    ga.deinit();
  }
}

// --- Kerning -----------------------------------------------------------------

void testKerning() {
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 96, 24);
  Graphics2D g(s);
  g.setFont(&DejaVuSans16);
  const lv_font_fmt_txt_dsc_t *d = dscOf(DejaVuSans16);
  CHECK(d->kern_dsc != nullptr && d->kern_classes == 1);
  const int a = g.charMetrics('A').width, v = g.charMetrics('V').width;
  const int av = g.textMetrics("AV").width;
  CHECK(av < a + v);  // "AV" is kerned closer
  CHECK_EQ(g.charMetrics('A', 'V').width + v, av);
  CHECK_EQ(g.textMetrics("AVA").width, g.charMetrics('A', 'V').width +
                                           g.charMetrics('V', 'A').width + a);
  // The value from the class table, applied as LVGL does
  const lv_font_fmt_txt_kern_classes_t *k =
      (const lv_font_fmt_txt_kern_classes_t *)d->kern_dsc;
  const uint32_t gidA = tinyGlyphId(DejaVuSans16, 'A'),
                 gidV = tinyGlyphId(DejaVuSans16, 'V');
  const int lc = k->left_class_mapping[gidA], rc = k->right_class_mapping[gidV];
  CHECK(lc > 0 && rc > 0);
  const int kv = (k->class_pair_values[(lc - 1) * k->right_class_cnt + (rc - 1)] *
                  d->kern_scale) >>
                 4;
  CHECK(kv < 0);
  CHECK_EQ(g.charMetrics('A', 'V').width,
           (std::max(0, (int)d->glyph_dsc[gidA].adv_w + kv) + 8) >> 4);
  // drawString() advances by the same amount
  g.drawString(0, 0, "AVA");
  CHECK_EQ(g.cursor().x, g.textMetrics("AVA").width);
  // No kerning over a line break, and none when the font turns it off
  CHECK_EQ(g.textMetrics("A\nV").width, std::max(a, v));
  lv_font_t noKern = DejaVuSans16;
  noKern.kerning = LV_FONT_KERNING_NONE;
  g.setFont(&noKern);
  CHECK_EQ(g.textMetrics("AV").width, a + v);
}

// --- UTF-8 -------------------------------------------------------------------

void testUtf8() {
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 64, 24);
  Graphics2D g(s);
  g.setFont(&DejaVuSans16);
  const int e = g.charMetrics(0xE9).width;  // e acute
  CHECK(e > 0);
#if SHAPOGFX2D_UNICODE
  CHECK_EQ(g.textMetrics("\xC3\xA9").width, e);  // UTF-8
  CHECK_EQ(g.textMetrics("\xE9").width, e);      // not UTF-8: Latin-1
  CHECK_EQ(g.textMetrics("a\xC3\xA9").width, g.charMetrics('a', 0xE9).width + e);
  // A code point the font lacks takes no room; a 3-byte sequence is one
  // character
  CHECK_EQ(g.textMetrics("\xE3\x81\x82").width, 0);
  CHECK_EQ(g.textMetrics("a\xE3\x81\x82").width, g.charMetrics('a').width);
  // A GFXfont sees the same code points
  g.setFont(&ShapoSansP_s08c07);
  CHECK_EQ(g.textMetrics("\xC3\xA9").width, 0);
  CHECK_EQ(g.textMetrics("a\xC3\xA9" "b").width,
           g.charMetrics('a').width + g.charMetrics('b').width);
#else
  CHECK_EQ(g.textMetrics("\xC3\xA9").width,
           g.charMetrics(0xC3).width + g.charMetrics(0xA9).width);
  CHECK_EQ(g.textMetrics("\xE9").width, e);
#endif
}

// --- Synthetic fonts: the other character maps, kerning tables and depths ---

// A font built in the test. The arrays are static so that the font can be
// referenced after the builder returns.
struct TestFont {
  lv_font_t font;
  lv_font_fmt_txt_dsc_t dsc;
  std::vector<uint8_t> bitmap;
  std::vector<lv_font_fmt_txt_glyph_dsc_t> glyphs;
  std::vector<lv_font_fmt_txt_cmap_t> cmaps;
  std::vector<uint16_t> unicodeList;
  std::vector<uint8_t> ofs8;
  std::vector<uint16_t> ofs16;
  lv_font_fmt_txt_kern_pair_t pairs;
  std::vector<uint8_t> pairIds8;
  std::vector<uint16_t> pairIds16;
  std::vector<int8_t> pairValues;

  TestFont() {
    std::memset(&font, 0, sizeof(font));
    std::memset(&dsc, 0, sizeof(dsc));
    std::memset(&pairs, 0, sizeof(pairs));
    glyphs.push_back({0, 0, 0, 0, 0, 0});  // id 0 reserved
    font.line_height = 6;
    font.base_line = 2;
    font.dsc = &dsc;
  }
  // Adds a glyph of w x h pixels of `values` (one per pixel) at bpp; returns
  // its id
  uint32_t addGlyph(int w, int h, int bpp, const std::vector<uint8_t> &values,
                    int advPx, int ofsX, int ofsY, int stride = 0) {
    lv_font_fmt_txt_glyph_dsc_t g = {};
    g.bitmap_index = (uint32_t)bitmap.size();
    g.adv_w = (uint32_t)advPx * 16u;
    g.box_w = (uint8_t)w;
    g.box_h = (uint8_t)h;
    g.ofs_x = (int8_t)ofsX;
    g.ofs_y = (int8_t)ofsY;
    glyphs.push_back(g);
    for (int y = 0; y < h; y++) {
      std::vector<uint8_t> row;
      uint32_t bit = 0;
      for (int x = 0; x < w; x++) {
        for (int b = bpp - 1; b >= 0; b--, bit++) {
          if (bit % 8 == 0) row.push_back(0);
          if ((values[y * w + x] >> b) & 1) row[bit / 8] |= 0x80 >> (bit % 8);
        }
      }
      if (stride) {
        while ((int)row.size() % stride) row.push_back(0);
        bitmap.insert(bitmap.end(), row.begin(), row.end());
      } else {
        // continuous: append the bits
        for (uint32_t i = 0; i < bit; i++) {
          if (contBits % 8 == 0) bitmap.push_back(0);
          if (row[i / 8] & (0x80 >> (i % 8)))
            bitmap[contBits / 8] |= 0x80 >> (contBits % 8);
          contBits++;
        }
      }
    }
    // (every glyph starts on a byte)
    contBits = (uint32_t)bitmap.size() * 8u;
    return (uint32_t)glyphs.size() - 1;
  }
  uint32_t contBits = 0;
  void finish(int bpp, int bitmapFormat = LV_FONT_FMT_TXT_PLAIN, int stride = 0) {
    dsc.glyph_bitmap = bitmap.data();
    dsc.glyph_dsc = glyphs.data();
    dsc.cmaps = cmaps.data();
    dsc.cmap_num = (uint16_t)cmaps.size();
    dsc.bpp = (uint8_t)bpp;
    dsc.bitmap_format = (uint8_t)bitmapFormat;
    dsc.stride = (uint8_t)stride;
    if (!pairValues.empty()) {
      pairs.glyph_ids = pairIds16.empty() ? (const void *)pairIds8.data()
                                          : (const void *)pairIds16.data();
      pairs.glyph_ids_size = pairIds16.empty() ? 0 : 1;
      pairs.values = pairValues.data();
      pairs.pair_cnt = (uint32_t)pairValues.size();
      dsc.kern_dsc = &pairs;
      dsc.kern_scale = 16;
      dsc.kern_classes = 0;
    }
  }
};

void testSynthetic() {
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 32, 16);
  Graphics2D g(s);

  // 2 bits per pixel, continuous rows, a FORMAT0_FULL map with a gap, 8-bit
  // kern pairs
  TestFont f2;
  const uint32_t ga = f2.addGlyph(3, 2, 2, {1, 2, 3, 0, 3, 1}, 4, 0, 0);
  const uint32_t gc = f2.addGlyph(1, 1, 2, {3}, 2, 1, -1);
  CHECK_EQ(ga, 1);
  CHECK_EQ(gc, 2);
  CHECK_EQ(f2.bitmap.size(), 3);  // 12 bits, then 2 bits on a new byte
  CHECK_EQ(f2.bitmap[0], 0x6C);
  CHECK_EQ(f2.bitmap[1], 0xD0);
  CHECK_EQ(f2.bitmap[2], 0xC0);
  f2.ofs8 = {0, 0, 1};  // a, (b missing), c
  f2.cmaps.push_back({'a', 3, 1, nullptr, f2.ofs8.data(), 3,
                      LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL});
  f2.pairIds8 = {1, 2, 2, 1};  // (a, c): -1 px; (c, a): +2 px
  f2.pairValues = {-16, 32};
  f2.finish(2);
  g.setFont(&f2.font);
  CHECK(g.font() == &f2.font);
  CHECK_EQ(g.charMetrics('a').width, 4);
  CHECK_EQ(g.charMetrics('b').width, 0);
  CHECK_EQ(g.charMetrics('c').width, 2);
  CHECK_EQ(g.charMetrics('d').width, 0);
  CHECK_EQ(g.textMetrics("ac").width, 4 - 1 + 2);
  CHECK_EQ(g.textMetrics("ca").width, 2 + 2 + 4);
  CHECK_EQ(g.textMetrics("aa").width, 8);
  CHECK_EQ(g.charMetrics('a').ascent, 4);
  g.clear(Colors::BLACK);
  g.setTextColor(Colors::WHITE);
  g.drawString(5, 3, "a");
  // The glyph's box top is ascent - (box_h + ofs_y) = 4 - 2 below the line
  // box top
  const int levels[6] = {85, 170, 255, 0, 255, 85};
  for (int y = 0; y < 2; y++)
    for (int x = 0; x < 3; x++)
      CHECK_EQ(g.getPixel(5 + x, 3 + 2 + y),
               refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, levels[y * 3 + x]));
  CHECK_EQ(countLit(g), 5);

  // 8 bits per pixel, rows padded to 4 bytes, a SPARSE_FULL map that maps
  // the code points out of order, 16-bit kern pairs; the fallback of f2
  TestFont f8;
  const uint32_t h1 = f8.addGlyph(2, 1, 8, {10, 200}, 3, 0, 0, 4);
  const uint32_t h2 = f8.addGlyph(1, 2, 8, {255, 128}, 5, 0, 1, 4);
  CHECK_EQ(f8.bitmap.size(), 12);
  f8.unicodeList = {0, 5};  // U+0100 -> h2, U+0105 -> h1
  f8.ofs16 = {(uint16_t)(h2 - 1), (uint16_t)(h1 - 1)};
  f8.cmaps.push_back({0x100, 6, 1, f8.unicodeList.data(), f8.ofs16.data(), 2,
                      LV_FONT_FMT_TXT_CMAP_SPARSE_FULL});
  f8.pairIds16 = {(uint16_t)h1, (uint16_t)h2};  // (U+0105, U+0100): -2 px
  f8.pairValues = {-32};
  f8.finish(8, LV_FONT_FMT_TXT_PLAIN, 4);
  g.setFont(&f8.font);
  CHECK_EQ(g.charMetrics(0x100).width, 5);
  CHECK_EQ(g.charMetrics(0x105).width, 3);
  CHECK_EQ(g.charMetrics(0x101).width, 0);
  CHECK_EQ(g.charMetrics(0x105, 0x100).width, 1);
  CHECK_EQ(g.charMetrics(0x100, 0x105).width, 5);
  g.clear(Colors::BLACK);
  CHECK_EQ(g.drawChar(1, 1, 0x105), 3);
  CHECK_EQ(g.getPixel(1, 1 + 4 - 1), refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 10));
  CHECK_EQ(g.getPixel(2, 1 + 4 - 1), refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 200));
  CHECK_EQ(countLit(g), 2);
  g.clear(Colors::BLACK);
  CHECK_EQ(g.drawChar(1, 1, 0x100), 5);  // 1 x 2 with ofs_y 1
  CHECK_EQ(g.getPixel(1, 1 + 4 - 3), Colors::WHITE);
  CHECK_EQ(g.getPixel(1, 1 + 4 - 2), refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE, 128));
  CHECK_EQ(countLit(g), 2);
  // Through the fallback chain: the glyphs of f8 from f2, no kerning
  // between glyphs of different fonts
  f2.font.fallback = &f8.font;
  g.setFont(&f2.font);
  CHECK_EQ(g.charMetrics(0x100).width, 5);
  CHECK_EQ(g.charMetrics('a', 0x100).width, 4);
#if SHAPOGFX2D_UNICODE
  CHECK_EQ(g.textMetrics("a\xC4\x80").width, 4 + 5);
#endif
  CHECK_EQ(g.textMetrics("ac").width, 5);  // f2's own kerning still applies
  g.clear(Colors::BLACK);
  CHECK_EQ(g.drawChar(1, 1, 0x100), 5);
  CHECK_EQ(countLit(g), 2);
  f2.font.fallback = nullptr;

  // SPARSE_TINY, and a code point beyond the BMP
  TestFont ft;
  ft.addGlyph(1, 1, 1, {1}, 2, 0, 0);
  ft.addGlyph(1, 1, 1, {1}, 3, 0, 0);
  ft.unicodeList = {0x0, 0x400};  // U+1F600, U+1FA00
  ft.cmaps.push_back({0x1F600, 0x401, 1, ft.unicodeList.data(), nullptr, 2,
                      LV_FONT_FMT_TXT_CMAP_SPARSE_TINY});
  ft.finish(1);
  g.setFont(&ft.font);
  CHECK_EQ(g.charMetrics(0x1F600).width, 2);
  CHECK_EQ(g.charMetrics(0x1FA00).width, 3);
  CHECK_EQ(g.charMetrics(0x1F601).width, 0);
#if SHAPOGFX2D_UNICODE
  CHECK_EQ(g.textMetrics("\xF0\x9F\x98\x80\xF0\x9F\xA8\x80").width, 5);
#endif
}

// --- The RLE decoder against an encoder written from the format ----------------

#if SHAPOGFX2D_LVGL_FONT_COMPRESSED
struct BitWriter {
  std::vector<uint8_t> out;
  uint32_t pos = 0;
  void put(uint32_t v, int n) {
    for (int i = n - 1; i >= 0; i--, pos++) {
      if (pos % 8 == 0) out.push_back(0);
      if ((v >> i) & 1u) out[pos / 8] |= 0x80 >> (pos % 8);
    }
  }
};

// LVGL's RLE (lv_font_conv compress.js): a value; after two equal values a
// bit per repeat (1: again, 0: a new value follows); the 11th repeat bit is
// followed by a 6-bit count n: n repeats (the 11th included), then a new
// value (n = 0: the new value at once, in place of the 11th repeat)
std::vector<uint8_t> rleEncode(const std::vector<uint8_t> &v, int bpp) {
  BitWriter w;
  enum { SINGLE, REPEATED, COUNTER } state = SINGLE;
  uint32_t prev = 0, count = 0;
  size_t i = 0;
  const size_t n = v.size();
  while (i < n) {
    switch (state) {
      case SINGLE:
        w.put(v[i], bpp);
        if (i > 0 && v[i] == prev) {
          count = 0;
          state = REPEATED;
        }
        prev = v[i++];
        break;
      case REPEATED:
        if (v[i] == prev) {
          w.put(1, 1);
          count++;
          i++;
          if (count == 11) {
            // The count covers the pixel of the 11th bit too (a count of 0
            // would make that bit output the new value instead)
            size_t more = 0;
            while (i + more < n && v[i + more] == prev && more < 62) more++;
            w.put((uint32_t)more + 1, 6);
            count = (uint32_t)more + 1;
            state = COUNTER;
          }
        } else {
          w.put(0, 1);
          w.put(v[i], bpp);
          prev = v[i++];
          state = SINGLE;
        }
        break;
      case COUNTER:
        if (--count == 0) {
          w.put(v[i], bpp);
          prev = v[i++];
          state = SINGLE;
        } else {
          CHECK(v[i] == prev);
          i++;
        }
        break;
    }
  }
  return w.out;
}

#endif  // SHAPOGFX2D_LVGL_FONT_COMPRESSED

void testRle() {
#if SHAPOGFX2D_LVGL_FONT_COMPRESSED
  static uint8_t arena[8192];
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 16, 80);
  Graphics2D g(s);
  CHECK(g.init(arena, sizeof(arena)));
  // Pixel values with short and long runs, a value per pixel
  const int w = 6, h = 70;
  for (int bpp : {2, 3, 4}) {
    for (int prefilter = 0; prefilter < 2; prefilter++) {
      std::vector<uint8_t> values((size_t)w * h);
      const int maxv = (1 << bpp) - 1;
      uint32_t seed = 12345u + (uint32_t)bpp;
      for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
          seed = seed * 1103515245u + 12345u;
          int v;
          if (y < 14) {
            v = (int)((seed >> 16) % (uint32_t)(maxv + 1));  // noise
          } else if (y < 30) {
            v = maxv;  // a long run (96 pixels)
          } else if (y < 32) {
            v = (x + y) & 1 ? maxv : 0;  // alternating
          } else if (y < 50) {
            v = (y - 32) / 3 % (maxv + 1);  // runs of 18
          } else {
            v = y == 69 ? 0 : maxv;  // another long run, 0 at the end
          }
          values[(size_t)y * w + x] = (uint8_t)v;
        }
      }
      // (4 bits: only values the target can tell apart)
      if (bpp == 4)
        for (uint8_t &v : values) v = (uint8_t)(v / 5 * 5);
      std::vector<uint8_t> enc = values;
      if (prefilter)
        for (int y = h - 1; y > 0; y--)
          for (int x = 0; x < w; x++) enc[(size_t)y * w + x] ^= enc[(size_t)(y - 1) * w + x];
      const std::vector<uint8_t> stream = rleEncode(enc, bpp);
      CHECK(stream.size() < values.size() * (size_t)bpp / 8);  // it compresses
      TestFont f;
      f.bitmap = stream;
      f.bitmap.resize(f.bitmap.size() + 4);  // (the decoder may look a byte ahead)
      lv_font_fmt_txt_glyph_dsc_t gd = {};
      gd.bitmap_index = 0;
      gd.adv_w = (uint32_t)(w + 1) * 16u;
      gd.box_w = (uint8_t)w;
      gd.box_h = (uint8_t)h;
      f.glyphs.push_back(gd);
      f.cmaps.push_back({'A', 1, 1, nullptr, nullptr, 0,
                         LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY});
      f.font.line_height = h + 2;
      f.font.base_line = 2;
      f.finish(bpp, prefilter ? LV_FONT_FMT_TXT_COMPRESSED
                              : LV_FONT_FMT_TXT_COMPRESSED_NO_PREFILTER);
      g.setFont(&f.font);
      CHECK(g.font() == &f.font);
      g.clear(Colors::BLACK);
      g.setTextColor(Colors::WHITE);
      g.drawString(2, 0, "A");
      static const int OPA3[8] = {0, 36, 73, 109, 146, 182, 218, 255};
      Color ref[16];
      for (int v = 0; v <= maxv; v++)
        ref[v] = refPixel(PixelFormat::RGB565_SWAPPED, Colors::WHITE,
                          bpp == 2 ? v * 85 : bpp == 3 ? OPA3[v] : v * 17);
      int bad = 0;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
          if (g.getPixel(2 + x, y) != ref[values[(size_t)y * w + x]]) bad++;
      CHECK_EQ(bad, 0);
      CHECK_EQ(countLit(g), (int)std::count_if(values.begin(), values.end(),
                                                [](uint8_t v) { return v != 0; }));
    }
  }
  g.deinit();
#endif
}

// --- Transforms ------------------------------------------------------------------

void testTransformed() {
#if SHAPOGFX2D_TRANSFORM
  static uint8_t arena[8192];
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 64, 48);
  Graphics2D g(s);
  CHECK(g.init(arena, sizeof(arena)));
  g.setFont(&DejaVuSans16);
  g.setTextColor(Colors::WHITE);
  const uint32_t gidG = tinyGlyphId(DejaVuSans16, 'g');
  const lv_font_fmt_txt_glyph_dsc_t &dg = dscOf(DejaVuSans16)->glyph_dsc[gidG];
  // Scaled by 2 without antialiasing: every glyph pixel becomes a 2 x 2
  // block (nearest neighbor)
  g.clear(Colors::BLACK);
  g.scale(2);
  g.drawString(1, 1, "g");
  int gx, gy;
  glyphOrigin(g, DejaVuSans16, gidG, 1, 1, gx, gy);
  const Ref16 ref(PixelFormat::RGB565_SWAPPED, Colors::WHITE);
  int bad = 0;
  for (int y = 0; y < dg.box_h; y++)
    for (int x = 0; x < dg.box_w; x++) {
      const int level = glyphLevel(DejaVuSans16, gidG, x, y);
      for (int k = 0; k < 4; k++)
        if (g.getPixel(2 * (gx + x) + (k & 1), 2 * (gy + y) + (k >> 1), false) !=
            ref[level])
          bad++;
    }
  CHECK_EQ(bad, 0);
  const int plain = countLit(g);
  // The metrics are in drawing coordinates, the device metrics scaled
  CHECK_EQ(g.textMetrics("g").width, g.charMetrics('g').width);
  CHECK(std::fabs(g.deviceTextMetrics("g").width - 2.0f * g.charMetrics('g').width) < 1e-3f);
  // With antialiasing the samples are bilinear: still the glyph, with more
  // shades
  g.setAntialias(true);
  g.clear(Colors::BLACK);
  g.drawString(1, 1, "g");
  CHECK(countLit(g) >= plain);
  CHECK(near(countLit(g), plain, plain / 2));
  g.setAntialias(false);
  // Rotated: drawn, within the bounding box of the turned glyph
  g.resetTransform();
  g.translate(32, 8);
  g.rotate(0.5f);
  g.clear(Colors::BLACK);
  g.drawString(0, 0, "g");
  CHECK(countLit(g) > 20);
  g.setAntialias(true);
  g.clear(Colors::BLACK);
  g.drawString(0, 0, "g");
  CHECK(countLit(g) > 20);
  g.setAntialias(false);
  // A 1-bit font under a transform needs no arena (a mask, like a GFXfont)
  g.resetTransform();
  g.scale(2);
  g.setFont(&Unscii8);
  g.clear(Colors::BLACK);
  g.drawString(0, 0, "A");
  const int unscii = countLit(g);
  CHECK(unscii > 0);
  Graphics2D gn(s);
  gn.scale(2);
  gn.setFont(&Unscii8);
  gn.setTextColor(Colors::WHITE);
  gn.clear(Colors::BLACK);
  gn.drawString(0, 0, "A");
  CHECK_EQ(countLit(gn), unscii);
  // An alpha font under a transform without an arena is skipped, the
  // advance stays
  gn.setFont(&DejaVuSans16);
  gn.clear(Colors::BLACK);
  gn.drawString(0, 0, "g");
  CHECK_EQ(countLit(gn), 0);
  CHECK_EQ(gn.cursor().x, gn.charMetrics('g').width);
  g.deinit();
#endif
}

// --- State and vg ---------------------------------------------------------------

void testStateAndVg() {
  static uint8_t arena[4096];
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 64, 32);
  OwnedSurface sb = createSurface(PixelFormat::RGB565_SWAPPED, 64, 32);
  Graphics2D g(s), gb(sb);
  CHECK(g.init(arena, sizeof(arena)));
  // The font survives the state stack
  g.setFont(&DejaVuSans16);
  CHECK(g.pushState());
  g.setFont(&ShapoSansP_s08c07);
  CHECK(g.font() == &ShapoSansP_s08c07);
  g.popState();
  CHECK(g.font() == &DejaVuSans16);
  CHECK_EQ(g.textState().lineHeight, DejaVuSans16.line_height);
  // A vg TEXT shape with an LVGL font draws like drawString() with the
  // baseline at (x, y)
  const vg::Text txt = {"Ag", &DejaVuSans16, 5, 20};
  vg::Shape ts = {vg::ShapeKind::TEXT, 0, {0, 0}, &txt, vg::solidBrush(Colors::CYAN),
                  vg::NO_BRUSH, vg::strokeStyle(1), affine2f::translation(3, 0),
                  nullptr};
  const vg::Picture pt = {&ts, 1, 0, {0, 0, 64, 32}};
  g.setFont(nullptr);
  g.clear(Colors::BLACK);
  g.drawPicture(pt);
  gb.clear(Colors::BLACK);
  gb.setFont(&DejaVuSans16);
  gb.setTextColor(Colors::CYAN);
#if SHAPOGFX2D_TRANSFORM
  gb.setTransform(affine2f::translation(3, 0));
  gb.drawString(5, 20 - gb.textState().ascent, "Ag");
  gb.resetTransform();
#else
  gb.drawString(5, 20 - gb.textState().ascent, "Ag");
#endif
  CHECK(samePixels(s, sb));
  CHECK(countLit(g) > 20);
  CHECK(!g.font());  // the font of the context is unchanged
  g.deinit();
}

#endif  // SHAPOGFX2D_LVGL_FONT

}  // namespace

// The box of the pixels that are not black; false when there are none
bool litBox(const Graphics2D &g, Rect &box) {
  int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
  for (int y = 0; y < g.target().height; y++)
    for (int x = 0; x < g.target().width; x++)
      if (g.getPixel(x, y) != Colors::BLACK) {
        x0 = std::min(x0, x), y0 = std::min(y0, y);
        x1 = std::max(x1, x), y1 = std::max(y1, y);
      }
  if (x1 < 0) return false;
  box = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  return true;
}

// setTextAlign() and the ink box of the metrics, with a GFXfont and an LVGL font
void testAlignAndInk() {
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 96, 64);
  OwnedSurface ref = createSurface(PixelFormat::RGB565_SWAPPED, 96, 64);
  Graphics2D g(s), r(ref);
  CHECK(g.textAlign() == TextAlign::LEFT);
  const size_t bytes = (size_t)s.surface().stride * s.surface().height;
  for (int pass = 0; pass < (SHAPOGFX2D_LVGL_FONT ? 2 : 1); pass++) {
    const Font font = pass == 0 ? Font(&ShapoSansP_s12c09a01w02) : Font(&DejaVuSans16);
    g.setFont(font), r.setFont(font);
    g.setTextColor(Colors::WHITE), r.setTextColor(Colors::WHITE);
    g.setTextAlign(TextAlign::LEFT);
    // The ink box is the box of what is drawn, wherever it is drawn
    for (const char *str : {"Ag", "x", "T.", "a\nTg"}) {
      g.setTextAlign(TextAlign::LEFT);
      const TextMetrics m = g.textMetrics(str);
      CHECK(m.inkWidth > 0 && m.inkHeight > 0);
      g.clear(Colors::BLACK);
      g.drawString(20, 9, str);
      Rect lit;
      CHECK(litBox(g, lit));
      // The glyph boxes of a 1-bit font are tight; those of an antialiased
      // one may hold a row or column that rounds to nothing
      const int slack = pass == 0 ? 0 : 1;
      CHECK(lit.x >= 20 + m.inkX && lit.x <= 20 + m.inkX + slack);
      CHECK(lit.y >= 9 + m.inkY && lit.y <= 9 + m.inkY + slack);
      CHECK(lit.right() <= 20 + m.inkX + m.inkWidth && lit.right() >= 20 + m.inkX + m.inkWidth - slack);
      CHECK(lit.bottom() <= 9 + m.inkY + m.inkHeight && lit.bottom() >= 9 + m.inkY + m.inkHeight - slack);
      // Shorter than the line box of a font with room for accents
      CHECK(m.inkHeight <= m.height);
    }
    const TextMetrics dot = g.charMetrics('.'), cap = g.charMetrics('T');
    CHECK(dot.inkHeight < cap.inkHeight && dot.inkY > cap.inkY);
    CHECK_EQ(dot.inkY + dot.inkHeight, cap.inkY + cap.inkHeight);  // both stand on the baseline
    const TextMetrics none = g.textMetrics(" ");
    CHECK(none.width > 0 && none.inkWidth == 0 && none.inkHeight == 0 && none.inkX == 0 && none.inkY == 0);
    CHECK_EQ(g.textMetrics("").inkWidth, 0);

    // One line: RIGHT ends and CENTER is centered where LEFT would be
    const char *line = "ABC";
    const int w = g.textMetrics(line).width;
    r.clear(Colors::BLACK);
    r.drawString(30, 20, line);
    g.setTextAlign(TextAlign::RIGHT);
    g.clear(Colors::BLACK);
    g.drawString(30 + w, 20, line);
    CHECK(std::memcmp(s.surface().pixels, ref.surface().pixels, bytes) == 0);
    CHECK_EQ(g.cursor().x, 30 + w);  // the end of the text as drawn
    g.setTextAlign(TextAlign::CENTER);
    g.clear(Colors::BLACK);
    g.drawString(30 + w / 2 + (w & 1), 20, line);
    CHECK(std::memcmp(s.surface().pixels, ref.surface().pixels, bytes) == 0);
    // The metrics follow the alignment
    const TextMetrics left = r.textMetrics(line), right = (g.setTextAlign(TextAlign::RIGHT), g.textMetrics(line));
    CHECK_EQ(right.inkX, left.inkX - w);
    CHECK_EQ(right.inkWidth, left.inkWidth);
    CHECK_EQ(right.width, left.width);

    // Several lines: each one is aligned by itself
    const char *text = "A\nABC\nAB";
    const int lineAdvance = g.textMetrics("A").lineAdvance;
    r.clear(Colors::BLACK);
    int y = 4;
    for (const char *l : {"A", "ABC", "AB"}) {
      r.drawString(80 - r.textMetrics(l).width, y, l);
      y += lineAdvance;
    }
    g.setTextAlign(TextAlign::RIGHT);
    g.clear(Colors::BLACK);
    g.drawString(80, 4, text);
    CHECK(std::memcmp(s.surface().pixels, ref.surface().pixels, bytes) == 0);
    const vec2i end = g.cursor();
    CHECK_EQ(end.x, 80);
    CHECK_EQ(end.y, 4 + 2 * lineAdvance);
    Rect lit;
    const TextMetrics mm = g.textMetrics(text);
    CHECK(litBox(g, lit));
    const int slack = pass == 0 ? 0 : 1;
    CHECK(lit.x >= 80 + mm.inkX && lit.x <= 80 + mm.inkX + slack);
    CHECK(lit.y >= 4 + mm.inkY && lit.y <= 4 + mm.inkY + slack);
    CHECK(lit.right() <= 80 + mm.inkX + mm.inkWidth && lit.right() >= 80 + mm.inkX + mm.inkWidth - slack);
    CHECK(lit.bottom() <= 4 + mm.inkY + mm.inkHeight && lit.bottom() >= 4 + mm.inkY + mm.inkHeight - slack);
    // A string outside the clip rectangle leaves the cursor where a drawn one does
    g.setClipRect(0, 60, 96, 4);
    g.drawString(80, 4, text);
    CHECK(g.cursor().x == end.x && g.cursor().y == end.y);
    g.resetClipRect();

    // The device metrics scale the ink with the transform
    g.setTextAlign(TextAlign::LEFT);
    const TextMetrics i1 = g.textMetrics("Ag");
    g.scale(2.0f, 3.0f);
    const TextMetricsF f = g.deviceTextMetrics("Ag");
    CHECK(f.inkX == (float)i1.inkX * 2.0f && f.inkY == (float)i1.inkY * 3.0f);
    CHECK(f.inkWidth == (float)i1.inkWidth * 2.0f && f.inkHeight == (float)i1.inkHeight * 3.0f);
    g.resetTransform();
    // pushState() keeps the alignment
    g.setTextAlign(TextAlign::CENTER);
    static uint8_t arena[4096];
    Graphics2D ga(s);
    CHECK(ga.init(arena, sizeof(arena)));
    ga.setTextAlign(TextAlign::RIGHT);
    CHECK(ga.pushState());
    ga.setTextAlign(TextAlign::LEFT);
    ga.popState();
    CHECK(ga.textAlign() == TextAlign::RIGHT);
  }
}

#if SHAPOGFX2D_LVGL_FONT
// A header of bin/font2cpp: included here and from tools_test.cpp, which must
// see the same object; the glyphs are those of the bundled font of the same
// typeface and size
void testFont2cpp() {
  CHECK(&test_fonts::TestFont16 == font2cppTestFontOfTools());
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 96, 32);
  OwnedSurface ref = createSurface(PixelFormat::RGB565_SWAPPED, 96, 32);
  Graphics2D g(s), r(ref);
  g.setFont(&test_fonts::TestFont16), r.setFont(&DejaVuSans16);
  CHECK(g.font() == &test_fonts::TestFont16);
  // lv_font_conv takes the line box from the glyphs converted, so a subset
  // has a lower one than the whole font: compare on a common baseline
  CHECK(test_fonts::TestFont16.line_height <= DejaVuSans16.line_height);
  const int dy = r.textMetrics("A").ascent - g.textMetrics("A").ascent;
  CHECK(dy >= 0);
  g.setTextColor(Colors::WHITE), r.setTextColor(Colors::WHITE);
  for (const char *str : {"A", "b", "2", "\xC3\xA9", "C a0"}) {
    g.clear(Colors::BLACK), r.clear(Colors::BLACK);
    g.drawString(4, 4 + dy, str), r.drawString(4, 4, str);
    CHECK(countLit(g) > 0);
    CHECK(std::memcmp(s.surface().pixels, ref.surface().pixels,
                      (size_t)s.surface().stride * s.surface().height) == 0);
  }
  CHECK_EQ(g.charMetrics('Z').width, 0);  // not among the characters asked for
  CHECK(g.charMetrics('A').width > 0);
}
#endif

void testLvFont() {
#if SHAPOGFX2D_LVGL_FONT
  testBundled();
  testShapoFont();
  testCompressed();
  testKerning();
  testUtf8();
  testSynthetic();
  testRle();
  testTransformed();
  testStateAndVg();
#else
  // Compiled out: an LVGL font leaves the context without a font, the
  // GFXfont text is unchanged
  OwnedSurface s = createSurface(PixelFormat::RGB565_SWAPPED, 16, 16);
  Graphics2D g(s);
  g.setFont(&Unscii8);
  CHECK(!g.font());
  CHECK_EQ(g.textMetrics("A").width, 0);
  CHECK_EQ(Graphics2D::glyphScratchBytes(&DejaVuSans16), 0);
  g.setFont(&ShapoSansP_s08c07);
  CHECK(g.textMetrics("A").width > 0);
#endif
  testAlignAndInk();
#if SHAPOGFX2D_LVGL_FONT
  testFont2cpp();
#endif
}
