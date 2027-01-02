Samples
################################################################################

Demos running in the browser
================================================================================

Every demo draws in RGB565_SWAPPED, on a screen of 480x320 unless stated otherwise below. The ``README.md`` of each demo, listed under
`Sources and builds`_, explains in detail how it is made.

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

Only the left arm comes in front of the ring, because ``draw(g, first, end)`` splits the drawing of the
character before the left arm, and the front half of the ring is drawn in between.

The part of the character under the mouse cursor (or touching finger) glows pink. A hit test with
``armatureToAttachment()`` finds the frontmost part, and custom painting (``setCustomPaint()`` and ``rig::SlotPainter``)
draws that part as a silhouette instead of its image (:doc:`gfx2d/rig`).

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
the sunlight and shadows on the sill, the terracotta, the drops of water and the lace are span shaders; the leaves'
two-sided lighting and the curtains' motion are vertex shaders.

**Snowy mountain.** The camera stands on a glacier in a wide, winding U-shaped valley, with a range of snowy peaks beyond
the clouds and diamond dust in the air. The ground is one mesh whose vertices carry the light and how well the snow
lies; one span shader turns that into rock, snow, ice and light blue crevasses. The haze is added by the vertex shader.

**Nightmare city.** The camera looks from a dark, wet back street in bluish greys at towers under an overcast sky lit by
the city, with lamps, lit windows, signs and vending machines glowing in the dark and a light drizzle seen only in their
light. The towers' floors and windows,
the overcast, the lights and the grey grain of the wet asphalt are span shaders, and the water in the middle of the
street mirrors the towers and streaks of the lights. Red warning lights fade
in and out on the towers, and aircraft fly slowly past them.

**Arowana tank.** A tank with glass all round in the middle of a dark pillar, lit by its ceiling, with sand, rocks,
swaying water plants and bubbles, and an arowana swimming slowly round. A vertex shader bends the fish along its spine and
beats its fins, and a span shader lights its skin with a normal map (``Material::normalMap`` and the tangents from
gltf2cpp) and a gloss that shimmers from violet to gold. Caustics drift over the sand, the rocks and the fish, the surface
seen from below lets the ceiling's light through its waves more the nearer it is, and the rows of lights in the room's
ceiling are mirrored on the front glass.

shader3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/shader3d/>`__

A showcase of custom shaders (:doc:`gfx3d/shader`). A cube, sphere or torus spinning in front of a checkerboard is drawn
with no shader (gray), water, ice, rock, metal, grass, reptile scales, lava, toon or wood grain. The top buttons choose the
model and the bottom buttons the shader. Dragging the model rotates it (auto-rotation resumes 3 seconds after release),
and dragging the arrow changes the direction of the parallel light (the light is limited to the hemisphere on the viewer's
side of the screen). No image textures are used. ``SHAPOGFX3D_SHADER=1`` is required. The default screen is 360x480; change it with ``?screen=WxH`` (portrait
only; e.g. `240x320 <https://shapoco.github.io/sgfx-examples/shader3d/?screen=240x320>`__).

The shaders (``shaders.cpp``) use techniques such as these:

- The vertex shader passes the normal to the span shader in the vertex color. The span shader finds the point on the
  model from the screen position and depth.
- Patterns such as rock, lava and wood grain are made from 3D noise at that point, so there are no UVs and no seams. The
  normal is tilted by the noise gradient to add bumps.
- Ice computes the checkerboard of the background and refracts it. It does not read already drawn pixels, so it also works
  with band-by-band drawing.
- Grass advances the line of sight from the mesh inflated by the blade height and draws only where it hits a blade. It uses
  ``BlendMode::ALPHA`` so that blades appear on the silhouette too.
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

- The shadows come from a shadow map: the stones are drawn into a depth map as seen from the sun, and the span shaders of the
  stones and the ground read it with ``DepthMapWalker``. ``CULL_FRONT`` keeps a face in the sun from shadowing itself.
- The span shader of the ground computes its color from noise.
- The fog is exponential squared, in the color of the sky at the horizon.
- The depth of field blurs each band with ``depthOfField()``, using the depth output of ``render()``. The center of the ring
  of stones is in focus.

rig3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/rig3d/>`__

A low-poly cat on a square floor with four boxes (:doc:`gfx3d/rig`). Tap the floor or the top of a box to send the cat
there, walking; double tap to make it run. From the floor it jumps onto a box, and from a box it jumps down. A box between
the cat and a point of the floor is crossed by jumping onto it and down on the far side. Dragging turns the camera, and left alone for 10 seconds the cat
wanders about by itself. It is built with ``SHAPOGFX3D_SKIN=1``. The default screen is 480x270; change it with
``?screen=WxH``.

- The cat is a skinned mesh (284 triangles, 21 bones, a 256 x 128 texture) made in Blender and converted by gltf2cpp with
  its seven motions. ``rig::Instance`` mixes up to three of them by how fast the cat goes and where it is in a leap.
- Where the cat goes round a curve, its spine, neck and head are turned into the curve by ``rotate()``, and its tail the
  other way.
- A tap is turned into a ray by ``screenToRay()`` and tried against the boxes and the floor. The shadow is a translucent
  ellipse.

metaball3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/metaball3d/>`__

Eight metaballs gather loosely in front of a checkerboard, meshed anew in every frame by ``putMetaballs()`` ("Metaballs" in
:doc:`gfx3d/shapes`). A ball can be grabbed and dragged, and the others follow it. Sliders on the left change the
factors of the radii and strengths, the size of the cells and the reach of the fields; where the triangle buffer is too small for the cells
asked for, the size that was used is shown in yellow. The discs on the right choose the material and smooth or flat shading.

The materials are clay, mercury, water that refracts the checkerboard, a soap bubble, lava, wood, brick and cow. Clay is lit by the renderer, the others are
custom shaders (:doc:`gfx3d/shader`). The mesh has no texture coordinates and changes with every frame, so the vertex
shaders of lava, wood, brick and cow work out the coordinates of the pattern from the position of the vertex relative to the balls
around it: the pattern moves with the balls and flows together with them.

grassland3d
--------------------------------------------------------------------------------

`Open the demo <https://shapoco.github.io/sgfx-examples/grassland3d/>`__

A meadow under a summer sky, made for the M5Stack CoreP4X (480x480). The whole world is generated procedurally
from random numbers and noise, and the color is painted by span shaders (:doc:`gfx3d/shader`; ``SHAPOGFX3D_SHADER=1`` is required). The frame rate is shown
faintly at the top right. ``?screen=WxH`` changes the screen size (e.g.
`480x480 <https://shapoco.github.io/sgfx-examples/grassland3d/?screen=480x480>`__).

- **The terrain** is a mesh of 4 nested rings around the camera, coarser with the distance.
- **The grass** is painted like fur by a single span shader that follows a table of blade heights; there is no texture with a
  picture of grass. When drawing takes too long, the search is made coarser automatically.
- **The lakes** have a surface whose slope is a sum of sine waves. From it a span shader computes the reflections of the sky
  and of the hills and trees across the water, the glitter of the sun and the sand in the shallows. The terrain mesh is cut
  at the water level, which keeps the shore from being jagged.
- **Trees and rocks** are billboards with textures into which their meshes are drawn at startup; only nearby ones are drawn as
  meshes. A vertex shader applies the cloud shadows and the haze. The leaves of nearby trees are textures redrawn little by
  little.
- **The flowers** are drawn in 3 levels by their size on the screen: polygons, billboards and points (``POINTS``).
- **The sky** is a sheet painted by a span shader with a color per row, under clouds with alpha textures, the glow of the sun
  and a lens flare.
- **The butterflies** flap their wings and drop scales, which are additive points.
- **The mirror cubes** reflect a 1024x256 environment map made at startup, with an ``ENV_MAP`` material. Environment map
  coordinates are interpolated linearly between vertices, so nearby faces are divided finely to keep the distortion small.
- **The camera** cuts every 20 seconds to a shot of the cubes, a tree, a rock, a flower, a butterfly or the scenery. A tap or
  click goes on to the next one at once.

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
