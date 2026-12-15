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
`colorToGray1`), alpha blending with an opacity of 0..2^SHIFT
(`SHIFT` a template parameter, 6 by default: 0..64) (`blendAlphaRgb565`,
`blendAlphaRgb444`, `blendAlphaArgb4444`), saturating addition (`addSaturate...`),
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

## Hashes and noise (`noise.hpp`, optional)

Header-only helpers for procedural textures, terrain and particles, with the same
result on every target and run: `hash32(x)` and `hash32(x, y, seed)` (32 mixed bits),
`hash01(...)` of the same arguments (a float, `0 <= v < 1`), `valueNoise(x, y, seed =
0)` (0..1), `fbm(x, y, octaves, seed = 0)` (its fractal sum, -1..1) and `Rng` (a
xorshift32 generator: `next()`, `uniform()`, `range(lo, hi)`, `below(n)`). No other
header includes it.
