Samples
################################################################################

Demos running in the browser
================================================================================

- `demo2d <../example/demo2d/>`__: The main features of ``Graphics2D`` (background patterns, polygon stars, alpha and additive sprites,
  GRAY1 icons, RGB444 off-screen transfer with color key, scaled, mirrored and rotated images with a frame and text rotating along,
  shapes, pie charts, clipping, and multiple fonts scaled by the transform matrix). Uses only ``shapoco::gfx2d``.
- `demo3d <../example/demo3d/>`__: 3D scenes of a few hundred triangles on a landscape screen, shown for 20 seconds each with a fade
  to white in between (click or tap to go on at once). The meshes and textures are constant data generated from glTF
  (``gltf2cpp --vertex-format packed``), and much of the picture is painted by :doc:`custom shaders <gfx3d/shader>`.
  The first scene, "plant by the window", is an umbrella plant on a window sill between lace curtains moving in a breeze:
  the blurred garden, the sunlight and shadows on the sill, the terracotta, the drops of water and the lace are span shaders
  (the lace read from a 4-bit array instead of a texture), the leaves' two-sided lighting and the curtains' motion vertex
  shaders, and the breeze is 1/f noise. The second, "snowy mountain", stands on a glacier in a wide, winding U-shaped
  valley, with a range of snowy peaks beyond the clouds and diamond dust in the air: the ground is one heightfield made
  into a mesh that is fine only where the camera would see the difference (outlines, light, snow), its vertices carrying
  the light with the shadows and how well the snow lies (hollows and gentle slopes, not ridges or steep faces); one span
  shader turns that into rock, snow, ice and light blue crevasses with noise and formulas, and the haze is added by the
  vertex shader. The third, "nightmare city", looks from a dark, wet back street in bluish greys at towers under an
  overcast sky lit by the city, with lamps, lit windows, signs and vending machines glowing in the dark and a light
  drizzle seen only in their light: the buildings are black, and poles, wires and what stands on the roofs give the
  street its outline where it stands against the light (the asset script leaves out what would only stand against the
  walls); the towers' floors and windows, the overcast, the lights and the grey grain of the wet asphalt are span
  shaders, and the water in the street's sunken middle, its shore ragged by noise, mirrors a 4-bit picture of the
  towers and streaks of the lights. Red warning lights fade in and out on the towers, and aircraft fly
  slowly past them. The fourth, "arowana tank", is a tank with glass all round in the middle of a dark pillar, lit by its
  ceiling, with sand, rocks, swaying water plants and bubbles, and an arowana swimming slowly round: a vertex shader bends
  the fish along its spine and beats its fins, and a span shader lights its skin with a normal map
  (``Material::normalMap`` and the tangents from gltf2cpp) and a gloss that shimmers from violet to gold; caustics drift
  over the sand, the rocks and the fish, the surface seen from below lets the ceiling's light through its waves more
  the nearer it is, and the rows of lights in the room's ceiling are mirrored on the front glass. No camera goes behind the
  tank, so the faces that look only backwards are left out of the model. The frame rate (bottom left) and the renderer's statistics (arena use, triangles and spans; bottom
  right) are drawn on the screen, and the logo at the top left.

- `demorig <../example/demorig/>`__: Animates a DragonBones character (converted with ``dbones2cpp``) with ``rig::Instance``.
  Behind the character, two instances of an animated SVG (``assets/2d/pop_star.svg``, converted with ``svg2cpp``)
  alternately pop every second at a random position, size and angle. The (AA) button at the bottom left
  toggles antialiasing (pictures and area fills).
  The 24 fps animation is interpolated every frame, and a ring of additive rectangles circles the character as it bobs up and down.
  Drawing in the order: back half of the ring, character up to behind the left arm (``draw(g, 0, k)``), front half of the ring, rest of the character (``draw(g, k, n)``),
  brings only the left arm in front of the ring. In the background, the same colorful line and filled stars as demo2d
  fall diagonally while rotating. The (+) / (-) buttons at the right edge zoom in / out by factors of 2 (1/4 to 16x, changing smoothly),
  and dragging anywhere else (swiping on a touch panel) scrolls. The frame rate and zoom factor are shown at the top left.
  The part of the character under the mouse cursor (or touching finger) glows pink. Every frame, the pointer position is
  mapped back to armature coordinates and converted, starting from the last slot in draw order, into each slot's image coordinates (``armatureToAttachment()``)
  to find the first slot that hits an opaque pixel (i.e. the frontmost part); custom painting is enabled only for that slot
  (``setCustomPaint()``), and ``rig::SlotPainter`` draws a silhouette with ``drawSilhouette()`` instead of the image.
  Append ``?screen=WxH`` to the URL to change the screen size (e.g. `320x240 <../example/demorig/?screen=320x240>`__;
  the default is 480x320).
- `grassland3d <../example/grassland3d/>`__: A meadow under a summer sky. A demo made for the M5Stack CoreP4X (480x480);
  the whole world is generated procedurally (``world.cpp``: hills, flower fields and cloud density from value noise, trees and rocks from seeded placement).
  The terrain (``terrain.cpp``) is 4 nested rings centered on the camera (cells 0.5 / 2 / 8 / 32 m, each ring snapped to its grid);
  heights, normals and sand fractions are cached per ring and rebuilt only when the snap position moves.
  Grass (``grass.cpp``): a single span shader paints all rings like fur. The pixel's line of sight is lowered layer by layer from the top of the grass
  (above the mesh, up to about 0.3 m) down to the mesh (2 to 20 layers depending on the grass's on-screen height), and where it hits the blade height map,
  the height there and the per-blade tint look up a color table prepared for each brightness and haze step. The height map (1 m square, 128x128,
  mipmapped) is made at startup by drawing blades one by one; there is no texture with a picture of grass.
  The tint varies between dark green, bright green and yellow-green, mottled with noise at 3 scales (2 / 8 / 47 m), and within 4 m in height of the lake surface
  it shifts toward yellow-green the closer it is to the water (``patchOf()``).
  The search starts slightly above the results of the left neighbor and the row above, and 2 pixels share one search, so there are about 1.5 lookups per pixel.
  The vertex colors are not colors but values passed to the shader (brightness = slope orientation and cloud shadow, steepness at which the line of sight hits the ground, sand fraction).
  Everything else (position, grass height, color mottling, distortion to hide tile repetition, wind that tilts blades by shifting the line of sight) is computed every 32 pixels
  (every 64 pixels near the camera). When the frame time exceeds the target, the number of layers is reduced.
  The sharpness of cloud shadow edges is set by ``SHADOW_BEGIN`` and ``SHADOW_FULL`` in ``world.hpp``.
  Lakes (``water.cpp``): hollows below the water level (``World::waterLevel()``, 10% up from the bottom of the meadow's elevation range) are water.
  The terrain mesh is cut by the water plane (cells below the water are omitted, and triangles crossed by the shore are clipped to the plane on the CPU, with the intersection points placed
  after the ring's grid vertices). This way the water sheet meets the ground at the mesh's own waterline, and the renderer does not need to sort the ground dipping below the water against the sheet
  (the renderer decides front and back per interval of overlapping spans, so without the cut, distant shores become jagged
  span by span). The water surface is a fan-shaped sheet centered on the camera (the fan behind is omitted), and
  objects standing in the water (rocks) are sorted against the sheet per span and sink. The color is painted by a span shader
  (:doc:`gfx3d/shader`; this sample is built with ``SHAPOGFX3D_SHADER=1``, which is required).
  The water slope is the sum of 16 sine waves with wavelengths of 0.2 to 20 m, each traveling in its own direction at the deep-water wave speed for its wavelength, so
  the same pattern never repeats (each row uses the 8 that suit its resolution). Since the camera does not roll, points on the water move
  evenly along a row, and the phase of every wave is a linear function of the column. The slope is computed every 8 pixels and linearly interpolated in between; the 3 long waves
  shift the phases of the others, and wind unevenness varies the strength. The color comes from a table indexed by the elevation the water reflects (row elevation + slope):
  the sky (``Sky::rowColor``) and the water's own color mixed in a Fresnel-like ratio, with one table prepared per haze step.
  On top of that come reflections of hills and trees across the water (an outline computed every 8 columns from the mesh heights as "down to which row the image reaches";
  up to 2 layers of land, near and far; clouds, rocks and cubes are not reflected), sun glitter (where the slope is close to the slope that reflects the sun),
  and sand in the shallows (from a 256 x 256 table of water depth at 4 m spacing, made at startup) are layered. Setting
  ``GRASSLAND3D_WATER_DETAIL`` in ``water.hpp`` to 1 omits the glitter, and 0 omits the reflections too
  (the lake in the cubes' environment map is computed separately by envmap.cpp).
  The water's edge is sand: up to about 0.2 m above the water it is sand (wet-colored at the waterline), turning into grass by about 0.5 m, and the width
  varies along the shore (``World::sandiness``, ``SAND_FULL`` and ``SAND_END`` in ``world.hpp``). The grass shader
  makes sand up to a height that depends on the sand fraction, so taller blades remain closer to the water. On the outer rings, triangles are cut again at the height where the sand ends.
  Trees do not grow in water, and flowers grow only at heights where no sand appears (1 m or more above the water). Rocks that are completely submerged are omitted, butterflies and the camera stay above the water (the director's ground
  becomes the water surface below the water, and lake shots prefer viewpoints from the shore), and when the sun reflected in the water is visible above the water, a
  lens flare appears there (``Water::sunImage``).
  Trees and rocks (``flora.cpp``) are billboards with textures into which the meshes are drawn at startup; only nearby ones become the meshes themselves
  (on top of the renderer's lighting, a vertex shader applies cloud shadow and haze as a single value per object).
  A tree billboard is not a single quad: the colored extent in the picture is measured to split it into two strips, a narrow one for the trunk and a wide one for the crown,
  reducing scanning of transparent areas. Half of the trees are shrubs, shaped as just the upper half of a crown showing above the ground
  (in the distance, a single card stood up so that the center of the tree picture's crown is at the ground).
  The largest tree is 3 times the size of the smallest (4 to 12 m). Trees loosely gather in places lower than their surroundings, such as basins, valleys and lakesides,
  and only rarely grow on hilltops (for each cell of a 32 m grid, ``World::lowness`` computes the fraction of ground within 60 m and 120 m that is higher than the cell,
  and a logistic curve of that fraction is used as the probability of keeping a tree).
  From the base of a broadleaf tree's trunk, 3 roots (triangular pyramids the same color as the trunk) extend toward the ground, the trunk splits into 4 branches below the crown, and the crown (``crown.cpp``) is a cluster of 42 leaf balls.
  The line of sight is intersected with 4 shells per ball (sparser leaves toward the outside, the innermost closed), a leaf-shape table is looked up to decide hits,
  and the result is lit with the normals of the ball and of the whole crown. Computing every pixel every frame is heavy, so the crowns of nearby trees (up to 10) are kept as "brightness pictures" of
  64 to 256 pixels square depending on their on-screen size; when the viewing angle shifts by about 1 pixel, the other picture is redrawn 4096 pixels per frame
  and then swapped in. The picture is stood up in 3D space facing the eye at the time it was drawn, and a span shader applies color, haze and cloud shadow
  as it pastes it. The hole-free central part is split off into an opaque sheet so that whatever is hidden behind it is not drawn.
  Distant tree pictures are drawn with the same crown.
  Rocks are 320-triangle spheres carved with 13 planes and roughened with noise (3 kinds), with moss and shading of hollows in the vertex colors, and cracks and lichen in a
  128x128 stone texture made at startup. Parts near the ground are pulled by a vertex shader toward the surrounding grass or sand color
  (``Grass::averageColor``), so they blend in as if growing out of the ground. Distant rock pictures are painted the same way). Billboards stand on the ground drawn by the terrain mesh,
  not the height field (``Terrain::heightAt`` follows the mesh triangles), so they don't float even where a coarse distant ring crosses
  a slope. Flowers are at most one per 1 m cell within 48 m (everywhere, more where the density map is dense),
  visited in 4 m blocks (density and visibility tests per block, nearest first), each tilted up to 20° in its own direction
  (so LOD switches are less noticeable), and sway in the wind.
  There are 3 LOD levels by on-screen size: about 18 pixels or more is polygons (5 hexagonal petals,
  white at the base and colored toward the tip, bent into a cup; the stem is a thin triangle facing the camera; 21 triangles in total),
  4 pixels or more is a billboard of a picture of those polygons drawn from the side, slightly above (tinted by vertex color, with a line-segment stem up to 60% of the card distance),
  and anything farther is a point (2 pixels, or 1 pixel even farther).
  The sky (``sky.cpp``) gradient is a sheet placed at the very back, painted by a span shader with a color per row
  (it covers the whole screen, so there is no background clear).
  Clouds are sheets with alpha textures, and the sun is a glow and lens flare; the flare strength varies with the cloud density toward the sun,
  and small flares also appear at the position of the sun's image reflected on cube faces (a face is a flat mirror, so a ray is cast from the eye in the direction of the sun
  mirrored by the face, and the point where it meets the face's plane is the image. It appears only while the image is inside the face and no other cube is between it and the eye
  (slab tests of the segment to the image against the other 7 cubes), and disappears the moment it leaves the face.
  While a cube hides the sun, the sun's flare does not appear). White butterflies (``butterflies.cpp``) flap
  their wings (outlines spanned as fans: hexagons in the distance, decagons within 6 m of the camera) while dropping
  additive 1-pixel scales (``POINTS``). Eight mirror cubes 88 m on a side (``cubes.cpp``)
  turn slowly 200 m up in the sky (one at a time, a quarter turn each), and at startup the surrounding world as seen from the center of the block is
  ray-traced into a 512x512 environment map (``envmap.cpp``) for the renderer's ``ENV_MAP``. One ray is cast per texel;
  above the horizon it gets the sky gradient, the sun's bloom and disc, and clouds; below, the terrain (the ray marches along ``World::heightAt``,
  with slope shading, flowers and cloud shadows, fading into haze with distance, and the lake color where it meets the water first); tree crowns and rocks are treated as ellipsoids
  and mixed in by the fraction of the texel's cone they cover (so things smaller than a texel still leave their color). Clouds are taken from the same pictures as the billboards floating in the sky.
  This takes several seconds on the device, so a progress gauge is shown on screen meanwhile (``Demo::setProgress`` and ``Demo::drawGauge``).
  Because environment map coordinates are linearly interpolated between vertices, on faces close enough to
  cover the screen the interpolation error becomes visible (the horizon is a curve in the map, so a straight line of coordinates across a face can go
  sky → ground → sky). So faces toward the camera are subdivided into a grid that is finer the closer they are, up to 6x6, before being submitted, and back faces are not submitted. The director (``director.cpp``) switches cuts every 20 seconds
  (it frames cubes, trees, rocks, flowers, butterflies or scenery off the center of the screen, moves with one of pan, dolly, zoom, tilt,
  orbit or rise, and fades out / in through white. It doesn't pick viewpoints inside trees, shrubs or rocks,
  avoids spots right next to them, and shortens moving cuts so that their end point stays out of them). A tap or click immediately
  starts the fade-out (the camera keeps moving until the screen is white, without jumping). The frame rate is shown faintly at the top right.
  ``?screen=WxH`` changes the screen size (e.g. `480x480 <../example/grassland3d/?screen=480x480>`__; the default is 480x320).
- `shader3d <../example/shader3d/>`__: A showcase of custom shaders (:doc:`gfx3d/shader`). A cube, sphere or torus spinning in front of a checkerboard is drawn
  with no shader (gray), water, ice, rock, metal, grass, reptile scales, lava, toon or wood grain. The top buttons choose the model and
  the bottom buttons the shader. Dragging the model rotates it (auto-rotation resumes 3 seconds after release), and
  dragging the arrow changes the direction of the parallel light (the light is limited to the hemisphere on the viewer's side of the screen).
  No image textures are used. ``SHAPOGFX3D_SHADER=1`` is required. It works as follows (``shaders.cpp``).

  - The vertex shader puts the normal into the vertex color and passes it to the span shader. The span shader finds the point on the model
    from the screen position and depth (``eachPixel()``). It computes exactly every 4 or 8 pixels and linearly interpolates in between.
  - Patterns such as rock, lava and wood grain are made from 3D noise at that point (``Field``, a 16x16x16 table of random numbers), so there are no UVs and no seams.
    The normal is tilted by the noise gradient to add bumps. Slowly varying noise is computed every 4 pixels and interpolated.
  - Ice takes advantage of the fact that the background checkerboard can be computed, and directly computes the color at the end of the refracted line of sight. It does not read already drawn pixels, so
    it also works with band-by-band drawing.
  - Grass advances the line of sight from the surface of the mesh inflated by the blade height and draws where it hits the blade height map. If it doesn't hit,
    nothing is drawn, so blades appear on the silhouette too (hence ``BlendMode::ALPHA``).
  - Reptile scales are arranged in rows offset by half a scale and are examined starting from the scales that overlap on top. Colors are decided by noise at the scale's center, so
    the pattern is not broken within a scale.
  - The toon outline is a second copy of the model, slightly inflated in the vertex shader, turned inside out and painted black.

  The button pictures are drawn at startup with the same renderer and shaders. The default screen is 360x480; change it with ``?screen=WxH``
  (portrait only; e.g. `240x320 <../example/shader3d/?screen=240x320>`__).

All except shader3d draw into a 480x320 (for demorig and grassland3d, the specified size) RGB565_SWAPPED buffer, and ``docs/viewer.js`` expands RGB565_SWAPPED onto the canvas.

Sources
================================================================================

.. csv-table::
   :header: "Path", "Contents"

   "``example/wasm/demo2d/``", "``main.cpp`` (WASM exports and the native ``main()``), ``Makefile``, ``CMakeLists.txt``"
   "``example/wasm/demo3d/``", "Same as above"
   "``example/common/demo2d/``", "The demo2d scene (``scene.cpp``). Has 2 layouts, 480x320 and 320x240 (compact), and can be drawn in bands"
   "``example/common/demo3d/``", "The demo3d scenes (one class each, ``plant_by_the_window.cpp``, ``snowy_mountain.cpp``, ``nightmare_city.cpp``, ``arowana_tank.cpp``) and their sequence, fades and on-screen display (``demo3d.cpp``). Depends only on ShapoGFX and is shared by the WASM, RP2350 and CYD versions. ``model/`` holds the headers generated from ``assets/3d/`` with ``make -C example/wasm/demo3d model``"
   "``example/wasm/demorig/``", "``main.cpp`` (WASM exports and the native ``main()``), ``Makefile``, ``CMakeLists.txt``"
   "``example/common/demorig/``", "The demorig scene (``scene.cpp``) and view, buttons and FPS display (``demorig.cpp``). Depends only on ShapoGFX and is shared by the WASM and M5Stack versions. ``model/rgb_chan.hpp`` and ``model/pop_star.hpp`` are generated from ``assets/2d/`` with ``make -C example/wasm/demorig model``"
   "``example/wasm/grassland3d/``", "``main.cpp`` (WASM exports and the native ``main()``), ``Makefile``, ``CMakeLists.txt``"
   "``example/common/grassland3d/``", "The grassland3d scene (``grassland3d.cpp`` and files for the terrain, grass, flowers/trees/rocks, sky, butterflies, cubes and director). Depends only on ShapoGFX and is shared by the WASM and M5Stack versions"
   "``example/wasm/shader3d/``", "``main.cpp`` (WASM exports and the native ``main()``), ``Makefile``, ``CMakeLists.txt``"
   "``example/common/shader3d/``", "The shader3d screen and controls (``shader3d.cpp``), shaders (``shaders.cpp``), and model meshes and formulas (``models.cpp``). Depends only on ShapoGFX"
   "``example/cyd/demo3d/``, ``example/cyd/shader3d/``", "ESP-IDF projects for the Cheap Yellow Display versions of demo3d and shader3d (below). Demo and board components are in ``example/cyd/components/``"
   "``example/m5cores3/demorig/`` etc.", "ESP-IDF projects for the M5Stack versions of demorig (below)"
   "``example/m5corep4x/grassland3d/``", "ESP-IDF project for the M5Stack CoreP4X version of grassland3d (below)"
   "``example/m5cores3/grassland3d/``", "ESP-IDF project for the M5Stack CoreS3 version of grassland3d (below)"
   "``example/m5common/``", "Common components for the M5Stack versions (ShapoGFX, the common code of demorig / grassland3d, and front ends using M5Unified)"
   "``example/rp2350-touch-lcd-2/``", "demo2d / demo3d / demorig / shader3d for the Waveshare RP2350-Touch-LCD-2 (Pico SDK projects, below)"
   "``example/picosystem/demo3d/``", "demo3d for the Pimoroni PicoSystem (RP2040, a Pico SDK project, below)"
   "``example/rp2common/``", "Common parts of the RP2350 versions (board definitions, clock setup, panel and touch drivers, dual-core frame loop)"
   "``docs/``", "``viewer.js`` (common viewer), ``site.js`` (header, demo tabs and size selector of the demo pages), ``style.css``, and each demo's ``example/<name>/index.html`` and ``.wasm``"

The native versions write one frame to a PPM file (to check behavior without a browser).

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
   ./build/example/wasm/demo3d/demo3d frame.ppm 1.5    # the 2nd argument is elapsed seconds
   # demo2d: elapsed seconds, screen size (320x240 or smaller uses the compact layout), number of bands
   ./build/example/wasm/demo2d/demo2d frame.ppm 1.5 320x240 4
   # demorig: elapsed seconds, screen size, zoom, scene point at the screen center, number of bands, antialiasing (1),
   # pointer screen coordinates (the part under it glows)
   ./build/example/wasm/demorig/demorig frame.ppm 1.5 320x240 16 160 120 5 1 200 100
   # grassland3d: elapsed seconds, screen size, number of frames, frame interval (s), environment map output directory (optional).
   # Multiple frames go to frame-000.ppm, frame-001.ppm, ...; the cubes' environment map (envmap.ppm) is written to the output directory
   ./build/example/wasm/grassland3d/grassland3d frame.ppm 3 480x480 6 10 envmap_dir
   # Environment variables: GRASSLAND3D_SUBJECT=n makes every shot use one subject, GRASSLAND3D_CAMERA=x,y,z,yaw,pitch
   # (m, degrees) fixes the camera there, GRASSLAND3D_TWO_ARENAS=1 uses the two-scene form (assembling the next frame while drawing the previous one)
   # (0 cubes, 1 trees, 2 rocks, 3 flowers, 4 butterflies, 5 scenery, 6 lake)
   GRASSLAND3D_SUBJECT=6 ./build/example/wasm/grassland3d/grassland3d lake.ppm 24 480x480 6 20
   # shader3d: model (0 cube, 1 sphere, 2 torus), shader (0 to 9, in button order), elapsed seconds, screen size, number of bands, light direction x,y,z
   ./build/example/wasm/shader3d/shader3d frame.ppm 1 5 2 240x320 4 0.6,0.2,0.7

Building for WASM
================================================================================

`Emscripten <https://emscripten.org/>`__ is required.

.. code-block:: sh

   (cd example/wasm/demo2d && make)   # docs/example/demo2d/demo2d.wasm
   (cd example/wasm/demo3d && make)   # docs/example/demo3d/demo3d.wasm
   (cd example/wasm/demorig && make)  # docs/example/demorig/demorig.wasm
   (cd example/wasm/grassland3d && make)  # docs/example/grassland3d/grassland3d.wasm
   (cd example/wasm/shader3d && make)  # docs/example/shader3d/shader3d.wasm
   ./launch_web_server.sh             # serve docs/ at http://localhost:52880/

It uses ``fetch()``, so it does not work from ``file://``. The WASM binaries are committed to the repository, so
``docs/`` can be published on GitHub Pages as it is.

demo3d and shader3d on the Cheap Yellow Display
================================================================================

demo3d and shader3d also run on the Cheap Yellow Display (ESP32-2432S028R, 240x320, resistive touch). They are ESP-IDF 5.5
projects and use no external components.

.. code-block:: sh

   cd example/cyd/shader3d   # or example/cyd/demo3d
   ./build.sh          # build (ESP-IDF from IDF_PATH, default ~/esp/esp-idf)
   ./run.sh [PORT]     # build and flash
   ./monitor.sh [PORT] # serial log (frame rate and processing times every 2 seconds)

Screen orientation, touch coordinates and color order differ between units, so calibrate by following the on-screen instructions at the first boot. The result is saved in NVS.
Resetting while touching the screen redoes the calibration.

The frame rate is 18 (grass) to 42 (no shader) fps with the sphere, and about 13 fps for grass on the heaviest model, the torus.
Only the 174 rows containing the model are drawn and transferred every frame, and the buttons are redrawn only when the selection changes.
Each 32-row strip is drawn by the 2 cores sharing it 4 rows at a time, while the previous strip is sent by SPI DMA.

demo3d turns the screen to landscape (320x240; ``cyd::Board::init(stripH, true, strips)``) and sends the picture as a stream of short strips
(:doc:`gfx2d/strip_queue`): a ring of 8 strips of 8 rows, each core taking the next strip and drawing the scene and the overlay into it.
Its RAM is the renderer's 104 KB arena and the ring (41 KB; two 80-row strips took 102 KB for the same frame rate within 3%), which leaves 111 KB of heap
to an application; the scenes' meshes and textures stay in flash.
The code of the renderer and of the scenes runs from IRAM (``example/cyd/components/demo3d/linker.lf.in``): from flash it
competes with the textures for the 32 KB flash cache, which cost a third of the frame rate. Measured (2026-12-18, over a showing
of each scene): 20.5 to 25 fps (plant by the window), 20.5 to 23 fps (snowy mountain), 17.5 to 20 fps (nightmare city),
24.5 to 27 fps (arowana tank, whose code stays in flash, since the IRAM is full).

demorig on M5Stack
================================================================================

demorig also runs on the M5Stack CoreS3 and Tab5. These are ESP-IDF 5.5 projects that use
M5Unified / M5GFX for screen initialization and the touch panel (dependent components are downloaded on the first build).
ShapoGFX is included by using the repository itself as a component (see "Using with ESP-IDF" in :doc:`intro/getting_started`).

.. csv-table::
   :header: "Model", "Project", "Screen", "Controls"

   "M5Stack CoreS3", "``example/m5cores3/demorig/``", "320x240 (SPI 40 MHz)", "Buttons and swipes"
   "M5Stack Tab5", "``example/m5tab5/demorig/``", "Drawn at 640x360 and scaled 2x by the PPA to 1280x720", "Buttons and swipes"

.. code-block:: sh

   cd example/m5cores3/demorig
   ./build.sh          # build (ESP-IDF from IDF_PATH, default ~/esp/esp-idf)
   ./run.sh [PORT]     # build and flash
   ./monitor.sh [PORT] # serial log

Frames are drawn in 60-row strips. Core 0 draws the upper half of a strip and core 1
the lower half simultaneously, and while a finished strip is sent by SPI DMA (PPA on the Tab5), the next strip is drawn
into the other buffer. Every 2 seconds the serial log shows the frame rate, zoom factor and per-frame times
(scene update, core 0 / core 1 drawing, core 1 waiting, panel transfer waiting).
Building with ``idf.py -DM5DEMORIG_DUAL_CORE=0 build`` draws on core 0 only (for comparison; ``-DM5DEMORIG_DUAL_CORE=1`` restores it).
The M5Stack versions use per-image textures (``model/rgb_chan_sep.hpp``, ``--atlas-width 0``) instead of an atlas.
The parts are read from flash through the cache, and without padding in the rows the cache lines per frame drop by a third
(3464 versus 5133 64-byte lines for rgb_chan). ``scene.cpp`` uses the header given by ``DEMORIG_MODEL_HEADER`` if it is defined.

The CoreS3 takes about 31 ms to send the full screen at SPI 40 MHz, so the frame rate is capped at about 32 fps.
The character is converted with ``--scale 0.4 --fit-rotate --out-format auto`` from the double-resolution assets
(``--atlas-width 0`` added for the M5Stack versions); ``--out-format auto`` turns every part except the tie and the bracelets
into key-colored RGB565, which is copied instead of blended, at the cost of hard edges on those parts.
Measured at 1x: CoreS3 27 fps, Tab5 56 fps with ``--out-format auto``, 24 fps / 42 fps with all parts in ARGB4444.
History (all ARGB4444): before ``--hull``, CoreS3 23 fps / Tab5 26 fps; with the atlas model, Tab5 30 fps.
The Tab5's large gain is determined by whether all the parts fit in the L2 cache (256 KB).
For how the options work, see "Choosing Options for Performance" in :doc:`../tools/dbones2cpp`. Zooming in on the character makes drawing heavier because the drawn area of overlapping parts grows
(320x240, x86-64 instructions executed: about 3.8 million at 1x versus about 8.4 million at 2x or more).

grassland3d on M5Stack CoreP4X
================================================================================

grassland3d runs on the M5Stack CoreP4X (ESP32-P4 400 MHz, 480x480 MIPI-DSI panel, touch).
Like demorig it is an ESP-IDF 5.5 project; it uses ``grassland3d`` (the scene) and
``m5grassland3d`` (a front end using M5Unified; the Tab5 version's PPA output generalized to rotation 0 and centering) from ``example/m5common/components/``,
with M5GFX / M5Unified pinned to 0.3.1.

.. code-block:: sh

   cd example/m5corep4x/grassland3d
   ./build.sh          # build
   ./run.sh [PORT]     # build and flash
   ./monitor.sh [PORT] # serial log

Scene update and drawing are pipelined. There are two scenes (two renderer arenas);
while core 1 draws the frame being displayed, core 0 assembles and sorts the next frame, then joins the drawing when done.
Frames are drawn in 40-row strips taken in turn by whichever core is free (an atomic counter); each core draws into one of its own 2 buffers (internal RAM)
while transferring the other to the DSI frame buffer with the PPA (each core has its own PPA client, so they don't wait for each other's transfers).
There is one render context per core. Touch input takes effect one frame later than without pipelining.
The demo's pool (2 MB) and arenas (512 KB x 2) are in PSRAM (thanks to the 256 KB L2 cache, the speed is the same as internal RAM).
Code runs from flash (QIO 80 MHz) and PSRAM (XIP). The grass density is adjusted to target a frame time of 1/20 second.
Every 2 seconds the serial log shows the frame rate, the update and per-core drawing times (with the number of strips drawn), the numbers of triangles, grass and line segments, and the time of each update stage.
Measured (2026-12-12): update 13 to 25 ms, core 1 drawing 18 to 35 ms (8 to 10 of 12 strips), core 0 2 to 4 strips (4 to 11 ms) after the update;
36 to 49 fps in most cuts, and 29 to 30 fps in cuts close enough that trees and rocks are drawn as meshes or where a cube covers the screen
(before pipelining: 26 to 38 fps and 21 to 22 fps).

grassland3d on M5Stack CoreS3
================================================================================

It also runs on the M5Stack CoreS3 (ESP32-S3 240 MHz, 320x240 SPI panel, touch) with the same components as the CoreP4X version.
The project is ``example/m5cores3/grassland3d/``, used the same way as the CoreP4X version.
For both, ``build_release.sh`` creates a release image to be written at address 0x0 in ``build_release/``.

PSRAM is slow, so the arenas holding triangles (96 KB x 2) and the code for the grass shader and 3D drawing are placed in internal RAM.
The terrain mesh has a quarter of the triangles (``GRASSLAND3D_TERRAIN_CELLS=8``). Small triangles break grass rows into short spans,
and per-span setup would take up most of the drawing time.
Frames are drawn in 16-row strips and sent by SPI DMA (40 MHz).
Measured (2026-12-14): 20 to 32 fps, and 20 to 26 fps in cuts where grass or trees fill the screen. Computing the environment map at startup takes about 7 seconds.

RP2350 version (Waveshare RP2350-Touch-LCD-2)
================================================================================

demo2d, demo3d, demorig and shader3d also run on the `Waveshare RP2350-Touch-LCD-2 <https://www.waveshare.com/wiki/RP2350-Touch-LCD-2>`__
(the -C with a camera as well). They are Pico SDK projects that use the 2-inch 240x320 panel (ST7789T3, SPI),
turned sideways at 320x240 except for shader3d (upright); all but demo2d are controlled with the touch panel (CST816D).

.. csv-table::
   :header: "Demo", "Project", "Controls"

   "demo2d", "``example/rp2350-touch-lcd-2/demo2d/``", "None (320x240 layout, FPS at the bottom left)"
   "demo3d", "``example/rp2350-touch-lcd-2/demo3d/``", "Touch to go on to the next scene"
   "demorig", "``example/rp2350-touch-lcd-2/demorig/``", "Buttons and swipes (same as the M5Stack version)"
   "shader3d", "``example/rp2350-touch-lcd-2/shader3d/``", "Buttons and drags (same as the browser version), 240x320 upright"

.. code-block:: sh

   cd example/rp2350-touch-lcd-2
   ./build.sh               # build all 4 (<demo>/build/<demo>.uf2)
   ./flash.sh demorig       # flash with picotool (copying the .uf2 to the RP2350 drive also works)

The Pico SDK is taken from ``PICO_SDK_PATH`` (default ``~/pico/pico-sdk``). The CPU runs in ARM (Cortex-M33) mode,
overclocked to 250 MHz (1.20 V), driving the panel SPI at 62.5 MHz. The flash clock is set to
clk_sys / 3 (83 MHz) before raising the clock. Since the SDK switches clk_peri to the 48 MHz
USB PLL when the system clock changes, clk_peri is set back to clk_sys / 2 (125 MHz).
After a reboot caused by a HardFault or hang, its details (PC, position of each core) are printed to serial at the next boot. As in the M5Stack versions, frames are drawn in 60-row strips,
with core 0 drawing the upper half and core 1 the lower half simultaneously, and the next strip is drawn while the previous one is sent by DMA.
demo3d uses a render context per core (``Config::renderContexts = 2``) and sends the picture as a stream of short strips
(``rp2common::Config::strips``, :doc:`gfx2d/strip_queue`): a ring of 8 strips of 8 rows (40 KB) instead of two 80-row strips (100 KB),
at the same frame rate or a little faster, which leaves about 64 KB of heap instead of about 4 KB. It keeps
the code of the renderer and of the scenes as well as the scenes' meshes and textures in RAM (read through the 16 KB XIP cache
for every pixel, the lace, then a texture, took a quarter of the frame). Measured (2026-12-18, each scene held):
34 fps (plant by the window), 31 fps (snowy mountain), 29 fps (nightmare city), 36 fps (arowana tank).
The arowana tank's code runs from RAM too, but its 115 KB of constant data stays in flash: in RAM it left 40 KB of heap,
too little for the two 50 KB strips, and the board reset over and over. For the same reason only the scene shown is alive:
the scenes share one block of storage and each is constructed anew when it is shown.
shader3d also runs the renderer and its shaders from RAM, and the cores take 4 rows of a strip at a time, as on the CYD,
since the model fills some rows more than others. Only the rows of the model are drawn and sent each frame.
Measured (2026-12-15): 29 fps for the sphere with the water shader (20 fps on the CYD).
The USB serial shows the clock setup at boot, then the frame rate and the time of each stage every 2 seconds.
For options (disabling the interpolator path, single-core drawing, rotating the screen 180 degrees, the atlas model for demorig, etc.) see
``example/rp2350-touch-lcd-2/README.md``.
Transferring one frame takes 19.7 ms, so the frame rate is capped at about 50 fps.

RP2040 version (Pimoroni PicoSystem)
================================================================================

demo3d also runs on the `Pimoroni PicoSystem <https://shop.pimoroni.com/products/picosystem>`__: an RP2040 (two Cortex-M0+ cores, no FPU, 264 KB of RAM)
with a 240x240 ST7789 on SPI. ``example/picosystem/demo3d/`` is a plain Pico SDK project (the PicoSystem SDK's 115 KB frame buffer would leave no room
for the renderer). Any button goes on to the next scene.

.. code-block:: bash

   cd example/picosystem/demo3d
   ./build.sh     # build/demo3d.uf2 (Pico SDK 2.3 or later in $PICO_SDK_PATH)
   ./flash.sh     # through a CMSIS-DAP probe; or hold X while switching on and copy the .uf2

- The library is built with ``SHAPOGFX3D_FIXED_POINT=1``, and the scenes' shaders compute in ``scalar``, so neither the vertex stage nor a shader
  calls the float library (:ref:`shader-scalar`).
- The frame is a stream of 8-row strips (a ring of 6, 23 KB) drawn by both cores and sent by DMA at 62.5 MHz; the arena is 80 KB with
  ``SHAPOGFX3D_COMPACT_RECORDS=2``. All of the renderer's code runs from RAM, the scenes' code, meshes and textures from flash.
- The backlight is driven by PWM at the PicoSystem SDK's default level (45% on); ``-DPICOSYSTEM_BACKLIGHT=100`` and the like change it.

Measured (2026-12-18, v1.25.1): 11.5 to 13.4 fps (plant by the window), 13.1 to 14.7 (snowy mountain), 11.3 to 14.0 (nightmare city) and
12.6 to 16.2 (arowana tank). See "Slow on a core without an FPU" in :doc:`performance_tuning` for how it got there.


Making a new demo
================================================================================

Copy an existing demo in ``example/wasm/`` and replace ``demo3d`` in the ``Makefile`` with the new name.
There are 5 exported functions, ``<name>_init``, ``<name>_frame(t[, yaw, pitch, dist])``, ``<name>_get_fb``,
``<name>_get_width`` and ``<name>_get_height``, and ``docs/example/<name>/index.html`` just calls
``buildDemoPage({demo, sizes})`` (``site.js``; add the demo to ``SITE_DEMOS`` there) and ``startDemoViewer({wasm, prefix, camera})``.
Passing ``screenQuery: true`` to ``startDemoViewer`` forwards the URL's ``?screen=WxH`` to ``<name>_set_screen(w, h)``, and
``pointer: true`` forwards mouse / touch input to ``<name>_pointer_down(x, y)``, ``<name>_pointer_move(x, y)`` and
``<name>_pointer_up()`` (used by demorig). If the module also exports ``<name>_pointer_hover(x, y)`` and
``<name>_pointer_leave()``, mouse movement without a button pressed and leaving the canvas are forwarded too.
