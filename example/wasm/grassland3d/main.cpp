// grassland3d: a grassland scene shown by a wandering camera (see
// example/common/grassland3d/grassland3d.hpp).
//
// Built with Emscripten it exports a small C API used by
// docs/example/viewer.js. Built natively it renders frames to PPM files for
// quick checks without a browser.

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "grassland3d.hpp"  // example/common/grassland3d/
#include "shapoco/gfx2d/graphics2d.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define GL3D_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define GL3D_EXPORT
#endif

namespace g2 = shapoco::gfx2d;

static constexpr int SCREEN_W_MAX = 640, SCREEN_H_MAX = 640;
static int screenW = 480, screenH = 320;

static uint16_t fb[SCREEN_W_MAX * SCREEN_H_MAX];  // RGB565_SWAPPED
alignas(8) static uint8_t pool[grassland3d::Demo::POOL_BYTES];
alignas(8) static uint8_t arena[grassland3d::Demo::ARENA_BYTES];
alignas(8) static uint8_t arena2d[16 * 1024];
static grassland3d::Demo demo;
static bool ready = false;

extern "C" {

GL3D_EXPORT uint16_t *grassland3d_get_fb() { return fb; }
GL3D_EXPORT int grassland3d_get_width() { return screenW; }
GL3D_EXPORT int grassland3d_get_height() { return screenH; }

// ?screen=WxH: before init; 0 when the size is not supported
GL3D_EXPORT int grassland3d_set_screen(int w, int h) {
  if (w < 160 || h < 120 || w > SCREEN_W_MAX || h > SCREEN_H_MAX) return 0;
  screenW = w;
  screenH = h;
  return 1;
}

GL3D_EXPORT void grassland3d_init() {
#ifndef __EMSCRIPTEN__
  // GRASSLAND3D_TWO_ARENAS=1: the two-scene form of the demo (a device
  // building a frame while the previous one is drawn), for checking that it
  // draws the same picture
  if (const char *two = std::getenv("GRASSLAND3D_TWO_ARENAS"); two && two[0] == '1') {
    alignas(8) static uint8_t arena2[grassland3d::Demo::ARENA_BYTES];
    ready = demo.init(screenW, screenH, pool, sizeof(pool), arena, sizeof(arena), 1, arena2,
                      sizeof(arena2));
    return;
  }
#endif
  ready = demo.init(screenW, screenH, pool, sizeof(pool), arena, sizeof(arena), 1);
}

GL3D_EXPORT void grassland3d_pointer_down(int x, int y) { demo.pointerDown(x, y); }
GL3D_EXPORT void grassland3d_pointer_move(int x, int y) { demo.pointerMove(x, y); }
GL3D_EXPORT void grassland3d_pointer_up() { demo.pointerUp(); }

GL3D_EXPORT void grassland3d_frame(float t) {
  if (!ready) return;
  demo.update(t);
  demo.present();
  // Render in bands, as a device with a small transfer buffer would do
  constexpr int BAND_H = 80;
  g2::Graphics2D g;
  g.init(arena2d, sizeof(arena2d));
  for (int y = 0; y < screenH; y += BAND_H) {
    const int rows = y + BAND_H <= screenH ? BAND_H : screenH - y;
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)screenW, (int16_t)rows,
                 (uint32_t)(screenW * 2), fb + (size_t)y * screenW});
    demo.drawBand(0, g, y);
  }
}

}  // extern "C"

// ---------------------------------------------------------------------------
// Native entry point: frames as binary PPM files
//   grassland3d [out.ppm] [t] [WxH] [frames] [dt]
// `frames` > 1 writes out-000.ppm, out-001.ppm, ... stepping by dt, and
// prints the time the frames took.

#ifndef __EMSCRIPTEN__
#include <chrono>
#include <cstdio>
#include <cstdlib>

static uint32_t clockUs() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}


static void writePpm16(const char *path, const uint16_t *px, int w, int h) {
  FILE *fp = std::fopen(path, "wb");
  if (!fp) {
    std::perror(path);
    return;
  }
  std::fprintf(fp, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) {
    uint16_t p = g2::bswap16(px[i]);
    uint8_t rgb[3] = {(uint8_t)(((p >> 11) & 31) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63),
                      (uint8_t)((p & 31) * 255 / 31)};
    std::fwrite(rgb, 1, 3, fp);
  }
  std::fclose(fp);
}

static void writePpm(const char *path) { writePpm16(path, fb, screenW, screenH); }

// The cubes' environment map (envmap.hpp) as <dir>/envmap.ppm, and the
// trees' pictures (ARGB4444, over magenta) as <dir>/tree<kind>.ppm
static void writeEnvMaps(const char *dir) {
  char name[512];
  std::snprintf(name, sizeof(name), "%s/envmap.ppm", dir);
  writePpm16(name, demo.envMap().texels(), grassland3d::EnvMap::N, grassland3d::EnvMap::N);
  const int n = grassland3d::Flora::treeTextureSize();
  static uint16_t rgb[256 * 256];
  for (int k = 0; k < grassland3d::Flora::TREE_KINDS && n * n <= 256 * 256; k++) {
    const uint16_t *px = demo.flora().treeImpostor(k);
    for (int i = 0; i < n * n; i++) {
      const uint16_t p = px[i];
      const int a = p >> 12, r = (p >> 8) & 15, g = (p >> 4) & 15, b = p & 15;
      const int rr = (r * 17 * a + 255 * (15 - a)) / 15, gg = (g * 17 * a) / 15,
                bb = (b * 17 * a + 255 * (15 - a)) / 15;
      rgb[i] = g2::bswap16((uint16_t)(((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3)));
    }
    std::snprintf(name, sizeof(name), "%s/tree%d.ppm", dir, k);
    writePpm16(name, rgb, n, n);
  }
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "grassland3d.ppm";
  float t = argc > 2 ? (float)std::atof(argv[2]) : 1.0f;
  if (argc > 3) {
    int w = 0, h = 0;
    if (std::sscanf(argv[3], "%dx%d", &w, &h) == 2 && !grassland3d_set_screen(w, h)) {
      std::fprintf(stderr, "unsupported screen size %s\n", argv[3]);
      return 1;
    }
  }
  const int frames = argc > 4 ? std::atoi(argv[4]) : 1;
  const float dt = argc > 5 ? (float)std::atof(argv[5]) : 1.0f / 30.0f;
  const char *envDir = argc > 6 ? argv[6] : nullptr;  // where to write the environment maps

  const auto t0 = std::chrono::steady_clock::now();
  grassland3d_init();
  // GRASSLAND3D_SUBJECT=n (0 cubes, 1 tree, 2 rock, 3 flowers, 4 butterflies, 5
  // landscape, 6 lake): every shot of that subject
  if (const char *subj = std::getenv("GRASSLAND3D_SUBJECT")) demo.forceSubject(std::atoi(subj));
  // GRASSLAND3D_TREE3D=d: trees nearer than d times their scale are geometry
  if (const char *d = std::getenv("GRASSLAND3D_TREE3D")) demo.setTree3dDistance((float)std::atof(d));
  // GRASSLAND3D_CAMERA=x,y,z,yaw,pitch (meters, degrees): the camera held there
  if (const char *cam = std::getenv("GRASSLAND3D_CAMERA")) {
    float x, y, z, yaw, pitch;
    if (std::sscanf(cam, "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) == 5) {
      demo.holdCamera({x, y, z}, yaw * grassland3d::PI / 180.0f, pitch * grassland3d::PI / 180.0f);
    }
  }
  const auto t1 = std::chrono::steady_clock::now();
  if (!ready) {
    std::fprintf(stderr, "init failed\n");
    return 1;
  }
  demo.setClock(clockUs);
  {
    // The lakes: the water level and the share of the camera's range under it
    int under = 0, total = 0;
    for (float z = -grassland3d::WORLD_HALF; z <= grassland3d::WORLD_HALF; z += 4.0f) {
      for (float x = -grassland3d::WORLD_HALF; x <= grassland3d::WORLD_HALF; x += 4.0f) {
        total++;
        if (grassland3d::World::heightAt(x, z) < grassland3d::World::waterLevel()) under++;
      }
    }
    std::printf("water level %.2f m, %.1f%% of the fields under it\n",
                (double)grassland3d::World::waterLevel(), 100.0 * under / total);
  }
  std::printf("init %.1f ms, pool %zu / %zu bytes\n",
              std::chrono::duration<double, std::milli>(t1 - t0).count(), demo.poolUsed(),
              sizeof(pool));
  // A first frame a second earlier so that the frame rate and the shot are settled
  const auto t2 = std::chrono::steady_clock::now();
  for (int i = 0; i < frames; i++) {
    // Settle the shot (and the frame rate) a second earlier, past the fade-in
    if (i == 0 || dt > 1.0f) grassland3d_frame(t + i * dt - 1.0f);
    grassland3d_frame(t + i * dt);
    if (demo.reflectedSunCount() > 0) {
      std::printf("frame %d (t %.1f): the sun reflected in %d face(s)\n", i, (double)(t + i * dt),
                  demo.reflectedSunCount());
    }
    char name[256];
    if (frames > 1) {
      std::snprintf(name, sizeof(name), "%.*s-%03d.ppm", (int)(std::strlen(path) - 4), path, i);
    } else {
      std::snprintf(name, sizeof(name), "%s", path);
    }
    writePpm(name);
  }
  const auto t3 = std::chrono::steady_clock::now();
  if (envDir) writeEnvMaps(envDir);
  const double ms = std::chrono::duration<double, std::milli>(t3 - t2).count() / frames;
  const shapoco::gfx3d::Stats st = demo.renderer().getStats();
  std::printf("update us:");
  for (int i = 0; i < grassland3d::Demo::STAGE_COUNT; i++) {
    std::printf(" %s %u", grassland3d::Demo::stageName(i), (unsigned)demo.stageUs()[i]);
  }
  std::printf("\n");
  std::printf("%dx%d, %.2f ms per frame (with the PPM), %d tufts\n", screenW, screenH, ms,
              demo.tuftCount());
  std::printf("triangles: %d in %zu / %zu bytes (dropped %d), layers %d\n", st.triCount,
              st.triBytes, st.triBytesTotal, st.triDropped, st.layerCount);
  std::printf("spans: peak %d / %d (dropped %d); arena used %zu\n", st.spanPeak,
              st.spanCapacity, st.spanDropped, st.arenaUsed);
  return 0;
}

#endif
