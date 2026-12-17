// demo3d on the Waveshare RP2350-Touch-LCD-2: the scenes of
// example/common/demo3d/ on the 320x240 landscape screen, drawn in strips by
// both cores (one render context each), 4 rows at a time. A touch goes on to
// the next scene.

#include <cstdint>
#include <cstdio>

#include "demo3d.hpp"
#include "pico/stdlib.h"
#include "runner.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"

namespace g2 = shapoco::gfx2d;

namespace {

alignas(8) uint8_t g_arena[demo3d::Demo::ARENA_BYTES];

class Demo3dApp : public rp2common::App {
 public:
  void init(int width, int height) override {
    width_ = width;
    if (!demo_.init(width, height, g_arena, sizeof(g_arena), 2)) {
      for (;;) {
        std::printf("demo3d: init failed (memory)\n");
        sleep_ms(1000);
      }
    }
  }

  void pointerDown(int x, int y) override { demo_.pointerDown(x, y); }
  void pointerMove(int x, int y) override { demo_.pointerMove(x, y); }
  void pointerUp() override { demo_.pointerUp(); }

  void update(float t) override { demo_.update(t); }

  void drawRows(int core, uint16_t *pixels, int y, int rows) override {
    if (rows <= 0) return;
    g2::Graphics2D &g = gfx_[core];
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)width_, (int16_t)rows, (uint32_t)(width_ * 2), pixels});
    demo_.draw(g, y, core);
  }

 private:
  int width_ = 0;
  demo3d::Demo demo_;
  g2::Graphics2D gfx_[2];
};

Demo3dApp g_app;

}  // namespace

int main() {
  rp2common::Config cfg = {};
  cfg.name = "demo3d";
  // Three strips of 80 rows (two buffers of 50 KB): taller strips leave less
  // of the frame's transfer to wait for, snowy mountain 10% faster than with
  // 40 rows
  cfg.stripH = 80;
  cfg.turnRows = 4;  // the plant and the curtains fill some rows more than others
  cfg.touch = true;
  rp2common::run(g_app, cfg);
}
