#ifndef CYD_PANEL_SPI_HPP
#define CYD_PANEL_SPI_HPP

// The panel of the CYD (ILI9341, or the ST7789 of the CYD2USB; 240 x 320,
// upright), written strip by strip by the DMA of spi_master from two
// buffers. Orientation, inversion and color order differ between units: the
// calibration (touch_calib.hpp) finds them out. The picture may be turned a
// quarter (setLandscape(): 320 x 240, the upright picture's top on the
// left).

#include <driver/spi_master.h>

#include <cstdint>

namespace cyd {

class Panel {
 public:
  static constexpr int WIDTH = 240, HEIGHT = 320;  // upright

  // False when the strip buffers of `stripH` rows do not fit; `landscape`
  // makes them wide enough for setLandscape(). Starts upright with the
  // settings of the common CYD: MADCTL_BASE, not inverted, BGR.
  bool init(int stripH, bool landscape = false);

  // Turn the picture a quarter: rows of 320 pixels, 240 of them
  void setLandscape(bool on);
  int width() const { return landscape_ ? HEIGHT : WIDTH; }
  int height() const { return landscape_ ? WIDTH : HEIGHT; }

  // Mirrored against the base orientation (MX and MY of MADCTL)
  void setOrientation(bool flipX, bool flipY);
  bool flipX() const { return flipX_; }
  bool flipY() const { return flipY_; }
  // Inversion (INVON) and the BGR bit of MADCTL
  void setColorMode(bool invert, bool bgr);
  bool inverted() const { return invert_; }
  bool bgr() const { return bgr_; }

  uint16_t *buffer(int i) const { return buf_[i]; }
  // Send buffer i to the rows y .. y + rows - 1; returns at once. Nothing may
  // be drawn into it until drain() has returned.
  void submit(int i, int y, int rows);
  void drain();

 private:
  void sendMadctl();
  void command(uint8_t cmd, const uint8_t *data = nullptr, int n = 0);
  void fillBlack();

  spi_device_handle_t dev_ = nullptr;
  spi_transaction_t trans_[2] = {};
  uint16_t *buf_[2] = {nullptr, nullptr};
  int pending_ = 0, stripH_ = 0;
  bool invert_ = false, bgr_ = true;
  bool flipX_ = false, flipY_ = false;
  bool landscape_ = false, wide_ = false;
};

}  // namespace cyd

#endif
