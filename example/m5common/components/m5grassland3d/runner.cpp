// The frame loop of grassland3d on M5Stack devices (see m5grassland3d.hpp).

#include "m5grassland3d.hpp"

#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <new>

#include "grassland3d.hpp"
#include "panel_out.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"

namespace m5grassland3d {

namespace g2 = shapoco::gfx2d;

namespace {

constexpr int ARENA2D_BYTES = 16384;  // the overlay's antialiased discs keep edges here
constexpr uint32_t WORKER_STACK_BYTES = 8 * 1024;  // some 3.5 KB are used
constexpr int64_t LOG_INTERVAL_US = 2000000;

grassland3d::Demo *g_demo = nullptr;
int g_w = 0, g_h = 0, g_stripH = 0, g_strips = 0;

g2::Graphics2D g_gfx[2];  // one 2D context per core, each with its own arena

// The strips of the presented frame are drawn by whichever core takes them
// first: core1 from the moment core0 hands the frame over, core0 once it
// has built the next frame. Each core draws into the buffers of its own
// panel queue, so neither waits for the other's pushes.
std::atomic<int> g_nextStrip{0};
int g_cur[2] = {0, 0};  // the buffer each queue draws into next

// What core1 did on the frame: written before it notifies core0, read after
struct CoreWork {
  uint32_t drawUs = 0, drainUs = 0;
  int strips = 0;
};
CoreWork g_work1;
uint32_t g_stageUs[grassland3d::Demo::STAGE_COUNT];  // summed over the log interval

uint32_t clockUs() { return (uint32_t)esp_timer_get_time(); }
TaskHandle_t g_mainTask = nullptr;
TaskHandle_t g_workerTask = nullptr;

// Draw the strips not yet taken with render context ctx (= the core = the
// panel queue), until there are none left
void drawStrips(int ctx, CoreWork &work) {
  PanelOut &out = panelOut();
  g2::Graphics2D &g = g_gfx[ctx];
  for (;;) {
    const int s = g_nextStrip.fetch_add(1, std::memory_order_relaxed);
    if (s >= g_strips) break;
    const int y = s * g_stripH;
    const int rows = std::min(g_stripH, g_h - y);
    const int idx = g_cur[ctx];
    g_cur[ctx] ^= 1;
    // The buffer was last pushed two strips ago, and the drain before the
    // previous strip's submit waited for that
    const int64_t d0 = esp_timer_get_time();
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)g_w, (int16_t)rows, (uint32_t)(g_w * 2),
                 out.buffer(ctx, idx)});
    g_demo->drawBand(ctx, g, y);
    const int64_t d1 = esp_timer_get_time();
    // Only now wait for the previous strip: it went out while this one was
    // drawn
    out.drain(ctx);
    out.submit(ctx, idx, y, rows);
    const int64_t d2 = esp_timer_get_time();
    work.drawUs += (uint32_t)(d1 - d0);
    work.drainUs += (uint32_t)(d2 - d1);
    work.strips++;
  }
}

// While the demo prepares itself: the strips the gauge reaches into, through
// core0's queue (the others stay black)
void showProgress(float progress) {
  PanelOut &out = panelOut();
  for (int s = 0; s < g_strips; s++) {
    const int y = s * g_stripH, rows = std::min(g_stripH, g_h - y);
    out.drain(0);
    g_gfx[0].setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)g_w, (int16_t)rows, (uint32_t)(g_w * 2),
                        out.buffer(0, 0)});
    if (grassland3d::Demo::drawGauge(g_gfx[0], g_w, g_h, y, progress)) out.submit(0, 0, y, rows);
  }
  out.drain(0);
}

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    g_work1 = CoreWork();
    drawStrips(1, g_work1);
    xTaskNotifyGive(g_mainTask);
  }
}

// A big buffer: in PSRAM or in internal RAM, in the other kind if it does
// not fit there
void *allocBig(size_t bytes, bool internal, const char *what) {
  void *p = nullptr;
  for (int i = 0; i < 2 && !p; i++, internal = !internal) {
    p = heap_caps_aligned_alloc(
        16, bytes, (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT);
    if (p) std::printf("%s: %u bytes in %s\n", what, (unsigned)bytes, internal ? "internal RAM" : "PSRAM");
  }
  if (!p) std::printf("%s: %u bytes did not fit\n", what, (unsigned)bytes);
  return p;
}

// The first touch point goes to the demo as its pointer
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
    g_demo->pointerDown(x, y);
  } else if (down) {
    g_demo->pointerMove(x, y);
  } else if (wasDown) {
    g_demo->pointerUp();
  }
  wasDown = down;
}

// Microseconds per frame, averaged over the log interval
struct Stats {
  int frames = 0;
  int64_t updateUs = 0, draw0Us = 0, draw1Us = 0, joinUs = 0, drainUs = 0;
  int64_t strips0 = 0, strips1 = 0;
  int64_t since = 0;
};

void logStats(Stats &s, int64_t now) {
  if (s.frames == 0) return;
  const int n = s.frames;
  const float fps = n * 1e6f / (float)(now - s.since);
  const int fps10 = (int)(fps * 10 + 0.5f);
  const shapoco::gfx3d::Stats st = g_demo->renderer().getStats();
  std::printf(
      "%d.%d fps, us/frame: update %lld, draw core0 %lld (%lld.%lld strips) core1 %lld (%lld.%lld "
      "strips), wait core1 %lld, wait panel %lld | grass %d%%, tris %d (dropped %d), span peak %d/%d "
      "(dropped %d), tri bytes %u/%u\n",
      fps10 / 10, fps10 % 10, s.updateUs / n, s.draw0Us / n, s.strips0 / n,
      (s.strips0 * 10 / n) % 10, s.draw1Us / n, s.strips1 / n, (s.strips1 * 10 / n) % 10,
      s.joinUs / n, s.drainUs / n, (int)(g_demo->grassDetail() * 100 + 0.5f), st.triCount, st.triDropped, st.spanPeak,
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
  g_stripH = std::min(cfg.stripH, g_h);
  g_strips = (g_h + g_stripH - 1) / g_stripH;
  std::printf("grassland3d on %s: frame %dx%d, %d strips of %d rows, two cores\n", cfg.name, g_w,
              g_h, g_strips, g_stripH);
  std::printf("internal RAM free %u, largest block %u; PSRAM free %u\n",
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  // Either large arenas in PSRAM and the small things in internal RAM, or the
  // other way round: where PSRAM is slow (ESP32-S3), the triangles are what
  // gains the most from internal RAM. The arenas come first, before anything
  // else breaks it up.
  const bool internal = cfg.internalArenaBytes > 0;
  const size_t arenaBytes = internal ? cfg.internalArenaBytes : grassland3d::Demo::ARENA_BYTES;
  void *arena = allocBig(arenaBytes, internal, "arena");
  void *arena2 = allocBig(arenaBytes, internal, "arena 2");
  void *pool = allocBig(grassland3d::Demo::POOL_BYTES, false, "pool");
  void *demo = allocBig(sizeof(grassland3d::Demo), !internal, "demo");
  if (!pool || !arena || !arena2 || !demo) halt("out of memory");
  g_demo = new (demo) grassland3d::Demo;

  PanelOut &out = panelOut();
  if (!out.init(M5.Display, g_w, g_h, 1, g_stripH, 2)) halt("panel output failed");
  for (int i = 0; i < 2; i++) {
    void *arena2d = allocBig(ARENA2D_BYTES, !internal, "2D arena");
    if (!arena2d) halt("out of memory");
    g_gfx[i].init(arena2d, ARENA2D_BYTES);
  }

  const int64_t i0 = esp_timer_get_time();
  g_demo->setProgress(showProgress);
  if (!g_demo->init(g_w, g_h, pool, grassland3d::Demo::POOL_BYTES, arena, arenaBytes, 2, arena2,
                   arenaBytes)) {
    halt("scene init failed");
  }
  g_demo->setFrameBudget(cfg.frameBudget);
  g_demo->setClock(clockUs);
  std::printf("scene ready in %lld ms, pool %u / %u bytes\n",
              (esp_timer_get_time() - i0) / 1000, (unsigned)g_demo->poolUsed(),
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
  // The first frame, so that the loop always has a presented frame to draw
  g_demo->update(0.0f);
  g_demo->present();
  // Every turn of the loop draws the presented frame on core1 while core0
  // builds the next one, then core0 joins the drawing; the last strip of
  // each core's queue is still going out when the next frame starts, so its
  // first strip takes the other buffer
  for (;;) {
    const int64_t t0 = esp_timer_get_time();
    g_nextStrip.store(0, std::memory_order_relaxed);
    xTaskNotifyGive(g_workerTask);

    M5.update();
    pollTouch(cfg.touchRotate180);
    g_demo->update((float)(t0 - start) * 1e-6f);
    const int64_t t1 = esp_timer_get_time();
    stats.updateUs += t1 - t0;
    for (int i = 0; i < grassland3d::Demo::STAGE_COUNT; i++) g_stageUs[i] += g_demo->stageUs()[i];

    CoreWork work0;
    drawStrips(0, work0);
    const int64_t t2 = esp_timer_get_time();
    // Core1 may still be on its last strip
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t t3 = esp_timer_get_time();

    stats.draw0Us += work0.drawUs;
    stats.strips0 += work0.strips;
    stats.draw1Us += g_work1.drawUs;
    stats.strips1 += g_work1.strips;
    stats.drainUs += work0.drainUs + g_work1.drainUs;
    stats.joinUs += t3 - t2;
    stats.frames++;
    // Before present(): the renderer's statistics are those of the frame
    // just drawn
    if (t3 - stats.since >= LOG_INTERVAL_US) logStats(stats, t3);

    g_demo->present();
  }
}

}  // namespace m5grassland3d
