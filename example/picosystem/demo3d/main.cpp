// demo3d on the Pimoroni PicoSystem: the scenes of example/common/demo3d/ on
// its 240x240 screen. The frame is a stream of short strips through a ring of
// buffers (gfx2d::StripQueue): both cores take strips in turn and render them
// with a render context each (Demo::drawStream()), and the DMA interrupt
// sends the drawn ones to the panel in order. Any button goes on to the next
// scene (the touch of the other builds).
//
// RAM (264 KB): the renderer's arena, the strip ring and the renderer's code
// (see CMakeLists.txt) take most of it; the scenes' code, meshes and textures
// stay in flash. The log (frame rate, time per frame, arena, XIP cache hits)
// goes to SEGGER RTT every 2 seconds (rtt.sh).

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "demo3d.hpp"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

namespace g2 = shapoco::gfx2d;

// The renderer's arena (two render contexts): the scenes use up to 70 KB of
// it at 240x240 with SHAPOGFX3D_COMPACT_RECORDS=2 (arowana tank). The strip
// ring: 6 strips of 8 rows (23 KB); the frame takes longer to draw than to
// send, so more strips would not help. Overridable with -D for comparisons.
#ifndef PICOSYSTEM_ARENA_KB
#define PICOSYSTEM_ARENA_KB 80
#endif
#ifndef PICOSYSTEM_STRIP_ROWS
#define PICOSYSTEM_STRIP_ROWS 8
#endif
#ifndef PICOSYSTEM_STRIPS
#define PICOSYSTEM_STRIPS 6
#endif
// The backlight, 0..100 as the PicoSystem SDK's backlight() takes it (75 is
// what the SDK sets: 45% of the time on). Fully on, the panel's black is
// visibly grey in a dark scene.
#ifndef PICOSYSTEM_BACKLIGHT
#define PICOSYSTEM_BACKLIGHT 75
#endif
// 250 MHz at 1.20 V, as the PicoSystem SDK runs it
#ifndef PICOSYSTEM_SYS_KHZ
#define PICOSYSTEM_SYS_KHZ 250000
#endif

namespace {

constexpr int SCREEN_W = 240, SCREEN_H = 240;
constexpr int STRIP_ROWS = PICOSYSTEM_STRIP_ROWS, STRIPS = PICOSYSTEM_STRIPS;
// The panel's pixels at clk_peri (= clk_sys) / 4, 62.5 MHz; its commands at
// the PicoSystem SDK's 8 MHz
constexpr uint32_t PIXEL_HZ = 62500000, COMMAND_HZ = 8000000;
constexpr uint64_t LOG_INTERVAL_US = 2000000;

spi_inst_t *const SPI = spi0;

alignas(8) uint8_t g_arena[PICOSYSTEM_ARENA_KB * 1024];
alignas(8) uint8_t g_strips[g2::StripQueue::pixelBytes(g2::PixelFormat::RGB565_SWAPPED, SCREEN_W, STRIP_ROWS, STRIPS)];

demo3d::Demo g_demo;
g2::Graphics2D g_gfx[2];

// ---------------------------------------------------------------------------
// The panel: an ST7789 on SPI0, brought up as the PicoSystem SDK does
// (hardware.cpp) but in 16-bit color. The pixels go out as 16-bit SPI frames,
// read by the DMA as 16-bit words and byte-swapped on the way (the strips are
// RGB565_SWAPPED, the panel's byte order in memory).

class Panel {
 public:
  bool init();
  g2::StripQueue &queue() { return queue_; }

 private:
  static void lockPort(void *);
  static void unlockPort(void *);
  static void sendStrip(void *user, const g2::Strip &strip);
  static void waitPort(void *) { __wfe(); }
  static void dmaIrq();

  void command(uint8_t c, const uint8_t *data = nullptr, size_t n = 0);
  void window(int x, int y, int w, int h);
  void toCommands();
  void toPixels();
  void clear();

  int dma_ = -1;
  g2::StripQueue queue_;
};

Panel g_panel;
spin_lock_t *g_lock = nullptr;
uint32_t g_saved[2];  // the interrupt state of each core inside the lock

void __not_in_flash_func(Panel::lockPort)(void *) { g_saved[get_core_num()] = spin_lock_blocking(g_lock); }

void __not_in_flash_func(Panel::unlockPort)(void *) { spin_unlock(g_lock, g_saved[get_core_num()]); }

void __not_in_flash_func(Panel::dmaIrq)() {
  Panel &p = g_panel;
  if (!(dma_hw->ints0 & (1u << p.dma_))) return;
  dma_hw->ints0 = 1u << p.dma_;
  p.queue_.sent();  // (and sends the next strip, if it is drawn)
  __sev();
}

// In the order of the rows, one strip in flight at most: from a core's
// commit() or from the interrupt
void __not_in_flash_func(Panel::sendStrip)(void *user, const g2::Strip &strip) {
  Panel &p = *(Panel *)user;
  if (strip.first) {
    // The frame before has left: a window down to the bottom of the screen,
    // which the strips of this frame fill as one write
    p.toCommands();
    p.window(strip.x, strip.y, strip.target.width, SCREEN_H - strip.y);
    p.toPixels();
  }
  __dmb();  // the pixels in memory before the DMA reads them
  dma_channel_config c = dma_channel_get_default_config((uint)p.dma_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_dreq(&c, spi_get_dreq(SPI, true));
  channel_config_set_bswap(&c, true);
  dma_channel_configure((uint)p.dma_, &c, &spi_get_hw(SPI)->dr, strip.target.pixels, (uint32_t)(strip.bytes() / 2),
                        true);
}

// One command, chip select low for it alone (as the PicoSystem SDK sends them)
void Panel::command(uint8_t c, const uint8_t *data, size_t n) {
  gpio_put(PICOSYSTEM_LCD_CSN_PIN, 0);
  gpio_put(PICOSYSTEM_LCD_DC_PIN, 0);
  spi_write_blocking(SPI, &c, 1);
  if (n > 0) {
    gpio_put(PICOSYSTEM_LCD_DC_PIN, 1);
    spi_write_blocking(SPI, data, n);
  }
  gpio_put(PICOSYSTEM_LCD_CSN_PIN, 1);
}

void Panel::window(int x, int y, int w, int h) {
  const int x1 = x + w - 1, y1 = y + h - 1;
  const uint8_t cols[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  const uint8_t rows[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  command(0x2A, cols, 4);  // CASET
  command(0x2B, rows, 4);  // RASET
  command(0x2C);           // RAMWR
}

// The last pixels out, chip select up, 8-bit frames at the command clock
void Panel::toCommands() {
  while (spi_is_busy(SPI)) tight_loop_contents();
  gpio_put(PICOSYSTEM_LCD_CSN_PIN, 1);
  spi_set_baudrate(SPI, COMMAND_HZ);
  spi_set_format(SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  // (the RX side, which nothing reads, emptied and its overrun cleared)
  while (spi_is_readable(SPI)) (void)spi_get_hw(SPI)->dr;
  spi_get_hw(SPI)->icr = SPI_SSPICR_RORIC_BITS;
}

// 16-bit frames at the pixel clock, chip select down for the data of RAMWR
void Panel::toPixels() {
  spi_set_baudrate(SPI, PIXEL_HZ);
  spi_set_format(SPI, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  gpio_put(PICOSYSTEM_LCD_DC_PIN, 1);
  gpio_put(PICOSYSTEM_LCD_CSN_PIN, 0);
}

void Panel::clear() {
  toCommands();
  window(0, 0, SCREEN_W, SCREEN_H);
  toPixels();
  for (int n = SCREEN_W * SCREEN_H; n > 0; n--) {
    while (!spi_is_writable(SPI)) tight_loop_contents();
    spi_get_hw(SPI)->dr = 0;
  }
  toCommands();
}

bool Panel::init() {
  // Backlight off until the panel shows something
  const uint slice = pwm_gpio_to_slice_num(PICOSYSTEM_BACKLIGHT_PIN);
  pwm_config pwm = pwm_get_default_config();
  pwm_config_set_wrap(&pwm, 65535);
  pwm_init(slice, &pwm, true);
  pwm_set_gpio_level(PICOSYSTEM_BACKLIGHT_PIN, 0);
  gpio_set_function(PICOSYSTEM_BACKLIGHT_PIN, GPIO_FUNC_PWM);

  // From here to DISPON the PicoSystem SDK's _init_hardware() step for step
  // (Devour Sphere found panels that stay black when brought up otherwise),
  // with COLMOD 0x55 (16 bits) for the SDK's 0x03 (12 bits)
  spi_init(SPI, COMMAND_HZ);
  gpio_set_function(PICOSYSTEM_LCD_RESET_PIN, GPIO_FUNC_SIO);
  gpio_set_dir(PICOSYSTEM_LCD_RESET_PIN, GPIO_OUT);
  gpio_put(PICOSYSTEM_LCD_RESET_PIN, 0);
  sleep_ms(100);
  gpio_put(PICOSYSTEM_LCD_RESET_PIN, 1);
  gpio_set_function(PICOSYSTEM_LCD_DC_PIN, GPIO_FUNC_SIO);
  gpio_set_dir(PICOSYSTEM_LCD_DC_PIN, GPIO_OUT);
  gpio_set_function(PICOSYSTEM_LCD_CSN_PIN, GPIO_FUNC_SIO);
  gpio_set_dir(PICOSYSTEM_LCD_CSN_PIN, GPIO_OUT);
  gpio_set_function(PICOSYSTEM_LCD_SCLK_PIN, GPIO_FUNC_SPI);
  gpio_set_function(PICOSYSTEM_LCD_MOSI_PIN, GPIO_FUNC_SPI);
  gpio_put(PICOSYSTEM_LCD_CSN_PIN, 1);

  // Entries: command, data length, data; 0xFF ends the list
  static const uint8_t INIT[] = {
      0x36, 1, 0x04,                          // MADCTL
      0x35, 1, 0x00,                          // TEON
      0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,  // FRMCTR2
      0x3A, 1, 0x55,                          // COLMOD: 16 bits per pixel
      0x26, 1, 0x01,                          // GAMSET
      0xB7, 1, 0x14,                          // GCTRL
      0xBB, 1, 0x25,                          // VCOMS
      0xC0, 1, 0x2C,                          // LCMCTRL
      0xC2, 1, 0x01,                          // VDVVRHEN
      0xC3, 1, 0x12,                          // VRHS
      0xC4, 1, 0x20,                          // VDVS
      0xD0, 2, 0xA4, 0xA1,                    // PWRCTRL1
      0xC6, 1, 0x1E,                          // FRCTRL2
      0xE0, 14, 0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23,
      0xE1, 14, 0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23,
      0xFF,
  };
  command(0x01);  // SWRESET
  sleep_ms(5);
  for (const uint8_t *p = INIT; *p != 0xFF; p += 2 + p[1]) command(p[0], p + 2, p[1]);
  command(0x21);  // INVON
  sleep_ms(115);
  command(0x11);  // SLPOUT
  command(0x29);  // DISPON

  dma_ = dma_claim_unused_channel(true);
  clear();
  // (the eye's response, as the SDK corrects for it: gamma 2.8)
  const float lit = std::pow((float)PICOSYSTEM_BACKLIGHT * (1.0f / 100.0f), 2.8f);
  pwm_set_gpio_level(PICOSYSTEM_BACKLIGHT_PIN, (uint16_t)(lit * 65535.0f + 0.5f));

  g_lock = spin_lock_init((uint)spin_lock_claim_unused(true));
  g2::StripPort port;
  port.lock = lockPort, port.unlock = unlockPort;
  port.send = sendStrip, port.wait = waitPort;
  port.user = this;
  port.maxInFlight = 1;  // a DMA channel takes one buffer at a time
  if (!queue_.init({g2::PixelFormat::RGB565_SWAPPED, SCREEN_W, STRIP_ROWS, STRIPS, g_strips, port})) return false;
  dma_channel_set_irq0_enabled((uint)dma_, true);
  irq_set_exclusive_handler(DMA_IRQ_0, dmaIrq);
  irq_set_enabled(DMA_IRQ_0, true);
  return true;
}

// ---------------------------------------------------------------------------
// Buttons: low when pressed (pulled up). Any of them stands for a tap.

constexpr uint BUTTON_PINS[] = {
    PICOSYSTEM_SW_UP_PIN, PICOSYSTEM_SW_DOWN_PIN, PICOSYSTEM_SW_LEFT_PIN, PICOSYSTEM_SW_RIGHT_PIN,
    PICOSYSTEM_SW_A_PIN,  PICOSYSTEM_SW_B_PIN,    PICOSYSTEM_SW_X_PIN,    PICOSYSTEM_SW_Y_PIN,
};

uint32_t buttonMask() {
  uint32_t m = 0;
  for (uint pin : BUTTON_PINS) m |= 1u << pin;
  return m;
}

void initBoard() {
  for (uint pin : BUTTON_PINS) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
  }
  // The RGB LED and the piezo, which come up undefined: off
  const uint outs[] = {PICOSYSTEM_LED_R_PIN, PICOSYSTEM_LED_G_PIN, PICOSYSTEM_LED_B_PIN, PICOSYSTEM_AUDIO_PIN};
  for (uint pin : outs) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
  }
}

// ---------------------------------------------------------------------------
// The frame loop

// Microseconds core1 drew in the frame, handed back through the FIFO
void core1Main() {
  for (;;) {
    (void)multicore_fifo_pop_blocking();
    __dmb();  // see the frame as core0 set it up
    const uint64_t t0 = time_us_64();
    g_demo.drawStream(g_gfx[1], 1);
    __dmb();
    multicore_fifo_push_blocking((uint32_t)(time_us_64() - t0));
  }
}

[[noreturn]] void halt(const char *msg) {
  for (;;) {
    std::printf("%s\n", msg);
    sleep_ms(1000);
  }
}

}  // namespace

int main() {
  // 250 MHz needs 1.20 V; clk_peri from clk_sys again (the SDK moves it to
  // the 48 MHz USB PLL when the system clock changes)
  vreg_set_voltage(VREG_VOLTAGE_1_20);
  sleep_ms(10);
  const bool clockOk = set_sys_clock_khz(PICOSYSTEM_SYS_KHZ, false);
  const uint32_t sysHz = clock_get_hz(clk_sys);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, sysHz, sysHz);
  stdio_init_all();
  initBoard();
  const bool panelOk = g_panel.init();

  std::printf("demo3d on PicoSystem: %dx%d, %d strips of %d rows, arena %d KB, clk_sys %lu Hz%s\n", SCREEN_W,
              SCREEN_H, STRIPS, STRIP_ROWS, PICOSYSTEM_ARENA_KB, (unsigned long)sysHz,
              clockOk ? "" : " (not as asked)");
  if (!panelOk) halt("demo3d: the strip queue did not start");
  if (!g_demo.init(SCREEN_W, SCREEN_H, g_arena, sizeof(g_arena), 2)) halt("demo3d: init failed (arena)");
  multicore_launch_core1(core1Main);

  const uint32_t mask = buttonMask();
  uint32_t lastButtons = 0;
  const uint64_t start = time_us_64();
  uint64_t logSince = start, updateUs = 0, draw0Us = 0, draw1Us = 0;
  int frames = 0;
  for (;;) {
    const uint32_t buttons = ~gpio_get_all() & mask;
    if (buttons & ~lastButtons) g_demo.pointerDown(0, 0);
    lastButtons = buttons;

    const uint64_t t0 = time_us_64();
    g_demo.update((float)(t0 - start) * 1e-6f);
    const uint64_t t1 = time_us_64();
    if (g_demo.beginStream(g_panel.queue())) {
      __dmb();
      multicore_fifo_push_blocking(0);
      g_demo.drawStream(g_gfx[0], 0);
      const uint64_t t2 = time_us_64();
      draw1Us += multicore_fifo_pop_blocking();
      __dmb();
      draw0Us += t2 - t1;
    }
    updateUs += t1 - t0;
    frames++;

    const uint64_t now = time_us_64();
    if (now - logSince >= LOG_INTERVAL_US) {
      const auto &st = g_demo.stats();
      const int fps10 = (int)(frames * 1e7 / (double)(now - logSince) + 0.5);
      std::printf("%s: %d.%d fps, us/frame: update %llu, draw core0 %llu core1 %llu; arena %u / %u, %d triangles, "
                  "spans %d / %d, dropped %d / %d; XIP cache hits %d%% of %lu\n",
                  g_demo.sceneName(), fps10 / 10, fps10 % 10, updateUs / frames, draw0Us / frames, draw1Us / frames,
                  (unsigned)st.arenaUsed, (unsigned)st.arenaSize, st.triCount, st.spanPeak, st.spanCapacity,
                  st.triDropped, st.spanDropped,
                  (int)((uint64_t)xip_ctrl_hw->ctr_hit * 100 / (xip_ctrl_hw->ctr_acc | 1)),
                  (unsigned long)xip_ctrl_hw->ctr_acc);
      xip_ctrl_hw->ctr_hit = 0;  // (a write clears a counter)
      xip_ctrl_hw->ctr_acc = 0;
      logSince = now;
      updateUs = draw0Us = draw1Us = 0;
      frames = 0;
    }
  }
}
