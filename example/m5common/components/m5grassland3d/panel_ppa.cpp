// Strips -> PPA -> the MIPI-DSI framebuffer (M5Stack CoreP4X), after the
// Tab5 output of example/m5common/components/m5demorig/panel_ppa.cpp.
//
// The frame is RGB565 big-endian; the panel is a 480x480 raster, RGB565
// little-endian, scanned out continuously from PSRAM. The PPA scales each
// strip, swaps the bytes and (at rotation 2) turns it by 180 degrees on its
// way into the framebuffer, filling the frame from the bottom up. A frame
// smaller than the panel is centered; the border stays black from init().
//
// This reaches into M5GFX's Panel_DSI (not re-exported by M5GFX.h) for the
// framebuffer, so M5GFX is pinned to the version checked
// (0.3.1, see example/m5corep4x/grassland3d/main/idf_component.yml).

#include <M5GFX.h>
#include <driver/ppa.h>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdio>
#include <cstring>

#include "lgfx/v1/platforms/esp32p4/Panel_DSI.hpp"
#include "panel_out.hpp"

namespace m5grassland3d {

namespace {

// The PPA reads the strip as a bus master, which does not see the CPU's data
// cache, so what was just drawn has to be written back first
void flushForDma(const void *p, size_t bytes) {
  static bool complained = false;
  const esp_err_t err = esp_cache_msync(
      (void *)p, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
  if (err != ESP_OK && !complained) {
    complained = true;
    std::printf("cache msync refused the strip buffer, err %d\n", (int)err);
  }
}

bool IRAM_ATTR onPpaDone(ppa_client_handle_t, ppa_event_data_t *, void *user) {
  auto sem = (SemaphoreHandle_t)user;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(sem, &woken);
  return woken == pdTRUE;
}

class PpaPanelOut : public PanelOut {
 public:
  bool init(m5gfx::M5GFX &gfx, int w, int h, int scale, int stripH, int queues) override {
    if (queues < 1 || queues > QUEUES_MAX) return false;
    queues_ = queues;
    auto *panel = static_cast<lgfx::Panel_DSI *>(gfx.getPanel());
    if (!panel || !panel->config_detail().buffer) {
      std::printf("no DSI panel framebuffer\n");
      return false;
    }
    panelW_ = panel->config().panel_width;
    panelH_ = panel->config().panel_height;
    rotation_ = gfx.getRotation() & 3;
    if ((rotation_ != 0 && rotation_ != 2) || w * scale > panelW_ || h * scale > panelH_) {
      std::printf("unexpected geometry: panel %dx%d, rotation %d, frame %dx%d\n", panelW_,
                  panelH_, rotation_, w, h);
      return false;
    }
    // Panel_DSI::init() pads the rows to 4 bytes, which 16-bit pixels of an
    // even width never need: the framebuffer is a plain raster
    panelFb_ = (uint16_t *)panel->config_detail().buffer;
    panelBytes_ = (uint32_t)panelW_ * panelH_ * 2;
    w_ = w;
    scale_ = scale;
    // Centered; the center stays the center when turned by 180 degrees
    offX_ = (panelW_ - w * scale) / 2;
    offY_ = (panelH_ - h * scale) / 2;

    // A PPA client per queue, each with its own completion semaphore: the
    // PPA serializes the transfers of all clients on the one SRM engine
    const size_t bytes = (size_t)w * stripH * 2;
    for (int q = 0; q < queues_; q++) {
      Queue &qu = q_[q];
      ppa_client_config_t cfg = {};
      cfg.oper_type = PPA_OPERATION_SRM;
      cfg.max_pending_trans_num = 2;
      ppa_client_handle_t ppa = nullptr;
      if (ppa_register_client(&cfg, &ppa) != ESP_OK) {
        std::printf("ppa_register_client failed\n");
        return false;
      }
      qu.ppa = ppa;
      qu.done = xSemaphoreCreateBinary();
      if (!qu.done) return false;
      ppa_event_callbacks_t cbs = {};
      cbs.on_trans_done = onPpaDone;
      if (ppa_client_register_event_callbacks(ppa, &cbs) != ESP_OK) {
        std::printf("ppa callbacks failed\n");
        return false;
      }
      // Internal SRAM, so that the PPA's reads do not share the PSRAM bus
      // with its writes and the DSI's scan-out; aligned to the L2 cache line
      // for the msync
      for (int i = 0; i < 2; i++) {
        buf_[q][i] = (uint16_t *)heap_caps_aligned_alloc(CONFIG_CACHE_L2_CACHE_LINE_SIZE, bytes,
                                                         MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!buf_[q][i]) {
          std::printf("strip buffer (%u bytes) did not fit, largest block %u\n", (unsigned)bytes,
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL |
                                                                 MALLOC_CAP_8BIT));
          return false;
        }
        memset(buf_[q][i], 0, bytes);
      }
    }
    esp_cache_msync(panelFb_, panelBytes_,
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
    return true;
  }

  void submit(int q, int i, int y, int rows) override {
    Queue &qu = q_[q];
    const uint32_t v0 = (uint32_t)y * scale_;
    const uint32_t strip = (uint32_t)rows * scale_;

    ppa_srm_oper_config_t op = {};
    op.in.buffer = buf_[q][i];
    op.in.pic_w = w_;
    op.in.pic_h = rows;
    op.in.block_w = w_;
    op.in.block_h = rows;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

    op.out.buffer = panelFb_;
    op.out.buffer_size = panelBytes_;
    op.out.pic_w = panelW_;
    op.out.pic_h = panelH_;
    op.out.block_offset_x = offX_;
    op.out.block_offset_y = rotation_ == 0 ? offY_ + v0 : (panelH_ - offY_ - v0 - strip);
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

    op.rotation_angle = rotation_ == 0 ? PPA_SRM_ROTATION_ANGLE_0 : PPA_SRM_ROTATION_ANGLE_180;
    op.scale_x = (float)scale_;
    op.scale_y = (float)scale_;
    op.byte_swap = true;
    op.mode = PPA_TRANS_MODE_NON_BLOCKING;
    op.user_data = qu.done;

    flushForDma(buf_[q][i], (size_t)w_ * rows * 2);
    const esp_err_t err = ppa_do_scale_rotate_mirror((ppa_client_handle_t)qu.ppa, &op);
    if (err != ESP_OK) {
      static bool complained = false;
      if (!complained) {
        complained = true;
        std::printf("ppa refused the strip, err %d, y %u\n", (int)err,
                    (unsigned)op.out.block_offset_y);
      }
      return;
    }
    qu.pending = true;
  }

  void drain(int q) override {
    Queue &qu = q_[q];
    if (!qu.pending) return;
    xSemaphoreTake((SemaphoreHandle_t)qu.done, portMAX_DELAY);
    qu.pending = false;
  }

 private:
  struct Queue {
    void *ppa = nullptr;
    void *done = nullptr;
    bool pending = false;
  };
  Queue q_[QUEUES_MAX];
  int queues_ = 1;
  uint16_t *panelFb_ = nullptr;
  uint32_t panelBytes_ = 0;
  int panelW_ = 0, panelH_ = 0, rotation_ = 0;
  int offX_ = 0, offY_ = 0;
  int w_ = 0, scale_ = 1;
};

}  // namespace

PanelOut &panelOut() {
  static PpaPanelOut out;
  return out;
}

}  // namespace m5grassland3d
