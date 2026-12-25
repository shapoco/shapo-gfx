// Pixel format helpers: conversions, cursors and blending

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "check.hpp"
#include "shapoco/gfx2d/gfx2d.hpp"

using namespace shapoco::gfx2d;

static int absDiff(int a, int b) { return a > b ? a - b : b - a; }

// Color -> native -> Color must stay within the quantization step of the format
static void testRoundTrips() {
  const Color samples[] = {0xFF000000, 0xFFFFFFFF, 0xFF102030,
                           0xFF80FF40, 0xFFF0E0D0, 0x80123456};
  for (Color c : samples) {
    Color r565 = rgb565ToColor(colorToRgb565(c));
    CHECK(absDiff(colorR(r565), colorR(c)) <= 8);
    CHECK(absDiff(colorG(r565), colorG(c)) <= 4);
    CHECK(absDiff(colorB(r565), colorB(c)) <= 8);
    CHECK_EQ(colorA(r565), 255);

    Color r444 = rgb444ToColor(colorToRgb444(c));
    CHECK(absDiff(colorR(r444), colorR(c)) <= 16);
    CHECK(absDiff(colorB(r444), colorB(c)) <= 16);

    Color r4444 = argb4444ToColor(colorToArgb4444(c));
    CHECK(absDiff(colorA(r4444), colorA(c)) <= 16);
    CHECK(absDiff(colorG(r4444), colorG(c)) <= 16);
  }
  // Extremes are exact
  CHECK_EQ(colorToRgb565(Colors::WHITE), 0xFFFF);
  CHECK_EQ(colorToRgb444(Colors::WHITE), 0x0FFF);
  CHECK_EQ(colorToArgb4444(Colors::WHITE), 0xFFFF);
  CHECK_EQ(colorToArgb4444(Colors::TRANSPARENT), 0x0000);
  CHECK_EQ(rgb565ToColor(0xFFFF), Colors::WHITE);
  CHECK_EQ(rgb444ToColor(0x0FFF), Colors::WHITE);
  CHECK_EQ(colorToGray1(Colors::WHITE), 1u);
  CHECK_EQ(colorToGray1(Colors::BLACK), 0u);
  CHECK_EQ(rgb444ToRgb565(0x0FFF), 0xFFFF);
  CHECK_EQ(rgb565ToRgb444(0xFFFF), 0x0FFF);
  CHECK_EQ(bswap16(0x1234), 0x3412);
  CHECK_EQ(packRgb565(1.0f, 1.0f, 1.0f), 0xFFFF);
  CHECK_EQ(packRgb565Swapped(1.0f, 0.0f, 0.0f), bswap16(0xF800));
}

// Writing a row through a cursor and reading it back reproduces the values, for
// every start position; fill() and write() agree.
template <PixelFormat F>
static void testCursor(int width) {
  using T = FormatTraits<F>;
  uint8_t a[128], b[128];
  std::memset(a, 0xA5, sizeof(a));
  std::memset(b, 0xA5, sizeof(b));
  const uint32_t maxVal = (F == PixelFormat::GRAY1)
                              ? 1u
                              : ((F == PixelFormat::RGB444) ? 0xFFFu : 0xFFFFu);
  for (int start = 0; start < 5; start++) {
    std::memset(a, 0xA5, sizeof(a));
    std::memset(b, 0xA5, sizeof(b));
    typename T::Cursor w;
    w.init(a, start);
    for (int i = 0; i < width; i++) {
      w.write((uint32_t)(i * 2654435761u) & maxVal);
      w.next();
    }
    typename T::Cursor r;
    r.init(a, start);
    for (int i = 0; i < width; i++) {
      CHECK_EQ(r.read(), (uint32_t)(i * 2654435761u) & maxVal);
      r.next();
    }
    // fill vs per-pixel write
    uint32_t v = 0x5A5Au & maxVal;
    typename T::Cursor f;
    f.init(a, start);
    f.fill(width, v);
    typename T::Cursor g;
    g.init(b, start);
    for (int i = 0; i < width; i++) {
      g.write(v);
      g.next();
    }
    CHECK(std::memcmp(a, b, sizeof(a)) == 0);
    // Pixels outside [start, start + width) are untouched
    uint8_t pristine[128];
    std::memset(pristine, 0xA5, sizeof(pristine));
    typename T::Cursor before, ref;
    before.init(a, 0);
    ref.init(pristine, 0);
    for (int i = 0; i < start; i++) {
      CHECK_EQ(before.read(), ref.read());
      before.next();
      ref.next();
    }
    // skip(n) lands where n next() calls do
    for (int n = 0; n < 9; n++) {
      uint8_t c1[128], c2[128];
      std::memcpy(c1, a, sizeof(c1));
      std::memcpy(c2, a, sizeof(c2));
      typename T::Cursor s, t;
      s.init(c1, start);
      t.init(c2, start);
      s.skip(n);
      for (int i = 0; i < n; i++) t.next();
      for (int i = 0; i < 3; i++) {
        CHECK_EQ(s.read(), t.read());
        s.write(maxVal ^ s.read());
        t.write(maxVal ^ t.read());
        s.next();
        t.next();
      }
      CHECK(std::memcmp(c1, c2, sizeof(c1)) == 0);
    }
  }
}

static void testBlend() {
  // alpha 0 keeps dst, alpha 64 gives src
  CHECK_EQ(blendAlphaRgb565(0x1234, 0xABCD, 0), 0x1234);
  CHECK_EQ(blendAlphaRgb565(0x1234, 0xABCD, 64), 0xABCD);
  CHECK_EQ(blendAlphaRgb444(0x123, 0xABC, 0), 0x123);
  CHECK_EQ(blendAlphaRgb444(0x123, 0xABC, 64), 0xABC);
  // Halfway, a channel both lack stays 0 (the fields must not carry into
  // each other), and the others are halved
  for (uint32_t a = 1; a < 64; a++) {
    CHECK_EQ(blendAlphaRgb444(0xF00, 0x000, a) & 0x0FF, 0);
    CHECK_EQ(blendAlphaRgb444(0x000, 0x00F, a) & 0xFF0, 0);
    CHECK_EQ(blendAlphaRgb565(0xF800, 0x0000, a) & 0x07FF, 0);
    CHECK_EQ(blendAlphaRgb565(0x0000, 0x001F, a) & 0xFFE0, 0);
  }
  CHECK_EQ(blendAlphaRgb444(0xF00, 0x000, 32), 0x700);
  CHECK_EQ(blendAlphaRgb444(0x0F0, 0x000, 32), 0x070);
  CHECK_EQ(blendAlphaRgb444(0x00F, 0x000, 32), 0x007);
  // A wider weight is rounded to 6 bits: 1024 is opaque, 512 is half
  CHECK_EQ(blendAlphaRgb565<10>(0x1234, 0xABCD, 1024), 0xABCD);
  CHECK_EQ(blendAlphaRgb565<10>(0x0000, 0xFFFF, 512),
           blendAlphaRgb565(0x0000, 0xFFFF, 32));
  CHECK_EQ(blendAlphaRgb444<10>(0xF00, 0x000, 1024), 0x000);
  CHECK_EQ(blendAlphaArgb4444(0x0000, 0x0FFF, 64),
           0xFFFF);  // opaque over transparent
  CHECK_EQ(blendAlphaArgb4444(0xF123, 0x0ABC, 0), 0xF123);
  // 50 % of white over black is mid gray in every channel
  uint16_t half = blendAlphaRgb565(0x0000, 0xFFFF, 32);
  CHECK_EQ(half >> 11, 15);
  CHECK_EQ((half >> 5) & 63, 31);
  CHECK_EQ(half & 31, 15);
  // Saturating add
  CHECK_EQ(addSaturateRgb565(0xF800, 1, 0, 0), 0xF800);
  CHECK_EQ(addSaturateRgb565(0x0000, 1, 2, 3), makeRgb565(1, 2, 3));
  CHECK_EQ(addSaturateRgb444(0xF00, 1, 15, 15), 0xFFF);
  // Byte-order independent helpers
  CHECK_EQ(minStride(PixelFormat::GRAY1, 13), 2u);
  CHECK_EQ(minStride(PixelFormat::RGB444, 3), 5u);
  CHECK_EQ(minStride(PixelFormat::RGB565_SWAPPED, 7), 14u);
  CHECK_EQ(makeColorHsv(0, 255, 255), Colors::RED);
  CHECK_EQ(makeColorHsv(120, 255, 255), Colors::GREEN);
  CHECK_EQ(makeColorHsv(240, 255, 255), Colors::BLUE);
  CHECK_EQ(makeColor(300, -5, 128), 0xFFFF0080u);
}

// The rows of one color, blended or added two pixels at a time, against the
// pixel functions; the pixels beside the row stay as they are
template <bool SWAP>
static void testColorRows() {
  uint32_t seed = 1;
  auto rnd = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
  alignas(4) uint16_t a[64], b[64], before[64];
  int wrong = 0;
  for (int k = 0; k < 40000; k++) {
    // (extreme fields as well: carries and saturation)
    const uint16_t src = (k & 3) ? (uint16_t)rnd() : ((k & 4) ? 0xFFFF : 0x0000);
    for (int i = 0; i < 64; i++) {
      const uint32_t v = rnd();
      before[i] = (v & 0x70000) ? (uint16_t)v : ((v & 0x80000) ? 0xFFFF : 0x0000);
    }
    const int x = (int)(rnd() % 4), n = (int)(rnd() % 60);
    const uint32_t a64 = rnd() % 65;
    std::memcpy(a, before, sizeof(a));
    std::memcpy(b, before, sizeof(b));
    blendRowRgb565<SWAP>(a + x, n, src, a64);
    addRowRgb565<SWAP>(b + x, n, src);
    for (int i = 0; i < 64; i++) {
      const uint16_t d = SWAP ? bswap16(before[i]) : before[i];
      const bool in = i >= x && i < x + n;
      const uint16_t va = in ? blendAlphaRgb565(d, src, a64) : d;
      const uint16_t vb = in ? addSaturateRgb565(d, src) : d;
      wrong += a[i] != (SWAP ? bswap16(va) : va);
      wrong += b[i] != (SWAP ? bswap16(vb) : vb);
    }
  }
  CHECK_EQ(wrong, 0);
}

// The version macros, the constants and the string must agree with each other,
// and library.json (PlatformIO) must carry the same number as version.hpp.
static_assert(shapoco::gfx::VERSION_MAJOR == SHAPOGFX_VERSION_MAJOR);
static_assert(shapoco::gfx::VERSION_MINOR == SHAPOGFX_VERSION_MINOR);
static_assert(shapoco::gfx::VERSION_PATCH == SHAPOGFX_VERSION_PATCH);
static_assert(SHAPOGFX_VERSION ==
              SHAPOGFX_MAKE_VERSION(SHAPOGFX_VERSION_MAJOR, SHAPOGFX_VERSION_MINOR,
                                    SHAPOGFX_VERSION_PATCH));
static_assert(SHAPOGFX_VERSION >= SHAPOGFX_MAKE_VERSION(1, 0, 0));

static void testVersion() {
  char expected[32];
  std::snprintf(expected, sizeof(expected), "%d.%d.%d", SHAPOGFX_VERSION_MAJOR,
                SHAPOGFX_VERSION_MINOR, SHAPOGFX_VERSION_PATCH);
  CHECK(std::strcmp(shapoco::gfx::VERSION_STRING, expected) == 0);
  CHECK_EQ(shapoco::gfx::VERSION, SHAPOGFX_VERSION);

#ifdef SHAPOGFX_TEST_SOURCE_DIR
  std::FILE* f = std::fopen(SHAPOGFX_TEST_SOURCE_DIR "/library.json", "rb");
  CHECK(f != nullptr);
  if (f) {
    char buf[4096];
    size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    buf[n] = 0;
    char key[64];
    std::snprintf(key, sizeof(key), "\"version\": \"%s\"", expected);
    CHECK(std::strstr(buf, key) != nullptr);
  }
#endif
}

void testPixel() {
  testVersion();
  testRoundTrips();
#if SHAPOGFX_FORMAT_GRAY1
  testCursor<PixelFormat::GRAY1>(37);
#endif
#if SHAPOGFX_FORMAT_RGB444
  testCursor<PixelFormat::RGB444>(37);
#endif
#if SHAPOGFX_FORMAT_ARGB4444
  testCursor<PixelFormat::ARGB4444>(37);
#endif
#if SHAPOGFX_FORMAT_RGB565_SWAPPED
  testCursor<PixelFormat::RGB565_SWAPPED>(37);
#endif
#if SHAPOGFX_FORMAT_RGB565
  testCursor<PixelFormat::RGB565>(37);
#endif
  testBlend();
  testColorRows<false>();
  testColorRows<true>();
}
