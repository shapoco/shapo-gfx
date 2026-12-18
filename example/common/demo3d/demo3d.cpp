#include "demo3d.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "arowana_tank.hpp"
#include "model/watermark.hpp"
#include "nightmare_city.hpp"
#include "plant_by_the_window.hpp"
#include "snowy_mountain.hpp"
#include "shapoco/gfx2d/fonts.hpp"

namespace demo3d {

namespace {

// Only the scene shown is alive: the scenes share one room, and each is made
// anew there when it is shown. (All of them at once would cost a board with
// little RAM the strips it draws into.)
constexpr int SCENE_COUNT = 4;
constexpr size_t SCENE_BYTES =
    std::max({sizeof(PlantByTheWindow), sizeof(SnowyMountain), sizeof(NightmareCity), sizeof(ArowanaTank)});
constexpr size_t SCENE_ALIGN =
    std::max({alignof(PlantByTheWindow), alignof(SnowyMountain), alignof(NightmareCity), alignof(ArowanaTank)});
alignas(SCENE_ALIGN) uint8_t g_sceneRoom[SCENE_BYTES];
Scene *g_scene = nullptr;

Scene *makeScene(int index) {
  if (g_scene) g_scene->~Scene();
  switch (index) {
    case 0: return g_scene = new (g_sceneRoom) PlantByTheWindow();
    case 1: return g_scene = new (g_sceneRoom) SnowyMountain();
    case 2: return g_scene = new (g_sceneRoom) NightmareCity();
    default: return g_scene = new (g_sceneRoom) ArowanaTank();
  }
}

// The letters: the frame rate a tenth of the screen's height, the rest half
// of that. Two pairs of fonts, each enlarged by whole numbers, come close to
// it on any screen.
struct Letters {
  const g2::GFXfont *rate, *status;
  int capHeight;  // of the frame rate's
};
const Letters LETTERS[] = {
    {&g2::ShapoSansP_s27c22a01w04, &g2::ShapoSansP_s12c09a01w02, 22},
    {&g2::ShapoSansP_s21c16a01w03, &g2::ShapoSansP_s08c07, 16},
    // (for narrow screens, e.g. 240x240, where the others do not fit)
    {&g2::ShapoSansP_s12c09a01w02, &g2::ShapoSansP_s07c05a01, 9},
};
constexpr int MARGIN = 5;

// The width of a line of text in a font, by the glyphs' advances
int advanceOf(const g2::GFXfont &f, const char *text) {
  int w = 0;
  for (; *text; text++) {
    const unsigned c = (unsigned char)*text;
    if (c >= f.first && c <= f.last) w += f.glyph[c - f.first].xAdvance;
  }
  return w;
}

}  // namespace

bool Demo::init(int width, int height, void *arena, size_t arenaBytes, int renderContexts) {
  width_ = width, height_ = height;
  g3::Config cfg = g3::defaultConfig((int16_t)width, (int16_t)height, arena, arenaBytes);
  cfg.renderContexts = renderContexts;
  // What the scenes need on a row, with room to spare (Stats::spanPeak); the
  // rest of the arena is for their triangles
  cfg.spanCapacity = 256;
  g3d_.init(cfg);
  if (!g3d_.isInitialized()) return false;
  // The size closest to a tenth of the height, of those with which the frame
  // rate and the status fit side by side (the widest they get)
  int best = 1 << 30;
  for (const Letters &l : LETTERS) {
    const int wide = MARGIN * 3 + advanceOf(*l.rate, "000.0 fps") +
                     std::max(advanceOf(*l.status, "arena 000.0 / 000.0 KB"),
                              advanceOf(*l.status, "0000 triangles, 000 spans"));
    for (int k = 1; k <= 8; k++) {
      const int off = std::abs(l.capHeight * k * 10 - height) + (wide * k > width ? 1 << 20 : 0);
      if (off < best) best = off, rateFont_ = l.rate, statusFont_ = l.status, scale_ = k;
    }
  }
  show(0, 0);
  return true;
}

int Demo::sceneCount() const { return SCENE_COUNT; }
const char *Demo::sceneName() const { return g_scene->name(); }

void Demo::show(int index, int take, bool hold) {
  finishFrame();  // (the frame drawn may still read the scene replaced)
  scene_ = ((index % SCENE_COUNT) + SCENE_COUNT) % SCENE_COUNT;
  take_ = take;
  hold_ = hold;
  startedAt_ = time_;
  fadeOutAt_ = SCENE_SECONDS - FADE_SECONDS;
  tapped_ = false;
  makeScene(scene_)->start(width_, height_, take_);
}

void Demo::pointerDown(int, int) { tapped_ = true; }

void Demo::finishFrame() {
  if (!rendering_) return;
  g3d_.endRender();
  rendering_ = false;
  stats_ = g3d_.getStats();
}

void Demo::update(float t) {
  finishFrame();
  if (!started_) {
    started_ = true;
    startedAt_ = countedFrom_ = t;
  }
  time_ = t;

  // The showing: a tap brings its end forward to now
  float at = t - startedAt_;
  if (hold_) {
    fade_ = 0;
  } else {
    if (tapped_ && at < fadeOutAt_) fadeOutAt_ = at;
    if (at >= fadeOutAt_ + FADE_SECONDS) {
      // The next scene; a scene alone is shown again as its next take
      const int next = (scene_ + 1) % SCENE_COUNT;
      show(next, next == 0 ? take_ + 1 : take_);
      at = 0;
    }
    const float in = 1.0f - at / FADE_SECONDS, out = (at - fadeOutAt_) / FADE_SECONDS;
    fade_ = (int)(clamp01(larger(in, out)) * 255.0f + 0.5f);
  }
  tapped_ = false;

  g_scene->build(g3d_, at);
  g3d_.beginRender();
  rendering_ = true;

  // The display, twice a second. (Tenths by hand: printf may lack floating
  // point on the targets.)
  frames_++;
  if (t - countedFrom_ >= 0.5f) {
    fps_ = (float)frames_ / (t - countedFrom_);
    frames_ = 0;
    countedFrom_ = t;
    const int rate10 = (int)(fps_ * 10 + 0.5f);
    std::snprintf(rate_, sizeof(rate_), "%d.%d fps", rate10 / 10, rate10 % 10);
    const int used10 = (int)(stats_.arenaUsed * 10 / 1024), size10 = (int)(stats_.arenaSize * 10 / 1024);
    std::snprintf(status_[0], sizeof(status_[0]), "arena %d.%d / %d.%d KB", used10 / 10, used10 % 10, size10 / 10,
                  size10 % 10);
    std::snprintf(status_[1], sizeof(status_[1]), "%d triangles, %d spans", stats_.triCount, stats_.spanPeak);
  }
}

void Demo::draw(g2::Graphics2D &g, int bandY, int renderContext) {
  const g2::Surface &target = g.target();
  if (!rendering_ || !target.pixels) return;
  g3d_.render(renderContext, 0, (int16_t)bandY, (int16_t)width_, target.height, target, 0, 0);
  drawOver(g, bandY);
}

// The fade and the display over the rows from bandY that g's target holds
void Demo::drawOver(g2::Graphics2D &g, int bandY) const {
  g.resetClipRect();
  g.resetTransform();
  if (fade_ > 0) {
    g.setBlend(g2::BlendMode::ALPHA, fade_);
    g.fillRect(0, 0, g.target().width, g.target().height, g2::makeColor(255, 255, 255));
  }
  drawOverlay(g, bandY);
}

namespace {
struct StripUser {
  const Demo *demo;
  g2::Graphics2D *g;
};
}  // namespace

bool Demo::beginStream(g2::StripQueue &queue) {
  if (!rendering_) return false;
  g3::StreamConfig cfg;
  cfg.queue = &queue;
  cfg.overlay = overStrip;
  return g3d_.beginStream(cfg);
}

void Demo::drawStream(g2::Graphics2D &g, int renderContext) {
  if (!rendering_) return;
  StripUser user = {this, &g};
  g3d_.finishStream(renderContext, &user);
}

// Over a strip the renderer has drawn, with the Graphics2D of its core
void Demo::overStrip(void *user, const g2::Strip &strip) {
  const StripUser &u = *(const StripUser *)user;
  u.g->setTarget(strip.target);
  u.demo->drawOver(*u.g, strip.y);
}

// White letters with a dark outline, to be read on any picture
void Demo::drawLabel(g2::Graphics2D &g, int x, int y, const char *text) const {
  g.setTextColor(g2::makeColor(255, 255, 255));
  g.setTextOutline(g2::makeColor(20, 30, 40, 150), 1, g2::OutlineShape::CROSS);
  g.drawString(x, y, text);
  g.clearTextEffects();
}

void Demo::drawOverlay(g2::Graphics2D &g, int bandY) const {
  // The mark at the top left, added to the picture (it is dark: black adds
  // nothing)
  const g2::Texture &mark = demo3d_model::watermark;
  if (bandY < MARGIN + mark.height) {
    g.setBlend(g2::BlendMode::ADD, 255);
    g.drawImage(mark, MARGIN, MARGIN - bandY);
  }
  // In units of the letters' scale, from the bottom of the screen up
  const int h = (height_ + scale_ - 1) / scale_, w = width_ / scale_;
  const int top = (h - rateFont_->yAdvance - MARGIN - 2) * scale_;
  if (bandY + g.target().height <= top) return;
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setTransform(g2::affine2f::translation(0.0f, (float)-bandY));
  g.scale((float)scale_, (float)scale_);

  g.setFont(rateFont_);
  drawLabel(g, MARGIN, h - MARGIN - g.textMetrics(rate_).height, rate_);

  g.setFont(statusFont_);
  int y = h - MARGIN;
  for (int i = 1; i >= 0; i--) {
    const g2::TextMetrics m = g.textMetrics(status_[i]);
    y -= m.height;
    drawLabel(g, w - MARGIN - m.width, y, status_[i]);
    y -= 2;
  }
  g.resetTransform();
}

}  // namespace demo3d
