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
};
using VertexShader = void (*)(const VertexShaderContext &ctx, const Vertex &in,
                              uint16_t index, VertexOut &out);
using SpanShader = void (*)(const SpanShaderContext &ctx, SpanArgs &args);
namespace ShaderFlags { constexpr uint32_t UV = 1u << 0; }
constexpr int SPAN_SHADER_MAX = 7;

struct VertexOut { vec3f position, viewOffset, color; vec2f uv; };
class VertexShaderContext {
 public:
  const Material &material; const mat4f &modelView; void *const user;
  vec3f shade(const Vertex &) const; vec2f environmentUV(const Vertex &) const;
  vec3f viewPosition(const vec3f &) const; vec3f viewNormal(const vec3f &) const;
  vec3f tangent(uint16_t index, float *handedness = nullptr) const;  // VertexBuffer::tangents
  colorf parallelLight() const; vec3f parallelLightDir() const;  // view space, the way the light travels
  colorf environmentLight() const;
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
vertex cache, with the vertex decoded to a `Vertex` whatever the form of the buffer. It
fills in

| `VertexOut` | Initially | |
|---|---|---|
| `position` | the vertex's | model space; the renderer transforms, projects and near-clips it |
| `viewOffset` | 0 | added in view space (billboards) |
| `color` | white | r, g, b limited to 0..1 and stored: no light, vertex color or opacity is applied |
| `uv` | the vertex's | texture units, with `ENV_MAP` too |

The color is not lit beforehand, so a shader that has no use for the lights does not pay
for them: `ctx.shade(in)` returns what the standard stage would have stored and
`ctx.environmentUV(in)` the coordinates of an environment-mapped vertex (the correction
of triangles on the zenith applies to what the shader returns). The context also has the
current matrix (`modelView`), the material, `viewPosition()`, `viewNormal()` and the
lights. `ctx.tangent(index, &w)` decodes the vertex's entry of the buffer's
`tangents` (model space, unit length to about 1%; the handedness +1 or -1 in `w`),
or returns {0, 0, 0} and +1 when the buffer has none: with the normal it gives the
tangent frame of a [normal map](08_graphics3d.md#data-structures), which the shader
may hand to its span shader through the color or uv (below). The interface is in floats in both builds: with `SHAPOGFX3D_FIXED_POINT` the
vertices of materials with a vertex shader are converted on the way in and out, which is
a library call per operation on a core without an FPU; other materials keep the
integer stage.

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

## Cost

A record holds the index of its span shader in a table of the renderer, in what
was padding, so no record grows. The table takes `SPAN_SHADER_MAX` (7) shaders per scene,
entered at their first use and emptied by `beginScene()`; the triangles of any further one
are drawn by the standard rasterizer and counted in `Stats::shadersDropped`. Shaders
without a span shader take no place. With the option off the renderer compiles to what it was without the
feature; with it on, spans without a shader cost one comparison and evaluate their
attributes outside the rasterizers, which makes the picture no different and the
rasterization side a little smaller (on a Cortex-M33 23.3 KB instead of 24.7 KB).
