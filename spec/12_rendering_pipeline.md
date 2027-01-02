# Rendering pipeline

## `beginRender()`

Sorts the entries of each layer (never the records) by the average view-space z of the
primitive's vertices, translucent primitives farthest first and opaque ones nearest
first, as a 16-bit key with the ordering of z (the
float build keeps the sign, the exponent and 7 bits of mantissa, the fixed-point
build a 5-bit exponent and 10 bits of mantissa of the 16.16 value, so depths within
1/128 or 1/1024 of each other tie); equal keys keep the order the primitives were
added in. The sort is a radix sort of the key in two passes of 8 bits (the second
skipped when every key of the layer shares its high byte), with the links of render
context 0, unused until `render()`, as its scratch space: two to four sequential
passes over the entries instead of the n log n record lookups of a comparison sort.
Layers with `LayerFlags::NO_DEPTH` are left in the order they were added. Depth
order between opaque spans of one layer is resolved by depth comparison in
`render()`, so this sort determines the compositing order of translucent primitives;
for the opaque ones it only saves work, since a span behind those already in the list
is dropped at once while one in front has to cut them.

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
2. For each active triangle, in the order of the entries:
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
       planes are compared at the pixel at the center of the overlapping interval
       (at both of its ends with [`SHAPOGFX3D_INTERSECT`](#intersecting-surfaces-shapogfx3d_intersect));
       where they are equal, the primitive with the farther sort key is seen, or of
       equal keys the one added earlier.
       The overlapping part of the farther span is removed; cutting a span only
       moves its ends. Within a layer this does not rely on the per-primitive sort
       order alone, so large and small polygons are ordered correctly. The search
       for the place of a span starts from a hint per 16 columns of the screen (an
       opaque span of the row that ends before those columns, kept while it is in
       the list) instead of the head of the list, so a row of many spans is not
       walked from its left end for every span. An inserted span becomes the hint of
       the first group of columns at or after its end, and a group without a hint
       borrows that of the nearest of the four groups to its left.
       A translucent span is set aside, in this order, until the row's opaque spans
       are final.
3. The translucent spans set aside are tested against the final opaque spans only:
   the parts behind an opaque span are dropped, the rest go to the translucent list
   in insertion order. The later layer is in front, and the later primitive in a layer
   without depth; otherwise the depths at the center of the overlap decide. Where they
   are equal, the primitive with the nearer sort key is in front, or of equal keys the
   one added later, so a translucent decal added after the surface it lies on is seen. The search for the first overlapping opaque span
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

The float setup of a triangle (`Graphics3D::setupTriangle()`) computes the record in place in
the triangle buffer. It is one template over the kind of vertex it reads: those of the vertex
stage, or those of a piece the clipping made. Lines, points and the fixed-point build prepare
a header and planes on the stack and hand them to `storePrimitive()`, which writes the same
records. The slope of an edge is a function of its two end points only, taken in the order of
their rows, so two triangles that share the edge get the same slope bit for bit and leave no
gap; any replacement of the division (the `divf` hook, see
[Architecture layer](02_architecture_layer.md#target-detection-and-the-3d-hooks)) has to
return equal quotients for equal operands. A smooth triangle whose color gradients do not fit
the record (a sliver) is stored flat, in the color of its first vertex.

Per-pixel processing is integer only. The inner loop is specialized for each
combination of blend mode (3) x texture format (none + 5) x flat (all three vertex
colors equal) x output format (3), selected through a table indexed by the
triangle's precomputed rasterizer index; a flat, opaque, untextured span degenerates
to a plain fill. A flat, untextured span blended over an RGB565 target or added to it
goes through a row function from 16 pixels on (`blendRowRgb565()`, `addRowRgb565()`,
two pixels per word) or, with `SHAPOGFX_PIE`, through the kernels from 8 pixels on.
Both are kept out of line, and the kernels are not placed with
`SHAPOGFX3D_HOT_ATTR`: inlined they took 1 KB of the ESP32-S3's internal RAM. Texture coordinates wrap with a bit mask, hence the power-of-two
requirement. Output pixels are written through the format's cursor, so RGB444
targets may start at odd x positions.

Vertex colors are always interpolated affinely. An opaque, untextured, smoothly
shaded span into RGB565_SWAPPED or RGB565 in which no channel changes by more than 2 of
255 per pixel is written in blocks of 4 pixels of one color (the `n mod 4` pixels left
over come first), at most one step of a channel away from the color of the pixel itself;
in a steeper one every pixel is computed. The interpolation of texture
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
  multiply) for `u` and `v`. The slope over a span of `n` pixels follows from the end values
  without a division by its length: with `k = n - 1` and `'` for the step per pixel,
  `(u_k - u_0) / k = (uw' - u_0 iw') / (iw + k iw')`. Per drawn textured span: two such
  divisions, or one where `1/w` changes by less than 1/2^14 over the span; costs 12 bytes per textured record. Along a scanline, a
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
into RGB565_SWAPPED or RGB565 that are not written in blocks take their red and green from `interp1` (`arch::GouraudRG`): lanes 0
and 1 step r and g (8.16) with `ADD_RAW`, and their shifted and masked values
(`(r >> 8) & 0xF800`, `(g >> 13) & 0x07E0`) sum to the red and green of the pixel in
the `FULL` result; blue is stepped in software. Both paths give the same pixels as
the portable ones, which was checked on the host against an emulation of the
interpolator (`tmp.work`), not on silicon.

### Fog in `render()`

With [fog](09_scene_construction.md#fog-shapogfx3d_fog) on, `beginRender()` derives
from the projection a constant form of the distance as a function of the NDC depth of
a record (`c / (a - z)` for a perspective, linear for an orthographic projection) and
a table of 65 fog factors (0..4096) over the distance, from 0 to the end of `LINEAR`
or to where `EXP` / `EXP2` are within 1/4096 of full. Per span, the factor is computed
at its first pixel, every 32 pixels (64 and more for spans over 2048 pixels) and at
its end, each a division and a lookup in the table interpolated linearly; between
these points it is interpolated linearly. A span with no fog draws as without it; a
span lost in the fog becomes a fill of the fog color (opaque) or a blend of it. The
colors of an untextured or additive span are blended (or faded) before the
rasterizer draws it, piece by piece, so no second pass follows; a textured span and a
span shader's are drawn, then the fog is blended over their pixels.

## Intersecting surfaces (`SHAPOGFX3D_INTERSECT`)

With 0 (the default) two overlapping spans are never split against each other: the
one that is nearer at the center of the overlap is seen in all of it, so the line where
two surfaces pass through each other is jagged, with steps as long as the overlaps.

With 1, two spans of one layer with depth are compared at the first and at the last
pixel of their overlap. Depth is linear in x, so they cross at most once, and they do
if the two differences have opposite signs. The place follows from the differences by
one 32-bit division; it is the first pixel at which the order has changed. Each side of
it is then resolved like an overlap of its own, the farther span being cut there.

- Opaque spans are cut this way against each other, and a translucent span against the
  row's final opaque spans. Translucent spans are not cut against each other: they are
  composited in list order.
- Both differences must exceed a threshold (64 units of the 8.24 depth, 4 units of the
  1.15 depth of `SHAPOGFX3D_DEPTH_BITS=16`), a few times the rounding of a depth plane.
  Otherwise the spans count as coplanar, and the sign of the sum of the differences, which
  is that at the center, decides about the whole overlap, with the rule for equal depths
  above.
- Layers, and the order inside a layer without depth, are not affected.
- Records and spans keep their size. A crossing adds up to two spans to the row; if the
  pool is full, pieces are dropped like other spans (`Stats::spanDropped`).

## Depth output (`SHAPOGFX3D_DEPTH_OUTPUT`)

`render(ctx, x, y, w, h, dst, dstX, dstY, &depth)` writes, along with the picture, the
depth of the opaque spans of each pixel: the distance along the view axis
(view-space `-z`) times `DepthOutput::scale`, limited to 0..0xFFFE, and 0xFFFF where no
opaque primitive with depth covers the pixel (the background, layers with
`LayerFlags::NO_DEPTH`, translucent spans, which do not count). The rows
`[depth.y, depth.y + depth.rows)` of the screen are written, in the columns of the
region of the call; `depth.pixels[0]` is screen pixel `(depth.x, depth.y)`. Rows of the
output outside the region of the call are rendered for their depth alone (no
translucent spans, no pixels), which gives a filter the rows around a band; rows
beyond the screen are not written. `dst` may be a `Surface` without pixels: then only
the depth is rendered. The depth of a span is computed from the record's depth plane
exactly every 32 pixels and linearly in between, so it is linear in the distance with
a perspective projection to the precision of the 16 bits.

Streaming writes the depth of each strip when `StreamConfig::depth[ctx]` is set:

```c++
struct StreamConfig {
  // ...
  uint16_t *depth[4] = {};     // per render context: (strip rows + 2 x depthMargin) rows
  int16_t depthMargin = 0;     // rows of depth above and below the strip
  float depthScale = 256.0f;   // DepthOutput::scale
};
```

Row 0 of a buffer is `depthMargin` rows above the strip's first; margin rows beyond the
screen are filled with 0xFFFF. The overlay of the strip then finds the depth of the
strip and of the rows around it.

## Depth of field (`depthOfField()`)

`depthOfField(dof, format, rows, x, w, h, depth, stride, work)` blurs a region of `h`
rows of `w` pixels in place, by the depth of each pixel, in two layers. The region and
`dof.margin()` = 2^`size` rows above and below it are brought down to half the
resolution, each half-resolution pixel being the first pixel of its 2 x 2 (the even
rows alone are read), and blurred there by a box of 2^`size` half-resolution pixels
each way (columns and rows -2^(`size`-1) .. 2^(`size`-1) - 1; the region's edge columns
repeated; rows from the margins). Sizes 1 and 3 use running sums over the whole
half-resolution image; size 2 adds the four values up anew, holds only the four
half-resolution rows under the box and blends two rows of the region at once, the four
pixels of a blurred one sharing its color, for the picture the sums would give. Each pixel is then blended from
its own color towards the blurred color of the half-resolution pixel it lies in, by
the weight of its depth `d` (in view-space units: the depth divided by `scale`):
`aperture` x (|`d` - `focus`| / `d` - `zone`), from 0 to 1, in 64ths; pixels of weight 0
are not written. `prepare()` fills `weights` (indexed by `depth >> LUT_SHIFT`, each
entry computed for the middle of its depths) from the fields; 0xFFFF (no depth) falls
in the last entry, the far distance.

`rows[i]`, `h + 2 x margin()` of them, point at the rows from `margin()` above the
region to `margin()` below it, which may lie in different buffers (the region in the
strip being drawn, the margins rendered elsewhere); the region's pixels are
`rows[margin() + y][x .. x + w)`. Only the even `i` below `readRows(h)` are read
(`2 x ((n + h - 1) / 2 + n / 2 - 1) + 1` with `n = 2^size`): the other rows need not be
rendered. Where the screen ends, a margin's row may point at the region's row next to it.
`format` is RGB565 or RGB565_SWAPPED; other formats are left as they are.
`depth[0]` is the depth of the region's first pixel, `stride` elements per row, the
region's rows alone. `work` holds `workBytes(w, h)` bytes, 4-byte aligned.
The function is in `src/gfx3d/depth_of_field.cpp` and needs no feature of the
renderer.

The blur does not keep the colors of what is in focus out of its blurred background
(a halo), nor spread what is blurred in front over what is in focus behind it.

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
  uint16_t *depth[4] = {};              // see Depth output
  int16_t depthMargin = 0;
  float depthScale = 256.0f;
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
- the span-list functions of `gfx3d.cpp`: `collectSpans` (the loop over the active
  primitives of a row, out of line so that it has the registers for itself), `cutSpan`,
  `appendTranslucent`, `insertOverlapping`, `insertTranslucent`, `insertPending`,
  `mergeLists` (static functions taking the render context or its link array).
  `insertOpaque` is inlined and calls `insertOverlapping` only for a span that meets
  another one;
- the rasterizers `rasterSpanT<blend, texture format, flat, output format>`, one per
  non-null entry of the rasterizer table of each enabled output format (blend modes
  NONE/ALPHA/ADD, the flat variant always and the smooth one with
  `SHAPOGFX3D_GOURAUD`, the blending ones only with `SHAPOGFX3D_BLEND`, texture
  format NONE plus each enabled texture format with `SHAPOGFX3D_TEXTURE`), and
  `fillLineT<output format>`; these are the explicit instantiations.

- the attribute evaluation of a span, `smoothAttrs`, `texAttrs` and `smoothTexAttrs`
  (out of line, shared by the rasterizers; the opaque, untextured, smooth one has
  `smoothAttrs` inlined);
- with `SHAPOGFX3D_SHADER`, `spanAttrsOf`, `shadeSpan` and
  `SpanShaderContext::drawStandard`.

Everything else `render()` runs -- the span builders, `fragNearer`/`depthAt`,
`PerspDiv` and the pixel loop (`rasterLoop`) -- is inlined into them. The only calls
from this code to code without the attribute are `memset` (GCC turns the reset of
the scanline buckets, once per `render()` call, into it), the integer division
helpers of the target (textured spans), `clampedAttrs` (the clamp of a smooth span
whose color leaves 0..255, rare and therefore not worth fast memory) and, on a core
without `clz` and without an FPU, `__clzsi2`. To list them for a build,
disassemble the section with relocations
(`arm-none-eabi-objdump -dr -j .time_critical.gfx3d gfx3d.o`) and look for the call
relocations (`R_ARM_THM_CALL`). With `SHAPOGFX3D_TEXTURE=0` the attributed code is
about 6.2 KB on a Cortex-M0+ in the fixed-point build (12.3 KB before the span stage
was reworked); with every texture format it is about 24 KB on a Cortex-M33 (a
rasterizer evaluates a span's attributes in one path whatever its layer, reaching
the parts of the record through the fixed layout offsets rather than through one
record type per layer, which had doubled that code).

## Measured alternatives

What was tried while the renderer was tuned, so that it is not studied again. The
figures are single measurements (SgfxBench or demo3d on the boards named).

Triangle setup (before 1.36.1, CoreS3, flat triangles of a grid of 768, about 2,100
cycles each): the vertices took 27%, the three slopes 18%, the depth plane 12%,
finishing the vertices, the edges and the copies of the vertices 10% each, writing the
record 8%, sorting 3%.

- The setup code in IRAM: at most 1% with flat triangles, slower with Gouraud shading.
- Dropping triangles that cover no pixel center before their slopes are computed: 2 to
  3% slower in models where such triangles are rare.
- Rounding by `round.s` and an approximate reciprocal: 4 to 8% off the build, but
  pixels change here and there; left out.
- Computing the fixed-point position and the clip sides of every cached vertex at once
  instead of when the first visible triangle needs them: 3 to 4% slower in a scene of
  flat faces with normals of their own (depth3d), at most 3% faster in SgfxBench.

Spans:

- Sorting opaque triangles by their left edge instead of nearest first: 0.2 to 1.2%
  instead of 0.5 to 2.5%; with the search hints there is little left to walk.
- Cutting every opaque span out of the translucent spans before it in its row (until
  1.27.0) instead of testing these against the final opaque spans: an opaque body under
  two fur shells made a frame 18% slower instead of 8% faster (CoreP4X).
- Smooth spans in pairs of pixels with a color each instead of blocks of 4 of one
  color: at 300 pixels 5% faster on the CoreP4X, 5 to 14% slower on the CoreS3, the CYD
  and the RP2350.
- The word-wise blend and add rows in `Graphics2D`, whose fills mostly are short or
  opaque: demo2d and demorig 1 to 5% slower on the RP2350 with the code in flash.
- The code that splits crossing spans (`SHAPOGFX3D_INTERSECT`) is kept out of line: inlined
  it cost the CoreS3 and the CYD up to one percentage point (the CoreP4X gained as much).
- A texel copy loop in assembly on the CoreS3 and the CYD: 3 cycles less per texel, but
  about 50 per span for the call. The portable loop that made the CoreP4X 2 cycles per
  texel faster made these two 2 to 3 slower, hence a loop per architecture.

Depth features (CoreP4X, 480 x 480):

- Of the shadow lookup, most of the time is the setup per piece of 16 pixels (callgrind
  on the PC: 4.8 M instructions a frame against 2.8 M for the texel lookups). Evaluating
  the mapping once per piece and the tiles brought the shadows from 26 to 17 ms a frame,
  3 ms of it by the tiles.
- Depth of field: the first pixel of each 2 x 2 instead of the mean of two brought the
  downsampling and the row blur from 6 to 4.3 ms. Weights of 32 steps instead of 64 would
  save 1 to 2 ms more and were left out for the picture. Reading the depth two pixels at
  a time gained nothing.
