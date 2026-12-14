// Strips -> SPI DMA -> the panel (M5Stack CoreS3: ILI9342C 320x240 at
// 40 MHz as M5GFX configures it), after the output of
// example/m5common/components/m5demorig/panel_spi.cpp.
//
// Both queues share the one bus, and M5GFX waits for it by polling, which
// would cost the cores a tenth of their time. So a strip submitted while the
// bus is busy is left in its queue, and a timer set to the end of the transfer
// starts it. The transaction is opened once and never closed: nothing else
// uses the bus.

#include <M5GFX.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdio>
#include <cstring>

#include "panel_out.hpp"

namespace m5grassland3d {

namespace {

class SpiPanelOut : public PanelOut {
 public:
  bool init(m5gfx::M5GFX &gfx, int w, int h, int scale, int stripH, int queues) override {
    if (queues < 1 || queues > QUEUES_MAX) return false;
    if (scale != 1 || w != gfx.width() || h != gfx.height()) {
      std::printf("SPI panel: the frame has to be the size of the panel\n");
      return false;
    }
    gfx_ = &gfx;
    w_ = w;
    lock_ = xSemaphoreCreateMutex();
    if (!lock_) return false;
    const size_t bytes = (size_t)w * stripH * 2;
    constexpr uint32_t CAPS = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
    for (int q = 0; q < queues; q++) {
      for (int i = 0; i < 2; i++) {
        // (16 bytes: the SIMD row kernels of ShapoGFX)
        buf_[q][i] = (uint16_t *)heap_caps_aligned_alloc(16, bytes, CAPS);
        if (!buf_[q][i]) {
          std::printf("strip buffer (%u bytes) did not fit, largest block %u\n", (unsigned)bytes,
                      (unsigned)heap_caps_get_largest_free_block(CAPS));
          return false;
        }
        memset(buf_[q][i], 0, bytes);
      }
    }
    for (int q = 0; q < queues; q++) {
      q_[q].done = xSemaphoreCreateBinary();
      if (!q_[q].done) return false;
    }
    esp_timer_create_args_t args = {};
    args.callback = [](void *self) { ((SpiPanelOut *)self)->onTimer(); };
    args.arg = this;
    args.name = "panel";
    if (esp_timer_create(&args, &timer_) != ESP_OK) return false;
    gfx_->startWrite();
    return true;
  }

  void submit(int q, int i, int y, int rows) override {
    xSemaphoreTake(lock_, portMAX_DELAY);
    Queue &qu = q_[q];
    qu.px = buf_[q][i], qu.y = y, qu.rows = rows;
    qu.pending = true;
    if (active_ < 0) start(q);
    xSemaphoreGive(lock_);
  }

  void drain(int q) override {
    if (!q_[q].pending) return;
    xSemaphoreTake(q_[q].done, portMAX_DELAY);
    q_[q].pending = false;
  }

 private:
  struct Queue {
    const uint16_t *px = nullptr;  // of the strip to be sent, null once it is on its way
    int y = 0, rows = 0;
    bool pending = false;  // submitted and not drained; only its own task looks at it
    SemaphoreHandle_t done = nullptr;
  };

  // With the lock taken and the bus free
  void start(int q) {
    Queue &qu = q_[q];
    // The end coordinates are inclusive
    gfx_->setWindow(0, qu.y, w_ - 1, qu.y + qu.rows - 1);
    gfx_->writePixelsDMA(qu.px, (int32_t)w_ * qu.rows, false);
    qu.px = nullptr;
    active_ = q;
    esp_timer_start_once(timer_, (uint64_t)w_ * qu.rows * 16 / BUS_MHZ);
  }

  void onTimer() {
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (gfx_->dmaBusy()) {
      esp_timer_start_once(timer_, 20);
    } else {
      const int was = active_;
      active_ = -1;
      // The other queue first, if both are waiting
      for (int k = 1; k <= QUEUES_MAX && active_ < 0; k++) {
        const int q = (was + k) % QUEUES_MAX;
        if (q_[q].px) start(q);
      }
      xSemaphoreGive(q_[was].done);
    }
    xSemaphoreGive(lock_);
  }

  static constexpr int BUS_MHZ = 40;
  m5gfx::M5GFX *gfx_ = nullptr;
  SemaphoreHandle_t lock_ = nullptr;
  esp_timer_handle_t timer_ = nullptr;
  Queue q_[QUEUES_MAX];
  int w_ = 0;
  int active_ = -1;  // the queue whose strip is on the bus, -1: none
};

}  // namespace

PanelOut &panelOut() {
  static SpiPanelOut out;
  return out;
}

}  // namespace m5grassland3d
