#ifndef CYD_PANEL_SPI_HPP
#define CYD_PANEL_SPI_HPP

// The panel of the CYD (ILI9341, or the ST7789 of the CYD2USB; 240 x 320,
// upright), written strip by strip by the DMA of spi_master: either from two
// tall buffers that take turns (buffer(), submit(), drain()), or from a ring
// of short ones as a stream (queue(), a shapoco::gfx2d::StripQueue), which
// leaves the RAM of the tall buffers to the application. Orientation,
// inversion and color order differ between units: the calibration
// (touch_calib.hpp) finds them out. The picture may be turned a quarter
// (setLandscape(): 320 x 240, the upright picture's top on the left).

#include <driver/spi_master.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdint>

#include "shapoco/gfx2d/strip_queue.hpp"

namespace cyd {

class Panel {
 public:
  static constexpr int WIDTH = 240, HEIGHT = 320;  // upright

  // `strips` buffers of `stripH` rows each; false when they do not fit.
  // Two are the tall buffers that take turns, more are the ring of queue().
  // `landscape` makes them wide enough for setLandscape(). Starts upright
  // with the settings of the common CYD: MADCTL_BASE, not inverted, BGR.
  bool init(int stripH, bool landscape = false, int strips = 2);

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

  // The ring of strips (init() with more than two): frames of the picture's
  // width, as it is turned. Its strips and those of submit() must not be
  // mixed in a frame; drain() waits for both.
  shapoco::gfx2d::StripQueue &queue() { return queue_; }

 private:
  void sendMadctl();
  void command(uint8_t cmd, const uint8_t *data = nullptr, int n = 0);
  void fillBlack();

  // The port of queue_
  static void lockPort(void *user);
  static void unlockPort(void *user);
  static void sendStrip(void *user, const shapoco::gfx2d::Strip &strip);
  static void waitPort(void *user);
  static void postTransfer(spi_transaction_t *t);
  void queueWindow(int x, int y, int w);

  spi_device_handle_t dev_ = nullptr;
  spi_transaction_t *trans_ = nullptr;  // one per strip
  spi_transaction_t windowTrans_[5] = {};
  uint8_t windowData_[2][4] = {};
  uint16_t *buf_[2] = {nullptr, nullptr};
  shapoco::gfx2d::StripQueue queue_;
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  SemaphoreHandle_t done_[2] = {nullptr, nullptr};  // per core: a transfer ended
  volatile int pending_ = 0;        // strips of submit() on their way
  volatile int windowPending_ = 0;  // of windowTrans_
  int stripH_ = 0;
  bool invert_ = false, bgr_ = true;
  bool flipX_ = false, flipY_ = false;
  bool landscape_ = false, wide_ = false;
};

}  // namespace cyd

#endif
