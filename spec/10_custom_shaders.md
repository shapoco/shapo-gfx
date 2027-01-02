# Custom shaders

`shapoco/gfx3d/shader.hpp`, in a library built with `SHAPOGFX3D_SHADER=1`. An
application can put functions of its own in the place of the vertex stage and of the
span rasterizer, per material:

```c++
struct Shader {
  VertexShader vertex;   // nullptr: the standard vertex stage
  SpanShader span;       // nullptr: the standard rasterizer
  void *user = nullptr;  // passed to both
  uint32_t flags = 0;    // ShaderFlags
  const char *scalarTag; // set by the header, not by the application (below)
};
using VertexShader = void (*)(const VertexShaderContext &ctx, const VertexIn &in,
                              uint16_t index, VertexOut &out);
using SpanShader = void (*)(const SpanShaderContext &ctx, SpanArgs &args);
namespace ShaderFlags { constexpr uint32_t UV = 1u << 0; }
constexpr int SPAN_SHADER_MAX = 7;

// scalar, vec2s, vec3s: float, vec2f, vec3f, or 16.16 fixed point (below)
struct VertexIn { vec3s position, normal; vec2s uv; gfx2d::Color color; };  // = Vertex in a float build
struct VertexOut { vec3s position, viewOffset, color; vec2s uv; };
class VertexShaderContext {
 public:
  const Material &material; const mat4f &modelView; void *const user;
  vec3s shade(const VertexIn &) const; vec2s environmentUV(const VertexIn &) const;
  vec3s viewPosition(const vec3s &) const; vec3s viewNormal(const vec3s &) const;
  vec3s tangent(uint16_t index, scalar *handedness = nullptr) const;  // VertexBuffer::tangents
  vec3s parallelLight() const; vec3s parallelLightDir() const;  // r, g, b; view space, the way the light travels
  vec3s environmentLight() const;
};
struct SpanArgs {
  void *row; PixelFormat format; BlendMode blend; uint8_t alpha64, ctx;
  int x, n, screenX, screenY;              // first pixel in the row, pixel count, on the screen
  int32_t r, g, b, dr, dg, db;             // color 0..255 in 16.16 and steps per pixel
  int32_t u, v, du, dv, z, dz;             // 16.16 texture coordinates, depth
  const Texture *texture; uint8_t log2w, log2h; void *user;
  void advance(int k); SpanArgs first(int k) const;
  void setTexture(const Texture *); void setColor(gfx2d::Color); gfx2d::Color color() const;
  static int32_t step(int32_t v, int32_t d, int k);   // v + d k, wrapping
};
class SpanShaderContext { public: void drawStandard(const SpanArgs &) const; };
gfx2d::Color texelAt(const SpanArgs &, int32_t u, int32_t v);
gfx2d::Color readPixel(const SpanArgs &, int i); void writePixel(const SpanArgs &, int i, gfx2d::Color);
```

`Material::shader` points to a `Shader`, which like the material must stay valid until
`endRender()`. It exists in every build, so that the layout of the model structures does
not depend on the option; without the option it is ignored. Shaders apply to triangles;
points and lines are drawn the standard way.

## Vertex shader

`Shader::vertex` is called by `putPrimitive()` once per vertex and primitive, behind the
vertex cache, with the vertex decoded to a `VertexIn` whatever the form of the buffer. It
fills in

| `VertexOut` | Initially | |
|---|---|---|
| `position` | the vertex's | model space; the renderer transforms, projects and near-clips it |
| `viewOffset` | 0 | added in view space (billboards) |
| `color` | white | r, g, b limited to 0..1 and stored: no light, vertex color or opacity is applied |
| `uv` | the vertex's | texture units, with `ENV_MAP` too |

The color is not lit beforehand, so a shader that has no use for the lights does not pay
for them: `ctx.shade(in)` returns what the standard stage would have stored and
`ctx.environmentUV(in)` the coordinates of an environment-mapped vertex (the corrections
at the seam and the poles of the map apply to what the shader returns). The context also has the
current matrix (`modelView`), the material, `viewPosition()`, `viewNormal()` and the
lights. `ctx.tangent(index, &w)` decodes the vertex's entry of the buffer's
`tangents` (model space, unit length to about 1%; the handedness +1 or -1 in `w`),
or returns {0, 0, 0} and +1 when the buffer has none: with the normal it gives the
tangent frame of a [normal map](08_graphics3d.md#data-structures), which the shader
may hand to its span shader through the color or uv (below).

### The numbers of a vertex shader (`scalar.hpp`)

A vertex shader computes in `scalar` and its vectors `vec2s` and `vec3s`
(`shapoco/gfx3d/scalar.hpp`, included by `shader.hpp`). In a float build they are
`float`, `vec2f` and `vec3f` under other names, and `VertexIn` is `Vertex`. With
`SHAPOGFX3D_FIXED_POINT=1` `scalar` is `gfx2d::fixed16q16`
([Fixed-point numbers](03_basic_types.md#fixed-point-numbers-fixedhpp-optional)):
+-32768 in steps of 1/65536. The fixed-point vertex stage then hands its own numbers
to the shader and takes the shader's back by shifts alone, and a shader written in
these types runs without a float operation: on a core without an FPU a float interface
costs a library call per operation, and the scene builds of the demo3d scenes take
0.37 to 0.65 times the instructions on a Cortex-M0+ (see below). One source serves
both builds when it keeps to the following:

| | |
|---|---|
| Constants | `0.3_s`, `2_s` (`using namespace shapoco::gfx3d::literals`) or `scalar(0.3f)`: converted by the compiler. A `float` does not convert by itself (`x * 0.5f` does not compile in a fixed-point build); a whole number does (`x * 2`, `x > 0`) |
| Operators | `+ - * /` and comparisons of `scalar`; `+ -` of vectors, a vector times a `scalar` |
| Functions | `dot()`, `cross()`, `length()`, `normalize()`, `lerp()`, `clamp()`, `clamp01()`, `absolute()`, `squareRoot()`, `inverseSqrt()`, `floorInt()`, `roundInt()`. The last six also take a `float` in either build. (Not `abs()`, `sqrt()` or `floor()`: the C library's would take a fixed-point number as an `int` or a `double` without a word) |
| Colors | `byteToUnit(c)`: a channel 0..255 as 0..1; `byteToUnit(c, k)`: the same times `k` (below 128) |
| To and from float | `toScalar()`, `toVec2s()`, `toVec3s()`, `toFloat()`, `toVec2f()`, `toVec3f()`: conversions at run time (a library call each without an FPU), for uniforms that the application computes in float once per frame |

In fixed point the shader has to mind the range, since nothing but the division
saturates: a product or a sum beyond +-32768 wraps around, so `dot(v, v)` of a vector
longer than 181 does. `length()` and `normalize()` sum their squares in 64 bits and
take any vector (`length()` is limited to the range, `normalize()` is good to about 14
bits and returns {0, 0, 0} for a zero vector); `dot()` and `cross()` sum their
products in 64 bits and shift once. A division is two 32-bit divisions and good to
about 15 bits; a time in seconds that only grows loses its use after 9 hours, so wrap
it. A host build with `SHAPOGFX_FIXED_CHECK=1` counts the results that left the range
(`gfx2d::fixedOverflowCount`): run the scene once with it. `modelView` and the
material stay float in both builds.

A span shader may compute in the same types (`scalar::fromRaw(args.u)` is a 16.16
value of `SpanArgs` in a fixed-point build), for what it works out by formulas per run
of pixels: the shaders of demo3d do so for sunlight, shadows and reflections.

`SHAPOGFX3D_FIXED_POINT` must have the same value for the library and for the
application, as the types of the interface depend on it. The CMake target and the
ESP-IDF component pass it on to what links them; elsewhere it is defined for the whole
build. A `Shader` holds a reference to a symbol that only a library with the same
`scalar` defines (`scalarTag`, not to be set), so a program whose two halves disagree
does not link (`undefined reference to SCALAR_IS_FLOAT` or `SCALAR_IS_FIXED_POINT`).

Measured on the scene build of the demo3d scenes (PicoSystem, RP2040 at 250 MHz,
240 x 240), against the float interface of 1.24.0:

| Scene | Instructions (Cortex-M0+) | update | fps |
|---|---|---|---|
| Plant by the window | 18.7M -> 11.8M | 73.3 -> 56.6 ms | 6.9 -> 7.9 |
| Snowy mountain | 21.8M -> 8.2M | 77.7 -> 38.8 ms | 8.9 -> 13.7 |
| Nightmare city | 15.0M -> 9.7M | 59.2 -> 44.7 ms | 8.0 -> 9.1 |
| Arowana tank | 18.3M -> 9.5M | 72.1 -> 46.2 ms | 9.6 -> 13.9 |

A float build draws the same pictures as before, byte for byte; a fixed-point build
differs from its predecessor in 0.04 to 2.1% of the pixels of the demo scenes
(rounding of colors and of positions computed by the shaders).

## Span shader

`Shader::span` is called by `render()` for every run of pixels of the triangle that is
drawn -- the visibility is resolved before, so no pixel of an opaque material is shaded
twice -- with a `SpanArgs`: the target row, its format and the pixel range; the screen
position; the color, the texture coordinates and the depth at the first pixel with
their steps per pixel; the texture, the blend mode and the opacity. It is the shader's own
copy. `ctx.drawStandard(args)` draws a span the way the renderer does from whatever
`args` then says, any number of times: with another texture (`setTexture()`), color
(`setColor()`), blend mode or opacity, in pieces (`first(k)`, `advance(k)`), in several
passes, or into a row buffer of the shader's own in any enabled output format. Nothing
in it is clipped. `texelAt()`, `readPixel()` and `writePixel()` access any format at the
price of a switch per pixel; a fast loop works on the 16-bit pixels or through a
cursor of `gfx2d`.

```c++
// Fog by distance over the standard picture
static void fog(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  ctx.drawStandard(a);
  a.setTexture(nullptr);
  a.setColor(FOG_COLOR);
  a.blend = g3::BlendMode::ALPHA;
  a.alpha64 = fogAt(a.z);  // 0..64
  ctx.drawStandard(a);
}
static const g3::Shader FOG = {nullptr, fog};
```

### Rules for span shaders

What a span shader has to observe:

- The spans of an opaque material (`BlendMode::NONE`, no ARGB4444 texture) remove what
  lies behind them, so the shader must write every pixel; what it leaves out keeps the
  old content of the target. A shader that leaves pixels out or blends with what is behind needs a
  material with `ALPHA` or `ADD`.
- `render()` calls of different contexts run at the same time, and so do their shaders.
  `SpanArgs::ctx` tells them apart, for scratch memory of their own.
- The texture coordinates are exact at both ends of the span and linear between them, at
  perspective correction level 2 as well; a shaded textured span is then corrected like at
  level 1. With a texture they are offset by a multiple of its size that differs between
  triangles.
- On the RP2040 / RP2350 a shader may use the interpolators `interp0` and `interp1`, whose
  state `render()` restores at its end, but `drawStandard()` overwrites them. As the
  rasterizer itself, a shader should be in RAM there (`__not_in_flash_func`).

## Passing values from the vertex to the span shader

The color (3 channels of 8 bits, interpolated affinely) and the
texture coordinates (2 of 16.16, perspective-correct) may carry anything from the vertex to
the span shader. `ShaderFlags::UV` gives an untextured material texture coordinates for
that purpose: 1.0 is 65536 in `SpanArgs`, within +-30000, not wrapped. It costs the record
of a textured triangle and needs `SHAPOGFX3D_TEXTURE`. Three equal colors are stored as
one, and so are gradients beyond 127 levels per pixel (steps of 0).

The per-pixel gradients of u/w and v/w are stored as whole steps of their record format
(16.16 times the scaled 1/w: a step is 2 to 4 steps of 16.16; see
[Rendering pipeline](12_rendering_pipeline.md)), truncated in the fixed-point build, so
the error grows by up to a step per pixel from the reference pixel. Coordinates a span
shader reads a fine pattern by should therefore be passed in a large unit (texels of the
pattern or more, not repeats): in a small unit the pattern is off by a texel or two across
a large triangle and jumps between frames. demo3d's lace passes 64.0 a repeat of 128
texels.

## Fog and depth maps

With [fog](09_scene_construction.md#fog-shapogfx3d_fog) on, the renderer blends the fog
over the pixels a span shader drew, by the depth of the span, weighted by the
material's opacity for `BlendMode::ALPHA`; additive spans are left as drawn. A shader
that applies the fog itself, or wants none, sets `ShaderFlags::NO_FOG`.

`DepthMapWalker` (`shader.hpp`) reads a [depth map](09_scene_construction.md#depth-maps-shapogfx3d_depth_map)
for a span: which of its pixels the map's viewer sees, run by run. With the map of a
light it tells which pixels the light reaches.

```c++
class DepthMapWalker {
 public:
  static constexpr int LIT_MAX = 16;
  DepthMapWalker(const DepthMap &map, const SpanArgs &args, int bias, bool filter = false);
  int next(int &lit);  // the length of the next run (0 at the end), its level in lit
};

DepthMapWalker w(map, args, 64, true);
int lit;
while (int k = w.next(lit)) {
  SpanArgs part = args.first(k);
  // ... the color of part from lit (0: hidden, in the shadow .. LIT_MAX: seen, lit)
  ctx.drawStandard(part);
  args.advance(k);
}
```

- Each pixel's position in the map comes from its screen position and its depth
  (`args.z`) by `DepthMap::screenToMap`, computed exactly every 16 pixels and
  linearly in between, in 16.16 texels and a 16.8 depth.
- A pixel is seen where its depth, less `bias` (units of the map's 0..65535), is not
  behind the map's texel. Pixels outside the map count as seen. Without `filter` the
  level is 0 or `LIT_MAX` by the nearest texel; with it the 2 x 2 nearest texels are
  weighed by the pixel's position among them (percentage-closer filtering), for edges
  in `LIT_MAX` steps.
- A run ends where the level changes; the runs of a span add up to `args.n`.
- With `DepthMap::tiles`, a piece of 16 pixels whose texels all lie behind its
  pixels (or, inside the map, all in front of them) by the tiles' nearest and farthest
  depths takes its level without a texel being read. The levels are those without
  tiles, pixel by pixel. In a shadow map most pixels are of open ground or inside a
  shadow: see [Performance tuning](../docsrc/en/performance_tuning.rst) for what the
  tiles save.

The walker uses floats in its constructor and once per 16 pixels.

## Cost

A record holds the index of its span shader in a table of the renderer, in what
was padding, so no record grows. The table takes `SPAN_SHADER_MAX` (7) shaders per scene,
entered at their first use and emptied by `beginScene()`; the triangles of any further one
are drawn by the standard rasterizer and counted in `Stats::shadersDropped`. Shaders
without a span shader take no place. With the option off the renderer compiles to what it was without the
feature; with it on, spans without a shader cost one comparison and evaluate their
attributes outside the rasterizers, which makes the picture no different and the
rasterization side a little smaller (on a Cortex-M33 23.3 KB instead of 24.7 KB).
