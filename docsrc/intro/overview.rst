Overview
################################################################################

What is ShapoGFX
================================================================================

ShapoGFX is a 2D/3D graphics library for embedded systems.
It is designed for MCUs such as the RP2350 and ESP32 drawing to small RGB565 / RGB444 displays
connected over SPI or a parallel bus.

- **Pure C++17**: No dependency on any particular platform or external library.
  It builds as-is on a PC and also runs in the browser via WebAssembly.
- **No dynamic memory allocation inside the library**: The user provides the destination buffers,
  and the 3D renderer's working memory and the 2D state stack are carved out of an arena the user passes in.
  Model data (vertex arrays, textures, fonts) is only referenced, so it can live in flash as ``const`` data.
- **3D without a frame buffer**: The 3D renderer draws with a scanline algorithm and has neither a frame buffer nor a Z buffer.
  It can draw any rectangular region of the screen, so you can render in bands into a small transfer buffer and send them to the display one after another.
- **Common foundation for 2D and 3D**: Pixel formats, colors, and ``Surface`` / ``Texture`` are shared by 2D and 3D.
  Combinations such as overlaying a 3D scene on a background drawn in 2D, or pasting 3D output as a 2D image, come naturally.

Namespaces and layout
================================================================================

.. csv-table::
   :header: "Namespace / directory", "Contents"

   "``shapoco::gfx2d``  (``include/shapoco/gfx2d/``)", "Pixel formats, colors, Surface / Texture, the Graphics2D drawing API, fonts"
   "``shapoco::gfx3d``  (``include/shapoco/gfx3d/``)", "Graphics3D renderer, basic shapes, static scenes (Mesh / Node / Scene), skeletal animation (``rig``), vectors and matrices"
   "``src/gfx2d/``, ``src/gfx3d/``", "Implementation (sources compiled as C++17)"
   "``bin/``", "Python tools that convert images, glTF, DragonBones and SVG into C++ code (img2cpp, gltf2cpp, dbones2cpp, svg2cpp)"
   "``test/``", "Self-checking tests (CTest)"

Supported pixel formats
================================================================================

.. csv-table::
   :header: "``PixelFormat``", "Bits/px", "Memory layout", "Use"

   "``GRAY1``", "1", "MSB first, 1 = white", "Masks, monochrome images, fonts"
   "``RGB444``", "12", "2 pixels packed into 3 bytes (``R1G1 B1R2 G2B2``, display transfer order)", "12-bit color displays"
   "``ARGB4444``", "16", "Native ``uint16_t``, ``0xARGB``, A = 15 is opaque", "Sprites with alpha, compositing"
   "``RGB565_SWAPPED``", "16", "Stored byte-swapped relative to the CPU byte order (on a little-endian CPU the high byte comes first, matching the display transfer order)", "16-bit color displays, frame buffers"
   "``RGB565``", "16", "Native ``uint16_t`` (CPU byte order)", "Displays fed in 16-bit units (RP2 SPI 16-bit mode or PIO, ESP32 ``esp_lcd`` i80, etc.)"

Because ``RGB565_SWAPPED`` is stored already byte-swapped, it can be DMA-transferred to an SPI / parallel display controller
in 8-bit units without conversion.
For interfaces that send 16-bit units MSB first, using ``RGB565`` removes the byte swap on every pixel read and write.

- The 2D API (``Graphics2D``) handles all 5 formats both as destinations and as images.
- The 3D renderer supports ``RGB565_SWAPPED``, ``RGB565`` and ``RGB444`` as **output**, and all 5 formats as **textures**.
- Formats you don't need can be disabled with the compile-time macros ``SHAPOGFX_FORMAT_*`` to reduce code size
  (see :doc:`getting_started`).

Main limitations
================================================================================

These are the limitations you should know before using the library.

3D renderer
--------------------------------------------------------------------------------

- Texture width and height must be **powers of two** (coordinates are wrapped with a bit mask).
  Textures whose sizes are not powers of two repeat incorrectly.
- The only output formats are ``RGB565_SWAPPED``, ``RGB565`` and ``RGB444``. ``render()`` to a ``Surface`` of any other format draws nothing.
- Triangles that cross the near plane or lie in front of it are **discarded, not clipped**.
  Polygons extremely close to the camera disappear.
- Polygons that pass through each other are **not split by default**: the line where they meet is jagged.
  ``SHAPOGFX3D_INTERSECT=1`` cuts them where they meet, except two translucent ones ("Intersecting Polygons" in :doc:`../gfx3d/concepts`).
- The state stack (``pushState()``) is 16 deep. Beyond that, ``pushState()`` returns false and
  ``putNode()`` skips that subtree.
- The triangle buffer's capacity is determined by the arena size (primitives are held as variable-length records
  carrying only the attributes each needs, so the budget is in bytes, not a count). The span pool is sized from the arena
  by default but can be set with ``Config::spanCapacity``. Anything that overflows is not drawn in that frame
  (check usage, peak and the number discarded with ``getStats()``).
- A primitive has at most 65535 vertices; indices are ``uint16_t``.
- The alpha of vertex colors (``Vertex::color``) is ignored. Translucency is per material.
- Lines are fixed at 1 px wide. Points are squares of 1 to 64 px set with ``setPointSize()``. Lighting and textures are not applied to lines and points.
- Pixel processing is fixed-point, and colors are quantized by truncation (generally within 1 LSB of a float implementation).
- Perspective correction of texture coordinates is "vertical only" by default. Large surfaces whose depth changes horizontally
  (such as walls extending sideways) keep affine distortion within a span. Full correction can be selected with a compile option.

2D API
--------------------------------------------------------------------------------

- ``fillPolygon()`` handles at most 32 intersections per scanline.
- Transform matrices are affine only. Antialiasing is OFF by default; with ``setAntialias(true)`` it applies to
  vector drawing, area fills, lines and outlines, transformed images (bilinear) and text
  (:doc:`../gfx2d/vg`). When OFF, scaled or rotated shapes and images are drawn with nearest-neighbor sampling.
- ``Graphics2D`` holds a copy of the ``Surface`` struct. The user manages the lifetime of the pixel buffer.
- Colors are taken as ARGB8888 and converted to the destination format on each draw call.
  The blend mode and opacity are set in the state (by default, blending occurs when alpha < 255).

Common
--------------------------------------------------------------------------------

- Not thread-safe. Use one ``Graphics2D`` / ``Graphics3D`` per thread.
- Macros such as ``SHAPOGFX_FORMAT_*`` must have the same value in every translation unit that includes the headers
  (giving them as global compiler definitions is the safest way).
- The library itself does not use the heap. The only exception is ``OwnedSurface`` in the optional header ``surface_alloc.hpp``.

Performance guide
================================================================================

One frame of the 480x320 demo scene (a torus, 4 cubes and a windmill model, including translucency, textures and an environment map):

- WebAssembly on a desktop PC (Node.js, single thread): under 1 ms
- RP2350 @ 312 MHz, single core: ``render()`` about 55 ms (15 to 18 fps).
  Measured before pixel processing was converted to fixed-point, with perspective correction level 0.

License
================================================================================

MIT License. The bundled Adafruit ``gfxfont.h`` is under the BSD license; its notice is included in
`LICENSE <https://github.com/shapoco/shapo-gfx/blob/main/LICENSE>`__.
