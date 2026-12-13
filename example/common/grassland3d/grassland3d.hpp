#ifndef GRASSLAND3D_GRASSLAND3D_HPP
#define GRASSLAND3D_GRASSLAND3D_HPP

// grassland3d: a rolling grassland under a summer sky, lakes in its hollows
// -- grass waving in the wind, flowers, trees, rocks, butterflies shedding glitter, a
// block of mirror cubes floating high up reflecting the world, the sun with
// its lens flare -- shown by a camera that cuts to a new view every twenty
// seconds. Touching the screen takes the camera: drag to look around (the
// view follows the finger), hold still for a second to walk forward, tap to
// look at a point. A ring gauge with a play mark then shows the time left
// before the next automatic shot, pushed back by every touch; tapping the
// mark cuts at once. Depends on ShapoGFX only; shared by the browser build
// (example/wasm/grassland3d/) and the M5Stack CoreP4X build
// (example/m5corep4x/grassland3d/). Start-up traces the environment map the
// cubes reflect (envmap.hpp), which takes a moment.
//
//   Demo demo;
//   demo.init(w, h, pool, poolBytes, arena, arenaBytes, renderContexts);
//   every frame:
//     demo.pointerDown(x, y) / pointerMove(x, y) / pointerUp() for the (one) pointer
//     demo.update(seconds);                 // builds the next frame's scene, beginRender()
//     demo.present();                       // it becomes the frame drawBand() draws
//     for each band of rows (on any core, one render context each):
//       demo.drawBand(ctx, g, bandY);       // 3D into g's target, then the overlay
//
// With a second arena (init()'s last two arguments) the demo holds two
// scenes, and update() builds the next frame while drawBand() calls on other
// cores are still drawing the one presented: a core can update frame N + 1
// while the others draw frame N, and present() is called once every
// drawBand() of frame N has returned. Everything drawBand() reads is kept in
// two copies for that, so update() never touches what is being drawn.
//
// The pool holds the scene's buffers and textures (about 3 MB; PSRAM is
// fine), the arena is the 3D renderer's working memory (512 KB recommended;
// PSRAM is fine on the ESP32-P4).

#include "butterflies.hpp"
#include "common.hpp"
#include "cubes.hpp"
#include "director.hpp"
#include "envmap.hpp"
#include "flora.hpp"
#include "grass.hpp"
#include "sky.hpp"
#include "terrain.hpp"
#include "water.hpp"
#include "world.hpp"

namespace grassland3d {

class Demo {
 public:
  static constexpr size_t POOL_BYTES = 3712 * 1024;
  static constexpr size_t ARENA_BYTES = 512 * 1024;

  // `arena2` (optional) is the working memory of a second renderer, for
  // updating a frame while the previous one is drawn (see above)
  bool init(int width, int height, void *pool, size_t poolBytes, void *arena, size_t arenaBytes,
            int renderContexts = 1, void *arena2 = nullptr, size_t arena2Bytes = 0);

  // Before init(): what it calls with 0..1 while it traces the environment
  // map, which takes seconds on a device
  void setProgress(void (*progress)(float)) { progress_ = progress; }
  // A plain gauge in the middle of a black frame of width x height, its rows
  // from bandY on into g's target. False, and nothing drawn, when the gauge
  // does not reach into them.
  static bool drawGauge(g2::Graphics2D &g, int width, int height, int bandY, float progress);

  // The pointer (mouse button down, or one touch), in frame pixels; the
  // events may come between frames, update() acts on them
  void pointerDown(int x, int y);
  void pointerMove(int x, int y);
  void pointerUp();

  // Advance to time t (seconds, increasing), build the scene of the next
  // frame and sort it. Must not run while drawBand() does, unless init() got
  // a second arena.
  void update(float t);
  // Make the frame update() built the one drawBand() draws. Not while a
  // drawBand() is running.
  void present();
  // Render rows [bandY, bandY + g.target().height) of the presented frame
  // with render context ctx into g's target (RGB565_SWAPPED), then draw the
  // overlay (flare, frame rate, fade) with g. Calls with different contexts
  // may run at the same time; they only read the frame.
  void drawBand(int ctx, g2::Graphics2D &g, int bandY);

  // The renderer of the presented frame
  g3::Graphics3D &renderer() { return r_[frontRenderer()]; }
  const g3::Graphics3D &renderer() const { return r_[frontRenderer()]; }
  const Cubes &cubes() const { return cubes_; }
  const EnvMap &envMap() const { return envMap_; }
  const Flora &flora() const { return flora_; }
  int reflectedSunCount() const { return reflFlares_; }  // the sun's images in the cubes this frame
  const Camera &camera() const { return frame_.cam; }
  int width() const { return width_; }
  int height() const { return height_; }
  float fps() const { return fps_; }
  size_t poolUsed() const { return pool_.used(); }
  float grassDetail() const { return grass_.detail(); }  // 0.5..1, see setFrameBudget()
  // Every shot of one subject (Director::Subject), for looking at one thing
  void forceSubject(int s) { director_.forceSubject((Director::Subject)s); }
  // Adaptive detail: lower when a frame takes longer than the budget
  void setFrameBudget(float seconds) { budget_ = seconds; }
  // Debugging: the distance (times the tree's scale) under which a tree is
  // geometry rather than cards
  void setTree3dDistance(float d) { flora_.setTree3dDistance(d); }
  // Debugging: hold the camera at a place and attitude (radians) instead of
  // the director's and the pointer's
  void holdCamera(const vec3f &eye, float yaw, float pitch) {
    camHeld_ = true;
    heldEye_ = eye;
    heldYaw_ = yaw;
    heldPitch_ = pitch;
  }

  // Optional profiling: with a microsecond clock set, stageUs() holds the
  // time update() spent in each stage of the last frame
  typedef uint32_t (*ClockFn)();
  enum Stage { ST_ANIM, ST_SKY, ST_TERRAIN, ST_WATER, ST_FLORA, ST_CUBES, ST_BUTTERFLIES,
               ST_SORT, STAGE_COUNT };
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
  // What drawBand() reads of a frame besides the scene: two copies, the one
  // being drawn and the one update() fills (see present())
  struct FrameOut {
    FlareDot flares[FLARE_DOTS_MAX];
    int flareCount = 0;
    float fade = 1.0f;
    char fpsLabel[16] = "";
    bool gaugeShown = false;  // the play mark and its ring are drawn
    float gaugeLeft = 1.0f;   // 0..1 of the hold left
  };

  int frontRenderer() const { return renderers_ == 2 ? cur_ : 0; }
  int backRenderer() const { return renderers_ == 2 ? cur_ ^ 1 : 0; }
  void buildWorld(g3::Graphics3D &r, const Frame &f, int slot);
  void computeFlares(FrameOut &o);
  void addFlare(FrameOut &o, float sx, float sy, float intensity, float scale);
  void drawOverlay(g2::Graphics2D &g, int bandY) const;
  void updateControl(float t, float dt);
  bool onPlayMark(int x, int y) const;

  // Manual control (see updateControl)
  static constexpr float HOLD_SECONDS = 20.0f;  // from the last touch to the next shot
  static constexpr float HOLD_DELAY = 1.0f;     // still for this long: walk forward
  static constexpr float TAP_SECONDS = 0.3f;    // shorter and still: a tap
  static constexpr float WALK_ACCEL = 3.0f, WALK_DECEL = 20.0f, WALK_MAX = 12.0f;  // m/s^2, m/s
  enum class Gesture { NONE, DRAG, WALK };
  bool down_ = false;            // the pointer is down
  bool downPending_ = false, upPending_ = false;  // events since the last update()
  int px_ = 0, py_ = 0, downX_ = 0, downY_ = 0;   // the pointer, and where it went down
  float dragDx_ = 0, dragDy_ = 0;  // pixels moved since the last update()
  float downT_ = 0;
  bool moved_ = false;           // the pointer left the tap threshold since it went down
  bool onMark_ = false;          // it went down on the play mark
  Gesture gesture_ = Gesture::NONE;
  bool cutPending_ = false;      // the play mark was tapped: no control until the next shot
  float eyeHeight_ = 1.6f;       // the eye over the ground, kept when walking
  float groundSmooth_ = 0;       // the ground under the camera, smoothed
  float speed_ = 0;              // walking, m/s
  bool aiming_ = false;          // turning towards aimYaw_ / aimPitch_ (a tap)
  float aimYaw_ = 0, aimPitch_ = 0;

  int width_ = 0, height_ = 0;
  Pool pool_;
  // The scene (two renderers with a second arena, else r_[0] alone) and the
  // frame outputs: cur_ is the presented one, update() fills the other
  g3::Graphics3D r_[2];
  int renderers_ = 1;
  int cur_ = 0;
  FrameOut out_[2];
  World world_;
  Terrain terrain_;
  Water water_;
  Sky sky_;
  Grass grass_;
  Flora flora_;
  EnvMap envMap_;
  Cubes cubes_;
  Butterflies butterflies_;
  Director director_;
  Frame frame_;
  void *offArena_ = nullptr;
  size_t offArenaBytes_ = 0;

  // Time and frame rate
  bool started_ = false;
  float lastT_ = 0, fpsT0_ = 0, fps_ = 0;
  int fpsFrames_ = 0;
  float budget_ = 0;  // 0: no adaptation
  bool camHeld_ = false;
  vec3f heldEye_ = {0, 0, 0};
  float heldYaw_ = 0, heldPitch_ = 0;
  int reflFlares_ = 0;
  char fpsLabel_[16] = "";

  // Profiling
  ClockFn clock_ = nullptr;
  void (*progress_)(float) = nullptr;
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
