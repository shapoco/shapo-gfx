#include "cyd_board.hpp"

#include <driver/gpio.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>

#include <algorithm>
#include <cstdio>

#include "cyd_pins.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"

namespace cyd {

namespace g2 = shapoco::gfx2d;

namespace {

constexpr const char *NVS_NAMESPACE = "cyd", *NVS_KEY = "calib";

// A finger on the screen for this long at the start asks for a calibration;
// off it for that long is a release
constexpr int HOLD_MS = 100, RELEASE_MS = 50, POLL_MS = 10;

bool load(touchcalib::Data &d) {
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return false;
  size_t n = sizeof d;
  const bool ok = nvs_get_blob(h, NVS_KEY, &d, &n) == ESP_OK && n == sizeof d;
  nvs_close(h);
  return ok && touchcalib::valid(d);
}

bool store(const touchcalib::Data &d) {
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
  const bool ok = nvs_set_blob(h, NVS_KEY, &d, sizeof d) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

}  // namespace

bool Board::init(int stripH, bool landscape, int strips) {
  for (int pin : {pins::LED_R, pins::LED_G, pins::LED_B}) {
    gpio_reset_pin((gpio_num_t)pin);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)pin, 1);  // off
  }
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    err = nvs_flash_init();
  }
  if (err != ESP_OK) std::printf("nvs: %s\n", esp_err_to_name(err));

  if (!panel_.init(stripH, landscape, strips)) return false;
  if (touch_.init(Panel::WIDTH, Panel::HEIGHT)) {
    calibrate(stripH);
  } else {
    std::printf("touch: off\n");
  }
  panel_.setLandscape(landscape);
  return true;
}

bool Board::readTouch(int &x, int &y) {
  int ux = 0, uy = 0;  // upright
  if (!touch_.read(ux, uy)) return false;
  if (panel_.width() == Panel::WIDTH) {
    x = ux, y = uy;
  } else {
    x = uy, y = Panel::WIDTH - 1 - ux;
  }
  return true;
}

bool Board::touchedAtStart() {
  int x, y;
  for (int t = 0; t < HOLD_MS; t += POLL_MS) {
    if (!touch_.readRaw(x, y)) return false;
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
  }
  for (int t = 0; t < RELEASE_MS; t += POLL_MS) {
    if (touch_.readRaw(x, y)) t = 0;
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
  }
  return true;
}

void Board::calibrate(int stripH) {
  touchcalib::Data d = {};
  const bool stored = load(d), again = touchedAtStart();
  if (!stored || again) {
    d = touch_.defaultCalibration();
    d.invert = panel_.inverted(), d.bgr = panel_.bgr();
    d.flipX = panel_.flipX(), d.flipY = panel_.flipY();
    runCalibration(stripH, d);
    if (!store(d)) std::printf("calibration: not stored\n");
  }
  touch_.setCalibration(d);
  panel_.setOrientation(d.flipX, d.flipY);
  panel_.setColorMode(d.invert, d.bgr);
  std::printf("calibration: %s, flip %s%s, %s, %s\n", stored && !again ? "stored" : "new", d.flipX ? "X" : "-",
              d.flipY ? "Y" : "-", d.invert ? "INVON" : "INVOFF", d.bgr ? "BGR" : "RGB");
}

void Board::runCalibration(int stripH, touchcalib::Data &d) {
  touchcalib::Calibrator calib;
  calib.begin(Panel::WIDTH, Panel::HEIGHT, true, true, true, d);
  g2::Graphics2D g;
  int64_t last = esp_timer_get_time();
  while (!calib.done()) {
    const int64_t now = esp_timer_get_time();
    int x = 0, y = 0;
    const bool pressed = touch_.readRaw(x, y);
    calib.feed(pressed, x, y, (float)(now - last) * 1e-6f);
    last = now;
    if (calib.flipX() != panel_.flipX() || calib.flipY() != panel_.flipY()) {
      panel_.setOrientation(calib.flipX(), calib.flipY());
    }
    for (int top = 0, i = 0; top < Panel::HEIGHT; top += stripH, i ^= 1) {
      const int rows = std::min(stripH, Panel::HEIGHT - top);
      g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)Panel::WIDTH, (int16_t)rows,
                   (uint32_t)(Panel::WIDTH * 2), panel_.buffer(i)});
      calib.draw(g, top);
      panel_.drain();
      panel_.submit(i, top, rows);
    }
    vTaskDelay(1);
  }
  panel_.drain();
  d = calib.result();
}

}  // namespace cyd
