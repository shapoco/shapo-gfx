#ifndef SHAPOGFX_TEST_CHECK_HPP
#define SHAPOGFX_TEST_CHECK_HPP

// Minimal self-checking test support (no external framework).

#include <cstdio>

// Optional features of the 3D renderer (see src/gfx3d/gfx3d.cpp). The build
// system passes the same values to the library and to the tests, so a test can
// skip what the current configuration cannot draw.
#ifndef SHAPOGFX3D_TEXTURE
#define SHAPOGFX3D_TEXTURE 1
#endif
#ifndef SHAPOGFX3D_GOURAUD
#define SHAPOGFX3D_GOURAUD 1
#endif
#ifndef SHAPOGFX3D_BLEND
#define SHAPOGFX3D_BLEND 1
#endif
#ifndef SHAPOGFX3D_LINES
#define SHAPOGFX3D_LINES 1
#endif
#ifndef SHAPOGFX3D_POINTS
#define SHAPOGFX3D_POINTS 1
#endif
#ifndef SHAPOGFX3D_SHADER
#define SHAPOGFX3D_SHADER 0
#endif
#ifndef SHAPOGFX3D_FOG
#define SHAPOGFX3D_FOG 0
#endif
#ifndef SHAPOGFX3D_DEPTH_OUTPUT
#define SHAPOGFX3D_DEPTH_OUTPUT 0
#endif
#ifndef SHAPOGFX3D_DEPTH_MAP
#define SHAPOGFX3D_DEPTH_MAP 0
#endif
#ifndef SHAPOGFX3D_INTERSECT
#define SHAPOGFX3D_INTERSECT 0
#endif
#ifndef SHAPOGFX3D_SKIN
#define SHAPOGFX3D_SKIN 0
#endif
#ifndef SHAPOGFX3D_SKIN_JOINTS
#define SHAPOGFX3D_SKIN_JOINTS 64
#endif
#ifndef SHAPOGFX3D_RIG
#define SHAPOGFX3D_RIG 1
#endif
#ifndef SHAPOGFX3D_FIXED_POINT
#define SHAPOGFX3D_FIXED_POINT 0
#endif

// Optional features of the 2D renderer (see src/gfx2d/internal.hpp)
#ifndef SHAPOGFX2D_TRANSFORM
#define SHAPOGFX2D_TRANSFORM 1
#endif
#ifndef SHAPOGFX2D_BLEND
#define SHAPOGFX2D_BLEND 1
#endif
#ifndef SHAPOGFX2D_COLOR_KEY
#define SHAPOGFX2D_COLOR_KEY 1
#endif
#ifndef SHAPOGFX2D_STACK_DEPTH
#define SHAPOGFX2D_STACK_DEPTH 16
#endif
#ifndef SHAPOGFX2D_RIG
#define SHAPOGFX2D_RIG 1
#endif
#ifndef SHAPOGFX2D_ANTIALIAS
#define SHAPOGFX2D_ANTIALIAS 1
#endif
#ifndef SHAPOGFX2D_LVGL_FONT
#define SHAPOGFX2D_LVGL_FONT 1
#endif
#ifndef SHAPOGFX2D_LVGL_FONT_COMPRESSED
#define SHAPOGFX2D_LVGL_FONT_COMPRESSED 1
#endif
#ifndef SHAPOGFX2D_TEXT_EFFECT
#define SHAPOGFX2D_TEXT_EFFECT 1
#endif
#ifndef SHAPOGFX2D_UNICODE
#define SHAPOGFX2D_UNICODE 1
#endif

extern int g_checkFailures;

#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      g_checkFailures++;                                            \
    }                                                               \
  } while (0)

#define CHECK_EQ(a, b)                                                 \
  do {                                                                 \
    long long va_ = (long long)(a), vb_ = (long long)(b);              \
    if (va_ != vb_) {                                                  \
      std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, \
                  __LINE__, #a, #b, va_, vb_);                         \
      g_checkFailures++;                                               \
    }                                                                  \
  } while (0)

void testPixel();
void testGraphics2D();
void testGfx3D();
void testShader();
void testDepthFeatures();
void testTools();
void testRig();
void testRig3D();
void testVg();
void testFixed();
void testLvFont();
const void *font2cppTestFontOfTools();
void testTextEffect();

#endif
