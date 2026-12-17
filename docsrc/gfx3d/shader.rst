Custom Shaders
################################################################################

Vertex processing and span filling (a run of consecutive pixels on one row) can be replaced per material with application functions.
The header is ``shapoco/gfx3d/shader.hpp``.

Disabled by default. Build the library with ``SHAPOGFX3D_SHADER=1`` (``CONFIG_SHAPOGFX3D_SHADER=y`` on ESP-IDF).
Even with it disabled, scenes with shaders compile and are drawn the standard way.

The in-browser sample `shader3d <../../example/shader3d/>`__ lets you try water, ice, rock, metal, grass, reptile scales, lava, toon and wood grain
shaders. The model and the light direction can be moved by dragging. The source is
`example/common/shader3d/shaders.cpp <https://github.com/shapoco/shapo-gfx/blob/main/example/common/shader3d/shaders.cpp>`__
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

   void vertexShader(const g3::VertexShaderContext &ctx, const g3::Vertex &in,
                     uint16_t index, g3::VertexOut &out);

Called once per vertex inside ``putPrimitive()`` (the vertex cache applies).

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

The interface is float even with ``SHAPOGFX3D_FIXED_POINT=1``. Only vertices of materials with a vertex shader are converted,
so those are slower on cores without an FPU.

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

Passing Values from Vertex Shaders to Span Shaders
================================================================================

Colors (8 bit x 3, linearly interpolated) and UVs (16.16 x 2, perspective-corrected) can be used to pass arbitrary values.
With ``ShaderFlags::UV``, UVs are interpolated even for materials without a texture. In that case UV 1.0 is
65536 in ``SpanArgs``, the range is ±30000, and no wrapping is done.
Triangle records become the same size as textured ones.
