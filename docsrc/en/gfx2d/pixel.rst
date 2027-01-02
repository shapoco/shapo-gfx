Pixel Formats and Colors
################################################################################

Header: ``shapoco/gfx2d/pixel.hpp`` (included by ``shapoco/gfx2d/gfx2d.hpp``)

PixelFormat
================================================================================

.. code-block:: cpp

   enum class PixelFormat : uint8_t { GRAY1, RGB444, ARGB4444, RGB565_SWAPPED, RGB565 };

.. csv-table::
   :header: "Value", "Bits/px", "Memory layout", "Native pixel (in-register representation)"

   "``GRAY1``", "1", "MSB first within a byte, 1 = white", "0 or 1"
   "``RGB444``", "12", "2 pixels in 3 bytes: ``R1G1``, ``B1R2``, ``G2B2``", "``0x0RGB``"
   "``ARGB4444``", "16", "Native ``uint16_t``", "``0xARGB``, A = 15 is opaque"
   "``RGB565_SWAPPED``", "16", "``uint16_t`` stored byte-swapped relative to the CPU byte order. On a little-endian CPU, byte0 = ``RRRRRGGG``, byte1 = ``GGGBBBBB``", "``RRRRRGGGGGGBBBBB`` (5/6/5)"
   "``RGB565``", "16", "Native ``uint16_t`` (CPU byte order)", "``RRRRRGGGGGGBBBBB`` (5/6/5)"

Each row starts at a byte boundary, and rows are ``stride`` bytes apart.
``minStride(format, width)`` returns the minimum stride that holds ``width`` pixels.

A "native pixel" is the value of one pixel as handled in registers by the cursors and conversion functions described below.
``RGB565_SWAPPED`` is byte-swapped in memory, but in registers it has the ordinary 5/6/5 bit layout.
The names of the two 16-bit formats describe their relation to the CPU, not a fixed byte order (``RGB565`` keeps the CPU order,
``RGB565_SWAPPED`` swaps the two bytes on every access). All target CPUs (ARM, Xtensa, RISC-V, x86, WebAssembly) are
little-endian, so ``RGB565_SWAPPED`` has the high byte first in memory, which matches the transfer order of 8-bit bus displays.
``RGB565`` (disabled by default; enabled with ``SHAPOGFX_FORMAT_RGB565=1``) holds the same pixels in CPU byte order, so no byte swap is needed on each read or write
(especially effective on Xtensa (ESP32-S3) and RISC-V (ESP32-P4), which lack a byte-reverse instruction).

BlendMode
--------------------------------------------------------------------------------

.. code-block:: cpp

   enum class BlendMode : uint8_t { NONE, ALPHA, ADD };

.. csv-table::
   :header: "Value", "Description"

   "``NONE``", "Overwrite"
   "``ALPHA``", "Alpha blending"
   "``ADD``", "Additive blending (saturating)"

Helper functions
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Function", "Description"

   "``int bitsPerPixel(PixelFormat)``", "Number of bits per pixel"
   "``uint32_t minStride(PixelFormat, int width)``", "Minimum row pitch (bytes)"
   "``bool isFormatEnabled(PixelFormat)``", "Whether the format is enabled at compile time"

Color (ARGB8888)
================================================================================

.. code-block:: cpp

   using Color = uint32_t;  // 0xAARRGGBB

The only color type the 2D API accepts. Alpha = 255 is opaque, 0 is fully transparent.
It is converted to the destination format on each draw call, so the same code works regardless of the format.

.. csv-table:: Constants (``Colors`` namespace)
   :header: "Value", "Color"

   "``Colors::TRANSPARENT``", "Fully transparent (0x00000000)"
   "``Colors::BLACK`` / ``WHITE`` / ``GRAY`` / ``SILVER``", "Black / white / gray / silver"
   "``Colors::RED`` / ``GREEN`` / ``BLUE``", "Red / green / blue"
   "``Colors::YELLOW`` / ``CYAN`` / ``MAGENTA``", "Yellow / cyan / magenta"

.. csv-table:: Construction and decomposition
   :header: "Function", "Description"

   "``Color makeColor(int r, int g, int b, int a = 255)``", "From 0..255 components (out-of-range values are clamped)"
   "``Color makeColorF(float r, float g, float b, float a = 1)``", "From 0..1 floats"
   "``Color makeColorF(const colorf &)``", "From a ``colorf`` (the float color of the 3D API)"
   "``Color makeColorHsv(int h, int s, int v, int a = 255)``", "From HSV. h is in degrees (any value wraps into 0..359), s and v are 0..255"
   "``Color colorWithAlpha(Color, int a)``", "Replaces only the alpha"
   "``Color lerpColor(Color a, Color b, int t)``", "Interpolation. t is 0..256 (256 gives b)"
   "``int colorA/R/G/B(Color)``", "Extracts a component"
   "``uint32_t colorAlpha64(Color)``", "Converts alpha to 0..64 (for blending)"

Per-format conversion
================================================================================

Functions for converting to and from each format's native pixels, and for alpha and additive blending.
All are ``inline`` and intended for use inside per-pixel loops.

.. csv-table::
   :header: "Function", "Description"

   "``uint32_t colorToNative(PixelFormat, Color)`` / ``Color nativeToColor(PixelFormat, uint32_t)``", "Conversion to and from any format"
   "``makeRgb565(r5, g6, b5)``, ``colorToRgb565``, ``rgb565ToColor``", "RGB565 (5/6/5)"
   "``packRgb565(float r, g, b)`` / ``packRgb565(colorf)``", "float to RGB565 (rounded to nearest)"
   "``packRgb565Swapped(...)``", "Same as above, but returned in RGB565_SWAPPED memory order (byte-swapped)"
   "``blendAlphaRgb565(dst, src, alpha64)``", "Alpha blending (alpha is 0..64)"
   "``addSaturateRgb565(dst, r5, g6, b5)`` / ``addSaturateRgb565(dst, src)``", "Saturating addition"
   "``blendRowRgb565<SWAP>(dst, n, src, alpha64)``, ``addRowRgb565<SWAP>(dst, n, src)``", "The same two over a row of ``n`` pixels with one color, two pixels per 32-bit word where possible (``SWAP``: the pixels are RGB565_SWAPPED; ``src`` is native)"
   "``makeRgb444``, ``colorToRgb444``, ``rgb444ToColor``, ``rgb565ToRgb444``, ``rgb444ToRgb565``, ``blendAlphaRgb444``, ``addSaturateRgb444``", "RGB444"
   "``makeArgb4444``, ``colorToArgb4444``, ``argb4444ToColor``, ``blendAlphaArgb4444``, ``addSaturateArgb4444``", "ARGB4444. The alpha of a blend result is the union of both"
   "``colorToGray1``, ``rgb565ToGray1``, ``gray1ToColor``", "GRAY1 (thresholded by luminance)"
   "``bswap16(uint16_t)``", "Byte swap"
   "``fill16(uint16_t *dst, int n, uint16_t v)``", "Fast fill of 16-bit values (uses 32-bit writes where possible)"
   "``log2Floor(int)``", "floor(log2(v))"

Pixel cursors
================================================================================

Small structs for sequential access to the pixels of one row. There is one per format,
``CursorGray1``, ``CursorRgb444``, ``CursorArgb4444``, ``CursorRgb565Swapped`` and ``CursorRgb565``, all with the same interface.
They are building blocks of both the 2D and 3D rasterizers, and applications can use them too.

.. code-block:: cpp

   struct CursorRgb565Swapped {
     void init(void *line, int x);   // position at pixel x of the row starting at line
     uint32_t read() const;          // current pixel (native representation)
     void write(uint32_t native);    // write the current pixel
     void next();                    // advance by 1 pixel
     void skip(int n);               // advance by n pixels
     void fill(int n, uint32_t v);   // fill n pixels with v and advance
   };

The ``RGB444`` cursor tracks the nibble boundary at odd x internally, and the ``GRAY1`` cursor tracks the bit position.

Template helpers
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Name", "Description"

   "``FormatTraits<F>``", "Provides the ``Cursor`` type, ``fromColor()``, ``toColor()`` and ``fromRgb565()``"
   "``blendNative<F>(dst, src, alpha64)``", "Alpha blending between native pixels"
   "``addNative<F>(dst, src)``", "Saturating addition between native pixels"

Example: drawing a checkerboard with a hand-written loop
--------------------------------------------------------------------------------

.. code-block:: cpp

   uint16_t pixels[64 * 64];  // RGB565_SWAPPED
   for (int y = 0; y < 64; y++) {
     g2::CursorRgb565Swapped cur;
     cur.init(pixels + y * 64, 0);
     for (int x = 0; x < 64; x++) {
       bool c = ((x >> 3) ^ (y >> 3)) & 1;
       cur.write(g2::makeRgb565(c ? 31 : 8, c ? 63 : 16, c ? 31 : 8));  // native 5/6/5
       cur.next();
     }
   }
