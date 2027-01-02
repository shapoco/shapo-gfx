Skeletal Animation (rig)
################################################################################

Header: ``shapoco/gfx2d/rig.hpp`` (not included by ``gfx2d.hpp``)

``shapoco::gfx2d::rig`` animates a tree of bones (an armature) carrying images and vector pictures (:doc:`vg`)
with keyframe animation and draws it with ``Graphics2D``. The data (``Armature``, ``Animation``) can be placed
in flash as ``static const``, and is generated from DragonBones by :doc:`../tools/dbones2cpp` or from animated
SVG by :doc:`../tools/svg2cpp`. The pose of one character is held by ``rig::Instance`` in
memory provided by the user. An armature that does not animate can be drawn with ``drawBind()`` without any
memory. The library never allocates memory.

.. code-block:: cpp

   #include "shapoco/gfx2d/rig.hpp"
   #include "chara.hpp"                        // output of dbones2cpp

   namespace rig = shapoco::gfx2d::rig;

   alignas(4) static uint8_t mem[2048];         // at least rig::Instance::bytes(chara::armature)
   static rig::Instance inst;

   void setup() {
     inst.init(chara::armature, mem, sizeof(mem));
   }

   void frame(g2::Graphics2D &g, float seconds) {
     const rig::Animation &anim = chara::anim_walk;
     inst.pose(anim, rig::frameAt(anim, seconds));   // update the pose (fractional frames are interpolated)
     g.setTransform(g2::affine2f::translation(120, 200));  // placement via the Graphics2D transform
     inst.draw(g);
   }

The coordinate system is the same as DragonBones: the y axis points down, angles are clockwise on screen, and
transform matrices have the same ``x' = a x + c y + tx`` form as ``affine2f``.

Terms
================================================================================

.. csv-table::
   :header: "Name", "Meaning"

   "``Armature``", "A set of bones, slots, attachments and textures (static data)"
   "``Bone``", "A node of the tree with a parent. The unit of world transform"
   "``Slot``", "A mounting point with a draw order. Belongs to one bone and shows one attachment"
   "``Attachment``", "An image or vector picture attached to a slot (a DragonBones display). A slot can have several and switch between them"
   "``Animation``", "A set of per-channel timelines, draw order keys and easing curves"
   "``Instance``", "Pose (world transforms of bones), slot state, draw order and cached bounds"
   "``angle16_t``", "Angle. An ``int16_t`` where one turn = 65536, so differences naturally take the shortest path"
   "``scale16_t``", "Scale. A Q12 ``int16_t`` (``SCALE_ONE`` = 4096 is 1.0)"

Data Structures
================================================================================

All are aggregates and are referenced by pointer/count pairs. Traversals never go past the count.

.. code-block:: cpp

   struct Bone {
     const char *name;
     float x, y;                // origin in the parent bone's coordinate system (bind pose)
     angle16_t rotX, rotY;      // DragonBones skX / skY. Equal: rotation, different: skew
     scale16_t scaleX, scaleY;
     uint8_t parent;            // an index smaller than its own, or NO_PARENT
     uint8_t flags;             // reserved (flags for inheriting rotation/scale from the parent). 0 for now
   };

   struct Attachment {
     const Texture *texture;    // IMAGE: not drawn if nullptr (placeholder for an unsupported display)
     Rect src;                  // sub-rectangle within texture (atlas)
     affine2f local;            // IMAGE: top-left of src -> bone space. VECTOR: picture space -> bone space
     const int16_t *hull;       // convex polygon enclosing the opaque part (x, y pairs, origin at top-left of src). nullptr: whole rectangle
     uint8_t hullCount;         // its vertex count (0: whole rectangle)
     AttachmentKind kind;       // IMAGE or VECTOR. Others (MESH, ARMATURE, BOUNDING_BOX) are reserved and not drawn
     uint8_t pad[2];
     const void *ext;           // VECTOR: const vg::Picture *. Reserved for other kinds
   };

   struct Slot {
     const char *name;
     const Attachment *attachments;
     uint8_t attachmentCount;
     int8_t defaultAttachment;  // -1: hidden
     uint8_t bone;
     uint8_t alpha;             // 0..255
     BlendMode blend;           // ALPHA or ADD
     uint8_t colorR, colorG, colorB;  // slot color (valid with FEATURE_SLOT_COLOR)
     const RectF *clip;         // clip rectangle (in the coordinate system of bone clipBone). nullptr: none
     uint8_t clipBone;
     uint8_t pad[3];
     float strokeWidth;         // slot stroke width (valid with FEATURE_STROKE_WIDTH)
   };

   struct Armature {
     const char *name;
     const Bone *bones;         // parents before children
     const Slot *slots;         // base draw order
     uint8_t boneCount, slotCount;
     bool colorKeyEnabled;      // true when images are RGB565 + key color
     Color colorKey;
     RectF bounds;              // bounds of the bind pose (for reference)
     uint32_t signature;        // hash of bone names and slot names
     uint16_t features;         // bits of features in use (FEATURE_SLOT_COLOR, FEATURE_STROKE_WIDTH)
   };

- A ``VECTOR`` attachment draws the ``vg::Picture`` in ``ext`` with ``drawPicture()``.
  Shapes in the picture marked with ``SHAPE_FILL_CURRENT_COLOR`` and similar are drawn in the slot color
  (``colorR / G / B``). SVG ``currentColor`` and animated ``fill`` / ``stroke`` map to this.
- The slot color is read only when ``FEATURE_SLOT_COLOR`` is set in ``Armature::features``
  (white otherwise). For images it is reserved for color transforms (DragonBones colorTransform) and not applied yet.
- The slot stroke width (``strokeWidth``, when ``FEATURE_STROKE_WIDTH`` is set; 1 otherwise) becomes the
  width (in picture space) of strokes in the picture marked with ``SHAPE_STROKE_CURRENT_WIDTH``.
  Animated SVG ``stroke-width`` maps to this.
- ``clip`` clips the slot with the ``Graphics2D`` clip rectangle. The rectangle is in the coordinate system of bone ``clipBone``;
  if that bone is rotated on screen, its bounding rectangle is used.

The local transform of a bone is ``a = cos(rotY)·scaleX, b = sin(rotY)·scaleX, c = -sin(rotX)·scaleY,
d = cos(rotX)·scaleY, (tx, ty) = (x, y)``, and the world transform is the parent's world transform multiplied by this on the right.
Bone and slot indices are ``uint8_t``, so each is limited to 255.

Animation
--------------------------------------------------------------------------------

A timeline is the key sequence of one channel of a bone (``TRANSLATE``, ``ROTATE``, ``SCALE``) or a slot (``ATTACHMENT``, ``ALPHA``,
``COLOR``, ``STROKE_WIDTH``). Keys are in ascending frame order and the first one is at frame 0.

- Bone key values are **offsets** from the bind pose. Positions are added, angles are added as ``int16_t``
  (wrapping), and scales multiply the bind scale (same meaning as DragonBones).
- Slot key values replace the slot's values. ``ATTACHMENT`` is not interpolated. ``COLOR`` (``ColorKey``:
  frame, curve, r, g, b) is interpolated per component with the same formula as opacity. ``STROKE_WIDTH`` (``StrokeWidthKey``:
  frame, curve, float width) is interpolated in float.
- A key's ``curve`` is the easing up to the next key: ``CURVE_LINEAR``, ``CURVE_STEP`` (hold until the next key),
  or an index into ``Animation::curves``. A ``Curve`` is a table of 17 Q14 values of ``y`` at ``x = i/16``.
- A draw order key (``DrawOrderKey``) holds the complete "draw position -> slot" order (``nullptr`` means the base order).
- ``pose()`` rejects an animation whose ``Animation::signature`` differs from ``Armature::signature``.
- ``turns`` of ``RotateKey`` (additional turns) and ``Animation::features`` are reserved and 0 for now.

``frameAt(anim, seconds, loop = true)`` converts elapsed seconds to a frame (``seconds × frameRate``).
With ``loop`` it wraps into ``[0, duration)``, otherwise it clamps to ``[0, duration]``.
Even when 24 fps data is played on a 60 Hz display, fractional frames are interpolated, so motion is smooth.

Instance
================================================================================

.. csv-table::
   :header: "Function", "Description"

   "``static size_t bytes(const Armature &)``", "Memory required by ``init()`` (24 bytes per bone, 21 bytes per slot, rounded up to a multiple of 4, plus 3 bytes of slack for alignment)"
   "``bool init(armature, memory, size)``", "false if the memory is insufficient or the armature uses a feature outside ``SUPPORTED_FEATURES``. On success the instance is in the bind pose"
   "``void deinit()`` / ``bool isInitialized()`` / ``armature()``", "Release (the memory simply stops being used) and state queries"
   "``bool pose(anim, frame, visitor = nullptr)``", "Set the pose at ``frame`` (fractional allowed, clamped to ``[0, duration]``). For an animation of another armature, or one using a feature outside ``SUPPORTED_FEATURES``, returns false and changes nothing"
   "``void poseBind(visitor = nullptr)``", "Set the bind pose"
   "``void draw(g, painter = nullptr)`` / ``draw(g, first, end, painter = nullptr)``", "Draw (see below). The latter draws only the slots at draw positions ``[first, end)``. ``painter`` draws custom-paint slots"
   "``int drawIndexOf(slot)`` / ``int slotAt(drawIndex)``", "Mapping between slots and current draw positions. -1 if out of range"
   "``int boneIndex(name)`` / ``int slotIndex(name)``", "Index from name (linear search). -1 if not found"
   "``affine2f boneTransform(bone)``", "World transform of the bone (armature space, placement not included)"
   "``attachmentOf`` / ``setAttachment`` / ``alphaOf`` / ``setAlpha`` / ``colorOf`` / ``setColor`` / ``strokeWidthOf`` / ``setStrokeWidth``", "The slot's displayed attachment (-1 hides it), opacity, color (RGB; α is ignored) and stroke width. Overrides are valid until the next ``pose()``"
   "``customPaintOf(slot)`` / ``setCustomPaint(slot, enable)``", "Whether the slot uses custom paint (see below). Unchanged by ``pose()``, all off after ``init()``"
   "``bool attachmentTransform(slot, [attachment,] affine2f &out)``", "Transform from attachment space to armature space (bone world transform × ``local``). For images, pixel coordinates with the top-left of ``src`` as origin. If ``attachment`` is omitted, the displayed one. false if out of range or hidden"
   "``bool attachmentToArmature(slot, [attachment,] p, vec2f &out)`` / ``armatureToAttachment(...)``", "Converts points between an attachment and armature space (also false if the transform is not invertible)"
   "``RectF bounds()`` / ``RectF bounds(placement)``", "Rectangle enclosing the displayed slots. In armature space, and after applying ``placement`` (conservative)"

``Instance`` is a small handle; copying it creates a second handle pointing to the same memory.

Pose Computation
--------------------------------------------------------------------------------

``pose()`` walks bones from parent to child, builds the local pose (``BonePose``) by adding each timeline's
offset to the bind values, calls ``onBone(bone, local)`` if there is a ``BoneVisitor``, and then multiplies the local matrix
into the parent's world transform (one sin/cos pair if ``rotX == rotY``). Next it determines each slot's displayed attachment,
opacity, color and stroke width, and updates each slot's bounds (the rectangle of the attachment's 4 corners, or of the picture's ``bounds``
for pictures, mapped by the world transform).
The draw order is that of the last key at or before the frame, and is rewritten only when it changes.

Key interpolation takes the progress ``t`` (float) between the two keys enclosing the frame, derives the easing ``e`` (a Q14 integer),
and computes ``a + (b - a)·e / 16384`` in float for positions and in integers for angles, scales and opacity. Angle differences
wrap as ``int16_t``, so keys from 170° to -170° give a 20° rotation through 180°. The evaluator in the conversion tool
(``bin/shapogfx_dbones.py``) performs the same arithmetic and serves as the expected values for tests.

A ``BoneVisitor`` lets you modify the pose procedurally (turning the face, for example).

.. code-block:: cpp

   class LookAt : public rig::BoneVisitor {
    public:
     int head = -1;
     rig::angle16_t turn = 0;
     void onBone(int bone, rig::BonePose &local) override {
       if (bone == head) { local.rotX += turn; local.rotY += turn; }  // child bones follow too
     }
   };

Drawing
--------------------------------------------------------------------------------

``draw(g)`` uses the current transform of ``g`` as the armature's placement and draws the displayed slots in draw order with
``setTransform(placement × bone world transform × attachment local)`` and
``drawImage(texture, 0, 0, src, hull, hullCount)`` (images) or ``drawPicture(picture, slot color,
slot stroke width)`` (vectors). The library has no dedicated pixel processing; it is just rotated/scaled ``drawImage()`` /
``drawPicture()``. The ``hull`` (a convex polygon enclosing the opaque part, generated by dbones2cpp) cuts off
only transparent pixels that would not be drawn anyway, so the result is the same as drawing the whole rectangle, and it is faster because less is scanned.
For a slot with ``clip``, the clip rectangle of ``g`` is intersected with that rectangle (mapped by placement × the world transform of ``clipBone``)
only while the slot is drawn.

- The slot opacity is multiplied into the opacity of ``g``. ``ADD`` slots are drawn additively (except when the blend mode of ``g`` is
  ``NONE``).
- Clip rectangle, blend mode and opacity follow the state of ``g``. Slots whose bounds (with placement applied) are outside the clip rectangle
  are skipped, so drawing in bands wastes nothing.
- For an armature with key color output, the key color is set only while textures with the key color are drawn, and cleared while ARGB4444
  textures (mixed in with ``--out-format auto``) are drawn. Even if the caller has set a different key, key color textures are drawn with the armature's key. Afterwards the state before the call is restored.
- On return, the transform, opacity, blend mode, color key and clip rectangle of ``g`` are restored to their state before the call
  (the state stack is not used). Vector pictures are drawn with the anti-aliasing setting of ``g``.
- Nothing is drawn in a ``SHAPOGFX2D_TRANSFORM=0`` configuration.

``rig::drawBind(g, armature)`` draws the bind pose (default attachments, opacity, color and
base draw order) the same way without an ``Instance``. It computes each bone's world transform by walking up its parents every time, so deep trees
cost more than with an ``Instance``, but no memory is needed. This is how an SVG without animation converted as an armature
is drawn (by default, svg2cpp outputs only a ``vg::Picture`` for an SVG without animation).

``draw(g, first, end)`` lets you insert your own drawing in the middle of the draw order.

.. code-block:: cpp

   const int k = inst.drawIndexOf(inst.slotIndex("l_hand"));
   g.setTransform(placement);
   inst.draw(g, 0, k);                                   // behind the hand
   const g2::vec2f p = (placement * inst.boneTransform(inst.boneIndex("l_hand"))).apply(30, 0);
   g.resetTransform();
   g.fillCircle(p, 20, g2::Colors::RED);                 // ball held in the hand
   g.setTransform(placement);
   inst.draw(g, k, chara::armature.slotCount);           // the hand and in front

Custom Paint
--------------------------------------------------------------------------------

A slot set with ``setCustomPaint(slot, true)`` is drawn by ``paintSlot(g, SlotPaint)`` of the ``SlotPainter``
passed to ``draw()`` (not drawn if ``painter`` is nullptr). A typical use is replacing some textures of a rig in flash
with images in RAM.

- It is called at the slot's position in the draw order, after culling. The transform of ``g`` is ``placement × bone world transform ×
  attachment local`` (the same attachment space as ``attachmentTransform()``), and opacity, blend mode,
  clip rectangle, and for images of an armature with key color output also the color key, are already set as for normal drawing.
  ``SlotPaint::alpha`` is already multiplied into the opacity of ``g``, so there is no need to multiply it again.
- Opacity, blend mode, color key and clip rectangle changed by ``paintSlot()`` are restored by ``draw()``
  (the transform is set again for the next slot and restored at the end). Other state such as font and colors is not restored.
- Culling and ``bounds()`` are computed from the original attachment rectangle, so keep what you draw within it.
  Attachments whose ``texture`` is nullptr and those of reserved kinds exclude the whole slot from drawing.
- ``drawBind()`` has no custom paint.

.. code-block:: cpp

   struct Painter : rig::SlotPainter {
     g2::Texture face;  // texture in RAM with the same layout as the original atlas
     void paintSlot(g2::Graphics2D &g, const rig::SlotPaint &p) override {
       g.drawImage(face, 0, 0, p.at.src, p.at.hull, p.at.hullCount);
     }
   };
   Painter painter;
   inst.setCustomPaint(inst.slotIndex("face"), true);
   g.setTransform(placement);
   inst.draw(g, &painter);

Hit Testing
--------------------------------------------------------------------------------

Map a point on screen back to attachment space with ``Graphics2D::fromTarget()`` and ``armatureToAttachment()``,
then read the texture at that position with ``texturePixel()`` to hit-test by pixel transparency.

.. code-block:: cpp

   bool hit(const g2::Graphics2D &g, const rig::Instance &inst, int slot, g2::vec2f screen) {
     g2::vec2f w, q;
     if (!g.fromTarget(screen, w) || !inst.armatureToAttachment(slot, w, q)) return false;
     const rig::Armature &arm = *inst.armature();
     const rig::Attachment &at = arm.slots[slot].attachments[inst.attachmentOf(slot)];
     const int x = (int)std::floor(q.x), y = (int)std::floor(q.y);
     if (x < 0 || y < 0 || x >= at.src.width || y >= at.src.height) return false;
     const g2::Color c = arm.colorKeyEnabled
         ? g2::texturePixel(*at.texture, at.src.x + x, at.src.y + y, arm.colorKey)
         : g2::texturePixel(*at.texture, at.src.x + x, at.src.y + y);
     return g2::colorA(c) >= 128;
   }

``g`` must have the same placement set as when drawing (``draw()`` restores the transform on return, so
``g`` can be used as is after drawing). Vector attachments have no pixels, so this method works for images only.

Horizontal flipping can be done with a negative scale in the placement (``affine2f::scaling(-1, 1)`` etc.).

Compile-Time Options
================================================================================

``SHAPOGFX2D_RIG=0`` (default 1) removes the feature. ``init()`` returns false and the other functions do nothing
(``src/gfx2d`` only; public types do not change).

Performance Guide
================================================================================

``pose()`` costs one or two sin/cos pairs and one 3x2 matrix product per bone, and a search over a few keys per timeline.
sin/cos do not use libm; they are computed by linear interpolation of a 257-point Q15 table for a quarter period (error below 5e-5).
This avoids ``sinf()`` / ``cosf()`` taking thousands of cycles per call on cores with software floating point (Cortex-M0+ etc.).

On cores without an FPU, ``SHAPOGFX2D_FIXED_POINT`` defaults to 1, and bone world transforms, slot bounding boxes and
the matrix product with the placement are computed in fixed point (8.24 for a to d, 16.16 for translation), with no float used up to image drawing
(custom paint and vector slots receive the matrix converted to float). If the scale reaches 128 or more or a position 32768 or more,
it falls back to float computation. Query functions such as ``boneTransform()`` convert to float when called.

Drawing is one rotated ``drawImage()`` per part, and the cost is determined mostly by the number of pixels drawn
(from an ARGB4444 atlas to RGB565; on RP2 it takes the ``SHAPOGFX2D_RP2_INTERP`` path).
Counted on x86-64, one pixel of rotated drawing takes about 25 instructions when transparent, about 50 when opaque and about 70 when translucent (edges).
Rectangles of limbs drawn at an angle are mostly transparent, so the convex polygon added by dbones2cpp by default (``--hull 8``) has a large effect:
a demorig frame goes from 4.11M to 3.88M instructions (−5.5%) at 320x240, from 8.34M to 7.63M (−8.6%) at 640x360,
and −10% at 2x zoom (the image on screen is identical). Rotating images with ``--fit-rotate`` to drop margins further
reduces the atlas by 13% (338 KB → 296 KB) and zoomed frames by about another 1% (rotated images are
resampled once).

On microcontrollers, **whether the textures fit in the cache in front of flash** matters as much as the instruction count.
Each part is read once per frame, so if the total is larger than the cache, everything is reread from flash every frame.
On the M5Stack Tab5 (256 KB L2), it was 30 fps with the 321 KB touched by atlas rows, and 42 fps with per-image textures (``--atlas-width 0``)
at 216 KB. For ways to reduce the total, see "Choosing Options for Performance" in :doc:`../tools/dbones2cpp`.

Measurements with demorig's character rgb_chan converted at scale 0.5 (29 bones, 41 slots) (instructions executed on x86-64):

.. csv-table::
   :header: "Operation", "Instructions"

   "``pose()``", "About 17,000 (of which 13,700 for computing bones without timelines)"
   "Own overhead of ``draw()``", "About 3,000 (excluding pixel processing in ``drawImage()``)"
   "Drawing split into 8 bands", "1.03 times drawing at once (1.08 times without skipping outside the clip)"
   "Band not overlapping the character", "About 3,000 (27,000 without skipping)"

The code of ``src/gfx2d/rig.cpp`` is 8.5 KB on Cortex-M33 and 11.0 KB on Cortex-M0+ (``-O2``, including the sin table;
it was 5.1 / 6.4 KB before vector attachments, clipping and ``drawBind()``. It is not linked unless used.
The vector drawing core ``vg.cpp`` is linked only when pictures are drawn).

Unsupported Features
================================================================================

Mesh deformation (FFD, weighted meshes), IK, nested armatures, events, RGB color transforms of image slots,
additional turns (``clockwise`` / ``tweenRotate``), bones that do not inherit rotation or scale, runtime skin switching,
and animation blending. If a parent bone has non-uniform scale, its children are sheared (because the matrix product is used as is).
The conversion tools warn about and ignore these.

Reserved for Future Extensions
--------------------------------------------------------------------------------

Each structure has reserved members so that the features above can be added later. Generated headers initialize structures positionally,
so members are **only ever added at the end**. In headers generated before an addition, the member becomes 0, and every added member
means "0 (or enumerator 0) = unused" (with ``-Wextra`` this triggers ``-Wmissing-field-initializers`` warnings, but
the meaning does not change).

- ``rig::FORMAT_VERSION`` is the number of generations of members added this way (1: initial layout, 2: ``Slot::clip`` /
  ``clipBone``, ``AttachmentKind::VECTOR``, ``Channel::COLOR``, 3: ``Slot::strokeWidth``,
  ``Channel::STROKE_WIDTH``). Generated headers ``static_assert`` the generation they
  need, so using a new generated header with an old library stops at compile time.
- ``Armature::features`` / ``Animation::features`` are bits of the features the data uses. Currently
  ``FEATURE_SLOT_COLOR`` (slot color and ``COLOR`` timelines enabled) and ``FEATURE_STROKE_WIDTH``
  (stroke width and ``STROKE_WIDTH`` timelines enabled) are defined.
  ``init()`` / ``pose()`` / ``drawBind()`` reject data with bits set that are not in ``rig::SUPPORTED_FEATURES``
  (because drawing without the feature would produce a different image from what was created).
- ``Attachment::kind`` and ``ext``: a place for data of non-image displays. ``VECTOR`` uses it for ``vg::Picture``;
  meshes, nested armatures and hit areas remain reserved.
- ``Bone::flags``: flags for bones that do not inherit rotation or scale. They fit in the padding.
- ``Slot::colorR / G / B``: originally reserved for color transforms (``tintR / G / B``). They are 0, 0, 0 in old headers, so
  they are read only when ``FEATURE_SLOT_COLOR`` is set. Applying them to images (color transform) is future work.
- ``RotateKey::turns``: additional turns (``clockwise`` / ``tweenRotate``). Originally padding.

Data for meshes and IK themselves (vertices, weights, constraints and their timelines) is expected to be appended as arrays at the end of ``Armature`` /
``Animation`` when needed, with the corresponding memory added to ``Instance::bytes()``.
