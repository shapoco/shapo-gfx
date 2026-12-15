// The left half of the README cover: grassland3d (example/common/grassland3d/)
// seen from a camera moving in a straight line, written as binary PPM files.
//
//   cover_grass OUT_PREFIX W H FRAMES FPS T0 X,Y,Z,YAW,PITCH VX,VY,VZ
//
// writes OUT_PREFIX000.ppm, OUT_PREFIX001.ppm, ... Frame i is the scene at
// T0 + i / FPS seconds with the camera at (X,Y,Z) + i / FPS * (VX,VY,VZ)
// (meters, meters per second), turned YAW and PITCH degrees (yaw 0 looks
// down -Z, positive turns towards -X; positive pitch looks up). The field of
// view is the demo's director's (55 degrees vertically unless its shot says
// otherwise: a change within the frames is reported).
//
// The demo writes its frame rate in the top right corner: the frame is drawn
// TOP_SKIP rows taller and those rows are not drawn.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "grassland3d.hpp"  // example/common/grassland3d/
#include "shapoco/gfx2d/graphics2d.hpp"

namespace g2 = shapoco::gfx2d;

static constexpr int TOP_SKIP = 24;
static constexpr int W_MAX = 640, H_MAX = 640;

static uint16_t fb[W_MAX * H_MAX];  // RGB565_SWAPPED
alignas(8) static uint8_t pool[grassland3d::Demo::POOL_BYTES];
alignas(8) static uint8_t arena[grassland3d::Demo::ARENA_BYTES];
alignas(8) static uint8_t arena2d[16 * 1024];
static grassland3d::Demo demo;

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
  if (argc != 9) {
    std::fprintf(stderr, "usage: %s OUT_PREFIX W H FRAMES FPS T0 X,Y,Z,YAW,PITCH VX,VY,VZ\n",
                 argv[0]);
    return 2;
  }
  const char *prefix = argv[1];
  const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
  const int frames = std::atoi(argv[4]);
  const float fps = (float)std::atof(argv[5]);
  const float t0 = (float)std::atof(argv[6]);
  float x, y, z, yaw, pitch, vx, vy, vz;
  if (std::sscanf(argv[7], "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) != 5 ||
      std::sscanf(argv[8], "%f,%f,%f", &vx, &vy, &vz) != 3) {
    std::fprintf(stderr, "bad camera: %s %s\n", argv[7], argv[8]);
    return 2;
  }
  const int fullH = h + TOP_SKIP;
  if (w < 160 || h < 120 || w > W_MAX || fullH > H_MAX || frames < 1 || fps <= 0) {
    std::fprintf(stderr, "bad size, frame count or rate\n");
    return 2;
  }
  if (!demo.init(w, fullH, pool, sizeof(pool), arena, sizeof(arena), 1)) {
    std::fprintf(stderr, "init failed\n");
    return 1;
  }
  constexpr float DEG = grassland3d::PI / 180.0f;
  g2::Graphics2D g;
  g.init(arena2d, sizeof(arena2d));
  constexpr int BAND_H = 80;
  // The director starts its first shot at the first update(), fading in
  // from white for 0.7 s: the frames written come WARM_UP seconds later
  constexpr float WARM_UP = 1.0f, WARM_STEP = 0.25f;
  constexpr int WARM_STEPS = (int)(WARM_UP / WARM_STEP);
  float fov0 = 0;
  for (int i = -WARM_STEPS; i < frames; i++) {
    const float s = i >= 0 ? i / fps : i * WARM_STEP;
    const float sm = i >= 0 ? s : 0;  // the camera waits at the start
    demo.holdCamera({x + vx * sm, y + vy * sm, z + vz * sm}, yaw * DEG, pitch * DEG);
    demo.update(t0 + s);
    demo.present();
    for (int by = 0; by < h; by += BAND_H) {
      const int rows = by + BAND_H <= h ? BAND_H : h - by;
      g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)rows, (uint32_t)(w * 2),
                   fb + (size_t)by * w});
      demo.drawBand(0, g, TOP_SKIP + by);
    }
    if (i < 0) continue;
    // The held camera keeps the director's field of view, which a shot may
    // change (a zoom)
    const float fov = demo.camera().fovY;
    if (i == 0) fov0 = fov;
    if (fov != fov0) {
      std::fprintf(stderr, "warning: frame %d: the field of view went from %.2f to %.2f degrees\n",
                   i, (double)(fov0 / DEG), (double)(fov / DEG));
    }
    char name[512];
    std::snprintf(name, sizeof(name), "%s%03d.ppm", prefix, i);
    if (!writePpm(name, w, h)) return 1;
  }
  return 0;
}
