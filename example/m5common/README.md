# demorig and grassland3d on M5Stack devices

ESP-IDF 5.5 projects that run demorig (the scene of `example/common/demorig/`, also
built for the browser by `example/wasm/demorig/`) and grassland3d
(`example/common/grassland3d/`, `example/wasm/grassland3d/`) on M5Stack devices:

| Project | Device | Frame | Output | Input |
|---|---|---|---|---|
| `example/m5cores3/demorig/` | M5Stack CoreS3 (ESP32-S3) | 320x240 | SPI DMA, 40 MHz | zoom buttons, swipe to scroll |
| `example/m5tab5/demorig/` | M5Stack Tab5 (ESP32-P4) | 640x360 | PPA, scaled x2 into the 1280x720 DSI framebuffer | zoom buttons, swipe to scroll |
| `example/m5corep4x/grassland3d/` | M5Stack CoreP4X (ESP32-P4) | 480x480 | PPA into the 480x480 DSI framebuffer | tap to cut to the next shot |

```sh
cd example/m5cores3/demorig
./build.sh             # ESP-IDF from $IDF_PATH (default ~/esp/esp-idf)
./run.sh [PORT]        # build and flash
./monitor.sh [PORT]    # serial log
```

M5Unified and M5GFX are fetched by the IDF component manager on the first build
(each project's `main/idf_component.yml`; the Tab5 pins M5GFX 0.2.25 and the CoreP4X
M5GFX and M5Unified 0.3.1, because the `panel_ppa.cpp` of each reaches into
`Panel_DSI`; 0.3.1 reports the CoreP4X's touch turned by 180 degrees against the
panel, which `Config::touchRotate180` undoes).

ShapoGFX is the repository itself, which is an ESP-IDF component: the projects
add its root to `EXTRA_COMPONENT_DIRS` and turn GRAY1 and RGB444 off in
`sdkconfig.defaults`.

## Components (`components/`)

- `demorig`: `example/common/demorig/` (the scene, the view, the buttons and the
  frame rate display; ShapoGFX only), built with `DEMORIG_MODEL_HEADER` set to
  `model/rgb_chan_sep.hpp`: one texture per image instead of the atlas, since the
  parts come from flash through the cache and the atlas rows' padding would cost a
  third more cache lines per frame
- `m5demorig`: the front end: `runner.cpp` (M5Unified bring-up, touch, the frame
  loop), `panel_spi.cpp` (ESP32-S3) or `panel_ppa.cpp` (ESP32-P4)
- `grassland3d`: `example/common/grassland3d/` (the whole scene; ShapoGFX only)
- `m5grassland3d` (ESP32-P4 only): its front end: `runner.cpp` (M5Unified bring-up,
  the pool and arena in PSRAM, two render contexts, touch, the frame loop and the
  stage timers of the log) and `panel_ppa.cpp` (the Tab5's PPA output generalized to
  rotation 0 or 2 and a frame centered in the panel; demorig's copy is untouched)

## Frame loop

A frame is drawn in strips of 60 rows (40 for grassland3d). The upper half of a
strip is drawn by core0 and the lower half by a task on core1 at the same time,
into one of two strip buffers in internal RAM; while the next strip is drawn into
the other buffer, the previous one goes out to the panel. The last strip of a
frame stays in flight while the next frame is updated. grassland3d gives each core
its own render context (`Config::renderContexts = 2`) and passes the frame time to
the scene, which adapts the density of the grass tufts to `Config::frameBudget`
(1/20 s on the CoreP4X).

The serial log shows, every 2 seconds, the frame rate, the zoom and the time per
frame spent updating the scene, drawing on each core, waiting for core1 and
waiting for the panel. `idf.py -DM5DEMORIG_DUAL_CORE=0 build` draws on core0
alone for comparison (`-DM5DEMORIG_DUAL_CORE=1` switches back).

Sending a whole frame takes about 31 ms on the CoreS3 (SPI at 40 MHz), which caps
it at about 32 fps. Measured at zoom 1 (2026-09-27): CoreS3 24 fps, Tab5 42 fps
with the per-image textures (Tab5 was 30 fps with the atlas, whose footprint does
not fit its 256 KB L2 cache while the dense textures do; the CoreS3's 64 KB cache
holds neither, so it did not change). Whether the parts fit the cache matters as
much as the drawing instructions: they are read once per frame, from flash when
they do not fit. `dbones2cpp --out-format auto` (the parts that are translucent
only along their edges copied with a key color instead of blended) gave 27 and
56 fps but hard edges, and is not used; see docsrc/tools/dbones2cpp.rst.

grassland3d on the CoreP4X (2026-12-12, 400 MHz, PSRAM HEX 200 MHz with XIP, QIO
flash at 80 MHz, 256 KB L2 cache): the scene update takes 14 to 23 ms and the
drawing 11 to 23 ms per core; 30 to 39 fps in most shots, 21 to 28 fps in those with
trees or rocks near enough to be drawn as meshes or with the cubes filling the
frame. The log prints, every 2 seconds,
the frame rate, the time per frame (update, each core's drawing, the waits), the
triangle, tuft and span counts and the time of each stage of the update (animation,
environment map, sky, terrain, water, flora, grass, cubes, butterflies, sort). Per-span
overhead dominates the drawing: the grass tufts, the flowers (a few hundred small
cards, triangles and points) and the cloud and sky quads cost more than the textured terrain, whose spans take the
rasterizer's copy path (white unlit vertices, texture in the target's format). Of
the update, the refill of the cubes' 128 x 128 sphere map (every other row per
frame) takes about 3.5 ms, the terrain recoloring and the grass 3 to 4 ms each.
