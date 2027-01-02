Getting started
################################################################################

Requirements
================================================================================

- **A C++17 compiler** (tested with GCC, Clang and Emscripten).
  Compile not only the library sources but also your code that includes the headers as C++17.
- CMake 3.13 or later, if you build with CMake. CMake is not required.
- Python 3 and the packages in ``requirements.txt`` for the tools (``bin/``) and for generating the documentation.

Installation
================================================================================

The standard setup is to clone the repository once and point the environment variable ``SHAPOGFX_PATH`` at it.
Build files don't hard-code the path; they reference this variable as ``$ENV{SHAPOGFX_PATH}`` in CMake and ESP-IDF, and as
``${sysenv.SHAPOGFX_PATH}`` in PlatformIO.

1. Create ``${HOME}/sgfx/`` and move into it.

   .. code-block:: sh

      mkdir -p ${HOME}/sgfx
      cd ${HOME}/sgfx

2. Clone the repository.

   .. code-block:: sh

      git clone https://github.com/shapoco/shapo-gfx.git

3. Set the environment variable ``SHAPOGFX_PATH`` to ``${HOME}/sgfx/shapo-gfx``.
   To make it effective in new shells too, add the same line to ``~/.bashrc`` (the configuration file of your shell).

   .. code-block:: sh

      export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx
      echo 'export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx' >> ~/.bashrc

Using with CMake
================================================================================

Add the library to your project with ``add_subdirectory`` and link to the target ``shapoco::gfx``.
The same applies to Pico SDK projects.

.. code-block:: cmake

   add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)
   target_link_libraries(your_target PRIVATE shapoco::gfx)

To build the library on its own and run the tests:

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure

.. csv-table:: CMake options
   :header: "Option", "Default", "Description"

   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "Empty (library default 1)", "Perspective correction level 0 / 1 / 2 (see :doc:`../gfx3d/concepts`)"
   "``SHAPOGFX_BUILD_TESTS``", "ON when top-level", "Build the tests"

Using with ESP-IDF
================================================================================

The repository is an ESP-IDF component as it is. The component name is the directory name, ``shapo-gfx``.
Add it to the component directories in your project's ``CMakeLists.txt``.

.. code-block:: cmake

   cmake_minimum_required(VERSION 3.16)
   set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})
   include($ENV{IDF_PATH}/tools/cmake/project.cmake)
   project(your_project)

To use it without a local clone, add it to the dependencies in ``main/idf_component.yml`` instead.
It is downloaded to ``managed_components/shapo-gfx/`` on the first build.

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       git: https://github.com/shapoco/shapo-gfx.git
       version: v1.6.0    # tag, branch or commit

In either case, list it in ``REQUIRES`` of the components that use ShapoGFX.

.. code-block:: cmake

   idf_component_register(SRCS "app_main.cpp" REQUIRES shapo-gfx)

Compile-time options are set under "ShapoGFX" in ``idf.py menuconfig``. Symbol names are the macro names prefixed with
``CONFIG_``; in ``sdkconfig.defaults`` write them as follows. The pixel formats, ``SHAPOGFX_COORD_BITS``, ``SHAPOGFX3D_FIXED_POINT`` and ``SHAPOGFX3D_ENV_MAP_DISC`` are
passed with the same values to components that ``REQUIRES`` it, so they cannot disagree between translation units.

.. code-block:: kconfig

   CONFIG_SHAPOGFX_FORMAT_GRAY1=n
   CONFIG_SHAPOGFX_FORMAT_RGB444=n

``SHAPOGFX3D_DEPTH_BITS`` is chosen from ``CONFIG_SHAPOGFX3D_DEPTH_BITS_32`` / ``_16``, ``SHAPOGFX2D_FPU_SQRT`` from
``CONFIG_SHAPOGFX2D_FPU_SQRT_AUTO`` / ``_ON`` / ``_OFF``, and ``SHAPOGFX2D_FIXED_POINT`` from
``CONFIG_SHAPOGFX2D_FIXED_POINT_AUTO`` / ``_ON`` / ``_OFF``.

You can also reference a cloned repository from ``idf_component.yml``.

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       path: ${SHAPOGFX_PATH}

.. note::

   When referenced through ``EXTRA_COMPONENT_DIRS`` or ``path:`` in ``idf_component.yml``, the component name is the name
   of the cloned directory. The key in ``idf_component.yml`` and ``REQUIRES`` must use that name (``shapo-gfx`` in the
   standard layout). A different key results in a ``Failed to resolve component`` error.

ESP-IDF version and the memory of drawing tasks (ESP32-S3 / ESP32-P4)
--------------------------------------------------------------------------------

``SHAPOGFX_PIE`` (on by default on these chips) puts the chip's SIMD instructions in inline assembly, which the
assembler of the ESP-IDF in use must know.

ESP-IDF version
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The library is built and run with ESP-IDF 6.1.1, and also builds with 5.5.7. ESP-IDF 5.5.1 was reported to reject the
ESP32-P4's instructions; with an older ESP-IDF set ``CONFIG_SHAPOGFX_PIE=n``.

ESP32-P4 chip revision
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

ESP-IDF releases differ in the chip revision they build for by default
(``CONFIG_ESP32P4_REV_MIN_*``). An image for revisions below v3 does not start on a v3 chip (the CoreP4X has
v3.2): the screen stays dark and the USB serial port does not come up. Check which revision the board has
(``esptool chip-id`` prints it) and set the minimum in ``sdkconfig.defaults``.

Stack of a task that draws
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The PIE kernels keep 16-byte buffers on the calling task's stack. On the ESP32-P4
a stack in internal SRAM or in PSRAM works, a stack in the LP SRAM (``0x5010xxxx``) faults. ESP-IDF hands out the
LP SRAM as internal heap once the rest is used up (``CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP``, on by default),
so a drawing task created late with ``xTaskCreate()`` can end up there. Create drawing tasks early, give them a
stack allocated with ``MALLOC_CAP_INTERNAL`` (``xTaskCreateStatic()``), or turn that option off
("PIE SIMD kernels" in `the architecture chapter of the specification
<https://github.com/shapoco/shapo-gfx/blob/main/spec/02_architecture_layer.md#pie-simd-kernels-shapogfx_pie>`__).

Using with PlatformIO
================================================================================

There is a ``library.json`` at the repository root, so it can be used as a PlatformIO library as it is.

.. code-block:: ini

   [env:my_board]
   platform = espressif32
   board = seeed_xiao_esp32s3
   framework = arduino
   lib_deps = symlink://${sysenv.SHAPOGFX_PATH}
   ; The headers require C++17. Many cores default to gnu++11, so override it
   build_unflags = -std=gnu++11
   build_flags = -std=gnu++17

``lib_deps`` also accepts a GitHub URL (``https://github.com/shapoco/shapo-gfx.git``; for a branch or tag, ``...git#v0.1.0``)
or a relative path (``symlink://../shapo-gfx``).

``build_unflags`` / ``build_flags`` are for **your code**.
The library's own sources build without them because ``library.json`` specifies ``-std=gnu++17``, but
code that includes the headers must be compiled as C++17
(below C++17, ``config.hpp`` emits an easy-to-understand error message).
Since the default standard differs between cores, you may list several in ``build_unflags``, such as
``-std=gnu++11 -std=gnu++14`` (flags that are not present are ignored).

Compile-time options such as disabling pixel formats also go in ``build_flags``.

.. code-block:: ini

   build_flags =
       -std=gnu++17
       -D SHAPOGFX_FORMAT_GRAY1=0
       -D SHAPOGFX_FORMAT_RGB444=0

Using with the Arduino IDE (experimental)
================================================================================

This repository cannot be installed as an Arduino library as it is. `sgfx-arduino <https://github.com/shapoco/sgfx-arduino>`__ is
ShapoGFX repackaged for the Arduino IDE and arduino-cli, for the ESP32 family (arduino-esp32) and the RP2040 / RP2350 (arduino-pico).
It is still experimental and not registered in the Library Manager: download the repository as a ZIP file and install it with
**Sketch > Include Library > Add .ZIP Library...**.

.. code-block:: cpp

   #include <ShapoGFX.h>                // first: Arduino finds the library by it
   #include <shapoco/gfx2d/fonts.hpp>   // the other headers can follow

It differs from this repository in the defaults of the `Compile-time options`_: the features that are opt-in here are on there, and so is
``SHAPOGFX3D_FIXED_POINT`` on the RP2040. Its
`README <https://github.com/shapoco/sgfx-arduino#readme>`__ tells how to change them, and has an example sketch.

With PlatformIO, use this repository also for ``framework = arduino`` (see above).

Using without CMake or PlatformIO
================================================================================

Add ``include/`` to the include path and compile ``src/gfx2d/*.cpp``, ``src/gfx2d/font/*.cpp`` (bundled LVGL fonts) and ``src/gfx3d/*.cpp`` as C++17.
All compile-time options are plain macros.

Compile-time options
================================================================================

.. csv-table::
   :header: "Macro", "Default", "Effect"

   "``SHAPOGFX_FORMAT_GRAY1`` / ``SHAPOGFX_FORMAT_RGB444`` / ``SHAPOGFX_FORMAT_ARGB4444`` / ``SHAPOGFX_FORMAT_RGB565_SWAPPED``", "1", "0 removes the code for that pixel format from both 2D and 3D. Surfaces / Textures in a disabled format are ignored"
   "``SHAPOGFX_FORMAT_RGB565``", "0", "1 enables RGB565 in native byte order"
   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "1", "Perspective correction level for texture coordinates (affects only the compilation of ``gfx3d.cpp``)"
   "``SHAPOGFX3D_PERSPECTIVE_STEP``", "16", "Interval at which level 2 computes texture coordinates exactly (pixels, power of two; ``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_GOURAUD_STEP``", "1 (4 on RP2040 / RP2350)", "Interval at which textured, Gouraud-interpolated spans update the vertex color multiplied into texels (pixels, power of two up to 16). 4 makes textured pixel processing slightly lighter, and the color becomes constant per 4 pixels (``gfx3d.cpp`` only)"
   "``SHAPOGFX_COORD_BITS``", "11", "Number of bits for screen coordinates and Surface width and height (1 to 15). Surfaces larger than ``2^bits - 1`` pixels are rejected as 2D destinations, and 3D ``init()`` fails. Must be the same in all translation units"
   "``SHAPOGFX3D_RP2_INTERP``", "1 on RP2, 0 otherwise", "On RP2040 / RP2350 (Pico SDK), uses the SIO interpolators (``interp0`` / ``interp1``) for 16-bit texel lookups and for stepping Gouraud-interpolated colors. Enabled by default when RP2 is detected (``PICO_RP2040`` / ``PICO_RP2350``) and ``hardware/interp.h`` is visible. Requires linking ``hardware_interp``. 0 disables it (``gfx3d.cpp`` only)"
   "``SHAPOGFX2D_RP2_INTERP``", "1 on RP2, 0 otherwise", "On RP2040 / RP2350 (Pico SDK), uses the SIO interpolator (``interp0``) for pixel lookups in rotated or sheared ``drawImage()`` of 16-bit images whose stride is a power of two. Detection is the same as ``SHAPOGFX3D_RP2_INTERP``. Requires linking ``hardware_interp``. 0 disables it (``src/gfx2d`` only)"
   "``SHAPOGFX2D_FPU_SQRT``", "1 if there is an FPU, 0 otherwise", "The integer square root that gives the width of each row of an axis-aligned ellipse starts from the FPU's ``sqrtf()`` and is corrected to the exact floor (the result is the same as the pure integer square root, which cores without an FPU use). Determined by the compiler's FPU detection (``__ARM_FP``, ``__riscv_flen``, ESP32-S3 / P4, x86, AArch64, WebAssembly); can be overridden with 0 or 1 (``src/gfx2d`` only)"
   "``SHAPOGFX2D_FIXED_POINT``", "0 if there is an FPU, 1 otherwise", "1 performs the per-image setup of transformed ``drawImage()`` / ``drawSilhouette()`` (inverse matrix, bounding box, polygon boundary) and the matrix computations of ``rig::Instance`` in fixed-point instead of float. For cores without an FPU, where float becomes library calls (about 0.7x the instruction count for a rig-heavy frame on Cortex-M3). On cores with an FPU, float is shorter. Detection is the same as ``SHAPOGFX2D_FPU_SQRT``; can be overridden with 0 / 1. Pixels on texel boundaries may take the neighboring color (``src/gfx2d`` only)"
   "``SHAPOGFX2D_TRANSFORM``", "1", "0 removes the 2D transform matrix. ``setTransform()`` and the like do nothing, and the matrix is always identity (``src/gfx2d`` only)"
   "``SHAPOGFX2D_BLEND``", "1", "0 removes 2D blend modes (other than ``ALPHA``) and opacity. ``setBlend()`` does nothing (``src/gfx2d`` only)"
   "``SHAPOGFX2D_COLOR_KEY``", "1", "0 removes the color key of ``drawImage()``. ``setColorKey()`` does nothing (``src/gfx2d`` only)"
   "``SHAPOGFX2D_STACK_DEPTH``", "16", "Depth of the 2D state stack (``src/gfx2d`` only)"
   "``SHAPOGFX2D_RIG``", "1", "0 removes skeletal animation (``rig.hpp``). ``rig::Instance::init()`` returns false and everything else does nothing (``src/gfx2d`` only)"
   "``SHAPOGFX2D_ANTIALIAS``", "1", "0 removes antialiasing of vector drawing (``fillPath()`` etc.) and area fills. They are drawn the same way as polygons regardless of ``setAntialias()`` (``src/gfx2d`` only)"
   "``SHAPOGFX_ARCH_SPLIT_MUL64``", "1 on Cortex-M0/M0+ and ESP8266, 0 otherwise", "1 builds 32x32→64-bit products from four 16x16-bit products instead of a library call (for cores whose multiplier yields only the low 32 bits; used in the fixed-point vertex stage, setup and perspective-correction division). The results are the same"
   "``SHAPOGFX_PIE``", "1 on ESP32-S3 / ESP32-P4, 0 otherwise", "1 performs row processing for RGB565 / RGB565_SWAPPED targets with the chip's 128-bit SIMD (PIE, ``src/common/pie.hpp``): solid fill, blend and add, writes of Colors with alpha (gradients, antialiased edges, LVGL fonts), ARGB4444 sprites (unscaled, scaled and transformed), 1-bit masks (text, ``drawBitmap()``), and 3D 16-bit texture spans (opaque or blended by texel alpha; smooth-shaded color every 8 pixels, equivalent to ``SHAPOGFX3D_GOURAUD_STEP`` 8). The results are the same, at 1/3 to 1/7 the cycles per pixel. Cannot be used for drawing from interrupt handlers, and the drawing task's stack must not be in the ESP32-P4's LP SRAM (see ESP-IDF version and the memory of drawing tasks, above). ``CONFIG_SHAPOGFX_PIE`` in Kconfig"
   "``SHAPOGFX_ARCH_WORD_LOADS``", "1 on ESP8266, 0 otherwise", "1 reads source-image pixels of scaled and transformed ``drawImage()`` / ``drawSilhouette()`` (GRAY1 and 16-bit formats) and the bits of ``drawBitmap()`` and text through the aligned 32-bit word containing them (for cores where 8 / 16-bit loads from constant data are slow; the ESP8266 emulates those for data in flash in an exception handler). Assumes little-endian. The results are the same"
   "``SHAPOGFX3D_DEPTH_BITS``", "32", "Depth precision of records (32 or 16). 16 makes records with depth 4 bytes smaller (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_COMPACT_RECORDS``", "0", "Smaller primitive records (0, 1 or 2). 1 stores depth and texture-coordinate gradients in 16 bits, 2 also the edge slopes of the header; the triangle buffer of the demo scenes shrinks by 7-13% at level 1 and 17-19% at level 2, for a 1-4% lower frame rate (``gfx3d.cpp`` only, :doc:`../gfx3d/concepts`)"
   "``SHAPOGFX3D_TEXTURE``", "1", "0 removes texture/environment mapping (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_GOURAUD``", "1", "0 gives flat shading (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_BLEND``", "1", "0 removes translucency and draws everything opaque (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_LINES`` / ``SHAPOGFX3D_POINTS``", "1", "0 removes the line / point primitives (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_FIXED_POINT``", "0", "1 does the vertex stage and the primitive setup in fixed point, for cores without an FPU. The API stays float except for the numbers of a vertex shader (``scalar``), which become 16.16 fixed point: **an application with vertex shaders must be compiled with the same value** (CMake and ESP-IDF pass it on; a mismatch does not link; :doc:`../gfx3d/shader`)"
   "``SHAPOGFX3D_ENV_MAP_DISC``", "0", "**Deprecated, to be removed.** 1 uses environment maps in the projection of version 1.31 and older (:ref:`env-map-migration`). The application must be compiled with the same value (CMake and ESP-IDF pass it on)"
   "``SHAPOGFX3D_SHADER``", "0", "1 enables custom shaders (:doc:`../gfx3d/shader`). With 0, ``Material::shader`` is ignored (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_FOG``", "0", "1 enables fog (:doc:`../gfx3d/depth`). With 0, ``enableFog()`` / ``enableFogExp()`` do nothing (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_DEPTH_OUTPUT``", "0", "1 lets ``render()`` and streaming write the depth of each pixel (:doc:`../gfx3d/depth`). With 0, ``DepthOutput`` and ``StreamConfig::depth`` are ignored (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_DEPTH_MAP``", "0", "1 enables depth maps drawn while the scene is built, for shadow maps (:doc:`../gfx3d/depth`). With 0, ``beginDepthMap()`` does nothing (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_INTERSECT``", "0", "1 cuts surfaces that pass through each other where they meet, at some cost in speed (""Intersecting Polygons"" in :doc:`../gfx3d/concepts`). With 0, the line where they meet is jagged (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_SKIN``", "0", "1 enables skinning: vertex buffers with ``VertexBuffer::weights`` are moved by the joint matrices of ``setSkin()`` (:doc:`../gfx3d/rig`). With 0, both are ignored and skinned meshes are drawn in their bind pose (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_SKIN_JOINTS``", "64", "Joint matrices of ``setSkin()`` that are used (1 to 256). The fixed-point build keeps their conversion in the arena, 48 bytes each (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_RIG``", "1", "0 removes keyframe animation of 3D scenes (``gfx3d/rig.hpp``). ``rig::Instance::init()`` returns false and everything else does nothing (``rig.cpp`` only)"
   "``SHAPOGFX3D_STACK_DEPTH``", "16", "Depth of the matrix stack (``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_VCACHE_SIZE``", "64", "Number of vertex cache entries (power of two; ``gfx3d.cpp`` only)"
   "``SHAPOGFX3D_LAYER_MAX``", "8", "Number of layers a scene can have (1 to 128; ``gfx3d.cpp`` only)"

Macros that affect only ``gfx3d.cpp`` / ``src/gfx2d`` don't change public types, so nothing breaks if they differ between translation units.
When a 2D feature is disabled, its functions remain (they just do nothing), so the same application code compiles unchanged.
Disabling features reduces their code and working memory, letting the same arena hold more shapes
(see "Optional Features" in :doc:`../gfx3d/concepts`).

Each 3D renderer output format adds about 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) of pixel loops.
For this reason ``RGB565`` (native order) is disabled by default. If you use it with ``SHAPOGFX_FORMAT_RGB565=1`` and don't use ``RGB565_SWAPPED``, set ``SHAPOGFX_FORMAT_RGB565_SWAPPED=0``.

The format macros and ``SHAPOGFX_COORD_BITS`` must have the same value in every translation unit that includes the headers
(``SHAPOGFX_COORD_BITS`` given as a CMake option is propagated to the library's users as well).

Version
================================================================================

The library version is defined in ``include/shapoco/gfx2d/version.hpp`` and is visible through ``config.hpp``
from both ``gfx2d.hpp`` and ``gfx3d.hpp``. 2D and 3D are released together under a single number.

.. csv-table::
   :header: "Name", "Contents"

   "``SHAPOGFX_VERSION_MAJOR`` / ``_MINOR`` / ``_PATCH``", "Version components"
   "``SHAPOGFX_VERSION_STRING``", "String literal in ``major.minor.patch`` form (e.g. ``""1.0.0""``)"
   "``SHAPOGFX_VERSION``", "A single integer ``0x00MMmmpp`` for comparison in ``#if``. ``SHAPOGFX_MAKE_VERSION(major, minor, patch)`` builds a value in the same form"
   "``shapoco::gfx::VERSION_MAJOR`` / ``VERSION_MINOR`` / ``VERSION_PATCH`` / ``VERSION`` / ``VERSION_STRING``", "``constexpr`` constants with the same values as above"

.. code-block:: cpp

   #if SHAPOGFX_VERSION < SHAPOGFX_MAKE_VERSION(1, 0, 0)
   #error "ShapoGFX 1.0.0 or later is required"
   #endif
   printf("ShapoGFX %s\n", shapoco::gfx::VERSION_STRING);

The ``version`` in ``library.json`` has the same number, and each release is tagged ``v<version>`` in git.

Platform-specific settings
================================================================================

The library is architecture-independent, but the following settings suit each target
(based on cross-compilation and verification on the host; not confirmed on real hardware).

.. csv-table::
   :header: "Target", "Recommendation"

   "RP2350 (Cortex-M33 + FPU)", "Default float build. ``SHAPOGFX3D_RP2_INTERP`` and ``SHAPOGFX2D_RP2_INTERP`` are enabled by default when ``hardware_interp`` is available (the latter takes effect for rotating/scaling sprites whose stride is a power of two, e.g. 16 / 32 / 64 wide). Put the rasterization side in RAM with ``SHAPOGFX3D_HOT_ATTR`` and ``SHAPOGFX3D_HOT_INSTANTIATE=1``, and draw on 2 cores with ``Config::renderContexts = 2``. In RISC-V (Hazard3) mode there is no FPU, so use ``SHAPOGFX3D_FIXED_POINT=1``"
   "RP2040 (Cortex-M0+, no FPU)", "``SHAPOGFX3D_FIXED_POINT=1``, rasterization side in RAM, 2-core drawing. Textures in XIP flash compete with code for the 16 KB cache, so copy small, frequently used textures to RAM. Disable unused 16-bit output formats (saves about 20 KB of code in RAM). If memory or speed is short, ``SHAPOGFX3D_DEPTH_BITS=16`` and ``SHAPOGFX3D_GOURAUD_STEP=4``"
   "ESP32-S3 (Xtensa LX7 + FPU)", "Float build. Put the arena in internal SRAM, not PSRAM. Draw to ``RGB565`` and byte-swap on the ``esp_lcd`` side, and draw on 2 cores with 2 rendering contexts (from tasks pinned to each core). ``SHAPOGFX_PIE`` (enabled by default) vectorizes row processing for RGB565-family targets with SIMD"
   "ESP32-P4 (RISC-V + FPU, 2 cores)", "Same as S3 (including ``SHAPOGFX_PIE``). Put the arena in internal memory (L2MEM). Large 2D transfers and fills can be offloaded to PPA / 2D-DMA by the application (not usable by the 3D renderer)"

Minimal sample: 2D
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/gfx2d.hpp"
   #include "shapoco/gfx2d/fonts.hpp"

   namespace g2 = shapoco::gfx2d;

   static uint16_t fb[320 * 240];  // RGB565_SWAPPED frame buffer
   static const g2::Surface screen = {g2::PixelFormat::RGB565_SWAPPED, 320, 240, 320 * 2, fb};

   void draw() {
     g2::Graphics2D g(screen);
     g.clear(g2::makeColor(20, 24, 40));
     g.fillRoundRect(20, 20, 200, 100, 12, g2::makeColor(255, 255, 255, 40));  // translucent
     g.drawCircle(260, 120, 40, g2::Colors::CYAN);
     g.setFont(&g2::ShapoSansP_s12c09a01w02);
     g.setTextColor(g2::Colors::WHITE);
     g.drawString(32, 32, "Hello, ShapoGFX");
     // ... transfer fb to the display ...
   }

Minimal sample: 3D
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx3d/gfx3d.hpp"

   namespace g2 = shapoco::gfx2d;
   namespace g3 = shapoco::gfx3d;

   static uint8_t arena[64 * 1024];   // working memory of the 3D renderer
   static uint16_t band[320 * 40];    // transfer buffer for 40 lines (RGB565_SWAPPED)
   static const g2::Surface bandSurface = {g2::PixelFormat::RGB565_SWAPPED, 320, 40, 320 * 2, band};
   static g3::Graphics3D g3d;

   static const g3::Material matRed = {
       {0.9f, 0.15f, 0.1f, 1.0f}, {0.9f, 0.15f, 0.1f, 1.0f}, nullptr, g3::BlendMode::NONE,  0, 0, 0, 0,
   };

   void setup() {
     g3d.init(320, 240, arena, sizeof(arena));
     g3d.setPerspectiveProjection(60.0f * 3.14159f / 180.0f, 320.0f / 240.0f, 0.3f, 100.0f);
     g3d.setClearColor({0.05f, 0.05f, 0.1f, 1.0f});
   }

   void drawFrame(float t) {
     g3d.beginScene();
     g3d.lookAt({0, 2, 5}, {0, 0, 0});          // camera
     g3d.enableParallelLight({-0.5f, -1, -0.6f}, {1, 1, 1, 1});
     g3d.enableEnvironmentLight({0.2f, 0.2f, 0.3f, 1});
     g3d.pushState();
     g3d.rotate(t, 0.3f, 1, 0);
     g3d.setMaterial(matRed);
     g3d.putCube({0, 0, 0}, {1.5f, 1.5f, 1.5f});
     g3d.popState();
     g3d.putTorus({0, -1.5f, 0}, 1.5f, 0.3f);
     g3d.endScene();

     g3d.beginRender();
     for (int y = 0; y < 240; y += 40) {
       g3d.render(0, y, 320, 40, bandSurface);  // screen region -> (0, 0) of band
       // ... transfer band to (0, y) on the display ...
     }
     g3d.endRender();
   }

Building the 3D scene (``beginScene()`` to ``endScene()``) does everything up to vertex processing, and ``render()`` rasterizes region by region.
This is what allows transfer in bands without a frame buffer. See :doc:`../gfx3d/concepts` for details.

Dependencies for the tools and documentation
================================================================================

.. code-block:: sh

   python3 -m pip install -r requirements.txt

This installs ``bin/requirements.txt`` (Pillow, numpy, pygltflib) and the Sphinx-related packages.
The tools in ``bin/`` carry inline dependency declarations (PEP 723), so they can also be run with ``uv run bin/img2cpp ...``.
