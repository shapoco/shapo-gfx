#ifndef CYD_BOARD_HPP
#define CYD_BOARD_HPP

// The Cheap Yellow Display (ESP32-2432S028R): panel and touch, ready to use.
// The first start asks for a calibration (touch_calib.hpp) and keeps it in
// NVS; so does a start with a finger on the screen.

#include "panel_spi.hpp"
#include "touch_xpt2046.hpp"

namespace cyd {

class Board {
 public:
  // False when the strip buffers do not fit
  bool init(int stripH);
  Panel &panel() { return panel_; }
  Touch &touch() { return touch_; }

 private:
  bool touchedAtStart();
  void calibrate(int stripH);
  void runCalibration(int stripH, touchcalib::Data &d);
  Panel panel_;
  Touch touch_;
};

}  // namespace cyd

#endif
