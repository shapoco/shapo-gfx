// demo3d: sample program for the ShapoGFX 3D renderer. The demo itself is
// example/common/demo3d/.
//
// Built with Emscripten it exports a small C API used by
// docs/example/viewer.js. Built natively it renders frames to PPM files.

#include <cstdint>

#include "demo3d.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define DEMO3D_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define DEMO3D_EXPORT
#endif

namespace g2 = shapoco::gfx2d;

static constexpr int DEFAULT_W = 480;
static constexpr int DEFAULT_H = 320;
static constexpr int MIN_W = 160, MIN_H = 120;
static constexpr int MAX_W = 960, MAX_H = 720;

static uint16_t fb[MAX_W * MAX_H];  // RGB565_SWAPPED
static int screenW = DEFAULT_W;
static int screenH = DEFAULT_H;
static uint8_t arena[demo3d::Demo::ARENA_BYTES];
static g2::Graphics2D gfx;
static demo3d::Demo demo;

static void setTarget(int y, int h) {
  gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)screenW, (int16_t)h, (uint32_t)(screenW * 2),
                 fb + y * screenW});
}

// ---------------------------------------------------------------------------
// Exported API

extern "C" {

DEMO3D_EXPORT uint16_t *demo3d_get_fb() { return fb; }
DEMO3D_EXPORT int demo3d_get_width() { return screenW; }
DEMO3D_EXPORT int demo3d_get_height() { return screenH; }

// Choose the screen size (viewer.js takes it from ?screen=WxH), before
// demo3d_init(). Returns 0 when it is rejected; the demo is made for
// landscape screens.
DEMO3D_EXPORT int demo3d_set_screen(int w, int h) {
  if (w < MIN_W || h < MIN_H || w > MAX_W || h > MAX_H || w < h) return 0;
  screenW = w;
  screenH = h;
  return 1;
}

DEMO3D_EXPORT void demo3d_init() { demo.init(screenW, screenH, arena, sizeof(arena)); }

// t: elapsed seconds
DEMO3D_EXPORT void demo3d_frame(float t) {
  demo.update(t);
  setTarget(0, screenH);
  demo.draw(gfx, 0);
}

// Pointer (mouse or touch) in frame buffer pixels
DEMO3D_EXPORT void demo3d_pointer_down(int x, int y) { demo.pointerDown(x, y); }
DEMO3D_EXPORT void demo3d_pointer_move(int x, int y) { demo.pointerMove(x, y); }
DEMO3D_EXPORT void demo3d_pointer_up() { demo.pointerUp(); }

}  // extern "C"

// ---------------------------------------------------------------------------
// Native entry point: render a frame and write it as a binary PPM
//
//   demo3d [out.ppm] [seconds] [WxH] [bands] [scene] [take]
//
// seconds: into the showing of the scene; bands: the frame is drawn in so
// many, as on a device; scene, take: which scene and which of its camera
// moves (without them the demo runs as on a device, from its start, and the
// frame may be caught in a fade).

#ifndef __EMSCRIPTEN__

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "demo3d.ppm";
  const float seconds = argc > 2 ? (float)std::atof(argv[2]) : 5.0f;
  int w = 0, h = 0;
  if (argc > 3 && (std::sscanf(argv[3], "%dx%d", &w, &h) != 2 || !demo3d_set_screen(w, h))) {
    std::fprintf(stderr, "bad screen size: %s\n", argv[3]);
    return 1;
  }
  const int bands = argc > 4 ? std::max(1, std::atoi(argv[4])) : 1;
  if (!demo.init(screenW, screenH, arena, sizeof(arena))) {
    std::fprintf(stderr, "the arena is too small\n");
    return 1;
  }
  if (argc > 5) demo.show(std::atoi(argv[5]), argc > 6 ? std::atoi(argv[6]) : 0, true);

  // The showing starts at 0; a second of frames before the one that is kept,
  // for the display
  demo.update(0.0f);
  constexpr int WARM_UP = 30;
  double drawMs = 0;
  for (int i = WARM_UP; i >= 0; i--) {
    demo.update(std::max(0.0f, seconds - (float)i / 30.0f));
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < bands; b++) {
      const int y0 = screenH * b / bands, y1 = screenH * (b + 1) / bands;
      setTarget(y0, y1 - y0);
      demo.draw(gfx, y0);
    }
    drawMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }

  FILE *fp = std::fopen(path, "wb");
  if (!fp) {
    std::perror(path);
    return 1;
  }
  std::fprintf(fp, "P6\n%d %d\n255\n", screenW, screenH);
  for (int i = 0; i < screenW * screenH; i++) {
    const uint16_t p = g2::bswap16(fb[i]);  // RGB565_SWAPPED -> native
    const uint8_t rgb[3] = {(uint8_t)(((p >> 11) & 31) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63),
                            (uint8_t)((p & 31) * 255 / 31)};
    std::fwrite(rgb, 1, 3, fp);
  }
  std::fclose(fp);
  demo.update(seconds);  // (the statistics of a frame are complete when the next one begins)
  const auto &st = demo.stats();
  std::printf("%s: \"%s\", %.2f ms per frame; arena %zu / %zu, triangles %d in %zu / %zu bytes, spans %d / %d, "
              "layers %d; dropped: triangles %d, spans %d, shaders %d\n",
              path, demo.sceneName(), drawMs / (WARM_UP + 1), st.arenaUsed, st.arenaSize, st.triCount, st.triBytes,
              st.triBytesTotal, st.spanPeak, st.spanCapacity, st.layerCount, st.triDropped, st.spanDropped,
              st.shadersDropped);
  return 0;
}

#endif
