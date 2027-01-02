StripQueue (streaming strips)
################################################################################

``shapoco/gfx2d/strip_queue.hpp`` sends a frame to a panel that has its own memory (SPI or parallel) as a stream of short strips.
Instead of two tall strip buffers that take turns, the application gives a ring of a few short ones (for example 8 strips of 8 rows),
which leaves most of the RAM of the tall buffers to the application. Each core takes the next rows of the frame together with a free buffer,
draws them and hands them back; the queue passes the strips to the transfer (DMA) in the order of their rows, whichever core finished first.

The queue is header-only and knows no platform: the transfer is reached through a ``StripPort`` of four functions.
It serves ``Graphics2D`` drawing directly, and ``Graphics3D`` through ``beginStream()`` (:doc:`../gfx3d/graphics3d`).

Usage
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/strip_queue.hpp"

   g2::StripQueue queue;
   // pixels: StripQueue::pixelBytes(format, W, ROWS, STRIPS) bytes of DMA-capable memory
   queue.init({g2::PixelFormat::RGB565_SWAPPED, W, ROWS, STRIPS, pixels, port});

   // every frame
   queue.beginFrame(0, 0, W, H);          // once, before the cores start drawing
   // on every core that draws, each with its own Graphics2D
   g2::Strip s;
   for (;;) {
     g2::StripStatus st = queue.acquire(s);
     if (st == g2::StripStatus::DONE) break;                   // every row has been taken
     if (st == g2::StripStatus::BUSY) { queue.waitFree(); continue; }  // all buffers are in use
     g.setTarget(s.target);
     g.setTransform(g2::affine2f::translation(-s.x, -s.y));
     drawFrame(g);                        // the frame's drawing calls; those outside the strip return early
     queue.commit(s);                     // sent once every strip above it has been
   }

.. csv-table::
   :header: "Function", "Description"

   "``bool init(const Config &)``", "``Config``: ``format``, ``width`` (of the widest frame), ``rows`` per strip, ``strips`` (2 to 32), ``pixels``, ``port``. False for a configuration that cannot work"
   "``static size_t pixelBytes(format, width, rows, strips)``", "Bytes of pixel memory the queue needs"
   "``bool beginFrame(x, y, w, h)``", "Start a frame of the rows ``y .. y + h - 1``, ``w`` pixels from ``x``. Strips of the frame before may still be on their way; they go first"
   "``StripStatus acquire(Strip &)``", "The next rows of the frame with a buffer: ``ACQUIRED``, ``BUSY`` (no buffer is free) or ``DONE``"
   "``void commit(const Strip &)``", "The strip is drawn"
   "``void sent()``", "Called by the platform when a strip has left; may be called from an interrupt handler"
   "``void waitFree()``", "After ``BUSY``: wait through ``StripPort::wait`` (returns at once without it)"
   "``bool idle()`` / ``void flush()``", "Nothing acquired and unsent / wait for that, before using the panel in another way"

``Strip`` holds ``target`` (a ``Surface`` of the strip's rows and the frame's width), ``x`` and ``y`` (its place on the screen),
``slot`` (its buffer's index in the ring), ``first`` and ``last`` (of its frame) and ``bytes()``.

The port
================================================================================

.. code-block:: cpp

   struct StripPort {
     void (*lock)(void *user);     // critical section among the drawing cores and the caller of sent()
     void (*unlock)(void *user);
     void (*send)(void *user, const Strip &strip);  // start or queue the transfer; return at once
     void (*wait)(void *user);     // block until sent() may have been called (optional)
     void *user;
     int maxInFlight;              // strips given to send() and not yet reported by sent()
   };

``send`` is called in the order of the rows, outside the critical section, and never for two strips at a time.
For a strip with ``first`` set, the port sets the panel's window and starts the memory write before the pixels. The strips of a frame must
reach the panel as one stream of pixels, so keep the panel selected (CS low) between them or continue the write as the panel requires.

``maxInFlight`` matches the queue to the two kinds of transfer APIs:

- **A driver with its own queue** (ESP-IDF ``spi_master`` / ``esp_lcd``): set it to the number of strips. ``send`` is then called only from ``commit()``,
  never from an interrupt; it calls ``spi_device_queue_trans()``, and the driver's ``post_cb`` calls ``sent()``.
  ``starter/cyd/components/board/panel_spi.cpp`` of `sgfx-examples <https://github.com/shapoco/sgfx-examples>`__ is such a port.
- **One buffer at a time with a completion interrupt** (a DMA channel of the Pico SDK, ``HAL_SPI_Transmit_DMA`` of the STM32 HAL, nrfx): leave it at 1.
  The interrupt handler calls ``sent()``, which calls ``send`` for the next drawn strip from the handler, so ``send`` must be safe there and ``lock`` must disable interrupts.
  ``starter/rp2350-touch-lcd-2/board/panel_st7789.cpp`` of sgfx-examples is such a port (a hardware spinlock with interrupts off; waiting cores sleep with ``__wfe()`` until the interrupt's ``__sev()``).

With one thread and a blocking transfer, ``lock`` / ``unlock`` may be null and ``send`` may call ``sent()`` before it returns.

Choosing the size
================================================================================

What the ring holds (``strips × rows``) is how many rows may be drawn ahead of the transfer where the picture is quick to draw,
and how much of a frame is sent while the next one is built. With less, the cores wait for the panel more often.
A core that draws holds one strip, so use at least "cores + 2" strips.

Measured with demo3d on the Cheap Yellow Display (ESP32, 320x240, SPI 40 MHz), against two 80-row strips (102 KB):

.. csv-table::
   :header: "Strips × rows", "RAM", "Frame rate"

   "8 × 8", "41 KB", "-1 to +3%"
   "16 × 4", "41 KB", "-1 to +3%"
   "4 × 8", "20 KB", "-8 to +2%"
   "4 × 4", "10 KB", "-2 to -13%"
   "4 to 32 × 2", "5 to 41 KB", "-4 to -19%"

And on the RP2350 (demo3d, SPI 62.5 MHz, one DMA channel with a completion interrupt), against two 80-row strips (100 KB):

.. csv-table::
   :header: "Strips × rows", "RAM", "Frame rate"

   "8 × 8", "40 KB", "-0.3 to +6%"
   "16 × 4", "40 KB", "-1 to +5%"
   "4 × 8", "20 KB", "-9 to +3%"
   "8 × 4", "20 KB", "-10 to 0%"
   "4 × 4", "10 KB", "-3 to -14%"

Every strip is a transfer of its own (about 18 µs on the ESP32) and, in 3D, a ``render()`` call of its own, so strips of 1 or 2 rows cost more than they save.
