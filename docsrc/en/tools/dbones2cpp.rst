dbones2cpp: Converting DragonBones Armatures to C++ Code
################################################################################

``bin/dbones2cpp`` converts DragonBones 5.x data (``*_ske.json``, images, and additional ``*.dbani`` files) into a header
containing a set of ``static const`` data that can be animated with :doc:`../gfx2d/rig`.

.. code-block:: sh

   python3 -m pip install -r bin/requirements.txt      # Pillow, numpy
   bin/dbones2cpp chara_ske.json chara.hpp             # namespace chara
   bin/dbones2cpp --scale 0.5 chara_ske.json walk.dbani chara.hpp
   bin/dbones2cpp --out-format rgb565_swapped --out-key '#FF00FF' chara_ske.json chara.hpp

The arguments are the input ``_ske.json``, additional animations (``.dbani`` etc., zero or more), and the output header, in that order.

Options
================================================================================

.. csv-table::
   :header: "Option", "Default", "Description"

   "``--namespace NS``", "From the input name", "Namespace of the generated code (``chara_ske.json`` → ``chara``)"
   "``--armature NAME``", "First one", "Armature to convert"
   "``--skin NAME``", "First one", "Skin to convert (other skins are ignored with a warning)"
   "``--scale S``", "1", "Scale for the images and all coordinates (bones, displays, key positions, bounds). Angles and scale factors are unchanged"
   "``--anim-scale auto|S``", "``auto``", "Scale for positions in the additional animations. ``auto`` uses the median ratio of the bones' ``length`` (1 if within 1%). The detected value is printed"
   "``--in-key COLOR``", "None (uses α)", "Makes pixels of this color in the input images transparent before processing"
   "``--out-format F``", "``argb4444``", "``argb4444`` / ``rgb565_swapped`` / ``rgb565`` / ``auto``. The ``rgb565`` formats represent transparency with a key color. ``auto`` chooses per image (see below)"
   "``--auto-alpha PERCENT``", "5", "With ``auto``, images whose non-edge semi-transparent pixels exceed this percentage of the visible pixels are kept as ``argb4444``"
   "``--out-key COLOR``", "``#FF00FF``", "Color used to fill transparent areas in key-color output. Stored in ``Armature::colorKey``"
   "``--alpha-threshold N``", "128", "α considered opaque in key-color output (0..255)"
   "``--dither D``", "``none``", "Dithering for the pixel conversion (``none`` / ``diffusion`` / ``pattern``)"
   "``--atlas-width auto|N|0``", "``auto``", "Atlas width (a power of 2 from 64 to 2048). ``auto`` picks the width with the smallest area. ``0`` outputs a ``Texture`` per image"
   "``--texture-dir DIR``", "``<name>_texture/``", "Location of images in folder form"
   "``--fit-rotate``", "None", "Rotates each image to the orientation where its opaque part fits a rectangle best and drops the margin (one bicubic resampling). Images whose area reduction is below ``--fit-min-gain`` are not rotated"
   "``--fit-min-gain PERCENT``", "3", "Area reduction rate considered worth rotating"
   "``--hull N``", "8", "Maximum number of vertices of the convex polygon enclosing the opaque part (3 to 16). Drawing scans only its inside. ``0`` disables the output"
   "``--preview FRAMES``", "None", "Given a list of frames like ``0,12,24.5``, draws the poses of the first animation at those frames to ``<output name>_preview_<frame>.png``"
   "``--dump-pose FRAMES``", "None", "Writes the poses of all animations to ``<output name>_pose.json`` (expected values for tests)"

``COLOR`` is written as ``#FF8000``, ``F80``, ``orange``, etc.

Input
================================================================================

- **Animation format**: Both 5.0 (``frame`` with all channels per bone) and 5.5 or later
  (``translateFrame`` / ``rotateFrame`` / ``scaleFrame``, slot ``displayFrame`` / ``colorFrame``) are
  read. The ``zOrder`` timeline for the drawing order is also read.
- **Images**: ``<name>_tex.json`` and ``<name>_tex.png`` (a texture atlas; trimmed and rotated subtextures are allowed) are used
  if present; otherwise ``<name>_texture/<display path>.png`` is used.
- **Bones** are reordered so that parents come first, and **slots** are sorted by ``z`` (this is the base drawing order).
- **Curves**: ``curve`` (cubic Bézier, piecewise Bézier) and ``tweenEasing`` are approximated by 17-point tables.
  Keys with neither ``tweenEasing`` nor ``curve`` hold their value until the next key (same as DragonBones).
- ``.dbani`` files are imported as animations of the same armature (same bone and slot names) and placed after the ske's
  animations (an animation with the same name is replaced). ``--anim-scale auto`` adjusts files with a different position scale.

Transparency Handling
================================================================================

Input and output are specified separately.

- Input: Either the image's α is used as is, or the ``--in-key`` color is made transparent.
- Output: ``argb4444`` (default) keeps α in 4 bits. ``rgb565_swapped`` / ``rgb565`` fill pixels whose α is below
  ``--alpha-threshold`` with the ``--out-key`` color and set ``Armature::colorKeyEnabled``. When an opaque pixel matches the key color after
  quantization, it is changed to a slightly different color (the count is reported as a warning).

``--out-format auto`` chooses the format per image. Images whose see-through part (semi-transparent pixels other than the anti-aliased
edges) exceeds ``--auto-alpha`` (5%) of the visible pixels stay ``argb4444``,
and the rest become ``rgb565_swapped`` + key color (in rgb_chan, 9 images (tie, bracelets and back hair) are ``argb4444`` and 33 are
key-colored). Key-colored images need no blending, so they are drawn faster (about 20 instructions per pixel
in rotated drawing, both transparent and opaque; ARGB4444 is 25 / 50 / 70), at the cost of losing edge anti-aliasing.
When formats are mixed, the atlas is split into two: ``atlas`` (ARGB4444) and ``atlasKeyed``; with ``--atlas-width 0``,
each texture has its own format.
``--preview`` draws the edges of key-colored images hard, the same as on the device.

Atlas
================================================================================

The scaled images are packed into one atlas, whose width is the power of 2 with the smallest area.
A power-of-2 width is also the condition for the fast drawing of RP2040 / RP2350 (``SHAPOGFX2D_RP2_INTERP``).

Margin Reduction
================================================================================

When an image is drawn rotated or scaled, its transparent margins cost time too (about 25 instructions per transparent pixel on x86-64;
about 50 for opaque). To reduce them, each image goes through the following steps. None of them changes where the character appears.

1. **Trimming** (always): Crops to the rectangle enclosing the opaque pixels (α ≥ 9 for ``argb4444``, at or above ``--alpha-threshold`` for
   key-color output).
2. **Rotation** (``--fit-rotate``): Rotates the image to the angle with the smallest bounding rectangle and drops the margin.
   The image is resampled once and gets slightly blurry. Images whose area reduction does not reach ``--fit-min-gain`` are not rotated.
3. **Convex hull** (``--hull``): Outputs a convex polygon of at most ``N`` vertices that holds every opaque pixel as ``hull_<image name>``.
   Drawing scans only its inside. A polygon covering 98% or more of the rectangle would not help and is not output.

For demorig's rgb_chan, the convex hull makes a 320x240 frame 5.5% lighter (8.6% at 640x360, 10% at 2x zoom), and
``--fit-rotate`` reduces the atlas from 338 KB to 296 KB. The effect depends on the shapes of the images.
The comment at the top of the header lists the pixel count after reduction, the number of rotated images, and the number and area of the convex hulls.

Output Structure
================================================================================

.. csv-table::
   :header: "Name", "Contents"

   "``atlasData``, ``atlas``", "Atlas pixel array and ``Texture`` (``tex_<image name>`` with ``--atlas-width 0``)"
   "``attachments_<slot name>``", "Attachment array of the slot"
   "``bones``, ``slots``, ``armature``", "Bones, slots, ``rig::Armature``"
   "``anim_<name>``", "``rig::Animation``. Key arrays (``anim_<name>_bone<i>_rotate`` etc.), timelines, drawing order, and curve tables precede it"
   "``hull_<image name>``", "``int16_t[]``. Vertices (x, y pairs) of the convex polygon enclosing the image's opaque part. Referenced from ``Attachment::hull``"
   "``animations[]``, ``ANIMATION_COUNT``", "Array of pointers to all animations and their count"

Characters that cannot be in identifiers are replaced with ``_``, and duplicate names are numbered. The comment at the top contains the input files, scale, output format,
atlas size, approximate byte count, and a list of warnings. With a library older than the header needs,
compilation stops at a ``static_assert`` on ``rig::FORMAT_VERSION`` ("Reserved for Future Extensions" in :doc:`../gfx2d/rig`).

Unsupported Features
================================================================================

Meshes/FFD, IK, nested armatures, events, slot RGB color transforms, additional rotation turns
(``clockwise`` / ``tweenRotate``), bones that do not inherit rotation or scale, and multiple skins are ignored with a warning.
Non-image displays such as meshes are kept as "attachments that draw nothing".

Choosing Options for Performance
================================================================================

Drawing cost is mostly determined by "number of pixels walked × unit cost per pixel type" (about 25 instructions for transparent, 50 for opaque,
and 70 for semi-transparent on x86-64), plus cache misses when reading the parts from flash.
The numbers are measured on a 320x240 frame of demorig's rgb_chan (scale 0.8, 29 bones, 41 slots).

First, check **whether the textures fit in the cache**. Each part is read once per frame, so
if the total of all parts is larger than the cache in front of flash, everything is re-read from flash every frame,
which matters as much as reducing instruction counts. On M5Stack Tab5 (ESP32-P4, L2 256 KB), 321 KB touched by atlas rows gave
30 fps, and 216 KB with per-image textures gave 42 fps. On CoreS3 (ESP32-S3, 64 KB), neither fits and
there was no change. The ways to reduce the total are ``--scale`` (proportional to area), ``--fit-rotate`` (margins), and ``--atlas-width 0``
(row margins); as a guide, use "pixels" in the comment at the top of the header × 2 bytes.

Suggested combinations:

- ESP32-S3 / ESP32-P4: ``--fit-rotate --atlas-width 0``. Also ``--out-format auto`` if speed takes priority over image quality.
- RP2040 / RP2350: ``--fit-rotate`` with the atlas (default).
- MCUs without a cache, or small characters that can be placed in RAM: ``--atlas-width`` does not affect speed.

The effect and the cost of each option:

``--hull`` (default 8)
--------------------------------------------------------------------------------

Skips scanning transparent pixels: 5.5% fewer instructions per frame (9% at 640x360, 10% at 2x zoom).
It helps more the farther the shapes of the parts are from rectangles (limbs, hair, diagonal things).
The cost is 4 bytes × vertex count of data per attachment and a little computation per row of a part.
On a core without an FPU that can exceed the savings, so measure there (:doc:`../performance_tuning`).

``--fit-rotate``
--------------------------------------------------------------------------------

Drops margins to shrink the atlas (338 KB → 296 KB). With ``--hull``, the drawing time hardly changes (about 1% when zoomed).
Use it for art where elongated parts are drawn diagonally, when you want to fit into flash or cache.

Rotated parts are resampled once and get slightly blurry. This is noticeable at low source resolution, so draw the assets at 2x the
display size and halve ``--scale`` (demorig does this).

``--atlas-width 0``
--------------------------------------------------------------------------------

Eliminates row margins, so that about a third less data is read from flash per frame. The header also gets smaller (296 KB → 227 KB).
It helps when the parts are in flash and their total then fits in the cache:
30 → 42 fps on M5Stack Tab5 (L2 256 KB), no change on CoreS3 (64 KB), where neither fits.

On RP2040 / RP2350, the fast drawing (``SHAPOGFX2D_RP2_INTERP``) is no longer used.

``--out-format auto``
--------------------------------------------------------------------------------

Turns parts without non-edge semi-transparency into key color: 30% fewer instructions per frame (35% at 640x360).
On devices, CoreS3 went from 24 to 27 fps and Tab5 from 42 to 56 fps. demorig uses it.

Key-colored parts lose edge anti-aliasing (α below ``--alpha-threshold`` is transparent, at or above is opaque).
Use it when speed is the top priority and jagged edges are acceptable.

``--out-format rgb565_swapped``
--------------------------------------------------------------------------------

Key color for all parts: 33% fewer instructions per frame.
Semi-transparency cannot be represented, so it is for art without semi-transparent parts.

``--scale``
--------------------------------------------------------------------------------

Flash and cache usage change in proportion to the area. Drawing time is determined by the number of on-screen pixels, so it hardly changes.
Match the scale at which the character is shown 1:1 on screen. Making it slightly smaller to fit the cache is also an option, but it gets coarse when zoomed in.

Example Workflow
================================================================================

The demorig character is built with the following commands (``demo/demorig/make_models.sh`` of sgfx-examples; the paths are of that directory).

.. code-block:: sh

   $SHAPOGFX_PATH/bin/dbones2cpp --scale 0.4 --fit-rotate --out-format auto assets/rgb_chan/rgb_chan_ske.json \
       assets/rgb_chan/Armature_animtion0.dbani app/model/rgb_chan.hpp
   $SHAPOGFX_PATH/bin/dbones2cpp --scale 0.4 --fit-rotate --out-format auto --atlas-width 0 assets/rgb_chan/rgb_chan_ske.json \
       assets/rgb_chan/Armature_animtion0.dbani app/model/rgb_chan_sep.hpp  # M5Stack version

The assets are drawn at 2x the display resolution, and ``--scale 0.4`` brings them to the size of a 480x320 screen.
Since ``--fit-rotate`` resamples from the detailed source art, blurring of rotated parts is not noticeable.

The conversion result can be checked with the ``--preview`` PNGs. The preview is drawn from the converted data, so it matches the poses on the device.
