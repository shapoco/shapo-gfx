# Memory management

## Arena layout

`init()` aligns the arena to 8 bytes and carves it as follows:

1. **Fixed part**: the render contexts (`Config::renderContexts`, each with line
   buckets of 2 x screen height x `uint16_t` and a pointer per 16 screen columns
   plus one for the span search hints), layer table (`SHAPOGFX3D_LAYER_MAX`
   entries of 8 bytes), matrix stack (16 entries), vertex cache (64 entries), and in
   a fixed-point build with `SHAPOGFX3D_SKIN` the converted joint matrices
   (`SHAPOGFX3D_SKIN_JOINTS` x 48 bytes, 3 KB at the default).
2. **Span pools**: one per render context, `Config::spanCapacity` spans of 16 bytes
   each, or when it is 0 a quarter of the remaining space shared among the
   contexts, clamped to 32..512 spans per context (so 512 spans, 8 KB, per context
   unless the arena is small); any value is reduced to what the arena holds. Spans beyond the capacity are dropped, which leaves
   holes in the picture, so a tuned value is one that keeps `Stats::spanPeak` below
   it with margin for the worst frame; whatever it saves goes to the triangle
   buffer.
3. **Triangle buffer**: everything that remains.

## Triangle buffer

The triangle buffer holds records of different sizes (see [Record sizes](01_configuration.md#record-sizes)), so it
is a byte budget rather than a triangle count: the records are packed downwards
from the end of the region while the entries (a 2-byte record offset, plus a
2-byte scanline link per render context and a 4-byte row range: 8 bytes with one
context) grow upwards from its start, and the buffer is full when the two meet.
The entries are contiguous; `beginRender()` places the links of every context and
the row ranges in the space between them and the records, which the entry size
reserves.
`Stats::triBytes` and `Stats::triBytesTotal` report both ends of it. Records are
addressed by a 16-bit offset in units of 4, 8 or 16 bytes, the unit chosen by
`init()` as the smallest that reaches the whole region: a region of 256 KB or
less keeps the 4-byte unit (no record needs padding, every record size being a
multiple of 4), up to 512 KB records are padded to 8 bytes (the 44-, 60-, 100- and
116-byte records cost 4 bytes more, and with `SHAPOGFX3D_COMPACT_RECORDS` every
record does) and up to 1 MB to 16 bytes; a larger arena leaves
the excess unused. `primitiveBytes(depth, smooth, textured)` returns what one
primitive takes (its record and its entry) in the build and configuration at hand,
for applications that size their arena from a scene budget.

The free part between the entries and the records serves as working memory of
[`putMetaballs()`](09_scene_construction.md#metaballs) for the duration of the call. The
borrowed piece starts above where the entries of the triangles still to come can reach,
and records are not placed below its end meanwhile. Nothing is reserved for it in the arena.

`SHAPOGFX3D_STACK_DEPTH` and `SHAPOGFX3D_VCACHE_SIZE` size the fixed part (about
1.1 KB and 3.5 KB at their defaults, the latter 2.8 KB with `SHAPOGFX3D_FIXED_POINT`).
A smaller vertex cache costs re-transformed
vertices, not correctness.

`init()` leaves the renderer uninitialized if the screen size is 0 or less or above
`SHAPOGFX_COORD_MAX`, the arena is null or too small for the fixed part, no span fits,
or the triangle buffer cannot hold one entry and the largest record. Overflowing buffers drop the excess for the current frame.

## Render contexts (multi-core rendering)

Everything `render()` changes -- the span pool and span lists, the per-scanline
triangle lists and the links of the active list -- belongs to a render context;
the scene (records, entries, sort order) is only read between `beginRender()` and
`endRender()`. With `Config::renderContexts = n` a renderer holds n contexts, and
`render(ctx, ...)` calls with different contexts may run at the same time: on a
dual-core RP2040/RP2350 core 0 renders the upper half with context 0 while core 1
renders the lower half with context 1, which roughly halves the time of the span
stage and the pixel loops together. `beginScene()` ... `beginRender()` run on one
core, and `endRender()` after both halves are done. Each extra context costs a span
pool, 4 bytes per screen row, a pointer per 16 screen columns and 2 bytes per primitive. `render()` without a context
uses context 0. The SIO interpolators are per core, so the RP2 paths work on both
cores. The tests render two halves on two threads (checked with ThreadSanitizer)
and compare with a single call byte for byte.

## Scenes larger than the arena

The triangle buffer has to hold the primitives of one build only. With
`setBuildRows()` ([Building in bands](09_scene_construction.md#building-in-bands)) a
frame is built and rendered band by band, which divides the need by about the number of
bands (primitives across a border are in both). Two renderers with half the arena
each can take the bands in turns on two cores; nothing is shared between them but
the constant data.

## Stack

`render()` needs about 170 bytes of stack plus a rasterizer's frame (48 to 96 bytes
on ARM); `beginRender()` about 560 bytes (the 256 counters of its radix sort). The
deepest path of scene building goes through `putPrimitive()`: on ARM with
`SHAPOGFX3D_TEXTURE=0` about 390 bytes in the float build, into the vertex stage (the
triangle setup writes its records in place and takes 330; 730 when a triangle has to be
clipped to the guard band, which is a separate function, so its buffers are on the stack
only then) and 920 bytes in the fixed-point build, into the triangle setup; lines take about 660 / 860. Measure the target's own compiler
with `-fstack-usage`; Xtensa frames are larger than ARM's.

## Memory of the depth features

Fog, the depth output and depth maps take nothing from the arena: their memory is the
application's.

- Fog: a table of 65 factors inside the `Graphics3D` object.
- Depth output: the `DepthOutput` buffer, 2 bytes per pixel of the rows it covers; for
  streaming, one buffer per render context of `(strip rows + 2 x depthMargin)` rows of
  the region's width (`StreamConfig::depth`).
- Depth map: `width x height x 2` bytes, plus `tileBytes()` (4 bytes per 8 x 8
  texels) for its tiles. It is read at random by the span shaders, so it belongs in
  the fastest memory that holds it.
- `depthOfField()`: its `work` (`workBytes(w, h)`: for `size` 2 four
  half-resolution rows, 8 bytes per pixel of width; else the half-resolution image of
  the region and its margins, 2 bytes per 4 pixels, and a row of sums), the application's;
  the margins' rows are the application's too. `DepthOfField` holds its table of
  weights (1 KB).
