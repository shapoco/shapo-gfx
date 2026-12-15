// The right half of the README cover: demorig (example/common/demorig/),
// written as binary PPM files.
//
//   cover_rig OUT_PREFIX W H FRAMES FPS T0 ZOOM CX CY
//
// writes OUT_PREFIX000.ppm, OUT_PREFIX001.ppm, ... Frame i is the scene at
// T0 + i / FPS seconds, magnified ZOOM times about the scene point (CX, CY),
// which comes to the center of the frame. The scene is laid out for a
// W x (H + TOP_SKIP) screen and (CX, CY) is in its pixels at zoom 1.
//
// The demo writes its frame rate in the top left corner: the frame is drawn
// TOP_SKIP rows taller and those rows are not drawn.

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "demorig.hpp"  // example/common/demorig/
#include "shapoco/gfx2d/graphics2d.hpp"

namespace g2 = shapoco::gfx2d;

static constexpr int TOP_SKIP = 24;
static constexpr int MAX_PIXELS = 1280 * 720;

static uint16_t fb[MAX_PIXELS];  // RGB565_SWAPPED
static uint8_t arena[16384];
static g2::Graphics2D gfx;
static demorig::Demo demo;

static bool writePpm(const char *path, int w, int h) {
  FILE *fp = std::fopen(path, "wb");
  if (!fp) {
    std::perror(path);
    return false;
  }
  std::fprintf(fp, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) {
    const uint16_t p = g2::bswap16(fb[i]);
    const uint8_t rgb[3] = {(uint8_t)(((p >> 11) & 31) * 255 / 31),
                            (uint8_t)(((p >> 5) & 63) * 255 / 63), (uint8_t)((p & 31) * 255 / 31)};
    std::fwrite(rgb, 1, 3, fp);
  }
  std::fclose(fp);
  return true;
}

int main(int argc, char **argv) {
  if (argc != 10) {
    std::fprintf(stderr, "usage: %s OUT_PREFIX W H FRAMES FPS T0 ZOOM CX CY\n", argv[0]);
    return 2;
  }
  const char *prefix = argv[1];
  const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
  const int frames = std::atoi(argv[4]);
  const float fps = (float)std::atof(argv[5]);
  const float t0 = (float)std::atof(argv[6]);
  const float zoom = (float)std::atof(argv[7]);
  const float cx = (float)std::atof(argv[8]), cy = (float)std::atof(argv[9]);
  if (w < 64 || h < 64 || (long)w * (h + TOP_SKIP) > MAX_PIXELS || frames < 1 || fps <= 0) {
    std::fprintf(stderr, "bad size, frame count or rate\n");
    return 2;
  }
  // The frame's center is TOP_SKIP / 2 rows below the full screen's, which
  // the view puts at its center point
  const int fullH = h + TOP_SKIP;
  demo.init(w, fullH, false);
  gfx.init(arena, sizeof(arena));
  gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)h, (uint32_t)(w * 2), fb});
  for (int i = 0; i < frames; i++) {
    demo.update(t0 + i / fps);
    // After update(), which eases the zoom towards a power of two
    demo.setView(zoom, cx, cy - TOP_SKIP / 2.0f / zoom);
    demo.draw(gfx, TOP_SKIP);
    char name[512];
    std::snprintf(name, sizeof(name), "%s%03d.ppm", prefix, i);
    if (!writePpm(name, w, h)) return 1;
  }
  return 0;
}
