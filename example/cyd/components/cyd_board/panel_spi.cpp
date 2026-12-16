#include "panel_spi.hpp"

#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "cyd_pins.hpp"

namespace cyd {
namespace {

// What an ILI9341 takes for certain; the IO_MUX pins allow 80 MHz as well
#ifdef CYD_LCD_HZ
constexpr int LCD_HZ = CYD_LCD_HZ;
#else
constexpr int LCD_HZ = 40 * 1000 * 1000;
#endif

// MADCTL: the base is the common CYD upright (MX)
constexpr uint8_t MADCTL_BGR = 0x08;
constexpr uint8_t MADCTL_MV = 0x20;
constexpr uint8_t MADCTL_MX = 0x40;
constexpr uint8_t MADCTL_MY = 0x80;
constexpr uint8_t MADCTL_BASE = MADCTL_MX;

// DC goes by the transfer: its level is in `user`
void IRAM_ATTR preTransfer(spi_transaction_t *t) {
  gpio_set_level((gpio_num_t)pins::LCD_DC, (int)(intptr_t)t->user);
}

}  // namespace

bool Panel::init(int stripH, bool landscape) {
  stripH_ = stripH;
  wide_ = landscape;
  const size_t bytes = (size_t)(landscape ? HEIGHT : WIDTH) * stripH * 2;

  gpio_reset_pin((gpio_num_t)pins::LCD_DC);
  gpio_set_direction((gpio_num_t)pins::LCD_DC, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)pins::LCD_DC, 1);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = pins::LCD_MOSI;
  bus.miso_io_num = -1;
  bus.sclk_io_num = pins::LCD_SCK;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = (int)bytes;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
    std::printf("spi_bus_initialize failed\n");
    return false;
  }
  spi_device_interface_config_t dev = {};
  dev.mode = 0;
  dev.clock_speed_hz = LCD_HZ;
  dev.spics_io_num = pins::LCD_CS;
  dev.queue_size = 2;
  dev.flags = SPI_DEVICE_NO_DUMMY;  // nothing is read, so its frequency limit does not apply
  dev.pre_cb = preTransfer;
  if (spi_bus_add_device(SPI2_HOST, &dev, &dev_) != ESP_OK) {
    std::printf("spi_bus_add_device failed\n");
    return false;
  }
  int actualHz = 0;
  spi_device_get_actual_freq(dev_, &actualHz);
  std::printf("panel: SPI %d kHz\n", actualHz);

  for (int i = 0; i < 2; i++) {
    buf_[i] = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!buf_[i]) {
      std::printf("strip buffer (%u bytes) did not fit, largest block %u\n", (unsigned)bytes,
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
      return false;
    }
    std::memset(buf_[i], 0, bytes);
  }

  // There is no reset line, only the command
  command(0x01);  // SWRESET
  vTaskDelay(pdMS_TO_TICKS(150));
  command(0x11);  // SLPOUT
  vTaskDelay(pdMS_TO_TICKS(120));
  const uint8_t colmod = 0x55;  // 16 bits per pixel
  command(0x3A, &colmod, 1);
  setColorMode(invert_, bgr_);
  fillBlack();
  command(0x29);  // DISPON
  vTaskDelay(pdMS_TO_TICKS(20));

  gpio_reset_pin((gpio_num_t)pins::LCD_BACKLIGHT);
  gpio_set_direction((gpio_num_t)pins::LCD_BACKLIGHT, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)pins::LCD_BACKLIGHT, 1);
  return true;
}

void Panel::setColorMode(bool invert, bool bgr) {
  invert_ = invert;
  bgr_ = bgr;
  sendMadctl();
  command(invert ? 0x21 : 0x20);  // INVON / INVOFF
}

void Panel::setOrientation(bool flipX, bool flipY) {
  flipX_ = flipX;
  flipY_ = flipY;
  sendMadctl();
}

void Panel::setLandscape(bool on) {
  landscape_ = on && wide_;
  sendMadctl();
}

void Panel::sendMadctl() {
  // (MX and MY mirror the panel's own axes, in either orientation; turned,
  // the rows run along its long side, which takes MX the other way round)
  const uint8_t upright = MADCTL_BASE ^ (flipX_ ? MADCTL_MX : 0) ^ (flipY_ ? MADCTL_MY : 0);
  const uint8_t madctl = (landscape_ ? (upright ^ MADCTL_MX) | MADCTL_MV : upright) | (bgr_ ? MADCTL_BGR : 0);
  command(0x36, &madctl, 1);
}

void Panel::command(uint8_t cmd, const uint8_t *data, int n) {
  drain();
  spi_transaction_t t = {};
  t.flags = SPI_TRANS_USE_TXDATA;
  t.length = 8;
  t.tx_data[0] = cmd;
  t.user = (void *)0;
  spi_device_polling_transmit(dev_, &t);
  if (n > 0) {
    spi_transaction_t d = {};
    d.length = (size_t)n * 8;
    d.tx_buffer = data;
    d.user = (void *)1;
    spi_device_polling_transmit(dev_, &d);
  }
}

void Panel::fillBlack() {
  const size_t bytes = (size_t)WIDTH * stripH_ * 2;
  std::memset(buf_[0], 0, bytes);
  for (int y = 0; y < HEIGHT; y += stripH_) {  // (upright: before any setLandscape())
    const int rows = std::min(stripH_, HEIGHT - y);
    drain();
    submit(0, y, rows);
  }
  drain();
}

void Panel::submit(int i, int y, int rows) {
  const int y1 = y + rows - 1;
  const int w = width();
  const uint8_t columns[] = {0, 0, (uint8_t)((w - 1) >> 8), (uint8_t)(w - 1)};
  const uint8_t lines[] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  command(0x2A, columns, 4);  // CASET
  command(0x2B, lines, 4);    // RASET
  command(0x2C);              // RAMWR
  spi_transaction_t &t = trans_[i];
  t = {};
  t.length = (size_t)w * rows * 16;
  t.tx_buffer = buf_[i];
  t.user = (void *)1;
  spi_device_queue_trans(dev_, &t, portMAX_DELAY);
  pending_++;
}

void Panel::drain() {
  while (pending_ > 0) {
    spi_transaction_t *done = nullptr;
    spi_device_get_trans_result(dev_, &done, portMAX_DELAY);
    pending_--;
  }
}

}  // namespace cyd
