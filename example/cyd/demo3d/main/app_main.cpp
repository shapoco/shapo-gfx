// demo3d on the Cheap Yellow Display (ESP32, 320 x 240 in landscape,
// resistive touch)
//
// The picture is drawn in strips into two buffers: one strip is drawn while
// the other goes to the panel. Both cores take turns at a few rows of the
// strip until none are left. A touch goes on to the next scene.
//
// What the demo keeps in RAM is the renderer's arena (Demo::ARENA_BYTES) and
// the two strips; the scenes' meshes and textures are read from flash.

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstdio>

#include "cyd_board.hpp"
#include "demo3d.hpp"

namespace g2 = shapoco::gfx2d;

namespace {

constexpr int W = cyd::Panel::HEIGHT, H = cyd::Panel::WIDTH;  // landscape
// Three strips of 80 rows (two buffers of 50 KB): taller strips leave less of
// the frame's transfer to wait for (4 to 12% faster than 24 rows)
constexpr int STRIP_H = 80, TURN_H = 4;  // rows
constexpr uint32_t WORKER_STACK_BYTES = 8 * 1024;
// A resistive panel loses a finger for moments: off the screen for this long
// is a release
constexpr int64_t RELEASE_US = 80000;
constexpr int64_t LOG_INTERVAL_US = 2000000;

cyd::Board g_board;
demo3d::Demo g_demo;
g2::Graphics2D g_gfx[2];

struct Strip {
  uint16_t *pixels;
  int y, rows;
};
Strip g_strip;
std::atomic<int> g_nextRow;  // of the strip, the first nobody has taken
int64_t g_workerUs = 0;
TaskHandle_t g_main = nullptr, g_worker = nullptr;

void drawStrip(int core) {
  g2::Graphics2D &g = g_gfx[core];
  const Strip &s = g_strip;
  for (int y; (y = g_nextRow.fetch_add(TURN_H)) < s.rows;) {
    const int rows = std::min(TURN_H, s.rows - y);
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)W, (int16_t)rows, (uint32_t)(W * 2), s.pixels + y * W});
    g_demo.draw(g, s.y + y, core);
  }
}

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t t0 = esp_timer_get_time();
    drawStrip(1);
    g_workerUs += esp_timer_get_time() - t0;
    xTaskNotifyGive(g_main);
  }
}

[[noreturn]] void halt(const char *message) {
  for (;;) {
    std::printf("%s\n", message);
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

struct Stats {
  int frames = 0;
  int64_t since = 0, update = 0, draw = 0, join = 0, panel = 0;
};

void log(Stats &s, int64_t now) {
  const float fps = s.frames * 1e6f / (float)(now - s.since);
  const auto &r = g_demo.stats();
  std::printf("%s: %.1f fps; us per frame: update %d, draw %d + %d, wait for core 1 %d, for the panel %d; "
              "arena %u / %u, %d triangles, spans %d / %d, dropped %d + %d\n",
              g_demo.sceneName(), fps, (int)(s.update / s.frames), (int)(s.draw / s.frames),
              (int)(g_workerUs / s.frames), (int)(s.join / s.frames), (int)(s.panel / s.frames),
              (unsigned)r.arenaUsed, (unsigned)r.arenaSize, r.triCount, r.spanPeak, r.spanCapacity, r.triDropped,
              r.spanDropped);
  s = {};
  s.since = now;
  g_workerUs = 0;
}

void pollTouch(int64_t now) {
  static bool wasDown = false;
  static int64_t lastDown = 0;
  int x = 0, y = 0;
  const bool down = g_board.readTouch(x, y);
  if (down) {
    if (wasDown) {
      g_demo.pointerMove(x, y);
    } else {
      g_demo.pointerDown(x, y);
    }
    wasDown = true;
    lastDown = now;
  } else if (wasDown && now - lastDown > RELEASE_US) {
    g_demo.pointerUp();
    wasDown = false;
  }
}

}  // namespace

extern "C" void app_main(void) {
  // The largest piece first
  void *const arena = heap_caps_malloc(demo3d::Demo::ARENA_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!arena) halt("the arena did not fit");
  if (!g_board.init(STRIP_H, true)) halt("board init failed");
  if (!g_demo.init(W, H, arena, demo3d::Demo::ARENA_BYTES, 2)) halt("demo init failed");
  g_main = xTaskGetCurrentTaskHandle();
  if (xTaskCreatePinnedToCore(workerTask, "draw", WORKER_STACK_BYTES, nullptr, 5, &g_worker, 1) != pdPASS) {
    halt("worker task not created");
  }
  std::printf("demo3d %dx%d: heap left %u, largest block %u\n", W, H,
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));

  cyd::Panel &panel = g_board.panel();
  Stats stats;
  stats.since = esp_timer_get_time();
  int cur = 0;
  for (;;) {
    const int64_t t0 = esp_timer_get_time();
    pollTouch(t0);
    g_demo.update((float)(t0 * 1e-6));
    stats.update += esp_timer_get_time() - t0;

    for (int y = 0; y < H; y += STRIP_H) {
      const int rows = std::min(STRIP_H, H - y);
      uint16_t *const pixels = panel.buffer(cur);
      const int64_t d0 = esp_timer_get_time();
      g_strip = {pixels, y, rows};
      g_nextRow = 0;
      xTaskNotifyGive(g_worker);
      drawStrip(0);
      const int64_t d1 = esp_timer_get_time();
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      const int64_t d2 = esp_timer_get_time();
      panel.drain();
      panel.submit(cur, y, rows);
      cur ^= 1;
      stats.draw += d1 - d0, stats.join += d2 - d1, stats.panel += esp_timer_get_time() - d2;
    }
    stats.frames++;
    const int64_t now = esp_timer_get_time();
    if (now - stats.since >= LOG_INTERVAL_US) log(stats, now);
  }
}
