# Tests

`test/` builds `shapogfx_tests` (registered with CTest) without any external
framework. The CMake options of the renderer are passed to the tests as well, so a
configuration with a feature compiled out skips the tests that need it and the rest
must still pass.

The tests are meant to be run with AddressSanitizer and UndefinedBehaviorSanitizer on
the native build, and with ThreadSanitizer for the ones that draw on two threads
(where it stops with "unexpected memory mapping", run the tests with `setarch -R`).
`SHAPOGFX2D_FIXED_POINT` changes which code draws the pictures of the other tests, so
the suite is run with it both ways (`-DSHAPOGFX2D_FIXED_POINT=0` / `=1`).

| File | Covers |
|---|---|
| `test/pixel_test.cpp` | pixel formats, colors, cursors, rows of one color |
| `test/graphics2d_test.cpp` | `Graphics2D` |
| `test/gfx3d_test.cpp` | `Graphics3D` |
| `test/shader_test.cpp` | custom shaders of the 3D renderer |
| `test/depth_test.cpp` | fog, depth output, depth maps, `depthOfField()` |
| `test/tools_test.cpp` | the output of the tools (img2cpp, gltf2cpp, dbones2cpp, svg2cpp) |
| `test/rig_test.cpp` | skeletal animation |
| `test/rig3d_test.cpp` | 3D skinning and keyframe animation (`gfx3d::rig`), `screenToRay()` |
| `test/vg_test.cpp` | vector graphics, antialiasing |
| `test/fixed_test.cpp` | `SHAPOGFX2D_FIXED_POINT` |
| `test/lvfont_test.cpp` | LVGL fonts, UTF-8 |
| `test/text_effect_test.cpp` | text outlines and shadows |
| `test/macro_test.cpp` | that the public headers use no name that Arduino cores and libraries define as a macro (`DEFAULT`, `F()`, ...); compiled only |
| `test/check.hpp`, `test/test_main.cpp` | the check macros and the runner |

`test/data` holds the inputs and the headers generated from them, which
`test/tools/make_test_*.py` regenerate.

## Pixels and colors

- Color conversions and cursors for every enabled format, cursor `skip()`, blending
  identities.
- Consistency between RGB565_SWAPPED and RGB444 targets, and RGB565 holding exactly
  the byte-swapped RGB565_SWAPPED pixels, drawn or blitted.

## Graphics2D

- Clipping, fills, polygons, lines, ellipses, image blits, bitmaps, text and its
  metrics.
- The blend state: opacity against the color's alpha, additive shapes and text,
  `NONE` writing the alpha of an ARGB4444 target.
- The state stack: what is saved and restored, the cursor kept, the depth limit, a
  clip rectangle restored onto a smaller target.
- Scaled and transformed images: every format pair and blend against a per-pixel
  reference built from 1 x 1 blits; the mapping of the scaled path exactly, the
  transformed one wherever a pixel center is not within 1/500 texel of a texel edge;
  nothing outside the source rectangle is read even where centers fall on its edges;
  transforms without rotation equal the scaled path with snapped corners.
- The polygon overload of `drawImage()` likewise (source points within 1/500 texel of
  an edge of the polygon left out), under rotations, shears, plain translations and
  scales, with a triangle, a diamond of the other winding, a hexagon and an octagon;
  a polygon around the whole rectangle draws what the plain call draws, one beside it,
  a degenerate one and too many vertices draw nothing, two vertices mean no polygon,
  and the polygon applies without a transform.
- The color key: plain, scaled and transformed, every format pair and blend, against
  1 x 1 blits of the pixels not keyed out.
- Transformed shapes: integer and fractional translations draw what drawing at the
  offset draws; scales equal the scaled rectangles; a quarter turn maps rectangles,
  frames, images, pixels, lines, text and ellipses exactly; a turned rectangle and a
  turned image cover the same pixels; sectors under a mirroring shear still partition
  the ellipse; turned rounded rectangles and frames.
- Polygons: integer and float vertices agree, triangles sharing an edge partition
  their quadrilateral, the scratch-memory and the per-row paths agree, clipping above
  the top.
- The float API against the integer one, `affine2f`.
- Arcs and sectors: a full turn equals the ellipse, sectors between consecutive cuts
  cover it exactly once, parametric angles, wrap-around, mirrored quarters.
- Rings: the ring and the inner ellipse make up the ellipse exactly, for every
  rectangle, thickness and transform of the arc tests, the float rectangle and the
  circle forms agreeing; ring sectors between consecutive cuts cover the ring once and
  equal the sector minus the hole; no hole for a thickness of 0 or one too large;
  antialiased, the hole stays clear and the coverages of the slices, and of the ring
  plus the hole, add up.
- The `SHAPOGFX_COORD_BITS` limits, and 2D lines and polygons with far-off vertices.

## Antialiasing (`test/vg_test.cpp`)

- The area fills against the paths of the same shapes: rectangles float and integer
  under a rotation, the plain fill under a translation, ellipses, circles, rounded
  rectangles, polygons with pixel-center vertices; nothing with the flag off or the
  `NONE` blend mode.
- Lines and outlines: axis-aligned lines and a rectangle's outline unchanged, a
  diagonal line partial along the plain one, frames against the even-odd path, an
  ellipse and a rounded rectangle outline within their fills, a quarter arc in its
  quadrant, a sector and the full-turn sector equal to the ellipse, a pixel wide under
  a scale.
- Sampled text and bitmaps: unchanged untransformed, gray at a fractional scale along
  the plain shape, a turned bitmap with both colors.
- Images: a solid image turned and clipped to a polygon equals the antialiased
  quadrilateral and triangle, a 2 x 2 checker scaled 8 x is a monotonic gradient
  between the texel centers, the scaled overload samples the same way and an unscaled
  copy stays plain, a keyed texel lends no color, an ARGB4444 image's alpha multiplies
  the coverage, the plain copy with the flag off.

## Vector graphics (`test/vg_test.cpp`)

- The path builder: ops, coordinates, bounds, overflow.
- A rectangle path filling what `fillRect()` fills under translations and scales and,
  turned, exactly the pixels whose centers are inside; a circle path against
  `fillEllipse()`; the fill rules (a star's center, holes with either winding).
- Antialiasing: a quarter and half covered corners and edges, a thin slanted stroke
  never covering a pixel fully, none with the flag off or the `NONE` blend mode, every
  format.
- Gradients: linear along x, PAD / REPEAT / REFLECT, radial symmetry, three stops
  under a turned transform, the brush's alpha, no stops, `ADD` and `NONE`, antialiased
  edges.
- Strokes: butt / square / round caps pixel-exact, miter / bevel / round joins, the
  miter limit, a closed polyline, a translucent stroke painted once, width 0,
  zero-length subpaths, the width under a non-uniform scale, a gradient stroke, a
  mirrored transform.
- Flattening: a unit circle scaled 60 x within a pixel of the true circle, a
  quadratic curve.
- Pictures: brushes, the current color, clips moving with the transform, a feature
  bit, IMAGE shapes against `drawImage()`, TEXT shapes against `drawString()`, the
  state restored.
- Drawing without an arena and with a too-small one: the same pixels as with one for
  opaque colors; a star antialiased identically from the stack buffer.
- The state stack and opacity / clipping.
- The vector attachments of rig: a hand-made armature with a VECTOR attachment in the
  slot's color, a clipped slot, `drawBind()` against `Instance::draw()`, a COLOR
  timeline, the feature bit off.

## svg2cpp (`test/tools_test.cpp`)

`test/tools/make_test_vg.py` writes `test_vg.svg`, a static SVG exercising every
element and most properties, and `test_vg_anim.svg` with every animation element, and
converts them to `test_vg.hpp` (picture), `test_vg_text.hpp` (the same with a DejaVu
font, when installed) and `test_vg_anim.hpp` (rig, `--keep kept`, 30 fps, 2 s), plus
their `--dump` JSONs. The tests check:

- the shape kinds, flags, clips and gradients the conversion decided on;
- the drawn pixels: the class rule, gradients, a dash gap, even-odd, the clip, `use`,
  `switch`, hidden elements, the images, the texts outlined or as bitmap text,
  nothing right of an end-anchored text;
- the armature: 13 bones, 8 slots, the names of the kept element and the collapsed
  backdrop, the quarter turn, the summed translation, the position and radius keys,
  the hidden interval, the color timeline, the stroke width timeline divided by the
  radius scale, the pixels at three frames, `drawBind()` against the instance.

## Fixed point (`test/fixed_test.cpp`)

The test includes the internal header for the helpers.

- `fixed<T, S>` (`fixed.hpp`): the conversions and operators at compile time, and
  products, exact products, sums, quotients (exact for a small divisor, within the
  stated bits beyond; by zero; limited) and comparisons of random values against
  64-bit arithmetic on the raw values; the roots against float.
- `scalar`, `vec2s` and `vec3s` (`scalar.hpp`) in either build against float: the
  operators and functions, `length()` and `normalize()` of vectors whose squares
  leave the range, of a zero vector, and the colors' `byteToUnit()`.
- The division of 64 by 32 bits, the reciprocal, the shifted products (against
  128-bit arithmetic), the conversions between float and fixed point and the
  `AffineQ` product (against float, and what does not fit).
- In either build, images under transforms beyond the range of the fixed point
  (texels a hundred pixels wide, a placement far off the target, steps of thousands
  of texels per pixel) against the source points computed in double.
- The rig tests draw an instance magnified beyond that range against the calls made
  by hand.

## LVGL fonts (`test/lvfont_test.cpp`)

- The bundled fonts against their own data: every pixel of a glyph of Unscii8 and of
  DejaVuSans16 against the bit stream, with the color the same blend gives through
  `fillRect()`, so the comparison is exact; every glyph of the four 2-bit ShapoFont
  fonts the same way, one at a time, with their advances and a code point they lack;
  the background box, a translucent color, a GRAY1 target.
- The compressed font against the plain one pixel for pixel on three formats, and
  skipped without an arena or with too little scratch memory while the cursor still
  advances.
- Kerning from the class table of DejaVuSans16 as LVGL applies it, in
  `textMetrics()`, `charMetrics()` and `drawString()`, not across a line break, and
  off with the font's flag.
- UTF-8: 2-, 3- and 4-byte sequences, a Latin-1 byte, a code point the font lacks, a
  GFXfont seeing the same code points; the byte semantics with
  `SHAPOGFX2D_UNICODE=0`.
- Synthetic fonts built in the test for 2 and 8 bits per pixel, `stride`, the
  FORMAT0_FULL, SPARSE_FULL and SPARSE_TINY maps (a gap, an out-of-order mapping, a
  code point beyond the BMP), 8- and 16-bit kern pairs and the fallback chain.
- The RLE decoder against an encoder written from the format for 2, 3 and 4 bits per
  pixel with and without the prefilter, over runs of every length the format
  distinguishes (the compressed DejaVu font pins the decoder to lv_font_conv's
  output).
- Glyphs scaled by 2 (every pixel a 2 x 2 block), antialiased and rotated, a 1-bit
  font under a transform without an arena, and an alpha glyph skipped without one.
- The font through the state stack, fonts the renderer rejects, and a vg TEXT shape
  with an LVGL font against `drawString()`.
- With `SHAPOGFX2D_LVGL_FONT=0`: such a font sets no font and GFXfont text is
  unchanged.
- Alignment and ink box, with a GFXfont and with DejaVuSans16: the ink box against
  the bounding box of the pixels actually lit (exact for the 1-bit font, within a
  pixel for the antialiased one), `RIGHT` and `CENTER` against `LEFT` text drawn at
  the offset computed from the metrics, a multi-line string line by line, the cursor
  afterwards, the path of a string clipped away, the metrics on the target, and the
  alignment through the state stack.
- A header generated by `font2cpp` (`test/data/font2cpp_test_font.hpp`, regenerated
  by `test/tools/make_test_font.sh`) included from two translation units: both see
  the same object, its glyphs draw like those of the bundled DejaVuSans16 and a
  character outside the requested set is absent.

## Text effects (`test/text_effect_test.cpp`)

- With opaque colors, a GFXfont (ShapoSansP) and a 1-bit LVGL font (Unscii8) with
  every shape, widths 1 to 3, with and without a shadow (also offset up and left)
  and a shadow alone, against the text drawn at every offset of the shape, pixel for
  pixel (the 64-bit mask path).
- The same string drawn whole against drawn in bands of a few rows; `drawChar()`
  against `drawString()`; the clamps of the width and the offsets,
  `clearTextEffects()`; the cursor after a string outside the clip rows against after
  one drawn.
- Scaled by 2 with the arena `glyphScratchBytes(font, width, sx, sy)` gives: every
  pixel a 2 x 2 block of the unscaled picture; without the room, the offsets
  instead.
- An antialiased LVGL font (DejaVuSans16, 4 bits per pixel): the outline around and
  under the glyph's edge, untouched where the glyph is opaque, the shadow only off
  the glyph and its outline; the compressed font against the plain one.

## 3D renderer (`test/gfx3d_test.cpp`)

- Banded versus whole-frame rendering (byte identical), offset rendering, a region
  reaching past the screen on both sides, transparent clear.
- All texture formats on both output formats, texel alpha.
- The winding of every shape (culled and double-sided renders must match), vertex
  colors, the index range check, no records for triangles wholly beside, above or
  below the screen.
- Points and lines: Bresenham coverage, end points, `LINE_LOOP`, hidden-line removal,
  point size, near-plane clipping, depth bias.
- Watertight shared edges (no background pixel inside the silhouette of a subdivided
  plane or an icosphere) and exact coverage of a triangle with a vertex far beyond the
  guard band (float build); depth, colors and texture coordinates of a triangle clipped to
  the guard band against a small triangle on the same plane.
- A smooth triangle with color gradients too steep for its record: stored flat, in the
  memory of a flat one, its neighbors undisturbed.
- Vertex colors that stay within the vertex values: a fan fading to black at its
  rim, and a triangle whose reference pixel lies 7680 pixels beside the screen, whose
  colors on the screen must match the exact interpolation within a step of RGB565.
- Rows of many opaque spans, from narrow to wide, against the same triangles drawn one
  by one, farthest first, and against the region cut into columns, byte for byte.
- Coplanar primitives: of opaque ones the first added is seen, a translucent one only
  over an opaque one added before it; in a layer without depth the last added is seen.
- Two surfaces that pass through each other, opaque and translucent, in both orders,
  against the line computed for them; in separate layers the later one is in front; span
  pools too small for the pieces. The suite is run with `SHAPOGFX3D_INTERSECT` both ways.
- Environment maps: the projection and its inverse, mirrors that show the right side of
  the world whichever way the camera looks, nothing but sky around the top of a coarse
  sphere, and spheres seen from all around, the poles and the seam of the map included,
  against the reflection computed per pixel. The suite is run with
  `SHAPOGFX3D_ENV_MAP_DISC` both ways while that option exists.
- Metaballs: a ball alone against the sphere of its radius for several reaches and cell
  sizes, facets, balls that join and are parted by a negative one, gaps in the array,
  nothing to draw, extreme sizes; an arena filled to every level before them, which must
  give larger cells but no holes and leave the triangles before them untouched.
- Two halves rendered on two threads with two render contexts against a single call,
  byte for byte (checked with ThreadSanitizer).
- A scene of opaque, translucent and clipped triangles, lines and points built in bands
  of half the screen, 7 rows and 1 row (`setBuildRows()`) against the whole, byte for byte.
- Clusters: 401 random meshes of small patches, some with two parallel patches in one
  cluster, under random matrices (mirrored and sheared ones too), perspective and
  orthographic projections and rows: the same picture and number of triangles as without
  clusters; that clusters out of sight are not read is seen by indices out of range. A cluster
  beside the screen is kept with a skin or a vertex shader that moves it into view, and
  for a depth map.

## Custom shaders (`test/shader_test.cpp`)

- A frame streamed through a `StripQueue` by two threads with two render contexts
  against a single `render()` call, byte for byte, with a port that queues and one
  that takes a strip at a time (`maxInFlight`), several ring sizes, a region of the
  screen with an overlay hook, and one thread with a blocking port without a lock;
  the strips reach the port in the order of their rows and never more at a time
  than `maxInFlight`; rejected configurations.
- Shaders that do what the renderer does draw the same bytes, for every kind of
  material, in whole spans and in pieces, with records of the same size.
- Every visible pixel shaded exactly once, also in an offset region; two contexts on
  two threads.
- Position, view offset, limited colors and the vertex cache, in the numbers of the
  build (`scalar`): the suite is run with `SHAPOGFX3D_FIXED_POINT` both ways.
- Coordinates of an untextured material, depth, another texture, a row buffer in
  another format, the table of seven.
- Metaballs of a shader that takes coordinates are as coarse as textured ones in small
  arenas.
- Without the option `Material::shader` changes nothing.

## Fog and depth (`test/depth_test.cpp`)

Each part runs where its option is on (the suite is run with them on and off, in the
float and fixed-point builds).

- Fog: linear and exponential factors at known distances, none before the start and
  the fog color alone beyond the end, no fog on a layer with `NO_DEPTH`, textured,
  ARGB4444, additive (faded, not colored) and translucent spans, and a smooth gradient
  over a plane seen at a slant.
- Depth output: perspective and orthographic distances, the picture unchanged by the
  output, 0xFFFF for the background, rows beyond the screen left as they were, depth
  alone with rows outside the region of the call, and a tilted plane linear in the
  distance to 2%.
- Depth maps: an orthographic light from above, the values of the map, `MAP_ONLY`
  (in the map, not in the scene), `Stats::depthMapTriangles`, a span shader that
  colors the shadow and the light by `DepthMapWalker`, and the tiles `beginRender()`
  writes against the nearest and farthest texels.
- `DepthMapWalker`: its runs cover the span when the last pixel starts a run of its
  own, and with tiles it gives the levels without, pixel by pixel, over thousands of
  spans at random slopes and depths near those of the map, edges included.
- `depthOfField()`: against a reference computed by the definition, for each `size`,
  with the margins in another buffer than the region, regions of odd and even width and
  height at an odd column,
  random colors and depths (some in focus, one without depth), a depth stride odd and
  even; the rows it does not read (the margins' odd ones, those
  from `readRows()` on) changed without changing the result; a plain color left as it
  is; `prepare()`'s weights at the focus, in the far distance and around a `zone`.

## Generated images and models (`test/tools_test.cpp`)

`test/data` holds a procedural image and a small glTF model with the headers
generated from them in both vertex forms. The tests verify the generated textures
against the source pixels, that the packed model renders like the float one, and the
generated scene graph (names, hierarchy, transforms, generated normals, traversal,
visitor skipping and animation, deep-tree cut-off).
Vertex order: `test/tools/make_test_order.py` makes two grids of shuffled triangles that
share no vertex, one opaque and one that blends, converted as usual and with
`--no-optimize`. The equal vertices are merged, the opaque grid needs at most a
quarter more vertices computed (a cache of 64 entries) than it has, the blended one keeps its
triangles corner by corner, and both headers draw the same pixels.
Clusters: the same model converted with `--clusters 32`. The runs add up to the indices,
every corner lies in its sphere and every normal in its cone, the primitive that blends
has none, and the picture and the number of stored triangles are those without them from
24 sides.
Compressed images (`img2cpp --compress`): the headers of a small and a larger image
in two formats expand to exactly the pixels of the uncompressed headers (fixed,
dynamic and, at level 0, stored blocks) without touching guard bytes around the
buffer; a buffer too small, a truncated stream and a stream longer than the capacity
fail; random bytes never write outside the buffer.

## Skeletal animation (`test/rig_test.cpp`, `test/tools_test.cpp`)

`test/tools/make_test_rig.py` generates a small armature: four bones with rotation,
skew and non-uniform scale; five slots defined out of draw order, two attachments,
alpha, an additive slot, a diagonal bar with a transparent margin; an animation with
a bezier curve, linear and held keys, offsets across the int16 wrap, attachment and
alpha timelines and a draw order key; a `.dbani` at twice the size. It converts it
five ways (atlas, one texture per image, RGB565 with a key color, with
`--fit-rotate`, and with `--out-format auto`, where a sixth slot's image, translucent
inside an opaque border, keeps its alpha while the others get the key), checks that
its 5.5-format / atlas variant converts to the same header, and writes the tool's
poses as the expected values. The tests check:

- the poses against them (world transforms within 1e-3, attachments, alphas, draw
  order, bounds), clamping, `frameAt()`, the signature check, the visitor, the
  accessors;
- `draw()` against the same `drawImage()` calls made by hand on two target formats;
- the hulls: every attachment has one; drawn with them or with the whole rectangles
  the picture is the same, on the ARGB4444 atlas and the keyed one;
- the turned bar of the `--fit-rotate` conversion: a quarter of the texels, landing
  where the original does (centroid within a quarter texel, same angle and about the
  same area when drawn four times enlarged), the other parts pixel-identical;
- the mixed formats: the ARGB4444 part draws what the ARGB4444 conversion draws and
  the keyed parts what the keyed one draws, `draw()` toggling the key and restoring
  the caller's;
- the separate textures and the key color;
- drawing in ranges and in bands against drawing at once, and the halves of a frame
  drawn at the same time on two threads by two contexts from one `Instance` (as clip
  rectangles and as targets of their own; checked with ThreadSanitizer);
- the restored `Graphics2D` state, drawn pixels within `bounds(placement)`;
- the atlas pixels against the source images (the trimmed bar included), with every
  hull holding the opaque pixels and leaving out transparent ones.

## 3D skeletal animation (`test/rig3d_test.cpp`)

`test/tools/make_test_rig3d.py` generates a small glTF: a column of two joints
(`base`, `tip`) skinned with vertices on one joint and on both, a node given as a
matrix and another one to move; an animation "bend" (the tip turned by 90 degrees,
the base scaled by a STEP key, the other node moved along a line of eleven keys) and
an animation "lift" in CUBICSPLINE. gltf2cpp converts it into
`test/data/test_rig3d.hpp`. The tests check:

- the generated data: node and animation constants, the picked rates, the signature,
  channels sorted by node, the eleven keys on a line reduced to their ends, weights
  out of 255 with the largest first, the skin of the column;
- `rig::Instance`: too little memory refused, node names, the bind pose and its
  identity joint matrices, poses at a time, wrapped and clamped, the STEP key, the
  resampled CUBICSPLINE, `blend()` at 0, 1 and one half (what an animation leaves
  alone going back to its bind pose), an animation of another scene refused,
  `rotate()`; with `SHAPOGFX3D_RIG=0` `init()` fails and the rest does nothing;
- drawing: `put()` in the bind pose draws the scene as `putScene()` does; bent, the
  same pixels as the vertices moved by hand (within 2 pixels, 12 in the fixed-point
  build); a joint beyond the matrices given is dropped; `beginScene()` clears the
  skin; without `SHAPOGFX3D_SKIN` a skinned mesh is drawn as stored;
- `screenToRay()` against `projectToScreen()`.
