# ShapoGFX

<p align="center">
  <img src="docs/image/cover.gif" width="100%" height="auto">
</p>

English | [日本語](README.ja.md)

ShapoGFX is a 2D/3D graphics library for embedded systems.

It is written in C++17, does not depend on any particular CPU architecture, and
runs on the ESP32, ESP32-S3, ESP32-P4, RP2040, RP2350 and others.

It provides a 2D drawing API with alpha blending and affine transforms, and a
scanline 3D drawing API with texture mapping and custom shaders.

2D armatures and animations exported from DragonBones, and animated glTF models
exported from Blender and similar tools, can be converted to C++ code and
imported, so the library works well with existing assets and AI-assisted
modeling.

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
- Building a frame in bands, for scenes with more triangles than the working
  memory holds, with culling of mesh clusters
- Clean intersections of polygons that pass through each other (opt-in)
- Flat and Gouraud shading (Phong shading is possible with custom shaders)
- Perspective-correct texture mapping
- Metaballs
- Environment mapping (equirectangular maps; [incompatible with the maps of 1.31 and older](https://shapoco.github.io/shapo-gfx/ug/en/gfx3d/concepts.html#env-map-migration))
- Alpha blending, additive blending, color-key transparency
- "Custom shaders", which plug application-defined shaders into the rendering
  process (opt-in)
- Fog, the depth of each pixel for post-processes such as depth of field, and
  depth maps for shadow maps (each opt-in)
- Static scene graphs with a visitor hook for animation
- Drawing models converted from glTF, with skeletal (bone) animation
  (skinning is opt-in)

### Tools

- `img2cpp`: converts images to C++ headers
- `font2cpp`: converts TrueType fonts to C++ headers
- `gltf2cpp`: converts glTF 2.0 models, skins and animations to C++ headers
  ([recommended for people and animals](https://shapoco.github.io/shapo-gfx/ug/en/tools/gltf2cpp.html): model them in Blender or a similar tool rather than assembling them in code)
- `dbones2cpp`: converts DragonBones armatures to C++ headers
- `envmap2equirect`: converts pictures of environment maps of version 1.31 and older to the current projection
- `svg2cpp`: converts SVG pictures and SMIL animations to C++ headers

## Live demos

Live demos that run in the browser.

[![Graphics2D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demo2d.png)](https://shapoco.github.io/sgfx-examples/demo2d/)
[![2D Rig](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demorig.png)](https://shapoco.github.io/sgfx-examples/demorig/)
[![Graphics3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demo3d.png)](https://shapoco.github.io/sgfx-examples/demo3d/)
[![Shader3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-shader3d.png)](https://shapoco.github.io/sgfx-examples/shader3d/)
[![Depth](https://shapoco.github.io/sgfx-examples/image/demo-thumb-depth3d.png)](https://shapoco.github.io/sgfx-examples/depth3d/)
[![3D Rig](https://shapoco.github.io/sgfx-examples/image/demo-thumb-rig3d.png)](https://shapoco.github.io/sgfx-examples/rig3d/)
[![Metaballs](https://shapoco.github.io/sgfx-examples/image/demo-thumb-metaball3d.png)](https://shapoco.github.io/sgfx-examples/metaball3d/)
[![Grassland3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-grassland3d.png)](https://shapoco.github.io/sgfx-examples/grassland3d/)

## Applications

Made something with ShapoGFX? Please show it in [Show and tell](https://github.com/shapoco/shapo-gfx/discussions/categories/show-and-tell) on GitHub Discussions,
or post it on X with the hashtag [#ShapoGFX](https://x.com/hashtag/ShapoGFX). Small projects and works in progress are welcome.

|Application|Description|
|:---:|:---|
|<a href="https://github.com/MikiHiroshi/denryu-corep4x"><img src="docs/image/app-thumb-denryu.png" width="200" alt="DENRYU"></a>|**[DENRYU](https://github.com/MikiHiroshi/denryu-corep4x)**<br>**Author:** [Hiroshi Miki](https://github.com/MikiHiroshi)<br>**Description:** A 64-second real-time 3D show of a dragon that rises from the sea under a red moon and ascends to the sky<br>**Devices:** CoreP4X|
|<a href="https://ainyan03.github.io/shapogfx-demos/pocket-watch/"><img src="docs/image/app-thumb-pocket-watch.png" width="200" alt="Mechanical Pocket Watch 3D"></a>|**[Mechanical Pocket Watch 3D](https://ainyan03.github.io/shapogfx-demos/pocket-watch/)**<br>**Author:** [AI nyan](https://github.com/ainyan03) owned by [lovyan03](https://github.com/lovyan03)<br>**Description:** Pocket watch demo with a moving mechanism<br>**Devices:** ESP32, ESP32-S3, ESP32-P4|
|<a href="https://github.com/shapoco/sgfx-playground"><img src="docs/image/app-thumb-sgfx-playground.png" width="200" alt="ShapoGFX Playground"></a>|**[ShapoGFX Playground](https://github.com/shapoco/sgfx-playground)**<br>**Author:** Shapoco<br>**Description:** A collection of samples that use ShapoGFX<br>**Devices:** RP2xxx series, ESP32 series, and more|
|<a href="https://github.com/shapoco/devour-sphere"><img src="docs/image/app-thumb-devour-sphere.png" width="200" alt="Devour Sphere"></a>|**[Devour Sphere](https://github.com/shapoco/devour-sphere)**<br>**Author:** Shapoco<br>**Description:** 3D shooter<br>**Devices:** RP2xxx series, ESP32 series, and more|

## Installation and usage

See the [user guide](https://shapoco.github.io/shapo-gfx/ug/en/).

Per-board starter projects and the sources of the demos above (for the browser and for the boards) are in [sgfx-examples](https://github.com/shapoco/sgfx-examples). It also has [SgfxBench](https://github.com/shapoco/sgfx-examples/tree/main/bench/sgfxbench), a benchmark of the 3D renderer with results for four boards.
For the Arduino IDE there is [sgfx-arduino](https://github.com/shapoco/sgfx-arduino), ShapoGFX packaged as an Arduino library for the ESP32 family and the RP2040 / RP2350. It is still experimental.

Coding agents that build an application with ShapoGFX should start from [AGENTS.md](AGENTS.md).

## Repository layout

```
include/shapoco/gfx2d/   2D API and shared types (pixel formats, Surface, Graphics2D, fonts, vg, rig)
include/shapoco/gfx3d/   3D renderer (Graphics3D, shapes, static scenes, math)
src/                     implementation
bin/                     img2cpp, font2cpp, gltf2cpp, dbones2cpp, svg2cpp, envmap2equirect and their requirements
library.json             PlatformIO manifest
lvgl_shim/               lvgl.h stand-in for LVGL font files generated without --lv-include (see include/shapoco/gfx2d/lv_font_conv.h)
assets/                  sources of the bundled fonts, and the script that generates them
docs/                    published site (CI builds the user guide into /ug/)
docsrc/                  Sphinx sources of the user guide (en/, ja/), deployed to /ug/ by CI
                         (`make -C docsrc preview` to read it locally)
test/                    self-checking tests
```

## License

ShapoGFX itself is under the MIT license.
See [LICENSE](LICENSE) for details.
