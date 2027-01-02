Graphics3D API
################################################################################

Header: ``shapoco/gfx3d/gfx3d.hpp``

Data Structures
================================================================================

Vertex / VertexBuffer
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Vertex {
     vec3f position;
     vec3f normal;
     vec2f uv;            // unused with environment mapping
     gfx2d::Color color;  // ARGB8888. Used with MaterialFlags::VERTEX_COLOR (alpha is ignored)
   };
   constexpr gfx2d::Color VERTEX_WHITE = 0xFFFFFFFFu;

   // 16-byte packed vertex. Makes model data in flash smaller
   struct PackedVertex {
     int16_t position[3];  // coordinate = value * VertexBuffer::scale + bias
     int16_t uv[2];        // in units of 1/1024 (range -32 to 32)
     int8_t normal[3];     // in units of 1/127
     uint8_t color[3];     // R, G, B
   };

   // Tangent for normal maps (glTF TANGENT). xyz: direction in which u grows, model space, 1/127 units.
   // w: handedness +127 / -127; bitangent = cross(normal, xyz) * w (the direction in which v shrinks)
   struct PackedTangent {
     int8_t xyz[3];
     int8_t w;
   };

   struct VertexBuffer {
     uint16_t vertexCount;
     const Vertex *vertices;                // if nullptr, packed is used
     const PackedVertex *packed = nullptr;  // 16-byte vertices
     const FixedVertex *fixed = nullptr;    // 28-byte fixed-point vertices, if both above are nullptr
     vec3f scale = {1, 1, 1};               // coordinate scale of packed
     vec3f bias = {0, 0, 0};                // coordinate offset of packed
     const PackedTangent *tangents = nullptr;  // one per vertex, or nullptr. For vertex shaders only
     const SkinVertex *weights = nullptr;      // one per vertex, or nullptr: joints and weights (SHAPOGFX3D_SKIN)
   };

   // The joints of a skinned vertex: indices into the matrices of setSkin(), and weights out of 255
   // that add up to 255, the largest first (unused ones are 0, last)
   struct SkinVertex {
     uint8_t joints[4];
     uint8_t weights[4];
   };

A ``VertexBuffer`` can hold either 36-byte ``Vertex`` or 16-byte ``PackedVertex`` elements.
Packed vertex coordinates have the precision of the primitive's bounding box divided into 65534 steps, and normals are
unit length within about 1% error; both are well finer than the resolution of the output format.
Decoding happens only once per vertex (absorbed by the vertex cache), so the benefit is in flash usage.
``bin/gltf2cpp --vertex-format packed`` outputs this format
(:doc:`../tools/gltf2cpp`).

Whichever format a ``VertexBuffer`` points to, it carries ``packed``, ``fixed``, the scale and offset, ``tangents`` and ``weights``,
so it is 48 bytes on a 32-bit target (8 bytes for just a pointer and a count).
Buffers using ``Vertex`` pay these extra 40 bytes,
and packed vertices save 20 bytes per vertex.
With 2 or more vertices per primitive packing is smaller,
but the gain is small for models with many primitives of only a few vertices.

A buffer with ``weights`` is a skinned one: with ``SHAPOGFX3D_SKIN`` its vertices are moved by the joint matrices
of ``setSkin()`` as they are fetched (see "Skinning" below and :doc:`rig`). Without the option, or without matrices,
it is drawn as stored, in the bind pose.

Texture
--------------------------------------------------------------------------------

``gfx2d::Texture`` is used as is (:doc:`../gfx2d/surface`). Any enabled format can be used, but
the width and height must be powers of two.

Material
--------------------------------------------------------------------------------

.. code-block:: cpp

   namespace MaterialFlags {
   constexpr uint32_t TEXTURE = 1u << 0;       // use the texture
   constexpr uint32_t ENV_MAP = 1u << 1;       // use the texture as an environment map of all world directions
   constexpr uint32_t DOUBLE_SIDED = 1u << 2;  // draw both sides (backface culling disabled)
   constexpr uint32_t VERTEX_COLOR = 1u << 3;  // multiply by Vertex::color
   }

   struct Material {
     colorf diffuse;          // diffuse color. a is the opacity
     colorf ambient;          // ambient color
     const Texture *texture;  // nullptr if unused
     BlendMode blendMode;     // NONE, ALPHA, ADD
     uint8_t alphaCutoff;     // reserved (alpha threshold for MASK). 0 for now
     uint8_t wrap;            // reserved (texture wrap / sampling). 0 for now
     uint8_t shininess;       // reserved (specular exponent). 0 for now
     uint32_t flags;          // combination of MaterialFlags
     const Shader *shader = nullptr;  // custom shader (optional, see the "Custom Shaders" chapter)
     const Texture *normalMap = nullptr;  // tangent-space normal map (optional). For custom shaders only
   };

``alphaCutoff`` / ``wrap`` / ``shininess`` occupy what used to be padding, and the renderer does not read them
("Reserved for Future Extensions" in :doc:`scene`).

``normalMap`` is glTF's ``normalTexture`` (x along the tangent, y along the bitangent, z out of the surface,
each -1 to 1 stored as 0 to 255). Together with ``VertexBuffer::tangents`` it is passed through for
:doc:`shader`; the renderer itself ignores both, because per-pixel lighting does not fit the span stage of
the targets. A shader decides how much of the map it uses: a vertex shader reads the tangent with
``ctx.tangent()``, and a span shader samples the map or a texture of its own.

.. code-block:: cpp

   static const g3::Material matGlass = {
       {0.4f, 0.7f, 1.0f, 0.45f}, {0.4f, 0.7f, 1.0f, 1.0f},
       nullptr, g3::BlendMode::ALPHA,  0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED,
   };

Primitive
--------------------------------------------------------------------------------

.. code-block:: cpp

   enum class PrimitiveType : uint8_t {
     TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN,   // lighting, texture and culling
     POINTS, LINES, LINE_STRIP, LINE_LOOP       // no lighting, 1 px (points: pointSize), no culling
   };

For points and lines, see "Points and Lines" in :doc:`concepts`.

.. code-block:: cpp

   struct Primitive {
     PrimitiveType type;
     uint8_t flags;             // reserved (per-primitive options). 0 for now
     uint16_t indexCount;
     const VertexBuffer *vertexBuffer;
     const uint16_t *indices;
     const Material *material;  // if nullptr, the material set by setMaterial()
     const MeshCluster *clusters = nullptr;  // TRIANGLES only; nullptr: none
     uint16_t clusterCount = 0;
   };

``flags`` occupies what used to be padding, and ``indexCount`` was moved next to it. The struct is 24 bytes on a 32-bit target.

.. _mesh-clusters:

MeshCluster
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct MeshCluster {
     vec3f center;         // sphere around the triangles, in the space of the vertices
     float radius;         //   (after VertexBuffer::scale and bias)
     int8_t axis[3];       // cone around the normals of the windings: axis x 127
     int8_t cutoff;        // sine of the cone's half angle x 127, rounded up; 127: no cone
     uint16_t indexCount;  // the indices follow those of the cluster before
   };

Clusters divide the indices of a ``TRIANGLES`` primitive into consecutive runs of neighboring triangles with bounds (24 bytes each).
``putPrimitive()`` skips a cluster without reading its vertices when it lies outside the screen, outside the rows of
``setBuildRows()``, or when all of its triangles face away. The picture does not change. ``gltf2cpp --clusters 32`` generates
them (:doc:`../tools/gltf2cpp`); when they pay is told in "Building the scene (update) is slow" of :doc:`../performance_tuning`.

Nothing is skipped where the bounds do not hold: with a vertex shader, on a skinned buffer while ``setSkin()`` is in effect, and while a depth map is open.
Triangles of a ``DOUBLE_SIDED`` material are skipped by position only. The bounds are not checked, so clusters whose bounds
are too small make triangles disappear; indices beyond those of the clusters are always drawn.

Config / LayerFlags
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Config {
     int16_t screenWidth = 0, screenHeight = 0;
     void *arena = nullptr;   // working memory
     size_t arenaSize = 0;
     int spanCapacity = 0;    // number of spans per line (per rendering context). 0 for the default
     int renderContexts = 1;  // number of render() calls that can run concurrently (1 to 4)
   };
   Config defaultConfig(int16_t w, int16_t h, void *arena, size_t arenaSize);

   namespace LayerFlags {
   constexpr uint32_t NO_DEPTH = 1u << 0;   // no depth; order is decided by submission order
   }

Get the defaults from ``defaultConfig()``, modify only the members you want to change, and pass it to ``init()``.
Members may be added later with backward-compatible defaults.

Stats
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Stats {
     size_t arenaSize;      // size of the arena passed to init()
     size_t arenaUsed;      // amount actually used in the last frame (fixed part + triangles + span peak)
     size_t triBytes;       // triangle buffer usage (records + an entry of 8 bytes each, 2 more per extra context)
     size_t triBytesTotal;  // amount available for the triangle buffer
     int triCount;          // number of triangles in the current scene (after culling)
     int triDropped;        // number discarded due to buffer overflow (reset by beginScene())
     int layerCount;        // number of layers in the current scene (reset by beginScene())
     int layersDropped;     // number of beginLayer() calls ignored for lack of room (reset by beginScene())
     int spanCapacity;      // span pool capacity (per context)
     int spanPeak;          // max spans used at once on one line, from the context that used the most (reset by beginRender())
     int spanDropped;       // number discarded due to pool overflow, summed over all contexts (reset by beginRender())
     int badIndices;        // out-of-range index references; their primitives are discarded (reset by beginScene())
     int nodesDropped;      // number of nodes skipped because the stack was full (reset by beginScene())
     int shadersDropped;    // number of primitives drawn the standard way because no span shader slot was free (reset by beginScene())
     int depthMapTriangles; // triangles given to the depth map, culled ones too (reset by beginScene(); see depth)
   };

Initialization
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void init(const Config &)``", "Sets the initialization parameters. Stays uninitialized if the arena is too small"
   "``void init(int16_t w, int16_t h, void *arena, size_t arenaSize)``", "Same as ``init(defaultConfig(w, h, arena, arenaSize))``"
   "``void deinit()``", "Releases the arena. Subsequent drawing calls do nothing"
   "``bool isInitialized() const``", "Whether initialized"
   "``int16_t screenWidth() const`` / ``screenHeight() const``", "Screen size"

Building a Scene
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void beginScene()``", "Resets the triangle buffer, layers, stack and current matrix, and starts building"
   "``void endScene()``", "Finishes building"
   "``void setBuildRows(int y, int rows)``", "Stores only the primitives that reach the rows [y, y + rows) of the screen, until the next call (``init()``: the whole screen). See `Example: Building in Bands`_"
   "``void beginLayer(uint32_t flags = 0)``", "Opens a new layer. Subsequent primitives are drawn in front of everything before. Ignored if there is no room"
   "``void endLayer()``", "Closes the current layer. Subsequent primitives go into a new layer with default flags (once ``SHAPOGFX3D_LAYER_MAX`` layers exist, they stay in the last one)"
   "``void loadIdentity()``", "Sets the current matrix to identity"
   "``void translate(const vec3f &)`` / ``translate(x, y, z)``", "Multiplies a translation on the right"
   "``void rotate(float angle, const vec3f &axis)`` / ``rotate(angle, x, y, z)``", "Rotation (radians; the axis need not be normalized)"
   "``void scale(const vec3f &)`` / ``scale(x, y, z)``", "Scale"
   "``void transform(const mat4f &)``", "Multiplies an arbitrary matrix on the right"
   "``void lookAt(const vec3f &eye, const vec3f &target, const vec3f &up = {0, 1, 0})``", "Multiplies a view matrix on the right (equivalent to gluLookAt). If the stack is empty, also does ``setEnvironmentMapAxes()``"
   "``bool pushState()``", "Saves the current matrix and material on the stack. If full, returns false and does nothing"
   "``void popState()``", "Restores them"
   "``void setMaterial(const Material &)``", "Sets the current material (the pointer is kept, so pass an object that stays valid until endRender())"
   "``void putPrimitive(const Primitive &)``", "Adds a primitive. Vertex processing is done at this point"
   "``void setPointSize(int pixels)`` / ``int pointSize() const``", "Size of POINTS (square, 1 to 64 px, default 1)"
   "``void setDepthBias(float bias)`` / ``float depthBias() const``", "Value added to the NDC depth (-1..1) of subsequent primitives. Negative is closer. Used to draw wireframes over coplanar polygons (e.g. -0.002)"
   "``void setSkin(const mat4f *joints, int count)``", "Joint matrices that skinned vertex buffers are moved by (``SHAPOGFX3D_SKIN``; nullptr / 0: none). Read by ``putPrimitive()`` only; see Skinning below"

Skinning
--------------------------------------------------------------------------------

With ``SHAPOGFX3D_SKIN`` (off by default), a vertex buffer with ``weights`` is moved by the matrices given with ``setSkin()``.
Matrix j takes a vertex from the bind pose of the mesh to the space of the current matrix: with :doc:`rig`, the joint's
world transform times its inverse bind matrix, which ``rig::Instance::put()`` sets for you. At most ``SHAPOGFX3D_SKIN_JOINTS``
(64 by default, 1 to 256) matrices are used.

The vertices are moved when they are fetched, before the vertex stage, so the vertex cache keeps the result and lighting,
vertex shaders and depth maps all see the moved vertex. Each position and normal is transformed by the weighted sum of the
upper 3 x 4 of its joints' matrices, and the normal is made unit length again. A weight on a joint at or beyond ``count``
is dropped and the others are scaled up to make up for it. The fixed-point vertex stage does the same with Q18 matrices,
which it converts into the arena at the first skinned primitive after ``setSkin()`` (48 bytes per joint).

The array is read by ``putPrimitive()`` only, so it needs to stay valid until the primitives are put, not until ``render()``.
It is not saved by ``pushState()``; ``beginScene()`` clears it. The cost is per vertex fetched, not per pixel: in the float
build about 12 multiply-adds per joint for the blend and 18 for the transform, plus a normalization.

Lights and Background
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Member", "Description"

   "``void enableParallelLight(const vec3f &dir, const colorf &col)``", "Parallel light. ``dir`` is transformed by the matrix at the time of the call"
   "``void setEnvironmentMapAxes()``", "Uses the axes of the current matrix as the world axes of the environment map (``ENV_MAP``). Call right after setting up the camera"
   "``void disableParallelLight()``", ""
   "``void enableEnvironmentLight(const colorf &col)`` / ``disableEnvironmentLight()``", "Environment light"
   "``void setClearColor(const colorf &)``", "Sets the background color and enables background fill"
   "``void disableClear()``", "Does not fill the background, leaving the destination contents"
   "``bool isClearEnabled() const``", ""
   "``enableFog()`` / ``enableFogExp()`` / ``disableFog()``", "Fog (``SHAPOGFX3D_FOG``, see :doc:`depth`)"
   "``beginDepthMap()`` / ``endDepthMap()`` / ``setDepthMapFlags()``", "Depth maps (shadow maps; ``SHAPOGFX3D_DEPTH_MAP``, see :doc:`depth`)"

Projection
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Member", "Description"

   "``void setPerspectiveProjection(float fovY, float aspect, float zNear, float zFar)``", "Perspective projection (fovY in radians)"
   "``void setOrthographicProjection(float l, float r, float b, float t, float zNear, float zFar)``", "Orthographic projection"

Rendering
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void beginRender()``", "Sorts the triangles by depth"
   "``void render(int16_t x, int16_t y, int16_t w, int16_t h, const Surface &dst, int16_t dstX = 0, int16_t dstY = 0)``", "Draws the screen area (x, y, w, h) at (dstX, dstY) of ``dst``. Clipped to both the screen and ``dst``. ``dst`` must be RGB565_SWAPPED, RGB565 or RGB444"
   "``void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h, const Surface &dst, int16_t dstX = 0, int16_t dstY = 0)``", "Draws with rendering context ``ctx`` (0 to ``Config::renderContexts`` - 1). Calls with different contexts can run concurrently (e.g. each core draws a different band). Calls with the same context must not overlap"
   "``void render(int ctx, ..., int16_t dstX, int16_t dstY, const DepthOutput *depth)``", "The same, also writing the depth of each pixel into ``depth`` (``SHAPOGFX3D_DEPTH_OUTPUT``, see :doc:`depth`). ``dst`` may have no pixels"
   "``void endRender()``", "Finishes rendering"
   "``Stats getStats() const``", "Statistics (values for the frame when called after ``endRender()``)"
   "``size_t primitiveBytes(bool depth, bool smooth, bool textured) const``", "Bytes one primitive uses in the triangle buffer (record + entry), with or without depth plane, interpolated color and texture coordinates. Depends on build settings and ``Config::renderContexts``, so use this to estimate the arena"

Shapes and Static Scenes
================================================================================

For shape functions such as ``putCube()``, see :doc:`shapes`; for ``putMesh()`` / ``putNode()`` / ``putScene()``, see :doc:`scene`.

Example: Band Rendering and Statistics
================================================================================

.. code-block:: cpp

   g3d.beginRender();
   for (int y = 0; y < SCREEN_H; y += BAND_H) {
     g3d.render(0, y, SCREEN_W, BAND_H, band);
     lcd.writeAsync(0, y, band);
   }
   g3d.endRender();

Example: Dual Core
================================================================================

With ``Config::renderContexts = 2``, two cores can draw the top and bottom halves of the screen at the same time.
Build the scene and call ``beginRender()`` on one core, and call ``endRender()`` after both ``render()`` calls have finished.

.. code-block:: cpp

   g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
   cfg.renderContexts = 2;
   g3d.init(cfg);

   // core 1
   void core1Main() {
     for (;;) {
       multicore_fifo_pop_blocking();                 // frame is ready
       g3d.render(1, 0, H / 2, W, H / 2, fb, 0, H / 2);
       multicore_fifo_push_blocking(1);
     }
   }

   // core 0
   buildScene();
   g3d.beginRender();
   multicore_fifo_push_blocking(1);
   g3d.render(0, 0, 0, W, H / 2, fb);
   multicore_fifo_pop_blocking();
   g3d.endRender();

Each additional context uses one span pool, 4 bytes per screen row, 4 bytes per 16 screen columns and 2 bytes per primitive.

.. _building-in-bands:

Example: Building in Bands
================================================================================

A scene whose triangles do not fit in the arena can be built and rendered in bands: ``setBuildRows()`` keeps only what reaches the rows of the
band, and the same drawing calls are repeated for each band. The picture is the same as that of the whole scene.

.. code-block:: cpp

   for (int y = 0; y < H; y += H / 2) {     // two bands
     g3d.setBuildRows(y, H / 2);
     buildScene(g3d);                       // beginScene() ... endScene(), the same for every band
     g3d.beginRender();
     g3d.render(0, y, W, H / 2, fb, 0, y);  // only the rows of the band
     g3d.endRender();
   }

Do not render rows outside the band: triangles are missing there. ``getStats()`` tells about the band last built, so check
``triDropped`` after every band. Use as few bands as the arena allows, because every vertex is computed once per band
(:ref:`clusters <mesh-clusters>` avoid most of that for large meshes).

Two cores can also share the building this way. Give each core a ``Graphics3D`` with half of the arena, and let them take the next band
from an atomic counter. The renderers share only constant data. More bands than cores even out the load.

.. code-block:: cpp

   std::atomic<int> nextBand;               // set to 0 before each frame

   void drawBands(g3::Graphics3D &g3d) {    // on each core, with a renderer of its own
     for (int i; (i = nextBand.fetch_add(1)) < BANDS;) {
       const int y = i * BAND_H;
       g3d.setBuildRows(y, BAND_H);
       buildScene(g3d);                     // only reads the state of the application
       g3d.beginRender();
       g3d.render(0, y, W, BAND_H, fb, 0, y);
       g3d.endRender();
     }
   }

A depth map is drawn again for every band; with two renderers each needs a map of its own. ``putMetaballs()`` chooses its cell size by the free
memory, so in a small arena its surface may differ from band to band.

.. _different-scene-per-band:

Example: A Different Scene in Every Band
================================================================================

The bands of a frame normally show the same scene, but nothing requires it: each band is a complete scene of its own, and no band knows
about the others. If the scene is built for another moment in every band, the picture becomes a slit scan, in which the top of the screen
shows the present and the bottom the past. With a frame buffer this takes a history of past frames; here it takes only an animation that can be computed for any time.

.. code-block:: cpp

   constexpr int BAND_H = 8;
   constexpr float SECONDS_PER_ROW = 2.0f / H;     // the bottom of the screen is 2 seconds behind

   void drawSlitScan(g3::Graphics3D &g3d, float now) {
     for (int y = 0; y < H; y += BAND_H) {
       const float t = now - SECONDS_PER_ROW * (y + BAND_H * 0.5f);  // the moment of the band's middle row
       g3d.setBuildRows(y, BAND_H);
       buildScene(g3d, t);                         // everything that moves, posed for the time t
       g3d.beginRender();
       g3d.render(0, y, W, BAND_H, fb, 0, y);
       g3d.endRender();
     }
   }

This draws into a frame buffer, but it works the same with strip buffers, as each band is rendered once and only needs the rows it covers.
The scene must be a function of ``t`` alone: no state may be advanced while drawing, because the bands of one frame go back in time and
two cores may build them in any order. ``now`` is read once per frame.

Within a band all rows show the same moment, so a moving edge has a step at every boundary between two bands. Shorter bands make the steps smaller, and one row per
band is exact, but every band costs a whole ``buildScene()``. Skip what cannot reach the rows of the band before computing its
vertices, and remember that at another moment an object may be elsewhere on the screen. Where that is not enough, compute the vertices yourself
and move each along its velocity to the moment of the row it lies on, so that the bands join smoothly.

The same loop gives other effects when something else depends on the row: the camera's angle, a light, or the state of a model that changes its shape
down the screen.

Example: Streaming Strips
================================================================================

``beginStream()`` renders the frame through a ``StripQueue`` (:doc:`../gfx2d/strip_queue`): a ring of a few short strip buffers
instead of two tall ones, sent to the panel in order while the cores draw on. Each core calls ``finishStream()`` with its own render context.

.. code-block:: cpp

   // 2D over the 3D picture of a strip, with the Graphics2D of the calling core
   void overlay(void *user, const g2::Strip &strip) {
     g2::Graphics2D &g = *(g2::Graphics2D *)user;
     g.setTarget(strip.target);
     g.setTransform(g2::affine2f::translation(-strip.x, -strip.y));
     g.drawString(4, 4, fpsLabel);            // calls outside the strip return early
   }

   // core 1: when the frame is ready
   g3d.finishStream(1, &gfx[1]);

   // core 0
   buildScene();
   g3d.beginRender();
   g3::StreamConfig sc;
   sc.queue = &queue;
   sc.overlay = overlay;
   g3d.beginStream(sc);
   wakeCore1();
   g3d.finishStream(0, &gfx[0]);              // returns when every row has been drawn
   waitForCore1();
   g3d.endRender();                           // the last strips may still be on their way

.. csv-table::
   :header: "Function", "Description"

   "``bool beginStream(const StreamConfig &)``", "Once per frame after ``beginRender()``. ``StreamConfig``: ``queue``, the region ``x``, ``y``, ``w``, ``h`` (0: up to the screen's edge), and the hooks ``underlay`` / ``overlay``, called before / after a strip is rendered. False when the region is empty or wider than the queue"
   "``StreamStatus stepStream(int ctx = 0, void *user = nullptr)``", "Render one strip: ``DREW``, ``BUSY`` (no strip is free; nothing was drawn) or ``DONE`` (every row has been taken). For applications that have other work to do in between"
   "``void finishStream(int ctx = 0, void *user = nullptr)``", "``stepStream()`` until ``DONE``, waiting while no strip is free"

``user`` is passed to the hooks. What an underlay draws shows where no primitive covers it only with ``disableClear()``.
The picture is the same as that of ``render()``.

Checking Statistics
--------------------------------------------------------------------------------

.. code-block:: cpp

   g3::Stats st = g3d.getStats();
   if (st.triDropped || st.spanDropped) {
     // arena too small: enlarge it or simplify the scene
   }
