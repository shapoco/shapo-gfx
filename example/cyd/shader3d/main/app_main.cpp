// shader3d on the Cheap Yellow Display (ESP32, 240 x 320, resistive touch)
//
// The picture is drawn in strips into two buffers: one strip is drawn while
// the other goes to the panel. Both cores take turns at a few rows of the
// strip until none are left. Only the rows with the model are drawn and sent every
// frame, the buttons after a selection.

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstdio>

#include "cyd_board.hpp"
#include "shader3d.hpp"

namespace g2 = shapoco::gfx2d;

namespace {

constexpr int W = cyd::Panel::WIDTH, H = cyd::Panel::HEIGHT;
constexpr int STRIP_H = 32, TURN_H = 4;  // rows
constexpr size_t ARENA2D_BYTES = 8 * 1024;  // per core: the antialiased rings
// Beside the arena of the renderer. The RAM of the ESP32 comes in two large
// pieces, so these are separate blocks.
constexpr size_t POOL_BYTES = 80 * 1024;
constexpr uint32_t WORKER_STACK_BYTES = 8 * 1024;
// A resistive panel loses a moving finger for moments: off the screen for
// this long is a release
constexpr int64_t RELEASE_US = 80000;
constexpr int64_t LOG_INTERVAL_US = 2000000;

cyd::Board g_board;
shader3d::Demo g_demo;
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

void *allocate(size_t bytes, const char *what) {
  void *p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) {
    std::printf("%s: %u bytes did not fit, largest block %u\n", what, (unsigned)bytes,
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    halt("out of memory");
  }
  return p;
}

struct Stats {
  int frames = 0;
  int64_t since = 0, update = 0, draw = 0, join = 0, panel = 0;
};

void log(Stats &s, int64_t now) {
  const float fps = s.frames * 1e6f / (float)(now - s.since);
  const auto r = g_demo.stats();
  std::printf("model %d, %s: %.1f fps; us per frame: update %d, draw %d + %d, wait for core 1 %d, for the panel %d; "
              "arena %u, spans %d, dropped %d + %d\n",
              (int)g_demo.model(), shader3d::shaderName(g_demo.shader()), fps, (int)(s.update / s.frames),
              (int)(s.draw / s.frames), (int)(g_workerUs / s.frames), (int)(s.join / s.frames),
              (int)(s.panel / s.frames), (unsigned)r.arenaUsed, r.spanPeak, r.triDropped, r.spanDropped);
  s = {};
  s.since = now;
  g_workerUs = 0;
}

void pollTouch(int64_t now) {
  static bool wasDown = false;
  static int64_t lastDown = 0;
  int x = 0, y = 0;
  const bool down = g_board.touch().read(x, y);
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
  // The largest pieces first
  void *const arena = allocate(shader3d::Demo::ARENA_BYTES + 8, "arena");
  void *const pool = allocate(POOL_BYTES, "pool");
  if (!g_board.init(STRIP_H)) halt("board init failed");
  for (g2::Graphics2D &g : g_gfx) g.init(allocate(ARENA2D_BYTES, "2D arena"), ARENA2D_BYTES);
  g_demo.addMemory(arena, shader3d::Demo::ARENA_BYTES + 8);
  g_demo.addMemory(pool, POOL_BYTES);
  if (!g_demo.init(W, H, 2)) halt("demo init failed");
  g_main = xTaskGetCurrentTaskHandle();
  if (xTaskCreatePinnedToCore(workerTask, "draw", WORKER_STACK_BYTES, nullptr, 5, &g_worker, 1) != pdPASS) {
    halt("worker task not created");
  }
  std::printf("shader3d %dx%d: pool left %u, heap left %u\n", W, H, (unsigned)g_demo.poolLeft(),
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));

  cyd::Panel &panel = g_board.panel();
  Stats stats;
  stats.since = esp_timer_get_time();
  int cur = 0;
  for (;;) {
    const int64_t t0 = esp_timer_get_time();
    pollTouch(t0);
    g_demo.update((float)(t0 * 1e-6));
    stats.update += esp_timer_get_time() - t0;

    const bool all = g_demo.controlsChanged();
    const int top = all ? 0 : g_demo.pictureY(), bottom = all ? H : top + g_demo.pictureHeight();
    for (int y = top; y < bottom; y += STRIP_H) {
      const int rows = std::min(STRIP_H, bottom - y);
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
