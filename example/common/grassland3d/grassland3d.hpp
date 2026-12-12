#ifndef GRASSLAND3D_GRASSLAND3D_HPP
#define GRASSLAND3D_GRASSLAND3D_HPP

// grassland3d: a rolling grassland under a summer sky, lakes in its hollows
// -- tufts of grass around the camera, flowers, trees, white rocks, butterflies shedding glitter, a
// block of mirror cubes floating high up reflecting the world, the sun with
// its lens flare -- shown by a camera that cuts to a new view every twenty
// seconds. Depends on ShapoGFX only; shared by the browser build
// (example/wasm/grassland3d/) and the M5Stack CoreP4X build
// (example/m5corep4x/grassland3d/).
//
//   Demo demo;
//   demo.init(w, h, pool, poolBytes, arena, arenaBytes, renderContexts);
//   every frame:
//     demo.pointerDown(x, y) when the screen is tapped (cuts to the next shot)
//     demo.update(seconds);                 // builds the scene, beginRender()
//     for each band of rows (on any core, one render context each):
//       demo.drawBand(ctx, g, bandY);       // 3D into g's target, then the overlay
//     demo.endFrame();                      // endRender()
//
// The pool holds the scene's buffers and textures (about 560 KB; PSRAM is
// fine), the arena is the 3D renderer's working memory (512 KB recommended;
// PSRAM is fine on the ESP32-P4).

#include "butterflies.hpp"
#include "common.hpp"
#include "cubes.hpp"
#include "director.hpp"
#include "flora.hpp"
#include "grass.hpp"
#include "sky.hpp"
#include "terrain.hpp"
#include "water.hpp"
#include "world.hpp"

namespace grassland3d {

class Demo {
 public:
  static constexpr size_t POOL_BYTES = 1536 * 1024;
  static constexpr size_t ARENA_BYTES = 512 * 1024;

  bool init(int width, int height, void *pool, size_t poolBytes, void *arena, size_t arenaBytes,
            int renderContexts = 1);

  void pointerDown(int x, int y);
  void pointerMove(int x, int y) { (void)x, (void)y; }
  void pointerUp() {}

  // Advance to time t (seconds, increasing), build the scene and sort it
  void update(float t);
  // Render rows [bandY, bandY + g.target().height) with render context ctx
  // into g's target (RGB565_SWAPPED), paint the water over its key pixels,
  // then draw the overlay (flare, frame rate, fade) with g. Calls with different contexts may run at the same
  // time; they only read the scene.
  void drawBand(int ctx, g2::Graphics2D &g, int bandY);
  void endFrame() { r_.endRender(); }

  g3::Graphics3D &renderer() { return r_; }
  const g3::Graphics3D &renderer() const { return r_; }
  const Cubes &cubes() const { return cubes_; }
  int reflectedSunCount() const { return reflFlares_; }  // the sun's images in the cubes this frame
  int width() const { return width_; }
  int height() const { return height_; }
  float fps() const { return fps_; }
  size_t poolUsed() const { return pool_.used(); }
  int tuftCount() const { return grass_.tuftCount(); }
  // Every shot of one subject (Director::Subject), for looking at one thing
  void forceSubject(int s) { director_.forceSubject((Director::Subject)s); }
  // Adaptive detail: lower when a frame takes longer than the budget
  void setFrameBudget(float seconds) { budget_ = seconds; }

  // Optional profiling: with a microsecond clock set, stageUs() holds the
  // time update() spent in each stage of the last frame
  typedef uint32_t (*ClockFn)();
  enum Stage { ST_ANIM, ST_ENVMAP, ST_SKY, ST_TERRAIN, ST_WATER, ST_FLORA, ST_GRASS, ST_CUBES,
               ST_BUTTERFLIES, ST_SORT, STAGE_COUNT };
  void setClock(ClockFn clock) { clock_ = clock; }
  const uint32_t *stageUs() const { return stageUs_; }
  static const char *stageName(int stage);

 private:
  struct FlareDot {
    float x, y, r;
    g2::Color color;
    int alpha;
  };
  static constexpr int FLARE_DOTS_MAX = 40;

  void buildWorld(g3::Graphics3D &r, const Frame &f, bool withCubes, bool near3d);
  void putFarGround(g3::Graphics3D &r, const Frame &f);
  void fillSky(g2::Graphics2D &g, int bandY) const;
  void computeFlares();
  void addFlare(float sx, float sy, float intensity, float scale);
  void drawOverlay(g2::Graphics2D &g, int bandY) const;

  int width_ = 0, height_ = 0;
  Pool pool_;
  g3::Graphics3D r_;
  World world_;
  Terrain terrain_;
  Water water_;
  Sky sky_;
  Grass grass_;
  Flora flora_;
  Cubes cubes_;
  Butterflies butterflies_;
  Director director_;
  Frame frame_;
  void *offArena_ = nullptr;
  size_t offArenaBytes_ = 0;
  uint16_t *skyRows_ = nullptr;  // height_ entries: the sky of each screen row, RGB565_SWAPPED

  // Overlay state for the frame being drawn
  FlareDot flares_[FLARE_DOTS_MAX];
  int flareCount_ = 0;
  float fade_ = 1.0f;
  char fpsLabel_[16] = "";

  // Time and frame rate
  bool started_ = false;
  float lastT_ = 0, fpsT0_ = 0, fps_ = 0;
  int fpsFrames_ = 0;
  float budget_ = 0;  // 0: no adaptation
  int reflFlares_ = 0;

  // Profiling
  ClockFn clock_ = nullptr;
  uint32_t stageUs_[STAGE_COUNT] = {};
  uint32_t stageT_ = 0;
  void mark(Stage s) {
    if (!clock_) return;
    const uint32_t now = clock_();
    stageUs_[s] += now - stageT_;
    stageT_ = now;
  }
};

}  // namespace grassland3d

#endif
