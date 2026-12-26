ShapoGFX Reference Manual
################################################################################

ShapoGFX is a 2D/3D graphics library for microcontrollers that drive small displays.
Written in dependency-free C++17, it provides a scanline 3D renderer that needs neither a frame buffer
nor a Z buffer, and a 2D drawing API with bitmap fonts.

- GitHub: `github.com/shapoco/shapo-gfx <https://github.com/shapoco/shapo-gfx>`__
- Demos running in the browser: `demo2d <https://shapoco.github.io/sgfx-examples/demo2d/>`__ / `demorig <https://shapoco.github.io/sgfx-examples/demorig/>`__ / `demo3d <https://shapoco.github.io/sgfx-examples/demo3d/>`__ / `shader3d <https://shapoco.github.io/sgfx-examples/shader3d/>`__ / `depth3d <https://shapoco.github.io/sgfx-examples/depth3d/>`__ / `rig3d <https://shapoco.github.io/sgfx-examples/rig3d/>`__ / `metaball3d <https://shapoco.github.io/sgfx-examples/metaball3d/>`__ / `grassland3d <https://shapoco.github.io/sgfx-examples/grassland3d/>`__
- Design specification (English): `SPEC.md <https://github.com/shapoco/shapo-gfx/blob/main/SPEC.md>`__ (index of the chapters in `spec/ <https://github.com/shapoco/shapo-gfx/tree/main/spec>`__)
- Made something with ShapoGFX? Show it in `Show and tell <https://github.com/shapoco/shapo-gfx/discussions/categories/show-and-tell>`__ on GitHub Discussions, or post it on X with the hashtag `#ShapoGFX <https://x.com/hashtag/ShapoGFX>`__

.. toctree::
   :maxdepth: 2
   :caption: Introduction

   intro/overview.rst
   intro/getting_started.rst

.. toctree::
   :maxdepth: 2
   :caption: 2D Graphics (shapoco::gfx2d)

   gfx2d/pixel.rst
   gfx2d/surface.rst
   gfx2d/strip_queue.rst
   gfx2d/graphics2d.rst
   gfx2d/fonts.rst
   gfx2d/vg.rst
   gfx2d/rig.rst

.. toctree::
   :maxdepth: 2
   :caption: 3D Graphics (shapoco::gfx3d)

   gfx3d/concepts.rst
   gfx3d/graphics3d.rst
   gfx3d/shapes.rst
   gfx3d/scene.rst
   gfx3d/shader.rst
   gfx3d/depth.rst
   gfx3d/rig.rst
   gfx3d/math.rst

.. toctree::
   :maxdepth: 2
   :caption: Tools

   tools/img2cpp.rst
   tools/font2cpp.rst
   tools/gltf2cpp.rst
   tools/dbones2cpp.rst
   tools/svg2cpp.rst

.. toctree::
   :maxdepth: 1
   :caption: Miscellaneous

   performance_tuning.rst
   samples.rst
