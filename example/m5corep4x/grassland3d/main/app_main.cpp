// grassland3d on M5Stack CoreP4X: the 480x480 panel drawn in strips of 40
// rows, each pushed into the panel's framebuffer by the PPA. The touch
// panel drives the camera (see grassland3d.hpp).

#include "m5grassland3d.hpp"

extern "C" void app_main(void) {
  m5grassland3d::Config cfg = {};
  cfg.name = "M5Stack CoreP4X";
  cfg.rotation = 0;
  cfg.stripH = 40;
  // M5GFX 0.3.1 reports the touch turned by 180 degrees against the panel
  cfg.touchRotate180 = true;
  cfg.frameBudget = 1.0f / 20.0f;
  m5grassland3d::run(cfg);
}
