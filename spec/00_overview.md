# Overview

ShapoGFX is a set of 2D/3D graphics libraries for embedded systems, written in
portable C++17 with no platform dependencies.

- Namespaces: `shapoco::gfx2d` (2D API and shared types), `shapoco::gfx3d` (3D renderer),
  `shapoco::gfx` (version constants and internal helpers)
- Pixel formats: GRAY1, RGB444, ARGB4444, RGB565_SWAPPED, RGB565 (see [Basic types](03_basic_types.md#pixel-formats-pixelhpp))
- Low memory: no frame buffer, no Z buffer; the 3D renderer works scanline by scanline
- No dynamic allocation inside the library; the 3D renderer's working memory comes from
  a user-supplied arena, and so do the 2D API's state stack and scratch memory (the 2D API
  draws without one too)
- Image data (vertex arrays, textures, fonts) is referenced, not copied, so it may live in flash

## Source layout

```
include/shapoco/gfx2d/   2D API and shared types
include/shapoco/gfx2d/font/  bundled GFXfont fonts (included by fonts.hpp)
include/shapoco/gfx3d/   3D renderer
src/gfx2d/, src/gfx3d/   implementation
src/common/              internal helpers of both renderers (integer math, target detection, PIE SIMD kernels)
src/gfx2d/internal.hpp   internal declarations of the 2D renderer (options, spans, access)
src/gfx2d/graphics2d.cpp 2D row operations, state, rectangles, lines, text
src/gfx2d/shapes.cpp     2D ellipses, arcs, rings, rounded rectangles, polygons
src/gfx2d/images.cpp     2D images and 1-bit masks (bitmaps, glyphs)
src/gfx2d/lvfont.cpp     2D LVGL fonts (glyph lookup, kerning, RLE decoder, coverage glyphs)
src/gfx2d/font/*.cpp     the bundled LVGL fonts (generated, assets/2d/lvfont/make_fonts.py)
src/gfx2d/vg.cpp         2D vector graphics (paths, brushes, strokes, pictures)
src/gfx2d/rig.cpp        2D skeletal animation (rig::Instance, drawBind)
src/gfx2d/arch.hpp       architecture hooks of the 2D renderer (internal; FPU square root, PIE dispatch, RP2 interpolator, ESP8266 word loads)
src/gfx3d/rig.cpp        3D keyframe animation (rig::Instance)
src/gfx3d/metaballs.cpp  3D metaballs (putMetaballs)
src/gfx3d/arch/          architecture hooks of the 3D renderer (internal; generic, split 64-bit multiply, RP2)
lvgl_shim/               lvgl.h stand-in for LVGL font files generated without --lv-include
bin/                     conversion tools (img2cpp, font2cpp, gltf2cpp, dbones2cpp, svg2cpp, envmap2equirect)
assets/                  sources of the bundled fonts
cmake/esp_idf.cmake, Kconfig, idf_component.yml   ESP-IDF component
library.json             PlatformIO manifest
docs/                    the site (CI builds the user guide from docsrc/ into ug/)
test/                    self-checking tests
```

Users include `shapoco/gfx2d/gfx2d.hpp` and/or `shapoco/gfx3d/gfx3d.hpp` (and the
optional `shapoco/gfx2d/fonts.hpp`, `lvfonts.hpp`, `lv_font_conv.h`, `surface_alloc.hpp`, `strip_queue.hpp`, `noise.hpp`
and `rig.hpp`, and `shapoco/gfx3d/shader.hpp` for custom shaders and `rig.hpp` for
keyframe animation) and compile
`src/gfx2d/*.cpp`, `src/gfx2d/font/*.cpp` (the bundled LVGL fonts) and `src/gfx3d/*.cpp`. Header guards and compile-time options use
the prefixes `SHAPOGFX_` (shared), `SHAPOGFX2D_` and `SHAPOGFX3D_`.

[sgfx-arduino](https://github.com/shapoco/sgfx-arduino) (experimental) is an Arduino library
generated from `include/` and `src/`. It turns on the options that are opt-in here, and
`SHAPOGFX3D_FIXED_POINT` on the RP2040.

## Version (`version.hpp`)

gfx2d and gfx3d are released together and share one version number, defined in
`include/shapoco/gfx2d/version.hpp` and included by `config.hpp`, so it is visible
through either umbrella header. `SHAPOGFX_VERSION_MAJOR`, `_MINOR` and `_PATCH` are
the components, `SHAPOGFX_VERSION_STRING` the `"major.minor.patch"` string and
`SHAPOGFX_VERSION` the single integer `0x00MMmmpp` for `#if` comparisons
(`SHAPOGFX_MAKE_VERSION(major, minor, patch)` builds one). The same values are
available as `constexpr` constants `shapoco::gfx::VERSION_MAJOR`, `VERSION_MINOR`,
`VERSION_PATCH`, `VERSION` and `VERSION_STRING`. The number must match `"version"`
in `library.json` and in `idf_component.yml`; each release is tagged `v<version>`
in git.
