# ShapoGFX

<p align="center">
  <img src="docs/image/cover.gif" width="100%" height="auto">
</p>

English | [日本語](README.ja.md)

ShapoGFX is a 2D/3D graphics library for embedded systems.

It provides a 2D drawing API with alpha blending and affine transforms, and a
scanline 3D drawing API with texture mapping and custom shaders.

The library itself never allocates memory dynamically; it works from an arena
the application hands it at initialization, so it runs reliably in embedded
environments with little memory.

## Highlights

### Pixel formats

- GRAY1
- RGB444
- ARGB4444
- RGB565_SWAPPED (for common 16-bit display interfaces)
- RGB565 (opt-in)

Unused formats can be compiled out.

### 2D graphics

- Shapes, lines, polygons and images
- 2D rig animation converted from DragonBones or SVG
- Text in GFXfont and LVGL fonts
- Alpha blending, additive blending, color-key transparency
- Affine transforms (rotation, scaling, translation)

### 3D graphics

- Software renderer based on Z ordering and scanline rasterization
- "Stream rendering", which pipelines rasterization and DMA transfer without
  a large buffer
- Flat and Gouraud shading
- Perspective-correct texture mapping
- Environment mapping
- Alpha blending, additive blending, color-key transparency
- "Custom shaders", which plug application-defined shaders into the rendering
  process
- Static scene graphs with a visitor hook for animation

### Tools

- `img2cpp`: converts images to C++ headers
- `font2cpp`: converts TrueType fonts to C++ headers
- `gltf2cpp`: converts glTF 2.0 models to C++ headers
- `dbones2cpp`: converts DragonBones armatures to C++ headers
- `svg2cpp`: converts SVG pictures and SMIL animations to C++ headers

## Live demos

Live demos that run in the browser.

[![Graphics2D](./docs/image/demo-thumb-demo2d.png)](https://shapoco.github.io/shapo-gfx/example/demo2d/)
[![2D Rig](./docs/image/demo-thumb-demorig.png)](https://shapoco.github.io/shapo-gfx/example/demorig/)
[![Graphics3D](./docs/image/demo-thumb-demo3d.png)](https://shapoco.github.io/shapo-gfx/example/demo3d/)
[![Shader3D](./docs/image/demo-thumb-shader3d.png)](https://shapoco.github.io/shapo-gfx/example/shader3d/)
[![Grassland3D](./docs/image/demo-thumb-grassland3d.png)](https://shapoco.github.io/shapo-gfx/example/grassland3d/)

## Applications

|Application|Description|Devices|
|:---|:---|:---|
|[Devour Sphere](https://github.com/shapoco/devour-sphere)|3D shooter|RP2350, RP2040, ESP32-S3, ESP32-P4|

## Installation and usage

See the [reference manual](https://shapoco.github.io/shapo-gfx/ref/).

Per-board starter projects are in [sgfx-examples](https://github.com/shapoco/sgfx-examples).
Coding agents that build an application with ShapoGFX should start from [AGENTS.md](AGENTS.md).

## Repository layout

```
include/shapoco/gfx2d/   2D API and shared types (pixel formats, Surface, Graphics2D, fonts, vg, rig)
include/shapoco/gfx3d/   3D renderer (Graphics3D, shapes, static scenes, math)
src/                     implementation
bin/                     img2cpp, font2cpp, gltf2cpp, dbones2cpp, svg2cpp and their requirements
library.json             PlatformIO manifest
lvgl_shim/               lvgl.h stand-in for LVGL font files generated without --lv-include (see include/shapoco/gfx2d/lv_font_conv.h)
example/wasm/            demo2d, demo3d, demorig, grassland3d, shader3d (WASM and native entry points)
example/common/          the demos' scenes (demo2d, demo3d, demorig, grassland3d, shader3d), shared by the WASM and device builds
example/m5*/demorig/     demorig on M5Stack CoreS3 / Tab5 (ESP-IDF projects)
example/m5corep4x/grassland3d/  grassland3d on M5Stack CoreP4X (ESP-IDF project)
example/m5cores3/grassland3d/   grassland3d on M5Stack CoreS3 (ESP-IDF project)
example/m5common/        their shared ESP-IDF components (see its README)
example/cyd/             demo3d and shader3d on the Cheap Yellow Display (ESP32-2432S028R, ESP-IDF projects)
example/rp2350-touch-lcd-2/  demo2d, demo3d, demorig, shader3d on the Waveshare RP2350-Touch-LCD-2 (Pico SDK, see its README)
example/rp2common/       their shared RP2350 front end (panel, touch, dual-core frame loop)
example/picosystem/      demo3d on the Pimoroni PicoSystem (RP2040, Pico SDK, see its README)
assets/                  sources of the demos' models and pictures, and the scripts that generate them
docs/                    published site: demo pages and their WASM builds
docsrc/                  Sphinx sources of the manual, deployed to /ref/ by CI
                         (`make -C docsrc preview` to read it locally)
test/                    self-checking tests
```

## License

ShapoGFX itself is under the MIT license.
See [LICENSE](LICENSE) for details.
