Performance Tuning
################################################################################

This page lists what to try when a program is too slow or runs out of memory, grouped by symptom.
Each measure is explained in a sentence or two; follow the links for the details.
The figures were measured with the samples (:doc:`samples`) and are examples only: the effect depends on the content and the target.

Finding the Bottleneck
================================================================================

- **Split the frame time** into scene update, drawing per core, and waiting for the panel transfer before changing anything.
  The board layers of the starters and demos in sgfx-examples log these every few seconds (:doc:`samples`).
- **Know the transfer limit.** A 320x240 frame takes about 31 ms over SPI at 40 MHz (M5Stack CoreS3: at most about 32 fps)
  and 19.7 ms at 62.5 MHz (RP2350-Touch-LCD-2: about 50 fps). Near that limit, faster drawing no longer shows in the frame rate.
- **Measure on the device**, with the camera held on the scenes that matter and a few frames each.
  Instruction counts on a PC do not show flash cache misses, which often dominate on microcontrollers.
- **3D: compare with SgfxBench**, which gives the triangle and pixel rates of four boards for a simple scene ("Benchmark" in :doc:`samples`).
  Compare with the triangles nearest in size: on the CoreS3, flat ones reach 41, 70 and 103 thousand per second at 600, 150 and 38 pixels each.
  A scene far below them is likely held back by something other than the renderer's basic speed.
- **3D: check** ``getStats()`` **first.** Dropped triangles (``triDropped``) and spans (``spanDropped``) mean the arena is too small,
  not that the renderer is slow ("Checking Statistics" in :doc:`gfx3d/graphics3d`).

Common to 2D and 3D
================================================================================

The frame rate is capped by the panel transfer
--------------------------------------------------------------------------------

- **Draw in strips and transfer by DMA.** Draw the next strip into a second buffer while the previous one is sent,
  so drawing and transfer overlap (all device samples do this; "Rendering Flow" in :doc:`gfx3d/concepts`).
- **Make the strips taller.** Fewer strips leave less of the frame's transfer to wait for at the end and fewer per-call overheads.
  demo3d gained 1-10% on the RP2350 (40 → 80 rows) and 4-12% on the CYD (24 → 80 rows), with the renderer's arena reduced to 104 KB to make room
  (:doc:`samples`).
- **Keep a strip within what the driver sends in one go.** M5GFX's ``writePixelsDMA`` splits transfers at 32 KB and busy-waits for the first part:
  80-row strips of 320 RGB565 pixels waited about 5 ms per frame on the CoreS3. 64 rows (32 KB) removed the wait, but more strips cost drawing time,
  so it gained only in some scenes.
- **A ring of short strips can match two tall ones.** What matters is how many rows the buffers hold together, not the height of one:
  demo3d on the CYD runs through a ``StripQueue`` of 8 strips of 8 rows (41 KB) at -1 to +3% of two 80-row strips (102 KB),
  on the RP2350 at -0.3 to +6% (40 KB against 100 KB).
  Below that the cores wait for the panel where the picture is quick to draw (sky) and less of the frame goes out during the next update:
  4 strips of 4 rows (10 KB) cost 2 to 13% on the CYD and 3 to 14% on the RP2350 (:doc:`gfx2d/strip_queue`).
- **Do not make strips shorter than 4 rows.** Every strip is a transfer of its own (about 18 µs with ESP-IDF's ``spi_master``; a 320x240 frame takes
  31.3 ms to send in 8-row strips, 35.1 ms in 1-row strips) and a ``render()`` call of its own, whose fixed part is a pass over all primitives:
  8-row strips ran about 3% faster than 4-row strips, 2-row strips 4 to 19% slower than two 80-row strips.
- **Send only what changed.** shader3d draws and sends only a fixed square around its model (columns as well as rows; the board narrows its strips and
  the panel's window to it) and redraws its buttons only when the selection changes. Against the whole 320x240 screen in every frame the water went from
  21.8 to 28.2 fps on the CoreS3, 20.1 to 27.2 on the CYD and 24.1 to 33.2 on the RP2350; without a model the CoreS3 went from 28.3 (the SPI cap) to 81.5 fps.
  Where the shading is the limit it gains little (the CoreP4X's water: 12.6 → 12.2 fps, within the noise).

Drawing is slow on an ESP32 with code and data in flash
--------------------------------------------------------------------------------

On ESP32-family chips, code, textures and other constant data are read from flash through a small cache, and the misses often cost more than the pixel loops.

- **Read the flash in QIO mode** (``CONFIG_ESPTOOLPY_FLASHMODE_QIO=y``). The ESP-IDF default (DIO) reads with half the bandwidth.
  A 2D game on the CoreS3: drawing 25.5 → 16.9 ms per frame; on the M5Stack Tab5: 36.6 → 44.0 fps.
  An existing ``sdkconfig`` overrides changes to ``sdkconfig.defaults``; delete it after changing the defaults.
- **ESP32-S3: enlarge the instruction cache to 32 KB** (``CONFIG_ESP32S3_INSTRUCTION_CACHE_32KB=y``, uses 16 KB more internal RAM).
  The same game: 16.9 → 13.2 ms.
- **ESP32-P4: execute from PSRAM** (``CONFIG_SPIRAM_XIP_FROM_PSRAM=y``). Code and constant data are copied to PSRAM, which is read through the 256 KB L2 cache.
  Tab5: 44.0 → 52.8 fps.
- **Run the hot code from internal RAM** (IRAM on the ESP32, through a linker fragment). On the CYD (ESP32, 32 KB flash cache), the renderer and scene code in flash
  competed with the textures for the cache and cost a third of the frame rate (``demo/demo3d/cyd/main/linker.lf`` of sgfx-examples, :doc:`samples`).
  Place only what runs per pixel or per span: putting a whole source file of shaders in IRAM was about 10% slower than placing the shader functions and their tables.
- **IRAM is full: leave in flash what runs once a frame or less** (entries with the scheme ``default`` for single functions in the linker fragment). On the CYD,
  ``start()`` and ``build()`` of demo3d's scenes and ``init()`` / ``deinit()`` of the renderer freed 6 KB, room for the larger triangle setup of 1.36.1:
  the scene build took 9 to 12 ms with 1.34.0, 7 to 10 ms with 1.36.2 and these functions in flash (three scenes).
- **Suspect cache conflicts when a loop is inexplicably slow after an unrelated change.** One shader of shader3d ran at 3.5 fps instead of 25
  because its code and its tables fell on the same lines of the 2-way cache; placing them in internal RAM fixed it.

Drawing is slow on an RP2040 / RP2350 with code and data in flash
--------------------------------------------------------------------------------

- **Put the rasterization side in RAM** with ``SHAPOGFX3D_HOT_ATTR`` and ``SHAPOGFX3D_HOT_INSTANTIATE=1``, or place whole objects in RAM by the linker script.
  An earlier version of demo3d on the RP2350 went from 31 to 41.7 fps by running the renderer's code from RAM (scene build 12.3 → 5.4 ms; "Platform-specific settings" in
  :doc:`intro/getting_started`, `Placing the rasterization side <https://github.com/shapoco/shapo-gfx/blob/main/spec/12_rendering_pipeline.md#placing-the-rasterization-side>`__).
  On the RP2040 the scene build is the larger part: demo3d on the PicoSystem (``demo/demo3d/picosystem`` of sgfx-examples) built its scenes in 80 to 150 ms
  with only the span loops in RAM, and in 55 to 75 ms with all of ``gfx3d.cpp`` (63 KB more, paid for by a smaller arena and strip ring); 4.6-7.7 → 6.9-10.8 fps
  (measured with float shaders; 11 to 16 fps since they compute in ``scalar``, see below).
  The XIP cache hit 93-98% of its reads before and 98-99% after.
  From flash the speed also depends on where the linker puts the code: the same scene build took 9.3 ms in one version and 15.7 ms in the next,
  whose build code was the same (an example of sgfx-arduino on the RP2350, everything in flash).
  ``PICO_FLOAT_IN_RAM=1`` (the SDK's soft float wrappers, for float shaders) added about 3% more.
- **Copy small, often read textures and meshes to RAM.** Everything in flash is read through the 16 KB XIP cache;
  in demo3d, a texture read for every pixel took a quarter of the frame until the scenes' data moved to RAM (:doc:`samples`).
  Count the heap that is left, though: the arowana tank's 115 KB of constant data in RAM left 40 KB of heap on the RP2350,
  the two 50 KB strip buffers no longer fit, and the board reset over and over (the runner waits for the watchdog when they do not).
  Kept in flash, with only its code in RAM, the scene still runs at 31 to 35 fps, so measure before moving data that is read per vertex or rarely.
- **Let objects that are never used at the same time share storage.** demo3d constructs only the scene shown, in one block for all of them,
  instead of keeping four scene objects (up to 25 KB each) alive: 15 KB of RAM back on the RP2350.
- **Disable unused output formats** when the code runs from RAM: each 3D output format is about 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) of pixel loops
  (``SHAPOGFX_FORMAT_*``, :doc:`intro/getting_started`).

One core does all the work
--------------------------------------------------------------------------------

- **Draw on both cores.** 2D: each core draws its own part of the strip with its own ``Graphics2D`` (demorig).
  3D: ``Config::renderContexts = 2`` and one ``render()`` per core ("Example: Dual Core" in :doc:`gfx3d/graphics3d`).
- **Take rows in turns when the load is uneven.** A fixed split leaves one core waiting when the model fills one half more than the other.
  shader3d on the RP2350: halves 27.6 fps (core 1 waiting 5.4 ms), 4-row turns 29.3 fps.
- For 3D, see also "Pipeline the update and the drawing" under :ref:`perf-3d-update`.

Slow on a core without an FPU
--------------------------------------------------------------------------------

On the Cortex-M0+ / M3, the ESP8266 and the RP2350 in RISC-V mode, every float operation is a library call of 50 to 100 cycles.

- **2D:** ``SHAPOGFX2D_FIXED_POINT`` (automatically 1 without an FPU) does the setup of transformed images and the matrices of ``rig`` in fixed point.
  A frame of rig drawing: 10.0M → 2.1M instructions on a Cortex-M3 (:doc:`intro/getting_started`, "Performance Guide" in :doc:`gfx2d/rig`).
- **3D:** ``SHAPOGFX3D_FIXED_POINT=1`` makes the vertex stage and the triangle setup integer; the API stays float
  (`Fixed-point vertex stage <https://github.com/shapoco/shapo-gfx/blob/main/spec/12_rendering_pipeline.md#fixed-point-vertex-stage-shapogfx3d_fixed_point>`__).
  Vertex shaders compute in ``scalar``, which is 16.16 fixed point in that build, so they join the integer stage without a conversion:
  write constants as ``0.3_s`` and keep float out of them (uniforms converted once per frame). The demo3d scene builds take 0.37 to 0.65 times the instructions
  on the RP2040, 6.9 → 7.9 to 8.9 → 13.7 fps on the PicoSystem (:ref:`shader-scalar`).
- **Span shaders: no float per pixel or per run.** A span shader that turns ``SpanArgs`` values into float computes with library calls for every knot it
  evaluates. Written in ``scalar`` instead (``scalar::fromRaw(a.u)`` is the 16.16 value as it is), the same source stays float on cores with an FPU and
  becomes integer here. The window sill of demo3d's plant scene (sunlight and shadows by formulas, every 8 pixels) took 30% of a core, 23% of it in the float
  library: the scene went from 7.9 to 11.9 fps on the PicoSystem, the city scene (reflections on the wet road) from 9.1 to 11.9.
  Where 16.16 is not enough, use integers of your own: 24-bit weights for a perspective correction, a 64-bit product for a distance beyond the range,
  and a bounding box in integers instead of a quadratic in float to clip a span to a disc.
- **The scene's own float code is next.** Each matrix product is 112 float operations (about 9000 instructions on a Cortex-M0+), ``sinf()`` / ``cosf()`` thousands.
  Write a chain of rotations, a translation and a scale out as one matrix instead of multiplying four (the leaves of the plant scene: update 56.6 → 41.2 ms
  together with the library changes below), use an approximation where 0.001 is enough, and take divisions out of per-particle loops.
- The library keeps its own float out of the way in this build: ``translate()`` / ``scale()`` / ``rotate()`` / ``transform()`` skip the products by 0 and 1 of a
  general 4 x 4 product (in every build, with the same result), a float becomes fixed point from its bits (about 25 instructions instead of 300),
  the parallel light is taken to model space once per matrix instead of once per primitive, and lines and points use the material colors converted for
  the primitive. Scene builds of demo3d: 0.74 (plant) to 0.97 (snowy mountain) times the instructions.
- **Not on a core with an FPU.** There a float operation is one instruction and the 64-bit products of the fixed-point stage are the slower ones:
  demo3d on the CYD (ESP32, single-precision FPU) with ``SHAPOGFX3D_FIXED_POINT=1`` built its scenes in 17 to 21 ms instead of 11 to 14,
  19.3-26.3 → 16.1-22.0 fps, with 10 KB more code in IRAM. Keep the default float build there.
- ``SHAPOGFX_ARCH_SPLIT_MUL64`` (automatic on Cortex-M0/M0+ and the ESP8266) builds 64-bit products without a library call.
- **ESP8266:** ``SHAPOGFX_ARCH_WORD_LOADS`` (automatic) reads source pixels, bitmaps and glyphs from flash as 32-bit words; 8 and 16-bit loads from flash
  trap and are emulated (about 0.9 µs versus 0.09 µs).
  (`Word loads <https://github.com/shapoco/shapo-gfx/blob/main/spec/02_architecture_layer.md#word-loads-shapogfx_arch_word_loads>`__).

The application's own code is slow
--------------------------------------------------------------------------------

- **Wrap time-driven arguments of** ``sinf()`` **/** ``cosf()``. newlib's ``sinf()`` on the ESP32-P4 takes about 210 cycles up to \|x\| ≈ 200 and about 2400 above;
  wrapping the argument saved 2.5 ms per frame in grassland3d. Tables (as ``rig`` uses) are cheaper still.
- **Avoid library calls in per-pixel code.** ``fmaxf()`` / ``fminf()`` / ``floorf()`` can be library calls (they were on the ESP32 and the ESP32-S3),
  and ``memcpy()`` is a ROM call in ESP-IDF builds. Write them inline; on the ESP32, approximate reciprocals and square roots with a couple of Newton steps
  (shader3d).
- **Spread expensive updates over frames.** grassland3d refills its sphere map every other row per frame (14.8 → 3.5 ms) and redraws cached tree crowns
  4096 texels per frame.
- **Keep small value types register-friendly on the Cortex-M0+.** A wrapper such as ``gfx2d::fixed<T, S>`` compiles to the integer code written by hand
  (a scene build of demo3d on the RP2040: within 0.1 % in instructions), but what is built from it may not:

  - A struct holding an array (``int32_t v[3]``), zero-initialized or returned per vertex, became calls of ``memset()`` / ``memcpy()`` at ``-O3``
    (+2 % of a scene build). Separate members (``x, y, z``) stay in registers.
  - Three or four words are passed in registers by value, but through memory by ``const &`` (7 instructions per call).
  - ``std::max({a, b, c})`` on a wrapper type cost 8 instructions more than on its raw integers; compare the raw values in hot code.
- **Float divisions on the ESP32 and the ESP32-S3.** GCC calls a function (``__divsf3()``, in the ROM of the ESP32-S3) for each ``/`` on a ``float``: some 25 instructions,
  the call, and saving the FPU registers in use around it. Multiply by a reciprocal computed once where a divisor repeats, and keep divisions out of inner loops.
  Writing the same instructions inline (``src/gfx3d/arch/fpu.hpp``) took 3 to 5% off building a scene on the CoreS3, about 90 cycles for the four divisions of a triangle, with identical results.
- **Counting leading zeros on the ESP32-P4.** Its cores have no instruction for it, so ``__builtin_clz()`` calls ``__clzsi2()``: with two calls per textured span about 7% of
  ``render()`` in SgfxBench. The exponent of the number converted to ``float`` gives the same in two instructions (``clz32()`` in ``src/gfx3d/arch/fpu.hpp``).

The code does not fit
--------------------------------------------------------------------------------

- **Disable what you do not use.** Pixel formats (``SHAPOGFX_FORMAT_*``), the 2D transform (``SHAPOGFX2D_TRANSFORM=0``), blending, color key, antialiasing, rig, and the 3D features (``SHAPOGFX3D_TEXTURE`` etc.).
  The API stays, so the application compiles unchanged (:doc:`intro/getting_started`, "Optional Features" in :doc:`gfx3d/concepts`).
- Code that is not called is not linked: the silhouette, vector, rig and shader code cost nothing in programs that do not use them
  ("Code Size and Performance Guide" in :doc:`gfx2d/vg`).

gfx2d
================================================================================

Sprites and images are slow
--------------------------------------------------------------------------------

Image drawing costs about "pixels walked × cost per pixel". Counted on x86-64 for rotated drawing: about 25 instructions for a transparent pixel,
50 for an opaque one and 70 for a translucent one (ARGB4444), about 20 for a key-colored copy.

- **Use a key color instead of alpha.** An RGB565 image with a color key is copied instead of blended.
  demorig's character: −30% instructions per frame (CoreS3 24 → 27 fps, Tab5 42 → 56 fps), at the cost of hard edges.
  ``img2cpp --out-key``, ``dbones2cpp --out-format auto`` (key color only for images whose translucency is limited to their edges)
  ("Choosing Options for Performance" in :doc:`tools/dbones2cpp`, "Blending and color key" in :doc:`gfx2d/graphics2d`).
- **Store images in the target's format.** An unscaled, untransformed image of the target's 16-bit format, drawn without blending, is copied with ``memcpy`` per row;
  other combinations convert each pixel ("Images" in :doc:`gfx2d/graphics2d`).
- **Use the simplest transform.** Translation draws like no transform, scaling stays an axis-aligned DDA, and only rotation or shear steps through the source per pixel
  ("Transform matrix" in :doc:`gfx2d/graphics2d`). Reset the transform for sprites that are not rotated.
- **Skip transparent margins** with the polygon overload of ``drawImage()``: only the inside of a convex polygon around the opaque part is scanned.
  ``dbones2cpp --hull`` (default) makes the polygons for rig parts: −5.5% at 320x240, −10% at 2x zoom.
  On cores without an FPU the polygon's per-row bounds can cost more than they save (on a Cortex-M3, demorig's character took 2.10M instructions
  with polygons and 1.79M without); measure there
  ("Margin Reduction" in :doc:`tools/dbones2cpp`).
- **Give rotated 16-bit images a power-of-two stride on the RP2040 / RP2350** (16, 32, 64 pixels wide, or an atlas) so that ``SHAPOGFX2D_RP2_INTERP``
  looks up their pixels with the interpolator (:doc:`intro/getting_started`).
- **Leave antialiasing off for images.** With ``setAntialias(true)`` transformed images are sampled bilinearly, 5 to 7 times the cost of a plain blit;
  a demorig frame costs about 7 times as much. The flag is part of the state, so it can be on for shapes and off for images (:doc:`gfx2d/vg`).
- **ESP32-S3 / P4:** keep ``SHAPOGFX_PIE`` on (default). Fills, blends, ARGB4444 sprites and masks run at 1/3 to 1/7 of the cycles per pixel
  (`PIE SIMD kernels <https://github.com/shapoco/shapo-gfx/blob/main/spec/02_architecture_layer.md#pie-simd-kernels-shapogfx_pie>`__).
  Key-colored affine copies are not vectorized, so this does not speed up rig parts.

Images in flash are slow on the device
--------------------------------------------------------------------------------

- **Make the images drawn per frame fit the cache.** Each image is read once per frame; if their total exceeds the cache in front of flash,
  all of it is read from flash again every frame. On the Tab5 (256 KB L2), demorig ran at 30 fps with 321 KB of atlas rows and at 42 fps with 216 KB of
  per-image textures (``dbones2cpp --atlas-width 0``). On the CoreS3 (64 KB cache) neither fits and nothing changed.
  The order of the images in flash does not matter; padding at the row ends does.
- **Shrink the images:** ``--scale`` (area), ``--fit-rotate`` (margins of diagonal parts, atlas −13%) and ``--atlas-width 0`` (row padding)
  ("Choosing Options for Performance" in :doc:`tools/dbones2cpp`, "Performance Guide" in :doc:`gfx2d/rig`).

The pictures do not fit in flash
--------------------------------------------------------------------------------

- **Store them compressed and expand them into RAM** (``img2cpp --compress``, ``decompress()``; "Compressed images" in :doc:`gfx2d/surface`).
  The pixels are stored as a DEFLATE stream and expanded once, so drawing costs nothing extra, but each picture in use takes its full size in RAM.
  Ten 480x480 RGB565 backgrounds rendered by a ray tracer (460.8 KB each) shrank to 18-42% of their size. Expanding one took 109-256 ms on the
  CoreS3 (ESP32-S3, into PSRAM) and 53-120 ms on the CoreP4X (ESP32-P4): the decoder reads the stream bit by bit, so the time follows the
  compressed size (about 1.3 µs and 0.6 µs per compressed byte). Expand at start-up or between screens, not per frame.
- Not worth it: a byte-oriented LZ (LZ4-like) left the same pictures at 51-62%, and PNG-style row filters before DEFLATE did not make them smaller.
- Dithering costs some of the saving: two of those pictures went from 41% and 18% undithered to 49% and 28% with ``-d diffusion``
  and to 45% and 23% with ``-d pattern``.

Shapes, paths and text are slow
--------------------------------------------------------------------------------

- **Leave antialiasing off where it does not show.** Antialiased fills and thin lines cost about twice as much as aliased ones (:doc:`gfx2d/vg`).
- **Give** ``Graphics2D`` **an arena.** Without scratch memory, polygons of more than 12 edges recompute all edges on every row, and paths are drawn with coarser curves or in parts
  ("Memory and state" in :doc:`gfx2d/graphics2d`).
- **Draw static vector pictures once** into a ``Surface`` and draw that with ``drawImage()`` ("Code Size and Performance Guide" in :doc:`gfx2d/vg`).
- **Outline text with** ``setTextOutline()`` **instead of drawing it at offsets.** The rim is computed from the glyph's bits (1-bit fonts: 64-bit row masks dilated by shifts) and drawn once.
  demo3d's labels in 8-row strips of a 320 × 240 frame, old (4 offsets + text) → outline: RP2350 4.80 → 2.78 ms per frame, CYD 7.65 → 4.17 ms.
  Computing the rim as 8-bit coverage per pixel was slower than the offsets it replaced on the RP2350 (3.4 → 5.3 ms for the label strips); only the bit-mask path and drawing a chunk of rows per call made it pay
  (CYD 4.85 → 4.17 ms by one mask per 32 rows instead of one per row) (:doc:`gfx2d/graphics2d`).
- **Text drawn into every strip is cheap outside its rows.** ``drawString()`` returns early when the string's line boxes miss the clip rows,
  instead of clipping every glyph: on the RP2350 the old labels drawn into all 30 strips went from 10.6 to 4.8 ms per frame.
- **Cache a static overlay instead of drawing it into every strip.** A panel with text and icons over a moving background is drawn once per strip
  (24 times per frame in 20-row strips of a 480 × 480 screen). Draw it into an ARGB4444 surface when it changes and draw that with
  ``drawImage()``; clear the surface to the panel's color with alpha 0, or the translucent parts come out darkened
  ("Caching a translucent overlay" in :doc:`gfx2d/surface`). Reported by an application on the CoreP4X: the frame rate fell from 17.2 to 12.2 fps
  when its weather panel was drawn directly into every strip; caching the panel as a picture solved it (no figure given for that).
- **Skip groups of calls that miss the strip in the application.** The library returns early per call (strings, paths, images, rig
  attachments), but the application's own work per strip still runs: layout, loops over many items, pictures of many paths, each call's
  setup. ``app::draw(g, y, rows, core)`` of the starters receives the strip's rows; compare a group's bounding box with them and skip it.
- **Use uncompressed fonts for text drawn every frame.** Glyphs of compressed LVGL fonts (and scaled or rotated glyphs of 2 bits or more) are expanded into the arena before drawing
  (:doc:`gfx2d/fonts`).

Not enough RAM for a frame buffer
--------------------------------------------------------------------------------

- **Draw the 2D scene in strips.** Set the clip rectangle (and a translation) to a strip buffer and repeat the frame's drawing calls per strip,
  as demo2d and demorig do. Calls outside the clip return early: rig drawing split into 8 bands costs 1.03 times drawing at once
  ("Performance Guide" in :doc:`gfx2d/rig`).
- **Replace tall strip buffers with a ring of short ones** when the application needs the RAM: ``StripQueue`` (:doc:`gfx2d/strip_queue`).
  demo3d: 111 KB of heap left instead of about 48 KB on the CYD, about 64 KB instead of about 4 KB on the RP2350, at the same frame rate.
- **Keep code that runs once per strip out of RAM** placed by object file. The stream functions of ``Graphics3D`` are in ``stream.cpp``, not ``gfx3d.cpp``,
  for this reason: on the RP2350, demo3d's heap is tight enough that a kilobyte more in RAM made the two 80-row strips fail to allocate and the board reset over and over.
- ``Graphics2D`` itself needs only the target and an optional arena; ``Graphics2D::arenaBytes()`` gives the size for the state stack plus scratch.

Image data does not fit in flash
--------------------------------------------------------------------------------

- **Choose a smaller format:** RGB444 (12 bits), GRAY1 masks drawn with ``drawBitmap()`` in any color, or key-colored RGB565 instead of ARGB4444 when only the edges are translucent
  (:doc:`tools/img2cpp`).
- **Shrink rig assets** with ``--scale``, ``--fit-rotate`` and ``--atlas-width 0`` (:doc:`tools/dbones2cpp`).
- **Compressed LVGL fonts** are smaller (DejaVu Sans 16: 11.0 KB versus 13.1 KB) but slower to draw (:doc:`gfx2d/fonts`).

gfx3d
================================================================================

Triangles or spans are dropped, or the arena does not fit in RAM
--------------------------------------------------------------------------------

The arena holds fixed parts, the span pools and the triangle buffer; the triangle buffer gets whatever is left
("Memory" in :doc:`gfx3d/concepts`).

- **Size the span pool by measurement.** Set ``Config::spanCapacity`` to ``Stats::spanPeak`` of the worst frame plus a margin; whatever it saves goes to the triangle buffer.
- **Do not submit what is never seen.** The span pool is a per-row bump allocator, so hidden spans count too.
  Cutting the parts of far towers that are never visible saved pool entries and about 2 ms per frame on the CYD (demo3d).
  Triangles entirely beside, above or below the screen are dropped before they take a record.
- **Let records stay small.** A primitive's record holds only what it needs: 44 bytes for a solid color, 116 with depth, interpolated colors and texture coordinates.
  Uniform vertex colors drop the color planes, and a layer with ``LayerFlags::NO_DEPTH`` (for backgrounds submitted back to front) drops the depth plane
  ("Optional Features" and "Layers" in :doc:`gfx3d/concepts`). ``ShaderFlags::UV`` makes a record as large as a textured one (:doc:`gfx3d/shader`).
- **Put metaballs early in the scene.** ``putMetaballs()`` works in the free part of the triangle buffer and makes its cells larger where that is small;
  it returns the cell size it used ("Metaballs" in :doc:`gfx3d/shapes`). In the metaball3d demo cells of 0.06 became 0.120, 0.085 and 0.071 with arenas of 128, 192 and 256 KB.
- **Build the scene in bands** when the triangles do not fit in fast memory (``setBuildRows()``, :ref:`building-in-bands`). Each band stores only the triangles
  that reach its rows, at the price of computing the vertices once per band; clusters avoid most of that.
  A bunny of 10,070 triangles with flat faces at 480 x 320 on the CoreS3 took 179 ms per frame with the arena in PSRAM, 105 ms in two bands with the arena in SRAM (260 KB), 75 ms with
  clusters as well, and 55 ms with a renderer per core taking four bands in turns; with smooth shading 210 → 64 ms.
  Use the fewest bands that fit: each further one cost 3-4 µs per triangle of the mesh without clusters and about 1 µs with them.
- **Compact the records** with ``SHAPOGFX3D_COMPACT_RECORDS``: level 1 shrinks the triangle buffer of the demo scenes by 7-13%, level 2 by 17-19%, for 1-4% lower frame rates.
  It buys arena margin, not speed.
- ``SHAPOGFX3D_DEPTH_BITS=16`` saves 4 bytes per record with depth; the boundary of surfaces intersecting far away may shift slightly.
- **Remove unused features** (``SHAPOGFX3D_TEXTURE``, ``GOURAUD``, ``BLEND``, ``LINES``, ``POINTS``) and shrink the fixed parts
  (``SHAPOGFX3D_VCACHE_SIZE``, ``STACK_DEPTH``, ``LAYER_MAX``; a smaller vertex cache changes only the speed).
- **Mind the cost of extra render contexts:** each adds a span pool, 4 bytes per screen row, 4 bytes per 16 screen columns and 2 bytes per primitive.
  Arenas above 256 KB address records in 8-byte units and pad some records by 4 bytes.
- **Estimate** with ``primitiveBytes()`` and the triangle counts of the shapes ("Implementation and Cost" in :doc:`gfx3d/shapes`).

Model data does not fit in flash
--------------------------------------------------------------------------------

- **Packed vertices** (``gltf2cpp --vertex-format packed``): 16 bytes instead of 36 per vertex, decoded once per vertex ("Vertex / VertexBuffer" in :doc:`gfx3d/graphics3d`).
- **Smaller textures:** ``--max-texture-size``, RGB565 instead of ARGB4444 where no alpha is needed (``--texformat auto`` does this) (:doc:`tools/gltf2cpp`).
- **Compute instead of storing.** demo3d's lace curtain became a 4-bit array read by a span shader instead of a 64 KB ARGB4444 texture: 11 KB,
  and faster on the CYD (15.0 → 12.0 ms of core time) because less is read from flash (:doc:`gfx3d/shader`;
  see also "Textured pixels are slow" below).
- **Reduce mesh detail where the camera cannot see the difference.** demo3d's snowy mountain is a heightfield meshed finely only where outlines, light or snow change as seen from its camera positions.
- **Drop what no camera sees.** The arowana tank's cameras never go behind the tank, so its asset script drops every face that faces away from all of them
  and the parts of the rocks under the sand; this also saves the triangles' cost in the update.
- **Pack a normal map with the colors.** The arowana's skin is 16 bits a texel: the normal's x and y in 5 bits each (z follows from them) and a 6-bit index
  into a palette of 64 colors, 64 KB for 256 x 128 texels where a normal map and an RGB565 texture would take 128 KB, and one read per pixel instead of two.

.. _perf-3d-update:

Building the scene (update) is slow
--------------------------------------------------------------------------------

Every submitted triangle is transformed, lit, projected and set up into a record; on the CYD each costs about 12-18 µs of update whatever the mesh,
and a 1-pixel line costs as much as a quad.

- **Submit fewer triangles.** Coarser meshes far away, culling by the view before submitting, and pictures (billboards) of distant objects.
  grassland3d on the CoreS3: a terrain with a quarter of the triangles gained 4 fps in the slow scenes, and culling cells by the exact view planes removed 23% of the triangles.
- **Share vertices through the vertex cache.** Indexed primitives reuse the shaded vertex for repeated indices within the cache (64 entries);
  strips and separate triangles shade shared vertices again (``SHAPOGFX3D_VCACHE_SIZE``, "Memory" in :doc:`gfx3d/concepts`).
  Since 1.31.1 a cached vertex also carries its fixed-point position and the sides of the screen it lies beyond, so each triangle around it costs less.
  Together with working out what the triangles of a primitive share once per primitive, and leaving out the colors of flat triangles, this took 8-17% off the
  setup of the 512 triangles of SgfxBench on the four boards (CoreS3, flat: 4.17 → 3.70 ms). No single step dominates there: the vertices took 19% of it,
  the edges and the depth plane of each triangle 35%, sorting 3%.
  Flat faces with normals of their own share vertices only within a face, so all vertices of a face turned away from the viewer are wasted. Computing the new values
  for every vertex, instead of when the first triangle that faces the viewer needs them, made such a scene 3-4% slower to build (depth3d)
  and saved at most 3% more in SgfxBench.
- **Update to 1.36.1.** The setup of a triangle writes its record in place instead of preparing it on the stack, multiplies 32-bit instead of 64-bit numbers for the edges,
  and on the ESP32 and the ESP32-S3 divides inline (see "Float divisions" under "The application's own code is slow" above); the pictures are the same bit for bit.
  Building the 512 triangles of SgfxBench takes 26 to 34% less time with flat triangles, 29 to 36% less with Gouraud shading and 20 to 22% less with textures:
  CoreS3 3.68 → 2.44, 4.78 → 3.06 and 5.51 → 4.30 ms, CYD 4.08 → 2.73, 5.28 → 3.40 and 6.09 → 4.73 ms, RP2350 2.85 → 2.11, 3.67 → 2.61 and 4.02 → 3.19 ms,
  CoreP4X 1.75 → 1.21, 2.36 → 1.55 and 2.68 → 2.14 ms. The update of demo3d on the CoreS3 became 15 to 20% shorter (+1.0 to +1.6 fps).
  Without an FPU little changes (0.8% fewer instructions).
  Measured before the change (CoreS3, flat triangles of a grid of 768): of about 2,100 cycles a triangle the vertices took 27%, the three slopes 18%, the depth plane 12%,
  finishing the vertices, the edges and the copies of the vertices 10% each, writing the record 8%, sorting 3%.
  Tried on the CoreS3 without a gain: the code of the setup in IRAM (at most 1% with flat triangles, slower with Gouraud shading), and dropping triangles
  that cover no pixel center before their slopes are computed (2 to 3% slower in models where such triangles are rare).
  Rounding by ``round.s`` and an approximate reciprocal would save another 4 to 8% of the build, but change pixels here and there; they are left out.
- **Put the triangles in the order of the vertex cache.** The cache is direct-mapped, so vertices whose numbers share the low bits evict each other.
  ``gltf2cpp`` orders triangles and vertices for it since 1.30.0 ("Vertex Order" in :doc:`tools/gltf2cpp`): convert older headers again.
  A skinned horse of 939 triangles needed 727 vertices computed instead of 1883; in a demo with several such horses on the CoreP4X,
  putting them into the scene took 14.6 instead of 21.4 ms in a close-up and 10.1 instead of 13.5 ms in a wide view.
  This does more than a larger cache: with 256 entries the horse in its old order still needed 1555.
  demo3d's snowy mountain, whose models went from 1682 to 657 vertices computed, spends 21 to 23% less in ``update()`` on every board
  (CYD 12.0 → 9.5 ms, RP2350 8.3 → 6.4 ms) and gained 1 to 2 fps; its other scenes, whose models were in a good order already, did not change.
  Meshes that share no vertices (flat shading, a seam at every edge) gain nothing.
- **Skip what is out of sight in clusters.** ``gltf2cpp --clusters 32`` gives groups of triangles bounds by which ``putPrimitive()`` skips them before reading their
  vertices (:ref:`mesh-clusters`). This pays for large meshes built in bands (see "Triangles or spans are dropped" above) or partly beside the screen: with 12,288 triangles in four bands a frame went from 306 to 181 ms.
  32 triangles per cluster were up to 11% faster than 64, and 128 slower still.
  It does not pay where everything is in view: the four scenes of demo3d on the CoreS3 spent 1-4% more in the update, as the clusters share fewer vertices.
  Skipping what faces away gains little by itself (a teapot of 2,256 triangles: 0.3-0.7 of 12 ms), because the triangles of a cluster rarely all do.
- **Build on both cores.** A ``Graphics3D`` per core, each with half the arena and its own bands (:ref:`building-in-bands`), shares the update without a frame of delay.
  On the CoreS3 at 480 x 320, with clusters: a grid of 3,072 triangles 49.7 → 38.8 ms, a teapot 16.6 → 15.0 ms.
  A model of 967 triangles did not gain (10.1 → 10.8 ms): triangles across the borders are set up twice and the load is uneven.
- **Pipeline the update and the drawing.** With two ``Graphics3D`` instances (two arenas), one core builds frame N+1 while the other draws frame N and then joins in.
  grassland3d on the CoreP4X: 33-38 → 41-49 fps; touch input shows one frame later (:doc:`samples`).
- **Precompute what does not change.** grassland3d traces its environment map once at startup and caches tree crowns as pictures
  that are redrawn only when the view has moved by about a pixel.
- **Environment maps** (``ENV_MAP``) cost a reflection and a projection per vertex on top of the normal's transform. The equirectangular maps of 1.32
  replaced a normalization per vertex by polynomials for ``atan2()`` / ``acos()`` and the test of every triangle for the zenith by a comparison of its three ``u``:
  what ``ENV_MAP`` adds to a plain texture went down by 16 to 28% in instructions on an ESP32-P4 and a Cortex-M33 (half the divisions) and by 31 to 41% on a
  Cortex-M0+ (a sphere of 24 x 16 and a torus, counted in an emulator). :doc:`gfx3d/concepts` ("Environment Mapping").
- **Metaballs: enlarge the cells.** The samples of the field go with 1 / ``cellSize``\ ³ and the triangles with 1 / ``cellSize``\ ² ("Metaballs" in :doc:`gfx3d/shapes`).
  With 8 balls like those of the metaball3d demo, counted for a Cortex-M33 with a prototype: 3.9 M instructions at 0.1, 1.6 M at 0.15, 0.9 M at 0.2.
  Smooth normals hide the coarser mesh; its outline shows it. ``flat`` costs a third more, its facets sharing no vertices.
  Putting the code of ``putMetaballs()`` into RAM on the RP2350 gained only 2% of the update (8.2 → 8.0 ms).
- **Cores without an FPU:** ``SHAPOGFX3D_FIXED_POINT=1`` (see above). ``putMetaballs()`` calculates in ``float`` even then.
- **Know the cost per triangle on the ESP32-P4** (float): in a character bust (an application, 480 x 480) the setup of a visible triangle into its record
  took about 2,900 cycles before 1.36.1, a culled one about 270, and a float vertex shader of some 40 lines about 590 per vertex. Each fur shell (see below) repeats all three.

render() is slow: many small or hidden spans
--------------------------------------------------------------------------------

``render()`` cuts every triangle into spans per row and resolves their overlaps before filling pixels, so per-span costs add up when spans are short or hidden.

- **Avoid many tiny triangles.** On the ESP32-P4, flat spans of 3.8 pixels on average cost 17 cycles per pixel, mostly per-span overhead; small terrain triangles
  that break rows into short spans multiplied the per-span setup of the grass shader on the CoreS3.
  Textured spans cost more per span: in the bust below an opaque, tinted RGB565 span took about 250 cycles plus 38 per pixel, an ARGB4444 span with alpha
  (PIE path) about 600 plus 35 per pixel, and inserting an opaque span into its row about 300 (1.26; 1.27.0 starts the search from a hint
  per 16 columns instead of the left end of the row, 2-3% more frames there); its spans averaged 8 pixels.
  1.31.0 also gives a hint to the columns right of every inserted span, and lets columns without one borrow from their left. In a grid of 32 flat spans
  per row (SgfxBench) an insertion had walked about 10 spans of the row and taken 198 cycles on the CoreS3, 47% of ``render()``; the throughput rose by 19% there,
  17% on the CoreP4X, 28% on the CYD and 16% on the RP2350. The scenes of demo3d, with longer textured or shaded spans, render 1-2% faster (CoreS3, RP2350).
  1.36.2 keeps the common case of an insertion, a span that meets no other one, in a short inlined path, gives the loop over the triangles of a row a function of its own
  (inside the large ``render()`` it ran out of registers) and evaluates the attributes of a span with fewer instructions. Per span without its pixels, in cycles, from 1.36.1:
  flat 310 → 277 on the CoreS3, 260 → 216 on the CoreP4X, 362 → 330 on the CYD and 270 → 243 on the RP2350, Gouraud 426 → 324, 348 → 258, 491 → 375 and 394 → 311, 64 x 64 texture 507 → 419, 483 → 348, 561 → 450 and 478 → 424 (SgfxBench).
  Opaque triangles are also sorted nearest first since 1.31.0, so a hidden span is dropped when it arrives instead of being inserted and then cut by the
  nearer ones: another 0.5-2.5%. Sorting them by their left edge instead gained 0.2-1.2%: with the hints there is little left to walk.
- **Make translucent and added areas flat and untextured where possible.** Since 1.31.0 their long spans on RGB565 targets are written two pixels per 32-bit word
  (:doc:`gfx2d/pixel`), or by the PIE. At 300 pixels a blend takes 11.8 cycles per pixel instead of 20.1 on the RP2350, 14.9 instead of 23.3 on the CYD and
  about 6 instead of 22 with PIE (CoreS3); an addition 17.2 instead of 24.1, 18.9 instead of 24.3, and about 6 instead of 23. Spans below 8 to 16 pixels gain nothing.
  One move did not help: the same row functions in ``Graphics2D``, whose fills mostly are short or opaque: on the RP2350, with the code in flash, demo2d and demorig became 1-5% slower,
  partly from the added code alone, which shifts what shares the XIP cache.
- **Smooth shading of opaque, untextured surfaces costs little more than flat shading.** Since 1.36.2 such a span on an RGB565 target is written in blocks of 4 pixels of one color
  where no channel changes by more than 2 of 255 per pixel, which covers nearly all lit surfaces; a pixel is off by one step of a channel at most.
  Cycles per pixel from 1.36.1: 16.2 → 6.4 on the CoreS3, 17.1 → 5.6 on the CoreP4X, 16.2 → 6.7 on the CYD and 8.4 → 5.6 on the RP2350, which gave 35, 62, 21 and 21% more Gouraud triangles per second in SgfxBench.
  Writing pairs of pixels with a color each had not helped (at 300 pixels 5% faster on the CoreP4X and 5-14% slower on the other three).
- **Give opaque textures a format without alpha.** A texture with alpha (ARGB4444) makes its triangles translucent even with ``BlendMode::NONE``:
  their spans are composited and hide nothing behind them. Before 1.27.0 every opaque span was also cut out of all translucent spans before it in its row,
  so in a bust with two fur shells over its body on the CoreP4X the opaque body alone made the frame about 18% slower; 1.27.0 tests translucent spans
  against the row's final opaque spans instead, and the same change made it about 8% faster (both measured with counters in the renderer; see also the next item).
- **Draw fur shells only near the silhouette.** Seen face-on, a shell only adds a pattern to the surface below it: bake that pattern into the base texture
  and give shells only to the triangles whose normal is nearly perpendicular to the line of sight, chosen per frame from precomputed face normals.
  The bust above (2 shells, opaque body): 1,890 → 1,190 records and 12.5 → 23.0 fps with \|cos\| < 0.5, 26.9 fps with < 0.35 (1.26);
  the fuzzy outline stays. With 1.27.0's span insertion: 26.3 and 30.6 fps (shells on every triangle: 11.8 → 14.2 fps).
- **Leave** ``SHAPOGFX3D_INTERSECT`` **off where nothing passes through anything else.** It compares every pair of overlapping spans at both ends of the overlap
  instead of once at its center, and splits those that cross ("Intersecting Polygons" in :doc:`gfx3d/concepts`). Measured with 1.34.0 as the time of ``render()`` on one core:
  the scenes of demo3d (400-740 triangles) take 0.5-1.6% longer on the RP2350, 0.3-1.0% on the CoreP4X, 0.7-2.7% on the CoreS3 and 0.7-1.8% on the CYD;
  850 triangles of balls that pass through each other 2-6%, and 100 large triangles through one another, the worst case, 5-9%.
  Dividing a mesh into smaller triangles also shortens the steps of the jagged line, but costs records and spans.
  Keeping the code that splits out of line made the CoreS3 and the CYD faster by up to one percentage point (the CoreP4X slower by about as much): few overlaps get there, and inlined it cost all the others registers.
- **Cut away what is behind opaque geometry.** Hidden opaque spans are still inserted and cut, and every translucent span is composited.
- **Split cut-out cards.** grassland3d draws the hole-free middle of a tree crown picture as an opaque sheet so that what it hides is not drawn (about 4 fps),
  and splits a far tree into a narrow trunk card and a wide crown card to scan fewer transparent texels.
- **ESP32-S3: place the arena in internal RAM**, not PSRAM: the span lists are walked for every row. grassland3d on the CoreS3 keeps its two 96 KB arenas there.
  The cost grows with the scene: in SgfxBench it is up to 3% with 512 triangles, but 2048 flat ones, whose arena (about 150 KB) exceeds the 64 KB data cache,
  run at 52 thousand triangles per second from PSRAM and 103 from internal RAM.
  Allocate them before the strip buffers: after four 10 KB strip buffers the second 96 KB block no longer fit in one piece
  (123 KB were free in total), fell back to PSRAM without an error, and the frame rate dropped from 22-32 to 21-31 fps (4-5%).
  On the ESP32-P4 with its 256 KB L2 cache, arenas in PSRAM were as fast as in internal RAM.
- **Use textures in the output format with white, opaque materials** so spans copy texels (see the next section).

Textured pixels are slow
--------------------------------------------------------------------------------

- **Keep textured spans on the copy path.** Opaque, flat, white spans whose texture is in the output format copy texels without expansion or color multiplication
  ("Perspective Correction" in :doc:`gfx3d/concepts`). On the ESP32-P4 textured ground cost 20-25 cycles per pixel this way and 45-60 when tinted;
  grassland3d keeps 16 pre-tinted copies of its ground textures for the cloud-shadow levels so that shadowed ground stays on the copy path.
- **Use alpha textures only where needed.** ARGB4444 textures with alpha cost about 55 cycles per pixel on the ESP32-P4; keep cut-out cards tight.
- **Choose the perspective correction level by the content.** Level 1 (default) costs two divisions per span (one where the depth hardly changes along it, since 1.36.2), level 2 one per 16 textured pixels and disables the copy path;
  level 0 costs nothing but warps large polygons.
- ``SHAPOGFX3D_GOURAUD_STEP=4`` (default on RP2) updates the color multiplied into texels every 4 pixels.
- **Keep often read textures in RAM** on chips with a small flash cache (RP2040 / RP2350, see above). On the ESP32-P4 with the 256 KB L2, textures in PSRAM were as fast as in internal RAM.
- **Accelerators:** ``SHAPOGFX3D_RP2_INTERP`` (RP2, default on) computes texel addresses with the interpolator; ``SHAPOGFX_PIE`` (ESP32-S3 / P4, default on)
  vectorizes 16-bit texture spans (demo3d render 5-7% faster).
- **Lay a texture larger than the cache out along the screen's rows.** Spans run horizontally; where that is down a column of the texture, every pixel reads
  another cache line. A close-up of a horse on the CoreP4X (256 KB L2, RGB565 texture in PSRAM, both cores' drawing time per frame at 480x480),
  with the same picture drawn from the texture and from its transpose: 1024x1024 (2 MB) 68 and 101 ms, 512x512 62 and 67 ms,
  256x256 (128 KB, fits the cache) 60.5 and 61 ms. Turn the UV layout so that the direction that is mostly horizontal on the screen runs along u.
- **Use a texture no finer than the screen shows.** In the same close-up halving the 1024x1024 texture saved 6 ms even in the good direction.
- **Compute the pattern in a span shader instead of reading a large texture from flash.** Every cache miss waits for the flash, while a well optimized
  shader costs about the same everywhere. SgfxBench draws one brick wall both ways, from a 512x512 RGB565 texture (512 KB) in flash and by a shader, with the arena in SRAM:
  27 and 22 cycles per pixel on the CoreP4X, 31 and 24 on the CYD, 43 and 21 on the RP2350, and 16%, 9% and 32% more triangles per second with the shader.
  On the CoreS3 the texture was slightly ahead (21 and 23 cycles), unless the arena was in PSRAM and competed with it for the cache (the shader 23% faster).
  A 64x64 texture in SRAM (12 to 14 cycles) beat both, so this pays for pictures that must not repeat ("Computing a Pattern Instead of Reading a Texture" in :doc:`gfx3d/shader`).
- Measures that did not help on the CoreS3 and the CYD (1.36.2): a copy loop of 9 instructions per texel in assembly saved 3 cycles per texel, but calling it cost about 50 per span,
  more than the usual span has to gain; choosing it for long spans only made both cases slower by taking registers from the surrounding code. The portable loop that made the CoreP4X
  2 cycles per texel faster made these two 2 to 3 slower, so each architecture has its own.
- Measures that did not help on the ESP32-P4: moving textures to internal RAM, transposing textures by the view direction where they fit the L2 cache
  (larger ones: see above), skipping alpha-0 texels early.

Custom shaders are slow
--------------------------------------------------------------------------------

Per-pixel arithmetic is rarely the limit by itself; what costs is calls, cache misses and expensive functions evaluated every pixel (:doc:`gfx3d/shader`).

- **On a core without an FPU, write shaders in** ``scalar`` (16.16 fixed point with ``SHAPOGFX3D_FIXED_POINT=1``), vertex and span shaders alike: a float
  operation there is a library call of 50 to 100 cycles, a vertex shader runs for every vertex and a span shader for every run of pixels.
  See "Slow on a core without an FPU" above and :ref:`shader-scalar`.
- **Compute expensive values every few pixels and interpolate.** shader3d evaluates its 3D noise every 4 pixels; grassland3d computes the water's slope every 8 pixels
  and moved a noise lookup per 32 pixels (8 ms per frame on the P4) to a coarse grid.
- **Reuse neighbors' results.** grassland3d's grass search starts near the hits of the left neighbor and the row above, and two pixels share one search (about 1.5 lookups per pixel).
- **Cache results in pictures.** grassland3d's crowns cost about 500 cycles per traced texel but 21 cycles per pixel to show from a cached picture.
- **Write per-pixel code directly to the row** (``(uint16_t *)args.row + args.x``) rather than through ``writePixel()``, which checks the format for every pixel.
- **Cut a span into runs and keep the inner loop bare.** SgfxBench's brick wall first tested every pixel for the edge of its brick. GCC computed the
  rarely needed next brick for every pixel, ahead of the branch, and spilled registers for it. Now the shader computes how many pixels remain to the
  edge, by at most one division per axis, and the inner loop has no branch: with a slightly simpler grain as well, 55 → 23 cycles per pixel on the CoreS3,
  63 → 24 on the CYD, 36 → 22 on the CoreP4X and 31 → 21 on the RP2350 ("Benchmark" in :doc:`samples`).
- **Pass values through vertex colors** rather than UVs where 8 bits are enough: ``ShaderFlags::UV`` makes the record as large as a textured one.
- **Place shaders and their tables in RAM** (``__not_in_flash_func`` on RP2, IRAM on the ESP32; see the cache notes above).
  Not every shader needs it: the arowana tank's shaders run from flash on the CYD (IRAM full) at 23 to 26 fps,
  since its tables are small and the 64 KB skin is read only where the fish is.
- **Layer one small tile at sizes that do not divide each other** instead of storing a larger one. The arowana tank's water surface
  reads one 64 x 64 tile of wave slopes (8 KB) three times, at 0.44, 0.24 and 0.13 m and one layer turned a quarter, each drifting
  its own way; a single layer showed its repeats, the sum does not. Together with the other changes of that round (12 mirrored lights
  instead of 5, the glass's thickness) it cost about 1 fps on the CYD and 2 on the RP2350.
- **Read a smaller copy of a texture where it is minified.** The arowana's span shader switches to a half-size skin where more than about
  1.5 texels pass a pixel, which stops the scales flickering and reads less from flash.
- **Lower the quality when the frame is late.** grassland3d reduces the grass shader's layers when the frame time exceeds its target.
- **Compile the shaders with** ``-ffast-math`` **when they need no NaN, infinity or errno.** On the ESP32-P4 the comparisons and clamps of
  shader3d's span shaders became ``fmax.s`` / ``fmin.s`` instead of branches: water 12.2 → 13.6 fps, grass 7.8 → 8.5 fps at 480x480, with a few pixels
  per picture changed by a step. Without the reordering flags (``-fno-math-errno -ffinite-math-only -fno-signed-zeros -fno-trapping-math`` only)
  water gained 7% and grass 1%. Set it on the shaders' source file alone.
- **On the ESP32-P4 leave division and square root to the FPU.** ``fdiv.s`` takes about 8 cycles per result, a reciprocal from the bits of the number and
  three Newton steps 21; ``1 / sqrtf()`` takes about 49, one from the bits with two Newton steps 22. Yet replacing every ``1 / sqrt`` of shader3d with the
  latter changed nothing measurable: the FPU's root runs while the instructions after it go on, as long as they do not need its result.
- **Shade every other pixel where the screen is large** and take the mean of the two neighbors for the pixels between: on the CoreP4X (480x480)
  shader3d gained 10 to 35% (water 13.6 → 15.4, grass 8.5 → 11.4 fps), not 2x, because the knots of its interpolation and the
  conversion to RGB565 still run for every pixel. Edges and fine detail (blades of grass, the outlines of scales) soften horizontally.
  A shader as cheap as its toon lost 15% (45.7 → 38.6 fps) and shades every pixel.

Fog, shadows or depth of field are slow
--------------------------------------------------------------------------------

The depth features (:doc:`gfx3d/depth`) cost per pixel, and shadows also in the scene update. In the depth3d sample
(standing stones, a held camera) each alone at 480 x 480 on the CoreP4X took the frame from 32.8 fps to: fog 25.5, shadows 19.2,
depth of field 22.6, all three 13.8 fps; at 320 x 240: CoreS3 22.2 → 11.0, CYD 19.1 → 8.8, RP2350 24.2 → 12.4 fps with all three (:doc:`samples`).

- **Give a shadow map tiles** (``DepthMap::tiles``, 4 bytes per 8 x 8 texels). ``beginRender()`` records the nearest and farthest depth of each tile,
  and ``DepthMapWalker`` decides pieces of 16 pixels whose texels are all behind them or all in front from them, without reading texels.
  The walker also evaluates the projective mapping once per piece, reusing the end of the last. Together on the CoreP4X the shadows' drawing cost
  fell from +26 to +17 ms a frame (soft edges); the tiles alone gave 3 ms of it, because most of the walker's time was the per-piece setup
  (a callgrind profile on the PC: 4.8 M instructions a frame in it against 2.8 M in the per-pixel lookups).
- **Use hard edges where soft ones are not needed.** ``filter = false`` reads 1 texel per pixel instead of 4: about 4 ms less at 480 x 480 on the CoreP4X.
- **Draw only the casters into the map, with** ``CULL_FRONT``. The ground that only receives shadows stays out of the map (``setDepthMapFlags(0)``),
  which keeps the map's tiles open over it, and the faces turned away from the light are half the triangles. The map is drawn on the core that
  builds the scene: 1100 stone triangles, with clearing the map and its tiles, cost about 4 ms of ``update()`` on the CoreP4X and the RP2350,
  6 ms on the CYD and 9 ms on the CoreS3 (its map in PSRAM).
- **Keep the map in fast memory if there is room, but the arena first.** On the CoreS3 the map in internal RAM and the arena in PSRAM was 3% slower
  than the other way round; on the CoreP4X moving the arena to internal RAM changed nothing measurable.
- **Render taller pieces with a filter that reads margins.** Each piece renders the rows above and below it that the filter reads once more;
  on boards whose cores take turns at a few rows of a strip (``APP_CONFIG_TURN_ROWS``), depth3d raised the turn to 12 or 16 rows so the
  margins are a smaller share.
- **Filter the depth of field in place, the margins apart.** ``depthOfField()`` takes row pointers, so the band is rendered straight into the
  strip and only the margins into a buffer of their own. depth3d first rendered each piece with its margins into a buffer and filtered it into
  the strip: +23 ms a frame at 480 x 480 on the CoreP4X, of which 7 ms were the copy and the rendering into PSRAM; in place +18.5 ms, and pixels
  in focus are not written at all.
- **Render only the margin rows the blur reads** (``DepthOfField::readRows()``): the even ones, 2 above a band and 1 below for ``size = 2``.
  With strips of 16 rows on the CoreS3 the margins (rendered twice, once for the band above or below) and the depth output were the larger part
  of the cost: 5.4 ms and 2.7 ms against 6.3 ms for the filter, before rendering every other margin row only.
- **Take the margin rows from the frame before.** Keep the rows a neighboring strip will need (for ``size = 2`` rows 0, h - 4 and h - 2 of each strip,
  copied before the blur) and read the neighbors' of the last frame instead of rendering them; render them as usual in the first frame after a cut.
  They are one frame old, which touches only blurred pixels at the strips' edges. In a demo on the CoreP4X (480x480, strips of 24 rows)
  the margins fell from 11.9 to 0.95 ms a frame (both cores together) and the frame rate rose from 14.4 to 15.6 fps; no seams were seen in it,
  but fast motion was not tried. Most of the 11.9 ms is the drawing of the 57 rows, not the walk over the scene that each ``render()`` call begins with:
  a margin row cost 1.2 to 1.3 times a row of a strip.
- **Use** ``size = 2``. It has a path of its own since 1.30.0 that blends two rows at once and gives the same picture as before with less working memory
  (3840 instead of 9136 bytes for 480x24): 28.6 → 23.7, 32.6 → 27.9 and 28.3 → 22.9 ms a frame (both cores) in three close-ups on the CoreP4X.
  Weights of 32 instead of 64 steps would have saved 1 to 2 ms more and were left out for the picture.
- **Point-sample the half resolution.** Taking the first pixel of each 2 x 2 instead of the mean of 2 brought the downsampling and the row blur from
  6 to 4.3 ms on the CoreP4X (where the strip it reads lies in PSRAM); the box blur after it hides the difference. On the CoreP4X the rest of the
  filter is the column blur 1.8 ms and the blend 5.9 ms; the blend is the pixels that are blended at all, so depth3d keeps a ``zone`` in focus.
- Measured and not worth it for the depth of field: the filter's working memory in internal RAM instead of PSRAM on the CoreP4X, reading the depth
  two pixels at a time, the filter's code in RAM on the RP2350 and in IRAM on the CYD (each within the noise); ``size = 1`` (a box of 4 pixels),
  which halves the margins but looks blocky rather than blurred at 320 x 240.
- **Fog is cheapest on untextured spans**, whose colors take the fog before they are drawn; textured and shader spans get a second pass over their pixels.
  Spans entirely in the fog become fills.
