Fog, Depth Output and Depth Maps
################################################################################

Header: ``shapoco/gfx3d/gfx3d.hpp`` (``DepthMapWalker``: ``shapoco/gfx3d/shader.hpp``)

The renderer has no depth buffer: it resolves the depth of each row from its spans.
Three optional features use that depth anyway. Each is off by default and turned on
by its option (CMake option, Kconfig symbol or macro of the same name, see
:doc:`../intro/getting_started`):

.. csv-table::
   :header: "Option", "Feature"

   "``SHAPOGFX3D_FOG``", "Fog: primitives blended towards a color by their distance"
   "``SHAPOGFX3D_DEPTH_OUTPUT``", "``render()`` writes the depth of each pixel too, for post-processes such as ``depthOfField()``"
   "``SHAPOGFX3D_DEPTH_MAP``", "A depth map drawn from another point of view while the scene is built: shadow maps, read by span shaders"

With an option off its functions stay and do nothing, so the same application code
compiles either way. None of them takes memory from the arena.

The `depth3d <https://shapoco.github.io/sgfx-examples/depth3d/>`_ demo of
sgfx-examples uses all three, with buttons to switch them.

Fog
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void enableFog(const colorf &color, float start, float end)``", "Linear fog: none up to the distance ``start``, the fog color alone from ``end`` on"
   "``void enableFogExp(const colorf &color, float density, bool squared = false)``", "Exponential fog, ``1 - exp(-density d)``, or ``1 - exp(-(density d)^2)`` when ``squared``"
   "``void disableFog()``", "No fog"
   "``FogMode fogMode() const``", "``NONE``, ``LINEAR``, ``EXP`` or ``EXP2``"

The distance ``d`` is measured along the view axis (as OpenGL's eye-plane distance),
with a perspective or an orthographic projection. The settings are read by
``beginRender()``. Layers with ``LayerFlags::NO_DEPTH`` and the background are not
fogged, so set the clear color (or the sky drawn under the 3D picture) to the fog
color. Translucent spans take the fog weighted by their opacity; additive spans fade
instead of taking the color. Over a span shader's pixels the fog is blended after the
shader has drawn, unless the shader has ``ShaderFlags::NO_FOG``.

.. code-block:: cpp

   const colorf haze = {0.78f, 0.75f, 0.67f, 1};
   g3d.setClearColor(haze);
   g3d.enableFogExp(haze, 0.02f, true);  // nearly opaque at 100 units

The cost is a division per 32 pixels of a span and a blend per pixel (an untextured
span takes the fog in its colors, without a second pass).

Depth Output
================================================================================

.. code-block:: cpp

   struct DepthOutput {
     uint16_t *pixels = nullptr;
     int stride = 0;        // elements from one row to the next
     int16_t x = 0, y = 0;  // the screen position of pixels[0]
     int16_t rows = 0;
     float scale = 256.0f;  // output units per view-space unit
   };

   void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h,
               const Surface &dst, int16_t dstX, int16_t dstY,
               const DepthOutput *depth);

Each pixel of the rows ``[depth.y, depth.y + depth.rows)``, in the columns of the
region, gets the distance along the view axis times ``scale`` (0..0xFFFE), or 0xFFFF
where no opaque primitive with depth covers it. Rows of the output outside the region
of the call are rendered for their depth alone: a filter that reads the rows around a
band gets them from the same call. ``dst`` may be a ``Surface`` without pixels to
render the depth alone.

For streaming, ``StreamConfig::depth[ctx]`` gives each render context a buffer of
``(strip rows + 2 x depthMargin)`` rows, which the strip's overlay hook reads.

Depth of field
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct DepthOfField {
     float focus = 10.0f;    // the distance in focus (view-space units)
     float aperture = 1.0f;  // how fast the blur grows away from it
     float zone = 0.0f;      // |d - focus| / d below which nothing is blurred
     float scale = 256.0f;   // DepthOutput::scale of the depth
     int size = 2;           // 1..3: a box of 4, 8 or 16 pixels
     uint8_t weights[LUT_SIZE] = {};  // filled in by prepare()
     void prepare();
     int margin() const;               // rows above and below: 2^size
     int readRows(int h) const;        // rows[i] read: the even i below this
     size_t workBytes(int w, int h) const;
   };

   void depthOfField(const DepthOfField &dof, PixelFormat format,
                     uint16_t *const *rows, int x, int w, int h,
                     const uint16_t *depth, int stride, void *work);

Blurs what lies away from the distance in focus, in place, in an RGB565 or
RGB565_SWAPPED picture. A coarse blur in two layers: the region is brought down to half
the resolution and box-blurred there; each pixel is then blended from its own color
towards the blurred one by ``aperture x (|d - focus| / d - zone)`` (0 to 1), ``d`` being
its depth. Pixels of weight 0 are not written. Call ``prepare()`` after changing the
fields (it fills the table of weights by depth).

The blur reads ``margin()`` rows above and below the region, given as row pointers so
that they may lie apart from it: the region drawn straight into a strip, the margins
rendered into a buffer of their own. Only the even rows of the margins below
``readRows(h)`` are read; render those alone. The depth is the region's alone.
``work`` takes ``workBytes(w, h)`` bytes: 3840 for ``size = 2`` and a width of 480, whatever the height.

.. code-block:: cpp

   // One band of rows [y, y + H) drawn into `band`, the margins into `margins`
   const int M = dof.margin();
   DepthOutput out;
   out.pixels = depthRows, out.stride = W;  // W x H
   out.x = 0, out.y = y, out.rows = H;
   g3d.render(0, 0, y, W, H, band, 0, 0, &out);
   uint16_t *rows[H + 2 * M];
   for (int i = 0; i < H + 2 * M; i++) {
     const bool margin = i < M || i >= M + H;
     uint16_t *p = !margin ? bandRow(i - M) : marginRow(i < M ? i : i - H);
     if (margin && i % 2 == 0 && i < dof.readRows(H)) {
       // (a row above or below the screen: point at the edge's instead)
       g3d.render(0, 0, y - M + i, W, 1, marginSurface, 0, i < M ? i : i - H);
     }
     rows[i] = p;
   }
   depthOfField(dof, band.format, rows, 0, W, H, depthRows, W, work);

The margins are rendered twice (once more for the band above or below), which weighs more in short
strips. The blur does not keep the colors of things in focus out of the blurred
background around them (a halo), nor spread a blurred thing in front over what is in
focus behind it.

Depth Maps (Shadow Maps)
================================================================================

.. code-block:: cpp

   struct DepthMap {
     uint16_t *pixels = nullptr;  // width x height
     int16_t width = 0, height = 0;
     mat4f matrix = mat4f::identity();  // from the coordinates at beginDepthMap() to the map's clip space
     float screenToMap[16] = {};        // set by beginRender()
     static constexpr int TILE = 8;
     uint16_t *tiles = nullptr;         // optional: tileBytes() of memory
     int tileColumns() const; int tileRows() const; size_t tileBytes() const;
   };

.. csv-table::
   :header: "Member", "Description"

   "``void beginDepthMap(DepthMap &map)``", "Clears the map and draws the triangles added from now on into it too. Call after ``beginScene()`` where the current matrix holds the camera: ``map.matrix`` is relative to it (the world)"
   "``void endDepthMap()``", "Stops drawing into the map (``endScene()`` does too)"
   "``void setDepthMapFlags(uint32_t flags)`` / ``depthMapFlags()``", "``DepthMapFlags`` for the triangles that follow"

.. csv-table::
   :header: "DepthMapFlags", "Meaning"

   "``WRITE``", "Draw into the map (the default)"
   "``INCLUDE_ADD``", "Also the triangles of additive materials (left out otherwise)"
   "``MAP_ONLY``", "Into the map only, not into the scene: invisible shadow casters"
   "``CULL_FRONT`` / ``CULL_BACK``", "Leave out the triangles facing the map's viewer / facing away. ``CULL_FRONT`` keeps the faces turned away from a light, so lit faces do not shadow themselves"

A texel holds the nearest depth as the map's NDC z mapped to 0..65535. Texture alpha is
ignored. With ``tiles`` set, ``beginRender()`` records the nearest and the farthest
depth of each 8 x 8 texels, which lets span shaders pass over open ground and the
inside of shadows without reading texels.

.. code-block:: cpp

   static uint16_t mapPixels[256 * 176];
   static uint16_t mapTiles[32 * 22 * 2];
   DepthMap map;
   map.pixels = mapPixels, map.width = 256, map.height = 176, map.tiles = mapTiles;

   g3d.beginScene();
   g3d.lookAt(eye, target);
   const mat4f lightView = mat4f::lookAt(center + toSun * 60, center, {0, 1, 0});
   map.matrix = mat4f::orthographic(-15, 15, -10, 10, 30, 90) * lightView;
   g3d.beginDepthMap(map);
   g3d.setDepthMapFlags(0);  // the ground receives shadows, casts none
   putGround();
   g3d.setDepthMapFlags(DepthMapFlags::WRITE | DepthMapFlags::CULL_FRONT);
   putStones();
   g3d.endScene();

Reading a depth map in a span shader
--------------------------------------------------------------------------------

``DepthMapWalker`` (``shader.hpp``, see :doc:`shader`) splits a span into runs of
pixels with the same visibility from the map's viewer: 0 (hidden, in the shadow) to
``LIT_MAX`` (16, seen). ``bias`` is subtracted from the pixel's depth (map units)
against self-shadowing; ``filter`` weighs the 2 x 2 nearest texels for soft edges.

.. code-block:: cpp

   void groundSpan(const SpanShaderContext &ctx, SpanArgs &a) {
     const DepthMap &map = *(const DepthMap *)a.user;
     DepthMapWalker w(map, a, 48, true);
     int lit;
     while (int k = w.next(lit)) {
       SpanArgs part = a.first(k);
       part.setColor(lit == DepthMapWalker::LIT_MAX ? SUNLIT : lit == 0 ? SHADED : mix(lit));
       ctx.drawStandard(part);
       a.advance(k);
     }
   }

``Stats::depthMapTriangles`` counts the triangles given to the map.
