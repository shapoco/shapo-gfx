ShapoGFX ユーザーガイド
################################################################################

ShapoGFX は、小型ディスプレイを駆動するマイコン向けの 2D/3D グラフィックスライブラリです。
外部ライブラリに依存しない C++17 で書かれており、フレームバッファも Z バッファも必要としないスキャンライン方式の 3D レンダラと、ビットマップフォントに対応した 2D 描画 API を備えています。

- GitHub: `github.com/shapoco/shapo-gfx <https://github.com/shapoco/shapo-gfx>`__
- ブラウザで動くデモ: `demo2d <https://shapoco.github.io/sgfx-examples/demo2d/>`__ / `demorig <https://shapoco.github.io/sgfx-examples/demorig/>`__ / `demo3d <https://shapoco.github.io/sgfx-examples/demo3d/>`__ / `shader3d <https://shapoco.github.io/sgfx-examples/shader3d/>`__ / `depth3d <https://shapoco.github.io/sgfx-examples/depth3d/>`__ / `rig3d <https://shapoco.github.io/sgfx-examples/rig3d/>`__ / `metaball3d <https://shapoco.github.io/sgfx-examples/metaball3d/>`__ / `grassland3d <https://shapoco.github.io/sgfx-examples/grassland3d/>`__
- 設計仕様 (英語): `SPEC.md <https://github.com/shapoco/shapo-gfx/blob/main/SPEC.md>`__ (`spec/ <https://github.com/shapoco/shapo-gfx/tree/main/spec>`__ にある各章の目次)
- ShapoGFX で何か作ったら、GitHub Discussions の `Show and tell <https://github.com/shapoco/shapo-gfx/discussions/categories/show-and-tell>`__ か、X のハッシュタグ `#ShapoGFX <https://x.com/hashtag/ShapoGFX>`__ でぜひ紹介してください。

.. toctree::
   :maxdepth: 2
   :caption: はじめに

   intro/overview.rst
   intro/getting_started.rst

.. toctree::
   :maxdepth: 2
   :caption: 2D グラフィックス (shapoco::gfx2d)

   gfx2d/pixel.rst
   gfx2d/surface.rst
   gfx2d/strip_queue.rst
   gfx2d/graphics2d.rst
   gfx2d/fonts.rst
   gfx2d/vg.rst
   gfx2d/rig.rst

.. toctree::
   :maxdepth: 2
   :caption: 3D グラフィックス (shapoco::gfx3d)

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
   :caption: ツール

   tools/img2cpp.rst
   tools/font2cpp.rst
   tools/gltf2cpp.rst
   tools/dbones2cpp.rst
   tools/svg2cpp.rst

.. toctree::
   :maxdepth: 1
   :caption: その他

   performance_tuning.rst
   samples.rst
