// demo3d on the Cheap Yellow Display (ESP32, 320 x 240 in landscape,
// resistive touch)
//
// The picture goes to the panel as a stream of short strips: a ring of
// STRIPS buffers of STRIP_H rows (shapoco::gfx2d::StripQueue). Each core
// takes the next rows of the frame with a free buffer, draws them and hands
// them back, and the queue sends them in order while the cores draw on. A
// touch goes on to the next scene.
//
// What the demo keeps in RAM is the renderer's arena (Demo::ARENA_BYTES) and
// the ring, 41 KB; the scenes' meshes and textures are read from flash.

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdio>

#include "cyd_board.hpp"
#include "demo3d.hpp"

namespace g2 = shapoco::gfx2d;

namespace {

constexpr int W = cyd::Panel::HEIGHT, H = cyd::Panel::WIDTH;  // landscape
// The ring: 8 strips of 8 rows, 64 rows of the picture. What it holds is how
// far the cores may draw ahead of the transfer where the picture is quick to
// draw, and how much of a frame goes out while the next is built: with less
// the cores wait for the panel (4 strips of 4 rows, 10 KB: 2 to 13% slower),
// with these the frame rate is that of two strips of 80 rows (102 KB)
constexpr int STRIP_H = 8, STRIPS = 8;
constexpr uint32_t WORKER_STACK_BYTES = 8 * 1024;
// A resistive panel loses a finger for moments: off the screen for this long
// is a release
constexpr int64_t RELEASE_US = 80000;
constexpr int64_t LOG_INTERVAL_US = 2000000;

cyd::Board g_board;
demo3d::Demo g_demo;
g2::Graphics2D g_gfx[2];

int64_t g_workerUs = 0;
TaskHandle_t g_main = nullptr, g_worker = nullptr;

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t t0 = esp_timer_get_time();
    g_demo.drawStream(g_gfx[1], 1);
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
  int64_t since = 0, update = 0, draw = 0, join = 0;
};

void log(Stats &s, int64_t now) {
  const float fps = s.frames * 1e6f / (float)(now - s.since);
  const auto &r = g_demo.stats();
  // (the time the cores draw includes what they wait for a free strip)
  std::printf("%s: %.1f fps; us per frame: update %d, draw %d + %d, wait for core 1 %d; "
              "arena %u / %u, %d triangles, spans %d / %d, dropped %d + %d\n",
              g_demo.sceneName(), fps, (int)(s.update / s.frames), (int)(s.draw / s.frames),
              (int)(g_workerUs / s.frames), (int)(s.join / s.frames),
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
  if (!g_board.init(STRIP_H, true, STRIPS)) halt("board init failed");
  if (!g_demo.init(W, H, arena, demo3d::Demo::ARENA_BYTES, 2)) halt("demo init failed");
  g_main = xTaskGetCurrentTaskHandle();
  if (xTaskCreatePinnedToCore(workerTask, "draw", WORKER_STACK_BYTES, nullptr, 5, &g_worker, 1) != pdPASS) {
    halt("worker task not created");
  }
  std::printf("demo3d %dx%d: heap left %u, largest block %u\n", W, H,
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));

  g2::StripQueue &queue = g_board.panel().queue();
  Stats stats;
  stats.since = esp_timer_get_time();
  for (;;) {
    const int64_t t0 = esp_timer_get_time();
    pollTouch(t0);
    g_demo.update((float)(t0 * 1e-6));
    const int64_t d0 = esp_timer_get_time();
    stats.update += d0 - t0;

    // Both cores draw strips until the frame has none left; its last ones go
    // out while the next frame is built
    g_demo.beginStream(queue);
    xTaskNotifyGive(g_worker);
    g_demo.drawStream(g_gfx[0], 0);
    const int64_t d1 = esp_timer_get_time();
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t now = esp_timer_get_time();
    stats.draw += d1 - d0, stats.join += now - d1;
    stats.frames++;
    if (now - stats.since >= LOG_INTERVAL_US) log(stats, now);
  }
}
