3D Renderer Concepts
################################################################################

Header: ``shapoco/gfx3d/gfx3d.hpp``

Rendering Flow
================================================================================

1. Pass the screen size and working memory (the arena) to ``init()``.
   For fine tuning, modify the ``Config`` obtained from ``defaultConfig()`` and pass it instead.
2. Every frame, submit the camera, lights and primitives between ``beginScene()`` and ``endScene()``.
   Vertex transformation, lighting and projection are done at this stage, and the results are kept in the internal triangle buffer.
3. ``beginRender()`` sorts the triangles by depth.
4. ``render(x, y, w, h, dst, dstX, dstY)`` rasterizes a rectangular area of the screen and writes it to a ``Surface``.
   You may call it as many times as you like for different areas.
5. Call ``endRender()``.

.. code-block:: cpp

   g3d.beginScene();
   g3d.lookAt({0, 3, 8}, {0, 0, 0});
   g3d.enableParallelLight({-0.5f, -1, -0.6f}, {1, 1, 1, 1});
   g3d.setMaterial(mat);
   g3d.putSphereUV({0, 0, 0}, 1.0f);
   g3d.endScene();

   g3d.beginRender();
   for (int y = 0; y < H; y += BAND_H) {
     g3d.render(0, y, W, BAND_H, band);   // draw and transfer band by band
     display.write(0, y, band);
   }
   g3d.endRender();

Since there is neither a frame buffer nor a Z buffer, the only RAM needed is "arena + transfer buffer".
The transfer buffer may be a ring of a few short strips: see "Example: Streaming Strips" in :doc:`graphics3d`.

Coordinate System
================================================================================

- Right-handed, compatible with OpenGL. In view space the camera looks toward -Z.
- Screen space has its origin at the top left, with y pointing down.
- Front faces are counterclockwise (CCW) in screen space. Backface culling is enabled by default and
  can be disabled with ``MaterialFlags::DOUBLE_SIDED``.
- All angles are in radians.
- The current transformation matrix is manipulated with ``loadIdentity()`` / ``translate()`` / ``rotate()`` / ``scale()`` / ``transform()`` / ``lookAt()``,
  and saved/restored with ``pushState()`` / ``popState()`` (depth 16). The material is also included in the stack.
- There is no dedicated camera API; the camera is built into the current matrix with ``lookAt()`` (or translation and rotation).
  The light direction of ``enableParallelLight(dir, col)`` is transformed by the matrix at the time of the call,
  so calling it after setting up the camera and before the model transformation makes it a world-space direction.

Lighting and Materials
================================================================================

Gouraud shading is used. The following color is computed for each vertex and linearly interpolated within a span.

.. code-block:: text

   color = ambient * environmentLight                 (when the environment light is enabled)
         + diffuse * parallelLight * max(0, n . -L)   (when the parallel light is enabled)

- If both lights are disabled, ``diffuse`` is used as the vertex color as is.
- If ``MaterialFlags::VERTEX_COLOR`` is set, the result above is multiplied by ``Vertex::color`` (RGB).
- If there is a texture, texels are modulated by the vertex color.
- With ``BlendMode::ADD``, the color is premultiplied by the opacity before being added.
- For environment mapping (``MaterialFlags::ENV_MAP``), see "Environment Mapping" below.
- When built with ``SHAPOGFX3D_GOURAUD=0``, the color of the first vertex of a primitive is used for the whole primitive
  (flat shading). Smooth curved surfaces get one color per face.
- Vertex normals must be unit vectors. If the 3x3 part of the current matrix is a product of rotation and uniform scale
  (which is usually the case), the light direction is transformed into model space once per primitive, and the per-vertex
  computation is a single dot product. With non-uniform scale or shear, and with environment mapping, normals are
  transformed into view space and normalized as before.

Environment Mapping
================================================================================

A material with ``TEXTURE | ENV_MAP`` in ``flags`` becomes a mirror reflecting its surroundings. The texture holds
the scenery in all directions of the world, and for each vertex the reflection vector of the view ray is computed and that direction is looked up
(``Vertex::uv`` is not used).

**Map format**: The map is an ordinary equirectangular panorama (longitude and latitude), as three.js and Blender use it. The top edge is the
zenith, the middle row the horizon, and the bottom edge straight down. The center is +X, to its right (``u`` = 0.75) is +Z, to its left (``u`` = 0.25) -Z,
and the left and right edges, -X, meet. Width and height must be powers of two; at 2:1 the texels are square at the horizon.
Directions and texture coordinates can be converted with ``envMapUV()`` / ``envMapDir()`` (``math3d.hpp``).

.. code-block:: cpp

   for (int j = 0; j < H; j++) {
     for (int i = 0; i < W; i++) {
       const g3::vec3f d = g3::envMapDir((i + 0.5f) / W, (j + 0.5f) / H);  // direction of this texel
       pixels[j * W + i] = g2::packRgb565Swapped(environment(d));          // color of the scenery in that direction
     }
   }

**World orientation**: The current matrix is the product of the camera and the object's pose, so tell the renderer where the camera part ends with ``setEnvironmentMapAxes()``.
As with world-space lights, call it right after setting up the camera. ``lookAt()`` with an empty stack
calls it automatically. The setting stays in effect until the next call and is not cleared by ``beginScene()``.
If it is never called, reflections follow the camera.

.. code-block:: cpp

   g3d.beginScene();
   g3d.translate(0, 0, -dist);
   g3d.rotate(yaw, 0, 1, 0);
   g3d.setEnvironmentMapAxes();   // the camera ends here
   g3d.setMaterial(matChrome);
   g3d.putTorus({0, 0, 0}, 1.0f, 0.35f);

**Accuracy**: Texture coordinates are linearly interpolated between vertices, so subdivide large flat mirrors close to the camera.
Triangles across the left and right edges of the map are drawn without a seam. In a triangle that contains the zenith or the point straight down,
the vertex nearest to it takes the azimuth in the middle of the other two: gradients come out correctly, but details exactly overhead or underfoot
smear within such a triangle.

.. _env-map-migration:

Maps made for version 1.31 or older
--------------------------------------------------------------------------------

.. warning::

   Version 1.32 changed the projection of environment maps, an incompatible change. A map made for an older version still compiles, but its
   reflections are wrong.

Up to version 1.31 all directions were in the circle inscribed in a square texture, with straight down at the center and the zenith on the
circumference. To move on:

- **A map computed by the program with** ``envMapDir()``: nothing to do but choose the size. ``2N`` x ``N/2`` takes the memory of the old
  ``N`` x ``N`` and has about the same resolution.
- **A map made by a script**: generate it again in the new projection.
- **A picture whose source is gone**: convert it with ``bin/envmap2equirect old.png new.png``, then run ``img2cpp`` as before.

Until then, ``SHAPOGFX3D_ENV_MAP_DISC=1`` (``CONFIG_SHAPOGFX3D_ENV_MAP_DISC=y`` on ESP-IDF) selects the old projection, for the renderer and for
``envMapUV()`` / ``envMapDir()``. The library and the application must be compiled with the same value; CMake and ESP-IDF pass it on.
**This option is deprecated and will be removed in a future version.**

Translucency
================================================================================

Triangles whose material ``blendMode`` is not ``NONE``, or whose texture is ``ARGB4444``, are treated as translucent.

- Opaque spans are managed in a list sorted by x, and where they overlap, the farther part is removed.
  Which one is in front is decided by the later layer if the layers differ, by the later-submitted one within a layer without depth,
  and by depth comparison otherwise
  (once per overlap, at its center; see `Intersecting Polygons`_).
  Within a layer, per-triangle sorting is not relied on, so the front-to-back order between large and small polygons comes out correctly.
- Translucent spans are managed in a back-to-front list, and are composited according to the blend mode after the opaque parts are drawn.
  They are tested against the opaque spans once those of the row are final, so the parts behind opaque geometry are dropped
  however the opaque and translucent primitives are interleaved in depth.
- With ``ARGB4444`` textures, the texel alpha is multiplied into the opacity per pixel.
  Texels with alpha = 0 are not drawn, so sprite-like billboard polygons with cut-outs can be made.

Intersecting Polygons
================================================================================

By default the renderer does not split polygons that pass through each other. Where two spans of a layer overlap on a row,
their depths are compared once, at the center of the overlap, and the nearer span is seen in all of it.
The line where two surfaces meet therefore comes out jagged, with steps as long as the overlaps.

Built with ``SHAPOGFX3D_INTERSECT=1`` (``CONFIG_SHAPOGFX3D_INTERSECT=y`` on ESP-IDF), the depths are compared at both ends of the overlap instead,
and where the order changes in between, the spans are cut at the pixel where they cross.
Both depths are linear along the row, so there is at most one such place per pair of spans.
Interpenetrating meshes then meet in a clean line, with the usual aliasing of an edge.

- It applies between opaque spans, and between a translucent span and an opaque one: a sheet of glass or water is blended where it is in front and hidden where it is behind.
- Two **translucent** primitives are not split against each other. They are composited in the order of their average depth.
- Between layers, and inside a layer with ``LayerFlags::NO_DEPTH``, the order of submission still decides.
- Nearly coplanar surfaces are not cut, but decided at the center as before. Move decals toward the viewer with ``setDepthBias()``.
- The cut takes no extra memory per triangle, but each one may add a span or two to the row: check ``Stats::spanPeak``.

The option costs a little rendering time in every scene, whether or not anything intersects
(0.3-3% in the scenes of demo3d, :doc:`../performance_tuning`), so it is off by default. Without it, avoid the jagged line by welding
the parts into one mesh, by dividing large polygons where they meet, or by drawing them in separate layers.

Points and Lines
================================================================================

``POINTS`` / ``LINES`` / ``LINE_STRIP`` / ``LINE_LOOP`` can be drawn with the same ``putPrimitive()`` as triangles.

- **No lighting**: The vertex color is ``diffuse`` (multiplied by ``Vertex::color`` with ``VERTEX_COLOR``).
  Textures, environment maps and backface culling are not applied.
- **Width**: Lines are fixed at 1 px; points are squares of ``setPointSize()`` (default 1 px).
- **Coverage**: Lines fill the same pixels as Bresenham (1 px per row for steep lines, 1 px per column for shallow lines). Both endpoints are drawn.
- **Near plane**: Lines are clipped in view space, so for a line extending behind the camera only the part in front is drawn. Points closer than the near plane are discarded.
- **Hidden line removal**: Lines and points also take part in depth resolution as ordinary spans, so parts hidden behind closer polygons disappear.
  Translucent ones (``ALPHA`` / ``ADD``) are composited in the same way.
- **Depth bias**: Overlaying a wireframe on the edges of filled polygons causes Z-fighting,
  so shift it slightly toward the viewer, e.g. ``setDepthBias(-0.002f)``, before drawing the lines (it also works for triangles).
- Points and lines also consume one record each in the triangle buffer (small records, since they have no texture).

.. code-block:: cpp

   g3d.setMaterial(matSolid);
   g3d.putCube({0, 0, 0}, {1, 1, 1});
   g3d.setMaterial(matWhite);
   g3d.setDepthBias(-0.002f);
   g3d.putWireCube({0, 0, 0}, {1, 1, 1});   // 12 edges
   g3d.setDepthBias(0.0f);
   g3d.putLine({-2, 0, 0}, {2, 0, 0});

Layers
================================================================================

A scene is a sequence of layers. **A layer opened later is always drawn in front of layers opened earlier**.
Opening layers from back to front is the application's responsibility; within a layer, the order is decided by depth as usual.
A scene that never calls ``beginLayer()`` is treated as a single layer and drawn as before.

- ``beginLayer(flags)`` closes the current layer and opens a new one.
  A layer is actually allocated only when its first primitive is submitted, so empty layers cost nothing.
  When the number of layers (``SHAPOGFX3D_LAYER_MAX``, default 8) is exhausted, the call is ignored and
  counted in ``Stats::layersDropped`` (subsequent primitives go into the current layer).
- ``endLayer()`` closes the current layer. Subsequent primitives go into a new layer with default flags
  (once ``SHAPOGFX3D_LAYER_MAX`` layers exist, they stay in the last layer, with its flags)
  (which is still in front).
- A layer with ``LayerFlags::NO_DEPTH`` has no depth at all.
  Submission order directly determines the front-to-back order (later ones are in front), the depth plane (12 bytes, 8 bytes with ``SHAPOGFX3D_DEPTH_BITS=16``) is omitted from the records,
  and no sorting is done. Suitable for backgrounds already arranged from back to front.
  ``setDepthBias()`` has no effect in this layer.

The order between layers is resolved when spans overlap, before any depth is compared. Separate layers therefore settle the order
of objects for which depth comparison gives the wrong one, such as a ground polygon extending far in depth and what stands on it.
For surfaces that really pass through each other, see `Intersecting Polygons`_.

.. code-block:: cpp

   g3d.beginScene();
   g3d.beginLayer(g3::LayerFlags::NO_DEPTH);   // background arranged from back to front
   drawBackground(g3d);
   g3d.beginLayer();                           // foreground uses normal depth resolution
   drawCharacters(g3d);
   g3d.endScene();

Background
================================================================================

Pixels not covered by any span are filled with the color set by ``setClearColor()``.
Calling ``disableClear()`` leaves the contents of the destination unfilled, so 3D can be overlaid on a background drawn with ``Graphics2D``.

Perspective Correction
================================================================================

The texture coordinate interpolation method is selected with the compile-time option ``SHAPOGFX3D_CORRECT_PERSPECTIVE``.

.. csv-table::
   :header: "Level", "Behavior", "Cost"

   "0", "Affine interpolation everywhere (large polygons warp PS1-style)", "None"
   "1 (default)", "Perspective-correct the first and last pixels of each drawn span, affine interpolation inside the span", "Per drawn span: 2 32-bit divisions and 4 32x16-bit multiplications (+ 2 divisions by the length); +12 bytes per triangle"
   "2", "Full correction. Interpolates (u/w, v/w, 1/w), divides every ``SHAPOGFX3D_PERSPECTIVE_STEP`` (default 16) pixels and interpolates linearly in between", "1 division per 16 textured pixels; +12 bytes per triangle"

At level 1, distortion disappears completely on horizontal surfaces (floors, ceilings) seen from a camera without roll.
On surfaces whose depth changes along the scanline (walls extending sideways), distortion remains inside spans,
so subdivide them or use level 2.

Spans that are opaque and flat (all vertex colors equal) with white color, and whose texture has the same format as the output (RGB565_SWAPPED for RGB565_SWAPPED output,
RGB565 for RGB565 output), copy texels as is (skipping expansion and color multiplication). Things like unlit
textured ground take this path (not used at correction level 2).

On RP2040 / RP2350, ``SHAPOGFX3D_RP2_INTERP`` (enabled by default when the Pico SDK's ``hardware_interp`` is available)
offloads texel address calculation for RGB565_SWAPPED, RGB565 and ARGB4444 textures (with a power-of-two stride)
to the SIO interpolator (``interp0``). For opaque, untextured, Gouraud-interpolated spans (RGB565_SWAPPED / RGB565 output),
``interp1`` steps red and green and returns the red-green part of RGB565 in a single read.
``render()`` saves and restores ``interp0`` and ``interp1`` of the calling core, so do not use them in interrupt handlers
that run during ``render()``.

Optional Features
================================================================================

Unused features can be removed at compile time. This reduces not only code but also working memory,
so more geometry fits in the same arena.
Members corresponding to removed features are simply ignored at run time (the same treatment as disabled pixel formats),
so scene data written for the full feature set still compiles and renders as is.

.. csv-table::
   :header: "Macro", "Appearance when set to 0"

   "``SHAPOGFX3D_TEXTURE``", "``Material::texture`` and the ``TEXTURE`` / ``ENV_MAP`` flags are ignored; drawn in the material's shaded solid color"
   "``SHAPOGFX3D_GOURAUD``", "The color of the first vertex of a triangle is used for the whole triangle. Smooth curved surfaces get one color per face"
   "``SHAPOGFX3D_BLEND``", "Everything is drawn opaque. Blend modes and the alpha of ARGB4444 textures are ignored"
   "``SHAPOGFX3D_LINES``", "Line primitives are not drawn (including ``putLine()`` and ``putWireCube()``)"
   "``SHAPOGFX3D_POINTS``", "Point primitives are not drawn"
   "``SHAPOGFX3D_SHADER`` (0 by default)", "``Material::shader`` is ignored and the standard drawing is used (:doc:`shader`)"
   "``SHAPOGFX3D_FOG`` / ``SHAPOGFX3D_DEPTH_OUTPUT`` / ``SHAPOGFX3D_DEPTH_MAP`` (0 by default)", "No fog, no depth output, no depth map (:doc:`depth`)"
   "``SHAPOGFX3D_INTERSECT`` (0 by default)", "The line where polygons pass through each other is jagged (`Intersecting Polygons`_)"
   "``SHAPOGFX3D_SKIN`` (0 by default)", "Skinned meshes stay in their bind pose (:doc:`rig`)"

However, since primitives are stored in record formats that hold only the attributes they need,
records are small even without removing features.
For example, even in a full-featured build, the record of a primitive with uniform vertex color and no texture
is the same size as in a build with both removed.
Record sizes in bytes on a 32-bit target at the default perspective correction level (the record alone; each primitive also takes an entry of 8 bytes with one render context):

.. csv-table::
   :header: "Record", "Bytes", "Compact 1", "Compact 2", "Chosen when"

   "Header and solid color", "44", "44", "36", "—"
   "+ Depth plane", "56 (52)", "52", "44", "Layer without ``LayerFlags::NO_DEPTH``"
   "+ Interpolated color", "72 (68)", "68", "60", "The 3 vertex colors differ (``SHAPOGFX3D_GOURAUD``)"
   "+ Texture coordinates", "100 (96)", "84", "76", "Textured material (``SHAPOGFX3D_TEXTURE``)"
   "All", "116 (112)", "100", "92", ""

Values in parentheses are for ``SHAPOGFX3D_DEPTH_BITS=16``. 16-bit depth shrinks the depth plane from 12 bytes to 8 bytes,
but the boundary of surfaces intersecting far away may shift slightly.

The columns "Compact 1" and "Compact 2" are the sizes with ``SHAPOGFX3D_COMPACT_RECORDS``.
Level 1 stores the gradients of the depth plane and of the texture coordinates as 16-bit values with a shift per plane
(the depth plane becomes 8 bytes at either depth precision, the texture part 12 bytes smaller).
Level 2 also stores the edge slopes of the header as 16-bit mantissas whose exponents sit in the low 5 bits of the edge x coordinates, making every record 8 bytes smaller.
Adjacent triangles still meet without gaps or overlaps, and the picture is practically the same (a pixel here and there where surfaces meet at nearly the same depth, or at line ends).
In the demo scenes the triangle buffer shrinks by 7-13% at level 1 and 17-19% at level 2, for a 1-4% lower frame rate (the setup packs the records, and the spans unpack them).
Interpolated colors are held as 8.8 gradients, so steep color changes exceeding 127 levels per pixel (such as a thin triangle seen edge-on)
are drawn in the solid color of the first vertex.

Removing a feature removes the corresponding record format and its code from the build.
A span is 16 bytes on 32-bit targets (x range, layer, pointers to the record and the next span), whatever the configuration.
Colors and texture coordinates are computed from the record's planes when the span is drawn.

Memory
================================================================================

The arena passed to ``init()`` is divided as follows (approximate, for 32-bit targets).

.. csv-table::
   :header: "Region", "Size"

   "Line buckets", "Screen height x 2 bytes"
   "Span search hints", "(Screen width / 16 + 1) x 4 bytes"
   "Layer table (``SHAPOGFX3D_LAYER_MAX`` entries, default 8)", "8 bytes each"
   "Matrix stack (``SHAPOGFX3D_STACK_DEPTH`` levels, default 16)", "About 1.1 KB"
   "Vertex cache (``SHAPOGFX3D_VCACHE_SIZE`` entries, default 64)", "About 3.5 KB (2.8 KB with ``SHAPOGFX3D_FIXED_POINT``)"
   "Span pool", "``Config::spanCapacity`` x 16 bytes (if 0, the default is 1/4 of the remainder clamped to 32-512 spans; usually 512 = 8 KB)"
   "Triangle buffer", "All the rest"

Since record sizes vary, the triangle buffer is a budget in bytes rather than a count.
Records grow downward from the end of the region, and entries (record position, a scanline link per render context and the row range: 8 bytes each with one context) grow
upward from the start; the buffer is full when they meet.
Usage and total are available in ``Stats::triBytes`` / ``Stats::triBytesTotal``.
For example, with a 128 KB arena at 480x320, the triangle buffer is about 111 KB with default settings,
holding about 910 full records, or about 1410 typical records of lit meshes (depth + interpolated color).
Note that records are referenced by 16-bit offsets, so the triangle buffer has an upper limit.
``init()`` chooses the offset unit from the region size: 4 bytes up to 256 KB (records need no padding),
8 bytes up to 512 KB (44 / 60 / 100 / 116-byte records grow by 4 bytes; with ``SHAPOGFX3D_COMPACT_RECORDS`` every record does), and 16 bytes up to 1 MB
(any arena beyond that is unused).

The span pool can be set explicitly with ``Config::spanCapacity``. Overflowing spans are not drawn and leave holes in the image,
so use a value with a margin over ``Stats::spanPeak`` (the peak of the worst frame).
Whatever you save goes directly to the triangle buffer.
The two fixed parts can be reduced with the level/entry count macros. A smaller vertex cache does not change the rendered result;
it only increases recomputation of shared vertices.
Overflowing triangles and spans are discarded for that frame; usage, peaks and discard counts can be checked with ``getStats()``.
The 2D API needs no memory other than the destination buffer.
A scene too large for the arena can be built in bands (:ref:`building-in-bands`).

.. code-block:: cpp

   g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
   cfg.spanCapacity = 128;    // measured peak plus a margin
   g3d.init(cfg);

When Triangles Are Discarded
================================================================================

The following triangles are discarded in ``putPrimitive()``.

- Straddling the near plane or lying closer than it (no clipping is done)
- Facing away with backface culling enabled
- Covering no scanline
- No room for the record in the triangle buffer (``Stats::triDropped``)
- Indices outside the vertex buffer (``Stats::badIndices``). This check makes it safe to draw mesh data of uncertain origin.

Multiple Instances
================================================================================

``Graphics3D`` keeps all its state in the object, so multiple instances can be used at the same time with separate arenas
(e.g. one for the screen and a small one for off-screen). It is movable but not copyable.
