# demorig and grassland3d on M5Stack devices

ESP-IDF 5.5 projects that run demorig (the scene of `example/common/demorig/`, also
built for the browser by `example/wasm/demorig/`) and grassland3d
(`example/common/grassland3d/`, `example/wasm/grassland3d/`) on M5Stack devices:

| Project | Device | Frame | Output | Input |
|---|---|---|---|---|
| `example/m5cores3/demorig/` | M5Stack CoreS3 (ESP32-S3) | 320x240 | SPI DMA, 40 MHz | zoom buttons, swipe to scroll |
| `example/m5tab5/demorig/` | M5Stack Tab5 (ESP32-P4) | 640x360 | PPA, scaled x2 into the 1280x720 DSI framebuffer | zoom buttons, swipe to scroll |
| `example/m5cores3/grassland3d/` | M5Stack CoreS3 (ESP32-S3) | 320x240 | SPI DMA, 40 MHz | touch takes the camera |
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
- `m5grassland3d`: its front end: `runner.cpp` (M5Unified bring-up,
  the pool in PSRAM and the arenas there or in internal RAM, two render contexts, touch, the frame loop and the
  stage timers of the log), `panel_spi.cpp` (ESP32-S3: both cores' strips over the one
  bus) and `panel_ppa.cpp` (the Tab5's PPA output generalized to
  rotation 0 or 2 and a frame centered in the panel; demorig's copy is untouched)

## Frame loop

demorig draws a frame in strips of 60 rows. The upper half of a strip is drawn by
core0 and the lower half by a task on core1 at the same time, into one of two strip
buffers in internal RAM; while the next strip is drawn into the other buffer, the
previous one goes out to the panel. The last strip of a frame stays in flight while
the next frame is updated.

grassland3d pipelines the update with the drawing instead: the scene is kept in two
copies (`Demo::init()` takes a second renderer arena), and while core1 draws the
frame presented, core0 updates and sorts the next one, then joins the drawing. The
strips (40 rows) are taken by whichever core is free (an atomic strip counter), each
core drawing into one of its own two buffers while its previous strip goes out
through the PPA on its own queue, so the cores never wait for each other's pushes.
The picture shows a touch one frame later than without the pipeline. Each core has
its own render context (`Config::renderContexts = 2`), and the frame time goes to
the scene, which adapts the number of layers of the grass to `Config::frameBudget`
(1/20 s on the CoreP4X).

The serial log of grassland3d shows, every 2 seconds, the frame rate and the time
per frame spent updating the scene, drawing on each core (with the strips each one
drew), waiting for core1 to finish its last strip and waiting for the panel, then
the detail of the grass, the triangle and span counts and the time of each stage of the update.
Before the pipeline (2026-12-12, 400 MHz, PSRAM HEX 200 MHz with XIP, QIO flash at
80 MHz, 256 KB L2 cache) the update took 12 to 22 ms with core1 idle and the
drawing 11 to 25 ms per core: 26 to 38 fps in most shots, 21 to 22 in those with
trees or rocks near enough to be drawn as meshes or with the cubes filling the
frame. With it the frame takes about the update plus the strips core0 draws after
it: 36 to 49 fps in most shots, 29 to 30 in the heavy ones, core1 drawing 8 to 10
of the 12 strips (18 to 35 ms) and core0 2 to 4 (4 to 11 ms). The update is now the
limit in most shots.

demorig's serial log shows, every 2 seconds, the frame rate, the zoom and the time
per frame spent updating the scene, drawing on each core, waiting for core1 and
waiting for the panel. `idf.py -DM5DEMORIG_DUAL_CORE=0 build` draws on core0
alone for comparison (`-DM5DEMORIG_DUAL_CORE=1` switches back).

Sending a whole frame takes about 31 ms on the CoreS3 (SPI at 40 MHz), which caps
it at about 32 fps. Measured at zoom 1 (2026-09-27), all parts in ARGB4444: CoreS3 24 fps, Tab5 42 fps
with the per-image textures (Tab5 was 30 fps with the atlas, whose footprint does
not fit its 256 KB L2 cache while the dense textures do; the CoreS3's 64 KB cache
holds neither, so it did not change). Whether the parts fit the cache matters as
much as the drawing instructions: they are read once per frame, from flash when
they do not fit. `dbones2cpp --out-format auto` (the parts that are translucent
only along their edges copied with a key color instead of blended) gave 27 and
56 fps at the cost of hard edges on those parts, and is used by demorig; see
docsrc/tools/dbones2cpp.rst.

Where grassland3d's time goes on the CoreP4X: the grass, which a span shader draws by
following the ray of each pair of pixels through the layers of a height map, takes about
120 cycles per pixel, a third of which is what it evaluates every 32 pixels: 32 ms of
drawing, shared by the cores, where it fills 45% of the picture, 51 ms at 75%. That gives 27 to
30 fps in ordinary views, 25 where grass fills the picture and 22 to 30 with trees near (measured 2026-12-13; the numbers above are from before). Of the update, the vertex stage of the scene (about 1000 to 1800 triangles)
is half, the terrain 3 to 4 ms (the cubes' environment map is a
world-space map traced once at start-up, so nothing is refilled per frame). The water is
painted by a span shader (no read-back), which takes 1 to 5 ms of the update for its
rows and the land it mirrors, and up to 70 ms of drawing, shared by the cores, where it
fills the picture: 22 fps then, 30 to 39 where it takes about half of it or less
(measured 2026-12-13).

On the CoreS3 grassland3d runs at 20 to 32 fps: 20 to 26 where the ground or trees
fill the picture (measured 2026-12-14), after 7 s of tracing the environment map. What
mattered the most:

- A terrain of a quarter of the triangles (`GRASSLAND3D_TERRAIN_CELLS=8`). Small triangles
  cost more than their setup: they cut the rows of the grass into short spans, and
  what its shader prepares per span outweighed the marching. Fewer layers of grass
  gained next to nothing.
- The triangles in internal RAM (`Config::internalArenaBytes`, two arenas of 96 KB), for
  which the scene's state goes to PSRAM. With the arenas in the quad PSRAM, sorting
  1100 triangles alone took 12 ms, and 0.4 ms now.
- The shader of the grass and the scanline loop of the renderer in internal RAM
  (`GRASSLAND3D_HOT_ATTR`, `SHAPOGFX3D_HOT_ATTR`): 9%. About 35 KB of internal RAM are left.
- No library calls for `fmax()`, `fmin()` and `floor()`, which the FPU has no
  instructions for (the compiler options in `components/grassland3d/CMakeLists.txt`).
- No polling for the end of a transfer: a timer starts the next one (`panel_spi.cpp`).
- On pictures of less than 320 rows, rocks and trees turn into cards nearer.
