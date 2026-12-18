// demo3d on the Waveshare RP2350-Touch-LCD-2: the scenes of
// example/common/demo3d/ on the 320x240 landscape screen, sent to the panel
// as a stream of short strips (rp2common::Config::strips) that both cores
// take in turn, one render context each. A touch goes on to the next scene.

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
  // A ring of 8 strips of 8 rows (40 KB): as fast as two strips of 80 rows
  // (100 KB; -1 to +6%), which leaves about 60 KB more heap. With less the
  // cores wait for the panel where the picture is quick to draw (4 strips of
  // 4 rows: 3 to 14% slower)
  cfg.stripH = 8;
  cfg.strips = 8;
  cfg.touch = true;
  rp2common::run(g_app, cfg);
}
