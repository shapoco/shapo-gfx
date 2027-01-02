Surface and Texture
################################################################################

Headers: ``shapoco/gfx2d/surface.hpp``, ``shapoco/gfx2d/surface_alloc.hpp`` (optional)

Texture (read-only image)
================================================================================

.. code-block:: cpp

   struct Texture {
     PixelFormat format;
     int16_t width;
     int16_t height;
     uint32_t stride;     // row pitch (bytes)
     const void *pixels;

     const uint8_t *linePtr(int y) const;
   };

The input of 3D textures and of 2D ``drawImage()`` / ``drawBitmap()``.
Since it is an aggregate, it can be initialized as ``const`` data in flash.

.. code-block:: cpp

   alignas(4) static const uint16_t checkerData[64 * 64] = { /* RGB565_SWAPPED */ };
   static const g2::Texture checker = {g2::PixelFormat::RGB565_SWAPPED, 64, 64, 128, checkerData};

When used by the 3D renderer, the width and height must be powers of two.
``bin/img2cpp`` generates headers in this form from image files (:doc:`../tools/img2cpp`).

Surface (writable image)
================================================================================

.. code-block:: cpp

   struct Surface {
     PixelFormat format;
     int16_t width;
     int16_t height;
     uint32_t stride;
     void *pixels;

     uint8_t *linePtr(int y) const;
     Texture asTexture() const;
     operator Texture() const;      // implicitly convertible to Texture
   };

The destination of ``Graphics2D`` and the output of ``Graphics3D::render()``.
A ``Surface`` can be used directly as a ``Texture`` for other drawing (e.g. to paste the result of off-screen rendering).

Helper functions
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Function", "Description"

   "``Texture makeTexture(PixelFormat, int w, int h, const void *pixels, uint32_t stride = 0)``", "stride = 0 means the minimum stride"
   "``Surface makeSurface(PixelFormat, int w, int h, void *pixels, uint32_t stride = 0)``", "Same as above"
   "``size_t surfaceBytes(PixelFormat, int w, int h)``", "Byte count when tightly packed"

OwnedSurface (optional)
================================================================================

The header ``shapoco/gfx2d/surface_alloc.hpp`` provides ``OwnedSurface``, which allocates the pixel
buffer on the heap and frees it automatically. The library itself never allocates memory, so include this header
only when the application wants easier lifetime management of off-screen buffers and the like.

.. code-block:: cpp

   #include "shapoco/gfx2d/surface_alloc.hpp"

   g2::OwnedSurface offscreen = g2::createSurface(g2::PixelFormat::RGB444, 96, 64);  // zero-initialized
   g2::Graphics2D g(offscreen);          // implicit conversion to const Surface &
   g.clear(g2::Colors::BLACK);
   screen.drawImage(offscreen, 10, 10);  // also implicitly converts to Texture

- Owns its storage with ``std::unique_ptr<uint8_t[]>``. Movable, not copyable.
- Has ``valid()``, ``surface()``, ``format()``, ``width()``, ``height()``, ``stride()``, ``pixels()`` and ``bytes()``.
- A moved-from object becomes invalid (``valid() == false``).

Caching a translucent overlay
================================================================================

A panel with text and icons that changes rarely, drawn over a moving background, is drawn into every strip of
every frame when it is drawn directly. Draw it once into an ARGB4444 surface instead, and draw that surface with
``drawImage()`` in each strip (one ARGB4444 sprite row per screen row: about 15 cycles per pixel with
``SHAPOGFX_PIE``, 57 without, on the ESP32-S3 / P4). Redraw the cache only when its content changes.

.. code-block:: cpp

   // Once, and whenever the text changes
   g2::Graphics2D c;
   c.init(arena, arenaBytes);
   c.setTarget(cache);                              // ARGB4444, the size of the panel
   c.clear(g2::makeColor(255, 255, 255, 0));        // the panel's color, alpha 0
   c.fillRoundRect(0, 0, w, h, 10, g2::makeColor(255, 255, 255, 90));
   c.setTextOutline(g2::Colors::BLACK, 2);
   c.drawString(10, 10, "Sunny 12.3 C");

   // In app::draw(), every strip
   g.drawImage(cache, panelX, panelY);

**Clear to the color of the translucent layer, not to** ``TRANSPARENT``. ``ALPHA`` blending into an ARGB4444
target interpolates the color as if the target pixel were opaque and accumulates the alpha
(:doc:`graphics2d`, "Blend"), so a white panel at alpha 90 drawn into a surface cleared to transparent black is
stored as grey and comes out darkened. Compared with drawing the same panel directly (a 200 × 80 test on the PC,
largest difference of the three channels, 0 to 255): cleared to ``TRANSPARENT``, 59 on average over the plain
part of the panel; cleared to the panel's color with alpha 0, 7 on average, up to 40 at antialiased edges of the
outlined text. The rest of the difference is the 4-bit channels and alpha of ARGB4444: soft shadows and
gradients band. When translucent parts of several colors lie over nothing opaque in the overlay, clear to the
color of the largest; the others take on some of that color.

Compressed images (optional)
================================================================================

``shapoco/gfx2d/compressed.hpp``

A picture can be kept compressed in flash and expanded into RAM before use, when the flash is short and RAM (PSRAM, for
instance) is not. ``img2cpp --compress`` (:doc:`../tools/img2cpp`) writes a ``CompressedTexture``:

.. code-block:: cpp

   struct CompressedTexture {
     PixelFormat format;
     int16_t width, height;
     uint32_t stride;         // bytes per row once expanded
     uint32_t dataBytes;      // size of the compressed stream
     const uint8_t *data;     // raw DEFLATE (RFC 1951) of the pixel memory
     size_t pixelBytes() const;   // stride * height: the memory decompress() needs
   };

.. csv-table::
   :header: "Function", "Description"

   "``bool decompress(const CompressedTexture &src, void *pixels, size_t pixelCapacity, Texture &out)``", "Expands ``src`` into ``pixels`` (at least ``src.pixelBytes()`` bytes, aligned to 2 bytes for the 16-bit formats) and makes ``out`` a texture over them. Returns false, leaving ``out`` alone, if the buffer is too small or the data is damaged"
   "``size_t inflate(const uint8_t *src, size_t srcBytes, void *dst, size_t dstCapacity)``", "The decoder by itself: expands a raw DEFLATE stream (no zlib or gzip header) and returns the number of bytes written, or 0 on an error or when ``dstCapacity`` is too small. Usable for other compressed data"

- The decoder allocates nothing and uses about 1.5 KB of stack. It never reads or writes outside the two buffers,
  whatever the input.
- The expanded texture is an ordinary ``Texture``; nothing is decoded while drawing. To replace a picture, expand the next
  one into the same memory.
- The picture now takes its full size in RAM, so this is for pictures that are swapped in and out (backgrounds, one
  screen at a time) on boards with RAM to spare. A picture that fits in flash is better left there uncompressed.
- The stream holds the pixels in little-endian memory order, which is that of every supported target.
