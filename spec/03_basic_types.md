# Basic types

## Pixel formats (`pixel.hpp`)

```c++
enum class PixelFormat : uint8_t { GRAY1, RGB444, ARGB4444, RGB565_SWAPPED, RGB565 };
enum class BlendMode : uint8_t { NONE, ALPHA, ADD };
constexpr int bitsPerPixel(PixelFormat);
constexpr uint32_t minStride(PixelFormat, int width);
constexpr bool isFormatEnabled(PixelFormat);   // in the build (SHAPOGFX_FORMAT_*)
```

| Format | Bits/pixel | Memory layout | Native pixel (in registers) |
|---|---|---|---|
| `GRAY1` | 1 | MSB first within a byte; 1 = white | 0 or 1 |
| `RGB444` | 12 | 2 pixels in 3 bytes: `R1G1`, `B1R2`, `G2B2` (display order) | `0x0RGB` |
| `ARGB4444` | 16 | native `uint16_t` | `0xARGB`; A = 15 opaque |
| `RGB565_SWAPPED` | 16 | `uint16_t` stored with its bytes swapped relative to the CPU's order; on a little-endian CPU byte 0 = `RRRRRGGG`, byte 1 = `GGGBBBBB` | `RRRRRGGGGGGBBBBB` (5/6/5) |
| `RGB565` | 16 | native `uint16_t` (opt-in, `SHAPOGFX_FORMAT_RGB565=1`) | `RRRRRGGGGGGBBBBB` (5/6/5) |

Every row of an image starts on a byte boundary; rows are `stride` bytes apart
(`minStride(format, width)` gives the smallest legal stride).

The two 16-bit color formats are named by how they relate to the CPU, not by a
fixed byte order: RGB565 keeps the RGB565 value in the CPU's order, RGB565_SWAPPED
swaps its two bytes on every access. On a little-endian CPU -- every target so far
(ARM, Xtensa, RISC-V, x86, WebAssembly) -- RGB565_SWAPPED therefore has the high byte
first in memory. That, and RGB444, are the byte streams expected by common display
controllers over an 8-bit bus, so a Surface in either format can be transferred
without conversion. RGB565 holds the
same pixels in the CPU's own byte order, which saves the byte swap of every pixel
read and write -- one instruction on a Cortex-M3 and up, three or four on Xtensa
(ESP32-S3) or a RISC-V core without Zbb (ESP32-P4), twice that for a blended pixel.
It suits a display interface that sends 16-bit words most significant byte first:
an RP2040/RP2350 SPI in 16-bit mode or a PIO program, the i80 bus of ESP-IDF's
`esp_lcd` (with `swap_color_bytes`), and any DMA that moves 16-bit units. Only a
byte-wise SPI transfer needs RGB565_SWAPPED. ARGB4444 is a composition format (sprites with
alpha), GRAY1 a mask/monochrome format.

## Colors

`Color` is `uint32_t` ARGB8888. It is the only color type of the 2D API and is
converted to the target format once per drawing call. Helpers: `makeColor(r, g, b,
a = 255)`, `makeColorF(...)`, `makeColorHsv(h, s, v, a = 255)` (h in degrees, s and v 0..255), `colorWithAlpha`,
`lerpColor` (t in 0..256), the accessors `colorA` / `colorR` / `colorG` / `colorB`, the
`Colors::` constants (`TRANSPARENT`, `BLACK`, `GRAY`, `SILVER`, `WHITE`, `RED`, `GREEN`,
`BLUE`, `YELLOW`, `CYAN`, `MAGENTA`), and `colorToNative` /
`nativeToColor` for any format.

Per-format helpers (all `inline`): pack/unpack (`makeRgb565`, `packRgb565`,
`packRgb565Swapped`, `colorToRgb565`, `rgb565ToColor`, the same for RGB444 and ARGB4444,
`colorToGray1`), alpha blending with an opacity of 0..2^ALPHA_BITS
(`ALPHA_BITS` a template parameter, 6 by default: 0..64) (`blendAlphaRgb565`,
`blendAlphaRgb444`, `blendAlphaArgb4444`), saturating addition (`addSaturate...`),
rows of RGB565 pixels blended with or added to one color, two pixels per word
(`blendRowRgb565`, `addRowRgb565`, the results of the pixel functions),
`fill16`, `bswap16`, `log2Floor`.

## Pixel cursors

`CursorGray1`, `CursorRgb444`, `CursorArgb4444`, `CursorRgb565Swapped`, `CursorRgb565` give sequential
access to one row: `init(line, x)`, `read()`, `write(native)`, `next()`,
`skip(n)`, `fill(n, native)`. `FormatTraits<F>` maps a format to its cursor and its Color
conversions; `blendNative<F>` and `addNative<F>` blend native pixels. These are the
building blocks of both renderers and are available to applications.

## Surfaces (`surface.hpp`)

```c++
struct Texture {            // read-only image
  PixelFormat format;
  int16_t width, height;
  uint32_t stride;          // bytes per row
  const void *pixels;
};
struct Surface {            // writable image; converts implicitly to Texture
  PixelFormat format;
  int16_t width, height;
  uint32_t stride;
  void *pixels;
};
Texture makeTexture(PixelFormat, int w, int h, const void *pixels, uint32_t stride = 0);
Surface makeSurface(PixelFormat, int w, int h, void *pixels, uint32_t stride = 0);
size_t surfaceBytes(PixelFormat, int w, int h);
```

Both are aggregates and can be `constexpr`/`const` data in flash.

## `OwnedSurface` (`surface_alloc.hpp`, optional)

A movable, non-copyable object holding a zero-initialized heap buffer in a
`std::unique_ptr<uint8_t[]>` together with the matching `Surface`.
`createSurface(format, w, h)` constructs one. This is the only place in the library
that allocates; the core headers do not include `<memory>`.

## Compressed images (`compressed.hpp`, `inflate.cpp`)

```cpp
struct CompressedTexture {
  PixelFormat format; int16_t width, height; uint32_t stride;
  uint32_t dataBytes; const uint8_t *data;       // raw DEFLATE (RFC 1951) of the pixel memory
  size_t pixelBytes() const;                     // stride * height
};
size_t inflate(const uint8_t *src, size_t srcBytes, void *dst, size_t dstCapacity);
bool decompress(const CompressedTexture &, void *pixels, size_t pixelCapacity, Texture &out);
```

An image kept compressed in flash and expanded once into memory of the caller
(`img2cpp --compress`, see [Tools](14_tools.md#img2cpp)). The stream is the raw
DEFLATE of the pixel memory as the target lays it out (rows of `stride` bytes,
16-bit pixels little-endian), without a zlib or gzip wrapper and without a
checksum. `inflate()` decodes stored, fixed and dynamic blocks, writes at most
`dstCapacity` bytes and returns the number written, or 0 when the stream is
malformed, truncated or longer than the buffer (it never reads or writes outside
the two ranges, whatever the input); it allocates nothing and uses about 1.5 KB of
stack for the code tables. `decompress()` expands into `pixels`, which must hold
`pixelBytes()` and be aligned for the format (2 bytes for the 16-bit formats),
checks that the stream gives exactly that many bytes and fills `out` with a
`Texture` over the buffer; it returns false and leaves `out` unchanged otherwise.
The texture is then used like any other; the decoder is not involved in drawing.
The expanded picture costs its full size in RAM, so this suits pictures that are
loaded and replaced (backgrounds, pictures shown one at a time), not ones that could
be drawn straight from flash.


## Strip queue (`strip_queue.hpp`, optional)

`StripQueue` sends a frame to a panel with its own memory (SPI, parallel) as a stream
of short strips: a ring of `strips` buffers of `rows` rows each (typically 4 to 8
strips of 4 to 8 rows) in place of two tall strip buffers that take turns. It is
header-only, knows no platform, and serves 2D and 3D drawing alike
([`Graphics3D::beginStream()`](12_rendering_pipeline.md#streaming) is built on it).

```c++
struct Strip {
  Surface target;        // target.height rows, target.width the frame's width, tight stride
  int16_t x, y;          // of its first pixel on the screen
  uint8_t slot;          // of the queue
  bool first, last;      // of its frame
  size_t bytes() const;
};
struct StripPort {       // the platform's side
  void (*lock)(void *user); void (*unlock)(void *user);
  void (*send)(void *user, const Strip &strip);
  void (*wait)(void *user);
  void *user;
  int maxInFlight;       // default 1
};
enum class StripStatus : uint8_t { ACQUIRED, BUSY, DONE };
class StripQueue {
 public:
  static constexpr int STRIPS_MAX = 32;
  struct Config { PixelFormat format; int16_t width, rows, strips; void *pixels; StripPort port; };
  static constexpr size_t pixelBytes(PixelFormat, int width, int rows, int strips);
  bool init(const Config &);
  bool beginFrame(int16_t x, int16_t y, int16_t w, int16_t h);
  StripStatus acquire(Strip &);
  void commit(const Strip &);
  void sent();
  void waitFree(); bool idle(); void flush();
};
```

- `init()` takes the pixel memory from the application (`pixelBytes()` bytes, as the
  platform's transfer wants it: DMA capable, aligned). It fails for fewer than 2 or
  more than `STRIPS_MAX` strips, more than 255 rows, no memory, no `send`, or only
  one of `lock` / `unlock`.
- `beginFrame()` starts a frame of the rows `y .. y + h - 1`, `w` pixels from `x`
  (`w` at most the queue's width, else false and a frame of no rows). Strips of the
  frame before may still be on their way; they are sent first.
- `acquire()` hands out the next rows of the frame (`rows` of them, fewer for the
  last strip) with the next buffer of the ring, `BUSY` while every buffer is
  acquired and not yet sent, `DONE` when every row of the frame has been taken.
  Rows and buffers are given in one critical section, so the order of the buffers in
  the ring is the order of the rows, whichever core asks.
- `commit()` marks the strip drawn. Strips are passed to `StripPort::send` strictly in
  the order they were acquired: a strip that is committed before one above it waits
  for that one. `send` is called outside the critical section and never for two
  strips at a time (a call that arrives while another is sending leaves its strips
  to that one).
- `sent()` is the platform's report that the oldest strip given to `send` has left;
  its buffer is free again. It may be called from an interrupt handler.
- `StripPort::maxInFlight` is how many strips may have been given to `send` and not
  reported by `sent()`. 1 (the default) is a transfer that takes one buffer at a time
  (a DMA channel with a completion interrupt: Pico SDK, STM32 HAL, nrfx): the next
  strip is then sent from `sent()`, that is, from the interrupt. With the number of
  strips or more, `send` is only ever called from `commit()`, for a driver that has a
  queue of its own and must not be called from an interrupt (ESP-IDF `spi_master`,
  `esp_lcd`).
- `lock` / `unlock` are a critical section among the cores that draw and the context
  `sent()` is called from; both may be null when one thread does everything
  (`send` may then transfer blocking and call `sent()` before it returns). `wait`
  blocks until `sent()` may have been called; without it `waitFree()` returns at
  once and the caller spins.
- A strip with `first` set is the first of its frame: the port sets the panel's window
  (and starts the memory write) before its pixels. The strips of a frame must reach
  the panel as one stream of pixels, so the port keeps the panel selected or
  continues the write as the panel requires.
- `idle()` is true when no strip is acquired and unsent; `flush()` waits for that,
  before the panel is used in another way.

The queue trades frame rate for RAM by what it holds (`strips x rows`): that many
rows may be drawn ahead of the transfer where the picture is quick to draw, and that
much of a frame is sent while the next one is built. Measured with demo3d on the CYD
(ESP32, 320 x 240, SPI 40 MHz; against two 80-row strips, 102 KB): 8 x 8 rows (41 KB)
-1 to +3%, 16 x 4 (41 KB) -1 to +3%, 4 x 8 (20 KB) -8 to +2%, 4 x 4 (10 KB) -2 to
-13%, 2-row strips 4 to 19% slower; a transfer of its own costs
about 18 us there, so a frame of 8-row strips takes 31.3 ms to send, of 4-row strips
31.8 ms, of 1-row strips 35.1 ms. On the RP2350 (demo3d, SPI 62.5 MHz, a DMA channel
taking one strip at a time; against two 80-row strips, 100 KB, with each scene held):
8 x 8 -0.3 to +6%, 16 x 4 -1 to +5%, 4 x 8 -9 to +3%, 8 x 4 -10 to 0%, 4 x 4 -3 to
-14%.

## Geometry (`math2d.hpp`)

`vec2f`, `colorf` (float RGBA used by the 3D API), `vec2i`, `Rect` (with `right()`,
`bottom()`, `isEmpty`, `contains`, `normalized`, `intersect`, `offset`), `RectF` (its float
counterpart, constructible from a `Rect`: `right()`, `bottom()`, `isEmpty`, `normalized`,
`offset`), `clamp01`, `clampf(v, lo, hi)` (NaN becomes `lo`), `clampInt(lo, hi, v)`,
`lerp`, `smoothstep(e0, e1, x)`, and `affine2f`:

```c++
struct affine2f {            // x' = a x + c y + tx, y' = b x + d y + ty
  float a, b, c, d, tx, ty;
  static affine2f identity(), translation(x, y), scaling(sx, sy), scaling(s),
                  rotation(angle), rotation(angle, cx, cy), shearing(kx, ky);
  // the point (pivotX, pivotY) to (x, y), scaled by (sx, sy), then rotated about it
  static affine2f placement(x, y, angle, sx = 1, sy = 1, pivotX = 0, pivotY = 0);
  affine2f &translate(x, y), &scale(sx, sy), &scale(s), &rotate(angle), &shear(kx, ky),
           &multiply(const affine2f &);   // multiply on the right: applies first
  vec2f apply(x, y) const; vec2f apply(vec2f) const; vec2f applyLinear(vec2f) const;
  float determinant() const; bool invert(affine2f &out) const;
};
affine2f operator*(const affine2f &m, const affine2f &n);  // n first, then m
vec2f operator*(const affine2f &, const vec2f &);
```

Coordinates are continuous (pixel `(x, y)` covers `[x, x + 1) x [y, y + 1)`), angles
are radians and turn clockwise on screen. The member functions work like a canvas
context: `translation(x, y).rotate(a).scale(s).translate(-w / 2, -h / 2)` centers an
image on `(x, y)`, which is what `placement(x, y, a, s, s, w / 2, h / 2)` builds
directly.

## Fixed-point numbers (`fixed.hpp`, optional)

`fixed<T, S>` is a number held as a signed integer `T` (`raw`) with `S` fraction
bits; `gfx2d.hpp` does not include the header. Aliases: `fixed16q16`, `fixed8q24`,
`fixed14q18`, `fixed2q30` (all on `int32_t`).

- Values of one format add, subtract, multiply, divide, negate and compare with the
  operators. The product of two 32-bit values is taken in 64 bits and shifted back by
  `S` (built from 16-bit halves on the Cortex-M0+, without a library call). `<<` and
  `>>` shift the raw value. `a / b` is two 32-bit divisions for a 32-bit format of 16
  fraction bits or fewer (exact while |b| < 2^(32 - S) raw, good to about 31 - S bits
  beyond) and a 64-bit division otherwise; it is limited to the range, and 0 for a
  divisor of 0. Nothing else saturates: a sum or a product overflows as that of the
  integer does.
- A whole number converts implicitly (`x * 2`, `x + 1`, `x < 0`, `x / 3`; these
  work on the raw value with a plain integer operation). A `float` converts only
  explicitly (`fixed16q16(0.3f)`, rounded to nearest): `x * 0.5f` and
  `fixed16q16 y = 0.5f` do not compile, as they would otherwise be cut down to a
  whole number without a word. Another format converts explicitly too (the fraction
  bits are shifted; the rest must fit). `fromRaw()`, `toFloat()`, `toInt()` (towards
  minus infinity) and `to<Fixed>()` are the other conversions. The default constructor
  leaves the value uninitialized.
- `mulWide(a, b)` is the exact product of two 32-bit formats as a
  `fixed<int64_t, Sa + Sb>`, to be summed and narrowed once (`.to<Fixed>()`): a matrix
  row or a dot product.
- `absolute()`, `clamp()`, `clamp01()`, `lerp()`, `floorInt()`, `roundInt()`,
  `squareRoot()` (an integer root, bit by bit: no division, to 16 significant bits)
  and `inverseSqrt()` (the root and a division). They are not named after the C
  library's functions, which would accept a fixed-point number through its conversion
  to `int`.
- `SHAPOGFX_FIXED_CHECK=1` (for a host build) counts in `fixedOverflowCount` every
  sum, difference, product, narrowing and quotient that did not fit its format.

The fixed-point vertex stage of the 3D renderer holds its values in this type
([Fixed-point vertex stage](12_rendering_pipeline.md#fixed-point-vertex-stage-shapogfx3d_fixed_point)),
and `fixed16q16` is the `scalar` of a vertex shader in such a build
([The numbers of a vertex shader](10_custom_shaders.md#the-numbers-of-a-vertex-shader-scalarhpp)).

## Hashes and noise (`noise.hpp`, optional)

Header-only helpers for procedural textures, terrain and particles, with the same
result on every target and run: `hash32(x)` and `hash32(x, y, seed)` (32 mixed bits),
`hash01(...)` of the same arguments (a float, `0 <= v < 1`), `valueNoise(x, y, seed =
0)` (0..1), `fbm(x, y, octaves, seed = 0)` (its fractal sum, -1..1) and `Rng` (a
xorshift32 generator: `next()`, `uniform()`, `range(lo, hi)`, `below(n)`). No other
header includes it.
