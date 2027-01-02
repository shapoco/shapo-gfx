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
   enum ShapeFlags : uint8_t { SHAPE_FILL_CURRENT_COLOR = 1, SHAPE_STROKE_CURRENT_COLOR = 2,
                              SHAPE_STROKE_CURRENT_WIDTH = 4 };
   struct Text { const char *text; Font font; float x, y; };   // (x, y) is the baseline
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
(as ``drawImage()`` through the transform matrix does), with the α of ``fill.color`` as opacity.
``TEXT`` draws ``text`` in ``fill.color`` with the bitmap font ``font`` (a GFXfont or an LVGL font; the context's font if nullptr)
(the baseline at ``(x, y)``).

Format version
--------------------------------------------------------------------------------

Headers generated earlier keep compiling when a newer version adds members to the structs.
Pictures whose ``Picture::features`` has bits that are not in ``SUPPORTED_FEATURES`` (features this version does not support) are not drawn.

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

   "``void setAntialias(bool)`` / ``bool antialias() const``", "Anti-aliasing (default false). Affects vector drawing and the other drawing functions (see below)"
   "``void setFillBrush(const vg::Brush &)`` / ``setFillColor(Color)`` / ``fillBrush()``", "Fill brush (default opaque white)"
   "``void setStrokeBrush(const vg::Brush &)`` / ``setStrokeColor(Color)`` / ``strokeBrush()``", "Stroke brush"
   "``void setStrokeStyle(const vg::StrokeStyle &)`` / ``setStrokeWidth(float)`` / ``strokeStyle()``", "Stroke style (default width 1, BUTT, MITER, 4)"
   "``void fillPath(const vg::Path &)``", "Fill with the fill brush"
   "``void strokePath(const vg::Path &)``", "Stroke with the stroke brush and style"
   "``void drawPath(const vg::Path &)``", "Fill, then stroke"
   "``void strokePolyline(const vec2f *, int n, bool closed = false)``", "Stroke a polyline as a path of lines (split above 64 points)"
   "``void drawPicture(const vg::Picture &, Color currentColor = BLACK, float currentStrokeWidth = 1)``", "Draw the picture's shapes with their own brushes. The state is unchanged afterwards"

All of these follow the transform matrix, clip rectangle, blend mode and opacity.
Functions with a ``Color`` argument such as ``fillRect()`` do not use brushes.

Anti-aliasing
--------------------------------------------------------------------------------

With ``setAntialias(true)`` (default OFF), the pixels along an outline are blended by how much of them the shape covers.
It affects not only vector drawing but the other drawing functions of ``Graphics2D`` too.

.. csv-table::
   :header: "What", "With anti-aliasing"

   "Paths, pictures", "Smooth outlines of fills and strokes"
   "Fills: ``fillRect()``, ``fillEllipse()``, ``fillRoundRect()``, ``fillPolygon()``, ``fillSector()``, ``fillRing()``, etc.", "Same as above"
   "Lines and outlines: ``drawLine()``, ``drawPolygon()``, ``drawEllipse()``, ``drawArc()``, ``drawRoundRect()``, ``drawRect()``, etc.", "Smooth lines. The width does not change, and outlines stay inside the fill"
   "Scaled or rotated text and bitmaps", "Edges in 5 levels (bilinear interpolation for LVGL fonts of 2 bits or more)"
   "Scaled or rotated images, and images clipped by a polygon", "Bilinear interpolation and smooth outlines. Transparent parts and the key color do not bleed"

Anti-aliasing changes nothing in these cases:

- Fills and lines with the ``NONE`` blend mode (overwrite)
- Integer rectangles and frames, and horizontal and vertical lines, with only a translation (they are aligned to pixels already)
- Text, bitmaps and images (not clipped by a polygon) without a transform or with only a translation
- ``fillPolygon()`` with more than 64 vertices

The vertices of lines and the overlapping segments of a stroke are not painted twice, even when translucent.

Anti-aliasing has a cost: about 2 times for fills and lines, and 5 to 7 times for the bilinear interpolation of images (measured on a host PC).

Memory
--------------------------------------------------------------------------------

Drawing a path uses the scratch memory of the arena.

- 18 bytes per edge. A curve ``L`` pixels long after the transform is split into about ``sqrt(1.5 L)`` segments (at most 64). A stroke needs about 7 edges per segment.
- With anti-aliasing, another 2 bytes per pixel of the path's width.

Without enough memory paths are still drawn, but the quality drops:

- The curves of fills become coarser.
- If that is not enough, the path is drawn in parts. The cut may be visible in concave shapes, and the seams between the parts when translucent.
- Without an arena, paths wider than 128 pixels are not anti-aliased.

There can be at most 64 intersections per scanline.

Compile-Time Options
================================================================================

``SHAPOGFX2D_ANTIALIAS=0`` (default 1) removes the anti-aliasing code. ``setAntialias()`` then has no effect.

Code Size and Performance Guide
================================================================================

The code of vector drawing is 26.0 KB on Cortex-M33 and 31.4 KB on Cortex-M0+ (``-O2``).
Fills and lines reference it for anti-aliasing, so it is linked into any program that uses ``Graphics2D``.
Anti-aliasing of text, bitmaps and images takes another 11.4 KB. ``SHAPOGFX2D_ANTIALIAS=0`` reduces this when it is not needed.

A demorig frame with AA ON costs about 7 times as much as with it OFF in host measurements, almost all of it bilinear interpolation of the
character's images. The cost of a stroke grows with the number of segments, and with round joins and caps.

Drawing complex illustrations every frame is not suited to embedded systems. For a static picture, it is cheaper to draw it once into a ``Surface``
and use it with ``drawImage()``.
