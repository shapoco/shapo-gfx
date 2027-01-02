# ShapoGFX for coding agents

This file is for an agent that **builds an application with ShapoGFX**. To change the
library itself, follow [CLAUDE.md](CLAUDE.md) and the specification ([SPEC.md](SPEC.md)).

ShapoGFX is a 2D/3D software renderer for microcontrollers, in C++17 with no
dependencies: `shapoco::gfx2d` (shapes, images, text, vector paths, rigs) and
`shapoco::gfx3d` (a scanline 3D renderer without a frame buffer or a Z buffer).

## Start from a starter, not from an empty project

Getting a picture onto a board's panel is the hard part, and it is not part of this
library. [sgfx-examples](https://github.com/shapoco/sgfx-examples) has one
self-contained project per board under `starter/`: the panel output, the frame loop,
the build files and a preview that runs on the PC. Copy the one for your board, read
its `AGENTS.md`, and write the application in its `app/` directory.

Both repositories are used from local clones; `SHAPOGFX_PATH` points at this one:

```sh
git clone https://github.com/shapoco/shapo-gfx.git
git clone https://github.com/shapoco/sgfx-examples.git
export SHAPOGFX_PATH=$PWD/shapo-gfx
```

If there is no starter for the board, the nearest one is still the model: keep its
`app/` and `host/`, and replace the board component (see "Porting" below).

## What the library does not do

Do not look for these; plan around them.

- **No display, touch, network, file system or clock.** The library draws into memory
  you give it. Everything else is the board's SDK.
- **No memory allocation.** Buffers and arenas come from the application, once, at
  start-up.
- **No image decoding at run time** (no PNG / JPEG). Pictures are converted to C++
  headers at build time with `bin/img2cpp`. To show pictures that arrive at run time,
  decode them with another library into an `RGB565_SWAPPED` or `ARGB4444` buffer and
  wrap it in a `Texture`.
- **No outline (TTF) fonts at run time.** Text uses bitmap fonts: the bundled ones, or
  your own converted with `lv_font_conv`. The bundled fonts cover ASCII only.
- **No text layout.** `drawString()` draws at a position and handles `\n`; alignment and
  wrapping are yours, with `textMetrics()`.
- **No depth buffer.** The 3D renderer resolves depth between the spans of each scanline.
  Where polygons pass through each other the line is jagged, unless the library is built
  with `SHAPOGFX3D_INTERSECT=1` (a few percent slower; two translucent polygons are never
  split). Layers put one group of primitives in front of another whatever their depth.
  Read `docsrc/en/gfx3d/concepts.rst` before a 3D scene.
- **No built-in shadows, reflections or post-processing** in 3D. Lighting is per vertex
  (flat or Gouraud), plus textures and environment maps. Anything more is a custom
  shader (`SHAPOGFX3D_SHADER=1`, `docsrc/en/gfx3d/shader.rst`). Optional building blocks:
  fog (`SHAPOGFX3D_FOG=1`), the depth of each pixel from `render()` with
  `depthOfField()` (`SHAPOGFX3D_DEPTH_OUTPUT=1`), and depth maps drawn from a light
  for shadow maps read by span shaders (`SHAPOGFX3D_DEPTH_MAP=1`); see
  `docsrc/en/gfx3d/depth.rst`.

## Where to read

The headers are the reference: every public function has its contract in a comment.
The user guide (`docsrc/en/`, published at https://shapoco.github.io/shapo-gfx/ug/en/) explains
the concepts and has examples.

| To do this | Read |
|---|---|
| Shapes, lines, polygons, images, blending, transforms | `include/shapoco/gfx2d/graphics2d.hpp`, `docsrc/en/gfx2d/graphics2d.rst` |
| Colors, pixel formats, `Surface`, `Texture` | `include/shapoco/gfx2d/pixel.hpp`, `surface.hpp`, `docsrc/en/gfx2d/pixel.rst`, `surface.rst` |
| Text, bundled fonts, your own fonts | `include/shapoco/gfx2d/fonts.hpp`, `lvfonts.hpp`, `docsrc/en/gfx2d/fonts.rst` |
| Vector paths, gradients, antialiasing, SVG | `include/shapoco/gfx2d/vg.hpp`, `docsrc/en/gfx2d/vg.rst`, `docsrc/en/tools/svg2cpp.rst` |
| Animated characters (DragonBones, animated SVG) | `include/shapoco/gfx2d/rig.hpp`, `docsrc/en/gfx2d/rig.rst` |
| How the 3D renderer works, its limits, arena sizing | `docsrc/en/gfx3d/concepts.rst` |
| 3D drawing calls, camera, lights, materials | `include/shapoco/gfx3d/gfx3d.hpp`, `docsrc/en/gfx3d/graphics3d.rst`, `shapes.rst` |
| Models from glTF, static scenes | `docsrc/en/tools/gltf2cpp.rst`, `docsrc/en/gfx3d/scene.rst` |
| Animated 3D characters (skinned glTF models and their animations) | `include/shapoco/gfx3d/rig.hpp`, `docsrc/en/gfx3d/rig.rst` |
| Custom vertex and span shaders | `include/shapoco/gfx3d/shader.hpp`, `docsrc/en/gfx3d/shader.rst` |
| Compile-time options and their defaults | `docsrc/en/intro/getting_started.rst` ("Compile-time options") |
| Too slow, out of memory | `docsrc/en/performance_tuning.rst` |
| Complete programs to imitate | `demo/` of [sgfx-examples](https://github.com/shapoco/sgfx-examples) (`demo2d`, `demorig`, `demo3d`, `shader3d`, `depth3d`, `rig3d`, `metaball3d`, `grassland3d`) |
| 3D speed to expect of a chip | [SgfxBench](https://github.com/shapoco/sgfx-examples/tree/main/bench/sgfxbench) of sgfx-examples: triangle throughput, fill rate and more, measured on ESP32-P4, ESP32-S3, ESP32 and RP2350 |

Without a clone: https://shapoco.github.io/shapo-gfx/llms.txt is an index of these
pages as plain text, and `llms-full.txt` beside it is this file and the whole guide in
one.

`spec/` is the design specification of the library, written for its maintainers. It is
long; an application rarely needs it.

## How a frame is drawn

1. **Update once, draw in strips.** A frame is drawn a few rows at a time into a small
   buffer that is sent to the panel while the next one is drawn. The drawing code is
   therefore called several times per frame, each time clipped to other rows. It must
   draw the same picture every time: compute everything that changes in the update, and
   only read it while drawing. (A slit scan, which shows other rows at another moment,
   breaks this rule on purpose: see the recipes.)
2. **2D:** point a `Graphics2D` at the strip (`setTarget()`), translate by `-y` of the
   strip, and issue the drawing calls in screen coordinates. Clipping does the rest.
3. **3D:** `beginScene()` ... `endScene()` once per frame builds the scene (all vertex
   work). Then `beginRender()`, one `render(x, y, w, h, surface)` per strip, and
   `endRender()`. `render()` fills every pixel of the region, so draw 2D after it.
4. **Two cores:** give each core its own `Graphics2D` and its own 3D render context
   (`Config::renderContexts`, `render(ctx, ...)`).

Colors are `g2::Color` (ARGB8888, `makeColor(r, g, b, a)`); the pixel format belongs to
the surface. On SPI and DSI panels the surface format is almost always
`RGB565_SWAPPED`. Only `ARGB4444` textures carry alpha; 16-bit RGB textures get
transparency from a key color.

## Recipes

| Wanted | How |
|---|---|
| White text with a black outline | `setTextColor(Colors::WHITE)`, `setTextOutline(Colors::BLACK, width)`; `setTextShadow()` for a shadow |
| Large or smooth text | An LVGL font (`lvfonts.hpp`, antialiased) or `scale()` on the transform; GFXfonts are 1 bit per pixel |
| Text in another script (Japanese, symbols, icons), or a typeface of your choice | `bin/font2cpp --size 24 --chars-from 'app/*.cpp' Font.ttf font.hpp` converts exactly the characters the sources use; then `setFont(&fonts::Font24)`. Strings are UTF-8. Text that arrives at run time (weather conditions, server messages) is not in the sources: name its characters with `--chars` / `--range` or list the possible strings in a file for `--chars-from`; a missing character draws as nothing |
| Right-aligned or centered text | `setTextAlign(TextAlign::RIGHT)` or `CENTER`, then `drawString(x, y, str)`: each line ends at, or is centered on, `x` |
| Text centered vertically, or a box around it | The ink box of `textMetrics(str)` (`inkX`, `inkY`, `inkWidth`, `inkHeight`): the line box (`height`) is taller than the glyphs |
| A photo or painted background | `bin/img2cpp picture.png picture.hpp` (RGB565_SWAPPED), then `drawImage()` |
| A background that changes (time of day, weather, mood) | A few keyframe pictures crossfaded with `setOpacity()`: draw the first opaque, then picture *i* over it with opacity `w_i / (w_0 + ... + w_i)` for weights `w`. Blend into an off-screen `Surface` only when the weights change, and draw that each frame |
| A sprite with soft edges | `bin/img2cpp -f argb4444 -d diffusion` |
| Gradients, smooth curves, rounded shapes | Vector paths with a gradient brush and `setAntialias(true)` (`vg.hpp`) |
| Fading something in | `setOpacity(0..255)` |
| Glow, light, fire | `setBlendMode(BlendMode::ADD)` |
| A person, an animal or another organic shape in 3D | Model it in Blender or a similar tool, export glTF, convert with `bin/gltf2cpp`; do not assemble it from `putSphereUV()`, `putCylinder()` and the like ("3D characters" below) |
| Drops, slime or liquid metal that flows together (metaballs) | Fill an array of `Metaball` (radius 0: element not in use) and call `putMetaballs()` in every frame, early in the scene: it works in the free part of the triangle buffer and makes its mesh coarser where that is small |
| A 3D model | `bin/gltf2cpp model.glb model.hpp`, then `putScene()` or `putNode()` |
| A 3D scene with more triangles than the arena holds (`Stats::triDropped` > 0) and no fast memory to enlarge it | Build and render it in bands with `setBuildRows()`, repeating the scene's calls per band; convert large meshes with `bin/gltf2cpp --clusters 32` ("Example: Building in Bands" in `docsrc/en/gfx3d/graphics3d.rst`) |
| Rows of the screen that show different moments (slit scan, a figure twisted by time), or a camera that changes down the screen | Build a scene of its own for every few rows with `setBuildRows()`, posed as a function of the time of those rows; no past frame is stored ("Example: A Different Scene in Every Band" in `docsrc/en/gfx3d/graphics3d.rst`) |
| A 3D character that walks, runs, jumps | A skinned glTF with its animations through gltf2cpp, posed by `rig::Instance` (`pose()`, `blend()` to mix, `update()`, `put()`), built with `SHAPOGFX3D_SKIN=1`; move the character yourself, the animations play in place |
| What a tap on the 3D picture points at | `screenToRay(viewProj, x, y, w, h, origin, dir)`, then test the ray against your objects |
| 2D over 3D | In each strip: `render()` first, then the `Graphics2D` calls |
| Moving weather, sparks, small effects over a picture | Draw them per frame over the background: lines and antialiased circles, `BlendMode::ADD` with a radial gradient for glows |
| A picture that changes rarely | Draw it once into an off-screen `Surface` in RAM, then `drawImage()` it as a texture each frame |
| A translucent panel with text over a moving background | Cache it in an `ARGB4444` surface: `clear()` it to the panel's color with alpha 0 (not to `TRANSPARENT`, which darkens the translucent parts), draw the panel and the text into it when they change, `drawImage()` it in every strip (`docsrc/en/gfx2d/surface.rst`, "Caching a translucent overlay") |
| Many calls in a corner of the screen, drawn in strips | Check the group's bounding box against the strip's rows and skip it: the library returns early per call, but the application's loops and layout still run in every strip |

## Assets

The tools are Python scripts in `bin/` (`python3 -m pip install -r bin/requirements.txt`).
Each writes a `.hpp` with `const` data that lives in flash; `--help` lists the options.

- `img2cpp`: an image to a `Texture`
- `font2cpp`: a TrueType font to antialiased bitmap fonts (needs Node.js; runs `lv_font_conv` through `npx`)
- `gltf2cpp`: a glTF 2.0 model to vertex buffers, materials and textures, with its skins and animations
- `svg2cpp`: an SVG to a vector picture, or with SMIL animation to a rig
- `dbones2cpp`: a DragonBones armature to a rig
- `envmap2equirect`: a picture of an environment map made for ShapoGFX 1.31 or older (a disc) to the
  equirectangular projection of 1.32. A map in the old projection compiles but looks wrong
  (`docsrc/en/gfx3d/concepts.rst`, "Environment Mapping")

An agent that has to invent its assets can generate them: draw a PNG with a script
(Pillow, or a small ray tracer in numpy for a lit 3D scene) or write an SVG, and
convert it. Keep the source and the command in the project so that the asset can be
made again.

- A picture costs `width * height * 2` bytes of flash in the 16-bit formats (a
  480x480 one is 460 KB). Count the pictures against the app partition before making
  many. When they do not fit and the board has RAM to spare (PSRAM), `img2cpp
  --compress` stores a picture compressed and `decompress()` (`compressed.hpp`)
  expands it into RAM before use; only the pictures on screen need to be expanded.
- The generated headers define `static const` data: include each from one `.cpp`
  only, or the data is stored once per includer. The headers of `font2cpp` are the
  exception (`inline` data, include them anywhere).
- `img2cpp` notes when a size is not a power of two. That matters for 3D textures
  only.
- Fonts: the line box of a converted font follows the glyphs converted (a font of
  digits only has no room for descenders) and is taller than the letters, so text
  sits lower than its `y` suggests; place by the ink box when it matters
  (`docsrc/en/tools/font2cpp.rst`).

### 3D characters: model them in Blender, not in code

For people, animals and other organic shapes, prefer a model made in a 3D tool
(Blender or whichever the user knows) and converted with `gltf2cpp` over a figure
assembled at run time from basic shapes or computed vertices. It usually looks better:
the body can be one smooth, textured surface, and the shape and the motions can be
checked and corrected before they reach the application. Basic shapes are fine for
simple geometric objects and placeholders.

1. Ask whether the user has a model or wants to make one. Otherwise, if Blender is
   installed, write a Python script that builds the mesh, the skeleton and the motions
   and exports a `.glb`: `blender -b --python make_model.py`. If it is not installed,
   say so and suggest it before falling back to basic shapes.
2. Render the model to PNG files from several sides, and at several moments of each
   motion, and look at them before converting.
3. Convert: `bin/gltf2cpp --vertex-format packed --max-influences 2 model.glb model.hpp`.
4. Keep the source, the `.glb` and the command in the project. Once the user has edited
   the `.blend` file, that file is the source: do not overwrite it with the script.

Make the body one welded mesh (by default the renderer does not split triangles that intersect),
keep it to a few hundred triangles with the detail in the texture, and use bones, not
shape keys. More in `docsrc/en/tools/gltf2cpp.rst` ("Characters: Model Them in a 3D Tool");
`demo/rig3d/assets/cat/` of sgfx-examples is a complete example, with its scripts.

## Memory

- A `Graphics2D` wants a small arena for `pushState()` and complex shapes:
  `Graphics2D::arenaBytes()` bytes (`init()`).
- A `Graphics3D` wants an arena for one frame's triangles and spans: 64 KB to 256 KB for
  typical scenes. `getStats()` tells what the last frame used; `triDropped` or
  `spanDropped` above 0 means the arena or `Config::spanCapacity` is too small, and
  the picture has holes.
- Put arenas and strip buffers in fast internal RAM; put large textures and off-screen
  surfaces where there is room (PSRAM, flash).
- ESP32-S3 / ESP32-P4: the PIE kernels (`SHAPOGFX_PIE`, on by default) keep 16-byte
  buffers on the stack of the task that draws. On the ESP32-P4 a stack in internal
  SRAM or PSRAM works and one in the LP SRAM (`0x5010xxxx`) faults; ESP-IDF hands
  that memory out as internal heap once the rest is used up, so create drawing tasks
  early or give them a stack from `MALLOC_CAP_INTERNAL` (`xTaskCreateStatic()`).
  The library is built with ESP-IDF 6.1.1 (5.5.1 was reported to reject the P4's
  PIE instructions). Details: "ESP-IDF version and the memory of drawing tasks" in
  `docsrc/en/intro/getting_started.rst`.
- A full-screen frame buffer is usually not needed and often does not fit.

## Check your work

Look at the picture before you call it done. The starters build the application for
the PC and write frames as PNG files (`./preview.sh`); read the PNG. Check several
moments in time, and check that nothing is cut at the boundaries of the strips. A
build that compiles says nothing about what is on the screen.

Then build for the board. If no board is attached, say that the firmware was built
and not run.

The preview shows the picture only. It does not show what fails on the board alone:
whether the buffers fit the internal RAM next to the network stack, which memory an
allocation or a task's stack lands in (see the PIE note under "Memory"), the frame
rate, and stack overflows of the board's tasks. Read the board's log after the first
run: the starters print what they allocated, where, and what is left.

## Porting to a board without a starter

Keep the application (`app/`) and the preview (`host/`) of a starter, and write the
board component:

1. Bring the panel up with the board's own driver and find how to push a rectangle of
   RGB565 pixels to it (a window command plus DMA on SPI panels, a framebuffer on
   RGB / DSI panels).
2. Allocate two strip buffers (`width * rows * 2` bytes each, DMA capable), draw into
   one while the other is sent. `shapoco/gfx2d/strip_queue.hpp` does the bookkeeping
   for a ring of smaller ones.
3. Check the byte order: `RGB565_SWAPPED` is what an SPI panel takes as is.

[sgfx-examples](https://github.com/shapoco/sgfx-examples) has working front ends
(`starter/<board>/`) for the M5Stack CoreS3 / Tab5 / CoreP4X (ESP-IDF), the Cheap
Yellow Display (ESP-IDF), the Waveshare RP2350-Touch-LCD-2 and the Pimoroni
PicoSystem (Pico SDK), and the demos built on them (`demo/`).

## Build integration

The repository is a CMake library (`shapoco::gfx`), an ESP-IDF component (`shapo-gfx`)
and a PlatformIO library. See `docsrc/en/intro/getting_started.rst`. The starters already
contain the build files.

For the Arduino IDE and arduino-cli, this repository does not work as a library as it is:
use [sgfx-arduino](https://github.com/shapoco/sgfx-arduino), the same library repackaged
(ESP32 family, RP2040 / RP2350; still experimental). Include `<ShapoGFX.h>` first there.
The features that are opt-in here are on by default in it. Its `src/` is generated from
this repository: fix a bug of the library here, not there. With PlatformIO use this
repository, also with `framework = arduino`.
