#include "panel_st7789.hpp"

#include <cstdlib>
#include <cstring>

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace rp2common {

namespace {

// Initialization of the ST7789T3 of the RP2350-Touch-LCD-2, after
// Waveshare's demo code (LCD_2in.c): pixel format, the vendor's power and
// gamma settings between the command set unlock (F0 C3, F0 96) and lock
// (F0 3C, F0 69), and inversion on. Entries: command, data length, data;
// 0xFF ends the list.
const uint8_t INIT_SEQUENCE[] = {
    0x3A, 1, 0x05,  // COLMOD: 16 bits per pixel
    0xF0, 1, 0xC3,  // command set control
    0xF0, 1, 0x96,
    0xB4, 1, 0x01,
    0xB7, 1, 0xC6,
    0xC0, 2, 0x80, 0x45,
    0xC1, 1, 0x13,
    0xC2, 1, 0xA7,
    0xC5, 1, 0x0A,
    0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33,
    0xE0, 14, 0xD0, 0x08, 0x0F, 0x06, 0x06, 0x33, 0x30, 0x33, 0x47, 0x17,
    0x13, 0x13, 0x2B, 0x31,  // positive gamma
    0xE1, 14, 0xD0, 0x0A, 0x11, 0x0B, 0x09, 0x07, 0x2F, 0x33, 0x47, 0x38,
    0x15, 0x16, 0x2C, 0x32,  // negative gamma
    0xF0, 1, 0x3C,
    0xF0, 1, 0x69,
    0xFF,
};

// MADCTL bits
constexpr uint8_t MADCTL_MY = 0x80, MADCTL_MX = 0x40, MADCTL_MV = 0x20,
                  MADCTL_BGR = 0x08;

// The port's critical section: a hardware spinlock with the interrupts of
// the core off, its saved state per core (the lock is never nested)
spin_lock_t *g_lock = nullptr;
uint32_t g_saved[2];
St7789Panel *g_panel = nullptr;  // for the DMA interrupt

}  // namespace

void __not_in_flash_func(St7789Panel::lockPort)(void *) {
  const uint32_t saved = spin_lock_blocking(g_lock);
  g_saved[get_core_num()] = saved;
}

void __not_in_flash_func(St7789Panel::unlockPort)(void *) {
  spin_unlock(g_lock, g_saved[get_core_num()]);
}

// The interrupt sends an event to both cores when a strip has left
void St7789Panel::waitPort(void *) { __wfe(); }

void __not_in_flash_func(St7789Panel::dmaIrq)() {
  St7789Panel &p = *g_panel;
  if (!(dma_hw->ints0 & (1u << p.dma_))) return;
  dma_hw->ints0 = 1u << p.dma_;
  p.queue_.sent();  // (and the next strip, if it is drawn)
  __sev();
}

// Called in the order of the rows, one at a time, from a core or from the
// interrupt; the DMA is idle (one strip in flight at most)
void __not_in_flash_func(St7789Panel::sendStrip)(void *user, const shapoco::gfx2d::Strip &strip) {
  St7789Panel &p = *(St7789Panel *)user;
  if (strip.first) {
    // The frame before has left the FIFO: a new window down to the bottom,
    // which the strips that follow fill as one write
    p.idleBus();
    p.window(strip.x, strip.y, strip.target.width, p.h_);
  }
  __dmb();  // the pixels in memory before the DMA reads them
  p.startDma(strip.target.pixels, (uint32_t)strip.bytes());
}

bool St7789Panel::init(const PanelConfig &cfg, int stripH, int strips) {
  cfg_ = cfg;
  w_ = cfg.landscape ? cfg.nativeH : cfg.nativeW;
  h_ = cfg.landscape ? cfg.nativeW : cfg.nativeH;

  // Control pins; CS low for good
  const uint8_t outs[] = {cfg.csPin, cfg.dcPin, cfg.rstPin};
  for (uint8_t pin : outs) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 1);
  }

  // Backlight off until the panel shows something
  gpio_set_function(cfg.blPin, GPIO_FUNC_PWM);
  const uint slice = pwm_gpio_to_slice_num(cfg.blPin);
  pwm_set_wrap(slice, 255);
  pwm_set_clkdiv(slice, (float)clock_get_hz(clk_sys) / (256 * 20000.0f));  // 20 kHz
  pwm_set_gpio_level(cfg.blPin, 0);
  pwm_set_enabled(slice, true);

  // SPI mode 0, 8 bits; fast edges for 62.5 MHz
  baud_ = spi_init(cfg.spi, cfg.baud);
  spi_set_format(cfg.spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  const uint8_t spiPins[] = {cfg.sckPin, cfg.mosiPin};
  for (uint8_t pin : spiPins) {
    gpio_set_function(pin, GPIO_FUNC_SPI);
    gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_8MA);
  }
  gpio_set_slew_rate(cfg.dcPin, GPIO_SLEW_RATE_FAST);

  // Hardware reset (the touch controller too, when it shares the pin)
  gpio_put(cfg.rstPin, 1);
  sleep_ms(10);
  gpio_put(cfg.rstPin, 0);
  sleep_ms(20);
  gpio_put(cfg.rstPin, 1);
  sleep_ms(120);
  gpio_put(cfg.csPin, 0);

  command(0x11);  // SLPOUT
  sleep_ms(120);
  uint8_t madctl = MADCTL_BGR;
  // (upright, the panel's columns run from the right without MX, against the
  // touch's x)
  madctl |= cfg.landscape ? MADCTL_MV : MADCTL_MX;
  if (cfg.flip) madctl ^= MADCTL_MY | MADCTL_MX;
  command(0x36, &madctl, 1);
  for (const uint8_t *p = INIT_SEQUENCE; *p != 0xFF; p += 2 + p[1]) {
    command(p[0], p + 2, p[1]);
  }
  sleep_ms(120);
  command(0x21);  // INVON
  command(0x29);  // DISPON

  // Strip buffers: two blocks, or one for the ring
  if (strips < 2) strips = 2;
  const size_t bytes = (size_t)w_ * stripH * 2;
  if (strips == 2) {
    for (int i = 0; i < 2; i++) {
      buf_[i] = (uint16_t *)std::malloc(bytes);  // 8-byte aligned
      if (!buf_[i]) return false;
      std::memset(buf_[i], 0, bytes);
    }
  } else {
    buf_[0] = (uint16_t *)std::calloc((size_t)strips, bytes);
    if (!buf_[0]) return false;
    buf_[1] = buf_[0] + (size_t)w_ * stripH;
  }

  // DMA: bytes from memory to the SPI data register, paced by its TX DREQ
  dma_ = dma_claim_unused_channel(true);

  if (strips > 2) {
    g_panel = this;
    g_lock = spin_lock_init((uint)spin_lock_claim_unused(true));
    shapoco::gfx2d::StripPort port;
    port.lock = lockPort, port.unlock = unlockPort;
    port.send = sendStrip, port.wait = waitPort;
    port.user = this;
    port.maxInFlight = 1;  // a DMA channel takes one buffer at a time
    if (!queue_.init({shapoco::gfx2d::PixelFormat::RGB565_SWAPPED, (int16_t)w_, (int16_t)stripH,
                      (int16_t)strips, buf_[0], port})) {
      return false;
    }
    dma_channel_set_irq0_enabled((uint)dma_, true);
    irq_set_exclusive_handler(DMA_IRQ_0, dmaIrq);
    irq_set_enabled(DMA_IRQ_0, true);
  }
  return true;
}

void St7789Panel::startDma(const void *pixels, uint32_t bytes) {
  dma_channel_config c = dma_channel_get_default_config((uint)dma_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_dreq(&c, spi_get_dreq(cfg_.spi, true));
  dma_channel_configure((uint)dma_, &c, &spi_get_hw(cfg_.spi)->dr, pixels,
                        bytes, true);
}

// The last bytes out of the FIFO; the RX side, which nothing reads, emptied
// and its overrun cleared
void St7789Panel::idleBus() {
  while (spi_is_busy(cfg_.spi)) tight_loop_contents();
  while (spi_is_readable(cfg_.spi)) (void)spi_get_hw(cfg_.spi)->dr;
  spi_get_hw(cfg_.spi)->icr = SPI_SSPICR_RORIC_BITS;
}

void St7789Panel::window(int x, int y, int w, int bottom) {
  const int x1 = x + w - 1, last = bottom - 1;
  const uint8_t caset[] = {(uint8_t)(x >> 8), (uint8_t)(x & 0xFF),
                           (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF)};
  const uint8_t raset[] = {(uint8_t)(y >> 8), (uint8_t)(y & 0xFF),
                           (uint8_t)(last >> 8), (uint8_t)(last & 0xFF)};
  command(0x2A, caset, 4);
  command(0x2B, raset, 4);
  command(0x2C);  // RAMWR; DC stays high for the pixels
}

void St7789Panel::command(uint8_t cmd, const uint8_t *data, int n) {
  gpio_put(cfg_.dcPin, 0);
  spi_write_blocking(cfg_.spi, &cmd, 1);
  gpio_put(cfg_.dcPin, 1);
  if (n > 0) spi_write_blocking(cfg_.spi, data, (size_t)n);
}

void St7789Panel::beginFrame(int top, int bottom) {
  window(0, top, w_, bottom < 0 ? h_ : bottom);
}

void St7789Panel::submit(int i, int rows) {
  startDma(buf_[i], (uint32_t)w_ * rows * 2);
  pending_ = true;
}

void St7789Panel::drain() {
  if (queue_.isInitialized()) {
    queue_.flush();
    idleBus();
    return;
  }
  if (!pending_) return;
  dma_channel_wait_for_finish_blocking((uint)dma_);
  idleBus();
  pending_ = false;
}

void St7789Panel::clear() {
  drain();
  beginFrame();
  const uint8_t zero[64] = {};
  for (int n = w_ * h_ * 2; n > 0; n -= (int)sizeof(zero)) {
    spi_write_blocking(cfg_.spi, zero,
                       (size_t)(n < (int)sizeof(zero) ? n : (int)sizeof(zero)));
  }
}

void St7789Panel::setBacklight(int level) {
  // 256 keeps the output high for the whole period
  const int v = level <= 0 ? 0 : level >= 255 ? 256 : level;
  pwm_set_gpio_level(cfg_.blPin, (uint16_t)v);
}

}  // namespace rp2common
