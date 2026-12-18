#ifndef CYD_BOARD_HPP
#define CYD_BOARD_HPP

// The Cheap Yellow Display (ESP32-2432S028R): panel and touch, ready to use.
// The first start asks for a calibration (touch_calib.hpp) and keeps it in
// NVS; so does a start with a finger on the screen. The calibration is done
// upright and holds for the landscape picture as well.

#include "panel_spi.hpp"
#include "touch_xpt2046.hpp"

namespace cyd {

class Board {
 public:
  // False when the strip buffers do not fit (Panel::init(): two tall ones,
  // or a ring of `strips` short ones for Panel::queue()). `landscape`: the
  // screen is 320 x 240 after it (Panel::setLandscape()), else 240 x 320.
  bool init(int stripH, bool landscape = false, int strips = 2);
  Panel &panel() { return panel_; }
  Touch &touch() { return touch_; }
  // True while the screen is touched, with the place in pixels of the
  // picture, whichever way it is turned
  bool readTouch(int &x, int &y);

 private:
  bool touchedAtStart();
  void calibrate(int stripH);
  void runCalibration(int stripH, touchcalib::Data &d);
  Panel panel_;
  Touch touch_;
};

}  // namespace cyd

#endif
