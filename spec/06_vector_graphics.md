# Vector graphics

`shapoco::gfx2d::vg` holds vector data: paths of lines and bezier curves, brushes
(a color or a gradient), stroke styles, and pictures (shapes with their brushes,
transforms and clips) that `Graphics2D` draws with `fillPath()`, `strokePath()`
and `drawPicture()`. The data is plain `const` structs that live in flash,
generated from SVG by `bin/svg2cpp` or written by hand (`PathBuilder`). The names
are those of vector formats in general, not of SVG. `gfx2d.hpp` includes the
header (through `graphics2d.hpp`).

## Data structures

```c++
constexpr uint16_t FORMAT_VERSION = 1;      // members so far (as rig: generated headers assert on it)
constexpr uint16_t SUPPORTED_FEATURES = 0;  // bits of Picture::features this build honors (none yet)
enum class PathOp : uint8_t { MOVE, LINE, QUAD, CUBIC, CLOSE };   // 2, 2, 4, 6, 0 coordinates
constexpr int pathOpCoords(PathOp);
enum class FillRule : uint8_t { NONZERO, EVEN_ODD };
struct Path { const uint8_t *ops; const float *coords; uint16_t opCount, coordCount;
              FillRule rule; uint8_t pad[3]; RectF bounds; };               // 32 B
RectF pathBounds(const Path &);              // of the points, control points included
class PathBuilder {                          // into arrays the caller provides
  PathBuilder(uint8_t *ops, int opCapacity, float *coords, int coordCapacity);
  PathBuilder &moveTo(x, y), &lineTo(x, y), &quadTo(cx, cy, x, y), &cubicTo(c1x, c1y, c2x, c2y, x, y), &close();
  PathBuilder &rect(x, y, w, h), &roundRect(x, y, w, h, rx, ry), &ellipse(cx, cy, rx, ry), &circle(cx, cy, r),
              &polyline(const vec2f *, int n, bool closed),
              &arc(cx, cy, rx, ry, startAngle, endAngle);   // cubics of at most a quarter turn
  // ops beyond the capacity are dropped and overflowed() turns true
  bool overflowed() const; int opCount() const; int coordCount() const;
  Path path(FillRule = NONZERO) const;       // bounds included
};
enum class GradientKind : uint8_t { LINEAR, RADIAL };
enum class Spread : uint8_t { PAD, REFLECT, REPEAT };
struct GradientStop { float offset; Color color; };          // offsets 0..1 in order
struct Gradient { GradientKind kind; Spread spread; uint8_t stopCount, pad;
                  const GradientStop *stops; affine2f toGradient; };        // 32 B
Gradient linearGradient(const vec2f &p0, const vec2f &p1, const GradientStop *, int n, Spread = PAD);
Gradient radialGradient(const vec2f &center, float radius, const GradientStop *, int n, Spread = PAD);
struct Brush { Color color; const Gradient *gradient; };    // gradient == nullptr: solid
constexpr Brush solidBrush(Color), gradientBrush(const Gradient *, int opacity = 255), NO_BRUSH;
enum class LineCap : uint8_t { BUTT, ROUND, SQUARE };
enum class LineJoin : uint8_t { MITER, ROUND, BEVEL };
struct StrokeStyle { float width; LineCap cap; LineJoin join; uint8_t pad[2]; float miterLimit; };
constexpr StrokeStyle strokeStyle(float width, LineCap = BUTT, LineJoin = MITER, float miterLimit = 4);
enum class ShapeKind : uint8_t { PATH, IMAGE, TEXT };
enum ShapeFlags : uint8_t { SHAPE_FILL_CURRENT_COLOR = 1, SHAPE_STROKE_CURRENT_COLOR = 2,
                         SHAPE_STROKE_CURRENT_WIDTH = 4 };
struct Text { const char *text; Font font; float x, y; };  // (x, y) on the baseline; font: GFXfont or LVGL, nullptr: the context's
struct Shape { ShapeKind kind; uint8_t flags, pad[2]; const void *data;  // Path, Texture or Text
               Brush fill, stroke; StrokeStyle strokeStyle; affine2f transform; const RectF *clip; };  // 64 B
struct Picture { const Shape *shapes; uint16_t shapeCount, features; RectF bounds; };
```

## Semantics

- **Paths**: every op but the first continues from the current point; a LINE, QUAD or
  CUBIC right after CLOSE (or first) starts at the last MOVE. Filling closes every
  subpath; stroking closes only those ending in CLOSE. Coordinates are continuous like
  those of `affine2f` (a path along the edges of the rectangle `(x, y)-(x + w, y + h)`
  fills the pixels of `Rect{x, y, w, h}`). `bounds` is used to size the coverage
  buffer and to skip paths outside the clip; left empty, it is computed when drawn.
- **Brushes**: a `Brush` is a color, or a gradient whose colors the alpha of `color`
  scales (its RGB is ignored). A gradient lives in its own space: LINEAR runs along x
  from 0 to 1, RADIAL from the origin to the unit circle; `toGradient` maps the
  coordinates of the drawing calls to that space, so a gradient between two points, an
  ellipse or a tilted one are all the same code (`linearGradient()` maps p0 to 0 and p1
  to 1 along x, `radialGradient()` the center to the origin and the radius to 1).
  Beyond its ends a gradient shows its end colors (PAD), itself mirrored (REFLECT) or
  itself again (REPEAT). Colors are interpolated between the stops (not premultiplied)
  into a table of 64 entries once per call; a pixel's position is stepped in Q16 from
  an exact value at the start of every run of 32 pixels (no drift), the radial
  distance by `isqrt32` of the Q12 components (clamped to 8 radii); no floating point
  per pixel. The brushes of the state default to opaque white.
- **Strokes**: `width` is centered on the path, in the coordinates of the drawing
  calls, so the transform scales it (non-uniformly too). Caps BUTT / ROUND / SQUARE,
  joins MITER / ROUND / BEVEL with `miterLimit` as in SVG (a miter beyond
  `miterLimit x width / 2` from the corner is beveled). A zero-length subpath
  (`M L` to the same point, or `M Z`) draws a dot with ROUND caps and a square with
  SQUARE ones; a lone MOVE draws nothing (as in SVG). Each segment becomes a
  quadrilateral, each corner a join polygon, each end a cap, every loop turned the same
  way and all filled at once with the nonzero rule, so a translucent stroke is painted
  once where its pieces overlap. Round joins and caps are polygons of 8, 16 or 32
  vertices by their radius on screen (no trigonometry at run time). Dashes are not
  supported (svg2cpp splits static dashes into subpaths).
- **Drawing**: curves are flattened when drawn, into `ceil(sqrt(1.5 L))` segments
  for a control polygon of `L` pixels on the target (at most 64; the coefficient in
  `segmentsFor()` of `vg.cpp` sets the density), so a picture scaled up keeps its
  round corners (the error is about a tenth of a pixel). The edges go to the
  scratch memory of the arena (16 + 2 bytes each, a stroke about 7 to 8 per segment),
  sorted by their top row, and are scanned as the polygons of `shapes.cpp` are
  (columns in 1/16 pixel, a pixel inside where its center is, edges stepped by a DDA
  in 1/16384 of a 1/16 pixel) with the crossings of each row sorted (at most 64; the
  rest are dropped) and joined by the fill rule (`FillRule` of the path for fills,
  always nonzero for strokes). When the curves would make more edges than the memory
  holds, a fill's curves are flattened coarser (the segment count goes with the square
  root of the length, so by the square of the shortfall; strokes are not coarsened,
  since their loops are convex and may be cut); a loop that still does not fit is cut
  and both parts closed with the chord to its first point, which is exact for a convex
  loop (every loop of a stroke) and may show the chord on a concave fill. A fill whose
  edges (after the coarsening, which is repeated until the estimate fits) all fit the
  memory keeps its loops together until the end, so that they cut one another as the
  fill rule says (the hole of a ring or of a letter); otherwise, and for strokes, a
  loop is flushed before the next one when fewer than 40 edges are free, and the
  parts of the path are drawn one after the other, which can show where translucent
  parts meet. Without an arena, or with scratch memory for fewer than 25 edges, a buffer of 24
  edges on the stack is used the same way (from the scratch memory at most 4096 edges
  are taken) (a ring then keeps its hole, coarser). The fill brush, blend mode and opacity
  of the state apply; `NONE` copies.
- **Antialiasing** (`setAntialias()`, off by default; `SHAPOGFX2D_ANTIALIAS`): the
  path is scanned on 4 sub-rows per pixel row, each sampled at its center, and the
  1/16 columns inside on each sub-row are summed into the coverage of the pixel,
  0..64, which is directly the alpha64 of the blend (so a pixel half covered gets half
  the color's alpha x opacity). The coverage of a row is accumulated as deltas (2
  bytes per pixel of the path's width, in the scratch memory or, up to 128 pixels, on
  the stack; without room the path is drawn without antialiasing) and painted in runs
  of equal coverage for a solid brush, per pixel for a gradient. Not with the `NONE`
  blend mode, which copies. How the other calls
  (rectangles, polygons, lines, outlines, text, images) are antialiased is described
  in [Graphics2D](04_graphics2d.md#semantics).
- **Pictures**: `drawPicture()` draws the shapes in order, each under
  `transform of the state x Shape::transform`, with its own brushes and stroke style
  (a shape whose `fill` has no alpha and no gradient is not filled, one whose `stroke`
  has none or whose width is 0 is not stroked). `SHAPE_FILL_CURRENT_COLOR` /
  `SHAPE_STROKE_CURRENT_COLOR` replace the RGB of the brush's color by `currentColor`
  (SVG's `currentColor`; the slot's color in rig), keeping its alpha and gradient.
  `clip` (in the picture's space, through the transform of the state) becomes the clip
  rectangle of the context for the shape: exact without a rotation, else its bounding
  box; a shape clipped away entirely is skipped. `SHAPE_STROKE_CURRENT_WIDTH`
  replaces the width of the stroke style by `currentStrokeWidth` (the stroke width
  of the slot in rig, which an animation changes). IMAGE shapes draw the texture with
  its pixels at `(0, 0)-(width, height)` of the shape's space (`drawImage()` under the
  transform: nearest neighbor, bilinear when antialiasing is on) with the alpha of `fill.color` as the opacity; TEXT
  shapes draw `text` with the bitmap font `font` (a GFXfont or an LVGL font, or the context's font) in
  `fill.color`, the baseline at `(x, y)` (the cursor `ascent` above). The state is
  restored afterwards (no state stack is used). A picture with a bit of `features`
  outside `SUPPORTED_FEATURES` draws nothing.
- **Room for later features**: as for rig, generated headers initialize the
  structures by position, members are only appended and zero means "not used", so
  `FORMAT_VERSION` and `Picture::features` leave room for dashes, masks, patterns and
  the like.

## Cost

Cost: `src/gfx2d/vg.cpp` is 26.0 KB on a Cortex-M33 and 31.4 KB on a Cortex-M0+
(`-O2`; about 3 KB of it the antialiased lines, outlines, sectors and frames).
The fills, lines and outlines reference it (for their antialiased path), so a
program using `Graphics2D` links it; the sampled masks and the bilinear images add
11.4 KB to `images.cpp` (a sampler per source format), and the routing about
1.5 KB to `graphics2d.cpp` and `shapes.cpp`; the rings add about 1 KB to each of
`shapes.cpp` and `vg.cpp` (`-Os`, Cortex-M33). With antialiasing on, the fills
and the Wu lines of demorig's stars, ring and buttons cost about twice the plain
ones on the host; the bilinear images dominate the frame (see "Antialiasing" in [Graphics2D](04_graphics2d.md#semantics) in
[Graphics2D](04_graphics2d.md#semantics)). Off, only a flag is tested per call. A stroked segment
costs its quadrilateral and a join polygon (3 or 4 vertices; 8 to 32 for round
ones); the pixel work is that of the polygons of `shapes.cpp` plus, with
antialiasing, four sub-rows per row and the per-pixel blend along the edges.
