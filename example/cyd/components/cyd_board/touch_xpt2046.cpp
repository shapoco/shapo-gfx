#include "touch_xpt2046.hpp"

#include <driver/gpio.h>

#include <algorithm>
#include <cstdio>

#include "cyd_pins.hpp"

namespace cyd {
namespace {

constexpr int TOUCH_HZ = 2 * 1000 * 1000;  // (2.5 MHz at most)

// Control bytes: start, channel, 12 bits, differential, power down after it
// with PENIRQ enabled
constexpr uint8_t CMD_X = 0xD0;
constexpr uint8_t CMD_Y = 0x90;
constexpr uint8_t CMD_Z1 = 0xB0;
constexpr uint8_t CMD_Z2 = 0xC0;

constexpr int SAMPLES = 3;         // of which the median is taken
constexpr int PRESSURE_MIN = 300;  // z1 + (4095 - z2) while pressed, at least

// The raw values at the edges of the screen of a common CYD, upright: X runs
// across, right to left, and Y down
constexpr int RAW_X_MIN = 200, RAW_X_MAX = 3700;
constexpr int RAW_Y_MIN = 200, RAW_Y_MAX = 3700;

// And the settings of its panel
constexpr bool DEFAULT_INVERT = false;
constexpr bool DEFAULT_BGR = true;

int median3(int a, int b, int c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); }

}  // namespace

bool Touch::init(int screenW, int screenH) {
  w_ = screenW;
  h_ = screenH;
  calib_ = defaultCalibration();

  gpio_reset_pin((gpio_num_t)pins::TOUCH_IRQ);
  gpio_set_direction((gpio_num_t)pins::TOUCH_IRQ, GPIO_MODE_INPUT);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = pins::TOUCH_MOSI;
  bus.miso_io_num = pins::TOUCH_MISO;
  bus.sclk_io_num = pins::TOUCH_SCK;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4;
  if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_DISABLED) != ESP_OK) {
    std::printf("touch: spi_bus_initialize failed\n");
    return false;
  }
  spi_device_interface_config_t dev = {};
  dev.mode = 0;
  dev.clock_speed_hz = TOUCH_HZ;
  dev.spics_io_num = pins::TOUCH_CS;
  dev.queue_size = 1;
  if (spi_bus_add_device(SPI3_HOST, &dev, &dev_) != ESP_OK) {
    std::printf("touch: spi_bus_add_device failed\n");
    return false;
  }
  convert(CMD_X);  // powers down, which enables PENIRQ
  return true;
}

touchcalib::Data Touch::defaultCalibration() const {
  touchcalib::Data d = {};
  const float sx = (float)w_ / (RAW_X_MAX - RAW_X_MIN);
  const float sy = (float)h_ / (RAW_Y_MAX - RAW_Y_MIN);
  d.m[0] = -sx;
  d.m[1] = 0.0f;
  d.m[2] = (float)(w_ - 1) + sx * RAW_X_MIN;
  d.m[3] = 0.0f;
  d.m[4] = sy;
  d.m[5] = -sy * RAW_Y_MIN;
  d.invert = DEFAULT_INVERT;
  d.bgr = DEFAULT_BGR;
  touchcalib::seal(d);
  return d;
}

// Send a control byte and take the 12 bits out of the two bytes that follow
uint16_t Touch::convert(uint8_t cmd) {
  spi_transaction_t t = {};
  t.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
  t.length = 24;
  t.tx_data[0] = cmd;
  spi_device_polling_transmit(dev_, &t);
  return (uint16_t)((((t.rx_data[1] << 8) | t.rx_data[2]) >> 3) & 0x0FFF);
}

bool Touch::pressed() {
  if (gpio_get_level((gpio_num_t)pins::TOUCH_IRQ)) return false;
  const int z1 = convert(CMD_Z1);
  const int z2 = convert(CMD_Z2);
  return z1 + (4095 - z2) >= PRESSURE_MIN;
}

bool Touch::readRaw(int &rawX, int &rawY) {
  if (!dev_ || !pressed()) return false;
  int xs[SAMPLES], ys[SAMPLES];
  convert(CMD_X);  // (the first one is unsteady)
  for (int i = 0; i < SAMPLES; i++) {
    xs[i] = convert(CMD_X);
    ys[i] = convert(CMD_Y);
  }
  rawX = median3(xs[0], xs[1], xs[2]);
  rawY = median3(ys[0], ys[1], ys[2]);
  // PENIRQ does not work during the readings: ask again whether it was released
  return pressed();
}

bool Touch::read(int &x, int &y) {
  int rawX = 0, rawY = 0;
  if (!readRaw(rawX, rawY)) return false;
  calib_.map(rawX, rawY, w_, h_, x, y);
  return true;
}

}  // namespace cyd
