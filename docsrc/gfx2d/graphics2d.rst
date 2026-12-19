Graphics2D
################################################################################

Header: ``shapoco/gfx2d/graphics2d.hpp``

Overview
================================================================================

``Graphics2D`` is a drawing context for a ``Surface``.

- The target surface is given in the constructor or with ``setTarget()``. Only a copy of the ``Surface`` struct is kept;
  the user manages the lifetime of the pixel buffer.
- All colors are ``Color`` (ARGB8888). How a color is applied is determined by the state's blend mode and opacity (``setBlend()``);
  with the default (``ALPHA``, 255), an alpha of 255 overwrites, 0 draws nothing, and anything in between blends.
- Coordinates pass through the state's transform matrix (``setTransform()`` etc.) and are then clipped by the clip rectangle (the whole target surface by default).
- No memory is allocated. ``pushState()`` and some transformed shapes use the arena passed to ``init()``.
  Without an arena, everything except ``pushState()`` can still be drawn.

.. code-block:: cpp

   static uint8_t arena[4096];

   g2::Graphics2D g(surface);
   g.init(arena, sizeof(arena));      // state stack and scratch memory (optional)
   g.clear(g2::makeColor(20, 24, 40));
   g.fillRect(10, 10, 100, 50, g2::Colors::RED);
   g.drawLine(0, 0, 319, 239, g2::makeColor(255, 255, 255, 128));

   g.pushState();
   g.translate(160, 120);
   g.rotate(0.3f);
   g.fillRect(-40, -20, 80, 40, g2::Colors::YELLOW);   // rotated rectangle
   g.popState();

Memory and state
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``bool init(const Config &, void *arena, size_t arenaSize)`` / ``init(arena, arenaSize)``", "Passes the arena. The state stack (``SHAPOGFX2D_STACK_DEPTH`` levels) is placed in it and the rest becomes scratch memory. Returns ``false`` if it is smaller than the stack. ``Config`` is currently empty"
   "``void deinit()`` / ``bool isInitialized() const``", "Stops using the arena / whether an arena is set"
   "``static size_t arenaBytes(size_t scratchBytes = 2048)``", "Arena size needed for the stack plus ``scratchBytes`` bytes of scratch"
   "``bool pushState()``", "Pushes the whole state (transform matrix, clip, blending, color key, font, text color) onto the stack. Returns ``false`` and does nothing if the stack is full or there is no arena"
   "``void popState()``", "Restores the pushed state. Only the text cursor is not restored"
   "``int stateDepth() const``", "Number of pushed levels"
   "``const GraphicsState2D &state() const`` / ``void setState(const GraphicsState2D &)``", "Gets / sets the whole state at once (no arena needed)"

Scratch memory is used for polygons with more than 12 edges (24 bytes per edge), for subdividing the corners of rotated rounded rectangles finely,
and for the edge and coverage buffers of vector drawing (:doc:`vg`).
When it runs short, polygons recompute all edges from the vertices on every row (slower but with the same result), rounded rectangles approximate each corner with 4 segments,
and paths are drawn with coarser curves or in parts.

Target surface and clip
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``Graphics2D()`` / ``explicit Graphics2D(const Surface &)``", "Constructors"
   "``void setTarget(const Surface &)``", "Sets the target surface and resets the clip rectangle. Surfaces in a disabled format, or wider or taller than ``SHAPOGFX_COORD_MAX``, are rejected as targets"
   "``const Surface &target() const`` / ``bool hasTarget() const``", "Gets the target surface / whether one is set"
   "``PixelFormat format() const`` / ``Rect bounds() const``", "Format / full rectangle of the target surface"
   "``void setClipRect(const Rect &)`` / ``setClipRect(x, y, w, h)``", "Clip rectangle (intersected with the target surface). In target pixel coordinates; the transform matrix does not apply"
   "``void resetClipRect()`` / ``Rect clipRect() const``", "Resets / gets the clip rectangle"

Rectangles are half-open ranges ``[x, x + w) x [y, y + h)``; negative sizes are normalized (see ``Rect`` in :doc:`../gfx3d/math`).

Transform matrix
================================================================================

An affine transform that maps coordinates passed to drawing functions to target pixel coordinates (``affine2f`` in :doc:`../gfx3d/math`).
Perspective transforms are not possible.

.. csv-table::
   :header: "Member", "Description"

   "``void setTransform(const affine2f &)`` / ``void resetTransform()``", "Sets / resets to the identity matrix"
   "``const affine2f &transform() const``", "Gets"
   "``void applyTransform(const affine2f &m)``", "``transform = transform * m`` (``m`` applies first)"
   "``void translate(x, y)`` / ``scale(sx, sy)`` / ``scale(s)`` / ``rotate(angle)`` / ``rotate(angle, cx, cy)``", "Multiplies from the right (as in canvas, what is written later applies first). Angles are in radians, clockwise on screen"
   "``vec2f toTarget(const vec2f &p) const``", "Drawing-function coordinates to target pixel coordinates (continuous coordinates; the pixel is the floor of the result)"
   "``bool fromTarget(const vec2f &p, vec2f &out) const``", "Target pixel coordinates to drawing-function coordinates. Returns false if the transform matrix is not invertible (``out`` is unchanged)"
   "``TransformKind transformKind() const``", "Kind of matrix: ``IDENTITY`` / ``TRANSLATE`` (translation only) / ``SCALE`` (scaling, mirroring and translation) / ``AFFINE`` (includes rotation or shear)"

The kind of matrix is determined once when it changes, and drawing functions choose their code path by it.

- ``IDENTITY`` / ``TRANSLATE`` draw with the same code as without a transform matrix (just adding an integer offset to integer coordinates).
  Fractional translation is rounded to pixels.
- ``SCALE`` draws rectangles, ellipses and images still axis-aligned, as rectangles with corners rounded to pixels.
- ``AFFINE`` draws rectangles as polygons, ellipses as general ellipses and images as affine mappings.
- Sine components below 1e-6 left over from rotations by multiples of π are ignored (a 180° rotation is treated as ``SCALE``).

Coordinate conventions:

- Coordinates are continuous, and pixel ``(x, y)`` covers ``[x, x + 1) x [y, y + 1)``. **Areas**
  (rectangles, ellipses, images) fill the pixels whose centers are inside them. When a transformed edge passes exactly
  through a center, the pixel belongs to the right / bottom side.
- **Points** (line segment endpoints, polygon vertices, ``setPixel()``, circle centers) refer to pixels; the pixel center is transformed, and the result is the pixel containing it.
- **Lines** (``drawLine()``, ``drawHLine()``, outlines of ellipses and rounded rectangles, etc.) stay 1 pixel wide after transformation.
  The ``thickness`` of ``drawRect()`` is treated as an area, so it gets thicker when scaled.
- Ellipse angles are pre-transform angles. Mirroring transforms reverse their direction.

Blending and color key
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void setBlend(BlendMode mode, int opacity = 255)``", "Blend mode and opacity (0..255)"
   "``void setBlendMode(BlendMode)`` / ``void setOpacity(int)``", "Changes only one of them"
   "``BlendMode blendMode() const`` / ``int opacity() const``", "Gets"
   "``void setColorKey(Color)`` / ``void clearColorKey()``", "Sets / clears the color key for ``drawImage()``"
   "``bool hasColorKey() const`` / ``Color colorKey() const``", "Gets"

.. csv-table::
   :header: "``BlendMode``", "Shapes and text", "Images"

   "``ALPHA`` (default)", "Blends by color alpha x opacity", "Blends by pixel alpha (ARGB4444 only) x opacity. Copies for formats without alpha at opacity 255"
   "``ADD``", "Saturating addition of the color weighted by alpha x opacity", "Same as left"
   "``NONE``", "Overwrites with the color. If the target is ARGB4444, the color's alpha is also written", "Copies. Between ARGB4444 surfaces, alpha is copied too"

``clear()`` overwrites regardless of blending.
``ALPHA`` into an ARGB4444 target interpolates the color channels as over an opaque pixel and makes the target alpha
the union of both (``a_d + (1 - a_d) × a``); the color is not weighted by the target's alpha. To cache translucent
drawing in an ARGB4444 surface, clear it to the color of its translucent layer with alpha 0 first
("Caching a translucent overlay" in :doc:`surface`).
``bitOpPhysRect()`` / ``darkenPhysRect()`` / ``lightenPhysRect()`` also ignore the transform matrix, blending and opacity, and process a rectangle in target pixel coordinates clipped by the clip rectangle.

The color key applies only to ``drawImage()``. Image pixels matching the key color are not drawn.
The comparison uses the key converted to the image's format (for ARGB4444, alpha is compared too).

Pixels and rectangles
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void clear(Color)``", "Overwrites the whole clip rectangle (the transform matrix and blending do not apply)"
   "``void setPixel(int x, int y, Color, bool transformed = true)``", "Draws one pixel. If ``transformed`` is false, the transform matrix is bypassed"
   "``Color getPixel(int x, int y, bool transformed = true) const``", "Reads one pixel (``TRANSPARENT`` outside the target surface)"
   "``void bitOpPhysRect(const Rect &, BitOp op, uint32_t operand = 0)`` / ``bitOpPhysRect(x, y, w, h, op, operand)``", "Sets each pixel in the rectangle to ``pixel op operand`` (``BitOp``: ``NOT`` / ``OR`` / ``AND`` / ``XOR``; ``NOT`` ignores the operand). The operand is a native pixel value without color conversion, using the low ``bitsPerPixel()`` bits (for RGB565_SWAPPED, the pre-swap RRRRRGGGGGGBBBBB)"
   "``void darkenPhysRect(const Rect &)`` / ``darkenPhysRect(x, y, w, h)``", "Darkens the rectangle: halves each channel (``v >> 1``). ARGB4444 alpha is kept. GRAY1 clears pixels where x + y is odd (checkerboard)"
   "``void lightenPhysRect(const Rect &)`` / ``lightenPhysRect(x, y, w, h)``", "Lightens the rectangle: halves the distance of each channel from its maximum (``(v >> 1) | MSB``). ARGB4444 alpha is kept. GRAY1 sets pixels where x + y is odd"
   "``Color texturePixel(const Texture &, int x, int y)``", "(Free function) Reads one texture pixel. ``TRANSPARENT`` out of range and for pixel formats excluded from the build"
   "``Color texturePixel(const Texture &, int x, int y, Color key)``", "(Free function) Additionally, pixels matching the color key ``key`` by the same comparison as ``drawImage()`` are ``TRANSPARENT``"
   "``void fillRect(const Rect &, Color)`` / ``fillRect(x, y, w, h, Color)`` / ``fillRect(const RectF &, Color)``", "Filled rectangle"
   "``void drawRect(const Rect &, Color, int thickness = 1)`` / ``drawRect(x, y, w, h, Color, thickness)`` / ``drawRect(const RectF &, Color, float thickness = 1)``", "Rectangle outline, drawn ``thickness`` wide inside the rectangle"
   "``void fillRoundRect(const Rect &, int radius, Color)`` / ``fillRoundRect(x, y, w, h, radius, Color)`` / ``fillRoundRect(const RectF &, float, Color)``", "Filled rounded rectangle"
   "``void drawRoundRect(...)``", "Rounded rectangle outline (1 pixel wide)"
   "``void drawHLine(x, y, w, Color)`` / ``drawVLine(x, y, h, Color)``", "1-pixel-wide horizontal / vertical line"

Ellipses and circles
================================================================================

An ellipse is inscribed in the given rectangle. Its outline is a closed 1-pixel-wide line consistent with the fill.
Axis-aligned ellipses (up to translation and scaling) compute each row's width with an integer square root (on cores with an FPU,
``SHAPOGFX2D_FPU_SQRT`` seeds it with ``sqrtf()`` and corrects to the same integer).

.. csv-table::
   :header: "Member", "Description"

   "``void fillEllipse(const Rect &, Color)`` / ``fillEllipse(x, y, w, h, Color)`` / ``fillEllipse(const RectF &, Color)``", "Filled ellipse"
   "``void drawEllipse(...)``", "Ellipse outline"
   "``void fillCircle(int cx, int cy, int radius, Color)`` / ``fillCircle(const vec2f &center, float radius, Color)``", "Filled circle (diameter ``2 * radius + 1``)"
   "``void drawCircle(...)``", "Circle outline"

Arcs and sectors
================================================================================

Draws the part of an ellipse (inscribed in a rectangle) within the angle range ``startAngle`` to ``endAngle``.
``drawArc`` draws only the in-range pixels of ``drawEllipse``, and ``fillSector`` those of ``fillEllipse``,
so the shape matches the ellipse.

.. csv-table::
   :header: "Member", "Description"

   "``void drawArc(const Rect &, float startAngle, float endAngle, Color)`` / ``drawArc(x, y, w, h, ...)`` / ``drawArc(const RectF &, ...)``", "Elliptical arc"
   "``void fillSector(...)``", "Filled sector (pie)"
   "``void drawCircleArc(int cx, int cy, int radius, float startAngle, float endAngle, Color)`` / ``drawCircleArc(const vec2f &, float, ...)``", "Circular arc"
   "``void fillCircleSector(...)``", "Circular sector"

- Angles are in radians, measured clockwise on screen from the +x axis.
- Angles are **parametric angles**. The ellipse is regarded as a stretched circle, and the angle is taken on that circle
  (angle ``t`` points in the direction of ``(rx cos t, ry sin t)``). So 45° points at the corner of the bounding rectangle, and sectors of equal angle have equal area
  (proportions are preserved even in an elliptical pie chart). With a transform matrix, too, the angle is on the pre-transform ellipse.
- ``endAngle`` is taken after ``startAngle`` modulo 2π. ``(0, -π/2)`` is three quarters of a turn.
  If ``endAngle - startAngle >= 2π`` the whole ellipse is drawn; if ``endAngle == startAngle`` nothing is drawn.
- Sectors sharing an angle neither overlap nor leave gaps (pixels on the boundary belong to exactly one of them).
  A pie chart drawn semi-transparently has no doubled seams. This also holds under rotation, shear and mirroring transforms.

.. code-block:: cpp

   // Pie chart
   float a = 0;
   for (int i = 0; i < n; i++) {
     const float sweep = values[i] * (2 * PI / total);
     g.fillSector(40, 40, 120, 80, a, a + sweep, colors[i]);
     a += sweep;
   }

Rings (donuts)
================================================================================

Fills an ellipse minus the ellipse (with the same center) inscribed in the rectangle shrunk by ``thickness`` on all four sides.
Overlaying ``fillRing(r, t)`` and ``fillEllipse()`` of the inner rectangle matches ``fillEllipse(r)`` exactly, with no overlap or gap
(also under a transform matrix). This can be used as is to put a circle of another color or a text background in the middle of a donut.

.. csv-table::
   :header: "Member", "Description"

   "``void fillRing(const Rect &, int thickness, Color)`` / ``fillRing(x, y, w, h, thickness, Color)`` / ``fillRing(const RectF &, float thickness, Color)``", "Ring (an ellipse minus the inner ellipse)"
   "``void fillRingSector(const Rect &, int thickness, float startAngle, float endAngle, Color)`` / ``fillRingSector(x, y, w, h, thickness, ...)`` / ``fillRingSector(const RectF &, float thickness, ...)``", "Ring sector (one slice of a donut chart)"
   "``void fillCircleRing(int cx, int cy, int radius, int thickness, Color)`` / ``fillCircleRing(const vec2f &, float radius, float thickness, Color)``", "Circular ring. ``radius`` is the outer radius, and the hole radius is ``radius - thickness``"
   "``void fillCircleRingSector(...)``", "Circular ring sector"

- ``thickness`` is in the same pre-transform coordinates as the rectangle; under ``scale(2)`` the thickness doubles too.
- If ``thickness <= 0``, or ``2 * thickness`` is at least the shorter side of the rectangle (the inner rectangle is empty), the whole ellipse is filled.
- As in ``fillSector()``, angles are parametric angles of the outer ellipse. The cuts are straight lines from the center, so
  ring sectors sharing an angle neither overlap nor leave gaps. ``fillRingSector()`` matches
  ``fillSector()`` minus the inner ellipse.
- With ``setAntialias(true)``, it is filled as an even-odd path of the outer and inner ellipses (a sector is one loop tracing the outer arc, the cut and the inner arc in reverse).
  Without an arena the hole remains, but curves become coarser.

.. code-block:: cpp

   // Donut chart with a label in the middle
   float a = 0;
   for (int i = 0; i < n; i++) {
     const float sweep = values[i] * (2 * PI / total);
     g.fillRingSector(40, 40, 120, 80, 14, a, a + sweep, colors[i]);
     a += sweep;
   }
   g.fillEllipse(54, 54, 92, 52, g2::Colors::WHITE);   // inner rectangle: fits the hole exactly

   // Progress ring
   g.fillCircleRing(cx, cy, 20, 4, g2::makeColor(40, 40, 70, 80));
   g.fillCircleRingSector(cx, cy, 20, 4, -PI / 2, -PI / 2 + progress * 2 * PI,
                          g2::makeColor(230, 90, 40));

Lines and polygons
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void drawLine(int x0, int y0, int x1, int y1, Color)`` / ``drawLine(const vec2i &, const vec2i &, Color)`` / ``drawLine(const vec2f &, const vec2f &, Color)``", "Line segment, including both endpoints"
   "``void drawPolyline(const vec2i *points, int count, Color)`` / ``vec2f`` version", "Polyline"
   "``void drawPolygon(const vec2i *points, int count, Color)`` / ``vec2f`` version", "Closed polygon outline"
   "``void fillPolygon(const vec2i *points, int count, Color)`` / ``vec2f`` version", "Filled polygon (even-odd rule, up to 32 intersections per scanline)"
   "``void fillTriangle(x0, y0, x1, y1, x2, y2, Color)`` / ``fillTriangle(const vec2f &, const vec2f &, const vec2f &, Color)`` / ``drawTriangle(...)``", "Filled / outlined triangle"

- Line segments are walked along the major axis in 16.16 fixed point, and parts outside the clip range are cut off before walking. Consecutive pixels on the same row are filled together as a span.
- Polygon vertices refer to pixels just like line segment endpoints, and edges pass through the centers of the vertex pixels
  (with a transform matrix, the center of the pixel that the transformed vertex center lands in, as in ``drawLine()``).
  Pixels whose centers are inside are filled (on an edge, only on the left and top edges), so the fill does not stick out of
  the outline drawn by ``drawPolygon()`` with the same vertices. A polygon whose vertices are the rectangle corners ``(x, y)``-``(x + w, y + h)`` fills the pixels of ``Rect{x, y, w, h}``.
- Each edge does one division on its first row and is then walked exactly with an integer DDA, so an edge shared by two polygons lands on the same columns in both,
  with no gap or overlap.

Images
================================================================================

.. code-block:: cpp

   void drawImage(const Texture &img, int dx, int dy);
   void drawImage(const Texture &img, int dx, int dy, const Rect &src);
   void drawImage(const Texture &img, int dx, int dy, const Rect &src,
                  const int16_t *polygon, int count);                   // only inside a convex polygon
   void drawImage(const Texture &img, const Rect &dst, const Rect &src);   // scaled
   void drawImage(const Texture &img, const Rect &dst);
   void drawImage(const Texture &img, int dx, int dy, int dw, int dh,
                  int sx, int sy, int sw, int sh);

Draws an image of any format. If its format differs from the target surface, it is converted.
The blend mode, opacity and color key come from the state, and position and size pass through the transform matrix.

- ``src`` draws only part of the image. Parts of ``src`` outside the image are not drawn and leave their area untouched.
- Given ``dst``, ``src`` is stretched to that size (nearest neighbor). Target pixel ``t`` (of ``dw`` pixels) shows
  the source pixel under its center, ``floor((2t + 1) sw / 2dw)``.
  A negative ``dst`` width or height mirrors in that direction. Width and height are limited to 32767 (beyond that, nothing is drawn).
- Given ``polygon``, only the part of ``src`` inside the convex polygon is drawn. The vertices are x, y pairs in image pixel coordinates
  with the top left of ``src`` as the origin (texel corners; winding direction does not matter), 3 to ``IMAGE_POLYGON_MAX`` (16) of them.
  A target pixel is drawn when the source point corresponding to its center is inside both ``src`` and the polygon (edges included).
  It is always drawn by the affine mapping path regardless of the transform matrix (also effective with ``SHAPOGFX2D_TRANSFORM=0``). With fewer than 3 vertices
  there is no polygon (same as the call above); with too many vertices or a polygon of zero area, nothing is drawn.
  For sprites with a lot of transparent margin, the margin pixels also cost scanning and alpha tests, so drawing with a polygon around the opaque part
  is faster by that much (``rig`` draws its parts this way; the polygons are made by dbones2cpp).

The code path depends on how much processing is needed.

.. csv-table::
   :header: "Condition", "Processing"

   "Translation only, copy within the same 16-bit format (``NONE``, or ``ALPHA`` 255 for an image without alpha)", "``memcpy`` per row"
   "Translation only, no color key", "Row loops per format pair (conversion, ARGB4444 sprite blending, same-format blending with opacity). Anything else (additive, etc.) goes through ``Color`` in units of 64 pixels"
   "Scaling (``dst`` given, or a ``SCALE`` transform matrix), or with a color key", "Integer DDA per axis. When enlarging, each source pixel writes its run of target pixels with ``fill()`` (copy, copy with color key, ARGB4444 sprite)"
   "Rotation / shear (``AFFINE``)", "Affine mapping. The inverse transform is computed once (in integers on cores without an FPU, via ``SHAPOGFX2D_FIXED_POINT``), each row is exactly cropped in 16.16 fixed point to the range that stays inside the image, and then each pixel steps ``u += du``, ``v += dv`` (no per-pixel range check)"

- With a ``SCALE`` transform matrix, the image corners are rounded to pixels by the same rule as areas and drawn as scaling into that rectangle.
  It covers the same pixels as ``fillRect()`` under the same transform.
- With affine mapping, images wider or taller than 16384 pixels and transforms that shrink by more than 1/4096 draw nothing
  (a limit to keep the fixed-point values in 32 bits).
- A polygon narrows the row range further. Each edge is a half-plane in source coordinates and on one row it is a linear bound on the column,
  so at call time each edge's (bound column on the first row, change per row) is computed, and each row costs one multiply-add and
  two roundings per edge (float; the rectangle cropping guarantees nothing goes outside the image).
- On RP2040 / RP2350, ``SHAPOGFX2D_RP2_INTERP`` (enabled by default) makes affine mapping of 16-bit images with a power-of-two stride
  (ARGB4444 / RGB565 sprites of width 16 / 32 / 64, etc.) look up pixels with the SIO interpolator ``interp0``.
  ``interp0`` is saved and restored during the call, so do not use ``interp0`` from interrupt handlers in the meantime.

.. code-block:: cpp

   // Draw a sprite rotated by angle around (x, y) and scaled 1.5x
   g.pushState();
   g.setTransform(g2::affine2f::placement(x, y, angle, 1.5f, 1.5f,
                                          sprite.width * 0.5f, sprite.height * 0.5f));
   g.drawImage(sprite, 0, 0);
   g.popState();

   // Draw with magenta keyed out
   g.setColorKey(g2::Colors::MAGENTA);
   g.drawImage(sheet, 10, 10, g2::Rect{32, 0, 16, 16});
   g.clearColorKey();

   // Draw only inside an octagon that cuts the corners of a 16x16 sprite
   static const int16_t octagon[] = {4, 0, 12, 0, 16, 4, 16, 12, 12, 16, 4, 16, 0, 12, 0, 4};
   g.drawImage(sprite, x, y, g2::Rect{0, 0, 16, 16}, octagon, 8);

Bitmaps
--------------------------------------------------------------------------------

.. code-block:: cpp

   void drawBitmap(const Texture &bitmap, int dx, int dy, Color fg,
                   Color bg = Colors::TRANSPARENT);
   void drawBitmap(const Texture &bitmap, int dx, int dy, const Rect &src, Color fg,
                   Color bg = Colors::TRANSPARENT);

Draws a GRAY1 image as a two-color mask. 1 bits are filled with ``fg`` and 0 bits with ``bg``.
If ``bg`` is ``TRANSPARENT``, 0 bits are left untouched. The transform matrix and blending apply.

Silhouettes
--------------------------------------------------------------------------------

.. code-block:: cpp

   void drawSilhouette(const Texture &img, int dx, int dy, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, const Rect &src, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, const Rect &src,
                       const int16_t *polygon, int count, Color c);          // only inside a convex polygon
   void drawSilhouette(const Texture &img, const Rect &dst, const Rect &src, Color c);  // scaled
   void drawSilhouette(const Texture &img, const Rect &dst, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, int dw, int dh,
                       int sx, int sy, int sw, int sh, Color c);

Fills the shape of the image with color ``c``. Each target pixel gets ``c`` with its alpha multiplied by the opacity of the image pixel under it.
The opacity is the alpha (16 levels) for ARGB4444, 0 for pixels matching the color key, and pixels of other formats
are opaque. Where the image is transparent, nothing is written regardless of the blend mode.
Intended for uses such as flashing a damaged character white or casting a shadow.

The overloads are the same as ``drawImage()`` (including the polygon version), and the transform matrix, blend mode, opacity, color key,
clip and anti-aliasing all apply just as in ``drawImage()``. The code paths are shared too:
the color is converted into blend form only once per opacity level, and each pixel just looks up its level, so
it is about as fast as ``drawImage()`` of an ARGB4444 sprite (one shift and one branch per transparent pixel).

.. code-block:: cpp

   // Flash a hit sprite white (adjust the flash with the white's alpha)
   g.drawImage(sprite, x, y);
   if (hitTimer > 0) g.drawSilhouette(sprite, x, y, g2::makeColor(255, 255, 255, 180));

   // Semi-transparent shadow cast to the lower right
   g.drawSilhouette(sprite, x + 2, y + 2, g2::makeColor(0, 0, 0, 96));
   g.drawImage(sprite, x, y);

Text
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void setFont(Font font)`` / ``Font font() const``", "Sets the font (either ``&gfxFont`` or ``&lvFont`` can be passed; computes the ascent and line box height). Passing an unusable LVGL font results in no font"
   "``static size_t glyphScratchBytes(Font font)``", "Scratch memory needed to expand the largest glyph of an LVGL font (0 for GFXfont). A guide for the argument of ``arenaBytes()``"
   "``static size_t glyphScratchBytes(Font font, int outlineWidth, int shadowX = 0, int shadowY = 0)``", "The same for text with an outline and a shadow drawn under a scale or rotation (the effect of a glyph is expanded into the arena, for GFXfonts too)"
   "``void setTextColor(Color fg, Color bg = Colors::TRANSPARENT)``", "Foreground and background colors. If the background is not ``TRANSPARENT``, glyph boxes are filled with it"
   "``void setTextOutline(Color c, int width = 1, OutlineShape shape = OutlineShape::ROUND)``", "An outline around the glyphs, ``width`` pixels of the glyph (1 to 3) of the shape ``CROSS``, ``SQUARE`` or ``ROUND``. ``TRANSPARENT`` turns it off"
   "``void setTextShadow(Color c, int dx = 1, int dy = 1)``", "A shadow of the glyphs and their outline, offset by (dx, dy) pixels of the glyph (-4 to 4). ``TRANSPARENT`` turns it off"
   "``void clearTextEffects()``", "Turns off the outline and the shadow"
   "``void setCursor(int x, int y)`` / ``vec2i cursor() const``", "Cursor (top left of the line box of the next glyph)"
   "``void setTextAlign(TextAlign)`` / ``TextAlign textAlign() const``", "How ``drawString()`` places each line about its x: ``LEFT`` (default) starts there, ``CENTER`` is centered on it, ``RIGHT`` ends there. Part of the state"
   "``int drawChar(int x, int y, int code, int next = 0)``", "Draws one character (code point) with its line box top left at (x, y) and returns the advance. ``next`` is the following character (0: none), used to apply LVGL font kerning to the advance"
   "``void drawString(const char *)``", "Draws from the cursor position and advances the cursor. ``'\\n'`` starts a new line. Strings are UTF-8 (``SHAPOGFX2D_UNICODE``, default)"
   "``void drawString(int x, int y, const char *)``", "Calls ``setCursor()`` and then draws"
   "``TextMetrics charMetrics(int code, int next = 0) const``", "Metrics of one character (width 0 for characters missing from the font). Computed with integers only. ``next`` is as in ``drawChar()``"
   "``TextMetrics textMetrics(const char *) const``", "Metrics of a string (the widest line). Computed with integers only"
   "``TextMetricsF deviceCharMetrics(int code, int next = 0) const`` / ``TextMetricsF deviceTextMetrics(const char *) const``", "The same metrics measured in target pixels and returned as float (uses float arithmetic)"
   "``const TextState &textState() const``", "Gets the text settings"

.. code-block:: cpp

   struct TextMetrics {     // integers (exact, since font metrics are whole pixels)
     int width;             // advance (the widest line if multi-line)
     int height;            // line box height + line advances of the 2nd and later lines
     int ascent;            // from the top of the line box to the baseline
     int lineAdvance;       // line advance (the font's yAdvance)
     int inkX, inkY;        // top left of the box of the glyphs themselves, from the position drawn at
     int inkWidth, inkHeight;  // its size (all four 0 when nothing is visible)
   };

   struct TextMetricsF {    // the same in target pixels (measured along the text axes, so unchanged by rotation)
     float width;           // multiplied by the length of the transform matrix's x axis
     float height, ascent, lineAdvance;  // multiplied by the length of the transform matrix's y axis
     float inkX, inkY, inkWidth, inkHeight;  // the ink box, scaled the same way
   };

``width`` and ``height`` describe the line box, which is what the cursor moves by and is usually taller than the glyphs
(room for accents and descenders). The ink box is the bounding box of the glyph bitmaps of this very text, relative to
the ``x``, ``y`` it is drawn at and with the alignment applied, without the outline and the shadow. Use it to center text
on what is visible or to draw a box that fits it:

.. code-block:: cpp

   g.setTextAlign(g2::TextAlign::CENTER);
   const g2::TextMetrics m = g.textMetrics("12:34");
   const int y = box.y + (box.height - m.inkHeight) / 2 - m.inkY;   // the digits in the middle of the box
   g.drawString(box.x + box.width / 2, y, "12:34");

Metrics are in the units of the coordinates passed to drawing functions (before the transform matrix), so they can be used directly to lay out text under a transform matrix.
``charMetrics()`` / ``textMetrics()`` use no floating point, so they stay cheap on cores without an FPU (Cortex-M0+, ESP8266, etc.).
Use ``deviceCharMetrics()`` / ``deviceTextMetrics()`` only when you need the size on the target surface
(they involve float arithmetic such as square roots to find the lengths of the transform matrix's axes).

The cursor is **the top left of the line box**. For a GFXfont, ``setFont()`` finds the maximum height above the baseline (ascent) and
the box height over all glyphs (for LVGL fonts, directly from ``line_height`` and ``base_line``), and glyphs are placed relative to the baseline.
With this convention, passing the same ``y`` after switching fonts aligns the tops. Scaling and rotation are done with the transform matrix (there is no integer scale setting).

Strings are interpreted as UTF-8 (built with ``SHAPOGFX2D_UNICODE=0``, one byte is one character). Bytes invalid as UTF-8 are
treated as Latin-1 characters, so ASCII and Latin-1 strings work as is. With LVGL fonts, kerning between glyphs is included in
the advance (automatically in ``textMetrics()`` and ``drawString()``, via ``next`` in ``charMetrics()`` / ``drawChar()``).
For font types and usage, see :doc:`fonts`.

Outline and shadow
--------------------------------------------------------------------------------

``setTextOutline()`` draws an outline around the glyphs and ``setTextShadow()`` a shadow of the glyphs with their outline, both in a color of their own
(``TRANSPARENT``, the default, turns them off; ``clearTextEffects()`` turns both off). They replace drawing the text several times at offsets,
which costs as many glyph passes as offsets and blends a translucent rim several times where the offsets overlap.

- The width (1 to 3) and the shadow offset (-4 to 4) are in pixels of the glyph, so the effects scale and turn with the text under a transform.
- The shape of the outline: ``CROSS`` (``|dx| + |dy| <= width``), ``SQUARE`` (``|dx|`` and ``|dy| <= width``) or ``ROUND`` (``dx * dx + dy * dy <= width * width``, the default; the same as ``CROSS`` at width 1).
- ``drawString()`` draws the whole string one layer at a time: the shadows, then the outlines, then the glyphs. An outline therefore never covers the next glyph.
- The outline does not touch the glyph's opaque pixels, and an antialiased glyph's edge is blended over it. The shadow is not drawn under the glyph or the opaque outline.
- Untransformed text needs no memory. Under a scale or rotation each glyph's effect is expanded into the arena; size it with
  ``glyphScratchBytes(font, width, dx, dy)``. Without the room, the glyph is drawn at every offset instead.
- A string that lies wholly outside the clip rows (with the effects' margins) only moves the cursor, so a label drawn into every strip of a frame costs little in the other strips.

.. code-block:: cpp

   g.setTextColor(g2::Colors::WHITE);
   g.setTextOutline(g2::makeColor(20, 30, 40, 150), 1, g2::OutlineShape::CROSS);  // translucent dark rim
   g.setTextShadow(g2::makeColor(0, 0, 0, 96), 2, 2);
   g.drawString(8, 8, "34.5 fps");
   g.clearTextEffects();

.. code-block:: cpp

   // Right-aligned: each line of the string ends at the x given
   g.setFont(&g2::ShapoSansP_s12c09a01w02);
   g.setTextAlign(g2::TextAlign::RIGHT);
   g.drawString(box.right() - 8, box.y + 4, "12.3 s\n4 fps");
   g.setTextAlign(g2::TextAlign::LEFT);

   // Draw at 2x from (x, y)
   g.pushState();
   g.translate(x, y);
   g.scale(2);
   g.drawString(0, 0, "x2");
   g.popState();

Vector graphics
================================================================================

For ``fillPath()`` / ``strokePath()`` / ``drawPath()`` / ``strokePolyline()``, which fill paths (lines and Bézier curves) with brushes (solid colors and gradients)
and stroke them with a given width, ``drawPicture()``, which draws pictures converted from SVG,
and the brush, stroke and anti-aliasing state (``setFillBrush()``, ``setStrokeStyle()``,
``setAntialias()``, etc.), see :doc:`vg`. With ``setAntialias(true)``, area fills
(``fillRect()``, ``fillEllipse()``, ``fillRoundRect()``, ``fillPolygon()`` and the circles and triangles based on them)
and lines and outlines (the ``drawLine()`` family, ``drawEllipse()`` / ``drawArc()`` / ``drawRoundRect()``, the frame of ``drawRect()``,
``fillSector()``, ``fillRing()`` / ``fillRingSector()``) are also anti-aliased by the same rasterizer; transformed text and bitmaps
get smooth edges from 2×2 sampling, and transformed images are drawn with bilinear interpolation and outline coverage.

GraphicsState2D / TextState
================================================================================

.. code-block:: cpp

   enum class FontKind : uint8_t { NONE, GFX, LVGL };
   struct Font {                 // font.hpp: implicitly constructed from const GFXfont * / const lv_font_t * / nullptr
     const void *data;
     FontKind kind;
     const GFXfont *gfx() const;    // the GFXfont if it is one, otherwise nullptr
     const lv_font_t *lvgl() const; // the LVGL font if it is one, otherwise nullptr
     explicit operator bool() const;
   };

   struct TextState {
     Font font;
     Color color, background;
     int cursorX, cursorY, lineStartX;
     int16_t ascent, lineHeight;
   };

   struct GraphicsState2D {
     affine2f transform;
     TextState text;
     Color colorKey;
     vg::Brush fillBrush, strokeBrush;              // brushes for vector drawing
     vg::StrokeStyle strokeStyle;                   // stroke for vector drawing
     ucoord_t clipX, clipY, clipWidth, clipHeight;   // 8 / 16 bits depending on SHAPOGFX_COORD_BITS
     BlendMode blendMode;
     uint8_t opacity;
     bool colorKeyEnabled;
     bool antialias;                                // anti-aliasing of vector drawing and area fills (default false)
   };

``pushState()`` pushes this whole struct onto the arena (112 bytes per level on 32-bit targets, about 1.8 KB for the default 16 levels).
A clip rectangle passed to ``setState()`` is intersected with the target surface, and the matrix kind is determined again.

Implementation notes
================================================================================

- Drawing functions branch on the format once per call (or per row), and the pixel loops are specialized
  per format with templates.
- The blending branches for shapes are concentrated in one place, the function that fills one row's span (opaque fill is the first branch).
  The color and blending are converted to the target's native value and weight only once per call.
- Ellipses and rounded rectangles are represented by per-row horizontal ranges, and outlines are drawn as "the parts not covered by both adjacent rows + endpoints".
  Axis-aligned ellipses use an integer square root (once per row); rotated ellipses solve a quadratic in float (one square root per row).
- Rotated rounded rectangles are filled as convex polygons with the corners approximated by chords, and the outline is drawn from that polygon's per-row ranges.
- Arcs and sectors represent each side of the angle range as a half-plane with its direction vector rounded once to integers, and clip each row of the ellipse with two integer divisions.
- Text and bitmaps are drawn as 1-bit masks with the same scaling and affine walking as images, and runs of equal bits become spans.
  Opaque text without a transform matrix is written directly pixel by pixel.
