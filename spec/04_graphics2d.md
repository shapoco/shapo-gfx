# Graphics2D

## API (`graphics2d.hpp`)

A drawing context bound to a `Surface` (a copy of the struct; the pixel buffer must
outlive the calls). Coordinates go through the transform of the state, then all
drawing is clipped to the clip rectangle (in target pixels). Colors are `Color`; how
they are put is set by the blend mode and opacity of the state (by default alpha 0
draws nothing, 255 overwrites, anything else blends).

```c++
using coord_t = int16_t;   // int8_t with SHAPOGFX_COORD_BITS <= 7
using ucoord_t = uint16_t; // uint8_t with SHAPOGFX_COORD_BITS <= 8
struct Config {};                     // settings of init() (none yet)
enum class TransformKind : uint8_t { IDENTITY, TRANSLATE, SCALE, AFFINE };
enum class BitOp : uint8_t { NOT, OR, AND, XOR };       // bitOpPhysRect()
struct TextMetrics { int width, height, ascent, lineAdvance;      // integer only
                     int inkX, inkY, inkWidth, inkHeight; };       // box of the glyph bitmaps
struct TextMetricsF { float width, height, ascent, lineAdvance;   // on the target
                      float inkX, inkY, inkWidth, inkHeight; };
enum class TextAlign : uint8_t { LEFT, CENTER, RIGHT };           // setTextAlign()
enum class FontKind : uint8_t { NONE, GFX, LVGL };
struct Font {                         // font.hpp: a GFXfont or an LVGL font, from a pointer to either
  const void *data; FontKind kind;    // Font(const GFXfont *), Font(const lv_font_t *), Font(nullptr)
  const GFXfont *gfx() const; const lv_font_t *lvgl() const; explicit operator bool() const;
};
enum class OutlineShape : uint8_t { CROSS, SQUARE, ROUND };  // |dx|+|dy| <= w, max(|dx|,|dy|) <= w, dx²+dy² <= w²
struct TextState {
  Font font; Color color, background;
  Color outline, shadow;              // the effects, off while TRANSPARENT (the default)
  uint8_t outlineWidth; OutlineShape outlineShape; int8_t shadowX, shadowY;  // 1, ROUND, 1, 1
  int cursorX, cursorY, lineStartX; int16_t ascent, lineHeight;
};
struct GraphicsState2D {              // what pushState() saves (112 bytes on a 32-bit target)
  affine2f transform; TextState text; Color colorKey;
  vg::Brush fillBrush, strokeBrush; vg::StrokeStyle strokeStyle;   // of the vector calls
  ucoord_t clipX, clipY, clipWidth, clipHeight;   // SHAPOGFX_COORD_BITS: 8 or 16 bits
  BlendMode blendMode; uint8_t opacity; bool colorKeyEnabled;
  bool antialias;                     // of the vector calls and the area fills (false)
};

class Graphics2D {
 public:
  Graphics2D();  explicit Graphics2D(const Surface &target);

  // memory
  bool init(const Config &, void *arena, size_t arenaSize); bool init(void *arena, size_t arenaSize);
  void deinit(); bool isInitialized() const;
  static size_t arenaBytes(size_t scratchBytes = 2048);

  // target
  void setTarget(const Surface &); const Surface &target() const; bool hasTarget() const;
  PixelFormat format() const; Rect bounds() const;

  // state
  bool pushState(); void popState(); int stateDepth() const;
  const GraphicsState2D &state() const; void setState(const GraphicsState2D &);
  void setClipRect(const Rect &); void setClipRect(int x, int y, int w, int h);
  void resetClipRect(); Rect clipRect() const;
  void setTransform(const affine2f &); void resetTransform(); const affine2f &transform() const;
  TransformKind transformKind() const; void applyTransform(const affine2f &);   // transform * m
  void translate(float x, float y); void scale(float sx, float sy); void scale(float s);
  void rotate(float angle); void rotate(float angle, float cx, float cy);
  vec2f toTarget(const vec2f &) const;                 // transform.apply(p)
  bool fromTarget(const vec2f &, vec2f &out) const;    // false: not invertible
  void setBlend(BlendMode, int opacity = 255); void setBlendMode(BlendMode); void setOpacity(int);
  BlendMode blendMode() const; int opacity() const;
  void setColorKey(Color); void clearColorKey(); bool hasColorKey() const; Color colorKey() const;

  // pixels and rectangles (RectF: float, continuous); every overload taking a Rect
  // here and below also has an (int x, int y, int w, int h, ...) form
  void clear(Color);                          // overwrites the clip rectangle
  void setPixel(int x, int y, Color, bool transformed = true);
  Color getPixel(int x, int y, bool transformed = true) const;
  // raw pixel operations in target pixels, clipped (no transform or blend)
  void bitOpPhysRect(const Rect &, BitOp, uint32_t operand = 0); void bitOpPhysRect(int x, int y, int w, int h, BitOp, uint32_t operand = 0);
  void darkenPhysRect(const Rect &); void darkenPhysRect(int x, int y, int w, int h);
  void lightenPhysRect(const Rect &); void lightenPhysRect(int x, int y, int w, int h);
  // (free functions) a pixel of a texture: TRANSPARENT outside it, in a format
  // left out of the build, or (with `key`) where it is the color key as
  // drawImage() compares it
  Color texturePixel(const Texture &, int x, int y);
  Color texturePixel(const Texture &, int x, int y, Color key);
  void fillRect(const Rect &, Color); void fillRect(int x, int y, int w, int h, Color); void fillRect(const RectF &, Color);
  void drawRect(const Rect &, Color, int thickness = 1); void drawRect(const RectF &, Color, float thickness = 1);
  void fillRoundRect(const Rect &, int radius, Color); void fillRoundRect(const RectF &, float radius, Color);
  void drawRoundRect(const Rect &, int radius, Color); void drawRoundRect(const RectF &, float radius, Color);
  void drawHLine(int x, int y, int w, Color); void drawVLine(int x, int y, int h, Color);

  // ellipses (inscribed in the rectangle)
  void fillEllipse(const Rect &, Color); void fillEllipse(const RectF &, Color);
  void drawEllipse(const Rect &, Color); void drawEllipse(const RectF &, Color);
  void fillCircle(int cx, int cy, int r, Color); void fillCircle(const vec2f &c, float r, Color);
  void drawCircle(int cx, int cy, int r, Color); void drawCircle(const vec2f &c, float r, Color);

  // arcs and sectors of the same ellipses (angles in radians, see below)
  void drawArc(const Rect &, float start, float end, Color);    void drawArc(const RectF &, ...);
  void fillSector(const Rect &, float start, float end, Color); void fillSector(const RectF &, ...);
  void drawCircleArc(int cx, int cy, int r, float start, float end, Color);   // and vec2f, float
  void fillCircleSector(int cx, int cy, int r, float start, float end, Color);  // and vec2f, float

  // rings: the ellipse minus the ellipse inscribed in the rectangle inset by the thickness
  void fillRing(const Rect &, int thickness, Color);  void fillRing(const RectF &, float thickness, Color);
  void fillRingSector(const Rect &, int thickness, float start, float end, Color);  // and RectF, float
  void fillCircleRing(int cx, int cy, int r, int thickness, Color);                 // and vec2f, float
  void fillCircleRingSector(int cx, int cy, int r, int thickness, float start, float end, Color);  // and vec2f, float

  // lines and polygons (each also with vec2f)
  void drawLine(int x0, int y0, int x1, int y1, Color); void drawLine(const vec2i &, const vec2i &, Color);
  void drawLine(const vec2f &, const vec2f &, Color);
  void drawPolyline(const vec2i *, int n, Color); void drawPolygon(const vec2i *, int n, Color);
  void fillPolygon(const vec2i *, int n, Color);   // even-odd rule, <= 32 crossings per row
  void fillTriangle(...); void drawTriangle(...);

  // images (blend mode, opacity and color key of the state)
  void drawImage(const Texture &, int dx, int dy);
  void drawImage(const Texture &, int dx, int dy, const Rect &src);
  void drawImage(const Texture &, int dx, int dy, const Rect &src,
                 const int16_t *polygon, int count);                  // the part of src in a convex polygon
  static constexpr int IMAGE_POLYGON_MAX = 16;
  void drawImage(const Texture &, const Rect &dst, const Rect &src);  // scaled
  void drawImage(const Texture &, const Rect &dst);
  void drawImage(const Texture &, int dx, int dy, int dw, int dh, int sx, int sy, int sw, int sh);
  void drawBitmap(const Texture &gray1, int dx, int dy, Color fg, Color bg = TRANSPARENT);
  void drawBitmap(const Texture &gray1, int dx, int dy, const Rect &src, Color fg, Color bg = TRANSPARENT);
  // silhouettes: the shape of an image filled with a color (the overloads of drawImage())
  void drawSilhouette(const Texture &, int dx, int dy, Color);
  void drawSilhouette(const Texture &, int dx, int dy, const Rect &src, Color);
  void drawSilhouette(const Texture &, int dx, int dy, const Rect &src,
                      const int16_t *polygon, int count, Color);
  void drawSilhouette(const Texture &, const Rect &dst, const Rect &src, Color);
  void drawSilhouette(const Texture &, const Rect &dst, Color);
  void drawSilhouette(const Texture &, int dx, int dy, int dw, int dh, int sx, int sy, int sw, int sh, Color);

  // text (fonts.hpp, lvfonts.hpp)
  void setFont(Font); Font font() const; const TextState &textState() const;       // setFont(&gfxFont) or setFont(&lvFont)
  static size_t glyphScratchBytes(Font);       // scratch memory the largest glyph of an LVGL font expands to
  static size_t glyphScratchBytes(Font, int outlineWidth, int shadowX = 0, int shadowY = 0);  // with effects under a transform
  void setTextColor(Color fg, Color bg = TRANSPARENT);
  void setTextOutline(Color, int width = 1, OutlineShape = ROUND);  // width 1 .. 3 glyph pixels; TRANSPARENT: none
  void setTextShadow(Color, int dx = 1, int dy = 1);                // offset -4 .. 4 glyph pixels; TRANSPARENT: none
  void clearTextEffects();                                          // both TRANSPARENT
  void setCursor(int x, int y); vec2i cursor() const;
  void setTextAlign(TextAlign); TextAlign textAlign() const;        // lines of drawString() about their x
  int drawChar(int x, int y, int code, int next = 0);  // a code point; returns the x advance, kerned before `next`
  void drawString(const char *); void drawString(int x, int y, const char *);  // UTF-8
  TextMetrics charMetrics(int code, int next = 0) const; TextMetrics textMetrics(const char *) const;
  TextMetricsF deviceCharMetrics(int code, int next = 0) const; TextMetricsF deviceTextMetrics(const char *) const;

  // vector graphics (vg.hpp; brushes, stroke style and antialiasing of the state)
  void setAntialias(bool); bool antialias() const;
  void setFillBrush(const vg::Brush &); void setFillColor(Color); const vg::Brush &fillBrush() const;
  void setStrokeBrush(const vg::Brush &); void setStrokeColor(Color); const vg::Brush &strokeBrush() const;
  void setStrokeStyle(const vg::StrokeStyle &); void setStrokeWidth(float); const vg::StrokeStyle &strokeStyle() const;
  void fillPath(const vg::Path &); void strokePath(const vg::Path &); void drawPath(const vg::Path &);  // fill, then stroke
  void strokePolyline(const vec2f *, int n, bool closed = false);
  void drawPicture(const vg::Picture &, Color currentColor = BLACK, float currentStrokeWidth = 1);
};
```

## Semantics

- **Memory**: `init()` takes an arena for the state stack (`SHAPOGFX2D_STACK_DEPTH`
  levels of `GraphicsState2D`, 16 by default: 1.8 KB on a 32-bit target) and uses the rest as scratch memory,
  taken and released within a drawing call: polygons with more than 12 edges keep
  their edges there (24 bytes each), and a rounded rectangle under rotation its corner
  vertices when a corner takes more than 4 chords; the vector calls keep the edges of
  a path there (16 bytes each, plus 2 of bookkeeping) and the coverage of a row (2
  bytes per pixel of the path's width); a glyph of an LVGL font is expanded there
  as 8-bit coverage when it is compressed or drawn under a transform
  (`(box_w + 2) * (box_h + 2)` bytes, `glyphScratchBytes()` for the largest), and the
  outline or shadow of a glyph drawn under a transform (see "Text effects"). Without
  an arena (or with too little) everything else still draws: `pushState()` returns
  false, polygons evaluate every edge from its vertices on every row (slower, same
  pixels), turned corners use 4 chords, and a path is drawn in parts from a buffer
  of 24 edges on the stack, with antialiasing only up to 128 pixels wide (see
  "Vector graphics"); such a glyph is skipped (its advance still applies).
- **State**: `pushState()` copies the whole state; `popState()` restores it except for
  the text cursor (`cursorX`, `cursorY`, `lineStartX`), and clips the clip rectangle to
  the current target. `setState()` does the same checks and classifies the transform.
- **Transform**: an affine map from the coordinates of the drawing calls to target
  pixels (no perspective). The member functions multiply on the right like a canvas
  context. The transform is classified whenever it changes: `IDENTITY`, `TRANSLATE`
  (translation only), `SCALE` (no rotation or shear; `b` and `c` below 1e-6, so a
  turn by a multiple of pi counts) or `AFFINE`. Under `IDENTITY` and `TRANSLATE` the
  drawing calls run the code they run without a transform, with the translation
  snapped to whole pixels and added to integer coordinates; only float coordinates
  keep its fraction. The clip rectangle is not transformed.
- **Coordinates**: continuous, pixel `(x, y)` covering `[x, x + 1) x [y, y + 1)`.
  *Areas* (rectangles, ellipses, images, glyph boxes) cover the pixels whose
  centers they contain after the transform; an edge through a center gives it to the
  pixel right of or below it (a coordinate `v` snaps to the pixel `ceil(v - 0.5)`).
  *Points* (line end points, polygon vertices, `setPixel()`, circle centers) name a pixel; its center
  goes through the transform and lands in a pixel. *Lines and outlines* stay one
  pixel wide (`drawLine()`, `drawHLine()` / `drawVLine()`, ellipse, arc and rounded
  rectangle outlines); the `thickness` of `drawRect()` is an area and scales. So under
  a scale an integer rectangle becomes the rectangle between its snapped corners, and
  a quarter turn maps integer shapes pixel for pixel.
- **Blend**: shapes and text put their color's alpha x opacity: `ALPHA` blends,
  `ADD` adds the color weighted by it with saturation, `NONE` overwrites with the
  color (its alpha goes into an ARGB4444 target). Images use their pixels' alpha
  (ARGB4444 only) x opacity the same way (the blend helpers take their weight with
  any number of fraction bits, `blendNative<F, ALPHA_BITS>`; the ARGB4444 sprite paths
  turn the 4-bit alpha field into a 10-bit weight by one multiply with a factor
  computed once per call from the opacity, `ImageBlit::alphaMul`, which the
  helpers round to the 6 bits their packed arithmetic allows: the R and B fields
  are interpolated in one multiply, and only a weight of up to 6 bits keeps a
  product of B below R),
  and `NONE` copies (ARGB4444 alpha into an
  ARGB4444 target). `ALPHA` into an ARGB4444 target interpolates the color channels
  as over an opaque pixel and makes the target alpha the union, `a_d + (1 - a_d) *
  a` (`blendAlphaArgb4444()`): the color is not weighted by the target's alpha, so a
  translucent shape drawn into a surface cleared to `TRANSPARENT` (black) comes out
  darkened when the surface is drawn over something else. A cached overlay is
  therefore cleared to the color of its translucent layer with alpha 0 first
  ("Caching a translucent overlay" in the user guide's Surface page). Every shape reaches the pixels through one span function that
  switches on the blend (the opaque fill first); a color and blend become a native
  value, a weight and an operation once per call. `clear()` overwrites whatever the
  blend and transform.
- **Color key**: `drawImage()` skips the image pixels equal to the key converted to
  the image's format (alpha included for ARGB4444).
- **Raw pixel operations**: `bitOpPhysRect()`, `darkenPhysRect()` and
  `lightenPhysRect()` work on a rectangle in target pixels clipped to the clip
  rectangle, without the transform, blend mode or opacity. `bitOpPhysRect()` puts
  `pixel op operand` (`NOT` ignores the operand); the operand is a native pixel
  value, its low `bitsPerPixel()` bits, not converted from a `Color`
  (RGB565_SWAPPED: the unswapped value). `darkenPhysRect()` halves each color
  channel (`v >> 1`), `lightenPhysRect()` halves its distance to the maximum
  (`(v >> 1) | MSB`); ARGB4444 keeps its alpha. GRAY1, whose bit cannot be halved, clears
  (darken) or sets (lighten) the pixels with `x + y` odd, a checkerboard. A row is
  processed as the bytes it occupies in memory: the ragged ends (sub-byte for GRAY1
  and RGB444, up to the first 4-byte boundary) separately, the rest 32 bits at a
  time with the operation chosen once per call. `bitOpPhysRect()` repeats the
  operand's byte pattern (1, 2 or 3 bytes long) over the words and narrows the
  operand to the bits of a partial byte; darken and lighten are one shift-and-mask
  expression per word, the same for a word, a pixel or a byte (RGB565_SWAPPED
  rotates each 16-bit pixel right by one).
- **Rectangles** are half-open (`[x, x + w)`); negative sizes are normalized.
  `drawRect` draws inside the rectangle. Under `SCALE` a rectangle is the rectangle
  between its snapped corners, under `AFFINE` a polygon (a frame is its outer and
  inner outlines joined by an edge walked there and back, which the even-odd rule
  cancels).
- **Antialiasing** (`setAntialias()`, off by default): with it on, the area fills
  go through the vector rasterizer of `vg.cpp` as the path of the same shape
  (`fillRect()` of a `RectF`, or of a `Rect` under `SCALE` / `AFFINE`, since whole
  pixels under a translation have nothing to antialias; `fillEllipse()` and the
  circles as the four-cubic ellipse of the rectangle; `fillRoundRect()`;
  `fillPolygon()` and the triangles with the vertices as pixel centers, up to 64
  vertices (more are filled without antialiasing), with the even-odd rule) and are antialiased exactly as `fillPath()`
  (see [Vector graphics](06_vector_graphics.md)); not with the `NONE` blend mode, and not with
  `SHAPOGFX2D_ANTIALIAS=0`. Lines and outlines become thin antialiased lines
  on the target: the points are taken through the transform first (so they stay
  a pixel wide whatever the scale) and each segment is drawn the way of Wu,
  along its major axis every column (row) painting the two pixels the line
  passes between, weighted by where it passes, a few instructions per pixel and
  nothing per row; at a vertex the next segment paints a pixel of its first
  column only by what its weight exceeds the one the last segment left there
  (and the last segment of a polygon likewise against the first), so that a
  vertex is neither painted twice (a translucent polyline would show its
  joints) nor left dim where the two segments split its coverage. `drawLine()`,
  `drawPolyline()` and `drawPolygon()` run between the pixel centers (an
  axis-aligned line covers the same pixels as the plain one); `drawEllipse()`,
  `drawCircle()`, `drawArc()` and `drawRoundRect()` draw the shape inset by half
  a pixel (half a pixel of the target along each axis of the transform),
  flattened like a path, so that the outline stays within the fill; `fillSector()` is
  the path of the pie (the arc as cubics of at most a quarter turn each,
  `vg::PathBuilder::arc()`), `fillRing()` the even-odd path of the outer and the
  inner ellipse, `fillRingSector()` one loop (the outer arc, the cut to the inner
  ellipse along the same ray, the inner arc backwards, the cut back) and
  `drawRect()` the even-odd path of its outer and inner rectangles (an integer frame
  under a translation stays plain).
  `drawHLine()` / `drawVLine()` under a translation are whole pixels and stay
  plain. Text and bitmaps under a transform (`SCALE` or `AFFINE`) sample the
  mask at four points per target pixel (a 2 x 2 grid half a pixel apart, through
  the inverse transform) and blend the foreground with a quarter of its alpha
  per set bit and the background with a quarter per clear one (5 levels; at a
  whole scale the samples fall into one texel and nothing is gray); the glyphs of
  an LVGL font with more than 1 bit per pixel sample their coverage bilinearly
  (nearest neighbor without antialiasing); untransformed text is pixel-exact
  already and unchanged. Images under a
  transform (`SCALE` / `AFFINE`, the `dst` rectangle included) or clipped to a
  polygon are drawn pixel by pixel (`G2Impl::drawImageAA()`, `ImageAA` in
  `images.cpp`): every pixel whose center lies inside the outline (the rectangle
  or the polygon) or within 0.71 pixel outside it samples the four texels around
  the source point under its center bilinearly, premultiplied (a transparent
  ARGB4444 texel or a keyed one has weight 0 and lends no color), the four
  clamped to `src`; the four are fetched again only when the point leaves their
  cell (a magnified image keeps them over several pixels) and mixed without the
  premultiplication when all are opaque, the alpha undone through a reciprocal
  table; the source point, the edge distances and their steps are 16.16 integers
  and the span bounds of the rows 24.8, so that no floating point runs per pixel
  or per row (a few conversions per chunk of 32 pixels). The pixels along the outline take its coverage as a factor of their
  alpha, approximated from the outline's edges (per edge the overlap of the pixel
  with its inner side, the signed distance of the center plus a half clamped to
  0..1, multiplied over the edges: exact along an edge, a product at the corners;
  stepped along the row, no rasterizer or buffer); the pixels 0.71 or more inside
  every edge skip it. The color key and the opacity apply as before. A plain copy
  (no transform, or a translation) has nothing to smooth and stays the plain
  copy. The bilinear sampling costs about 10 ns per pixel on the host, 5 to 7
  times the plain blit: with antialiasing on, a frame of demorig costs 7 times
  the plain one at zoom 1 and zoom 8 alike, nearly all of it the character's
  parts.
- **Ellipses and rounded rectangles** are described by the horizontal extent of each
  row. An axis-aligned one (also under `SCALE`, after snapping its rectangle) is
  computed in 32-bit integers with one integer square root per row (the radicand
  scaled into [2^30, 2^32) and the root refined by its remainder, which gives the
  exactly rounded extent; no floating point, except that with `SHAPOGFX2D_FPU_SQRT`
  the root is seeded by the FPU and corrected to the same integer). The half-width
  is rounded to half pixels and the row holds the pixels within it of the center on
  either side, the ends included (the left end rounded up, the right one down), so
  every row is centered on the ellipse -- on its center pixel for an odd width, between
  two pixels for an even one -- and the two sides of a ring are equally thick (through
  v1.14.0 both ends were rounded down, which shifted the rows of odd width half a pixel
  to the left); the corners of a
  scaled rounded rectangle are elliptical. The integer `fillRoundRect()` /
  `drawRoundRect()` without a scaling transform stay in integers throughout (the
  radius is clamped to half the shorter side in integers). Under `AFFINE` an
  ellipse is a general one: the rectangle's conjugate semi-axes through the
  transform, each shortened by half a pixel (which
  puts the ends of an unturned one on the pixel centers there, like the integer
  extent), solved per row in float with one square root, and its row ends rounded to
  half pixels and then inwards like the integer extent, so a quarter turn gives the
  same pixels. A turned rounded rectangle is a convex polygon with the corners made of
  chords within a quarter pixel of the arc (at most 16 per corner). An outline row
  runs, on each side, from that row's own end inwards to just short of the nearer of
  the two neighboring rows' ends on that side, which yields a closed one-pixel outline
  consistent with the fill. Reaching to the *nearer* neighbor is what closes it where
  the edge is nearly flat -- the top and bottom of a circle, where consecutive rows'
  ends are many columns apart and the end pixels alone would leave a dotted line.
  Where the edge is steep the neighbors are one column away and the row is its end
  pixels. The outline of a turned rounded rectangle comes from the rows of its polygon
  the same way.
- **Arcs and sectors** are the pixels of `drawEllipse()` / `fillEllipse()` whose
  direction from the center lies within the angle range, so they share the
  ellipses' extents. Angles are radians, clockwise on screen from the +x axis,
  and parametric: an angle `t` is the direction of `(rx cos t, ry sin t)`, so 45
  degrees points at the corner of the rectangle and equal angles cut equal areas
  (a pie chart on an ellipse stays in proportion). Under a transform the angles are
  those of the untransformed ellipse (the direction goes through the transform, and
  a mirroring transform reverses the sense). The range runs from `start` to `end`
  taken modulo 2 pi after it; `end - start >= 2 pi` is the whole ellipse,
  `end == start` nothing. Each edge is rounded once to an integer direction (length
  8192, less for ellipses over 8192 pixels) and becomes a half-plane
  `a px + b py > 0` in coordinates relative to the center in 1/16 pixels; per row it
  limits the extent to one column range, found with two integer divisions. A range
  up to pi is the intersection of the half-plane after `start` and the one before
  `end`, a larger one the complement of the range from `end` to `start`. Ties are
  broken as if every pixel were moved by `(e, e^2)` for an infinitesimal `e`, so no
  pixel lies on an edge: sectors that share an angle neither overlap nor leave a gap,
  and the center pixel belongs to exactly one of them. Arcs and sectors whose center
  or size exceeds 2^24 pixels draw nothing.
- **Rings** (`fillRing()`, `fillRingSector()`, the `Circle` forms) are the pixels of
  `fillEllipse()` of the rectangle that are not pixels of `fillEllipse()` of the
  rectangle inset by the thickness on every side (same center; the thickness is in
  the coordinates of the rectangle, so it scales with the transform): the ring and
  that inner ellipse make up the outer one exactly, whatever the transform, since
  the hole is computed the way `fillEllipse()` computes that ellipse (the row extents
  of the two ellipses, the hole's cut out of the outer one's; under a turn or shear
  two conics). A thickness of 0 or less, or one that leaves the inset rectangle
  empty, gives the whole ellipse. A ring sector is the ring within the angle range
  of `fillSector()` -- the same wedge from the same center cuts the two spans of a
  row -- so ring sectors sharing an angle tile the ring, and a ring sector is the
  sector minus the inner ellipse. Angles are parametric on the outer ellipse; on an
  ellipse the inner edge is cut along the same straight ray, not at the same
  parametric angle of the inner ellipse.
- **Lines** walk the major axis with a 16.16 fixed-point minor coordinate and are
  clipped along the major axis before stepping; runs of pixels on the same row are
  filled as spans, steep lines pixel by pixel through the format's cursor, stepping
  a row pointer (the target format is switched once per line, not per pixel or
  run). Both end points are drawn. The walk is
  32-bit only: it works relative to the center of the clip rectangle, within +-16383
  pixels of it, and a line reaching further is halved (split points rounded to whole
  pixels) until its parts either miss the clip rectangle or fit.
- **Polygons** are filled per scanline with the even-odd rule, a pixel being inside
  where its center is. The vertices of the polygon API (`fillPolygon()`,
  `fillTriangle()`, integer or float) are pixels like the end points of lines: each
  lands on the pixel its center goes to through the transform, exactly as in
  `drawLine()`, and the edges run through the centers of those pixels. The fill
  therefore stays within the outline `drawPolygon()` draws through the same vertices
  (a center exactly on an edge counts as inside on the left and top edges only, where
  the outline's rounding puts its pixel on or right of it), and a polygon along the
  edges of a rectangle `(x, y)`-`(x + w, y + h)` fills the pixels of
  `Rect{x, y, w, h}`. The polygons of areas (turned rectangles, frames and rounded
  rectangles) keep continuous vertices instead, so that they cover the pixels a turned
  image of the same rectangle covers. Vertices are kept in 1/16 pixels, taken relative
  to the center of the clip rectangle and clamped to +-16383 pixels of it (only a
  vertex that far off screen moves). An edge covers the rows whose centers lie in
  `[y0, y1)`; on its first visible row it finds its column with one division (64
  bits only when it starts above the clip rectangle) and then steps exactly, with an
  integer and a remainder, in 32 bits. Edges shared by two polygons therefore give
  both the same columns: they neither overlap nor leave a gap. Up to 32 crossings per
  row are kept.
- **drawImage** converts between formats and picks a path by what it has to do:
  translation only without a color key goes to the per-pair row loops (same format
  16-bit copies `memcpy`; the other copies and alpha blends of ARGB4444 and of a
  format onto itself convert through RGB565, which is lossless for every color depth,
  GRAY1 targets keeping the `Color` luminance threshold; additive blending and the
  other pairs go through `Color` in chunks of 64 pixels on the stack); a scale (a
  destination rectangle, or a `SCALE` transform with the image's corners snapped like
  a rectangle's, so that it covers the pixels `fillRect()` covers) or a color key goes
  to the scaled path; a rotation or shear to the transformed path. Parts of the source
  rectangle outside the image are not drawn and leave their place empty. The overload
  with a convex polygon (`count` vertices as x, y pairs in image pixels relative to
  the top-left corner of `src`, texel corners, either winding, 3 to
  `IMAGE_POLYGON_MAX`) draws only the pixels whose source point lies in `src` and in
  the polygon (edges included), through the path the transform picks without a
  polygon: translation only and a scale go to the scaled path (the plain row loops
  for an unscaled image without a color key), which narrows each row to the polygon
  the way the transformed path does (below), with the source point of the scaled
  mapping; a rotation or shear to the transformed path. Fewer than 3 vertices mean
  no polygon, more than the maximum or a degenerate polygon draw nothing. It is what
  `rig` draws sprites with: the pixels of a sprite's transparent margin cost the walk
  and the alpha test whether or not they show, and a polygon around the opaque ones
  takes that off.
- **Scaled drawImage** stretches the source rectangle over the destination
  rectangle with nearest-neighbor sampling at pixel centers: destination pixel
  `t` of `dw` shows source pixel `floor((2t + 1) sw / 2dw)`. A negative
  destination width or height mirrors the image (the rectangle is normalized
  and the source counted from the far end); a negative source size is
  normalized. Sizes up to 32767 are accepted (larger ones draw nothing), which
  keeps every product of the mapping within 32 bits; the mapping is exact, without
  floating point. Per axis the call finds the visible range and the walker state
  with a few divisions; rows then step a DDA (source row = integer step plus a
  remainder that carries, without a branch per pixel). Horizontally a reduction
  steps the same way per destination pixel, and so does a small enlargement; from
  the run length `q = floor(dw / sw)` where it pays, an enlargement walks the
  source pixels instead, each covering a run of `q` or `q + 1` destination pixels
  (Bresenham's run-slice), so that ARGB4444 sprites and silhouettes (from `q` = 2),
  keyed copies (from 3) and copies (from 4) write runs with `fill()` (or skip
  keyed runs) and convert every source pixel once. Below that the runs are one or
  two pixels long and cost more per pixel than the step (x86-64, a keyed RGB565
  part enlarged 1.5 times: 24 instructions per pixel with runs, 14 with the step). A plain copy into a 16-bit
  target `memcpy`s the previous row wherever consecutive rows show the same source
  row (with a polygon, the same span too). A polygon's row that starts at another
  column than the previous one seeks the walker there (one division, two for
  runs). The per-pixel ops are: a copy within a format, a keyed copy within a format,
  ARGB4444 sprites, a format onto itself with an opacity, and for everything else the
  `Color` conversion in chunks of 64 pixels (a keyed pixel becomes the Color 0, which
  a keyed copy skips and a blend draws with alpha 0).
- **Transformed drawImage** maps the source rectangle's coordinates (its top-left
  corner is the origin) through the transform and samples the pixel under each
  destination pixel center. The transform is inverted once; the source
  coordinates of the middle column of the bounding box then step down the rows
  in 32.32 accumulators, and from that column each row is clipped exactly in
  16.16 fixed point (the columns whose `u` and `v` lie in the part of the
  source rectangle inside the image), so the per-pixel walk (`u += du`,
  `v += dv`) needs no bounds check and never reads outside that part. A row is
  two 64-bit additions and that clip, with no float. (Only where the source
  coordinates of the bounding box leave 16.16 -- steps of thousands of texels
  per pixel -- a float estimate picks a reference column per row instead.)
  With `SHAPOGFX2D_FIXED_POINT` the setup is in integers as well, for a
  transform within 8.24 (scales below 128) and 16.16 (positions below 32768):
  the bounding box from the corner and the two edges of the rectangle, the
  inverse from the reciprocal of the determinant (one division of 64 by 32
  bits made of two 32-bit ones); other transforms take the float setup. A
  polygon narrows the row further:
  each edge is a half-plane in source coordinates, which along a row is a bound
  on the column that moves linearly with the row, so the setup turns the edges
  into (column at the first row, change per row) pairs -- lower bounds and upper
  bounds by the sign of the edge normal's component along the row, the edges
  perpendicular to it narrowing the row range once. Of each kind only the bounds
  that are the tightest on some row are kept (their envelope, ordered by slope),
  so the rows, taken from top to bottom, step through them: a row costs two
  multiply-adds per kind and two roundings, in float (the exact rectangle keeps
  the walk safe whatever this rounds to). With `SHAPOGFX2D_FIXED_POINT` the
  bounds are 44.20 fixed point instead, computed from the 32.32 coefficients
  with a reciprocal per edge, and a row adds the steps of the two bounds in
  force and of the two that follow them in the order (which take over where
  they overtake): four 64-bit additions. There the edges are only ordered by
  their steps, which for a convex polygon is the envelope already, and an edge
  that crosses more than 2^24 columns per row limits the rows like one across
  them. Images up to 16384 pixels and transforms that shrink by at most 4096
  are drawn (the limits keep the fixed point within 32 bits).
- **drawSilhouette** fills the shape of an image with a color, for a sprite that
  flashes when hit or its shadow: each target pixel gets the color with its alpha
  scaled by the opacity of the image pixel under it (the alpha nibble of ARGB4444, so
  one of 16 levels; 0 for a pixel of the color key; 15/15 for every pixel of the
  other formats), under the transform, blend mode and opacity exactly like
  `drawImage()`, which it shares its paths with: the same overloads (the polygon one
  included), the same plain, scaled and transformed walkers and the same clipping.
  The color is turned into a `Paint` per level once per call (the alpha
  `a * level / 15` rounded, through `makePaint()` like a `fillRect()` of that
  color), and a per-pixel op of the 16-bit sources reads the level from the stored
  pixel (a shift; equality with the key makes it 0) and applies that level's paint,
  skipping the levels that draw nothing (so a transparent pixel costs a shift and a
  branch, and an opaque run of a magnified image is a `fill()`). GRAY1 and RGB444
  sources go through `Color` in chunks like the other pairs of `drawImage()` and
  take the level from the alpha. Nothing is written where the image is transparent,
  whatever the blend mode (`NONE` writes the color, with the scaled alpha into an
  ARGB4444 target, where it is not). With antialiasing on under a scale or rotation
  the image path's bilinear sampling computes the alpha only and gives every pixel
  the color with that alpha (times the outline's coverage).
- **drawBitmap and text** draw a 1-bit mask (a GRAY1 image, or a glyph of a GFXfont
  or of a 1-bit LVGL font, addressed in bits) with the walkers of the images: runs
  of equal bits become spans in the mask's colors, so the blend and the transform
  apply. Without a transform, a mask with only a foreground (text) is written pixel
  by pixel per format. A transparent bitmap background leaves clear bits untouched.
  A glyph of an LVGL font with 2, 3, 4 or 8 bits per pixel is 8-bit coverage:
  each pixel takes the text color with its alpha scaled by the coverage, written
  through `writeColorsFmt()` like the antialiased edges (`ALPHA`, or `ADD` under
  that blend mode; a GRAY1 target is thresholded at half). Untransformed, a plain
  glyph is read from the bit stream a row at a time (no memory); a compressed glyph,
  and any glyph under a `SCALE` or `AFFINE` transform, is first expanded into the
  scratch memory of the arena inside a one-pixel transparent border and sampled
  from there (`G2Impl::drawLvGlyph()`, `drawAlpha8()`), or skipped without the room.
- **Text** uses Adafruit `GFXfont` data or LVGL font data (`Font`, below). For a
  GFXfont `setFont` computes the ascent (largest height above the baseline) and the
  line box height over all glyphs; an LVGL font gives them directly (`line_height`,
  `line_height - base_line`). The cursor is the top-left corner of the line box and
  glyphs are placed relative to the baseline `ascent` pixels below it (the `ofs_y`
  of an LVGL glyph is measured upwards from the baseline). `background` (if not
  transparent) fills the box `advance x lineHeight` of each glyph before drawing it.
  `'\n'` returns to the x of the last `setCursor()` and advances by `yAdvance`
  (`line_height`). Strings are UTF-8 (`SHAPOGFX2D_UNICODE`; a byte that is not
  valid UTF-8 counts as its Latin-1 character, so Latin-1 strings keep working with
  a GFXfont that covers them; the fonts bundled here cover ASCII and, DejaVu, the
  Latin-1 supplement). The advance of an LVGL glyph is its `adv_w` (1/16 pixel)
  plus the kerning before the next code point of the line (class or pair table,
  times `kern_scale`, unless the font's `kerning` flag turns it off), rounded to a
  pixel per glyph as LVGL does; a glyph missing from a font is looked up in its
  `fallback` chain (up to 8 fonts) and kerning applies between glyphs of one font
  only. Text is enlarged or turned by the transform. `charMetrics()` and
  `textMetrics()` give sizes in the coordinates of the drawing calls (so they lay
  out text under the same transform), as integers: font metrics are whole pixels,
  and no floating point is involved (which matters on cores without an FPU, such as
  the Cortex-M0+ or the ESP8266). `deviceCharMetrics()` and
  `deviceTextMetrics()` measure the same on the target, in float: `width` scaled by the
  length of the transform's x axis, `height`, `ascent` and `lineAdvance` by that of its
  y axis, so along the text's own axes and unchanged by a rotation (two square
  roots). `width` and `height` are the line box (advances and line heights), which is
  usually taller than the glyphs; `inkX`, `inkY`, `inkWidth` and `inkHeight` are the
  bounding box of the glyph bitmaps themselves, relative to the position the text is
  drawn at (the `x`, `y` of `drawString()` / `drawChar()`), with the alignment
  applied and without the outline or the shadow, and all 0 when nothing would be
  drawn (an empty string, spaces, glyphs the font lacks). The box of a glyph is that
  of its bitmap, which in an antialiased font may hold an empty row or column.
- **Alignment** (`setTextAlign()`, part of the state, `LEFT` by default) places each
  line of `drawString()` about its x: `LEFT` starts the line there, `RIGHT` ends it
  there and `CENTER` puts its middle there (the left half takes the odd pixel). The x
  of the first line is the cursor's (or the `x` given) and that of the later lines is
  where the string started, so a multi-line string is centered line by line about one
  axis; the width of a line is the sum of its advances, as `textMetrics()` reports it.
  The cursor is left at the end of the text as drawn. `drawChar()` is not affected,
  and `textMetrics()` applies the alignment to the ink box only.
- **Text effects** (`setTextOutline()`, `setTextShadow()`, `SHAPOGFX2D_TEXT_EFFECT`;
  `text_effect.cpp`) are computed in the pixels of the glyph (glyph space), so they
  scale and turn with the text under a transform. Let F be a glyph's coverage (0 ..
  255; a 1-bit glyph 0 or 255) and U the dilation of F by the outline's shape of
  radius `outlineWidth` (the maximum of F over the offsets (dx, dy) of the shape; U =
  F without an outline). The **outline** puts its color with alpha U (times the
  color's alpha) where F < 255 (so the edge pixels of an antialiased glyph are
  blended over it, the glyph's full pixels are not touched); the **shadow** puts its
  color with alpha U moved by (`shadowX`, `shadowY`) where U < 255, i.e. not under
  an opaque pixel of the glyph or its outline. With opaque colors and a 1-bit font both give the
  same pixels as the text drawn in their color at every offset of the shape (and of
  the shadow), which they replace; a translucent outline is blended once per pixel
  instead of once per offset. `drawString()` draws a string in layers, each over the
  whole string before the next: the glyph backgrounds, the shadows, the outlines, the
  glyphs, so that an outline never covers the neighboring glyph; `drawChar()` draws the
  layers of its one glyph. The blend mode and opacity apply to every layer.
  Untransformed (or translated) text computes the rows of the effect a row at a time
  within the clip rectangle, without memory: a 1-bit glyph (GFXfont, 1-bit LVGL font)
  up to 64 - 2 x (width + |shadowX|) pixels wide as 64-bit row masks, dilated with
  shifts and ORs and drawn as a 1-bit mask in chunks of 32 rows (computing its rim as
  8-bit coverage was slower than drawing the text at offsets on the RP2350, and one mask
  per row instead of per 32 took 4.85 instead of 4.17 ms on the CYD); an 8-bit glyph (LVGL,
  2 bits per pixel and more) as bytes, up to 128 pixels wide with the margins. Under
  a `SCALE` or `AFFINE` transform the effect of a glyph is written into the scratch
  memory as 8-bit coverage inside a one-pixel transparent border (`(box_w + 2 r + 2
  |sx| + 2) * (box_h + 2 r + |sy| + 2)` bytes, after the expanded glyph of a
  compressed font; `glyphScratchBytes(font, width, sx, sy)` for the largest) and
  sampled like an LVGL glyph (`drawAlpha8()`). Without the room, or for a glyph wider
  than 128 pixels with the margins, the glyph is drawn at every offset of the shape
  instead (the same pixels with opaque colors). A string whose line boxes, widened by
  the effects' margins (and a line height for an LVGL font, whose glyphs may leave
  their line box), lie entirely outside the clip rows draws nothing and only moves the
  cursor, so text drawn into every strip of a frame costs little in the strips it does
  not touch. With `SHAPOGFX2D_TEXT_EFFECT=0` the setters still store the state and
  nothing is drawn for the effects.

## Format dispatch and code size

Every drawing function switches on the target format once per call (or per row),
never per pixel; the per-pixel loops are instantiated per format from the cursor
templates. The shapes walked by rows (ellipses, arcs, rounded rectangles, polygons,
frames) select the span function of the format once per call and call it per span.

Sizes of `src/gfx2d` (`-O2`, all formats but RGB565): 52.7 KB on a Cortex-M33 and 57.4 KB
on a Cortex-M0+; 39.3 KB on the M33 with `SHAPOGFX2D_TRANSFORM=0` and 35.3 KB with the
three 2D features off.
The LVGL fonts (`SHAPOGFX2D_LVGL_FONT`, `lvfont.cpp` and the coverage paths of
`images.cpp`) add 4.4 KB on the M33 and 4.9 KB on the M0+; the bundled font data is
linked only when referenced.
