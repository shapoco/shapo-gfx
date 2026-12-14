#ifndef CYD_TOUCH_CALIB_HPP
#define CYD_TOUCH_CALIB_HPP

// The calibration of the touch panel and the display, which differ between
// units. First the orientation (a tap mirrors the picture, left-right and
// up-down in turn; holding on confirms), then three crosses to tap, which
// give the affine transform from the raw touch values to pixels, and at last
// four palettes: the one that looks right tells inversion and color order.
// It draws with ShapoGFX only; storing the result, reading the touch panel
// and setting the display is up to the caller (cyd_board.cpp).

#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"

namespace touchcalib {

namespace g2 = shapoco::gfx2d;

// Raised when the stored form changes, which asks for a new calibration
constexpr uint32_t FORMAT_VERSION = 2;

// The result, stored as it is
struct Data {
  uint32_t magic;
  uint32_t version;  // FORMAT_VERSION
  // Raw (rx, ry) to pixels: x = m[0] rx + m[1] ry + m[2], y = m[3] rx + m[4] ry + m[5]
  float m[6];
  uint8_t invert;  // INVON
  uint8_t bgr;     // the BGR bit of MADCTL
  uint8_t flipX;   // mirrored against the base orientation
  uint8_t flipY;
  uint32_t crc;    // CRC-32 of all bytes before it

  // Raw values to pixels within the screen
  void map(int rawX, int rawY, int screenW, int screenH, int &x, int &y) const;
};

// Fill in magic, version and crc
void seal(Data &d);

// Whether they are right
bool valid(const Data &d);

class Calibrator {
 public:
  // Which of the steps to take; `current`: what the display is set to now
  void begin(int screenW, int screenH, bool withOrientation, bool withTouch, bool withColors,
             const Data &current);

  // Every frame before draw(): the raw position while pressed, and the seconds
  // since the last call
  void feed(bool pressed, int rawX, int rawY, float dt);

  void draw(g2::Graphics2D &g, int bandY) const;

  bool done() const { return step_ == Step::DONE; }

  // These change during the first step; set the display to them every frame
  bool flipX() const { return data_.flipX != 0; }
  bool flipY() const { return data_.flipY != 0; }

  // When done(); sealed
  const Data &result() const { return data_; }

 private:
  enum class Step : uint8_t { ORIENT, CROSS_0, CROSS_1, CROSS_2, COLORS, DONE };
  struct Point {
    int x, y;
  };

  static constexpr int SAMPLE_MAX = 16;  // raw positions kept of a tap, the newest

  int w_ = 0, h_ = 0;
  bool withTouch_ = false, withColors_ = false;
  Data data_ = {};
  Step step_ = Step::DONE;
  bool retry_ = false;  // the three points were no good
  bool wasPressed_ = false;
  bool ignoreUntilRelease_ = false;  // pressed since before begin()
  Point samples_[SAMPLE_MAX] = {};
  int sampleCount_ = 0;
  int sampleNext_ = 0;
  Point raw_[3] = {};  // of the crosses
  // The first step: holdSec_ counts while holding_; releaseSec_ tells short
  // gaps from a release
  bool holding_ = false;
  float holdSec_ = 0.0f, releaseSec_ = 0.0f;
  int flipCount_ = 0;  // even: left-right is next, odd: up-down
  const g2::GFXfont *fontS_ = nullptr, *fontL_ = nullptr;

  void feedOrient(bool pressed, float dt);
  void feedTap(bool pressed, int rawX, int rawY);
  void advance(Step from);
  Point crossPos(int i) const;
  g2::Rect colorGrid() const;
  void onTap(Point raw);
  bool solveAffine();
  bool holdFull() const;
  void drawOrient(g2::Graphics2D &g) const;
  void drawCross(g2::Graphics2D &g) const;
  void drawColors(g2::Graphics2D &g) const;
  void drawCentered(g2::Graphics2D &g, const g2::GFXfont *font, int cx, int cy, const char *text,
                    g2::Color color) const;
};

}  // namespace touchcalib

#endif
