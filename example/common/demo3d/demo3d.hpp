#ifndef DEMO3D_DEMO3D_HPP
#define DEMO3D_DEMO3D_HPP

// demo3d: a few 3D scenes (scene.hpp) shown in turn on a landscape screen,
// 20 seconds each, with a fade through white between them; a tap goes to the
// next one at once. The frame rate is drawn at the bottom left, and what the
// renderer used at the bottom right. Depends on ShapoGFX only, built with
// SHAPOGFX3D_SHADER=1.
//
//   Demo demo;
//   demo.init(w, h, arena, Demo::ARENA_BYTES, renderContexts);
//   every frame:
//     demo.pointerDown(x, y) when the screen is touched
//     demo.update(seconds);
//     demo.draw(g, 0);              // the whole screen, or
//     demo.draw(gBand, bandY, ctx); // one band of rows per call; calls with
//                                   // different render contexts may run at
//                                   // the same time (one per core)
//   or, as a stream of short strips (g2::StripQueue) in place of draw():
//     demo.beginStream(queue);      // once, after update()
//     demo.drawStream(g, ctx);      // on every core that draws: returns when
//                                   // the frame is drawn
//
// The scenes keep their meshes and textures in constant data and need no
// memory but the renderer's arena.

#include "scene.hpp"

namespace demo3d {

class Demo {
 public:
  // What the scenes need for the renderer with two render contexts: at most
  // about 85 KB at 320x240 (nightmare city), 93 KB at 960x720 on a 64-bit
  // host. The boards spend the rest of their RAM on tall strips
  static constexpr size_t ARENA_BYTES = 104 * 1024;
  static constexpr float SCENE_SECONDS = 20.0f;  // a showing, its fades included
  static constexpr float FADE_SECONDS = 0.6f;    // to white, and from it

  // False when the arena is too small for the screen
  bool init(int width, int height, void *arena, size_t arenaBytes, int renderContexts = 1);

  // One pointer, in pixels of the screen: touching it goes to the next scene
  void pointerDown(int x, int y);
  void pointerMove(int, int) {}
  void pointerUp() {}

  // Advance to time t (seconds, increasing) and build the frame
  void update(float t);
  // Draw the rows [bandY, bandY + height of g's target) of the screen. The
  // target is RGB565_SWAPPED or RGB565.
  void draw(g2::Graphics2D &g, int bandY, int renderContext = 0);

  // The frame through a strip queue instead (RGB565_SWAPPED or RGB565, as
  // wide as the screen): beginStream() once after update(), then
  // drawStream() on every core that draws, each with a Graphics2D and a
  // render context of its own. It returns when every row is drawn; the last
  // strips may still be on their way to the panel.
  bool beginStream(g2::StripQueue &queue);
  void drawStream(g2::Graphics2D &g, int renderContext = 0);

  // Show scene `index` from its start, as its showing number `take`, and
  // stay there when `hold` (for looking at one)
  void show(int index, int take, bool hold = false);

  int sceneCount() const;
  const char *sceneName() const;
  float fps() const { return fps_; }
  // Of the frame before the current one
  const g3::Stats &stats() const { return stats_; }

 private:
  void finishFrame();
  void drawOver(g2::Graphics2D &g, int bandY) const;
  static void overStrip(void *user, const g2::Strip &strip);
  void drawOverlay(g2::Graphics2D &g, int bandY) const;
  void drawLabel(g2::Graphics2D &g, int x, int y, const char *text) const;

  g3::Graphics3D g3d_;
  int width_ = 0, height_ = 0;
  bool rendering_ = false;

  // The showing: its scene, how often that one was shown, and when it began
  int scene_ = 0, take_ = 0;
  float startedAt_ = 0;
  float fadeOutAt_ = SCENE_SECONDS - FADE_SECONDS;  // seconds into the showing
  bool hold_ = false, tapped_ = false, started_ = false;
  int fade_ = 0;  // how white the frame is, 0..255

  // The display
  float time_ = 0, countedFrom_ = 0, fps_ = 0;
  int frames_ = 0;
  g3::Stats stats_ = {};
  const g2::GFXfont *rateFont_ = nullptr, *statusFont_ = nullptr;
  int scale_ = 1;  // of the letters
  char rate_[24] = "", status_[2][40] = {"", ""};
};

}  // namespace demo3d

#endif
