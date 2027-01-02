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

``SHAPOGFX_PIE`` (on by default on these chips) uses the chip's SIMD instructions, which the ESP-IDF in use must support.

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

With ``SHAPOGFX_PIE``, on the ESP32-P4 the stack of a drawing task matters: a stack in internal SRAM or in PSRAM works, a stack in the LP SRAM (``0x5010xxxx``) faults. ESP-IDF hands out the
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

All options are macros given to the compiler. Most of them affect only the library's own sources, so the application does not have to be compiled with
the same values. The exceptions are marked with "same value everywhere": they must be the same in every translation unit that includes the headers.
The CMake options and ESP-IDF pass these on to the code that uses the library.

Disabling features reduces the code and the working memory. Their functions remain and do nothing, so the same application code compiles unchanged
(see "Optional Features" in :doc:`../gfx3d/concepts`).

Options for 2D and 3D
--------------------------------------------------------------------------------

``SHAPOGFX_FORMAT_GRAY1`` / ``SHAPOGFX_FORMAT_RGB444`` / ``SHAPOGFX_FORMAT_ARGB4444`` / ``SHAPOGFX_FORMAT_RGB565_SWAPPED`` (default: 1)
   0 removes the code for that pixel format. Surfaces and textures in a disabled format are ignored. Same value everywhere.

``SHAPOGFX_FORMAT_RGB565`` (default: 0)
   1 enables RGB565 in native byte order. Same value everywhere.
   Each output format of the 3D renderer adds about 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) of code, so set ``SHAPOGFX_FORMAT_RGB565_SWAPPED=0`` if you do not use ``RGB565_SWAPPED`` then.

``SHAPOGFX_COORD_BITS`` (default: 11)
   Number of bits for screen coordinates and the width and height of a Surface (1 to 15). Same value everywhere.
   Surfaces larger than ``2^bits - 1`` pixels (2047 by default) are rejected as 2D destinations, and 3D ``init()`` fails.

``SHAPOGFX_PIE`` (default: 1 on ESP32-S3 / ESP32-P4, 0 otherwise)
   1 draws to RGB565 / RGB565_SWAPPED targets with the chip's SIMD instructions (PIE): fills, blends, ARGB4444 sprites, text and 3D textures, at 1/3 to 1/7 the cycles per pixel.
   It cannot be used for drawing from interrupt handlers, and the stack of a drawing task must not be in the LP SRAM of the ESP32-P4
   (see "ESP-IDF version and the memory of drawing tasks" above).

Options for 2D
--------------------------------------------------------------------------------

``SHAPOGFX2D_TRANSFORM`` (default: 1)
   0 removes the transform matrix. ``setTransform()`` and the like do nothing.

``SHAPOGFX2D_BLEND`` (default: 1)
   0 removes the blend modes other than ``ALPHA`` and the opacity. ``setBlend()`` does nothing.

``SHAPOGFX2D_COLOR_KEY`` (default: 1)
   0 removes the color key of ``drawImage()``. ``setColorKey()`` does nothing.

``SHAPOGFX2D_ANTIALIAS`` (default: 1)
   0 removes the antialiasing of vector drawing and area fills, whatever ``setAntialias()`` says.

``SHAPOGFX2D_RIG`` (default: 1)
   0 removes skeletal animation (``rig.hpp``). ``rig::Instance::init()`` returns false.

``SHAPOGFX2D_LVGL_FONT`` / ``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` / ``SHAPOGFX2D_TEXT_EFFECT`` / ``SHAPOGFX2D_UNICODE`` (default: 1)
   Options for text, see :doc:`../gfx2d/fonts`.

``SHAPOGFX2D_STACK_DEPTH`` (default: 16)
   Depth of the state stack.

``SHAPOGFX2D_FIXED_POINT`` (default: 0 if there is an FPU, 1 otherwise)
   1 uses fixed point instead of float for the setup of transformed images and for the matrices of ``rig``. It is faster on cores without an FPU and slower with one. Pixels on texel boundaries may take the neighboring color.

Features of the 3D renderer
--------------------------------------------------------------------------------

``SHAPOGFX3D_TEXTURE`` (default: 1)
   0 removes texture and environment mapping.

``SHAPOGFX3D_GOURAUD`` (default: 1)
   0 gives flat shading.

``SHAPOGFX3D_BLEND`` (default: 1)
   0 removes translucency and draws everything opaque.

``SHAPOGFX3D_LINES`` / ``SHAPOGFX3D_POINTS`` (default: 1)
   0 removes the line / point primitives.

``SHAPOGFX3D_RIG`` (default: 1)
   0 removes keyframe animation (``gfx3d/rig.hpp``). ``rig::Instance::init()`` returns false.

``SHAPOGFX3D_SHADER`` (default: 0)
   1 enables custom shaders (:doc:`../gfx3d/shader`). With 0, ``Material::shader`` is ignored.

``SHAPOGFX3D_FOG`` (default: 0)
   1 enables fog (:doc:`../gfx3d/depth`).

``SHAPOGFX3D_DEPTH_OUTPUT`` (default: 0)
   1 lets ``render()`` and streaming write the depth of each pixel (:doc:`../gfx3d/depth`). With 0, ``DepthOutput`` and ``StreamConfig::depth`` are ignored.

``SHAPOGFX3D_DEPTH_MAP`` (default: 0)
   1 enables depth maps for shadow maps (:doc:`../gfx3d/depth`). With 0, ``beginDepthMap()`` does nothing.

``SHAPOGFX3D_INTERSECT`` (default: 0)
   1 cuts surfaces that pass through each other where they meet, at some cost in speed ("Intersecting Polygons" in :doc:`../gfx3d/concepts`). With 0, the line where they meet is jagged.

``SHAPOGFX3D_SKIN`` (default: 0)
   1 enables skinning (:doc:`../gfx3d/rig`). With 0, skinned meshes are drawn in their bind pose.

``SHAPOGFX3D_ENV_MAP_DISC`` (default: 0)
   **Deprecated, to be removed.** 1 uses environment maps in the projection of version 1.31 and older (:ref:`env-map-migration`). Same value everywhere.

Quality, speed and memory of the 3D renderer
--------------------------------------------------------------------------------

``SHAPOGFX3D_FIXED_POINT`` (default: 0)
   1 does the vertex processing in fixed point, for cores without an FPU. The API stays float except for the numbers of a vertex shader (``scalar``), which become 16.16 fixed point.
   **An application with vertex shaders must be compiled with the same value**; a mismatch does not link (:doc:`../gfx3d/shader`).

``SHAPOGFX3D_CORRECT_PERSPECTIVE`` (default: 1)
   Perspective correction level of texture coordinates, 0 to 2 ("Perspective Correction" in :doc:`../gfx3d/concepts`).

``SHAPOGFX3D_PERSPECTIVE_STEP`` (default: 16)
   Interval at which level 2 computes texture coordinates exactly (pixels, power of two).

``SHAPOGFX3D_GOURAUD_STEP`` (default: 1, on RP2040 / RP2350 4)
   Interval at which the vertex color multiplied into a texture is updated on smoothly shaded surfaces (pixels, power of two up to 16). A larger value makes textured pixels slightly faster and the color coarser.

``SHAPOGFX3D_DEPTH_BITS`` (default: 32)
   Depth precision (32 or 16). 16 saves 4 bytes per primitive with depth.

``SHAPOGFX3D_COMPACT_RECORDS`` (default: 0)
   1 or 2 makes the primitives in the arena smaller: in the demo scenes by 7-13% at level 1 and 17-19% at level 2, for a 1-4% lower frame rate (:doc:`../gfx3d/concepts`).

``SHAPOGFX3D_SKIN_JOINTS`` (default: 64)
   Number of joint matrices of ``setSkin()`` that are used (1 to 256). With ``SHAPOGFX3D_FIXED_POINT=1`` each takes 48 bytes of the arena.

``SHAPOGFX3D_LAYER_MAX`` (default: 8)
   Number of layers a scene can have (1 to 128).

``SHAPOGFX3D_STACK_DEPTH`` (default: 16)
   Depth of the matrix stack.

``SHAPOGFX3D_VCACHE_SIZE`` (default: 64)
   Number of vertex cache entries (power of two). It affects only the speed and the arena.

Options chosen automatically
--------------------------------------------------------------------------------

These follow the target and rarely need to be set. The picture is practically the same either way. 0 or 1 overrides the detection.

``SHAPOGFX2D_RP2_INTERP`` / ``SHAPOGFX3D_RP2_INTERP`` (default: 1 on RP2040 / RP2350 with the Pico SDK, 0 otherwise)
   Use the interpolators of the chip for 16-bit images and textures. They require linking ``hardware_interp``. In 2D they serve rotated or sheared images whose stride is a power of two.

``SHAPOGFX2D_FPU_SQRT`` (default: 1 if there is an FPU, 0 otherwise)
   Uses the FPU for drawing ellipses.

``SHAPOGFX_ARCH_SPLIT_MUL64`` (default: 1 on Cortex-M0/M0+ and ESP8266, 0 otherwise)
   Faster 64-bit products on cores without an instruction for them.

``SHAPOGFX_ARCH_WORD_LOADS`` (default: 1 on ESP8266, 0 otherwise)
   Faster reading of images and fonts in flash, on cores where 8 / 16-bit loads from flash are slow.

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

The library is architecture-independent, but the following settings suit each target. See :doc:`../performance_tuning` for their effect.

RP2350 (Cortex-M33 + FPU)
--------------------------------------------------------------------------------

- Use the default float build. In RISC-V (Hazard3) mode there is no FPU, so use ``SHAPOGFX3D_FIXED_POINT=1``.
- Put the rasterization side in RAM with ``SHAPOGFX3D_HOT_ATTR`` and ``SHAPOGFX3D_HOT_INSTANTIATE=1``.
- Draw on 2 cores with ``Config::renderContexts = 2``.
- Link ``hardware_interp`` to use the interpolators. In 2D they take effect for rotating and scaling sprites whose stride is a power of two (e.g. 16 / 32 / 64 wide).

RP2040 (Cortex-M0+, no FPU)
--------------------------------------------------------------------------------

- Use ``SHAPOGFX3D_FIXED_POINT=1``, the rasterization side in RAM, and 2-core drawing.
- Textures in flash compete with the code for the 16 KB cache, so copy small, frequently used textures to RAM.
- Disable unused 16-bit output formats (saves about 20 KB of code in RAM).
- If memory or speed is short, use ``SHAPOGFX3D_DEPTH_BITS=16`` and ``SHAPOGFX3D_GOURAUD_STEP=4``.

ESP32-S3 (Xtensa LX7 + FPU)
--------------------------------------------------------------------------------

- Use the default float build with ``SHAPOGFX_PIE`` (enabled by default).
- Put the arena in internal SRAM, not PSRAM.
- Draw on 2 cores with 2 rendering contexts, from tasks pinned to each core.
- Draw to ``RGB565`` if ``esp_lcd`` swaps the bytes.

ESP32-P4 (RISC-V + FPU, 2 cores)
--------------------------------------------------------------------------------

- Use the same settings as for the ESP32-S3.
- Large 2D transfers and fills can be offloaded to PPA / 2D-DMA by the application (not usable by the 3D renderer).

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

``render()`` draws the scene built between ``beginScene()`` and ``endScene()`` region by region.
This is what allows transfer in bands without a frame buffer. See :doc:`../gfx3d/concepts` for details.

Dependencies for the tools and documentation
================================================================================

.. code-block:: sh

   python3 -m pip install -r requirements.txt

This installs ``bin/requirements.txt`` (Pillow, numpy, pygltflib) and the Sphinx-related packages.
The tools in ``bin/`` carry inline dependency declarations (PEP 723), so they can also be run with ``uv run bin/img2cpp ...``.
