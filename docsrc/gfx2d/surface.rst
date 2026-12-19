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
