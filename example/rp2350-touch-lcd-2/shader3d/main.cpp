// shader3d on the Waveshare RP2350-Touch-LCD-2: the demo of
// example/common/shader3d/ on the upright screen (240x320), drawn in strips
// by both cores (one render context each), 4 rows at a time. Only the rows with the model are
// drawn and sent every frame, the buttons after a selection.

#include <cstdint>
#include <cstdio>

#include "pico/stdlib.h"
#include "runner.hpp"
#include "shader3d.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"

namespace g2 = shapoco::gfx2d;

namespace {

// The renderer's arena and the demo's tables and button pictures
constexpr size_t POOL_BYTES = shader3d::Demo::ARENA_BYTES + 96 * 1024;
constexpr size_t ARENA2D_BYTES = 8 * 1024;  // per core: the antialiased rings

alignas(8) uint8_t g_pool[POOL_BYTES];
alignas(8) uint8_t g_arena2d[2][ARENA2D_BYTES];

class Shader3dApp : public rp2common::App {
 public:
  void init(int width, int height) override {
    width_ = width;
    for (int i = 0; i < 2; i++) gfx_[i].init(g_arena2d[i], ARENA2D_BYTES);
    demo_.addMemory(g_pool, POOL_BYTES);
    if (!demo_.init(width, height, 2)) {
      for (;;) {
        std::printf("shader3d: init failed (memory)\n");
        sleep_ms(1000);
      }
    }
    std::printf("shader3d: pool left %u bytes\n", (unsigned)demo_.poolLeft());
  }

  void pointerDown(int x, int y) override { demo_.pointerDown(x, y); }
  void pointerMove(int x, int y) override { demo_.pointerMove(x, y); }
  void pointerUp() override { demo_.pointerUp(); }

  void update(float t) override { demo_.update(t); }

  void frameRows(int &top, int &bottom) override {
    if (demo_.controlsChanged()) return;  // all of them
    top = demo_.pictureY();
    bottom = top + demo_.pictureHeight();
  }

  void drawRows(int core, uint16_t *pixels, int y, int rows) override {
    if (rows <= 0) return;
    g2::Graphics2D &g = gfx_[core];
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)width_, (int16_t)rows, (uint32_t)(width_ * 2), pixels});
    demo_.draw(g, y, core);
  }

 private:
  int width_ = 0;
  shader3d::Demo demo_;
  g2::Graphics2D gfx_[2];
};

Shader3dApp g_app;

}  // namespace

int main() {
  rp2common::Config cfg = {};
  cfg.name = "shader3d";
  cfg.stripH = 32;
  cfg.turnRows = 4;  // the model fills some rows of a strip more than others
  cfg.touch = true;
  cfg.portrait = true;
  rp2common::run(g_app, cfg);
}
