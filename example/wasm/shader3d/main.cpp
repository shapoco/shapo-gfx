// shader3d: sample program for the custom shaders of the ShapoGFX 3D
// renderer (shader.hpp). The demo itself is example/common/shader3d/.
//
// Built with Emscripten it exports a small C API used by
// docs/example/viewer.js. Built natively it renders frames to PPM files.

#include <cstdint>

#include "shader3d.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define SHADER3D_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define SHADER3D_EXPORT
#endif

namespace g2 = shapoco::gfx2d;

static constexpr int DEFAULT_W = 360;
static constexpr int DEFAULT_H = 480;
static constexpr int MIN_W = 180, MIN_H = 240;
static constexpr int MAX_W = 720, MAX_H = 960;

static uint16_t fb[MAX_W * MAX_H];  // RGB565_SWAPPED
static int screenW = DEFAULT_W;
static int screenH = DEFAULT_H;
static uint8_t pool[640 * 1024];
static uint8_t arena2d[16384];  // of gfx: the antialiased rings
static g2::Graphics2D gfx;
static shader3d::Demo demo;

static void setTarget(int y, int h) {
  gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)screenW, (int16_t)h, (uint32_t)(screenW * 2),
                 fb + y * screenW});
}

// ---------------------------------------------------------------------------
// Exported API

extern "C" {

SHADER3D_EXPORT uint16_t *shader3d_get_fb() { return fb; }
SHADER3D_EXPORT int shader3d_get_width() { return screenW; }
SHADER3D_EXPORT int shader3d_get_height() { return screenH; }

// Choose the screen size (viewer.js takes it from ?screen=WxH), before
// shader3d_init(). Returns 0 when it is rejected; the demo is laid out for
// upright screens.
SHADER3D_EXPORT int shader3d_set_screen(int w, int h) {
  if (w < MIN_W || h < MIN_H || w > MAX_W || h > MAX_H || h * 4 < w * 5) return 0;
  screenW = w;
  screenH = h;
  return 1;
}

SHADER3D_EXPORT void shader3d_init() {
  gfx.init(arena2d, sizeof(arena2d));
  demo.addMemory(pool, sizeof(pool));
  demo.init(screenW, screenH);
}

// t: elapsed seconds
SHADER3D_EXPORT void shader3d_frame(float t) {
  demo.update(t);
  setTarget(0, screenH);
  demo.draw(gfx, 0);
}

// Pointer (mouse or touch) in frame buffer pixels
SHADER3D_EXPORT void shader3d_pointer_down(int x, int y) { demo.pointerDown(x, y); }
SHADER3D_EXPORT void shader3d_pointer_move(int x, int y) { demo.pointerMove(x, y); }
SHADER3D_EXPORT void shader3d_pointer_up() { demo.pointerUp(); }

}  // extern "C"

// ---------------------------------------------------------------------------
// Native entry point: render one frame and write it as a binary PPM
//
//   shader3d [out.ppm] [model] [shader] [seconds] [WxH] [bands] [x,y,z]
//
// model: 0 cube, 1 sphere, 2 torus; shader: 0 to 9 as on the buttons;
// seconds: the model turns and the shaders move for so long; bands: the
// frame is drawn in so many, as on a device; x,y,z: towards the light.

#ifndef __EMSCRIPTEN__

#include <chrono>
#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "shader3d.ppm";
  const int model = argc > 2 ? std::atoi(argv[2]) : 1, shader = argc > 3 ? std::atoi(argv[3]) : 1;
  const float seconds = argc > 4 ? (float)std::atof(argv[4]) : 1.0f;
  if (model < 0 || model >= shader3d::MODEL_COUNT || shader < 0 || shader >= shader3d::SHADER_COUNT) {
    std::fprintf(stderr, "no such model or shader\n");
    return 1;
  }
  int w = 0, h = 0;
  if (argc > 5 && (std::sscanf(argv[5], "%dx%d", &w, &h) != 2 || !shader3d_set_screen(w, h))) {
    std::fprintf(stderr, "bad screen size: %s\n", argv[5]);
    return 1;
  }
  const int bands = argc > 6 ? std::max(1, std::atoi(argv[6])) : 1;
  gfx.init(arena2d, sizeof(arena2d));
  demo.addMemory(pool, sizeof(pool));
  if (!demo.init(screenW, screenH)) {
    std::fprintf(stderr, "the pool is too small\n");
    return 1;
  }
  demo.select((shader3d::ModelId)model);
  demo.select((shader3d::ShaderId)shader);
  shader3d::vec3f light;
  if (argc > 7 && std::sscanf(argv[7], "%f,%f,%f", &light.x, &light.y, &light.z) == 3) demo.setLight(light);

  const int frames = std::max(1, (int)(seconds * 30));
  double drawMs = 0;
  for (int i = 0; i <= frames; i++) {
    demo.update(i / 30.0f);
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
  const auto st = demo.stats();
  std::printf("%s: %.2f ms per frame, pool %zu bytes, arena %zu / %zu, spans %d / %d, dropped %d + %d\n", path,
              drawMs / (frames + 1), sizeof(pool) - demo.poolLeft(), st.arenaUsed, st.arenaSize, st.spanPeak,
              st.spanCapacity, st.triDropped, st.spanDropped);
  return 0;
}

#endif
