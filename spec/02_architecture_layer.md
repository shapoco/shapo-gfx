# Architecture layer

## Target detection and the 3D hooks

`src/common/arch_detect.hpp` detects the target for both renderers
(`SHAPOGFX_ARCH_RP2`, `SHAPOGFX_ARCH_ESP32S3`, `SHAPOGFX_ARCH_ESP32P4`, else
`SHAPOGFX_ARCH_GENERIC`; any of them may be defined by hand). The 3D renderer's
architecture-specific code lives in `src/gfx3d/arch/`, behind a few hooks with a
portable implementation that is always present (`generic.hpp`); `arch.hpp` selects
the implementation. The ESP8266 is `SHAPOGFX_ARCH_GENERIC`:
the ESP8266_RTOS_SDK defines `ESP_PLATFORM` too, but its `CONFIG_IDF_TARGET_ESP8266`
selects none of these targets. `SHAPOGFX_ARCH_SPLIT_MUL64` (on by default for `__ARM_ARCH_6M__` and
the ESP8266 -- `CONFIG_IDF_TARGET_ESP8266`, `ESP8266` or `ARDUINO_ARCH_ESP8266` --
and settable by hand for any other core without a 32x32 -> 64 multiply) selects
`split_mul.hpp`. The hooks: `mul64` (a 32x32 -> 64-bit product, used by the
fixed-point vertex stage and the edges of both setups) and `mulShiftU16` (a 32x16-bit product shifted
right, used by the perspective division; its two low bits may be 0), `clz32` (leading zeros,
used by the same: from the exponent of the value as a float on a RISC-V core without Zbb, the
ESP32-P4, which would call `__clzsi2()`), `GouraudRG` (red and green of an opaque,
untextured, smoothly shaded RGB565 / RGB565_SWAPPED span whose color changes quickly, interp1 on RP2) and `RenderState`
(hardware state that `render()` saves and restores), `divf` (a float division, used by the
float triangle setup: on an Xtensa core with a divide-step FPU, the ESP32 and the ESP32-S3,
the instruction sequence of `__divsf3()` inline, which GCC would call; same result bit for
bit) and `truncSat` (float to `int32_t`, saturating: one instruction on the Xtensa, ARM and
RISC-V FPUs, comparisons before a cast elsewhere); these two are in `fpu.hpp`. With `SHAPOGFX3D_RP2_INTERP` the target
must link `hardware_interp`; `render()` saves and restores `interp0` and `interp1` of
the calling core, so interrupt handlers running during `render()` must not use them.

## 2D hooks

The 2D renderer's hooks are in `src/gfx2d/arch.hpp`. With `SHAPOGFX2D_FPU_SQRT`
(on where the compiler reports a hardware FPU) the integer square root of the
ellipse extents starts from `sqrtf()` (one `vsqrt` on the Cortex-M33) and is settled
to the exact floor by at most one step each way, instead of the 16-iteration integer
root, which a core without an FPU keeps. With `SHAPOGFX2D_RP2_INTERP`
a rotated or sheared `drawImage()` / `drawSilhouette()` walks the source through `interp0` -- lane 0 turns
the 16.16 u into the byte offset of the texel, lane 1 the 16.16 v into the byte
offset of the row (hence the power-of-two stride), `POP_FULL` returns the address
and steps both; the lanes' shift is a right rotation, so each mask ends at the top of
the integer part (lane 0 bits 1..16, lane 1 bits log2(stride)..15 + log2(stride)) to
keep the rotated fraction bits out (1.7.1 and earlier masked up to bit 31 and read
from a wrong address on the hardware) -- which takes the per-pixel fetch of a copy from 11 instructions
to 5 on the Cortex-M33. The call saves and restores `interp0` of the calling core;
the same caveat about interrupt handlers applies, and the target must link
`hardware_interp`. Every other image goes through the portable walk, which gives
the same pixels.

## Word loads (`SHAPOGFX_ARCH_WORD_LOADS`)

With `SHAPOGFX_ARCH_WORD_LOADS` (on by default for the ESP8266, detected like
`SHAPOGFX_ARCH_SPLIT_MUL64`, and settable by hand) the hooks `loadBit()` and
`loadPixel16()` read the aligned 32-bit word that holds a source pixel and extract
the pixel by a shift. The ESP8266 maps its flash into the instruction address space,
which takes 32-bit loads only: an 8- or 16-bit load of constant data raises an
exception that the SDK emulates (ESP8266_RTOS_SDK v3.4 at 160 MHz: 0.9 us a load,
against 0.09 us for a word and 0.05 us for a 16-bit load from RAM). The hooks serve
the walkers of the scaled and the transformed `drawImage()` / `drawSilhouette()` for
GRAY1 and the 16-bit formats, and the 1-bit masks (`drawBitmap()`, glyphs);
TexBreakout on an ESPboy (128x128) goes from 16 to 26-27 fps with them. Still loaded
8 or 16 bits at a time: the untransformed `drawImage()` other than the copy of a
16-bit format onto itself (a `memcpy`), RGB444 sources, the texels of an antialiased
image, and the fields of `Texture`, font and rig data. The word load needs a
little-endian CPU (anything else is a compile-time error) and 16-bit pixels on even
addresses. It reads up to three bytes before or after the pixel, which are bytes of
the same aligned word and therefore of the same page and memory region: it cannot
fault whatever the buffer, and the address sanitizer is told not to instrument it.
The pixels are the same either way; an image in RAM costs 5 instructions more per
pixel on the lx106 (17 instead of 12 for a transformed copy).

## PIE SIMD kernels (`SHAPOGFX_PIE`)

With `SHAPOGFX_PIE` (on by default on the ESP32-S3 and the ESP32-P4 under ESP-IDF,
detected like the architecture macros) the row operations of an RGB565 or
RGB565_SWAPPED target that the kernels of `src/common/pie.hpp` cover go eight pixels
at a time through the chip's 128-bit SIMD unit (`ee.*` instructions on the Xtensa
S3, `esp.*` on the RISC-V P4, from the same kernel sources behind a few macros).
Every kernel computes exactly the pixels of the portable code it stands in for: the
target row is read and written in aligned 16-byte blocks, the lanes of a partial
block at either end of a span go through a small aligned buffer so that no byte
outside the span is written, and a source (sprite, texels, Colors) is loaded
unaligned, never from a 16-byte block that holds none of its bytes. The kernels:
`fillSpanT()` (fill, blend and additive blend of one color: every opaque or
translucent shape; also the flat, untextured, blended or added spans of the 3D
renderer), `writeColorsT()` with alpha (`paintAlphaRow()` of the LVGL
fonts, gradients, antialiased edges), the ARGB4444 sprite blend of
`drawImage()` (untransformed through `blendRowT()`; scaled and transformed by
gathering the stored pixels of a chunk of 64 and blending them in one go), the
1-bit masks (`drawBitmap()`, glyphs: a fill through `maskPixelsT()`, a foreground
and background fill through `maskPlain()`), and the 16-bit textured spans of
the 3D renderer (`rasterSpanT()`: an RGB565 / RGB565_SWAPPED / ARGB4444 texture
onto an RGB565 or RGB565_SWAPPED target, opaque or alpha-blended by the texel alpha, at perspective
levels 0 and 1; the texels of a chunk of 64 are gathered as stored, and a smoothly
shaded span takes its vertex color at the middle of each block of 8 pixels, which
is `SHAPOGFX3D_GOURAUD_STEP` 8 in effect). Spans shorter than 8 pixels, the other
formats and everything else keep the portable code. Measured on 320-pixel rows,
cycles per pixel of the portable code and the kernel (ESP32-S3 / ESP32-P4):
ARGB4444 sprite blend 57 / 15 and 56 / 15, one-color blend 24 / 6 and 23 / 7,
Colors with alpha 55 / 15 and 49 / 15, mask fill 10 / 5 and 14 / 5, opaque RGB565
texels 34 / 7 and 45 / 7, blended ARGB4444 texels 77 / 13 and 80 / 15. What a
frame gains depends on how much of it is such rows: the demo3d of that time (a
textured floor and standard materials) at 320x240 rendered 5 to 7% faster (the texel
fetch and the per-span setup, which stay scalar, are most of its time), demorig is unchanged (its sprites are copies, which the kernels do not
touch), and a frame of fills, text, ARGB4444 sprites or Colors with alpha gains in
proportion. The S3's PIE registers are coprocessor 3 and the P4's a coprocessor of
its own, saved and restored by ESP-IDF's FreeRTOS ports per task, so the kernels
may run in any task on both cores, but not in an interrupt handler.

The kernels keep their partial blocks and their constant tables in 16-byte buffers
on the stack of the calling task, and load and store them, the target row and the
source with the extension's instructions, so all three must be in memory the PIE
can reach. Checked on a CoreP4X (ESP32-P4 rev 3.2, ESP-IDF 5.5.4) with fills,
translucent shapes, 1-bit and antialiased glyphs with a background, an outline and
a shadow, and plain and transformed ARGB4444 sprites:

| Memory (ESP32-P4) | Stack of the drawing task | Target and source |
|---|---|---|
| Internal SRAM (L2MEM) | Works | Works |
| PSRAM | Works (same pixels) | Works (same pixels) |
| LP SRAM (`0x5010_xxxx`) | Store access fault (the first kernel that stored a block to its stack buffer) | Not tried |

ESP-IDF adds the LP SRAM to the heap as internal memory of the lowest priority when
`CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP` is on (the default), so a task created
with `xTaskCreate()` gets its stack there once the internal RAM is used up or broken
up. Give a task that draws a stack from `MALLOC_CAP_INTERNAL` allocated early
(`xTaskCreateStatic()`), or turn that option off; `SHAPOGFX_PIE` 0 avoids the
extension altogether. The ESP32-S3 has not been checked the same way (its RTC FAST
memory is added to the heap under the same option). The assembler must know the
extension: the kernels are built with ESP-IDF 6.1.1 (before: 5.5.4), and ESP-IDF 5.5.1 was reported
to reject the P4's instructions; with an older ESP-IDF set `SHAPOGFX_PIE` 0.

## Platform notes

The library is portable; these are the settings that suit the targets it was tuned
for (checked by cross-compiling and on the host, not on hardware).

- **RP2350** (Cortex-M33 with FPU): the default float build. `SHAPOGFX3D_RP2_INTERP`
  and `SHAPOGFX2D_RP2_INTERP` are on by default with the Pico SDK's `hardware_interp`;
  give sprites that are rotated or scaled with an `affine2f` a power-of-two stride
  (e.g. 16, 32 or 64 pixels wide) to let the 2D one take them. Put the rasterization side
  in RAM with `SHAPOGFX3D_HOT_ATTR='__attribute__((section(".time_critical.gfx3d")))'`
  and `SHAPOGFX3D_HOT_INSTANTIATE=1`, and render on both cores with
  `Config::renderContexts = 2`. In RISC-V (Hazard3) mode there is no FPU: use
  `SHAPOGFX3D_FIXED_POINT=1`.
- **RP2040** (Cortex-M0+, no FPU): `SHAPOGFX3D_FIXED_POINT=1`, the rasterization side
  in RAM as above, both cores. Textures read from XIP flash compete with the code for
  the 16 KB cache, so copy small, often used textures to RAM. Disable the 16-bit
  output format that is not used (about 20 KB of RAM code each), and consider
  `SHAPOGFX3D_DEPTH_BITS=16` and `SHAPOGFX3D_GOURAUD_STEP=4` where memory or cycles are
  short.
- **ESP32-S3** (Xtensa LX7 with FPU): the float build; its divide and square root are
  slow, but the renderer needs one division per vertex and two per textured span.
  Place the arena in internal SRAM, not PSRAM (the span lists are walked per pixel
  row); a frame buffer in PSRAM works for plain writes but makes blending slow. Draw
  into `RGB565` and let `esp_lcd` swap the bytes, and render on both cores with two
  render contexts (one task pinned to each core).
- **ESP32-P4** (RISC-V with FPU, two cores): as the S3; the arena in internal memory
  (L2MEM). The PPA and the 2D-DMA can take large 2D blits and fills off the CPU, which
  an application does next to the library; the 3D renderer cannot use them.
