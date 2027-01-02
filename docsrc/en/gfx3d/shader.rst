Custom Shaders
################################################################################

Vertex processing and span filling (a run of consecutive pixels on one row) can be replaced per material with application functions.
The header is ``shapoco/gfx3d/shader.hpp``.

Disabled by default. Build the library with ``SHAPOGFX3D_SHADER=1`` (``CONFIG_SHAPOGFX3D_SHADER=y`` on ESP-IDF).
Even with it disabled, scenes with shaders compile and are drawn the standard way.

The in-browser sample `shader3d <https://shapoco.github.io/sgfx-examples/shader3d/>`__ lets you try water, ice, rock, metal, grass, reptile scales, lava, toon and wood grain
shaders. The model and the light direction can be moved by dragging. The source is
`demo/shader3d/app/shaders.cpp <https://github.com/shapoco/sgfx-examples/blob/main/demo/shader3d/app/shaders.cpp>`__ of sgfx-examples
(explained in :doc:`../samples`).

.. code-block:: cpp

   #include "shapoco/gfx3d/shader.hpp"

   // change the color per screen row
   static void stripes(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
     if (a.screenY & 4) a.setColor(g2::RED);
     ctx.drawStandard(a);
   }
   static const g3::Shader STRIPES = {nullptr, stripes};

   g3::Material mat = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
   mat.shader = &STRIPES;

Shader
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``VertexShader vertex``", "Vertex shader. If nullptr, standard vertex processing"
   "``SpanShader span``", "Span shader. If nullptr, standard filling"
   "``void *user``", "Arbitrary pointer passed to both shaders"
   "``uint32_t flags``", "Combination of ``ShaderFlags``"

Like materials, it must stay valid until ``endRender()``. Only triangles are affected; points and lines are drawn the standard way.
Up to 7 (``SPAN_SHADER_MAX``) ``Shader`` objects with a span shader can be used per scene. Any beyond that get the standard
filling and are counted in ``Stats::shadersDropped``.

Vertex Shaders
================================================================================

.. code-block:: cpp

   void vertexShader(const g3::VertexShaderContext &ctx, const g3::VertexIn &in,
                     uint16_t index, g3::VertexOut &out);

Called once per vertex inside ``putPrimitive()`` (the vertex cache applies). ``VertexIn`` has the members of ``Vertex``
(``position``, ``normal``, ``uv``, ``color``); its numbers and those of ``VertexOut`` are ``scalar`` (see :ref:`shader-scalar`).

.. csv-table::
   :header: "``VertexOut``", "Initial value", "Description"

   "``position``", "Vertex position", "Model space. Transformation and projection are done by the library"
   "``viewOffset``", "0", "Offset added in view space. For expanding billboards"
   "``color``", "White", "0 to 1. Stored as is; lights, vertex color and opacity are not applied"
   "``uv``", "Vertex UV", "Same units as ``Vertex::uv``. Holds the vertex UV even with ``ENV_MAP``"

Lighting is not applied automatically. The standard color is available from ``ctx.shade(in)``, and the environment map UV from ``ctx.environmentUV(in)``.
``modelView`` (the current matrix), ``material``, ``user``, ``viewPosition()``, ``viewNormal()`` and
the light values are also available.

``ctx.tangent(index, &w)`` decodes the vertex's entry of ``VertexBuffer::tangents`` (model space, unit length
within about 1%; the handedness +1 or -1 in ``w``). Without tangents it returns {0, 0, 0} and +1.
With the normal it gives the tangent frame of a normal map (``Material::normalMap``), which can be passed on
to the span shader through ``color`` or ``uv``.

.. _shader-scalar:

The Numbers of a Vertex Shader (``scalar``)
--------------------------------------------------------------------------------

A vertex shader computes in ``scalar`` and its vectors ``vec2s`` / ``vec3s`` (``shapoco/gfx3d/scalar.hpp``, included by ``shader.hpp``).
In the default float build they are ``float``, ``vec2f`` and ``vec3f`` under other names, and ``VertexIn`` is ``Vertex``.
With ``SHAPOGFX3D_FIXED_POINT=1`` ``scalar`` is a 16.16 fixed-point number (``gfx2d::fixed16q16``, ±32768 in steps of 1/65536),
the same numbers the fixed-point vertex stage works in, so a shader runs without a single float library call on cores without an FPU.
Written as below, one source serves both builds.

.. code-block:: cpp

   using namespace shapoco::gfx3d::literals;  // 0.3_s

   // a leaf that sways and is lit from one side
   static void leaf(const g3::VertexShaderContext &ctx, const g3::VertexIn &in,
                    uint16_t, g3::VertexOut &out) {
     const Uniforms &u = *(const Uniforms *)ctx.user;
     out.position = in.position + u.sway * (in.position.y * 0.1_s);  // u.sway: vec3s
     const g3::scalar lit = 0.4_s + 0.6_s * g3::clamp01(g3::dot(in.normal, u.light));
     out.color = {g3::byteToUnit(g2::colorR(in.color), lit),
                  g3::byteToUnit(g2::colorG(in.color), lit),
                  g3::byteToUnit(g2::colorB(in.color), lit)};
   }

.. csv-table::
   :header: "", "Description"

   "Constants", "``0.3_s``, ``2_s`` or ``scalar(0.3f)``; converted at compile time. A ``float`` does not convert by itself (``x * 0.5f`` is a compile error in a fixed-point build), a whole number does (``x * 2``, ``x > 0``)"
   "Operators", "``+ - * /`` and comparisons of ``scalar``; ``+ -`` of vectors and vector × ``scalar``"
   "Functions", "``dot()``, ``cross()``, ``length()``, ``normalize()``, ``lerp()``, ``clamp()``, ``clamp01()``, ``absolute()``, ``squareRoot()``, ``inverseSqrt()``, ``floorInt()``, ``roundInt()``. Do not use ``abs()``, ``sqrt()`` or ``floor()``: the C library's would silently take a fixed-point number as an ``int``"
   "Colors", "``byteToUnit(c)`` turns a channel (0 to 255) into 0 to 1; ``byteToUnit(c, k)`` also multiplies by ``k`` (below 128)"
   "Conversions", "``toScalar()``, ``toVec2s()``, ``toVec3s()``, ``toFloat()``, ``toVec2f()``, ``toVec3f()``. These convert at run time (a library call each without an FPU): use them once per frame for the uniforms, not per vertex"

Things to keep in mind for the fixed-point build:

- **Mind the range.** Nothing but the division saturates, so a sum or a product beyond ±32768 wraps around.
  ``dot(v, v)`` overflows for a vector longer than 181; use ``length()`` and ``normalize()``, which take any vector.
  Reorder expressions whose intermediate results are large (``d / (d + 7000)`` of a distance up to 30000 → compute with ``d / 2``).
- **Check once on the PC.** A host build with ``-DSHAPOGFX_FIXED_CHECK=1`` counts every result that left the range in
  ``shapoco::gfx2d::fixedOverflowCount``; run the scene with it and confirm the count stays 0.
- **Precision.** A division and ``normalize()`` are good to about 14 to 15 bits, and 1/65536 is the smallest step: wrap a time in seconds that
  only grows (after 9 hours it leaves the range), and scale very small factors up before multiplying.
- **Pass uniforms as** ``scalar`` / ``vec3s``. Convert the eye position, the time and the like once per frame (``toVec3s(eye)``).
  ``ctx.modelView`` and the material stay float in both builds.
- **Build the application with the same** ``SHAPOGFX3D_FIXED_POINT`` **as the library.** CMake (``target_link_libraries(... shapogfx)``) and ESP-IDF pass
  it on; with PlatformIO / Arduino put it in the global build flags. A mismatch stops at link time
  (``undefined reference to ... SCALAR_IS_FLOAT`` / ``SCALAR_IS_FIXED_POINT``).

``scalar`` is not tied to vertex shaders. A span shader that works out values by formulas (a position on a surface from ``u, v``, a shadow, a reflection)
can compute in it too: ``scalar::fromRaw(args.u)`` is the 16.16 value of ``SpanArgs`` in a fixed-point build (``(float)args.u * (1.0f / 65536)`` in a float build),
so the per-run arithmetic costs no float library call on cores without an FPU and stays float elsewhere. See "Slow on a core without an FPU" in
:doc:`../performance_tuning` for what it gained in demo3d.

The four demo3d scenes on the PicoSystem (RP2040, 250 MHz, 240 x 240) with their 16 vertex shaders in ``scalar``, against the float interface of 1.24.0:

.. csv-table::
   :header: "Scene", "Scene build (instructions, Cortex-M0+)", "update", "fps"

   "Plant by the window", "18.7M → 11.8M", "73.3 → 56.6 ms", "6.9 → 7.9"
   "Snowy mountain", "21.8M → 8.2M", "77.7 → 38.8 ms", "8.9 → 13.7"
   "Nightmare city", "15.0M → 9.7M", "59.2 → 44.7 ms", "8.0 → 9.1"
   "Arowana tank", "18.3M → 9.5M", "72.1 → 46.2 ms", "9.6 → 13.9"

Span Shaders
================================================================================

.. code-block:: cpp

   void spanShader(const g3::SpanShaderContext &ctx, g3::SpanArgs &args);

Called inside ``render()`` for each actually visible span. ``args`` is a copy dedicated to the shader, so it may be modified.

.. csv-table::
   :header: "``SpanArgs``", "Description"

   "``row``, ``format``", "Start of the destination row (pixel 0) and its format"
   "``x``, ``n``", "First pixel within the row and the number of pixels"
   "``screenX``, ``screenY``", "Screen position of the first pixel"
   "``r, g, b``, ``dr, dg, db``", "Vertex color (16.16, 0 to 255) and increment per pixel"
   "``u, v``, ``du, dv``", "Texture coordinates (16.16 in texels) and increments. Exact at both ends of the span, linear in between"
   "``z``, ``dz``", "NDC depth (8.24, smaller is closer) and increment. 0 in ``NO_DEPTH`` layers"
   "``texture``, ``log2w``, ``log2h``", "Texture and the log2 of its size. nullptr if none"
   "``blend``, ``alpha64``", "Blend mode and opacity (0 to 64)"
   "``ctx``", "Render context number"
   "``user``", "``Shader::user``"

``ctx.drawStandard(args)`` does the standard filling with the contents of ``args``. It may be called any number of times, allowing uses such as:

- Modifying ``setColor()`` / ``setTexture()``, ``blend`` and ``alpha64`` before drawing
- Splitting the span with ``first(k)`` and ``advance(k)`` and drawing the parts
- Drawing over it (example below)
- Pointing ``row`` / ``x`` / ``format`` at your own row buffer, drawing, processing and then writing it out

No range clipping is done, so keep ``x`` and ``n`` within the row.

.. code-block:: cpp

   // overlay distance-based fog on the standard image
   static void fog(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
     ctx.drawStandard(a);
     a.setTexture(nullptr);
     a.setColor(FOG_COLOR);
     a.blend = g3::BlendMode::ALPHA;
     a.alpha64 = fogAt(a.z);  // 0 to 64
     ctx.drawStandard(a);
   }

For per-pixel writing, ``texelAt()``, ``readPixel()`` and ``writePixel()`` work with any format. They check the format for each pixel,
so if you need speed, use ``(uint16_t *)args.row + args.x`` or ``gfx2d`` cursors directly.

Notes
--------------------------------------------------------------------------------

- Opaque materials (``BlendMode::NONE`` with a texture that is not ARGB4444) do not draw what is behind them,
  so **every pixel must be written**. To skip pixels or blend with what is behind, use ``ALPHA`` or ``ADD``.
- When rendering on 2 cores with separate contexts, shaders also run concurrently. Separate work areas by ``args.ctx``.
- For textured spans, ``u, v`` have a per-triangle offset of an integer multiple of the texture size.
- Even at perspective correction level 2, spans with a shader get the same correction as level 1.
- On RP2040 / RP2350 the interpolators can be used, but ``drawStandard()`` overwrites ``interp0`` / ``interp1``.
  Place shaders in RAM (``__not_in_flash_func``).
- With fog (``SHAPOGFX3D_FOG``) on, the fog is blended over the pixels the shader drew, unless ``ShaderFlags::NO_FOG`` is set
  (for a shader that applies the fog itself or wants none). Additive spans are left as drawn.
- A shader can read a depth map, such as a shadow map, with ``DepthMapWalker``: see :doc:`depth`.

Computing a Pattern Instead of Reading a Texture
--------------------------------------------------------------------------------

A span shader is not only for effects a texture cannot give: it can also be faster than one. A texture too large for RAM is read from flash
through a small cache, and each miss stalls the core for longer than many instructions take. A regular pattern with random variation, such as bricks,
tiles or planks, can be computed from ``u, v`` instead, and needs no flash for the picture.

It pays only if the shader is well optimized: integer arithmetic, expensive values computed once per run of pixels, and a bare inner loop.
The brick wall of SgfxBench ("Benchmark" in :doc:`../samples`) took more cycles per pixel than a 512x512 texture in flash on three of four boards
when first written, and fewer on three of four once optimized. A small texture in RAM is faster still where the picture may repeat.
Measure both on the target; the figures and the ways to optimize a shader are in "Textured pixels are slow" and "Custom shaders are slow" in :doc:`../performance_tuning`.

Passing Values from Vertex Shaders to Span Shaders
================================================================================

Colors (8 bit x 3, linearly interpolated) and UVs (16.16 x 2, perspective-corrected) can be used to pass arbitrary values.
With ``ShaderFlags::UV``, UVs are interpolated even for materials without a texture. In that case UV 1.0 is
65536 in ``SpanArgs``, the range is ±30000, and no wrapping is done.
Triangle records become the same size as textured ones.

.. note::

   When a span shader reads a fine pattern by these UVs (a table, a picture of its own, a procedural grid),
   pass them in a large unit: texels of the pattern or more, not repeats (multiply in the vertex shader, shift more in the span shader).
   A triangle stores the per-pixel gradients of u/w and v/w as whole steps of a format 2 to 4 times as coarse as 16.16,
   so up to one such step of error adds up per pixel across a triangle. With a small unit that is a texel or two over a large triangle,
   and the pattern jumps from frame to frame as the view moves, most visibly with ``SHAPOGFX3D_FIXED_POINT=1``, whose triangle setup truncates the gradients.
   demo3d's lace curtain passed 1.0 for a repeat of 128 texels (512 steps a texel) and trembled; at 64.0 a repeat it is still.
   The range stays ±30000. Textures are not affected: their UVs are in texels already.
