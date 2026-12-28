# Graphics3D

## Coordinate system

OpenGL-compatible right-handed coordinate system. The camera looks down -Z in view
space. Screen space has its origin at the top-left with y pointing down. Front faces
are counter-clockwise in screen space. All angles are in radians.

## `math3d.hpp`

- Re-exports `vec2f`, `colorf`, `clamp01`, `clampf`, `lerp` and `smoothstep` from `gfx2d`
- `vec3f` with `+`, `-`, unary `-`, `*` (scalar), `dot`, `cross`, `length`, `normalize`, `lerp`,
  `reflect(in, n)` (a direction of travel after a mirror of unit normal `n`)
- `mat4f`: 4x4 column-major matrix with `identity`, `translation`, `rotation(angle, axis)`,
  `scaling`, `perspective(fovY, aspect, zNear, zFar)`, `orthographic(l, r, b, t, zNear, zFar)`,
  `lookAt(eye, target, up)`, `fromQuaternion(x, y, z, w)`, `operator*`, `transformPoint`, `transformPoint4` (also returns w), `transformDir`,
  `inverse()` (the identity for a singular matrix)
- `projectToScreen(viewProj, p, w, h, out)`: the pixel position of a 3D point, for
  placing 2D things on a scene; false behind the camera
- `screenToRay(viewProj, x, y, w, h, origin, dir)`: its inverse, the ray through a
  screen position (origin on the near plane, unit direction), for finding what a tap
  points at; false when `viewProj` cannot be inverted
- `envMapUV(d)` and its inverse `envMapDir(u, v)`: the equirectangular projection of the environment
  maps (see [Environment mapping](09_scene_construction.md#environment-mapping))

## Data structures

```c++
using gfx2d::Texture;   // any enabled format; width and height must be powers of two
using gfx2d::Surface;   // render target: RGB565_SWAPPED, RGB565 or RGB444
using gfx2d::BlendMode; using gfx2d::PixelFormat;

struct Vertex {
  vec3f position; vec3f normal; vec2f uv;
  gfx2d::Color color;   // ARGB8888, used with MaterialFlags::VERTEX_COLOR (alpha ignored)
};
struct PackedVertex {      // 16-byte vertex for models in flash
  int16_t position[3];    // x VertexBuffer::scale + VertexBuffer::bias
  int16_t uv[2];          // 1/1024 texel-space units (range -32..32)
  int8_t normal[3];       // 1/127 units
  uint8_t color[3];       // R, G, B
};
struct FixedVertex {       // what the fixed-point vertex stage reads as it is
  int32_t position[3];    // 16.16 model units
  int16_t normal[3];      // Q15
  int16_t uv[2];          // 1/1024 texel-space units
  gfx2d::Color color;
};
constexpr gfx2d::Color VERTEX_WHITE = 0xFFFFFFFFu;
constexpr float PACKED_UV_SCALE = 1.0f / 1024.0f, PACKED_NORMAL_SCALE = 1.0f / 127.0f;
struct PackedTangent {     // per vertex, for normal maps (glTF TANGENT)
  int8_t xyz[3];          // direction in which u grows, model space, 1/127 units
  int8_t w;               // handedness +127 / -127: bitangent = cross(normal, xyz) * w
};
struct VertexBuffer {
  uint16_t vertexCount;
  const Vertex *vertices;                // nullptr: the buffer is packed
  const PackedVertex *packed = nullptr;  // used when `vertices` is nullptr
  const FixedVertex *fixed = nullptr;    // used when both above are nullptr
  vec3f scale = {1, 1, 1};               // packed position scale
  vec3f bias = {0, 0, 0};                // packed position offset
  const PackedTangent *tangents = nullptr;  // one per vertex or nullptr; for vertex shaders only
  const SkinVertex *weights = nullptr;   // one per vertex or nullptr: skinned (see 3D skeletal animation)
};
struct SkinVertex { uint8_t joints[4]; uint8_t weights[4]; };  // weights out of 255, largest first

namespace MaterialFlags {
constexpr uint32_t TEXTURE = 1u << 0;       // enable texture mapping
constexpr uint32_t ENV_MAP = 1u << 1;       // use the texture as a world-space environment map
constexpr uint32_t DOUBLE_SIDED = 1u << 2;  // disable back-face culling
constexpr uint32_t VERTEX_COLOR = 1u << 3;  // multiply the lit color by Vertex::color
}

struct Material {
  colorf diffuse;          // diffuse color; a is the opacity
  colorf ambient;          // ambient color
  const Texture *texture;  // may be nullptr when unused
  BlendMode blendMode;     // NONE, ALPHA, ADD
  uint8_t alphaCutoff, wrap, shininess;  // reserved (were padding); 0
  uint32_t flags;          // MaterialFlags
  const Shader *shader = nullptr;  // custom shader (shader.hpp, see Custom shaders)
  const Texture *normalMap = nullptr;  // tangent-space normal map; for custom shaders only
};

enum class PrimitiveType : uint8_t {
  TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN,   // lit, textured, culled
  POINTS, LINES, LINE_STRIP, LINE_LOOP       // unlit, 1 px (points: pointSize), not culled
};

struct MeshCluster {        // bounds of a run of triangles (see Clusters in Scene construction)
  vec3f center; float radius;  // sphere, in the space of the vertices (after scale and bias)
  int8_t axis[3];           // cone around the normals of the windings: axis x 127 ...
  int8_t cutoff;            // ... and sine of the half angle x 127, rounded up; 127: no cone
  uint16_t indexCount;      // the indices follow those of the cluster before
};

struct Primitive {
  PrimitiveType type;
  uint8_t flags;                         // reserved (was padding); 0
  uint16_t indexCount;
  const VertexBuffer *vertexBuffer;      // either vertex form
  const uint16_t *indices;
  const Material *material;  // nullptr: use the material set by setMaterial()
  const MeshCluster *clusters = nullptr;  // TRIANGLES only; nullptr: none
  uint16_t clusterCount = 0;
};

struct Config {                  // from defaultConfig(), adjusted as needed
  int16_t screenWidth = 0, screenHeight = 0;
  void *arena = nullptr; size_t arenaSize = 0;
  int spanCapacity = 0;         // per render context; 0: a quarter of the arena left, clamped to 32..512
  int renderContexts = 1;       // render() calls that may run at the same time (1..4)
};
Config defaultConfig(int16_t w, int16_t h, void *arena, size_t arenaSize);

namespace LayerFlags {
constexpr uint32_t NO_DEPTH = 1u << 0;  // ordered by insertion, no depth plane stored
}

struct Stats {
  size_t arenaSize, arenaUsed;
  size_t triBytes, triBytesTotal;  // triangle buffer in use / available
  int triCount, triDropped;
  int layerCount, layersDropped;
  int spanCapacity, spanPeak, spanDropped;  // per context; busiest context; all contexts
  int badIndices;    // out-of-range index references (their primitives are dropped)
  int nodesDropped;  // nodes skipped because the state stack was full
  int shadersDropped;  // primitives whose span shader found no free place (see Custom shaders)
  int depthMapTriangles;  // triangles drawn into the depth map (see Depth maps), culled ones too
};

// Fog (see Scene construction)
enum class FogMode : uint8_t { NONE, LINEAR, EXP, EXP2 };

// Depth output of render() (see Rendering pipeline)
struct DepthOutput {
  uint16_t *pixels = nullptr;
  int stride = 0;        // elements from one row to the next
  int16_t x = 0, y = 0;  // the screen position of pixels[0]
  int16_t rows = 0;
  float scale = 256.0f;  // output units per view-space unit
};

// Depth of field from the depth output (see Rendering pipeline)
struct DepthOfField {
  float focus = 10.0f;  float aperture = 1.0f;  float zone = 0.0f;
  float scale = 256.0f;  int size = 2;
  static constexpr int LUT_SHIFT = 6, LUT_SIZE = 65536 >> LUT_SHIFT;
  uint8_t weights[LUT_SIZE] = {};
  void prepare();
  int margin() const;          // 2^size
  int readRows(int h) const;
  size_t workBytes(int w, int h) const;
};
void depthOfField(const DepthOfField &, PixelFormat format, uint16_t *const *rows,
                  int x, int w, int h, const uint16_t *depth, int stride, void *work);

// Depth map (see Scene construction)
struct DepthMap {
  uint16_t *pixels = nullptr;  // width x height
  int16_t width = 0, height = 0;
  mat4f matrix = mat4f::identity();  // from the current matrix at beginDepthMap() to the map's clip space
  float screenToMap[16] = {};        // set by beginRender()
  static constexpr int TILE = 8;
  uint16_t *tiles = nullptr;         // optional: nearest / farthest depth per TILE x TILE texels
  int tileColumns() const; int tileRows() const; size_t tileBytes() const;
};
namespace DepthMapFlags {
constexpr uint32_t WRITE = 1u << 0, INCLUDE_ADD = 1u << 1, MAP_ONLY = 1u << 2,
                   CULL_FRONT = 1u << 3, CULL_BACK = 1u << 4;
}

// Static scene description (see Static scenes)
constexpr uint16_t MODEL_FORMAT_VERSION = 5;  // members added so far (see "Room for later features" in Static scenes)
struct Mesh  { const Primitive *primitives; uint16_t primitiveCount; uint16_t flags; };
struct NodeTRS { vec3f translation; float rotation[4]; vec3f scale; };  // T * R * S = transform
struct Skin  { const uint16_t *joints; const mat4f *inverseBind;  // joints as indices into Scene::nodes
               uint16_t jointCount; uint16_t flags; };
struct Node  { const char *name; mat4f transform; const Mesh *mesh;
               const Node *const *children; uint16_t childCount;
               uint16_t flags; const NodeTRS *trs;
               const Skin *skin = nullptr; };   // the skeleton of a skinned mesh
struct Scene { const Node *const *roots; uint16_t rootCount;
               uint16_t nodeCount; const Node *const *nodes; };  // all nodes, glTF order
class NodeVisitor { public: virtual ~NodeVisitor() = default;
                    virtual bool onNode(const Node &, mat4f &local) { return true; } };
```

Vertex forms: a `VertexBuffer` holds 36-byte `Vertex`, 16-byte `PackedVertex`
or 28-byte `FixedVertex` data (position 16.16, normal Q15, uv in 1/1024 units,
color). The fixed form is what the fixed-point vertex stage reads with no
conversion at all, for an application that already computes its geometry in
integers; the float stage converts it, so a scene may use it on every target. A packed position is an integer scaled by the buffer's
`scale` and offset by its `bias`, so its resolution is 1/65534 of the model's
extent along each axis; uv is in 1/1024 texel-space units and the normal in
1/127 units, which makes the decoded vector unit length to about 1%. Both errors
are well below the resolution of the output formats. A packed vertex is decoded
once per vertex and primitive (the vertex cache absorbs the cost), so the saving
is in flash: `bin/gltf2cpp --vertex-format packed` emits this form.

`VertexBuffer` itself carries the packed pointer, the scale and bias and the
tangent and weight pointers whichever form it points at, which makes it 48 bytes on a 32-bit
target instead of the 8 a pointer and a count would need. A buffer of plain
`Vertex` therefore pays 40 bytes it did not before, while packing saves 20 bytes per vertex; packing wins
from the second vertex of a primitive on, but a model split into many primitives
of very few vertices each gains little.

Skinning: a buffer with `weights` (`SHAPOGFX3D_SKIN`) is moved by the joint
matrices of `setSkin()` as its vertices are fetched; `Node::skin` is the skeleton
that `gfx3d/rig.hpp` computes those matrices from. See
[3D skeletal animation](13_3d_skeletal_animation.md).

Normal maps: `Material::normalMap` (glTF's `normalTexture`: x along the
tangent, y along the bitangent, z out of the surface, each -1..1 stored as
0..255) and `VertexBuffer::tangents` (glTF's `TANGENT`, 4 bytes per vertex) are
carried for [custom shaders](10_custom_shaders.md) and ignored by the renderer:
lighting per pixel does not fit the span stage of the targets, so a shader
decides how much of the map it uses (a vertex shader reads the tangent with
`VertexShaderContext::tangent()`, a span shader samples the map or a texture
of its own). Either may be set without the other.

Translucency: a triangle is translucent when its material's blend mode is not
`NONE` or when its texture is ARGB4444. Translucent spans do not remove spans behind
them and are composited in list order, also where they pass through each other.

## `Graphics3D`

All state lives in a `Graphics3D` object; several may coexist, each with its own arena.
A `Graphics3D` is movable but not copyable. Drawing methods called before `init()` (or
after `deinit()`) are no-ops.

```c++
class Graphics3D {
 public:
  void init(const Config &);
  void init(int16_t w, int16_t h, void *arena, size_t arenaSize);  // default Config
  void deinit();

  void beginScene(); void endScene();
  void setBuildRows(int y, int rows);  // keep only what reaches these rows (see Building in bands)
  void beginLayer(uint32_t flags = 0); void endLayer();   // see Layers
  void loadIdentity();
  void translate(const vec3f &); void translate(float x, float y, float z);
  void rotate(float angle, const vec3f &axis); void rotate(float angle, float x, float y, float z);
  void scale(const vec3f &); void scale(float x, float y, float z);
  void transform(const mat4f &);                       // multiply by an arbitrary matrix
  void lookAt(const vec3f &eye, const vec3f &target, const vec3f &up = {0, 1, 0});
  bool pushState(); void popState();                  // matrix + material, depth 16; false when full

  void setMaterial(const Material &);
  void putPrimitive(const Primitive &);
  void setSkin(const mat4f *joints, int count);  // joint matrices of skinned buffers (see 3D skeletal animation)
  void setPointSize(int pixels);        // size of POINTS (square), 1..64, default 1
  int pointSize() const;
  void setDepthBias(float bias);        // added to the NDC depth of later primitives (default 0)
  float depthBias() const;

  // shapes (see Scene construction)
  void putCube(const vec3f &center, const vec3f &size, int divs = 1);
  void putPlane(const vec3f &center, float sizeX, float sizeZ, int divsX = 1, int divsZ = 1);
  void putDisk(const vec3f &center, float radius, int segments = 16);
  void putSphereUV(const vec3f &center, float radius, int segmentsU = 16, int segmentsV = 8);
  void putIcosphere(const vec3f &center, float radius, int level = 2);
  void putCylinder(const vec3f &center, float radius, float height, int segments = 16,
                   int heightDivs = 1, bool caps = true);
  void putCone(const vec3f &center, float radiusBottom, float radiusTop, float height,
               int segments = 16, int heightDivs = 1, bool caps = true);
  void putTorus(const vec3f &center, float majorRadius, float minorRadius,
                int majorSegments = 24, int minorSegments = 12);
  float putMetaballs(const Metaball *balls, int count,   // the cell size used, 0: nothing put
                     const MetaballParams &params = MetaballParams());
  void putLine(const vec3f &a, const vec3f &b);           // unlit segment
  void putWireCube(const vec3f &center, const vec3f &size); // 12 edges

  // static scenes (see Scene construction)
  void putMesh(const Mesh &);
  void putNode(const Node &, NodeVisitor *visitor = nullptr);
  void putScene(const Scene &, NodeVisitor *visitor = nullptr);

  void enableParallelLight(const vec3f &dir, const colorf &col);  // dir transformed by the current matrix
  void disableParallelLight();
  void enableEnvironmentLight(const colorf &col); void disableEnvironmentLight();
  void setEnvironmentMapAxes();   // the current matrix's axes are the world's, for ENV_MAP

  void setClearColor(const colorf &);   // background for uncovered pixels (enables clearing)
  void disableClear();                  // uncovered pixels keep the target content
  bool isClearEnabled() const;

  // fog and depth maps (see Scene construction)
  void enableFog(const colorf &color, float start, float end);
  void enableFogExp(const colorf &color, float density, bool squared = false);
  void disableFog(); FogMode fogMode() const;
  void beginDepthMap(DepthMap &map); void endDepthMap();
  void setDepthMapFlags(uint32_t flags); uint32_t depthMapFlags() const;

  void setPerspectiveProjection(float fovY, float aspect, float zNear, float zFar);
  void setOrthographicProjection(float l, float r, float b, float t, float zNear, float zFar);

  void beginRender(); void endRender();
  // Render the screen region (x, y, w, h) into dst at (dstX, dstY); clipped to both
  void render(int16_t x, int16_t y, int16_t w, int16_t h, const Surface &dst,
              int16_t dstX = 0, int16_t dstY = 0);
  // The same with render context ctx; calls with different contexts may run at
  // the same time (e.g. one per core, each on its own band)
  void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h,
              const Surface &dst, int16_t dstX = 0, int16_t dstY = 0);
  // The same, writing the depth too (see Rendering pipeline); dst may have no pixels
  void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h,
              const Surface &dst, int16_t dstX, int16_t dstY, const DepthOutput *depth);

  // The frame as a stream of strips through a StripQueue (see Rendering pipeline)
  bool beginStream(const StreamConfig &);
  StreamStatus stepStream(int ctx = 0, void *user = nullptr);
  void finishStream(int ctx = 0, void *user = nullptr);

  Stats getStats() const;
  // Triangle-buffer bytes one primitive takes (record + entry), by what it holds;
  // depends on the build and on Config::renderContexts
  size_t primitiveBytes(bool depth, bool smooth, bool textured) const;
  int16_t screenWidth() const; int16_t screenHeight() const; bool isInitialized() const;
};
```

`setMaterial()` stores a pointer; materials, textures, vertex and index arrays must
stay valid until `endRender()`.
