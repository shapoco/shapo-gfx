Vector Graphics (vg)
################################################################################

Header: ``shapoco/gfx2d/vg.hpp`` (included by ``graphics2d.hpp``)

``shapoco::gfx2d::vg`` provides data types for filling paths made of lines and Bézier curves with a brush (solid color or gradient),
stroking them with a given width, cap and join, and handling them as pictures (sequences of shapes).
Drawing is done by ``fillPath()``, ``strokePath()`` and ``drawPicture()`` of ``Graphics2D``.
The data can be placed in flash as ``static const`` structures, and is either generated from SVG by :doc:`../tools/svg2cpp`
or assembled with ``PathBuilder``. The names are those of vector formats in general, not specific to SVG.

.. code-block:: cpp

   #include "shapoco/gfx2d/gfx2d.hpp"
   #include "logo.hpp"                          // output of svg2cpp (namespace logo)

   namespace g2 = shapoco::gfx2d;
   namespace vg = shapoco::gfx2d::vg;

   void frame(g2::Graphics2D &g) {
     g.setTransform(g2::affine2f::translation(20, 20).scale(2));
     g.drawPicture(logo::picture);              // curves stay smooth even at 2x

     // assembling by hand
     uint8_t ops[16]; float coords[64];
     vg::PathBuilder pb(ops, 16, coords, 64);
     pb.roundRect(0, 0, 100, 40, 8, 8);
     g.resetTransform();
     g.setFillColor(0xFF4080FF);
     g.setStrokeColor(g2::Colors::WHITE);
     g.setStrokeStyle(vg::strokeStyle(2, vg::LineCap::ROUND, vg::LineJoin::ROUND));
     g.drawPath(pb.path());                     // fill, then stroke
   }

Coordinates are continuous, as in ``affine2f``, and a path tracing the edges of the rectangle ``(x, y)-(x + w, y + h)`` fills
the pixels of ``Rect{x, y, w, h}``. Curves are flattened into polylines at draw time with a resolution matched to the current
transform matrix, so they do not become jagged when scaled up.

Data Structures
================================================================================

.. code-block:: cpp

   enum class PathOp : uint8_t { MOVE, LINE, QUAD, CUBIC, CLOSE };   // coordinate counts 2, 2, 4, 6, 0
   enum class FillRule : uint8_t { NONZERO, EVEN_ODD };

   struct Path {
     const uint8_t *ops;        // sequence of PathOp
     const float *coords;       // coordinates of each op (pathOpCoords(op) each)
     uint16_t opCount, coordCount;
     FillRule rule;
     uint8_t pad[3];
     RectF bounds;              // extent of the points including control points. Computed at draw time if empty
   };

   enum class GradientKind : uint8_t { LINEAR, RADIAL };
   enum class Spread : uint8_t { PAD, REFLECT, REPEAT };   // beyond the ends: end color / mirror / repeat
   struct GradientStop { float offset; Color color; };     // offset in ascending order within 0..1
   struct Gradient {
     GradientKind kind; Spread spread; uint8_t stopCount, pad;
     const GradientStop *stops;
     affine2f toGradient;       // drawing coordinates -> gradient coordinates (see below)
   };
   struct Brush { Color color; const Gradient *gradient; };   // solid color if gradient is nullptr

   enum class LineCap : uint8_t { BUTT, ROUND, SQUARE };
   enum class LineJoin : uint8_t { MITER, ROUND, BEVEL };
   struct StrokeStyle { float width; LineCap cap; LineJoin join; uint8_t pad[2]; float miterLimit; };

   enum class ShapeKind : uint8_t { PATH, IMAGE, TEXT };
   enum ShapeFlags : uint8_t { SHAPE_FILL_CURRENT_COLOR = 1, SHAPE_STROKE_CURRENT_COLOR = 2 };
   struct Text { const char *text; const GFXfont *font; float x, y; };   // (x, y) is the baseline
   struct Shape {
     ShapeKind kind; uint8_t flags, pad[2];
     const void *data;          // const Path * / const Texture * / const Text * depending on kind
     Brush fill, stroke;        // stroke is for PATH only
     StrokeStyle strokeStyle;
     affine2f transform;        // shape space -> picture space
     const RectF *clip;         // clip rectangle in picture space. nullptr: none
   };
   struct Picture { const Shape *shapes; uint16_t shapeCount, features; RectF bounds; };

Path
--------------------------------------------------------------------------------

Every op except the first continues from the current point. A ``LINE`` / ``QUAD`` /
``CUBIC`` right after ``CLOSE`` (or at the start) begins at the point of the last ``MOVE``. Fills close all subpaths; strokes
close only subpaths that end with ``CLOSE``. Overlapping regions are decided by ``NONZERO`` (the SVG default; counts winding) or
``EVEN_ODD`` (alternating).

Brush
--------------------------------------------------------------------------------

A solid color or a gradient (the α of ``color`` becomes its opacity and RGB is ignored).
A gradient has its own coordinate system: ``LINEAR`` varies along the x axis from 0 to 1, and ``RADIAL`` from the origin to the unit circle.
``toGradient`` maps drawing coordinates (before the ``Graphics2D`` transform matrix) into that coordinate system, so
linear gradients between two points, and elliptical or skewed radial gradients, are expressed by the same mechanism. ``linearGradient(p0, p1, stops, n, spread)``
and ``radialGradient(center, radius, stops, n, spread)`` create the common ones.

Stroke
--------------------------------------------------------------------------------

``width`` is the width centered on the path, in drawing coordinates, so it is scaled by the transform matrix
(correctly even when non-uniform). Caps are ``BUTT`` / ``ROUND`` / ``SQUARE``, joins are ``MITER`` / ``ROUND`` / ``BEVEL``, and
``miterLimit`` has the same meaning as in SVG (a miter farther than ``miterLimit × width / 2`` from the corner becomes BEVEL).
A zero-length subpath (``M L`` to the same point, or ``M Z``) draws a dot with ``ROUND`` and a square with ``SQUARE``,
and a subpath with only ``MOVE`` draws nothing (as in SVG). Dashes are not supported
(svg2cpp splits static dashes into subpaths).

Picture
--------------------------------------------------------------------------------

Shapes are drawn in order. For shapes with ``SHAPE_FILL_CURRENT_COLOR`` / ``SHAPE_STROKE_CURRENT_COLOR``,
the RGB of the brush color is replaced by the color passed to ``drawPicture()`` (SVG ``currentColor``; the slot color in rig)
(α and gradients are kept). For shapes with ``SHAPE_STROKE_CURRENT_WIDTH``, the stroke width is replaced by the
width passed to ``drawPicture()`` (the slot stroke width in rig, which can be animated). ``clip`` is applied as the ``Graphics2D`` clip rectangle, so
under rotation it becomes the bounding rectangle. ``IMAGE`` places the texture at ``(0, 0)-(width, height)`` in shape space
(``drawImage()`` through the transform matrix, nearest-neighbor sampling), with the α of ``fill.color`` as opacity.
``TEXT`` draws ``text`` in ``fill.color`` with the bitmap font ``font`` (the context's font if nullptr)
(the baseline at ``(x, y)``).

Format version
--------------------------------------------------------------------------------

``FORMAT_VERSION`` and ``Picture::features`` are reserved on the same principle as in rig: generated headers initialize positionally,
and members are only added at the end. Pictures with bits set that are not in ``SUPPORTED_FEATURES`` are not drawn.

PathBuilder
================================================================================

Assembles a ``Path`` into arrays provided by the user. Ops exceeding the capacity are discarded and ``overflowed()`` becomes true.

.. csv-table::
   :header: "Function", "Description"

   "``PathBuilder(ops, opCapacity, coords, coordCapacity)``", "Destination arrays and their capacities"
   "``moveTo`` / ``lineTo`` / ``quadTo`` / ``cubicTo`` / ``close``", "Append one op (chainable)"
   "``rect(x, y, w, h)`` / ``roundRect(x, y, w, h, rx, ry)``", "Rectangle, rounded rectangle (corners are cubic Béziers)"
   "``ellipse(cx, cy, rx, ry)`` / ``circle(cx, cy, r)``", "Ellipse (4 cubic Béziers), circle"
   "``arc(cx, cy, rx, ry, startAngle, endAngle)``", "Elliptical arc (angles are parametric as in ``drawArc()``, clockwise). A line from the current point to the start point (moveTo if the path is empty), followed by cubic Béziers of at most a quarter turn each"
   "``polyline(points, n, closed)``", "Polyline (a polygon if closed)"
   "``Path path(FillRule = NONZERO) const``", "The ``Path`` built so far (``bounds`` already computed)"

``pathBounds(path)`` returns the extent of the points including control points.

Vector Drawing in Graphics2D
================================================================================

Brushes, stroke style and the anti-aliasing flag are part of the state, and are saved and restored by ``pushState()`` /
``popState()``.

.. csv-table::
   :header: "Member", "Description"

   "``void setAntialias(bool)`` / ``bool antialias() const``", "Anti-aliasing (default false). Affects vector drawing and area fills (see below)"
   "``void setFillBrush(const vg::Brush &)`` / ``setFillColor(Color)`` / ``fillBrush()``", "Fill brush (default opaque white)"
   "``void setStrokeBrush(const vg::Brush &)`` / ``setStrokeColor(Color)`` / ``strokeBrush()``", "Stroke brush"
   "``void setStrokeStyle(const vg::StrokeStyle &)`` / ``setStrokeWidth(float)`` / ``strokeStyle()``", "Stroke style (default width 1, BUTT, MITER, 4)"
   "``void fillPath(const vg::Path &)``", "Fill with the fill brush"
   "``void strokePath(const vg::Path &)``", "Stroke with the stroke brush and style"
   "``void drawPath(const vg::Path &)``", "Fill, then stroke"
   "``void strokePolyline(const vec2f *, int n, bool closed = false)``", "Stroke a polyline as a path of lines (split above 64 points)"
   "``void drawPicture(const vg::Picture &, Color currentColor = BLACK, float currentStrokeWidth = 1)``", "Draw the picture's shapes with their own brushes. The state is unchanged afterwards"

All of these follow the transform matrix, clip rectangle, blend mode and opacity. Existing functions with a ``Color`` argument such as ``fillRect()``
do not use brushes, but when anti-aliasing is ON, area fills
(``fillRect()``, ``fillEllipse()`` and circles, ``fillRoundRect()``, ``fillPolygon()`` and triangles) are drawn as paths of the same shape by
this rasterizer and anti-aliased (integer rectangles with only a translation are excluded since they cover whole pixels;
polygon vertices are at pixel centers, up to 64 vertices, even-odd). Lines and outlines are covered too: ``drawLine()`` / ``drawPolyline()`` /
``drawPolygon()`` first map the points to the target with the transform matrix (so they stay 1 pixel wide when scaled), then draw them as
Wu-algorithm thin lines (along the major axis, each column fills the 2 pixels the line straddles, weighted by position; a few instructions per pixel,
no per-row processing. At a vertex, the next segment fills its first column's pixels only by the amount exceeding the weight left by the previous segment, so
vertices are neither painted twice nor made lighter). Axis-parallel lines produce the same pixels as without AA. ``drawEllipse()`` / ``drawCircle()`` / ``drawArc()`` / ``drawRoundRect()`` draw the outline of the shape
moved half a pixel inward with the same thin lines (so it stays inside the fill), ``fillSector()`` uses a sector path (arcs are
the cubic Béziers of ``PathBuilder::arc()``), ``fillRing()`` an even-odd path of the outer and inner ellipses, ``fillRingSector()``
a single loop of the outer arc, the cut edges and the reversed inner arc, and ``drawRect()`` an even-odd path of the outer and inner rectangles
(integer frames with only a translation are drawn as before).
Text and bitmaps under a transform matrix (scaling, rotation) sample the mask at 4 points in a 2×2 grid per pixel, and blend
the foreground with α = lit bits / 4 and the background with α = unlit bits / 4 (5 levels; at integer scales the 4 points fall on
the same source pixel, so nothing changes; untransformed text is already exact and unchanged). Images under a transform matrix (or clipped
by a polygon) are drawn one pixel at a time for pixels whose center is inside the outline or within 0.71 pixels outside it, by bilinear interpolation with premultiplied α of the
4 texels around the point under the center (transparent texels and key color texels get weight 0, so colors do not
bleed; the 4 texels are not reloaded while the point stays in the same cell; the premultiplied computation is skipped if all are opaque).
For pixels along the outline, α is multiplied by a coverage approximated from the edges (the product over edges of "signed distance of the center + 0.5" clamped to 0..1;
exact along an edge, approximated by the product at corners). Neither the rasterizer nor buffers are used.
The implementation is ``ImageAA`` in ``src/gfx2d/images.cpp`` (``row<F>()`` does the sampling, ``drawImageAA()`` is the entry point).
Unscaled blits are unchanged. Bilinear costs about 10 ns per pixel on the host, 5 to 7 times a nearest-neighbor blit.

How Drawing Works
--------------------------------------------------------------------------------

Filling
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

A curve is split into ``ceil(sqrt(1.5 L))`` segments (at most 64) for a transformed control polygon of length ``L`` pixels
(error of about 1/10 pixel; the density is set by the coefficient in ``segmentsFor()`` in ``vg.cpp``). Edges are collected in the arena's scratch memory (16 + 2 bytes per edge; strokes use
about 7 edges per segment), and with the same scan as polygons in ``shapes.cpp`` (columns of 1/16 pixel, filling pixels whose center
is inside), intersections are sorted per row and joined according to the fill rule (up to 64 intersections per row).

Stroking
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

A stroke makes a quadrilateral per segment, a join polygon per corner and a cap per end, all as loops of the same orientation, and
fills them at once with nonzero, so overlaps do not get darker even when translucent. Round joins and caps are 8-, 16- or 32-gons depending on the radius,
and no trigonometric functions are used at runtime.

When the edges do not fit
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When edges do not fit in memory, fill curves are subdivided more coarsely to match (the number of segments is proportional to the square root of the length, so
coarseness grows with the square of the shortfall; stroke loops are convex and correct even when cut, so they are not coarsened). A loop that still does not fit is cut, and both parts are closed with a chord to the first point.
This is exact for convex loops (all stroke loops are convex); for concave fills the chord may be visible.
The path is drawn part by part in sequence, so with translucency the seams between parts may be visible.
Without an arena, drawing works the same way with a 24-edge buffer on the stack.

Anti-aliasing
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With ``setAntialias()`` (default OFF, ``SHAPOGFX2D_ANTIALIAS``), each pixel row is scanned as 4 sub-rows, and
the number of inside 1/16 columns in each sub-row is summed into the pixel coverage (0..64). This is used directly as the blend
weight (alpha64), so a half-covered pixel is blended with half of the color's α × opacity.
Coverage is accumulated in a one-row difference array (2 bytes per pixel of path width; in scratch memory, or on the
stack up to 128 pixels); runs of equal coverage are merged for solid colors, and gradients are filled per pixel.
It has no effect with the ``NONE`` blend mode (overwrite). Area fills are anti-aliased via the same path as described above,
while lines, outlines, images and text are not.

Gradients
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Gradients build a 64-color table per call and step the pixel position in Q16 integers (restarting from the exact value every 32 pixels,
so errors do not accumulate). The radial distance is computed with ``isqrt32`` of Q12 components (saturating at 8 times
the radius). There are no per-pixel floating-point operations.

Compile-Time Options
================================================================================

``SHAPOGFX2D_ANTIALIAS=0`` (default 1) removes the anti-aliasing code. Regardless of ``setAntialias()``, drawing is done
the same way as polygons (``src/gfx2d`` only; public types do not change).

Code Size and Performance Guide
================================================================================

The code of ``src/gfx2d/vg.cpp`` is 26.0 KB on Cortex-M33 and 31.4 KB on Cortex-M0+ (``-O2``; about 3 KB of it is
anti-aliasing of lines, outlines, sectors and frames. Fills and lines reference it for anti-aliasing, so it is linked into any program that uses
``Graphics2D``). Sampling of text and bitmaps and bilinear interpolation of images take 11.4 KB in ``images.cpp``
(a sampler per source format), and the branches in each drawing function take about 1.5 KB in total in ``graphics2d.cpp`` / ``shapes.cpp``.
A demorig frame with AA ON costs about 7 times as much as with it OFF in host measurements, almost all of it bilinear interpolation of the
character (fills and thin lines cost about 2 times). When OFF, only a flag check per call remains. The per-pixel cost is the same as polygons; anti-aliasing adds
edge stepping for 4 sub-rows and blending of outline pixels. A stroke costs the edges of one quadrilateral and one join polygon
(3 to 4 vertices, 8 to 32 if round) per segment.

Drawing complex illustrations every frame is not suited to embedded systems. For a static picture, it is cheaper to draw it once into a ``Surface``
and use it with ``drawImage()``.
