#include "touch_calib.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "shapoco/gfx2d/fonts.hpp"

namespace touchcalib {

namespace {

constexpr uint32_t MAGIC = 0x43424354u;  // "TCBC"

// Released after this time confirms the orientation, before it mirrors
constexpr float ORIENT_HOLD_SEC = 3.0f;
// The pressure on a resistive panel drops out for moments: shorter gaps than
// this are no release
constexpr float RELEASE_DEBOUNCE_SEC = 0.1f;
constexpr float GAUGE_WIDTH_RATIO = 0.75f;  // of the width of the screen

constexpr float CROSS_INSET_RATIO = 1.0f / 8;  // from the edges, of the shorter side
constexpr int CROSS_ARM = 10;                  // pixels
constexpr int MIN_SAMPLES = 3;                 // of a tap
// Raw values of the crosses closer together than this are no good
constexpr int MIN_RAW_SPAN = 512;

constexpr g2::Color TEXT_COLOR = g2::Colors::WHITE;
constexpr g2::Color RETRY_COLOR = g2::makeColor(255, 120, 120);
constexpr g2::Color GAUGE_COLOR = g2::makeColor(255, 255, 255);
constexpr g2::Color GAUGE_FULL_COLOR = g2::makeColor(80, 255, 120);
constexpr g2::Color SWATCH_RED = g2::makeColor(255, 0, 0);
constexpr g2::Color SWATCH_BLUE = g2::makeColor(0, 0, 255);

// The palettes, by row * 2 + column
struct Candidate {
  bool invert, bgr;
  const char *label;
};
constexpr Candidate CANDIDATES[4] = {
    {false, false, "INVOFF/RGB"},
    {true, false, "INVON/RGB"},
    {false, true, "INVOFF/BGR"},
    {true, true, "INVON/BGR"},
};

uint32_t crc32(const void *data, size_t bytes) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < bytes; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

// What to draw for c to be seen if the display differs from its settings like
// this. Both changes undo themselves, whatever their order.
g2::Color seenAs(g2::Color c, bool invert, bool swapRb) {
  int r = g2::colorR(c), gg = g2::colorG(c), b = g2::colorB(c);
  if (swapRb) std::swap(r, b);
  if (invert) {
    r = 255 - r;
    gg = 255 - gg;
    b = 255 - b;
  }
  return g2::makeColor(r, gg, b, g2::colorA(c));
}

int median(int *v, int n) {
  std::nth_element(v, v + n / 2, v + n);
  return v[n / 2];
}

}  // namespace

void Data::map(int rawX, int rawY, int screenW, int screenH, int &x, int &y) const {
  const float fx = m[0] * (float)rawX + m[1] * (float)rawY + m[2];
  const float fy = m[3] * (float)rawX + m[4] * (float)rawY + m[5];
  x = std::clamp((int)std::lround(fx), 0, screenW - 1);
  y = std::clamp((int)std::lround(fy), 0, screenH - 1);
}

void seal(Data &d) {
  d.magic = MAGIC;
  d.version = FORMAT_VERSION;
  d.crc = crc32(&d, offsetof(Data, crc));
}

bool valid(const Data &d) {
  return d.magic == MAGIC && d.version == FORMAT_VERSION && d.crc == crc32(&d, offsetof(Data, crc));
}

void Calibrator::begin(int screenW, int screenH, bool withOrientation, bool withTouch,
                       bool withColors, const Data &current) {
  w_ = screenW;
  h_ = screenH;
  withTouch_ = withTouch;
  withColors_ = withColors;
  data_ = current;
  retry_ = false;
  wasPressed_ = false;
  ignoreUntilRelease_ = true;
  sampleCount_ = sampleNext_ = 0;
  holding_ = false;
  holdSec_ = releaseSec_ = 0.0f;
  flipCount_ = 0;
  if (h_ < 400) {
    fontS_ = &g2::ShapoSquareRoundP_s12c09a01w02;
    fontL_ = &g2::ShapoSquareRoundP_s21c16a01w03;
  } else {
    fontS_ = &g2::ShapoSquareRoundP_s21c16a01w03;
    fontL_ = &g2::ShapoSquareRoundP_s27c22a01w04;
  }
  if (withOrientation) {
    step_ = Step::ORIENT;
  } else {
    advance(Step::ORIENT);
  }
}

// On to the next step that is wanted
void Calibrator::advance(Step from) {
  switch (from) {
    case Step::ORIENT:
      step_ = withTouch_ ? Step::CROSS_0 : (withColors_ ? Step::COLORS : Step::DONE);
      break;
    case Step::CROSS_0:
    case Step::CROSS_1:
      step_ = (Step)((int)from + 1);
      break;
    case Step::CROSS_2:
      step_ = withColors_ ? Step::COLORS : Step::DONE;
      break;
    case Step::COLORS:
    case Step::DONE:
      step_ = Step::DONE;
      break;
  }
  if (step_ == Step::DONE) seal(data_);
}

void Calibrator::feed(bool pressed, int rawX, int rawY, float dt) {
  if (done()) return;
  if (ignoreUntilRelease_) {
    if (!pressed) ignoreUntilRelease_ = false;
    return;
  }
  if (step_ == Step::ORIENT) {
    feedOrient(pressed, dt);
  } else {
    feedTap(pressed, rawX, rawY);
  }
}

void Calibrator::feedOrient(bool pressed, float dt) {
  if (pressed) {
    if (!holding_) {
      holding_ = true;
      holdSec_ = 0.0f;
    }
    holdSec_ += dt;
    releaseSec_ = 0.0f;
    return;
  }
  if (!holding_) return;
  holdSec_ += dt;
  releaseSec_ += dt;
  if (releaseSec_ < RELEASE_DEBOUNCE_SEC) return;
  holding_ = false;
  if (holdSec_ - releaseSec_ >= ORIENT_HOLD_SEC) {
    advance(Step::ORIENT);
  } else {
    if (flipCount_ % 2 == 0) {
      data_.flipX ^= 1;
    } else {
      data_.flipY ^= 1;
    }
    flipCount_++;
  }
}

void Calibrator::feedTap(bool pressed, int rawX, int rawY) {
  if (pressed) {
    if (!wasPressed_) sampleCount_ = sampleNext_ = 0;
    samples_[sampleNext_] = {rawX, rawY};
    sampleNext_ = (sampleNext_ + 1) % SAMPLE_MAX;
    if (sampleCount_ < SAMPLE_MAX) sampleCount_++;
  } else if (wasPressed_ && sampleCount_ >= MIN_SAMPLES) {
    // Released: the median is where it was tapped
    int xs[SAMPLE_MAX], ys[SAMPLE_MAX];
    for (int i = 0; i < sampleCount_; i++) {
      xs[i] = samples_[i].x;
      ys[i] = samples_[i].y;
    }
    onTap({median(xs, sampleCount_), median(ys, sampleCount_)});
  }
  wasPressed_ = pressed;
}

Calibrator::Point Calibrator::crossPos(int i) const {
  const int inset = (int)(std::min(w_, h_) * CROSS_INSET_RATIO);
  switch (i) {
    case 0: return {inset, inset};
    case 1: return {w_ - 1 - inset, inset};
    default: return {inset, h_ - 1 - inset};
  }
}

// Where the palettes are, with their labels
g2::Rect Calibrator::colorGrid() const {
  const int ya = fontS_->yAdvance;
  const int tileW = w_ * 5 / 16, gapX = w_ / 8;
  const int tileH = ya * 3, labelH = ya * 3 / 2, gapY = ya;
  const int gridW = tileW * 2 + gapX;
  const int gridH = (tileH + labelH) * 2 + gapY;
  const int top = h_ / 8 + fontL_->yAdvance * 2;
  return {(w_ - gridW) / 2, top + (h_ - top - gridH) / 2, gridW, gridH};
}

void Calibrator::onTap(Point raw) {
  switch (step_) {
    case Step::CROSS_0:
    case Step::CROSS_1:
      raw_[(int)step_ - (int)Step::CROSS_0] = raw;
      retry_ = false;
      advance(step_);
      break;
    case Step::CROSS_2:
      raw_[2] = raw;
      if (!solveAffine()) {
        retry_ = true;
        step_ = Step::CROSS_0;
        break;
      }
      retry_ = false;
      advance(step_);
      break;
    case Step::COLORS: {
      int x = 0, y = 0;
      data_.map(raw.x, raw.y, w_, h_, x, y);
      const g2::Rect grid = colorGrid();
      // A quarter each, with half the gaps around
      const int mx = w_ / 16, my = fontS_->yAdvance / 2;
      if (x < grid.x - mx || x >= grid.x + grid.width + mx || y < grid.y - my ||
          y >= grid.y + grid.height + my) {
        break;
      }
      const int col = x < grid.x + grid.width / 2 ? 0 : 1;
      const int row = y < grid.y + grid.height / 2 ? 0 : 1;
      const Candidate &c = CANDIDATES[row * 2 + col];
      data_.invert = c.invert;
      data_.bgr = c.bgr;
      advance(step_);
      break;
    }
    case Step::ORIENT:
    case Step::DONE:
      break;
  }
}

// The affine transform that takes the raw positions to the crosses
bool Calibrator::solveAffine() {
  const Point p0 = crossPos(0), p1 = crossPos(1), p2 = crossPos(2);
  const float ax = (float)(raw_[1].x - raw_[0].x), ay = (float)(raw_[1].y - raw_[0].y);
  const float bx = (float)(raw_[2].x - raw_[0].x), by = (float)(raw_[2].y - raw_[0].y);
  const float det = ax * by - ay * bx;
  if (std::max(std::fabs(ax), std::fabs(ay)) < MIN_RAW_SPAN ||
      std::max(std::fabs(bx), std::fabs(by)) < MIN_RAW_SPAN ||
      std::fabs(det) < (float)MIN_RAW_SPAN * MIN_RAW_SPAN / 2) {
    return false;
  }
  const float px = (float)(p1.x - p0.x), py = (float)(p1.y - p0.y);
  const float qx = (float)(p2.x - p0.x), qy = (float)(p2.y - p0.y);
  // [p q] * [a b]^-1
  float *m = data_.m;
  m[0] = (px * by - qx * ay) / det;
  m[1] = (qx * ax - px * bx) / det;
  m[3] = (py * by - qy * ay) / det;
  m[4] = (qy * ax - py * bx) / det;
  m[2] = (float)p0.x - (m[0] * (float)raw_[0].x + m[1] * (float)raw_[0].y);
  m[5] = (float)p0.y - (m[3] * (float)raw_[0].x + m[4] * (float)raw_[0].y);
  return true;
}

bool Calibrator::holdFull() const { return holding_ && holdSec_ >= ORIENT_HOLD_SEC; }

void Calibrator::drawCentered(g2::Graphics2D &g, const g2::GFXfont *font, int cx, int cy,
                              const char *text, g2::Color color) const {
  g.setFont(font);
  g2::TextMetrics m = g.textMetrics(text);
  if (m.width > w_ && font != fontS_) {  // too wide: the small one
    g.setFont(fontS_);
    m = g.textMetrics(text);
  }
  g.setTextColor(color);
  g.drawString(cx - m.width / 2, cy - m.height / 2, text);
}

void Calibrator::draw(g2::Graphics2D &g, int bandY) const {
  g.resetClipRect();
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setTransform(g2::affine2f::translation(0, (float)-bandY));
  g.clear(g2::Colors::BLACK);
  switch (step_) {
    case Step::ORIENT:
      drawOrient(g);
      break;
    case Step::CROSS_0:
    case Step::CROSS_1:
    case Step::CROSS_2:
      drawCross(g);
      break;
    case Step::COLORS:
      drawColors(g);
      break;
    case Step::DONE:
      break;
  }
}

void Calibrator::drawOrient(g2::Graphics2D &g) const {
  const int titleY = h_ / 4;
  drawCentered(g, fontL_, w_ / 2, titleY, "Screen Orientation", TEXT_COLOR);
  char body[160];
  std::snprintf(body, sizeof body,
                "Can you read this text?\n"
                "\n"
                "NO: Tap the screen\n"
                "to flip it.\n"
                "\n"
                "YES: Hold the screen\n"
                "for %d seconds.",
                (int)ORIENT_HOLD_SEC);
  drawCentered(g, fontS_, w_ / 2, h_ / 2, body, TEXT_COLOR);

  if (!holding_) return;
  // The gauge while holding on
  const bool full = holdFull();
  const int gw = (int)(w_ * GAUGE_WIDTH_RATIO), gh = fontS_->yAdvance / 2;
  const int gx = (w_ - gw) / 2, gy = h_ * 7 / 8 - gh / 2;
  const g2::Color color = full ? GAUGE_FULL_COLOR : GAUGE_COLOR;
  g.drawRect(gx, gy, gw, gh, color);
  const int fill = (int)(gw * std::min(holdSec_ / ORIENT_HOLD_SEC, 1.0f));
  g.fillRect(gx, gy, fill, gh, color);
  if (full) {
    drawCentered(g, fontS_, w_ / 2, gy - fontS_->yAdvance, "Release to continue",
                 GAUGE_FULL_COLOR);
  }
}

void Calibrator::drawCross(g2::Graphics2D &g) const {
  const Point c = crossPos((int)step_ - (int)Step::CROSS_0);
  g.drawHLine(c.x - CROSS_ARM, c.y, CROSS_ARM * 2 + 1, TEXT_COLOR);
  g.drawVLine(c.x, c.y - CROSS_ARM, CROSS_ARM * 2 + 1, TEXT_COLOR);
  const int titleY = h_ * 7 / 16;
  drawCentered(g, fontL_, w_ / 2, titleY, "Touch Calibration", TEXT_COLOR);
  drawCentered(g, fontS_, w_ / 2, titleY + fontL_->yAdvance, "Tap center of cross", TEXT_COLOR);
  if (retry_) {
    drawCentered(g, fontS_, w_ / 2, titleY + fontL_->yAdvance + fontS_->yAdvance * 2, "Try again",
                 RETRY_COLOR);
  }
}

void Calibrator::drawColors(g2::Graphics2D &g) const {
  const int titleY = h_ / 8;
  drawCentered(g, fontL_, w_ / 2, titleY, "Color Calibration", TEXT_COLOR);
  drawCentered(g, fontS_, w_ / 2, titleY + fontL_->yAdvance, "Tap correct palette", TEXT_COLOR);

  const g2::Rect grid = colorGrid();
  const int ya = fontS_->yAdvance;
  const int tileW = w_ * 5 / 16, gapX = w_ / 8;
  const int swatchH = ya * 3 / 2, labelH = ya * 3 / 2, gapY = ya;
  for (int i = 0; i < 4; i++) {
    const Candidate &c = CANDIDATES[i];
    const int x = grid.x + (i % 2) * (tileW + gapX);
    const int y = grid.y + (i / 2) * (swatchH * 2 + labelH + gapY);
    // In the colors that look right if this is the one
    const bool inv = c.invert != (data_.invert != 0), swap = c.bgr != (data_.bgr != 0);
    const g2::Color text = seenAs(TEXT_COLOR, inv, swap);
    g.fillRect(x, y, tileW, swatchH, seenAs(SWATCH_RED, inv, swap));
    g.fillRect(x, y + swatchH, tileW, swatchH, seenAs(SWATCH_BLUE, inv, swap));
    drawCentered(g, fontS_, x + tileW / 2, y + swatchH / 2, "Red", text);
    drawCentered(g, fontS_, x + tileW / 2, y + swatchH + swatchH / 2, "Blue", text);
    drawCentered(g, fontS_, x + tileW / 2, y + swatchH * 2 + labelH / 2, c.label, TEXT_COLOR);
  }
}

}  // namespace touchcalib
