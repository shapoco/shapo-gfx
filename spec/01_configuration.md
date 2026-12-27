# Configuration

## Macros

The format macros and `SHAPOGFX_COORD_BITS` are defined in `config.hpp`; the others are
defaulted inside `src/` (`src/gfx2d/internal.hpp`, `src/gfx3d/gfx3d.cpp`, the
`arch` headers, `src/common/arch_detect.hpp`, `src/common/pie.hpp`).

| Macro | Default | Effect |
|---|---|---|
| `SHAPOGFX_FORMAT_GRAY1` | 1 | Enable the GRAY1 format |
| `SHAPOGFX_FORMAT_RGB444` | 1 | Enable the RGB444 format |
| `SHAPOGFX_FORMAT_ARGB4444` | 1 | Enable the ARGB4444 format |
| `SHAPOGFX_FORMAT_RGB565_SWAPPED` | 1 | Enable the RGB565_SWAPPED format |
| `SHAPOGFX_FORMAT_RGB565` | 0 | Enable the RGB565 (native byte order) format |
| `SHAPOGFX_COORD_BITS` | 11 | Bits of a screen coordinate and of a surface's width and height (1..15). Wider or taller surfaces are rejected (see [Coordinate range](#coordinate-range-shapogfx_coord_bits)) |
| `SHAPOGFX3D_CORRECT_PERSPECTIVE` | 1 | Perspective correction level of the 3D renderer (0/1/2) |
| `SHAPOGFX3D_PERSPECTIVE_STEP` | 16 | Level 2: pixels between two exact evaluations of the texture coordinates (power of two) |
| `SHAPOGFX3D_GOURAUD_STEP` | 1 (4 on the RP2040 / RP2350) | Pixels between two updates of the vertex color that modulates the texels of a textured, smoothly shaded span (power of two up to 16). 4 saves a few instructions per textured pixel; the color is then constant over groups of 4 pixels (in demo3d 1.3% of the pixels change, mostly by a shade) |
| `SHAPOGFX3D_RP2_INTERP` | 1 on RP2, else 0 | RP2040/RP2350 (Pico SDK): fetch 16-bit texels through the SIO interpolator `interp0` and step the red and green of opaque, untextured, smoothly shaded RGB565 / RGB565_SWAPPED spans through `interp1`. On by default when the target is detected as RP2 (`PICO_RP2040` / `PICO_RP2350`) and `hardware/interp.h` is on the include path; 0 turns it off |
| `SHAPOGFX2D_RP2_INTERP` | 1 on RP2, else 0 | RP2040/RP2350 (Pico SDK): a rotated or sheared `drawImage()` / `drawSilhouette()` of a 16-bit image whose stride is a power of two fetches the pixels through the SIO interpolator `interp0`. Detected like `SHAPOGFX3D_RP2_INTERP`; 0 turns it off |
| `SHAPOGFX2D_FPU_SQRT` | 1 with an FPU, else 0 | The integer square root of the axis-aligned ellipse extents is seeded by the FPU's `sqrtf()` and corrected to the exact floor (the same value as the pure integer root, which a core without an FPU keeps). Detected from the compiler as `SHAPOGFX_ARCH_FPU` (`src/common/arch_detect.hpp`, may be defined by hand: `__ARM_FP`, `__riscv_flen`, the ESP32-S3/P4, x86, AArch64, WebAssembly); 0 or 1 overrides |
| `SHAPOGFX2D_FIXED_POINT` | 0 with an FPU, else 1 | 1 does the per-image and per-bone arithmetic of transformed images and rigs in fixed point instead of float: the inverse and the bounding box of a transformed `drawImage()` / `drawSilhouette()`, the bounds of its polygon, and the matrix products of `rig::Instance` (`pose()`, `draw()`), whose images then reach the pixels without a float operation. For cores where float is a library call (on a Cortex-M3 a rig frame of TexBreakout takes 0.73 times the instructions); with an FPU the float code is the shorter one (see "Transformed drawImage" in [Graphics2D](04_graphics2d.md#semantics) and [Skeletal animation](07_skeletal_animation.md)). Detected like `SHAPOGFX2D_FPU_SQRT`; 0 or 1 overrides. The pictures differ by a pixel here and there on texel boundaries |
| `SHAPOGFX2D_TRANSFORM` | 1 | 2D transforms; 0 removes them (the transform stays the identity, `setTransform()` and friends do nothing) |
| `SHAPOGFX2D_BLEND` | 1 | 2D blend modes other than `ALPHA` and the opacity; 0 removes them (`setBlend()` does nothing) |
| `SHAPOGFX2D_COLOR_KEY` | 1 | Color key of `drawImage()`; 0 removes it (`setColorKey()` does nothing) |
| `SHAPOGFX2D_STACK_DEPTH` | 16 | Levels of the 2D state stack (`pushState()`) |
| `SHAPOGFX2D_RIG` | 1 | Skeletal animation (`rig.hpp`); 0 removes it (`rig::Instance::init()` returns false, the rest does nothing) |
| `SHAPOGFX2D_ANTIALIAS` | 1 | Antialiasing of the vector calls (`fillPath()`, `strokePath()`, `drawPicture()`) and of the area fills under `setAntialias(true)`; 0 removes the coverage code and draws their edges like polygons whatever `setAntialias()` says |
| `SHAPOGFX2D_LVGL_FONT` | 1 | LVGL fonts (`lvfont.h`, the output of lv_font_conv); 0 removes them (`setFont()` of such a font leaves the context without a font; the bundled font data is still compiled, and linked only when referenced) |
| `SHAPOGFX2D_LVGL_FONT_COMPRESSED` | 1 | Compressed LVGL fonts (lv_font_conv without `--no-compress`), whose glyphs are expanded into the scratch memory of the arena; 0 removes the RLE decoder and leaves such a font unusable (`setFont()` sets no font) |
| `SHAPOGFX2D_TEXT_EFFECT` | 1 | Text outlines and shadows (`setTextOutline()`, `setTextShadow()`, `text_effect.cpp`); 0 removes their drawing (the setters still store the state, the text is drawn without effects) |
| `SHAPOGFX2D_UNICODE` | 1 | Strings are UTF-8: `drawString()` and `textMetrics()` decode code points (a byte that is not valid UTF-8 counts as its Latin-1 character); 0 takes every byte as a character |
| `SHAPOGFX3D_HOT_ATTR` | (empty) | Attribute put on the rasterization side (`render()` and the per-span functions, ~14 KB on Cortex-M0+), e.g. `__attribute__((section(".time_critical.gfx3d")))` to run it from RAM on the Pico SDK |
| `SHAPOGFX3D_HOT_INSTANTIATE` | 0 | 1 also instantiates the per-span function templates explicitly with `SHAPOGFX3D_HOT_ATTR` (GCC ignores a section attribute on a template otherwise); see [Placing the rasterization side](12_rendering_pipeline.md#placing-the-rasterization-side) |
| `SHAPOGFX_ARCH_SPLIT_MUL64` | 1 on Cortex-M0/M0+ and ESP8266, else 0 | 3D renderer only. 1 forms 32x32 -> 64-bit products from four 16x16-bit ones inline instead of calling a library routine, for a core whose multiplier yields only the low 32 bits (fixed-point vertex stage, setup, perspective division); same results either way |
| `SHAPOGFX_PIE` | 1 on the ESP32-S3 / ESP32-P4, else 0 | 1 runs the rows of an RGB565 / RGB565_SWAPPED target through the 128-bit SIMD unit of the chip (the PIE, `src/common/pie.hpp`): fills, blends and additive blends of one color, Colors with alpha (gradients, antialiased edges, LVGL glyphs), ARGB4444 sprites (plain, scaled and transformed), 1-bit masks (text, `drawBitmap()`), and the one-color spans, line fills and opaque or alpha-blended 16-bit textured spans of the 3D renderer (which then take the vertex color of a smooth span per block of 8 pixels, like `SHAPOGFX3D_GOURAUD_STEP` 8). Same pixels as the portable code, 3 to 7 times fewer cycles per pixel (see [Architecture layer](02_architecture_layer.md)). Not for drawing from an interrupt handler |
| `SHAPOGFX_ARCH_WORD_LOADS` | 1 on the ESP8266, else 0 | 1 reads the source pixels of a scaled or transformed `drawImage()` / `drawSilhouette()` (GRAY1 and the 16-bit formats) and the bits of `drawBitmap()` and of text as the aligned 32-bit word around them, for a core where an 8- or 16-bit load from constant data is slow (the ESP8266 emulates it in an exception handler when the data is in flash). Needs a little-endian CPU; same pixels either way (see [Architecture layer](02_architecture_layer.md)) |
| `SHAPOGFX3D_FIXED_POINT` | 0 | Vertex stage and primitive setup in fixed point, for cores without an FPU (see [Fixed-point vertex stage](12_rendering_pipeline.md#fixed-point-vertex-stage-shapogfx3d_fixed_point)). Read by `scalar.hpp` too, where it makes the numbers of a vertex shader 16.16 fixed point ([Custom shaders](10_custom_shaders.md#the-numbers-of-a-vertex-shader-scalarhpp)): an application with vertex shaders must be compiled with the same value (the CMake option and the Kconfig symbol pass it on as a public definition; a mismatch does not link) |
| `SHAPOGFX3D_ENV_MAP_DISC` | 0 | **Deprecated, to be removed.** 1: environment maps in the disc projection of version 1.31 and older instead of the equirectangular one (see [Environment mapping](09_scene_construction.md#environment-mapping)). Read by `math3d.hpp` too, so the application must be compiled with the same value |
| `SHAPOGFX3D_DEPTH_BITS` | 32 | Depth resolution of the records: 32 (8.24) or 16 (a 2.14 value evaluated in 1.15, 4 bytes less per record with depth; see [Memory management](11_memory_management.md)) |
| `SHAPOGFX3D_COMPACT_RECORDS` | 0 | Smaller primitive records (see [Record sizes](#record-sizes)): 1 stores the depth and texture-coordinate planes with 16-bit gradients, 2 also the edges of the header with 16-bit slopes; in the demo scenes 7 to 13% less triangle buffer at level 1 and 17 to 19% at level 2, for a 1 to 4% lower frame rate |
| `SHAPOGFX3D_TEXTURE` | 1 | Texture and environment mapping |
| `SHAPOGFX3D_GOURAUD` | 1 | Gouraud shading; 0 selects flat shading |
| `SHAPOGFX3D_BLEND` | 1 | Translucency |
| `SHAPOGFX3D_LINES` | 1 | `LINES` / `LINE_STRIP` / `LINE_LOOP` primitives |
| `SHAPOGFX3D_POINTS` | 1 | `POINTS` primitives |
| `SHAPOGFX3D_SHADER` | 0 | Custom shaders (`shader.hpp`, see [Custom shaders](10_custom_shaders.md)). 0 ignores `Material::shader` |
| `SHAPOGFX3D_FOG` | 0 | Fog (see [Fog](09_scene_construction.md#fog-shapogfx3d_fog)). 0 ignores `enableFog()` and `enableFogExp()` |
| `SHAPOGFX3D_DEPTH_OUTPUT` | 0 | The depth output of `render()` and of streaming (see [Depth output](12_rendering_pipeline.md#depth-output-shapogfx3d_depth_output)). 0 ignores `DepthOutput` and `StreamConfig::depth` |
| `SHAPOGFX3D_DEPTH_MAP` | 0 | Depth maps drawn while the scene is built, for shadow maps (see [Depth maps](09_scene_construction.md#depth-maps-shapogfx3d_depth_map)). 0 makes `beginDepthMap()` do nothing |
| `SHAPOGFX3D_INTERSECT` | 0 | 1 cuts spans that pass through each other where their depths are equal, so that intersecting surfaces meet in the right line (see [Intersecting surfaces](12_rendering_pipeline.md#intersecting-surfaces-shapogfx3d_intersect)). 0 shows the one that is nearer at the center of their overlap |
| `SHAPOGFX3D_SKIN` | 0 | Skinning: vertex buffers with `VertexBuffer::weights` moved by the joint matrices of `setSkin()` (see [3D skeletal animation](13_3d_skeletal_animation.md#skinning-shapogfx3d_skin)). 0 ignores both, and skinned meshes are drawn in their bind pose |
| `SHAPOGFX3D_SKIN_JOINTS` | 64 | Joint matrices of `setSkin()` that are used (1..256); the fixed-point build keeps their conversion in the arena, 48 bytes each |
| `SHAPOGFX3D_RIG` | 1 | Keyframe animation of 3D scenes (`gfx3d/rig.hpp`); 0 removes it (`rig::Instance::init()` returns false, the rest does nothing) |
| `SHAPOGFX3D_STACK_DEPTH` | 16 | Levels of the matrix stack (`pushState()`) |
| `SHAPOGFX3D_VCACHE_SIZE` | 64 | Entries of the vertex cache (power of two) |
| `SHAPOGFX3D_LAYER_MAX` | 8 | Layers a scene can hold (1..128) |

## Scope of the macros

Every macro below `SHAPOGFX3D_` is read by `src/gfx3d/*.cpp` only (except
`SHAPOGFX3D_FIXED_POINT` and `SHAPOGFX3D_ENV_MAP_DISC`, which the headers read as well), and every
`SHAPOGFX2D_` macro by `src/gfx2d/*.cpp` only (`SHAPOGFX_PIE` and the
`SHAPOGFX_ARCH_*` macros, read by `src/` only, likewise); they change no public type, so
translation units cannot disagree about them. A 2D feature turned off keeps its
functions and state members, which are then ignored, so application code compiles
unchanged. `SHAPOGFX_COORD_BITS`
lives in `config.hpp` like the format macros and must have the same value in every
translation unit (the CMake option passes it on as a public definition).

## ESP-IDF (Kconfig)

Under ESP-IDF the repository is a component: its `CMakeLists.txt` hands over to
`cmake/esp_idf.cmake` when `ESP_PLATFORM` is set, and `idf_component.yml` is its
manifest. The component is named after its directory, `shapo-gfx`. The macros of
the table above other than `SHAPOGFX3D_RP2_INTERP`, `SHAPOGFX2D_RP2_INTERP`,
`SHAPOGFX3D_HOT_ATTR`, `SHAPOGFX3D_HOT_INSTANTIATE`,
`SHAPOGFX_ARCH_SPLIT_MUL64` and `SHAPOGFX_ARCH_WORD_LOADS` are Kconfig symbols of the same name
(`CONFIG_SHAPOGFX_FORMAT_GRAY1`, ...) with the same defaults; the format macros
`SHAPOGFX_COORD_BITS`, `SHAPOGFX3D_FIXED_POINT` and `SHAPOGFX3D_ENV_MAP_DISC` are passed on to the components
that require `shapo-gfx`. `SHAPOGFX3D_DEPTH_BITS` is the choice
`CONFIG_SHAPOGFX3D_DEPTH_BITS_32` / `_16`, and `SHAPOGFX2D_FPU_SQRT` and
`SHAPOGFX2D_FIXED_POINT` the choices `CONFIG_SHAPOGFX2D_FPU_SQRT_AUTO` / `_ON` /
`_OFF` and `CONFIG_SHAPOGFX2D_FIXED_POINT_AUTO` / `_ON` / `_OFF`, where `AUTO`
leaves the detection to the library.

## Coordinate range (`SHAPOGFX_COORD_BITS`)

`SHAPOGFX_COORD_BITS` bounds what the renderers have to handle: a surface or a 3D
screen wider or taller than `SHAPOGFX_COORD_MAX` (`2^bits - 1`) pixels is rejected
-- `Graphics2D::setTarget()` leaves the context without a target, like a surface in
a disabled format, and `Graphics3D::init()` leaves the renderer uninitialized.
Within the limit every screen coordinate fits 16 bits and every product of two
coordinate differences 32 bits, which is what lets the 2D line and polygon walkers
and the 3D span stage do without 64-bit arithmetic. The public types (`int`,
`Rect`, `vec2i`, `Surface::width`) do not change.

## Optional features of the 3D renderer

Turning a feature off removes its code and shrinks the per-triangle and per-span
working memory, so the same arena holds more geometry. The members it covers are
then ignored at run time, exactly like a surface in a disabled pixel format, so
scene data written for the full renderer still compiles and draws.

| Off | Effect on the picture |
|---|---|
| `SHAPOGFX3D_TEXTURE` | `Material::texture` and the `TEXTURE` / `ENV_MAP` flags are ignored; materials draw in their plain lit color |
| `SHAPOGFX3D_GOURAUD` | A primitive takes the color of its first vertex instead of interpolating, so smoothly shaded surfaces become faceted |
| `SHAPOGFX3D_BLEND` | Everything is drawn opaque; the blend mode and the alpha of an ARGB4444 texture are ignored |
| `SHAPOGFX3D_LINES` | Line primitives draw nothing, and so do `putLine()` and `putWireCube()` |
| `SHAPOGFX3D_POINTS` | Point primitives draw nothing |
| `SHAPOGFX3D_SHADER` (off by default) | `Material::shader` is ignored; the material draws the standard way |
| `SHAPOGFX3D_FOG` (off by default) | No fog |
| `SHAPOGFX3D_DEPTH_OUTPUT` (off by default) | Nothing; `render()` writes no depth |
| `SHAPOGFX3D_DEPTH_MAP` (off by default) | Nothing; a `DepthMap` stays as the application left it and `DepthMapWalker` reads it as such |
| `SHAPOGFX3D_INTERSECT` (off by default) | The line where surfaces pass through each other is jagged |
| `SHAPOGFX3D_SKIN` (off by default) | Skinned meshes stay in their bind pose |

### Record sizes

A primitive is stored in the record layout it needs, so turning a feature off is
not the only way to shrink it: a flat or untextured primitive of a full build
costs no more than one of a build without the feature. Bytes per record on a
32-bit target at the default perspective level, not counting the entry that
indexes it (8 bytes with one render context, see
[Memory management](11_memory_management.md#triangle-buffer)):

| Record | Bytes | `COMPACT_RECORDS` 1 | 2 | Selected by |
|---|---|---|---|---|
| header and flat color | 44 | 44 | 36 | — |
| + depth plane | 56 (52) | 52 | 44 | a layer without `LayerFlags::NO_DEPTH` |
| + interpolated color | 72 (68) | 68 | 60 | three differing vertex colors (`SHAPOGFX3D_GOURAUD`) |
| + texture coordinates | 100 (96) | 84 | 76 | a textured material (`SHAPOGFX3D_TEXTURE`) |
| all of them | 116 (112) | 100 | 92 | |

In parentheses: with `SHAPOGFX3D_DEPTH_BITS=16` (with `SHAPOGFX3D_COMPACT_RECORDS`
the depth plane is 8 bytes at either depth resolution). The header (40 bytes, 32 at
`SHAPOGFX3D_COMPACT_RECORDS` level 2) holds the
edges or end points, a 16-bit sort key, the row range, the reference column of the
planes and the rasterizer index; the texture pointer lives in the texture part
together with the logarithms of the texture's width, height and stride (computed
once per primitive; the texel walkers need them per span), so an untextured
record carries no material. The depth plane is 8.24 in 12 bytes, or
with 16 bits of depth a 2.14 value and two 16-bit gradients whose scale is chosen
per record in 8 bytes (the gradient is quantized to 2^-15 of its own magnitude, the
value to 2^-14 NDC: surfaces that cross far from the camera may swap slightly
earlier or later where they meet). Interpolated colors are 10.6 values and 8.8
gradients (18 bytes, 20 with alignment); gradients beyond 127 levels per pixel (a sliver seen edge on)
do not fit, and such a primitive is stored flat in the color of its first vertex.
The 8.8 gradients drift by at most 1 of 255 levels in 512 pixels; the start value is
made exact on the screen (see [Rendering pipeline](12_rendering_pipeline.md)), so a
primitive that reaches far beyond it drifts no more than one inside it.

`SHAPOGFX3D_COMPACT_RECORDS` trades a little precision and setup time for
smaller records; the pictures are practically the same (a pixel here and there
where two surfaces meet at nearly the same depth, or at the end of a line):

- Level 1 stores the depth plane (with 32-bit depth) as an 8.24 value and two
  16-bit gradients, and each texture-coordinate plane as a 32-bit value and two
  16-bit gradients. A plane's gradients share a scale (a shift of 0..15 bits,
  chosen per plane and record so that the larger one fits); the depth plane keeps
  its shift in the low 4 bits of the value, the texture part in two bytes, and the
  logarithms of the texture's width and height share a byte (8 bytes less with
  depth, 12 with texture coordinates). The rounding error of a gradient grows
  linearly from the reference column of the record, where the value is exact on
  the screen, by at most 2^-15 of the gradient per pixel: 512 pixels away a
  texture coordinate is off by 1/64 of its step per pixel.
- Level 2 also packs the header's geometry into 18 bytes instead of 26 (the edges
  and the reference column; 8 bytes less in every record): each of the three edges of a triangle keeps its 16.16
  x on its first row, whose 5 low bits (1/2048 px) hold the exponent of the
  edge's slope, and a 16-bit mantissa of the slope. A slope is rounded to 15
  significant bits of its magnitude (an edge of one pixel per row drifts by at
  most 1/64 px over 512 rows), and it is
  the same for both triangles that share an edge, because the edge's start, slope
  and first row are computed from its two end points only: adjacent triangles
  still meet without gaps or overlap. The reference column of the planes is the
  integer part of the third edge's x; lines and points use the same 18 bytes in
  their own way.

Every level is a build option of `src/gfx3d/gfx3d.cpp` only, with the same API;
`primitiveBytes()` and the statistics report the sizes of the build at hand.

Turning a feature off removes the corresponding layouts and their code. A span
is 16 bytes in every configuration -- its pixel range, its layer and pointers to
its record and to the next span -- because its attributes are evaluated from the
record when it is drawn; the pool holds `Config::spanCapacity` of them.

## Pixel formats

Disabling a format removes its code from both renderers: the pixel cursors, the 2D
per-format row operations, the 3D texture samplers and (for output formats) the 3D
rasterizer table. Surfaces or textures in a disabled format are ignored at run time.
An output format of the 3D renderer is the largest item: its rasterizer table
instantiates the pixel loop for every texture format, blend mode and shading, about
14 KB of code on a Cortex-M33 and 20 KB on a Cortex-M0+ (the part that
`SHAPOGFX3D_HOT_ATTR` places in RAM). This is why RGB565 is off by default: an
application that draws into it enables it with `SHAPOGFX_FORMAT_RGB565=1` and
should then disable RGB565_SWAPPED (`SHAPOGFX_FORMAT_RGB565_SWAPPED=0`) unless it uses both.
The format macros must have the same values in every translation unit.
