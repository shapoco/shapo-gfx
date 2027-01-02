svg2cpp: Converting SVG to C++ Code
################################################################################

``bin/svg2cpp`` converts an SVG file into a header containing a set of ``static const`` data, either as a
``vg::Picture`` of :doc:`../gfx2d/vg` (still image) or as a ``rig::Armature`` + ``rig::Animation`` of
:doc:`../gfx2d/rig` (with SMIL animation).

.. code-block:: sh

   python3 -m pip install -r bin/requirements.txt      # Pillow, numpy, fonttools
   bin/svg2cpp logo.svg logo.hpp                        # namespace logo, vg::Picture
   bin/svg2cpp --scale 0.5 --font-dir /usr/share/fonts logo.svg logo.hpp
   bin/svg2cpp --rig --keep head,arm --fps 24 chara.svg chara.hpp
   bin/svg2cpp --dump chara.json chara.svg chara.hpp    # also writes a JSON summary

.. code-block:: cpp

   #include "logo.hpp"
   g.drawPicture(logo::picture);                       // still image

   #include "chara.hpp"                                // animated (rig)
   rig::Instance inst;
   inst.init(chara::armature, mem, sizeof(mem));
   inst.pose(chara::anim_main, rig::frameAt(chara::anim_main, seconds));
   inst.draw(g);
   rig::drawBind(g, chara::armature);                  // bind pose without an instance

The picture's coordinate system is the SVG's pixel size (``width`` / ``height``, or ``viewBox`` if absent) × ``--scale``, with
the origin at the top left.

Options
================================================================================

.. csv-table::
   :header: "Option", "Default", "Description"

   "``--namespace NS``", "From the input name", "Namespace of the generated code (``logo.svg`` → ``logo``)"
   "``--scale S``", "1", "Picture scale"
   "``--picture``", "", "Ignores animations and produces a single ``vg::Picture``"
   "``--rig``", "", "Produces a ``rig::Armature`` and animations (default if there are SMIL elements)"
   "``--keep IDS``", "", "ids of elements to keep as bones (comma-separated). Can be looked up by name with ``boneIndex()``"
   "``--keep-all``", "", "Makes every element with an id a bone"
   "``--fps N``", "30", "Animation frame rate (1 to 255)"
   "``--duration SECONDS``", "Automatic", "Animation length. The default is the common period of the repeating animations, extended to the end of the others (up to 60 seconds)"
   "``--anim-name NAME``", "``main``", "Animation name (``anim_<NAME>``)"
   "``--font FAMILY=PATH``", "", "Font file to use for a font-family (may be repeated). FAMILY ``*`` is a fallback for all families"
   "``--font-dir DIR``", "", "Folder to search for .ttf / .otf by the family name in the name table (may be repeated)"
   "``--text-font EXPR``", "``nullptr``", "C++ expression of the GFXfont used to draw text that cannot be outlined (e.g. ``'&shapoco::gfx2d::ShapoSansP_s12c09a01w02'``). nullptr means the Graphics2D font"
   "``--image-format F``", "``argb4444``", "Image format (``argb4444`` / ``rgb565_swapped`` / ``rgb565`` / ``rgb444`` / ``gray1``)"
   "``--dither D``", "``none``", "Image dithering (``none`` / ``diffusion`` / ``pattern``)"
   "``--dump JSON``", "", "Writes a summary of the conversion result (shapes, bones, slots, timeline key counts) to JSON"
   "``--verbose``", "", "Prints notes about approximations"

Supported SVG
================================================================================

Elements
--------------------------------------------------------------------------------

svg2cpp converts these elements: ``svg`` (``width`` / ``height`` / ``viewBox`` / ``preserveAspectRatio``), ``g``, ``a``,
``path`` (all commands, absolute and relative; arcs are converted to cubic Béziers), ``rect`` (``rx`` / ``ry``), ``circle``, ``ellipse``,
``line``, ``polyline``, ``polygon``, ``image`` (``data:`` URI or a file in the same location as the SVG;
``preserveAspectRatio`` supported; format set by ``--image-format``), ``text`` / ``tspan``, ``defs``, ``use``
(expanded; ``symbol``'s ``viewBox`` when the use has a size), ``switch`` (the first child with a matching ``systemLanguage``),
``linearGradient`` / ``radialGradient`` (``href`` inheritance, ``objectBoundingBox`` and ``userSpaceOnUse``,
``gradientTransform``, ``spreadMethod``, stop-opacity; ``fx`` / ``fy`` are ignored with a warning),
``clipPath`` (a single ``rect`` only; ``clipPathUnits`` supported; if rotated, its bounding rectangle is used with a warning).

Styles
--------------------------------------------------------------------------------

svg2cpp understands presentation attributes, the ``style`` attribute, ``<style>`` (type, class, id, ``*``, comma, and descendant selectors;
specificity and last-wins; other selectors are dropped with a warning), inheritance, ``currentColor`` (``SHAPE_*_CURRENT_COLOR`` flags),
CSS color notations in general, units (px, pt, mm, cm, in, pc, %), ``fill-rule``, ``stroke-linecap`` / ``linejoin`` /
``miterlimit``, static ``stroke-dasharray`` / ``dashoffset`` (the path is cut along its length into a subpath per dash),
and ``visibility`` / ``display``. A group's ``opacity`` is applied to the brushes of its descendants (an approximation that differs from SVG
where they overlap; noted in the header comment).

Text
--------------------------------------------------------------------------------

If the family is found via ``--font`` / ``--font-dir``, it is outlined with fontTools, and one ``text`` element
becomes one path (``x`` / ``y`` lists, ``dx`` / ``dy``, ``text-anchor``, ``letter-spacing``, the ``kern``
table). If not found, it becomes a ``vg::Text`` (drawn with the ``--text-font`` bitmap font) with a warning.

Unsupported
--------------------------------------------------------------------------------

These are ignored with a warning: ``mask``, ``pattern`` (fill becomes none), ``filter``, ``marker``, ``foreignObject``,
``textPath``, images in SVG format, unknown elements.

Animation (Rig Mode)
================================================================================

An SVG with ``animate``, ``set``, ``animateTransform``, or ``animateMotion`` makes the animated elements
(and the elements leading to them, ``--keep`` ids, and with ``--keep-all`` all elements with an id) into bones, and groups the remaining static parts
into as few slots as possible (one slot per run of consecutive static siblings; the first
run under a parent takes the parent's name, e.g. ``root``). Bone names are the element ids.

Transforms
--------------------------------------------------------------------------------

An element's static ``transform`` becomes one bone (``<id>_base`` when animated bones follow). Any affine matrix is
decomposed exactly into the rig's rotation, skew, and scale (the scale is kept within the Q12 range; a warning is issued if exceeded).

Each ``animateTransform`` adds one bone whose bind pose is the identity matrix, with the values themselves as keys
(an ``additive="sum"`` chain is represented as is; ``replace`` uses one static term of the same type as the base value and
drops the others with a warning): ``_translate``, ``_scale``, ``_pivot`` + ``_rotate`` (+ ``_unpivot``) for rotation with a center,
``_skewX`` / ``_skewY`` (approximated by ROTATE + SCALE keys). ``animateMotion`` becomes a ``_motion`` bone,
sampled per frame along the path (``keyPoints`` / ``keyTimes`` / ``calcMode``; straight segments are merged into one key),
and ``rotate`` auto / auto-reverse / angle become ROTATE keys. The last bone in the chain carries the element's name.

Attributes
--------------------------------------------------------------------------------

Animations of ``x`` / ``y`` / ``cx`` / ``cy`` become TRANSLATE keys on a position bone (``<id>_pos``, or ``<id>`` if there is no other bone),
and ``r`` / ``rx`` / ``ry`` / ``width`` / ``height`` become SCALE keys relative to the base size
(with a warning, since the stroke is scaled too).

``opacity`` (including ``fill-opacity`` / ``stroke-opacity`` reaching shapes) becomes ALPHA keys; ``fill`` / ``stroke`` / ``color``
colors put ``SHAPE_*_CURRENT_COLOR`` on the shapes and use the slot's COLOR timeline (one color per slot);
``stroke-width`` puts ``SHAPE_STROKE_CURRENT_WIDTH`` on the shapes and uses the slot's STROKE_WIDTH timeline
(one per slot; if a size animation of the same element has become the bone's scale, the keys are divided by that scale, sampled per frame,
and straight segments are merged, so that the drawn width matches the SVG);
``visibility`` / ``display`` become ATTACHMENT keys (0 / -1).

Timing
--------------------------------------------------------------------------------

svg2cpp reads ``begin`` (offset only; event triggers are dropped with a warning), ``dur``, ``repeatCount`` / ``repeatDur``,
``fill`` (``remove`` returns to the base value with a STEP key at the end frame), ``calcMode`` (discrete as STEP keys, linear,
paced, spline with ``keySplines`` as 17-point curve tables), ``keyTimes``, ``values`` / ``from`` / ``to`` / ``by``
and ``additive``. ``end``, ``min`` / ``max``, ``accumulate``, and animations of ``d`` / ``points`` / ``transform``
(by ``animate``) / line endpoints are dropped with a warning.

Keys are rounded to ``--fps`` frames (within half a frame), each timeline starts at the base value at frame 0, and repetitions are
expanded to the ``--duration`` length. Rotations are split so that the interval between keys is at most 1/4 turn, so that shortest-path interpolation does not break.

Images, clips and features
--------------------------------------------------------------------------------

Images directly under an element that becomes a bone, or images that are animated, become IMAGE attachments with a dedicated texture.
A slot's clip is the rectangle of the innermost ``clip-path``, in the coordinate system of that element's bone.

The armature's ``features`` are ``FEATURE_SLOT_COLOR`` (plus ``FEATURE_STROKE_WIDTH`` if there are stroke width
animations), and the header requires ``rig::FORMAT_VERSION >= 3``.

Output Structure
================================================================================

.. csv-table::
   :header: "Name", "Contents"

   "``path<i>Ops``, ``path<i>Coords``, ``path<i>``", "Path op sequence, coordinate sequence, ``vg::Path`` (fill rule, control point bounds)"
   "``stops<i>``, ``gradient<i>`` (``gradient<i>s`` for strokes)", "Gradient stop array and ``vg::Gradient`` (identical stop arrays are shared)"
   "``clip<i>``, ``text<i>``, ``img<i>Data`` / ``img<i>``", "Clip rectangle, ``vg::Text``, image pixel array and ``Texture`` (identical images are shared)"
   "``shapes[]``, ``picture``", "Shape array and ``vg::Picture`` (picture mode)"
   "``picture_<slot name>`` and its ``path_<slot name>_<i>`` etc.", "Picture of each VECTOR attachment (rig mode)"
   "``attachments_<slot name>``, ``clip_<slot name>``", "Attachment array and clip rectangle of the slot"
   "``bones``, ``slots``, ``armature``", "Bones, slots, ``rig::Armature``"
   "``anim_<name>``, ``animations[]``, ``ANIMATION_COUNT``", "``rig::Animation`` (key arrays, timelines, and curve tables precede it) and its pointer array"

Constants ``OP_MOVE`` to ``OP_CLOSE`` are defined in the namespace and used in the op sequences. Names that cannot be identifiers are replaced
with ``_`` (the ``name`` strings stay as the SVG ids). The comment at the top contains the input file, the options used, a note on group
opacity, and a list of warnings.

Limitations
================================================================================

255 each of bones, slots, and timelines, 253 curve tables, 65535 frames, 65535 ops per path, 255 stops,
and 8 levels of ``use`` nesting. Approximations: group opacity, rounding of key times to frames, interpolation of nested opacity products and
skew (piecewise linear), circles as 4 cubic Béziers, and quantization of angles (1/65536 turn) and scale factors (Q12).

Complex illustrations are not suited to drawing on embedded systems (which is also why bones and slots are limited to 255).
Icons, gauges, and small characters are the intended use.
