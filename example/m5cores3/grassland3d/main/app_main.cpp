// grassland3d on M5Stack CoreS3: the 320x240 panel in landscape, drawn in
// strips of 16 rows that go out by SPI DMA. The touch panel drives the
// camera (see grassland3d.hpp).

#include "m5grassland3d.hpp"

extern "C" void app_main(void) {
  m5grassland3d::Config cfg = {};
  cfg.name = "M5Stack CoreS3";
  cfg.rotation = 1;
  cfg.stripH = 16;
  cfg.touchRotate180 = false;
  // Room for 84 KB of triangles; a simulated hour of shots took 79 KB at most
  cfg.internalArenaBytes = 96 * 1024;
  cfg.frameBudget = 1.0f / 15.0f;
  m5grassland3d::run(cfg);
}
