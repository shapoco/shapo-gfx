Samples
################################################################################

Demos running in the browser
================================================================================

Every demo draws into an RGB565_SWAPPED buffer of its screen size (480x320 unless stated otherwise below), and the page's
``viewer.js`` expands RGB565_SWAPPED onto the canvas.

demo2d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/demo2d/>`__

The main features of ``Graphics2D``: background patterns, polygon stars, alpha and additive sprites, GRAY1 icons, RGB444
off-screen transfer with color key, scaled, mirrored and rotated images with a frame and text rotating along, shapes, pie
charts, clipping, and multiple fonts scaled by the transform matrix. It uses only ``shapoco::gfx2d``.

demorig
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/demorig/>`__

Animates a DragonBones character (converted with ``dbones2cpp``) with ``rig::Instance``. The 24 fps animation is
interpolated every frame, and a ring of additive rectangles circles the character as it bobs up and down. Behind the
character, two instances of an animated SVG (``pop_star.svg``, converted with ``svg2cpp``) alternately pop every second at a
random position, size and angle, and the same colorful line and filled stars as demo2d fall diagonally while rotating.

Only the left arm comes in front of the ring, because the drawing goes in this order: the back half of the ring, the
character up to behind the left arm (``draw(g, 0, k)``), the front half of the ring, and the rest of the character
(``draw(g, k, n)``).

The part of the character under the mouse cursor (or touching finger) glows pink. Every frame, the pointer position is
mapped back to armature coordinates and converted, starting from the last slot in draw order, into each slot's image
coordinates (``armatureToAttachment()``) to find the first slot that hits an opaque pixel, i.e. the frontmost part. Custom
painting is enabled only for that slot (``setCustomPaint()``), and ``rig::SlotPainter`` draws a silhouette with
``drawSilhouette()`` instead of the image.

The (AA) button at the bottom left toggles antialiasing (pictures and area fills). The (+) / (-) buttons at the right edge
zoom in / out by factors of 2 (1/4 to 16x, changing smoothly), and dragging anywhere else (swiping on a touch panel)
scrolls. The frame rate and zoom factor are shown at the top left. Append ``?screen=WxH`` to the URL to change the screen
size (e.g. `320x240 <https://shapoco.github.io/sgfx-examples/demorig/?screen=320x240>`__).

demo3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/demo3d/>`__

3D scenes of a few hundred triangles on a landscape screen, shown for 20 seconds each with a fade to white in between
(click or tap to go on at once). The meshes and textures are constant data generated from glTF
(``gltf2cpp --vertex-format packed``), and much of the picture is painted by :doc:`custom shaders <gfx3d/shader>`. The
frame rate (bottom left) and the renderer's statistics (arena use, triangles and spans; bottom right) are drawn on the
screen, and the logo at the top left.

**Plant by the window.** An umbrella plant on a window sill between lace curtains moving in a breeze. The blurred garden,
the sunlight and shadows on the sill, the terracotta, the drops of water and the lace are span shaders (the lace read from
a 4-bit array instead of a texture); the leaves' two-sided lighting and the curtains' motion are vertex shaders, and the
breeze is 1/f noise.

**Snowy mountain.** The camera stands on a glacier in a wide, winding U-shaped valley, with a range of snowy peaks beyond
the clouds and diamond dust in the air. The ground is one heightfield made into a mesh that is fine only where the camera
would see the difference (outlines, light, snow). Its vertices carry the light with the shadows and how well the snow lies
(hollows and gentle slopes, not ridges or steep faces); one span shader turns that into rock, snow, ice and light blue
crevasses with noise and formulas, and the haze is added by the vertex shader.

**Nightmare city.** The camera looks from a dark, wet back street in bluish greys at towers under an overcast sky lit by
the city, with lamps, lit windows, signs and vending machines glowing in the dark and a light drizzle seen only in their
light. The buildings are black, and poles, wires and what stands on the roofs give the street its outline where it stands
against the light (the asset script leaves out what would only stand against the walls). The towers' floors and windows,
the overcast, the lights and the grey grain of the wet asphalt are span shaders, and the water in the street's sunken
middle, its shore ragged by noise, mirrors a 4-bit picture of the towers and streaks of the lights. Red warning lights fade
in and out on the towers, and aircraft fly slowly past them.

**Arowana tank.** A tank with glass all round in the middle of a dark pillar, lit by its ceiling, with sand, rocks,
swaying water plants and bubbles, and an arowana swimming slowly round. A vertex shader bends the fish along its spine and
beats its fins, and a span shader lights its skin with a normal map (``Material::normalMap`` and the tangents from
gltf2cpp) and a gloss that shimmers from violet to gold. Caustics drift over the sand, the rocks and the fish, the surface
seen from below lets the ceiling's light through its waves more the nearer it is, and the rows of lights in the room's
ceiling are mirrored on the front glass. No camera goes behind the tank, so the faces that look only backwards are left
out of the model.

shader3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/shader3d/>`__

A showcase of custom shaders (:doc:`gfx3d/shader`). A cube, sphere or torus spinning in front of a checkerboard is drawn
with no shader (gray), water, ice, rock, metal, grass, reptile scales, lava, toon or wood grain. The top buttons choose the
model and the bottom buttons the shader. Dragging the model rotates it (auto-rotation resumes 3 seconds after release),
and dragging the arrow changes the direction of the parallel light (the light is limited to the hemisphere on the viewer's
side of the screen). No image textures are used, and the button pictures are drawn at startup with the same renderer and
shaders. ``SHAPOGFX3D_SHADER=1`` is required. The default screen is 360x480; change it with ``?screen=WxH`` (portrait
only; e.g. `240x320 <https://shapoco.github.io/sgfx-examples/shader3d/?screen=240x320>`__).

The shaders (``shaders.cpp``) work as follows:

- The vertex shader puts the normal into the vertex color and passes it to the span shader. The span shader finds the
  point on the model from the screen position and depth (``eachPixel()``). It computes exactly every 4 or 8 pixels and
  linearly interpolates in between.
- Patterns such as rock, lava and wood grain are made from 3D noise at that point (``Field``, a 16x16x16 table of random
  numbers), so there are no UVs and no seams. The normal is tilted by the noise gradient to add bumps. Slowly varying
  noise is computed every 4 pixels and interpolated.
- Ice takes advantage of the fact that the background checkerboard can be computed, and directly computes the color at
  the end of the refracted line of sight. It does not read already drawn pixels, so it also works with band-by-band
  drawing.
- Grass advances the line of sight from the surface of the mesh inflated by the blade height and draws where it hits the
  blade height map. If it doesn't hit, nothing is drawn, so blades appear on the silhouette too (hence
  ``BlendMode::ALPHA``).
- Reptile scales are arranged in rows offset by half a scale and are examined starting from the scales that overlap on
  top. Colors are decided by noise at the scale's center, so the pattern is not broken within a scale.
- The toon outline is a second copy of the model, slightly inflated in the vertex shader, turned inside out and painted
  black.

depth3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/depth3d/>`__

Standing stones on a moor under a low sun, with buttons that switch the fog, the shadows and the depth of field
(:doc:`gfx3d/depth`). The low sun casts long shadows over the ground, and the camera circles the stones. Dragging the scene
moves the camera (which goes on circling 5 seconds later), and dragging the arrow in the corner moves the sun. It is built
with ``SHAPOGFX3D_SHADER=1``, ``SHAPOGFX3D_FOG=1``, ``SHAPOGFX3D_DEPTH_OUTPUT=1`` and ``SHAPOGFX3D_DEPTH_MAP=1``. The
default screen is 480x270; change it with ``?screen=WxH``.

- The stones are drawn into a depth map along the sun's light (an orthographic view over them) as the scene is built, with
  ``CULL_FRONT`` so that a face in the sun never shadows itself. The span shaders of the stones and the ground walk the
  map (``DepthMapWalker``, soft edges) and draw each run of pixels with the sun or without; the map's tiles let them pass
  over open ground and the inside of shadows quickly.
- The ground's span shader computes the point of the ground every 16 pixels from the screen position and depth and takes
  its color from value noise.
- The fog is exponential squared, in the color of the sky at the horizon, which is drawn under the 3D picture.
- The depth of field renders each band straight into the strip with its depth and the rows the blur reads above and below
  it into a buffer of their own, then blurs it in place with ``depthOfField()``: in focus at the center of the ring, an
  8-pixel box beyond.

rig3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/rig3d/>`__

A low-poly cat on a square floor with four boxes (:doc:`gfx3d/rig`). Tap the floor or the top of a box to send the cat
there, walking; double tap to make it run. From the floor it jumps onto a box, and from a box it jumps down. A box between
the cat and a point of the floor is crossed by jumping onto it and down on the far side. Dragging turns the camera, and left alone for 10 seconds the cat
wanders about by itself. It is built with ``SHAPOGFX3D_SKIN=1``. The default screen is 480x270; change it with
``?screen=WxH``.

- The cat is a skinned mesh (284 triangles, 21 bones, a 256 x 128 texture) made in Blender and converted by gltf2cpp with
  its seven motions (idle, walk, run, jump, air, land, drop). Each frame ``rig::Instance`` mixes up to three of them by
  weight, by how fast the cat goes and where it is in a leap.
- The cat turns at a limited rate, so it goes round in a curve. Its spine, neck and head turn into the curve by
  ``rotate()``, and its tail follows the other way.
- A tap is turned into a ray by ``screenToRay()`` and tried against the boxes and the floor. The shadow is a translucent
  ellipse cut to the surface under the cat.

metaball3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/metaball3d/>`__

Eight metaballs gather loosely in front of a checkerboard, meshed anew in every frame by ``putMetaballs()`` ("Metaballs" in
:doc:`gfx3d/shapes`). Each has a speed of its own; they attract each other from afar, repel each other from close up and are
drawn weakly to the middle. A ball can be grabbed and dragged, and the others follow it. Sliders on the left change the
factors of the radii and strengths, the size of the cells and the reach of the fields; where the triangle buffer is too small for the cells
asked for, the size that was used is shown in yellow. The discs on the right choose the material and smooth or flat shading.

The materials are clay, mercury, water that refracts the checkerboard, a soap bubble, lava, wood, brick and cow. Clay is lit by the renderer, the others are
custom shaders (:doc:`gfx3d/shader`). The mesh has no texture coordinates and changes with every frame, so the vertex
shader of the last four works out where a vertex lies within the balls around it, weighed by their fields: the pattern moves with
the balls and flows together with them.

grassland3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/grassland3d/>`__

A meadow under a summer sky, made for the M5Stack CoreP4X (480x480). The whole world is generated procedurally
(``world.cpp``: hills, flower fields and cloud density from value noise, trees and rocks from seeded placement), and the
color is painted by span shaders (:doc:`gfx3d/shader`; ``SHAPOGFX3D_SHADER=1`` is required). The frame rate is shown
faintly at the top right. ``?screen=WxH`` changes the screen size (e.g.
`480x480 <https://shapoco.github.io/sgfx-examples/grassland3d/?screen=480x480>`__).

**Terrain** (``terrain.cpp``). 4 nested rings centered on the camera (cells 0.5 / 2 / 8 / 32 m, each ring snapped to its
grid); heights, normals and sand fractions are cached per ring and rebuilt only when the snap position moves.

**Grass** (``grass.cpp``). A single span shader paints all rings like fur. The pixel's line of sight is lowered layer by
layer from the top of the grass (above the mesh, up to about 0.3 m) down to the mesh (2 to 20 layers depending on the
grass's on-screen height), and where it hits the blade height map, the height there and the per-blade tint look up a color
table prepared for each brightness and haze step. The height map (1 m square, 128x128, mipmapped) is made at startup by
drawing blades one by one; there is no texture with a picture of grass. The search starts slightly above the results of
the left neighbor and the row above, and 2 pixels share one search, so there are about 1.5 lookups per pixel. When the
frame time exceeds the target, the number of layers is reduced.

The tint varies between dark green, bright green and yellow-green, mottled with noise at 3 scales (2 / 8 / 47 m), and
within 4 m in height of the lake surface it shifts toward yellow-green the closer it is to the water (``patchOf()``). The
vertex colors are not colors but values passed to the shader (brightness = slope orientation and cloud shadow, steepness at
which the line of sight hits the ground, sand fraction). Everything else (position, grass height, color mottling,
distortion to hide tile repetition, wind that tilts blades by shifting the line of sight) is computed every 32 pixels
(every 64 pixels near the camera). The sharpness of cloud shadow edges is set by ``SHADOW_BEGIN`` and ``SHADOW_FULL`` in
``world.hpp``.

**Lakes** (``water.cpp``). Hollows below the water level (``World::waterLevel()``, 10% up from the bottom of the meadow's
elevation range) are water. The terrain mesh is cut by the water plane: cells below the water are omitted, and triangles
crossed by the shore are clipped to the plane on the CPU, with the intersection points placed after the ring's grid
vertices. This way the water sheet meets the ground at the mesh's own waterline, and the renderer does not need to sort
the ground dipping below the water against the sheet (the renderer decides front and back per interval of overlapping
spans, so without the cut, distant shores become jagged span by span). The water surface is a fan-shaped sheet centered on
the camera (the fan behind is omitted), and objects standing in the water (rocks) are sorted against the sheet per span and
sink.

The water slope is the sum of 16 sine waves with wavelengths of 0.2 to 20 m, each traveling in its own direction at the
deep-water wave speed for its wavelength, so the same pattern never repeats (each row uses the 8 that suit its
resolution). Since the camera does not roll, points on the water move evenly along a row, and the phase of every wave is a
linear function of the column. The slope is computed every 8 pixels and linearly interpolated in between; the 3 long waves
shift the phases of the others, and wind unevenness varies the strength. The color comes from a table indexed by the
elevation the water reflects (row elevation + slope): the sky (``Sky::rowColor``) and the water's own color mixed in a
Fresnel-like ratio, with one table prepared per haze step.

On top of that come reflections of hills and trees across the water (an outline computed every 8 columns from the mesh
heights as "down to which row the image reaches"; up to 2 layers of land, near and far; clouds, rocks and cubes are not
reflected), sun glitter (where the slope is close to the slope that reflects the sun), and sand in the shallows (from a
256 x 256 table of water depth at 4 m spacing, made at startup). Setting ``GRASSLAND3D_WATER_DETAIL`` in ``water.hpp`` to 1
omits the glitter, and 0 omits the reflections too (the lake in the cubes' environment map is computed separately by
envmap.cpp).

The water's edge is sand: up to about 0.2 m above the water it is sand (wet-colored at the waterline), turning into grass
by about 0.5 m, and the width varies along the shore (``World::sandiness``, ``SAND_FULL`` and ``SAND_END`` in
``world.hpp``). The grass shader makes sand up to a height that depends on the sand fraction, so taller blades remain
closer to the water. On the outer rings, triangles are cut again at the height where the sand ends. Trees do not grow in
water, and flowers grow only at heights where no sand appears (1 m or more above the water). Rocks that are completely
submerged are omitted, butterflies and the camera stay above the water (the director's ground becomes the water surface
below the water, and lake shots prefer viewpoints from the shore), and when the sun reflected in the water is visible
above the water, a lens flare appears there (``Water::sunImage``).

**Trees and rocks** (``flora.cpp``). Billboards with textures into which the meshes are drawn at startup; only nearby ones
become the meshes themselves (on top of the renderer's lighting, a vertex shader applies cloud shadow and haze as a single
value per object). A tree billboard is not a single quad: the colored extent in the picture is measured to split it into
two strips, a narrow one for the trunk and a wide one for the crown, reducing scanning of transparent areas. Billboards
stand on the ground drawn by the terrain mesh, not the height field (``Terrain::heightAt`` follows the mesh triangles), so
they don't float even where a coarse distant ring crosses a slope.

Half of the trees are shrubs, shaped as just the upper half of a crown showing above the ground (in the distance, a single
card stood up so that the center of the tree picture's crown is at the ground). The largest tree is 3 times the size of
the smallest (4 to 12 m). Trees loosely gather in places lower than their surroundings, such as basins, valleys and
lakesides, and only rarely grow on hilltops: for each cell of a 32 m grid, ``World::lowness`` computes the fraction of
ground within 60 m and 120 m that is higher than the cell, and a logistic curve of that fraction is used as the
probability of keeping a tree.

From the base of a broadleaf tree's trunk, 3 roots (triangular pyramids the same color as the trunk) extend toward the
ground, the trunk splits into 4 branches below the crown, and the crown (``crown.cpp``) is a cluster of 42 leaf balls.
The line of sight is intersected with 4 shells per ball (sparser leaves toward the outside, the innermost closed), a
leaf-shape table is looked up to decide hits, and the result is lit with the normals of the ball and of the whole crown.
Computing every pixel every frame is heavy, so the crowns of nearby trees (up to 10) are kept as "brightness pictures" of
64 to 256 pixels square depending on their on-screen size; when the viewing angle shifts by about 1 pixel, the other
picture is redrawn 4096 pixels per frame and then swapped in. The picture is stood up in 3D space facing the eye at the
time it was drawn, and a span shader applies color, haze and cloud shadow as it pastes it. The hole-free central part is
split off into an opaque sheet so that whatever is hidden behind it is not drawn. Distant tree pictures are drawn with the
same crown.

Rocks are 320-triangle spheres carved with 13 planes and roughened with noise (3 kinds), with moss and shading of hollows
in the vertex colors, and cracks and lichen in a 128x128 stone texture made at startup. Parts near the ground are pulled
by a vertex shader toward the surrounding grass or sand color (``Grass::averageColor``), so they blend in as if growing out
of the ground. Distant rock pictures are painted the same way.

**Flowers.** At most one per 1 m cell within 48 m (everywhere, more where the density map is dense), visited in 4 m
blocks (density and visibility tests per block, nearest first), each tilted up to 20° in its own direction (so LOD
switches are less noticeable), and swaying in the wind. There are 3 LOD levels by on-screen size: about 18 pixels or more
is polygons (5 hexagonal petals, white at the base and colored toward the tip, bent into a cup; the stem is a thin
triangle facing the camera; 21 triangles in total), 4 pixels or more is a billboard of a picture of those polygons drawn
from the side, slightly above (tinted by vertex color, with a line-segment stem up to 60% of the card distance), and
anything farther is a point (2 pixels, or 1 pixel even farther).

**Sky** (``sky.cpp``). The gradient is a sheet placed at the very back, painted by a span shader with a color per row (it
covers the whole screen, so there is no background clear). Clouds are sheets with alpha textures, and the sun is a glow
and lens flare; the flare strength varies with the cloud density toward the sun. Small flares also appear at the position
of the sun's image reflected on cube faces: a face is a flat mirror, so a ray is cast from the eye in the direction of the
sun mirrored by the face, and the point where it meets the face's plane is the image. It appears only while the image is
inside the face and no other cube is between it and the eye (slab tests of the segment to the image against the other 7
cubes), and disappears the moment it leaves the face. While a cube hides the sun, the sun's flare does not appear.

**Butterflies** (``butterflies.cpp``). White butterflies flap their wings (outlines spanned as fans: hexagons in the
distance, decagons within 6 m of the camera) while dropping additive 1-pixel scales (``POINTS``).

**Mirror cubes** (``cubes.cpp``, ``envmap.cpp``). Eight mirror cubes 88 m on a side turn slowly 200 m up in the sky (one
at a time, a quarter turn each). At startup the surrounding world as seen from the center of the block is ray-traced into
a 1024x256 environment map for the renderer's ``ENV_MAP``. One ray is cast per texel; above the horizon it gets the sky
gradient, the sun's bloom and disc, and clouds; below, the terrain (the ray marches along ``World::heightAt``, with slope
shading, flowers and cloud shadows, fading into haze with distance, and the lake color where it meets the water first).
Tree crowns and rocks are treated as ellipsoids and mixed in by the fraction of the texel's cone they cover, so things
smaller than a texel still leave their color. Clouds are taken from the same pictures as the billboards floating in the
sky. This takes several seconds on the device, so a progress gauge is shown on screen meanwhile (``Demo::setProgress`` and
``Demo::drawGauge``).

Because environment map coordinates are linearly interpolated between vertices, on faces close enough to cover the screen
the interpolation error becomes visible (a straight edge of the world is a curve in the map). So faces toward the camera are subdivided into a grid that is finer the closer they are, up to
6x6, before being submitted, and back faces are not submitted.

**Director** (``director.cpp``). Switches cuts every 20 seconds: it frames cubes, trees, rocks, flowers, butterflies or
scenery off the center of the screen, moves with one of pan, dolly, zoom, tilt, orbit or rise, and fades out / in through
white. It doesn't pick viewpoints inside trees, shrubs or rocks, avoids spots right next to them, and shortens moving cuts
so that their end point stays out of them. A tap or click immediately starts the fade-out (the camera keeps moving until
the screen is white, without jumping).

Sources and builds
================================================================================

The demos are in the `sgfx-examples <https://github.com/shapoco/sgfx-examples>`__ repository, next to the starter projects for each board.
Each demo is one application (``demo/<name>/app/``, ShapoGFX and standard C++ only) behind the interface of the starters, built for the PC
(a preview that writes PNG files), for the browser (WebAssembly) and for boards. The ``README.md`` of each demo describes the scene in
detail, how to build each target, the commands it takes and the frame rates measured on the boards.

.. csv-table::
   :header: "Demo", "Boards"

   "`demo2d <https://github.com/shapoco/sgfx-examples/tree/main/demo/demo2d>`__", "Waveshare RP2350-Touch-LCD-2"
   "`demorig <https://github.com/shapoco/sgfx-examples/tree/main/demo/demorig>`__", "Waveshare RP2350-Touch-LCD-2, M5Stack CoreS3, M5Stack Tab5"
   "`demo3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/demo3d>`__", "Waveshare RP2350-Touch-LCD-2, Cheap Yellow Display (ESP32-2432S028R), Pimoroni PicoSystem (RP2040)"
   "`shader3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/shader3d>`__", "Waveshare RP2350-Touch-LCD-2, Cheap Yellow Display (ESP32-2432S028R)"
   "`depth3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/depth3d>`__", "M5Stack CoreP4X, M5Stack CoreS3, Cheap Yellow Display (ESP32-2432S028R), Waveshare RP2350-Touch-LCD-2"
   "`rig3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/rig3d>`__", "M5Stack CoreP4X, M5Stack CoreS3, Cheap Yellow Display (ESP32-2432S028R), Waveshare RP2350-Touch-LCD-2"
   "`metaball3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/metaball3d>`__", "M5Stack CoreP4X, M5Stack CoreS3, Cheap Yellow Display (ESP32-2432S028R), Waveshare RP2350-Touch-LCD-2"
   "`grassland3d <https://github.com/shapoco/sgfx-examples/tree/main/demo/grassland3d>`__", "M5Stack CoreP4X, M5Stack CoreS3"

.. code-block:: bash

   export SHAPOGFX_PATH=/path/to/shapo-gfx
   cd sgfx-examples/demo/demo3d
   ./preview.sh -t 3 shot.png      # the frame at 3 seconds, on the PC
   make -C web                     # the WebAssembly build of the live demo (Emscripten)
   (cd rp2350-touch-lcd-2 && ./build.sh)   # a board

What the device builds taught about speed and memory is collected in :doc:`performance_tuning`.

Benchmark
================================================================================

`SgfxBench <https://github.com/shapoco/sgfx-examples/tree/main/bench/sgfxbench>`__ (``bench/sgfxbench`` of sgfx-examples) measures the 3D renderer on a board:
the triangle throughput of the whole device for three sizes of triangles, and the fill rate, triangle setup rate and scan conversion rate of one core.
It compares flat and Gouraud shading, textures and a span shader (a brick wall), with the arena in SRAM or PSRAM and the texture in SRAM or flash.
It runs on the M5Stack CoreP4X, M5Stack CoreS3, Cheap Yellow Display and Waveshare RP2350-Touch-LCD-2; its ``README.md`` has the results and explains how they are measured.

Making a new program
================================================================================

Copy the starter of the board (``starter/<board>/`` of sgfx-examples) and write the application in its ``app/``: the same sources then
build for the board, for the PC preview and for the browser.
