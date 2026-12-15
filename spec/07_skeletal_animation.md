# Skeletal animation

`shapoco::gfx2d::rig` poses armatures (trees of bones carrying images or vector
pictures) from keyframed animations and draws them with `Graphics2D`. The data is
static (`static const`, in flash) and is generated from DragonBones by
`bin/dbones2cpp` and from animated SVG by `bin/svg2cpp`; `rig::Instance` keeps
the pose of one armature in memory the user provides, and `drawBind()` draws the
bind pose without one. `gfx2d.hpp` does not include the header. Conventions are
those of DragonBones: y down, angles clockwise, Flash matrices (`x' = a x + c y +
tx`, as `affine2f`).

## Data structures

```c++
using angle16_t = int16_t;  // 1/65536 turn: differences wrap to the shortest way
using scale16_t = int16_t;  // Q12 (SCALE_ONE = 4096)
constexpr uint16_t FORMAT_VERSION = 3;      // members added so far (see "Room for later features")
constexpr uint16_t FEATURE_SLOT_COLOR = 1;    // Slot::colorR / G / B and COLOR timelines are meaningful
constexpr uint16_t FEATURE_STROKE_WIDTH = 2;  // Slot::strokeWidth and STROKE_WIDTH timelines are meaningful
constexpr uint16_t SUPPORTED_FEATURES = FEATURE_SLOT_COLOR | FEATURE_STROKE_WIDTH;
enum class AttachmentKind : uint8_t { IMAGE, MESH, ARMATURE, BOUNDING_BOX, VECTOR };  // IMAGE and VECTOR are drawn
struct Bone { const char *name; float x, y; angle16_t rotX, rotY;
              scale16_t scaleX, scaleY; uint8_t parent, flags; };   // 24 B (32-bit)
struct Attachment { const Texture *texture; Rect src; affine2f local;
                    const int16_t *hull; uint8_t hullCount; AttachmentKind kind;
                    uint8_t pad[2]; const void *ext; };              // 56 B; VECTOR: ext = const vg::Picture *
struct Slot { const char *name; const Attachment *attachments; uint8_t attachmentCount;
              int8_t defaultAttachment; uint8_t bone, alpha; BlendMode blend;
              uint8_t colorR, colorG, colorB;                        // the slot's color (FEATURE_SLOT_COLOR)
              const RectF *clip; uint8_t clipBone, pad[3];           // version 2
              float strokeWidth; };                                  // 28 B; version 3 (FEATURE_STROKE_WIDTH)
struct Armature { const char *name; const Bone *bones; const Slot *slots;
                  uint8_t boneCount, slotCount; bool colorKeyEnabled; Color colorKey;
                  RectF bounds; uint32_t signature; uint16_t features; };
struct Curve { int16_t y[17]; };  // easing at x = i / 16, Q14
struct TranslateKey { uint16_t frame; uint8_t curve, pad; float x, y; };
struct RotateKey { uint16_t frame; uint8_t curve; int8_t turns; angle16_t rotX, rotY; };
struct ScaleKey { uint16_t frame; uint8_t curve, pad; scale16_t scaleX, scaleY; };
struct AttachmentKey { uint16_t frame; int8_t attachment; uint8_t pad; };
struct AlphaKey { uint16_t frame; uint8_t curve, alpha; };
struct ColorKey { uint16_t frame; uint8_t curve, r, g, b, pad[2]; };   // version 2
struct StrokeWidthKey { uint16_t frame; uint8_t curve, pad; float width; };   // version 3
enum class Channel : uint8_t { TRANSLATE, ROTATE, SCALE, ATTACHMENT, ALPHA, COLOR, STROKE_WIDTH };
struct BoneTimeline { const void *keys; uint16_t keyCount; uint8_t bone; Channel channel; };
struct SlotTimeline { const void *keys; uint16_t keyCount; uint8_t slot; Channel channel; };
struct DrawOrderKey { uint16_t frame; const uint8_t *order; };
struct Animation { const char *name; uint16_t duration; uint8_t frameRate,
                   boneTimelineCount, slotTimelineCount, curveCount;
                   uint16_t drawOrderKeyCount; const BoneTimeline *boneTimelines;
                   const SlotTimeline *slotTimelines; const DrawOrderKey *drawOrderKeys;
                   const Curve *curves; uint32_t signature; uint16_t features; };
float frameAt(const Animation &, float seconds, bool loop = true);
void drawBind(Graphics2D &, const Armature &);   // the bind pose, without an Instance
```

## Semantics

- **Bones** are ordered parents first (`parent` is a smaller index or `NO_PARENT`;
  indices are `uint8_t`, at most 255 bones and slots). A bone's local transform is
  `a = cos(rotY) sx, b = sin(rotY) sx, c = -sin(rotX) sy, d = cos(rotX) sy,
  (tx, ty) = (x, y)` (DragonBones' skX / skY: equal for a rotation, different for a
  skew); its world transform is the parent's world transform times the local one
  (a plain affine product, so a child of a non-uniformly scaled bone is sheared).
- **Slots** are in the base draw order. A slot shows one of its attachments (-1:
  none). An IMAGE attachment maps the top-left corner of `src` (a part of a texture
  atlas) to the bone's space; `texture == nullptr` marks a display that is not drawn
  (an unsupported DragonBones display kept so that the indices match). `hull` is a
  convex polygon around the opaque pixels of `src` (x, y pairs relative to its
  top-left corner, at most `Graphics2D::IMAGE_POLYGON_MAX` vertices; `nullptr` / 0
  for the whole rectangle), the polygon `draw()` clips the image to. A VECTOR
  attachment is a `vg::Picture` behind `ext`, `local` mapping the picture's space to
  the bone's, drawn with `drawPicture()` in the slot's color. `alpha` is the
  slot's opacity, `blend` ALPHA or ADD. `colorR / G / B` is the slot's color when
  `FEATURE_SLOT_COLOR` is set in `Armature::features` (white otherwise): the
  `currentColor` of its vector pictures (SVG's `currentColor`, and the fill or
  stroke an animation changes); for images it is reserved as a tint, not applied
  today. `strokeWidth` (with `FEATURE_STROKE_WIDTH`; 1 otherwise) is the width of
  the strokes of its pictures flagged `SHAPE_STROKE_CURRENT_WIDTH`, in the
  picture's coordinates. `clip` is a rectangle in the space of bone `clipBone` the slot is clipped
  to (`nullptr`: none), drawn as the clip rectangle of the `Graphics2D`: exact
  while that bone is not turned on screen, else its bounding box.
- **Animations** hold one timeline per channel of a bone (TRANSLATE, ROTATE, SCALE)
  or a slot (ATTACHMENT, ALPHA, COLOR, STROKE_WIDTH), sorted by bone / slot and
  channel, with keys in frame order starting at frame 0. Bone key values are offsets
  added to the bind pose (angles wrap in int16, positions add in float), scale keys
  multiply it (Q12); slot key values replace the slot's (COLOR keys the RGB of its
  color, interpolated per component like alphas; STROKE_WIDTH keys its stroke width,
  in float). `curve` is the easing from a key to the next:
  `CURVE_LINEAR`, `CURVE_STEP` (hold) or an index into `curves`. Draw order keys
  hold complete orders (draw position -> slot; `nullptr` returns to the base order).
  `signature` (FNV-1a of the bone and slot names) ties an animation to its armature.
- **Room for later features** (mesh deformation, skinning, IK, nested armatures,
  tints, ...): the structures are meant to grow. Generated headers initialize them
  by position, so members are only appended, a header generated before a member
  leaves it zero, and zero (or the enumerator 0) means "not used" for every
  appended member. `FORMAT_VERSION` counts the members added this way; a generated
  header `static_assert`s on the version it needs, so old library code refuses new
  data at compile time instead of misreading it (a header generated before a member
  compiles with a `-Wmissing-field-initializers` warning under `-Wextra`). The
  members added so far: version 1 reserved `Bone::flags` (inheritance of rotation /
  scale / reflection; fills the padding), `Attachment::kind` / `ext`,
  `Slot::colorR / G / B` (then named the tint; dbones2cpp writes 255, 255, 255, and
  since an older header leaves 0, 0, 0 they are only read once `FEATURE_SLOT_COLOR`
  says the data has them; fill the padding), `RotateKey::turns` (extra whole turns,
  `clockwise` / `tweenRotate`; was padding) and `Armature::features` /
  `Animation::features`, bits the data uses; version 2 added `AttachmentKind::VECTOR`
  (its data behind `ext`), `Slot::clip` / `clipBone`, `Channel::COLOR` with
  `ColorKey`, and defined `FEATURE_SLOT_COLOR`; version 3 added `Slot::strokeWidth`
  and `Channel::STROKE_WIDTH` with `StrokeWidthKey` under `FEATURE_STROKE_WIDTH`.
  Still unused: `Bone::flags`,
  `RotateKey::turns`, the kinds MESH / ARMATURE / BOUNDING_BOX and the tint of
  images. `init()`, `pose()` and `drawBind()` refuse data with a bit outside
  `SUPPORTED_FEATURES`, since drawing it without the feature would show something
  else than what was made.
- `frameAt()` converts seconds to a frame (`seconds * frameRate`), wrapped to
  `[0, duration)` or clamped to `[0, duration]` (0 for an empty animation).

## `rig::Instance`

`rig::Instance` (a small handle; copies share the memory):

- `static size_t bytes(const Armature &)`: 24 bytes per bone (world transforms,
  as `affine2f` or with `SHAPOGFX2D_FIXED_POINT` in fixed point: 8.24 and 16.16), 20
  per slot (bounding box, attachment, alpha, color, flags, stroke width) and 1 per slot (draw order),
  rounded up to 4, plus 3 bytes of alignment slack. `init(armature, memory, size)` fails if the
  memory is too small or `features` has a bit outside `SUPPORTED_FEATURES`, and starts
  in the bind pose; nothing is allocated.
- `pose(anim, frame, visitor = nullptr)` clamps `frame` to `[0, duration]` (NaN to 0)
  and refuses (false, nothing changes) an animation whose signature differs or whose
  `features` has a bit outside `SUPPORTED_FEATURES`. Per
  bone it starts from the bind values, adds each of its timelines (the key at or
  before the frame, `k0`, and the next, `k1`: `t = (frame - k0.frame) / (k1.frame -
  k0.frame)` in float; the Q14 easing `e` is `0` for STEP, `(int)(t * 16384)` for
  LINEAR (and for an index beyond `curveCount`), else the table interpolated linearly at `u = 16 t`; values are `a + (b -
  a) e / 16384` in float for positions, `a + (((int16)(b - a) e) >> 14)` for angles
  and `a + (((b - a) e) >> 14)` for scales and alphas), calls
  `BoneVisitor::onBone(bone, BonePose &)` if given, and multiplies the local matrix
  onto the parent's. Its sines and cosines come from a 257-entry quarter-wave Q15
  table interpolated linearly (error below 5e-5; one pair when rotX == rotY), not from
  libm, whose `sinf()` / `cosf()` cost thousands of cycles in software floating point
  and 3.5-4 KB of code. Then each slot takes its
  attachment, alpha, color and stroke width, and its bounding box in the armature's space (the four
  corners of `src`, or of the picture's `bounds`, through `world * local`, floor /
  ceil, int16; an attachment of a reserved kind, an `IMAGE` without a texture or a
  `VECTOR` without a picture gets an empty box and is not drawn). The draw order is
  that of the last key at or before the frame, copied only when it changes (an order
  with an index out of range falls back to the base order). `poseBind()` does the
  same without an animation. `bin/shapogfx_dbones.py` evaluates poses with the same
  arithmetic (float32 progress, integer easing), the reference of the tests.
- `draw(g, painter = nullptr)` / `draw(g, first, end, painter = nullptr)` draw the
  draw positions `[first, end)` (clamped)
  with `g`'s transform as the placement of the armature: per visible slot with a
  non-zero alpha, `setTransform(placement * world[bone] * local)` and
  `drawImage(texture, 0, 0, src, hull, hullCount)` (the path of the transform, the
  scaled one for a part neither turned nor sheared; the hull cuts only pixels that
  would not have shown, so the picture is that of the whole rectangles) or `drawPicture(picture, color, strokeWidth)`, with the clip rectangle of `g`
  narrowed to the slot's `clip` (through `placement * world[clipBone]`) while it is
  drawn. The slot's alpha scales
  `g`'s opacity, ADD slots draw additively unless `g`'s blend mode is NONE, and a
  keyed armature sets its key color for its keyed textures and clears it for its
  ARGB4444 ones (a conversion with `--out-format auto` mixes them; comparing pixels
  that have alpha with a key would only cost). Slots whose bounding box, mapped
  by the placement, lies outside `g`'s clip rectangle (a pixel wider) are skipped,
  so drawing in bands costs little. The transform, opacity, blend mode, color key
  and clip rectangle of `g` are restored (no state stack is used); the vector
  pictures use `g`'s antialiasing flag. A keyed texture is drawn with the
  armature's key even when the caller had set another one. Without `SHAPOGFX2D_TRANSFORM`
  nothing is drawn. Drawing something between two slots is `draw(g, 0, k)`, the
  drawing, `draw(g, k, n)` with `k = drawIndexOf(slot)`.
  With `SHAPOGFX2D_FIXED_POINT` (a core without an FPU, where a pose and a draw
  were mostly float matrix products) the matrices are fixed point (`AffineQ`:
  a..d 8.24, tx and ty 16.16): the local matrix of a bone comes straight from the
  integers of its pose (sine Q15 x scale Q12), the world transforms and the slots'
  boxes are 64-bit products, and `draw()` hands `placement * world[bone] * local`
  to the image paths as it is (the same paths, picked by the kind of that
  matrix), without going through `setTransform()`. Slots left to a painter and
  vector pictures get that matrix converted to float as `g`'s transform; a slot
  with a clip, antialiased drawing, and a placement or a product beyond the range
  of the fixed point (scales of 128 and more, positions beyond 32768) are
  computed in float as without the option.
- Custom paint: `setCustomPaint(slot, enable)` / `customPaintOf(slot)` (a flag in
  the slot's state, off after `init()`, kept by `pose()`) leave a slot to the
  `SlotPainter` given to `draw()` (nullptr: the slot is not drawn), for a texture
  in RAM in place of one in flash, for instance. In the slot's place,
  after the culling, the opacity / blend mode, the clip and (for an image of a
  keyed armature) the color key are set as for drawing the attachment and the
  transform as `placement * world[bone] * local`, `draw()` calls
  `painter->paintSlot(g, SlotPaint{slot, attachment, sl, at, alpha, color,
  strokeWidth})` (`alpha` is already in `g`'s opacity) and then sets the
  opacity, blend mode, color key and clip rectangle back to what it tracks. The
  culling and `bounds()` still use the attachment's box, so what is painted
  should lie within it. `drawBind()` has no custom paint.
- Attachment spaces: `attachmentTransform(slot, [attachment,] out)` is
  `world[bone] * local` (for an image: from the pixels of `src`, origin at its
  top-left corner, to the armature's space), without `attachment` that of the
  attachment shown; false if the slot or attachment is out of range or hidden.
  `attachmentToArmature(slot, [attachment,] p, out)` and
  `armatureToAttachment(...)` map points with it or its inverse (false also if
  not invertible). With `Graphics2D::fromTarget()` and `texturePixel()` they make
  a hit test on the pixels of an image: the target point through the inverse of
  the placement and the attachment transform, floored, plus `src.x / src.y`.
- `drawBind(g, armature)` draws the bind pose (default attachments, alphas and
  colors, the base order) the same way without an `Instance`, computing each bone's
  world transform up its chain of parents on the fly: no memory, more arithmetic per
  frame for a deep tree. It is the way to draw a converted SVG that is not animated
  as an armature (svg2cpp emits a plain `vg::Picture` for those unless asked for the
  rig).
- Accessors: `drawIndexOf(slot)`, `slotAt(drawIndex)`, `boneIndex(name)`,
  `slotIndex(name)` (linear `strcmp`, -1 if none), `boneTransform(bone)` (armature
  space, by value: with `SHAPOGFX2D_FIXED_POINT` it is converted from the fixed
  point the instance keeps), `attachmentOf` / `setAttachment`, `alphaOf` / `setAlpha`, `colorOf` /
  `setColor` (the color's alpha is ignored) and `strokeWidthOf` / `setStrokeWidth`
  (overrides until the next pose),
  `bounds()` (union of the visible slots' boxes) and `bounds(placement)` (the box of
  its corners after `placement`).

## Drawing on several cores

Drawing on several cores: `draw()` reads the `Instance` and the armature and
changes nothing but the state of the `Graphics2D` it is given, and `gfx2d` has no
writable global state, so several cores may draw different bands of one frame from
one `Instance` at the same time. The conditions:

- Every core draws with a `Graphics2D` of its own (with an arena of its own, if it
  has one). One context must not be used by two cores at once.
- The `Instance` does not change while anyone draws: `pose()`, `poseBind()`,
  `setAttachment()`, `setAlpha()`, `setColor()`, `setStrokeWidth()`, `setCustomPaint()`,
  `init()` and `deinit()` wait until every core is
  done. A copy of an `Instance` shares its memory and is no way around this.
- The cores write different pixels: targets that do not overlap (a `Surface` per
  band, with the placement translated by the band's position), or one target with
  clip rectangles that do not overlap.

The SIO interpolator that the transformed `drawImage()` uses on RP2040 / RP2350
belongs to the calling core and is saved and restored. The bands put the same
pixels as one call; the M5Stack builds of demorig draw every strip this way.

## Cost

Cost, measured on the rgb_chan character of demorig converted at scale 0.5 (29 bones, 41 slots): `pose()`
retires about 17,000 instructions on x86-64 (13,700 of them for the bones without
timelines); `draw()` adds about 3,000 to the `drawImage()` calls it makes, which do
the pixel work (a transformed ARGB4444 blit over the parts' footprints, about 51,000
source pixels here). Drawing in 8 bands of 40 rows costs 3% more than at once
(8% more without the clip skip), and a band the character misses costs 3,000
instructions (27,000 without the skip). `src/gfx2d/rig.cpp` is 8.5 KB on a
Cortex-M33 and 11.0 KB on a Cortex-M0+ (`-O2`, code and the sine table; 5.1 / 6.4
KB before the vector attachments, the clips and `drawBind()`); it is not linked in
when unused, and the vector drawing (`vg.cpp`) only when a picture is drawn.

What the pixel work costs is decided by the images: on x86-64 a transformed
ARGB4444 pixel onto RGB565 retires about 25 instructions when it is transparent, 50
when opaque and 70 when translucent, and the rectangle of a limb drawn diagonally
is mostly transparent. On the microcontrollers, whether the images fit the cache
in front of the flash weighs as much as the instruction count: every part is read
once per frame, so when their bytes exceed the cache they come from the flash
every frame (M5Stack Tab5, 256 KB L2: 30 fps with the 321 KB the atlas rows
touched, 42 fps once the per-image textures brought that to 216 KB; the CoreS3's
64 KB holds neither and did not move). `--scale`, `--fit-rotate` and
`--atlas-width 0` all shrink that footprint. The hulls dbones2cpp emits by default (`--hull 8`) take the
demorig frame of 320 x 240 from 4.11 to 3.88 million instructions (-5.5%), the
640 x 360 one from 8.34 to 7.63 million (-8.6%) and the frame zoomed in twice by
10%, with the same pixels on screen; `--fit-rotate` on top takes 13% off the atlas
(338 to 296 KB) and about 1% more off the zoomed frames, at the price of one
resampling of the turned images.

## Not supported

Not supported (dbones2cpp warns and drops them): mesh deformation (FFD, weighted
meshes), IK, nested armatures, events, the RGB tint of image slots, extra turns
(`clockwise` / `tweenRotate`), bones not inheriting rotation or scale, several skins
at run time, blending of animations. The structures hold room for them (see "Room
for later features"): each would be data behind `Attachment::ext`, `Bone::flags`,
the tint of `Slot` or `RotateKey::turns`, constraint and timeline arrays appended to
`Armature` / `Animation` under a bit of `features`, and more memory behind
`Instance::bytes()`.
