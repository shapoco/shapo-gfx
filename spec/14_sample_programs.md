# Sample programs

The samples are 480x320 (shader3d 360x480) and render into an RGB565_SWAPPED buffer. Their scenes are
`example/common/<name>/` (ShapoGFX only), shared with the builds for devices. Each has a
WASM entry point (`<name>_init`, `<name>_frame`, `<name>_get_fb`, `<name>_get_width`,
`<name>_get_height`, and where the demo takes them `<name>_set_screen(w, h)` for
`?screen=WxH` and `<name>_pointer_down` / `_move` / `_up`) driven by
`docs/viewer.js`, and a native `main()` that writes a frame (grassland3d: a
series) as PPM. The WASM binaries are committed so that `docs/` can be
served as a static site.

## WASM and native samples

### `example/wasm/demo2d/`

Scene: `example/common/demo2d/`. Exercises the `Graphics2D` API only (no reference to
`gfx3d`): a scrolling ellipse pattern, filled and outlined polygon stars, ARGB4444
sprites with alpha and additive blending, GRAY1 bitmaps with and without a
background color, an RGB444 off-screen surface drawn with a second `Graphics2D` and
blitted (whole and partial), rounded rectangles, circles, ellipses, triangles, lines,
pixels, clipping and text in several fonts including measurement and text enlarged
by a transform, a pie chart (`fillSector`) and a progress ring (`fillCircleRingSector`),
a partial copy of the panel with its background keyed out (color key), and the
panel scaled, mirrored and rotated (with a frame and a caption turning with it,
under `pushState()`) next to a squashed, spinning sprite. It runs with an arena of
4 KB. `sceneInit(w, h)` picks one of two layouts: the 480 x 320 one, and a compact
one for 320 x 240 (smaller groups, no mirrored thumbnail, a few overlapping a
little). `sceneUpdate(t)` moves the balls and draws the off-screen panel once per
frame; `sceneDraw(g, bandY)` only reads the scene and draws any band of rows (the
band's translation is the base of the transform, and the clip rectangle of the
striped viewport moves with it), so two cores can draw one frame. The native build
takes the size and a band count on the command line.
### `example/wasm/demo3d/`

Scenes: `example/common/demo3d/`, built with `SHAPOGFX3D_SHADER=1`. The screen is used
in landscape (480 x 320 in the browser, `?screen=WxH` for another size that is wider
than high). `demo3d::Demo` shows its scenes for 20 seconds each, one after the other; a
showing fades in from white and out to white (0.6 s each), and a click or a touch
starts the fade to the next one at once. Each round of the scenes shows another
camera move ("take") of each. The frame rate stands at the bottom left in
letters about a tenth of the screen's height, and at the bottom right, in letters
half as high, two lines of the renderer's statistics (arena in use and its size;
triangles and the most spans on a row), white with a translucent dark outline of one
pixel (`setTextOutline()`, `OutlineShape::CROSS`). The logo (`assets/2d/watermark_dark_100.png`,
`model/watermark.hpp`) is added to the picture at the top left. Any band of rows can be
drawn, with a render context per core. The renderer's arena is 128 KB
(`Demo::ARENA_BYTES`), with room for 256 spans per row.

A scene is a class (`scene.hpp`: `start(width, height, take)` and `build(renderer,
t)`) with a model of its own: a glTF file and its textures, written by a Python script
in `assets/3d/<scene>/` and converted with `gltf2cpp --vertex-format packed` into
`example/common/demo3d/model/<scene>.hpp` (`make model` in `example/wasm/demo3d/`), so
that meshes and textures are constant data that a device keeps in flash. What a
picture would be large for is painted by span shaders instead. Only the scene shown
is alive: the scenes share one block of static storage, and each is constructed anew
there when it is shown (all of them at once left the RP2350 too little heap for its
strips).

#### Plant by the window

An umbrella plant in a terracotta pot on the sill of a white wooden window, between
lace curtains that a breeze moves, the garden beyond out of focus, drops of water
glittering on the leaves; the camera pans slowly (three takes). About 580 triangles
and lines, 41 KB of constant data (11 KB of it the lace) and 56 KB of the arena.

- Garden: a 64 x 32 texture on three large quads, enlarged by a span shader that
  blends the texels every 8 pixels and dithers; spots of light out of focus are
  additive hexagons, in the same depth-sorted layer as the room, so that the garden
  costs nothing where the room hides it.
- Sill: the sun and the shadows of the frame's bars, of the pot (a capsule) and of the
  groups of leaves (round blots that move with them) are formulas of the place on the
  sill, which the texture coordinates carry (`ShaderFlags::UV`); evaluated every 8
  pixels in fixed columns, and for every pixel where that crosses the edge of a shadow.
- Pot: the vertex shader sends the light and the texture coordinates as the three
  channels of the color, so its triangles are stored as plain shaded ones, and the
  span shader looks the clay up.
- Leaves: lit from both sides by a vertex shader alone (the sun on the lit side, the
  light that comes through on the other, a ramp of greens, a gloss for the sun's and
  the sky's image), one strip of four triangles per leaflet, drawn by the standard
  spans: there are many and they are small. The midrib is a line per leaflet (three
  segments, unlit), in one of 16 materials chosen by the light the scene computes for
  the leaflet's middle. The breeze is 1/f noise (five octaves of value noise of equal
  amplitude, periods of 16 s to 1 s); it reaches each stalk at its own time and pushes
  it by the square of its speed, and the stalks swing and the leaflets flutter more the
  stronger they are pushed.
- Drops: one leaflet in three or so has one or two, each a billboard over the leaflet
  (`VertexOut::viewOffset`, brought forward by its radius so that its own leaflet does not
  cut it) drawn with `BlendMode::ADD` by a span shader (`ShaderFlags::UV`): a small glass
  ball, coarsely, with a ring that is lightest at the edge, the sun's image up and to the
  right with a glow around it, moved by the half vector that the vertex shader sends in
  the color, and the light gathered opposite; the rest of the square lets the leaf
  through. Two in five drops glint now and then: additive four-pointed
  stars that face the viewer (`VertexOut::viewOffset`), put in the last layer above
  everything (the scene makes the leaflets' matrices itself to know where).
- Lace: two sheets of 3 x 4 quads that a vertex shader blows into the room, in a layer
  without depth after everything else. The span shader blends white over what is
  behind by the density of a 128 x 128 picture of the lace times a table of the
  pleats, and reads the picture from a copy of 64 or 32 texels where the cloth is
  far away. The picture is no texture but an array of 4 bits a texel that the shader
  reads by the coordinates of an untextured material (`ShaderFlags::UV`): 11 KB for
  the three, where an ARGB4444 texture took 64 KB, and on the CYD a fifth less time.
- Wall and frame are the model's own materials (wallpaper texture, vertex colors);
  dust in the sunlight is additive points.

#### Snowy mountain

Standing on a glacier in a wide U-shaped valley that winds away out of sight, under a
deep blue sky; beyond the clouds over the valley's far end rises a range of snowy
peaks, and diamond dust glitters in the air. The camera pans or closes in on the main
peak (three takes). The world is in kilometers. About 700 to 830 triangles, 19 KB of
constant data and 90 to 110 KB of the arena.

- Ground: one field of heights (1025 x 1025 points over 72 x 42 km, made by the asset
  script: peaks of 4 to 7 km with ridged noise for their ribs and gullies, their
  slopes limited to 40 degrees, and a trough cut along a winding line for the valley)
  made into a mesh of right triangles that are split where the mesh would differ from
  the field as seen from the camera: in its outline, its light or its snow, more for
  what is near and what is seen edge on. Where the ground faces the camera, is flat or
  is hidden from where the takes stand, the triangles stay large; the hidden ones are
  left out. The vertices carry their light (the sun's, with the shadows the ground
  casts) and how well the snow lies there: on gentle slopes and in hollows, not on
  steep faces or on ridges that stand out of what is around them, more higher up;
  from 192 on, the glacier. Both are averages over as much of the field as the
  vertex's triangles cover. The mesh is two nodes: the range behind the far clouds,
  whose texture coordinates are the place across and the height, and the valley
  before them, whose coordinates are the place along the valley and across it.
- One span shader paints both: rock or snow by noise (64 x 64 values of 4 bits that
  repeat, read at two sizes, drawn out along v, down the slopes, and coarser where it
  would be finer than the pixels) against the vertices' snow, the rock lighter or
  darker by the finer noise; ice on the glacier, its edge broken into the snow by the
  noise, with light blue crevasses across it, bowed into arcs and wider towards its
  edges, by formula from the place, drawn however far away (they run together into a
  light blue sheen). The colors, by the light and the haze, are worked out every 8
  pixels; snow and ice turn white where the sun is on them (the snow #FFFFFF). The
  vertex shader adds the haze, white, by the distance, less high up where the air is
  clear.
- Sky: a quad behind everything in a layer without depth; one color per row, by the
  height above the horizon that the row looks at (worked out per frame from the
  camera), from a table of 64, with a dither.
- Clouds: two upright banks of 16 quads, one over the foot of the range in a layer
  without depth between the range and the valley, the other in the valley's bend among
  the valley's triangles. Their density is the noise at two sizes that drift at their
  own speeds against a vertical profile (a vertex color), with the places shifted by
  the dither to blur the texels; lit from above (lighter where the noise above is
  thinner).
- Diamond dust: 40 additive points that drift in a box of air before the camera and
  flash now and then; the brightest a size larger.

#### Nightmare city

A big city at night, seen from a narrow back street between low, black buildings, in
bluish greys with a little warm light here and there: far down the street, towers rise
into an overcast sky that the city lights from below. Street lamps, lit windows and a
few signs and vending machines glow in the dark; some of the lights flicker. A light
drizzle falls, seen only in the light of the lamps, signs and windows, and the water in
the street's sunken middle mirrors the towers and the lights. The far end of the street
fades into the haze. The camera walks down the street, looks down at the water and up
to the towers, or crosses the street (three takes). About 460 to 780 triangles (some of
them lines and points), 39 KB of constant data and 54 to 84 KB of the arena.

- Two depth ranges: the overcast and the towers are drawn with a projection of 40 m
  to 40 km, in layers before those of the street, which has one of 0.3 m to 2 km
  (the projection is applied as the primitives are added, so each layer can have its
  own).
- Buildings: black, one quad a face, without a shader (black vertex colors, drawn
  flat). The front faces of the nearest buildings are made each frame from a table and
  cut at the near plane, so that they are not lost as the camera passes them. Only the
  lit windows are drawn: additive quads, a lit rectangle in a soft glow, and shop
  windows in panes at street level.
- Clutter: what the street has, told by its outline rather than a texture: poles with
  their arms and transformers, wires that sag between them and across the street
  (lines) and, on the roofs, railings, water tanks on legs, machine rooms, antennas and
  the frames of signboards. Flat, dark quads whose colors carry the haze as seen from
  about where the camera goes, drawn without a shader. Against the black walls they
  would not show, so the asset script keeps only what stands out against something
  brighter (the sky, the towers, the road away from the walls) as seen from the takes,
  by casting rays past it: an upright quad from the lowest height where it does (the
  foot of a pole is left out), anything else whole or not at all. What is beyond 70 m is
  a mesh of its own.
- Towers: about 40 boxes turned this way and that, the tallest in the middle of the
  view: one quad for each face that can be seen from the takes, from the height where
  the street's buildings stop hiding it (the lower part, never seen, would still cost
  the renderer its spans on every row it crosses). The span shader draws the floors
  with a dark line between them (bands of floors far away, so that a band is at least
  3 pixels high, the line's coverage worked out per run of 16 pixels), the windows of a
  floor lit or dark four bays at a time by a hash, a floor dark now and then, the crown
  lit or dark; one color for the lit windows and one for the dark. The color carries the
  distance, and the haze is a table of the distance and the height. Every tower has red
  warning lights at the corners of its top (one on a narrow one) that slowly fade in and
  out, and three aircraft (a white light with a blinking red one below) fly slowly round
  and past them.
- Overcast: a grid of 20 quads at 650 m whose vertex color is the glow of the city
  below; the span shader draws noise of two sizes that drift, worked out every other
  pixel with the places shifted by the dither, and hazes it towards the horizon.
- Street: a few quads (exact for a flat ground, the texture coordinates being exact at
  both ends of a span), its place in meters in the texture coordinates. Where the water
  stands is the level along the street (smooth noise) against the ground, raised to the
  sides and by noise of two sizes, so the shore is ragged; both are worked out at the
  ends of each run of pixels (16 near, 8 further) and interpolated between. The water
  mirrors a 128 x 64 picture of 4 bits a texel (the towers and the overcast as seen from
  the street, blurred, made by the asset script), cut by the outline of the buildings
  beside the street (a table of their heights, mirrored black), wavering by noise; it
  mirrors more at a glance than looking down. The wet asphalt is grey grain (a 64 x 64 table of white noise of
  two sizes, a stone now and then; coarser and fainter further away, none far away) in
  four shades with a sheen of the same picture, stronger by the water and darker by the
  walls. Where the asphalt is surely dry, a run is filled from its five colors without
  the dither, which the grain hides. The lights are mirrored as streaks: from each lamp,
  sign and vending machine, a vertical streak on the rows below it, sharp in the water
  and dim and wide on the wet ground.
- Lights: each lamp is an additive halo and core facing the viewer, drawn over
  everything (so that walls never cut it) and, within 45 m, a pool of light on the
  ground and a splash on the wall, all one span shader that solves for the part of the
  span inside the circle. Signs are lit panels standing out of the walls, with a glow
  around them and a halo over everything; vending machines are dark boxes with a lit
  front, a pool of light before them and a halo.
- Rain: seen only in the light. Each frame the lights within 35 m in front of the
  camera are taken nearest first (lamps, signs, vending machines and the lit windows on
  the street, a table made by the asset script), and drops fall round each, up to 64:
  additive lines 0.68 m long falling at 15 m/s down a column through the light, each
  placed by a hash, out from the wall, in the light's color, brightest by it and fading
  with the distance from it (at each end of the line).

#### Arowana tank

A dark square pillar in a dark room, its middle a tank with glass all round and its
whole ceiling lit: sand that rises to the back, three rocks with moss, water plants
that sway, bubbles, caustics drifting over the sand, the rocks and the fish, and an
arowana that swims slowly round; the rows of lights in the ceiling of the room behind
the camera are mirrored on the front glass. The camera looks from the front and closes in, looks up
at the tank from low to one side and zooms in slowly, or circles before it without
ever seeing the pillar's back (three takes, mirrored left to right every other round).
About 630 to 750 triangles (some of them lines), 124 KB of constant data (64 KB of it
the fish's skin) and 66 to 81 KB of the arena.

- No camera goes behind the tank, so the asset script drops every face that faces
  away from all of them (the back faces of the pillar, the rocks, the sand's edges)
  and the parts of the rocks under the sand.
- Glass 16 mm thick: the water, the sand and the ceiling light end that far inside the
  pillar's faces, and bands of the pillar's grey close the gaps above and below the
  glass. Each corner has two upright lines in a dark light blue, at its outer and its
  inner corner, with the ends of the panes between them.
- Sand and rocks: one span shader. The vertices carry, in the color, the light from
  above, the kind (sand, rock, moss) and how much of the caustics reaches the face,
  and in the texture coordinates the place where the caustics fall. The caustics are
  the lesser of two 64 x 64 tiles that drift apart, and the sand has a grain of its
  own (a 64 x 64 tile).
- Water: the back and side walls are the water before the dark room, a table by the
  height with shafts of light. The surface seen from below mirrors the dark water at a
  glance and lets more of the lit ceiling through the steeper the eye looks up at it
  (the vertex shader works out how steep, so it is brighter nearer the camera); the
  span shader tilts that by the slope of the waves, from three layers of one 64 x 64
  tile of slopes at sizes that do not divide each other (0.44, 0.24 and 0.13 m, the
  last turned a quarter), each drifting its own way, so that the pattern does not show
  where it repeats.
- Fish: the model of its own (`assets/3d/arowana/`, about 240 triangles, the normal
  map and tangents from gltf2cpp). The vertex shader bends it along a spine of 17
  points that follows its way round (a stadium) and beats the paired fins, turns
  the normal and the tangent with the spine, and sends the half vector between the
  light and the eye in the tangent space (red and green) and the light (blue). The
  skin is 256 x 128 texels of 16 bits: the normal's x and y in 5 bits each and the
  color as an index into a palette of 64, with a copy of half the size for where more
  than a texel and a half pass a pixel (the scales would flicker). The span shader
  lights the bumps against the flat skin, adds the caustics and a gloss from a table
  that runs from violet over green to gold, which makes the scales shimmer as they
  turn.
- Plants: stems with pairs of round leaves at the sides, and in the middle rosettes
  of long, pointed leaves (like sword plants), the young ones standing up and the old
  ones leaning out and drooping at their tips, each leaf a strip of 7 triangles whose
  edges' normals turn out a little, as if folded along the midrib. Swayed by a vertex
  shader (the height above the root and a phase in the texture coordinates); the
  stems are lines moved on the CPU.
- Bubbles and the mirrored lights: additive quads facing the viewer; the lights are
  the room's lamps (a grid of 3 rows of 4 panels in its ceiling, apart so that their
  images do not touch) mirrored in the plane of the front glass and clipped to it, in
  a layer without depth after the rest.

### `example/wasm/demorig/`

A DragonBones character, pop stars from an animated SVG
(`assets/2d/pop_star.svg` converted by svg2cpp: two `rig::Instance`s restarted in
turn every second at a random place, size and angle behind the character), and
an (AA) button at the bottom left that turns antialiasing on for everything
`Graphics2D` antialiases (the pictures and the area fills)
(`example/common/demorig/model/rgb_chan.hpp`, generated with
`dbones2cpp --scale 0.4 --fit-rotate --out-format auto` from `assets/2d/rgb_chan/`, whose images
are drawn at twice the size they show at so that the turned parts are
resampled from something finer, by `make model`: 33 bones, 42 slots, the
trimmed and turned parts with their hulls, 9 in a 128 x 103 ARGB4444 atlas and 33
keyed RGB565_SWAPPED ones in a 256 x 524 `atlasKeyed`, about 303 KB; `model/rgb_chan_sep.hpp` is the same with `--atlas-width 0`, one texture
per image, 221 KB, which `scene.cpp` includes when a build defines
`DEMORIG_MODEL_HEADER` to it) posed by a `rig::Instance`
from its 24 fps animation (`frameAt()` every frame) and bobbing up and down in a
ring of additive rectangles that turns around it. The ring's back half is drawn
first, then the character up to its left arm (`draw(g, 0, k)` with
`k = drawIndexOf(slotIndex("l_arm"))`), the ring's front half, and the rest of
the character, so the arm reaches out in front of the ring. Behind it, colorful
stars (outlined and filled polygons, like those of demo2d) turn and fall
diagonally over a scrolling checkerboard. The part of the character under the
pointer (a finger down, or the mouse hovering) lights up: every frame the scene
maps the pointer into the armature's space and, from the last drawn slot
backwards, into each image attachment's pixels (`armatureToAttachment()`), and
the first slot with an opaque pixel there (`texturePixel()`, the color key
transparent) is the one hit, so only the front-most part lights up; that slot
gets custom paint (`setCustomPaint()`, the previous one loses it) and a
`rig::SlotPainter` draws it as a pink silhouette with `drawSilhouette()` (the
polygon overload, with the attachment's hull) in place of its image.

The scene, the view and the overlay are `example/common/demorig/` (ShapoGFX
only), shared with the M5Stack builds. The scene is laid out in world pixels of
the screen size and scaled with the height (320 being the reference: the ring,
the character, the stars' size and speed, the checkerboard's squares). A view
zooms it about the screen center (1/4 to 16 times, in powers of two, animated in
log2) and scrolls it by dragging, the view center kept within the scene; the
background color fills the whole screen and the rest is clipped to the scene's
rectangle. (+) / (-) buttons at the bottom of the right edge and the frame rate
and zoom in the top left corner are drawn over it. `Demo::draw(g, bandY)` draws
any band of rows and is const, so two cores can draw two bands of one frame at
once; what a band does not show (stars, the ring's rectangles, rows of the
checkerboard) is skipped by boxes computed once per frame, which keeps the cost
of drawing a 320 x 240 frame in 8 bands 6% above drawing it at once. The browser
page takes the screen size from `?screen=WxH` (default 480 x 320) and the mouse or
touch through `viewer.js` (a mouse hovering, with no button down, through the
optional `pointer_hover` / `pointer_leave` exports); the native build takes the
time, the size, the zoom, the view center, a band count, antialiasing and a
pointer position on the command line.
### `example/wasm/grassland3d/`

Scene: `example/common/grassland3d/`. A grassland
under a summer sky, made for the M5Stack CoreP4X (480 x 480) and the browser. The
world is procedural (`world.cpp`: value noise for the hills, the flower patches and
the cloud cover; seeded placement of the trees and rocks).

#### Terrain

The terrain (`terrain.cpp`) is four rings of quads around the camera (cells of 0.5, 2, 8 and
32 m, each ring snapped to its grid so the mesh does not crawl; the innermost ring
is that fine because triangles crossing the near plane are dropped, not clipped),
whose heights, normals and sand are cached per ring and rebuilt only when the
snapped center moves. The edge of the cloud shadows is set by `SHADOW_BEGIN` and
`SHADOW_FULL` (`world.hpp`).

#### Grass

All rings are drawn with the grass (`grass.cpp`): a span
shader that follows the ray of a pixel from the top of the grass (up to about 0.3 m
over the mesh) down to the mesh, in 2 to 20 layers by the height of the grass on the
screen, until it meets a blade of a height map (a tile of 1 m, 128 x 128 texels with
mip levels, drawn blade by blade at startup; there is no picture of grass), and colors
it by the height and the tint from a table per light and haze. The tints run from deep
green over bright to yellow green, in patches of three sizes of noise (2, 8 and 47 m),
and turn to yellow green within 4 m over a lake (`patchOf()`). A march starts a
little above where the ones to the left and in the row above ended, and two pixels share
one, so it reads about 1.5 texels per pixel. The vertices carry no color but
what the shader needs: the light (slope and cloud shadow), how steeply the ray meets
the ground, and the sand. Everything else (position, the grass' height, patches of
color, the warp of the map that hides its tile, the gusts of wind that shear the march)
is evaluated every 32 pixels (64 near the camera).

#### Lakes

The lakes (`water.cpp`): the hollows under the water level (`World::waterLevel()`, a
tenth of the way up the range of heights over the fields) are water. The terrain
mesh is cut at that plane: cells under it are left out and the triangles the
shore crosses are clipped to it on the CPU (the crossing points go after the
ring's grid vertices), so the surface's plate meets the ground along the mesh's
own shoreline; without the cut, the renderer would have to sort the plate against
ground dipping under it, which it does per overlapping span interval, and the far
shore would be jagged by whole spans. The surface is a plate at that height (a fan
of rings around the camera, the sectors behind it left out) in the scene, so that
what stands in the water (rocks) is sorted against it span by span and sinks.
It is painted by a span shader (see [Custom shaders](10_custom_shaders.md); the sample is built with
`SHAPOGFX3D_SHADER=1` and needs it: without it the ground shows the values meant for its
shader).

The slope of the surface is a sum of 16 sines of 0.2 to 20 m, each going its own way at the speed of a
deep-water wave of its length, so nothing repeats; a row shows the 8 its resolution
fits. Because the camera never rolls, the point of the surface moves evenly along a
row and the phase of every wave is linear in the column; the slope is evaluated every
8 pixels and linear in between, the three longest waves shift the phases of the
others, and patches of wind scale it. The color is looked up in a ramp by the elevation
the surface reflects (the row's, plus the slope): the sky (`Sky::rowColor`) over the
water's own color by a Fresnel-like share, one ramp per step of the haze. On top come
the mirror images of the hills and trees beyond the water (silhouettes: the row they
reach down to, per 8 columns, from a march over the mesh's heights, up to two stretches
of land behind one another; clouds, rocks and cubes are not mirrored), the glitter of
the sun (where the slope is near the one that mirrors it), and in the shallows the
sand, by the depth from a 256 x 256 map of it (4 m per texel, made at startup).
`GRASSLAND3D_WATER_DETAIL` (`water.hpp`) leaves out the glitter (1) or the mirror images
too (0); only the rows the march found water on are prepared. The cubes' environment
map traces the lakes itself.

#### Beaches

The beaches: ground up to about 0.2 m over the water is sand, wet at the edge, and
gives way to grass up to about 0.5 m, both limits varying along the shore
(`World::sandiness`, `SAND_FULL` / `SAND_END` in `world.hpp`). The
grass' shader shows sand up to a height of the map that rises with the sandiness, so the
tallest blades go last; the triangles of the coarse rings are cut once more where the
sand ends.

Trees do not grow in the water nor flowers under 1 m over it (where sand may show), rocks wholly under it are
left out, butterflies and the camera stay above it (the director's ground is the
water where the ground is under it, and lake shots prefer viewpoints on the
shore), and the sun's image in the surface gets a lens flare when it lies on water
in view (`Water::sunImage`).

#### Trees and rocks

Trees and rocks (`flora.cpp`) are
billboards from pictures of their meshes drawn at startup (a tree's billboard is
two cards, the trunk's narrow strip and the crown's wide one, measured from the
painted texels, so that little of the transparent picture is scanned), and the
meshes themselves when near, lit by the renderer, with the cloud shadow and the haze
put over that by a vertex shader (one value of each per object). Half of the trees are shrubs: the upper half of a
crown standing on the ground, no trunk (far, one card of the picture's crown down to its
middle).

Trees are 4 to 12 m, the largest three times the smallest. They gather loosely
on the low ground (hollows, valleys, the lake shores) and are rare on the heights:
each jittered 32 m grid cell keeps its tree with a chance that is a logistic
curve of how much of the ground 60 and 120 m around lies higher (`World::lowness`:
0 on a hilltop, 1 in a hollow, about a half on a slope, where the chance is even).

A broadleaf tree is a
trunk with three roots running out of its foot into the ground (three-sided
pyramids in the bark's color) and forking into four limbs under a
crown (`crown.cpp`) of 42 balls of leaves (two shapes). A ray meets four shells around
each ball, the outer ones with few leaves from a map of them, the innermost closed; the
hit is lit by the normals of the ball and of the whole crown, darker in the crevices.
Tracing that takes about 500 cycles per ray on an ESP32-P4, so near crowns are traced
into pictures (64 to 256 texels square by their size on the screen, brightness only, up
to ten trees) of which 4096 texels are renewed per frame: each tree shows one picture
while its other one is traced, once the view of it is off by about a pixel. A picture
stands in the scene facing the eye it was traced for; a span shader puts the colors,
haze and cloud shadow in (about 21 cycles per pixel), and the middle without holes
is drawn as an opaque piece, so that nothing is drawn behind it. The far trees' picture
is painted with the same crown.

A rock is a ball of 320 triangles cut
by 13 planes and roughened by noise (three shapes), with normals between the smooth and
the flat ones, moss on top and occlusion in the vertex colors and a 128 x 128 texture of
stone with cracks and lichen made at startup. Towards the ground a vertex shader turns
its color into that of the lit grass or sand around it (`Grass::averageColor`), by the
height over the ground's plane with an uneven edge, so it seems to grow out of the
ground; the far ones' picture is painted the same way. The feet of the cards
stand on the ground as the terrain mesh draws it (`Terrain::heightAt` follows the
mesh's triangles), not on the heightfield, so the far ones do not float where the
coarse rings cut across a slope.

#### Flowers

The flowers are at most one per 1 m cell within
48 m, everywhere but thicker in the patches of the density map, visited by 4 m
blocks (density and view test per block, nearest first), leaning their own way by up
to 20 degrees (so the switch between the levels does not show) and swaying in the wind, in three levels of detail by the size of the head on the
screen: geometry above about 18 pixels (five six-cornered petals, white at the
root and colored towards the tip, bending up into a bowl, on a stem that is a
thin triangle facing the camera; 21 triangles), a card above 4 pixels (a picture of
that geometry seen from the side a little above, tinted by the vertex color, with
a line for a stem up to 60% of the card distance) and a point beyond (2 pixels,
then 1); the cards collected in a frame go out as one primitive per material.

#### Sky

The sky (`sky.cpp`): the gradient is a plate behind the scene, in a layer without depth, that
a span shader paints one color per row (from the camera's pitch and
field of view); it covers the frame, so the clear is disabled; the clouds are alpha-textured quads cropped to their picture; the
sun is a glow with a lens flare whose strength follows the cloud cover in its
direction, and a smaller flare appears at the sun's image in each cube face turned
towards the camera: a face is a plane mirror, so the image is where the sun's
direction mirrored in the face, cast from the eye, meets the face's plane; the
flare is there while the image lies within the face and no nearer cube stands
between the eye and it (the slab test of the segment to the image against the
other seven cubes), and gone as soon as it leaves it (the native build reports the
frames that have one).

#### Butterflies

The butterflies (`butterflies.cpp`) are flapping white wings shedding additive 1-pixel
points (each wing a fan over its outline: six corners at a distance, ten within
6 m of the camera), `POINTS` of the scene like everything else.

#### Mirror cubes

The cubes (`cubes.cpp`) are eight mirror
cubes of 88 m floating 200 m up, a block that turns slowly while one cube at a time
rolls a quarter turn: at startup the world around them is traced from the block's
center into a 512 x 512 environment map for the renderer's `ENV_MAP` (`envmap.cpp`: above the
horizon each texel is the sky's gradient, the glow and the disc of the sun and the
pictures of the clouds, below it the terrain marched along the ray, shaded by its slope, the
flowers and the cloud shadows and hazed by the distance, the lakes where the ray
meets the water first, and the trees' crowns and the rocks as ellipsoids blended
in by the share of the texel's cone they cover, so that even those smaller than a
texel leave their color). That takes seconds on a device; a callback
(`Demo::setProgress()`) lets it show a gauge (`Demo::drawGauge()`) meanwhile. The renderer interpolates the map's coordinates
linearly between vertices, which a face filling the screen cannot hide (the horizon
is a curve in the map, so a straight run of coordinates across a face can pass from
sky through ground to sky): the faces turned towards the camera are put as grids of
up to 6 x 6 quads, finer the nearer the cube, and the faces turned away are not put
at all. The lens flare of the sun is withheld while a cube hides it.

#### Director

The director (`director.cpp`) cuts every 20 seconds to a new shot (the cubes, a tree, a rock,
flowers, butterflies or the landscape, framed off center and panning, dollying,
zooming, tilting, orbiting or rising, with a lens of 36 to 55 degrees; a viewpoint
inside a tree, a shrub or a rock is never taken, one right beside them avoided,
and a travelling move is shortened until its far end is clear, by
`World::insideObject`), fading to
white and back; a tap or a click fades out at once while the move goes on, so the
camera never jumps. The frame rate is drawn faintly in the top right corner.

#### Frame pipelining and command line

`Demo::drawBand()` draws any band of rows, so two cores can share a frame; given a
second renderer arena, `Demo` keeps two frames (scene, sky and water row
colors, overlay), so `update()` can build the next one on one
core while other cores still draw the one `present()` made current, and
`stageUs()` reports the time of each stage of the update for the device's log.

The browser page takes `?screen=WxH` (default 480 x 320); the native build takes the
time, the size, a frame count, the interval between frames (one file per frame,
each preceded by a warm-up frame one second earlier so that a frame is not caught
in a cut's fade) and a directory to write the cubes' environment map into
(`envmap.ppm`); with `GRASSLAND3D_SUBJECT=n` in the environment every shot is of
one subject (0 cubes, 1 tree, 2 rock, 3 flowers, 4 butterflies, 5 landscape, 6
lake), with `GRASSLAND3D_CAMERA=x,y,z,yaw,pitch` (meters, degrees) the camera is
held there, with `GRASSLAND3D_TREE3D=d` trees nearer than d times their scale
are drawn as geometry, and with `GRASSLAND3D_TWO_ARENAS=1` (native only) the demo runs in its two-scene
form (a frame built while the previous one is drawn), for checking that it draws
the same picture.

### `example/wasm/shader3d/`

Scene: `example/common/shader3d/`. Custom shaders (see [Custom
shaders](10_custom_shaders.md); built with `SHAPOGFX3D_SHADER=1`) on a cube, a sphere or a torus that turns
before a checkerboard: none, water, ice, rock, metal, grass, scales, lava, toon and
wood, without any picture. Buttons choose the model (top, the frame rate below
them) and the shader (bottom);
their pictures are drawn at start-up by the same renderer and shaders. A drag on the
model turns it, which stops its own turning until 3 seconds after the release; a drag on
the arrow moves the parallel light over the half sphere on the viewer's side, so that the
arrow never hides behind the model. The browser page takes `?screen=WxH` (default
360 x 480; upright, at least 180 x 240 and with h >= 1.25 w).
The vertex shader sends the normal in place of the color. The span shader
recovers the point in model space from the screen position and the depth, exactly every
4 or 8 pixels and linearly in between (`eachPixel()`), so patterns are functions of the point,
made of one 16^3 table of smooth noise that also returns its slope (`Field`, in integers), and need no
texture coordinates. Noise that is large on the screen is computed every 4 pixels only
and interpolated along with the point. Grass and scales ask a formula of the model instead
(`models.hpp`: normal, height over the surface, coordinates on it, rows of scales).
Ice computes the color of the checkerboard where the refracted line of sight meets it, so
it reads no pixels and works in bands. Grass blows the mesh up by the height of the blades
and follows the line of sight through a 128 x 128 height map of blades; pixels that
miss are left out (`BlendMode::ALPHA`), which gives the outline blades too. The outline of
toon is the model blown up by a vertex shader, inside out and in one color. The sphere
mesh is a cube of 8 x 8 quads per face (6 x 6 on screens under 300 pixels) pushed out to
the sphere, so it has no poles; only the chosen model has a mesh in memory.
The demo takes 80 KB for the arena of the renderer and, at 240 x 320, 69 KB for the rest
(pictures, mesh, tables), in up to four blocks (`Demo::addMemory()`).
## Device builds

### `example/cyd/demo3d/`

Demo3d on the Cheap Yellow Display (below), turned to landscape (320 x 240;
`cyd::Board::init(stripH, true, strips)`, which calibrates upright as ever and then
sets MADCTL's MV; `Board::readTouch()` gives the touch in the turned picture). The
picture is sent as a stream of short strips
([`StripQueue`](03_basic_types.md#strip-queue-strip_queuehpp-optional),
`Demo::beginStream()` / `Demo::drawStream()` over `Graphics3D::beginStream()` /
`finishStream()`): a ring of 8 strips of 8 rows, each core taking the next strip,
drawing the scene and, in the overlay hook, the fade and the display into it. In RAM
are the renderer's arena (104 KB) and the ring (41 KB, where two 80-row strips took
102 KB); the scenes' meshes and textures are read from flash. The
code of the renderer and of the scenes runs from IRAM
(`example/cyd/components/demo3d/linker.lf.in`, about 70 KB of the IRAM that is
otherwise unused, all but 3 KB; what the nightmare city calls once a showing or once a
frame, `start()`, `build()` and `lights()`, stays in flash): from flash it shared the
32 KB cache with the textures, and a frame took half as long again (13 to 18 fps; the
scene's build 24 ms instead of 10).
Measured on 2026-12-18: 20.5 to 25 fps (plant by the window), 20.5 to 23 fps (snowy
mountain), 17.5 to 20 fps (nightmare city), 24.5 to 27 fps (arowana tank, whose code
stays in flash: the IRAM is full), 111 KB of the heap left (about 48 KB with the two
80-row strips, at the same frame rates within 3%).

The board component (`example/cyd/components/cyd_board/`): `cyd::Panel::init(stripH,
landscape, strips)` allocates two strips that take turns (`buffer()`, `submit()`,
`drain()`; shader3d) or, with more than two, one block for the ring of
`Panel::queue()`. The panel is alone on its bus and stays selected (CS low for good),
so the strips of a frame are transfers of their own behind one RAMWR. The port
passes every drawn strip to `spi_master` at once (`maxInFlight` = the number of
strips; the window commands of a frame's first strip are queued before it) and
calls `StripQueue::sent()` from the driver's `post_cb`; waiting is a semaphore per
core.

### `example/cyd/shader3d/`

Shader3d on the Cheap Yellow Display (ESP32-2432S028R: ESP32 at
240 MHz, no PSRAM, 240 x 320 SPI panel, resistive touch), an ESP-IDF 5.5 project with the
components `shader3d` (the demo) and `cyd_board` (panel, touch) of
`example/cyd/components/` (`demo3d` is the component of the other project). Orientation, touch and colors differ between units, so the
first start (or one with a finger on the screen) asks for a calibration, kept in NVS.
Strips of 32 rows go out by SPI DMA at 40 MHz while the next one is drawn, both cores
taking turns at 4 rows of it; only the 174 rows with the model are drawn and sent every
frame, the rest after a selection. The FPU of the ESP32 has no division or root, only
first approximations of them, which `inverse()` and `inverseSqrt()` refine
(`example/common/shader3d/common.hpp`). Frames per second on the sphere: none 42, water
21, ice 19, rock 23, metal 28, grass 18, scales 25, lava 25, toon 33, wood 26; the
slowest is grass on the torus, 13. The noise and the tables of the shaders are kept in
internal RAM (`example/cyd/components/shader3d/linker.lf`): in flash they can push a
shader out of the cache at every pixel, which made a frame ten times as long.
### `example/m5cores3/demorig/`, `example/m5tab5/demorig/`

Demorig on M5Stack
CoreS3 (320 x 240, touch) and Tab5 (a 640 x 360 frame scaled twice by the PPA,
touch), ESP-IDF 5.5 projects sharing the components of
`example/m5common/` (the scene and the M5Unified front end) and taking the
repository itself as the ShapoGFX component. A frame
is drawn in strips of 60 rows, each split between the two cores,
into two buffers in internal RAM: one strip is drawn while the previous one goes
out by SPI DMA (the CoreS3) or the PPA (the Tab5), and the last one is
left in flight across the frame boundary. The serial console gets the frame rate
and the time per frame every 2 seconds. They draw from the per-image textures
(`rgb_chan_sep.hpp`): the parts come from flash through the cache, and the
padding of the atlas rows would cost a third more cache lines per frame
(rgb_chan: 5133 lines of 64 bytes against 3464).
### `example/m5corep4x/grassland3d/`

Grassland3d on the M5Stack CoreP4X (ESP32-P4 at
400 MHz, 480 x 480 MIPI-DSI panel, touch), an ESP-IDF 5.5 project with M5GFX and
M5Unified 0.3.1 and the components `grassland3d` (the scene) and `m5grassland3d`
(the M5Unified front end, with the Tab5's PPA output generalized to rotation 0 and
a frame centered in the panel) of `example/m5common/`. The update is pipelined
with the drawing: the scene is kept in two copies (two renderer arenas), core1
draws the frame presented while core0 builds the next one and then joins the
drawing; the frame is drawn in strips of 40 rows taken by whichever core is free
(one render context each), each core into one of its own two buffers in internal
RAM, a strip pushed into the DSI framebuffer by the PPA while the next one is
drawn. The demo's pool and arenas are in PSRAM (through the 256 KB L2 cache they
cost the same as internal RAM here), the code runs from flash (QIO, 80 MHz) and
PSRAM (XIP), and the number of layers of the grass adapts to a budget of 1/20 s. The serial
console gets, every 2 seconds, the frame rate, the time per frame of the update
and of the drawing on each core (with the strips each drew), the detail of the grass, the triangle
and span counts and the time of each stage of the update. Measured on 2026-12-13:
27 to 30 fps in ordinary views, 25 where grass fills the picture, 22 to 30 with trees
near (the update takes 11 to 24 ms, the grass about 120
cycles per pixel).
### `example/m5cores3/grassland3d/`

The same on the M5Stack CoreS3 (ESP32-S3 at 240 MHz,
quad PSRAM, 320 x 240 SPI panel, touch), with the same components. Strips of 16 rows go
out by SPI DMA at 40 MHz, a timer starting the next transfer at the end of one. The pool
and the scene's state are in PSRAM; the two arenas (96 KB each,
`Config::internalArenaBytes`), the shader of the grass and the rasterization side of the
renderer (`SHAPOGFX3D_HOT_ATTR`) are in internal RAM. The terrain has a quarter of the
triangles (`GRASSLAND3D_TERRAIN_CELLS=8`): small ones cut the rows of the grass into
short spans, whose preparation outweighed the marching. Measured on 2026-12-14: 20 to 32
fps, 20 to 26 with grass or trees filling the picture; about 7 s to start.
### `example/rp2350-touch-lcd-2/demo2d/`, `demo3d/`, `demorig/`, `shader3d/`

The four demos on the
Waveshare RP2350-Touch-LCD-2 (RP2350A, 240 x 320 ST7789T3 on SPI used in landscape
as 320 x 240, CST816D touch), Pico SDK projects sharing `example/rp2common/`: the
board header, the clocks (250 MHz at 1.20 V, the flash interface at clk_sys / 3,
clk_peri put back on clk_sys / 2 since the SDK moves it to the 48 MHz USB PLL, the
panel's SPI at 62.5 MHz), post-mortem diagnostics (fault record and watchdog), the panel and touch drivers and the frame loop of the
M5Stack builds (strips of 60 rows split between the cores, two strip buffers, DMA
to the panel with one window per frame). With `rp2common::Config::strips` above 2 the
frame loop sends the frame as a stream of short strips instead
([`StripQueue`](03_basic_types.md#strip-queue-strip_queuehpp-optional)): each core
takes the next strip with a free buffer and calls `App::drawRows()` for it; the
panel's port (`St7789Panel::init(cfg, stripH, strips)`, `queue()`) is a DMA channel
that takes one strip at a time (`maxInFlight` 1), its completion interrupt
(`DMA_IRQ_0`, on core0) reports the strip sent and starts the next drawn one, the
critical section is a hardware spinlock with the core's interrupts off, and a core
that waits for a free strip sleeps with `__wfe()` until the interrupt's `__sev()`.
The window of a frame (CASET, RASET down to the bottom, RAMWR) goes out before its
first strip, after the frame before has left the FIFO. demo2d uses the compact layout and shows
the frame rate; demo3d renders with two render contexts (one per core) through a
ring of 8 strips of 8 rows (40 KB, where two strips of 80 rows took 100 KB and left
the heap about 4 KB; now about 64 KB), and keeps in RAM both the code of the
renderer and of the scenes (`DEMO3D_CODE_IN_RAM`) and the scenes' models
(`DEMO3D_MODELS_IN_RAM`, `rp2common_rodata_in_ram()`: read through the 16 KB XIP
cache for every pixel, the lace, then a texture, took a quarter of the frame).
Measured on 2026-12-18 with each scene held (the first take): 34 fps (plant by the
window), 31 fps (snowy mountain), 29 fps (nightmare city), 36 fps (arowana tank,
whose code runs from RAM but whose 115 KB of constant data stays in flash: in RAM it
left the heap 40 KB, too little for the two 80-row strips, and the board reset over
and over), against 32 / 31 / 28 / 34 fps with the two 80-row strips; demorig draws from the atlas
(`rgb_chan.hpp`), whose power-of-two stride lets the turned parts take the
interpolator path (a little faster than the per-image textures there, 28.6
against 28.0 fps; `DEMORIG_ATLAS=OFF` builds it from `rgb_chan_sep.hpp` instead);
shader3d runs upright at 240 x 320 with `SHAPOGFX3D_SHADER=1` and the code of the
renderer and of the shaders in RAM (`SHADER3D_CODE_IN_RAM`, on by default). The SIO interpolator paths of ShapoGFX are on (`RP2COMMON_INTERP=OFF`
turns them off for comparison, and `RP2COMMON_LCD_FLIP` turns the picture by a half
turn).

### `example/picosystem/demo3d/`

demo3d on the Pimoroni PicoSystem (RP2040: two Cortex-M0+ cores, no FPU, 264 KB of
RAM; 240 x 240 ST7789 on SPI), a Pico SDK project that does not use the PicoSystem
SDK (whose frame buffer takes 115 KB). The library is built with
`SHAPOGFX3D_FIXED_POINT=1` and `SHAPOGFX3D_COMPACT_RECORDS=2`; the scenes' shaders
compute in `scalar` ([Custom shaders](10_custom_shaders.md#the-numbers-of-a-vertex-shader-scalarhpp)),
so the vertex stage and the shaders call no float routine. Both cores draw with a
render context each into a ring of 6 strips of 8 rows
([`StripQueue`](03_basic_types.md#strip-queue-strip_queuehpp-optional)), sent by DMA
at 62.5 MHz; the arena is 80 KB (the scenes use up to 70 KB). All of the renderer's
code is in RAM (`PICOSYSTEM_CODE_IN_RAM`), the scenes' code, meshes and textures in
flash; the SDK's float routines are in RAM too (`PICO_FLOAT_IN_RAM=1`) for what the
scenes compute in float per frame. The clock is 250 MHz at 1.20 V. The panel is
brought up as the PicoSystem SDK does, with 16 bits per pixel, and the backlight is
driven by PWM at the SDK's default level (`PICOSYSTEM_BACKLIGHT`, 0..100 with gamma
2.8; 75, on 45% of the time). Any button goes on to the next scene; the log goes
out by SEGGER RTT. Measured on 2026-12-18: 11.5 to 13.4 fps (plant by the window),
13.1 to 14.7 (snowy mountain), 11.3 to 14.0 (nightmare city), 12.6 to 16.2 (arowana
tank).
