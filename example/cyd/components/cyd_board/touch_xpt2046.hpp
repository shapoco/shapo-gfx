#ifndef CYD_TOUCH_XPT2046_HPP
#define CYD_TOUCH_XPT2046_HPP

// XPT2046, the resistive touch controller (one point), on SPI3_HOST. Pressed
// is what both PENIRQ and the pressure say; a position is the median of a few
// readings, turned into pixels by the calibration (touch_calib.hpp).

#include <driver/spi_master.h>

#include <cstdint>

#include "touch_calib.hpp"

namespace cyd {

class Touch {
 public:
  bool init(int screenW, int screenH);

  // For a common CYD, before any calibration
  touchcalib::Data defaultCalibration() const;

  void setCalibration(const touchcalib::Data &d) { calib_ = d; }

  // True while pressed, with the raw 12-bit position
  bool readRaw(int &rawX, int &rawY);

  // The same in pixels, within the screen
  bool read(int &x, int &y);

 private:
  spi_device_handle_t dev_ = nullptr;
  int w_ = 0, h_ = 0;
  touchcalib::Data calib_ = {};

  uint16_t convert(uint8_t cmd);
  bool pressed();
};

}  // namespace cyd

#endif
