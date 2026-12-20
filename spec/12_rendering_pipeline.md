# Rendering pipeline

## `beginRender()`

Sorts the entries of each layer (never the records) farthest first by the average
view-space z of the primitive's vertices, as a 16-bit key with the ordering of z (the
float build keeps the sign, the exponent and 7 bits of mantissa, the fixed-point
build a 5-bit exponent and 10 bits of mantissa of the 16.16 value, so depths within
1/128 or 1/1024 of each other tie); equal keys keep the order the primitives were
added in. The sort is a radix sort of the key in two passes of 8 bits (the second
skipped when every key of the layer shares its high byte), with the links of render
context 0, unused until `render()`, as its scratch space: two to four sequential
passes over the entries instead of the n log n record lookups of a comparison sort.
Layers with `LayerFlags::NO_DEPTH` are left in the order they were added. Depth
order between opaque spans of one layer is resolved by depth comparison in
`render()`, so this sort primarily determines the compositing order of translucent
primitives.

`beginRender()` also places the scanline links of every render context, so
`render()` requires it: called without it for the scene at hand (or after more
primitives were added), `render()` draws nothing.

## `render()`

The target format selects a rasterizer table and a fill function once per call;
RGB565_SWAPPED, RGB565 and RGB444 are supported (others return without drawing). The region is
clipped to the screen and to the destination surface.

For every scanline of the region, a list of the triangles that start intersecting on
that line is built (in depth order, layer by layer) from the row ranges
`beginRender()` stored next to the entries, a contiguous array of 4 bytes per
primitive, so a call for a band of rows scans that array rather than the header of
every record. For each scanline this list is
merged into the active list, triangles that have been passed are removed, and then:

1. The span lists are cleared.
2. For each active triangle, farthest first:
    1. The kind of the primitive (triangle, line, point) selects the span builder,
       which reads only the record's header; the rest of the layout (layer, flat and
       textured flags) is recovered when the span is drawn, so a primitive costs
       only the attributes it has.
    2. The two edges crossing the scanline give the span's pixel range: a span is
       only that range, the layer and a pointer to the record. Each edge is
       stored as its x at the center of the first row it is used on plus its
       step per row, both 16.16 px, so the x on a row is one 32-bit
       multiply-add. The stored x is derived from the edge's upper vertex
       (`x + floor(slope * (row center - y))`), which makes the x of a shared
       edge bit-identical in both triangles on every row: no pixel center falls
       between them.
    3. An opaque span is inserted into a list sorted by x that never overlaps.
       Which of two overlapping spans is nearer is decided in this order: spans
       reach the list in layer order, so one from another layer is the one added
       later and therefore in front; inside a layer without depth the later span
       wins for the same reason; otherwise the NDC depths of the two records' depth
       planes are compared at the pixel at the center of the overlapping interval.
       The overlapping part of the farther span is removed; cutting a span only
       moves its ends. Within a layer this does not rely on the per-primitive sort
       order alone, so large and small polygons are ordered correctly. The search
       for the place of a span starts from a hint per 16 columns of the screen (an
       opaque span of the row that ends before those columns, kept while it is in
       the list) instead of the head of the list, so a row of many spans is not
       walked from its left end for every span.
       A translucent span is set aside, in this order, until the row's opaque spans
       are final.
3. The translucent spans set aside are tested against the final opaque spans only:
   the parts behind an opaque span are dropped, the rest go to the translucent list
   in insertion order. The decision is the one the insertion order would give: the
   later layer is in front, and the later primitive in a layer without depth;
   otherwise the depths at the center of the overlap, equal depths in favor of the
   primitive that comes later. The search for the first overlapping opaque span
   starts from an index per 16 columns. No opaque span has to clip the translucent
   spans before it, which made a row of many opaque and translucent spans cost
   their product.
4. The opaque spans are rasterized in x order. The gaps are filled with the clear
   color when clearing is enabled and left untouched otherwise. Then the translucent
   spans are composited in list order according to their blend mode. Only now,
   and only for the spans that are drawn, are the color and the texture
   coordinates evaluated at the span's first pixel from the record's planes,
   with the plane's `dx` as the per-pixel increment. A flat primitive stores one
   color instead of three planes, so its span takes it as a constant.

Everything in `render()` is 32-bit integer arithmetic, in the float build as in
the fixed-point one. Each attribute of a record is a plane: its value at the
center of a reference pixel (column `xa` on the first row, next to the
primitive) and its two per-pixel gradients, in the attribute's own format --
depth 8.24 (NDC; with 16 bits a 2.14 value), color a 10.6 value with 8.8 gradients
(0..255, evaluated in 8.8), texture coordinates 16.16 texels (with
`SHAPOGFX3D_COMPACT_RECORDS` the depth and texture gradients are 16-bit values
with a per-plane shift, see [Record sizes](01_configuration.md#record-sizes)). It is
evaluated at a pixel as `a0 + dx * (x - xa) + dy * (y - yMin)` in wrapping
32-bit arithmetic: at any pixel the primitive covers, the true value lies
within the range of its vertex values, so the sum is right even where a
product wraps. A plane whose gradients would exceed 2^30 in its format (a
sliver seen edge on) is stored constant instead. The color value is chosen so that
the plane with its rounded gradients is exact at the screen column nearest to `xa`
rather than at `xa` itself, which may lie thousands of pixels off the screen (a wall
beside the camera): the rounding then adds up over no more than the screen. The setup computes the records
in float (or in fixed point, see "Fixed-point vertex stage" below) once per primitive; the float build
first clips a triangle or a line that reaches beyond the guard band of the
16.16 coordinates (+-8191 px, +-32767 px from 13 coordinate bits on) in screen
space, where every stored attribute is linear, so far-off vertices cost a few
extra records but no accuracy.

Per-pixel processing is integer only. The inner loop is specialized for each
combination of blend mode (3) x texture format (none + 5) x flat (all three vertex
colors equal) x output format (3), selected through a table indexed by the
triangle's precomputed rasterizer index; a flat, opaque, untextured span degenerates
to a plain fill. Texture coordinates wrap with a bit mask, hence the power-of-two
requirement. Output pixels are written through the format's cursor, so RGB444
targets may start at odd x positions.

Vertex colors are always interpolated affinely. The interpolation of texture
coordinates is selected with `SHAPOGFX3D_CORRECT_PERSPECTIVE` (default 1):

- **0**: affine everywhere.
- **1** (default): vertical correction. `(u/w, v/w, 1/w)`, which are linear in screen
  space, are planes of the triangle; at the first and the last pixel of each drawn
  span they are divided to obtain exact `(u, v)`, and the span interior is
  interpolated affinely in fixed point. `1/w` is scaled per primitive by a power of
  two that puts its largest vertex value into [2^28, 2^29) (the scale cancels in the
  division), and a division is one normalized 32-bit division giving a 16-bit
  reciprocal of `1/w` plus two 32x16-bit multiplications (`arch::mulShiftU16`;
  two 16x16 -> 32-bit products each on a Cortex-M0+, which has no 64-bit
  multiply) for `u` and `v`. Per drawn textured span: two such divisions and two 32-bit divisions
  by the span length; costs 12 bytes per textured record. Along a scanline, a
  horizontal surface seen by a camera without roll has constant depth, so this level
  renders such surfaces without distortion; surfaces whose depth varies along the
  scanline keep affine distortion inside each span, while span end pixels (and
  therefore edges shared between triangles) are exact.
- **2**: full correction. `(u/w, v/w, 1/w)` are interpolated across the span and
  divided every `SHAPOGFX3D_PERSPECTIVE_STEP` pixels (default 16) the same way;
  `(u, v)` are interpolated linearly in fixed point in between. Costs one division
  per 16 textured pixels and 12 bytes per textured record.

With `SHAPOGFX3D_RP2_INTERP` (RP2040/RP2350), RGB565_SWAPPED, RGB565 and ARGB4444 texels of
textures with a power-of-two stride (at most 2^16 bytes, at least 2 texels each way)
are addressed by the SIO interpolator `interp0`:
lane 0 maps `u` to the byte offset in the row, lane 1 maps `v` to the row offset,
and one `POP_FULL` per pixel yields the texel address and steps both coordinates.
Other textures use the software walker. Opaque, untextured, smoothly shaded spans
into RGB565_SWAPPED or RGB565 take their red and green from `interp1` (`arch::GouraudRG`): lanes 0
and 1 step r and g (8.16) with `ADD_RAW`, and their shifted and masked values
(`(r >> 8) & 0xF800`, `(g >> 13) & 0x07E0`) sum to the red and green of the pixel in
the `FULL` result; blue is stepped in software. Both paths give the same pixels as
the portable ones, which was checked on the host against an emulation of the
interpolator (`tmp.work`), not on silicon.

## Streaming

`beginStream()`, `stepStream()` and `finishStream()` render the frame through a
[`StripQueue`](03_basic_types.md#strip-queue-strip_queuehpp-optional) in place of
`render()` calls of the application's own:

```c++
using StripHook = void (*)(void *user, const gfx2d::Strip &strip);
struct StreamConfig {
  gfx2d::StripQueue *queue = nullptr;
  int16_t x = 0, y = 0, w = 0, h = 0;   // w or h of 0: up to the screen's edge
  StripHook underlay = nullptr, overlay = nullptr;
};
enum class StreamStatus : uint8_t { DREW, BUSY, DONE };
```

- `beginStream()`, once per frame after `beginRender()`, clips the region to the
  screen and starts the queue's frame. It returns false, and the frame has no
  strips, without a queue, when the region is empty or wider than the queue, or when
  the queue's format is not one `render()` draws to.
- `stepStream(ctx, user)` acquires a strip, calls `underlay`, renders the strip's rows
  with render context `ctx`, calls `overlay` and commits the strip (`DREW`); it
  returns `BUSY` without drawing when no strip is free and `DONE` when every row of
  the frame has been taken, by this context or another.
- `finishStream(ctx, user)` calls `stepStream()` until `DONE`, waiting with the
  queue's `waitFree()` on `BUSY`.
- With several render contexts each core calls `stepStream()` / `finishStream()`
  with its own context: the cores take strips in turn, and the queue sends them in
  the order of their rows. The frame is rendered, and `endRender()` may be called,
  when every context has seen `DONE`; the last strips may still be on their way to
  the panel, which the next `beginStream()` does not disturb.
- The hooks draw 2D under and over the 3D picture of a strip: `user` is the pointer
  of the `stepStream()` call, so each core passes its own `Graphics2D`, sets its
  target to `strip.target` and draws the frame's 2D calls translated by
  `(-strip.x, -strip.y)`; calls outside the strip return early. What an underlay
  draws shows where no primitive covers it only with `disableClear()`.

The three functions are in `src/gfx3d/stream.cpp`, apart from `gfx3d.cpp`, so a
build that runs `gfx3d.cpp` from RAM by object file does not place them there: they
run once per strip, not per span.

The picture is that of `render()` byte for byte. A strip costs one `render()` call,
whose fixed part is a pass over the row ranges of all primitives: on the CYD demo3d
runs about 3% faster with 8-row strips than with 4-row strips where the cores do
not wait for the panel.

## `endRender()`

Currently does nothing; reserved for future use.

## Fixed-point vertex stage (`SHAPOGFX3D_FIXED_POINT`)

The pipeline from a vertex to a primitive record is float by default: the
current matrix and the projection, lighting, the perspective divide, and the
plane setup of every triangle, line and point (Cramer's rule). On a Cortex-M0+
or another core without an FPU every one of those operations is a library call
of 50 to 100 cycles, and a kite of two triangles was measured at 60 us.

With `SHAPOGFX3D_FIXED_POINT=1` all of it is integer. The public API does not
change: positions, matrices and materials stay float, and existing scenes
compile and draw as they are. (The one exception is the interface of a vertex
shader, whose numbers are 16.16 fixed point in this build so that the shader
joins the integer stage without a conversion: see
[The numbers of a vertex shader](10_custom_shaders.md#the-numbers-of-a-vertex-shader-scalarhpp).) What changes is where the conversion happens --
once, at the boundary:

- The current matrix is converted to fixed point (rotation and scale Q18,
  translation 16.16) when it changes, not per vertex (`refreshFixed()`; every
  matrix call marks it dirty). The projection likewise, as the few numbers the
  perspective or orthographic mapping needs (a focal length in 8.8 px, the
  screen center, `m[10]` and `m[14]`); a matrix set any other way goes through
  a Q18 4x4 path. Lights are converted when enabled, material colors once per
  primitive (the vertices of lines and points use those, not the material's
  floats). The parallel light in model space, which a primitive's diffuse
  factors are computed with, is derived when the matrix or the light has
  changed, not for every primitive. A float is converted from its bits (sign,
  exponent, mantissa: a shift and a limit, exactly what the product by a power
  of two, the comparisons and the cast would give), with no float operation.
- A vertex is converted when it is fetched (three float-to-int conversions; a
  `PackedVertex` is decoded in integers instead, its buffer's scale as a
  normalized fixed-point value and its bias in 16.16 converted once per
  primitive, so a glTF mesh costs no float operation per vertex),
  transformed with 32x32 -> 64 multiplies into 16.16 view space, and projected
  with one division: 1/w comes from a normalized reciprocal (one 32-bit
  hardware division gives 16 bits of it, and a quotient is the top 16 bits of
  the dividend times it, a 32-bit product, for about 15 significant bits),
  which also serves the plane setup, where the determinant's reciprocal is
  shared by every gradient of the triangle. Screen coordinates are 16.16 px,
  depth 8.24, colors 8.8.
- The primitive setup computes the same integer records as the float build
  (see [`render()`](#render)), with 64-bit products and the normalized
  reciprocal where the float build uses float; `render()` is the same code in
  both builds.

Limits the float path does not have: view-space coordinates within +-32767
model units; rotation and scale entries within +-2048; screen coordinates are
clamped to the guard band, +-8191 px (+-32767 px from 13 coordinate bits on; a triangle with a vertex beyond it bends
where it crosses the screen, noticeably so when the vertex is thousands of
pixels further out; the float path clips such a triangle exactly). Texture
coordinates are limited to +-30000 texels in both builds. The picture is not pixel-identical to the float path.
Measured on the same scenes, one 240x240 frame of a game differs in 90 pixels
on average (worst 811) and a lit, textured, translucent test scene in 7% of its
pixels, almost all by one shading step; both look the same. The test suite
passes in either build.

## Placing the rasterization side

With `SHAPOGFX3D_HOT_ATTR` (and `SHAPOGFX3D_HOT_INSTANTIATE=1` for the templates) the
following get the attribute, for example to run them from RAM
(`.time_critical.*` on the Pico SDK, `.iram1.*` on the ESP8266):

- `Graphics3D::render()`, both overloads;
- the span-list functions of `gfx3d.cpp`: `allocSpan`, `cutSpan`, `appendTranslucent`,
  `insertOpaque`, `insertTranslucent`, `insertPending`, `mergeLists` (static
  functions taking the render context or its link array);
- the rasterizers `rasterSpanT<blend, texture format, flat, output format>`, one per
  non-null entry of the rasterizer table of each enabled output format (blend modes
  NONE/ALPHA/ADD, the flat variant always and the smooth one with
  `SHAPOGFX3D_GOURAUD`, the blending ones only with `SHAPOGFX3D_BLEND`, texture
  format NONE plus each enabled texture format with `SHAPOGFX3D_TEXTURE`), and
  `fillLineT<output format>`; these are the explicit instantiations.

- the attribute evaluation of a span, `spanAttrs<smooth, textured>` (the compiler
  keeps the textured ones out of line; they are explicit instantiations too);
- with `SHAPOGFX3D_SHADER`, `spanAttrsOf`, `shadeSpan` and
  `SpanShaderContext::drawStandard`.

Everything else `render()` runs -- the span builders, `fragNearer`/`depthAt`,
`PerspDiv` and the pixel loop (`rasterLoop`) -- is inlined into them. The only calls
from this code to code without the attribute are `memset` (GCC turns the reset of
the scanline buckets, once per `render()` call, into it), the integer division
helpers of the target (textured spans, and the clamp of a smooth span whose color
leaves 0..255) and, on a core without `clz`, `__clzsi2`. To list them for a build,
disassemble the section with relocations
(`arm-none-eabi-objdump -dr -j .time_critical.gfx3d gfx3d.o`) and look for the call
relocations (`R_ARM_THM_CALL`). With `SHAPOGFX3D_TEXTURE=0` the attributed code is
about 6.2 KB on a Cortex-M0+ in the fixed-point build (12.3 KB before the span stage
was reworked); with every texture format it is about 24 KB on a Cortex-M33 (a
rasterizer evaluates a span's attributes in one path whatever its layer, reaching
the parts of the record through the fixed layout offsets rather than through one
record type per layer, which had doubled that code).
