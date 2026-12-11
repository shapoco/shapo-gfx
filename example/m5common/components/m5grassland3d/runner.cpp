// The frame loop of grassland3d on M5Stack devices (see m5grassland3d.hpp).

#include "m5grassland3d.hpp"

#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>

#include "grassland3d.hpp"
#include "panel_out.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"

namespace m5grassland3d {

namespace g2 = shapoco::gfx2d;

namespace {

constexpr int ARENA2D_BYTES = 16384;  // the overlay's antialiased discs keep edges here
constexpr uint32_t WORKER_STACK_BYTES = 16 * 1024;
constexpr int64_t LOG_INTERVAL_US = 2000000;

grassland3d::Demo g_demo;
int g_w = 0, g_h = 0;

// One 2D context per core, each with its own arena
g2::Graphics2D g_gfx[2];
alignas(8) uint8_t g_arena2d[2][ARENA2D_BYTES];

// The rows core1 draws: written by core0 before the notification, read by
// core1 after it, and not touched by core0 again until core1 notifies back
struct Job {
  uint16_t *pixels;
  int y, rows;
};
Job g_job;
uint32_t g_workerUs = 0;  // core1 -> core0, likewise
uint32_t g_stageUs[grassland3d::Demo::STAGE_COUNT];  // summed over the log interval

uint32_t clockUs() { return (uint32_t)esp_timer_get_time(); }
TaskHandle_t g_mainTask = nullptr;
TaskHandle_t g_workerTask = nullptr;

void drawRows(int ctx, uint16_t *pixels, int y, int rows) {
  if (rows <= 0) return;
  g2::Graphics2D &g = g_gfx[ctx];
  g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)g_w, (int16_t)rows, (uint32_t)(g_w * 2),
               pixels});
  g_demo.drawBand(ctx, g, y);
}

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t t0 = esp_timer_get_time();
    drawRows(1, g_job.pixels, g_job.y, g_job.rows);
    g_workerUs = (uint32_t)(esp_timer_get_time() - t0);
    xTaskNotifyGive(g_mainTask);
  }
}

// A big buffer: PSRAM first (the L2 cache makes it as fast as internal RAM
// for the renderer), internal RAM if there is none
void *allocBig(size_t bytes, const char *what) {
  void *p = heap_caps_aligned_alloc(8, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  const char *where = "PSRAM";
  if (!p) {
    p = heap_caps_aligned_alloc(8, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    where = "internal RAM";
  }
  if (p) {
    std::printf("%s: %u bytes in %s\n", what, (unsigned)bytes, where);
  } else {
    std::printf("%s: %u bytes did not fit\n", what, (unsigned)bytes);
  }
  return p;
}

// A tap (the first touch point going down) cuts to the next shot
void pollTouch(bool rotate180) {
  static bool wasDown = false;
  bool down = false;
  int x = 0, y = 0;
  if (M5.Touch.getCount() > 0) {
    const auto &d = M5.Touch.getDetail(0);
    if (d.isPressed()) {
      down = true;
      x = d.x;
      y = d.y;
      if (rotate180) {
        x = M5.Display.width() - 1 - x;
        y = M5.Display.height() - 1 - y;
      }
    }
  }
  if (down && !wasDown) {
    g_demo.pointerDown(x, y);
  } else if (down) {
    g_demo.pointerMove(x, y);
  } else if (wasDown) {
    g_demo.pointerUp();
  }
  wasDown = down;
}

// Microseconds per frame, averaged over the log interval
struct Stats {
  int frames = 0;
  int64_t updateUs = 0, draw0Us = 0, draw1Us = 0, joinUs = 0, drainUs = 0;
  int64_t since = 0;
};

void logStats(Stats &s, int64_t now) {
  if (s.frames == 0) return;
  const int n = s.frames;
  const float fps = n * 1e6f / (float)(now - s.since);
  const int fps10 = (int)(fps * 10 + 0.5f);
  const shapoco::gfx3d::Stats st = g_demo.renderer().getStats();
  std::printf(
      "%d.%d fps, us/frame: update %lld, draw core0 %lld core1 %lld, wait core1 %lld, wait panel "
      "%lld | blades %d, tris %d (dropped %d), span peak %d/%d (dropped %d), tri bytes %u/%u\n",
      fps10 / 10, fps10 % 10, s.updateUs / n, s.draw0Us / n, s.draw1Us / n, s.joinUs / n,
      s.drainUs / n, g_demo.bladeCount(), st.triCount, st.triDropped, st.spanPeak,
      st.spanCapacity, st.spanDropped, (unsigned)st.triBytes, (unsigned)st.triBytesTotal);
  std::printf("  update:");
  for (int i = 0; i < grassland3d::Demo::STAGE_COUNT; i++) {
    std::printf(" %s %u", grassland3d::Demo::stageName(i), (unsigned)(g_stageUs[i] / n));
    g_stageUs[i] = 0;
  }
  std::printf("\n");
  s = Stats();
  s.since = now;
}

[[noreturn]] void halt(const char *msg) {
  std::printf("%s\n", msg);
  for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

}  // namespace

void run(const Config &cfg) {
  auto m5cfg = M5.config();
  m5cfg.internal_spk = false;
  m5cfg.internal_mic = false;
  m5cfg.internal_imu = false;
  m5cfg.internal_rtc = false;
  M5.begin(m5cfg);
  M5.Display.setRotation(cfg.rotation);
  M5.Display.setBrightness(200);
  M5.Display.fillScreen(TFT_BLACK);

  g_w = M5.Display.width();
  g_h = M5.Display.height();
  const int stripH = std::min(cfg.stripH, g_h);
  std::printf("grassland3d on %s: frame %dx%d, strips of %d rows, two cores\n", cfg.name, g_w, g_h,
              stripH);
  std::printf("internal RAM free %u, largest block %u; PSRAM free %u\n",
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  PanelOut &out = panelOut();
  if (!out.init(M5.Display, g_w, g_h, 1, stripH)) halt("panel output failed");
  for (int i = 0; i < 2; i++) g_gfx[i].init(g_arena2d[i], ARENA2D_BYTES);

  void *pool = allocBig(grassland3d::Demo::POOL_BYTES, "pool");
  void *arena = allocBig(grassland3d::Demo::ARENA_BYTES, "arena");
  if (!pool || !arena) halt("out of memory");
  const int64_t i0 = esp_timer_get_time();
  if (!g_demo.init(g_w, g_h, pool, grassland3d::Demo::POOL_BYTES, arena,
                   grassland3d::Demo::ARENA_BYTES, 2)) {
    halt("scene init failed");
  }
  g_demo.setFrameBudget(cfg.frameBudget);
  g_demo.setClock(clockUs);
  std::printf("scene ready in %lld ms, pool %u / %u bytes\n",
              (esp_timer_get_time() - i0) / 1000, (unsigned)g_demo.poolUsed(),
              (unsigned)grassland3d::Demo::POOL_BYTES);

  g_mainTask = xTaskGetCurrentTaskHandle();
  // Pinned to the core app_main does not run on (it runs on core0)
  if (xTaskCreatePinnedToCore(workerTask, "grassland3d_draw", WORKER_STACK_BYTES, nullptr, 5,
                              &g_workerTask, 1) != pdPASS) {
    halt("worker task not created");
  }
  std::printf("internal RAM free %u, largest block %u\n",
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));

  const int64_t start = esp_timer_get_time();
  Stats stats;
  stats.since = start;
  // Free running across frames: the last strip of a frame is still going out
  // when the next frame starts, so its first strip takes the other buffer
  int cur = 0;
  for (;;) {
    const int64_t t0 = esp_timer_get_time();
    M5.update();
    pollTouch(cfg.touchRotate180);
    g_demo.update((float)(t0 - start) * 1e-6f);
    const int64_t t1 = esp_timer_get_time();
    stats.updateUs += t1 - t0;
    for (int i = 0; i < grassland3d::Demo::STAGE_COUNT; i++) g_stageUs[i] += g_demo.stageUs()[i];

    for (int y = 0; y < g_h; y += stripH) {
      const int rows = std::min(stripH, g_h - y);
      const int idx = cur;
      cur ^= 1;
      uint16_t *buf = out.buffer(idx);

      // The buffer was last pushed two strips ago, and the drain before the
      // previous strip's submit waited for that
      const int64_t d0 = esp_timer_get_time();
      const int upper = rows / 2;
      g_job = {buf + upper * g_w, y + upper, rows - upper};
      xTaskNotifyGive(g_workerTask);
      drawRows(0, buf, y, upper);
      const int64_t d1 = esp_timer_get_time();
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      stats.draw1Us += g_workerUs;
      const int64_t d2 = esp_timer_get_time();
      // Only now wait for the previous strip: it went out while this one
      // was drawn
      out.drain();
      const int64_t d3 = esp_timer_get_time();
      out.submit(idx, y, rows);

      stats.draw0Us += d1 - d0;
      stats.joinUs += d2 - d1;
      stats.drainUs += d3 - d2;
    }
    g_demo.endFrame();
    stats.frames++;

    const int64_t now = esp_timer_get_time();
    if (now - stats.since >= LOG_INTERVAL_US) logStats(stats, now);
  }
}

}  // namespace m5grassland3d
