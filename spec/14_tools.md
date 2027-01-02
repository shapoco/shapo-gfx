# Tools

Python 3 scripts (dependencies in `bin/requirements.txt`; also runnable with `uv run`
thanks to inline metadata). `shapogfx_imgconv.py` is the shared image conversion
module.

## img2cpp

```
bin/img2cpp [-f FORMAT] [-d DITHER] [--in-key COLOR] [--out-key COLOR] [--alpha-threshold N] [--name N] [--namespace NS] [--resize WxH] [--pot] [--compress] [--compress-level N] input output.hpp
```

Emits an aligned `static const` pixel array and a `static const gfx2d::Texture`.
Formats rgb565_swapped (default), rgb565, argb4444, rgb444, gray1; dithering none / diffusion /
pattern; `--in-key` (alias `-k` / `--key-color`) makes a key color of the input transparent;
`--pot` resizes to a power of two. `--out-key` (rgb565_swapped, rgb565 and rgb444 only) turns
the alpha into a color key: pixels with alpha below `--alpha-threshold` (default 128) get the
key color, opaque pixels that would equal it once quantized get the LSB of their blue flipped,
the transparent pixels take no part in the dithering, and the header also defines
`static constexpr gfx2d::Color <name>KeyColor` (0xFFRRGGBB) for `Graphics2D::setColorKey()`.
Without it the alpha is dropped by the formats that have none.
Pixels are quantized with rounding; the memory layout matches `pixel.hpp`
(RGB444 is emitted as bytes; RGB565, ARGB4444 and RGB565_SWAPPED as `uint16_t` values,
the last with their bytes already swapped, which the compiler lays out in the
target's byte order so that each format holds its definition on any CPU).
`--compress` emits a byte array with the raw DEFLATE stream of the same pixel memory
(little-endian 16-bit pixels; zlib at `--compress-level`, 0 .. 9, default 9, where 0
gives stored blocks) and a `static const gfx2d::CompressedTexture` instead of the
`Texture` (see [Compressed images](03_basic_types.md#compressed-images-compressedhpp-inflatecpp)),
and prints the two sizes. A byte-oriented LZ (LZ4-like) left ten ray-traced 480 x 480
backgrounds at 51 to 62% of their size where DEFLATE reached 18 to 42%, and PNG-style row
filters before DEFLATE did not make them smaller.

## font2cpp

```
bin/font2cpp --size N [--size M ...] [--name BASE] [--namespace NS] [--bpp 1|2|4|8]
             [--chars TEXT] [--chars-from FILE_OR_PATTERN ...] [--range R ...] [--no-ascii]
             [--compress] [--no-kerning] [--lv-font-conv CMD] input.ttf output.hpp
```

Converts a TrueType / OpenType font into one header of LVGL bitmap fonts by running
lv_font_conv (`lv_font_conv` on the path, else `npx --yes lv_font_conv`, or the
command given with `--lv-font-conv`; Node.js is therefore required). One font is
generated per `--size` (pixels) and named `<BASE><size>` (`BASE` defaults to the file
name in CamelCase) in namespace `NS` (default `fonts`). The characters are ASCII
(unless `--no-ascii`) plus those of `--chars`, of the files of `--chars-from` (UTF-8
text or source files; a quoted glob pattern is expanded by the tool, so the set can
follow the string literals of the application) and the `--range`s (lv_font_conv
syntax, `0x3040-0x309F`); characters the font has no glyph for are reported and left
out. `--bpp` defaults to 4; `--compress` keeps lv_font_conv's RLE (needs
`SHAPOGFX2D_LVGL_FONT_COMPRESSED` and an arena to draw), otherwise the bitmaps are
plain; `--no-kerning` drops the kerning tables.

The header includes `shapoco/gfx2d/lv_font_conv.h`, wraps the tables of each font
into `namespace NS { namespace <name>_data { ... } }` with `static` turned into
`inline` and defines `inline const shapoco::gfx2d::lv_font_t &NS::<name>`, so it can
be included from any number of translation units of a program (one copy is linked)
and several fonts never collide; the generated code is wrapped in a pragma that
silences `-Wmissing-field-initializers`. `setFont(&fonts::<name>)` takes it.

## gltf2cpp

```
bin/gltf2cpp [--namespace NS] [--vertex-format float|packed] [--texformat auto|...] [--dither D] [--key-color C] [--max-texture-size N] [--no-resize-pot]
             [--max-influences N] [--rotation-tolerance DEG] [--translation-tolerance U] [--scale-tolerance S] [--anim-rate R] [--no-optimize] [--clusters N] input.gltf|glb output.hpp
```

Emits, inside a namespace named after the file, `tex<i>` textures, `mat<i>` (and
`mat<i>Vc` for primitives with vertex colors) materials, `mesh<i>Prim<j>Vertices` /
`...Indices` / `mesh<i>`, `node_<name>` (or `node<i>`) nodes in child-first order,
`scene<i>` and a `scene` alias for the default scene, plus `node_<name>Trs`
(`NodeTRS`) for nodes given as TRS, the table `nodes` of every node in glTF
order that the scenes point to, a `static_assert` on `MODEL_FORMAT_VERSION` (>= 1,
or >= 3 when the model has normal maps or tangents) and the reserved members
written as 0. Vertex attributes are
interleaved into `Vertex`, or into the 16-byte `PackedVertex` with
`--vertex-format packed` (positions quantized over the primitive's bounding box,
whose scale is written with six significant digits, in exponent form when it is small;
texture coordinates outside -32..32 are clamped with a warning); missing normals
are generated by accumulating face normals; COLOR_0 becomes `Vertex::color` and sets `VERTEX_COLOR` on a material copy;
a material's `normalTexture` becomes a texture and `Material::normalMap` (a `scale`
other than 1 is warned about and not applied), and `TANGENT` becomes
`<prefix>Tangents` (`PackedTangent`) on the vertex buffer; a primitive of a
normal-mapped material without `TANGENT` but with uv gets tangents generated from its
uv (per-triangle tangents accumulated per vertex, made orthogonal to the normal);
node TRS is composed into the column-major matrix on the tool side. Textures are
resized to a power of two (with a warning) unless `--no-resize-pot`; `auto` picks
ARGB4444 when the image or the material's alpha mode needs alpha.
glTF point and line modes map to `POINTS` / `LINES` / `LINE_LOOP` / `LINE_STRIP` (no
normals are generated for them). Oversized index ranges and out-of-range indices are
reported and skipped, so the generated data always satisfies the renderer's invariants.
All glTF primitive modes are supported.

Unless `--no-optimize` is given, vertices whose generated data is equal (weights and
tangents included) are merged, and the vertices are numbered in the order of use, so that the
renderer's direct-mapped vertex cache (counted with 64 entries) computes fewer of them.
The triangles of `TRIANGLES` primitives are also reordered (greedily, those sharing the
most recent vertices first), except where their order shows: a material that blends or an ARGB4444
texture. The file's order stays where neither saves a computed vertex. The tool prints
the number of vertices computed before and after.

`--clusters N` (8..1024, not with `--no-optimize`) writes `<prefix>Clusters`
([`MeshCluster`](09_scene_construction.md#clusters)) for the primitives whose triangles
may be reordered and that are not skinned; the header then needs `MODEL_FORMAT_VERSION`
>= 5. Groups of up to N triangles are grown from neighbor to neighbor (triangles that
share a position), by the distance from the middle of the group and the direction they
face; pieces of fewer than N / 4 join a group close by, which may then hold up to 5N / 4.
The triangles of a group are ordered for the vertex cache as above. The bounds are
computed from the positions the renderer uses (dequantized with `--vertex-format packed`)
and rounded up; a group with a degenerate triangle or one that faces more than about 87
degrees away from the axis gets no cone. Without the option the output is as before.

Skins and animations (see [3D skeletal animation](13_3d_skeletal_animation.md)):

- A skinned primitive's `JOINTS_0` / `WEIGHTS_0` (and `_1`) become
  `<prefix>Weights` (`SkinVertex`) on its vertex buffer: per vertex the heaviest
  joints, at most `--max-influences` (1..4, default 4), with weights out of 255 that
  add up to 255 (the remainder of the rounding goes to the largest fractions), the
  largest first. A skin becomes `skin<i>` (`Skin`: its joints as indices into
  `nodes`, `skin<i>InverseBind`) and the node of the mesh points to it
  (`Node::skin`); the header then needs `MODEL_FORMAT_VERSION` >= 4. A model without
  skins is generated as before.
- Every node gets a constant `NODE_<NAME>`, its index in `nodes`.
- An animation becomes `anim_<name>` (`rig::Animation`), listed in `animations[]`
  with `ANIMATION_COUNT` and `ANIM_<NAME>` (its index); the header includes
  `gfx3d/rig.hpp` and `static_assert`s on `rig::FORMAT_VERSION`. Its rate is the
  smallest of 24, 25, 30, 48, 50, 60, 100, 120 and 1000 ticks per second that puts
  every key within 1 ms of a tick (or `--anim-rate`), lowered with a warning when
  the last key would not fit 16 bits; its `signature` is the scene's.
- CUBICSPLINE channels are resampled at every tick into LINEAR keys. Keys are then
  dropped where the linear interpolation of the ones kept (nlerp for rotations)
  stays within the tolerance of every key dropped: `--rotation-tolerance` degrees
  (0.25), `--translation-tolerance` units (1/1000 of the largest mesh) and
  `--scale-tolerance` (0.001). A channel that holds the node's own value all along
  is left out; one that holds a single value keeps one key. Rotations are stored as
  `Quat16`, translations and scales as `vec3f`.
- Morph targets and their `weights` channels are dropped with a warning, and so is
  a channel of a node given as a matrix.
- The tool prints how many keys it kept (the cat of the rig3d sample: 1750 of 4712,
  about 92 KB in all with its texture).

## dbones2cpp

```
bin/dbones2cpp [--namespace NS] [--armature A] [--skin S] [--scale S] [--anim-scale auto|S] [--in-key COLOR] [--out-format argb4444|rgb565_swapped|rgb565|auto] [--auto-alpha PERCENT] [--out-key COLOR] [--alpha-threshold N] [--dither D] [--atlas-width auto|N|0] [--texture-dir DIR] [--fit-rotate] [--fit-min-gain PERCENT] [--hull N] [--preview FRAMES] [--dump-pose FRAMES] input_ske.json [extra.dbani ...] output.hpp
```

Defaults: `--namespace` the input name without `_ske`, `--out-format argb4444`,
`--out-key #FF00FF`, `--hull 8` (3..16, or 0 for none).

Converts a DragonBones 5.x armature for `rig` (`shapogfx_dbones.py` is its core,
shared with the tests). The header `static_assert`s `rig::FORMAT_VERSION >= 3`
(the members it initializes) and writes the members reserved for later features
as unused (`flags` 0, `AttachmentKind::IMAGE` with `ext` nullptr, tint 255, 255,
255, no slot clip, stroke width 0, `turns` 0, `features` 0). It reads the 5.0 (one `frame` timeline per bone with every
channel) and 5.5 (`translateFrame` / `rotateFrame` / `scaleFrame`, `displayFrame`,
`colorFrame`) animation formats, `zOrder` timelines, and the images from the
`<name>_texture/` folder or a `<name>_tex.json` atlas (trimmed and rotated
sub-textures). Bones are sorted parents first, slots by `z`. Channels whose keys
all equal the bind pose are dropped; curves (`curve` bezier arrays, single or
piecewise, and `tweenEasing`) become deduplicated 17-sample Q14 tables. `--scale`
resizes the images (premultiplied Lanczos) and every position; `.dbani` files add
animations of the same armature (same bone and slot names), their positions scaled
by `--anim-scale` (auto: the median ratio of the bone lengths). Transparency is
split into input (the images' alpha, or `--in-key`) and output: ARGB4444, or
RGB565 with pixels below `--alpha-threshold` in `--out-key` (opaque pixels that
quantize to the key get their blue LSB flipped) and `Armature::colorKeyEnabled`,
or `auto`, which decides per image: the translucent pixels (alpha 1..14 after
4-bit quantization) next to a transparent one are an antialiased edge, which a
key threshold merely hardens, while those away from any are meant to show
through, so an image with more than `--auto-alpha` (5%) of the latter among its
visible pixels stays ARGB4444 and the rest become RGB565_SWAPPED with the key
(rgb_chan: 9 parts stay ARGB4444 against 33 keyed; demorig uses it). Keyed images are
drawn by copies instead of blends -- a rotated pixel costs about 20 instructions
whether transparent or opaque, against 25 / 50 / 70 for ARGB4444 -- which took
the rgb_chan frame from 3.90 to 2.73 million instructions at 320 x 240 (-30%)
and from 7.60 to 4.96 million at 640 x 360, at the price of hard edges on those
parts. Mixed formats go into two atlases (`atlas` ARGB4444, `atlasKeyed`) or
into per-image textures of their own format; `Instance::draw()` sets the key
for the keyed textures only, and `--preview` draws keyed images with their
edges hardened as the device will.

Each image is fitted before packing: its transparent margin (pixels below the
opaque threshold: alpha 9, the least that ARGB4444 keeps, or `--alpha-threshold`
for the keyed formats) is trimmed, the attachment's `local` taking up the offset;
with `--fit-rotate` an image is also turned so that the smallest-area bounding
rectangle of its opaque pixels' convex hull (rotating calipers) is upright, when
that saves at least `--fit-min-gain` (3%) of the area -- one bicubic resampling
from the original image with the scale folded in, premultiplied, stray pixels
farther than one pixel from a quarter-opaque one stripped, and the turn folded
into `local` -- so that a limb drawn diagonally no longer carries its empty
corners; and the convex hull of what remains is simplified to at most `--hull`
vertices (8; 0 for none) by replacing edges with the meeting point of their
neighbors, least added area first, rounded outward to integers and verified to
hold every opaque pixel, then emitted as `hull_<image>` and referenced by the
attachments (dropped where it would enclose over 98% of the rectangle). The
images are shelf-packed into one atlas whose width (a power of two, 64..2048)
gives the smallest area, so the stride is a power of two (RP2 interpolator path);
`--atlas-width 0` emits one texture per image, which has no row padding: when the
images live in flash behind a cache, a frame touches a third fewer cache lines
(rgb_chan: 3464 lines of 64 bytes against 5133), which is what took the Tab5
from 30 to 42 fps (its 256 KB L2 holds the dense textures, not the atlas) and
changed nothing on the CoreS3 (64 KB: neither fits); the atlas keeps the RP2
interpolator path. The measured costs of the options on the rgb_chan frame
(320 x 240, x86-64): the hulls -5.5%, `--fit-rotate` mostly flash (-13%),
`--out-format auto` -30% (the parts that are only translucent along their edges
are copied with a key instead of blended, and lose that antialiasing; all keyed
would be -33% and lose the translucent parts), `--scale` flash and cache
footprint only (the drawn pixels are the screen's). Output: `atlasData` / `atlas`,
`hull_<image>`, `attachments_<slot>`, `bones`, `slots`, `armature`, per animation
`anim_<name>_curves`, key arrays, timelines, draw orders and `anim_<name>`, then
`animations[]` and `ANIMATION_COUNT`. `--preview` renders poses of the first
animation from the converted data to PNG, `--dump-pose` writes the poses of every
animation as JSON. Unsupported features are listed in the header's comment.

## svg2cpp

```
bin/svg2cpp [--namespace NS] [--scale S] [--picture | --rig] [--keep IDS] [--keep-all] [--fps N] [--duration SECONDS] [--anim-name NAME] [--font FAMILY=PATH ...] [--font-dir DIR ...] [--text-font EXPR] [--image-format F] [--dither D] [--dump JSON] [--verbose] input.svg output.hpp
```

Defaults: `--fps 30` (1..255), `--anim-name main`, `--text-font nullptr`,
`--image-format argb4444`; `--font *=PATH` is the fallback for any family.

Converts an SVG file for `vg` and `rig` (`shapogfx_svg.py` is its core; it
imports the curve tables, angle / Q12 conversion, signature and emitting
helpers of `shapogfx_dbones.py`, and `shapogfx_imgconv.py` for images). A
static SVG (or `--picture`) becomes one `vg::Picture` named `picture`: the tree
is flattened, every drawable leaf a `vg::Shape` whose `transform` is its CTM
relative to the root, the path in the leaf's own user space (so stroke widths
are right under non-uniform scales), with `path<i>Ops` / `path<i>Coords` /
`path<i>`, `stops<i>` / `gradient<i>` (`gradient<i>s` for strokes; stop arrays
deduplicated), `clip<i>` (`RectF`), `text<i>` (`vg::Text`), `img<i>Data` /
`img<i>` (textures, deduplicated by content), `shapes[]` and `picture` (bounds
= the SVG's pixel size x `--scale`). The header `static_assert`s
`vg::FORMAT_VERSION >= 1`, defines `OP_MOVE` .. `OP_CLOSE` inside the
namespace for the op arrays, and lists the options and every warning in its
comment. Supported: `svg` (width / height / viewBox / preserveAspectRatio),
`g`, `a`, `path` (every command, absolute and relative; arcs become cubics),
`rect` (`rx` / `ry`), `circle`, `ellipse`, `line`, `polyline`, `polygon`,
`image` (`data:` URIs or files next to the SVG, `preserveAspectRatio`;
`--image-format` / `--dither` as img2cpp), `text` / `tspan` (outlined with
fontTools when `--font` / `--font-dir` finds the family: `x` / `y` lists, `dx` /
`dy`, `text-anchor`, `letter-spacing`, `kern` table; else a `vg::Text` drawn
with the bitmap font of `--text-font`, a `const GFXfont *` or `const lv_font_t *`
expression, with a warning), `defs`, `use` (expanded;
`symbol` with a viewBox when the use has a size), `switch` (the first child whose
`systemLanguage` fits), `linearGradient` / `radialGradient` (`href` inheritance,
`objectBoundingBox` and `userSpaceOnUse`, `gradientTransform`, `spreadMethod`,
stop opacity; `fx` / `fy` warned and ignored), `clipPath` holding one `rect`
(`clipPathUnits` too; a turned clip becomes its bounding box with a warning),
presentation attributes, `style` attributes and `<style>` sheets (type, class,
id, `*`, comma and descendant selectors; specificity, later rules win; other
selectors are dropped with a warning), inheritance, `currentColor` (the
`SHAPE_*_CURRENT_COLOR` flags), CSS colors in every notation, units (px, pt, mm,
cm, in, pc, %), `fill-rule`, `stroke-linecap` / `linejoin` / `miterlimit`,
`stroke-dasharray` / `dashoffset` (static: the path is cut along its length into
dash subpaths, closed subpaths as open ones), `visibility` / `display`. The
`opacity` of a group is multiplied into the brushes of its descendants (an
approximation where they overlap, noted in the header). Warned and skipped:
`mask`, `pattern` (the fill becomes none), `filter`, `marker`, `foreignObject`,
`textPath`, SVG images, unknown elements.

### Animated SVG

An SVG with SMIL animation (`animate`, `set`, `animateTransform`,
`animateMotion`; or `--rig`) becomes a `rig::Armature` (`armature`, `bones[]`,
`slots[]`, `attachments_<slot>[]`, a `picture_<slot>` per VECTOR attachment with
its `path_<slot>_<i>` .. objects, `clip_<slot>`) and one `rig::Animation`
(`anim_<name>`, `animations[]`, `ANIMATION_COUNT`) in the layout of dbones2cpp,
asserting `rig::FORMAT_VERSION >= 3` with `features = FEATURE_SLOT_COLOR`, plus
`FEATURE_STROKE_WIDTH` when a stroke width is animated.
Elements with animation (and those on the way to them, `--keep` ids and, with
`--keep-all`, every element with an id) become bones named after their ids: one
bone for the element's static transform (`<id>_base` when animated bones
follow; any affine matrix is decomposed exactly into the rig's rotation / skew /
scale parameters, scales clamped to the Q12 range with a warning), then one
bone per `animateTransform` with an identity bind pose and the full values as
keys (`additive="sum"` chains are therefore automatic; `replace` keeps a static
item of the same type as the base value and drops anything else with a
warning): `_translate`, `_scale`, `_pivot` + `_rotate` (+ `_unpivot`) for a
rotation about a center (a constant center folds the `-cx, -cy` into the
children), `_skewX` / `_skewY` (ROTATE + SCALE keys, an approximation), and a
`_motion` bone per `animateMotion` (sampled per frame along the path with
`keyPoints` / `keyTimes` / `calcMode`, straight runs merged, `rotate`
auto / auto-reverse / angle → ROTATE keys); the last bone of the chain takes
the element's name. Animated `x` / `y` / `cx` / `cy` go to a position bone
(`<id>_pos`, or `<id>` when there is no other) as TRANSLATE keys; `r` / `rx` /
`ry` / `width` / `height` as SCALE keys relative to a reference size (the base,
or the largest value when the base is 0 or the growth exceeds 8 x; the stroke
scales too, warned). `opacity` (and `fill-opacity` / `stroke-opacity` reaching a
shape) → ALPHA keys, products of nested animated opacities sampled at the
union of their keys; `fill` / `stroke` / `color` → the shape flagged
`SHAPE_*_CURRENT_COLOR`, the slot's color set to the base and a COLOR timeline
(one animated color per slot; others warned); `stroke-width` → the shape flagged
`SHAPE_STROKE_CURRENT_WIDTH`, `Slot::strokeWidth` the base and a STROKE_WIDTH
timeline (one per slot), its keys divided by the scale of a size animation of the
same element (sampled per frame while either moves, straight runs merged) so that
the drawn width stays what SVG shows; `visibility` / `display` → ATTACHMENT keys
(0 / -1). Static subtrees collapse into one slot with one
VECTOR attachment holding all their shapes (one slot per run of consecutive
static siblings; the first run under a kept container is named after it, e.g.
`root`), so bones and slots stay few (255 each; errors beyond). Images directly
under a kept container or animated become IMAGE attachments with a texture of
their own. Slot clips come from the innermost `clip-path` rectangle, in the
space of the clipped element's bone. Timing: `begin` (offsets only; event
begins drop the animation with a warning), `dur`, `repeatCount` / `repeatDur`,
`fill` (`remove` returns to the base value with a STEP key on the end frame,
which the key search of `pose()` honors), `calcMode` (discrete → STEP keys,
linear, paced, spline with `keySplines` as 17-sample curve tables), `keyTimes`,
`values` / `from` / `to` / `by`, `additive` (sum: the values added at the union
of key times; replace: the later active one wins); `end`, `min` / `max`,
`accumulate` and animations of `d`, `points`, `transform` via `animate` and line
end points are warned and dropped. Keys are placed at
`--fps` frames (rounding within half a frame), every timeline starts at frame 0
with the base value, repeats are unrolled over the document duration
(`--duration`, or the common period of the repeating animations extended to the
end of the others, 1 frame when nothing animates, at most 60 s with a warning),
and rotations are split into keys at most a quarter turn apart so that the
shortest-way interpolation of the rig stays right. `--dump` writes a JSON
summary (shapes with their kinds, flags, brushes and first ops, or the bones,
slots and key counts per timeline) for checking a conversion without compiling.
Limits: 255 bones, slots and timelines, 253 curves, 65535 frames and ops per
path, 255 stops, `use` nesting 8 deep.

## envmap2equirect

```
bin/envmap2equirect [--size WxH] input output
```

Converts a picture of an environment map in the projection of version 1.31 and older
(square, a disc) to the equirectangular one (see
[Environment mapping](09_scene_construction.md#environment-mapping)). The output is a
picture again, for img2cpp. Each texel is the mean of 4 x 4 bilinear samples. The default
size is twice as wide and half as high as the input: as many texels. It goes when
`SHAPOGFX3D_ENV_MAP_DISC` does.
