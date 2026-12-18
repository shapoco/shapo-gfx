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

// What a transfer is, in its `user`: the level of DC, and whose strip
constexpr intptr_t USER_DATA = 1, USER_QUEUE_STRIP = 2, USER_SUBMIT_STRIP = 4, USER_WINDOW = 8;

void IRAM_ATTR preTransfer(spi_transaction_t *t) {
  gpio_set_level((gpio_num_t)pins::LCD_DC, (int)((intptr_t)t->user & USER_DATA));
}

Panel *g_panel = nullptr;  // for the callback after a transfer

}  // namespace

// A transfer has ended (in the interrupt): strips come free
void IRAM_ATTR Panel::postTransfer(spi_transaction_t *t) {
  Panel &p = *g_panel;
  const intptr_t what = (intptr_t)t->user;
  if (what & USER_QUEUE_STRIP) {
    p.queue_.sent();
  } else if (what & (USER_SUBMIT_STRIP | USER_WINDOW)) {
    portENTER_CRITICAL_ISR(&p.mux_);
    if (what & USER_WINDOW) {
      p.windowPending_ = p.windowPending_ - 1;
    } else {
      p.pending_ = p.pending_ - 1;
    }
    portEXIT_CRITICAL_ISR(&p.mux_);
  } else {
    return;
  }
  BaseType_t woken = pdFALSE;
  for (SemaphoreHandle_t s : p.done_) xSemaphoreGiveFromISR(s, &woken);
  if (woken) portYIELD_FROM_ISR();
}

// The port of the strip queue: spi_master queues the transfers itself, so
// every strip that is drawn goes to it at once (StripPort::maxInFlight)
void IRAM_ATTR Panel::lockPort(void *user) {
  Panel &p = *(Panel *)user;
  if (xPortInIsrContext()) {
    portENTER_CRITICAL_ISR(&p.mux_);
  } else {
    portENTER_CRITICAL(&p.mux_);
  }
}

void IRAM_ATTR Panel::unlockPort(void *user) {
  Panel &p = *(Panel *)user;
  if (xPortInIsrContext()) {
    portEXIT_CRITICAL_ISR(&p.mux_);
  } else {
    portEXIT_CRITICAL(&p.mux_);
  }
}

// (a millisecond at most: the other core may have taken the strip)
void Panel::waitPort(void *user) { xSemaphoreTake(((Panel *)user)->done_[xPortGetCoreID()], 1); }

void Panel::sendStrip(void *user, const shapoco::gfx2d::Strip &strip) {
  Panel &p = *(Panel *)user;
  if (strip.first) p.queueWindow(strip.x, strip.y, strip.target.width);
  spi_transaction_t &t = p.trans_[strip.slot];
  t = {};
  t.length = strip.bytes() * 8;
  t.tx_buffer = strip.target.pixels;
  t.user = (void *)(USER_DATA | USER_QUEUE_STRIP);
  spi_device_queue_trans(p.dev_, &t, portMAX_DELAY);
}

// The window of a frame from (x, y), w wide and down to the bottom, behind
// the strips of the frame before: the pixels that follow fill it from its
// top, as many rows as come
void Panel::queueWindow(int x, int y, int w) {
  while (windowPending_ > 0) waitPort(this);  // (a frame of a strip or two)
  const int x1 = x + w - 1, y1 = height() - 1;
  const uint8_t columns[] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  const uint8_t lines[] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  std::memcpy(windowData_[0], columns, 4);
  std::memcpy(windowData_[1], lines, 4);
  const uint8_t commands[] = {0x2A, 0x2B, 0x2C};  // CASET, RASET, RAMWR
  portENTER_CRITICAL(&mux_);
  windowPending_ = 5;
  portEXIT_CRITICAL(&mux_);
  for (int i = 0; i < 5; i++) {
    spi_transaction_t &t = windowTrans_[i];
    t = {};
    if (i % 2 == 0) {
      t.flags = SPI_TRANS_USE_TXDATA;
      t.length = 8;
      t.tx_data[0] = commands[i / 2];
      t.user = (void *)USER_WINDOW;
    } else {
      t.length = 32;
      t.tx_buffer = windowData_[i / 2];
      t.user = (void *)(USER_DATA | USER_WINDOW);
    }
    spi_device_queue_trans(dev_, &t, portMAX_DELAY);
  }
}

bool Panel::init(int stripH, bool landscape, int strips) {
  stripH_ = stripH;
  wide_ = landscape;
  strips = std::max(strips, 2);
  const int wide = landscape ? HEIGHT : WIDTH;
  const size_t bytes = (size_t)wide * stripH * 2;
  g_panel = this;
  for (SemaphoreHandle_t &s : done_) s = xSemaphoreCreateBinary();
  trans_ = (spi_transaction_t *)heap_caps_calloc((size_t)strips, sizeof(spi_transaction_t),
                                                 MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!trans_) return false;

  // The panel is alone on its bus: selected for good, so that the strips of
  // a frame may be transfers of their own behind one RAMWR
  gpio_reset_pin((gpio_num_t)pins::LCD_CS);
  gpio_set_direction((gpio_num_t)pins::LCD_CS, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)pins::LCD_CS, 0);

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
  dev.spics_io_num = -1;
  dev.queue_size = strips + 5;  // (and a frame's window)
  // Nothing is read, so the frequency limit of a dummy bit does not apply;
  // the end of a transfer is reported by the callback alone
  dev.flags = SPI_DEVICE_NO_DUMMY | SPI_DEVICE_NO_RETURN_RESULT;
  dev.pre_cb = preTransfer;
  dev.post_cb = postTransfer;
  if (spi_bus_add_device(SPI2_HOST, &dev, &dev_) != ESP_OK) {
    std::printf("spi_bus_add_device failed\n");
    return false;
  }
  int actualHz = 0;
  spi_device_get_actual_freq(dev_, &actualHz);
  std::printf("panel: SPI %d kHz\n", actualHz);

  // Two tall strips are a block each (the heap is in pieces); a ring is one
  const uint32_t caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
  const size_t blockBytes = strips > 2 ? bytes * strips : bytes;
  for (int i = 0; i < 2; i++) {
    buf_[i] = strips > 2 && i > 0 ? buf_[0] + (size_t)wide * stripH : (uint16_t *)heap_caps_malloc(blockBytes, caps);
    if (!buf_[i]) {
      std::printf("strip buffer (%u bytes) did not fit, largest block %u\n", (unsigned)blockBytes,
                  (unsigned)heap_caps_get_largest_free_block(caps));
      return false;
    }
  }
  std::memset(buf_[0], 0, blockBytes);
  if (strips == 2) std::memset(buf_[1], 0, blockBytes);
  if (strips > 2) {
    shapoco::gfx2d::StripPort port;
    port.lock = lockPort, port.unlock = unlockPort;
    port.send = sendStrip, port.wait = waitPort;
    port.user = this;
    port.maxInFlight = strips;
    if (!queue_.init({shapoco::gfx2d::PixelFormat::RGB565_SWAPPED, (int16_t)wide, (int16_t)stripH, (int16_t)strips,
                      buf_[0], port})) {
      std::printf("strip queue: %d strips of %d rows not possible\n", strips, stripH);
      return false;
    }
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
    d.user = (void *)USER_DATA;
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
  t.user = (void *)(USER_DATA | USER_SUBMIT_STRIP);
  portENTER_CRITICAL(&mux_);
  pending_ = pending_ + 1;
  portEXIT_CRITICAL(&mux_);
  spi_device_queue_trans(dev_, &t, portMAX_DELAY);
}

void Panel::drain() {
  if (queue_.isInitialized()) queue_.flush();
  while (pending_ > 0 || windowPending_ > 0) waitPort(this);
}

}  // namespace cyd
