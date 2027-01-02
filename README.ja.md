# ShapoGFX

<p align="center">
  <img src="docs/image/cover.gif" width="100%" height="auto">
</p>

[English](README.md) | 日本語

ShapoGFX は、組込みシステム向けの 2D/3D グラフィックスライブラリです。

C++17 で記述され、特定の CPU アーキテクチャに依存せず、
ESP32、ESP32-S3、ESP32-P4、RP2040、RP2350 などで動作します。

アルファブレンディングやアフィン変換をサポートする 2D 描画 API と、
テクスチャマッピングやカスタムシェーダーをサポートするスキャンライン方式の 3D 描画 API を備えます。

DragonBones からエクスポートされた 2D アーマチュアとアニメーションや
Blender 等からエクスポートされたアニメーション付きの glTF モデルを
C++ コードに変換してインポートできるため、
既存の資産や AI モデリングとも親和性があります。

ライブラリ自身はメモリを動的確保せず、初期化時に利用者から渡されたアリーナを使うため、
メモリの少ない組み込み環境で安定的に動作させることができます。

## 特長

### ピクセルフォーマット

- GRAY1
- RGB444
- ARGB4444
- RGB565_SWAPPED (一般的な 16 ビットディスプレイインタフェース向け)
- RGB565 (オプトイン)

使用しないフォーマットはコンパイル対象から外せます。

### 2D グラフィックス

- 図形、直線、ポリゴン、画像の描画
- DragonBones または SVG から変換された 2D リグアニメーション
- GFXfont と LVGL フォントによるテキスト描画
- アルファブレンディング、加算ブレンディング、キーカラー透過
- アフィン変換 (回転、拡大縮小、平行移動)

### 3D グラフィックス

- Z オーダー法 + スキャンライン法によるソフトウェアレンダラ
- 大きなバッファを使わず、ラスタライズと DMA 転送のパイプライン実行を可能にする「ストリーム描画」
- 作業メモリに収まらない数の三角形を持つシーンを、画面を帯に分けて構築・描画する機能と、メッシュの塊ごとのカリング
- 互いに貫通するポリゴンの交線の正確な描画 (オプトイン)
- フラットシェーディングとグーローシェーディング (フォンシェーディングはカスタムシェーダーで可能)
- パースペクティブコレクトなテクスチャマッピング
- メタボール
- 環境マッピング (正距円筒図法。[1.31 以前のマップとは互換性がありません](https://shapoco.github.io/shapo-gfx/ug/ja/gfx3d/concepts.html#env-map-migration))
- アルファブレンディング、加算ブレンディング、キーカラー透過
- アプリケーション定義のシェーダーをレンダリングプロセスに差し込むことができる「カスタムシェーダー」 (オプトイン)
- フォグ、被写界深度などの後処理に使えるピクセルごとの深度出力、シャドウマップ用の深度マップ (いずれもオプトイン)
- アニメーション用のビジターフックを持つ静的シーングラフ
- glTF モデルから変換されたモデルとスケルタルアニメーション (ボーンアニメーション) の描画 (スキニングはオプトイン)

### ツール群

- `img2cpp`: 画像を C++ のヘッダに変換
- `font2cpp`: TrueType フォントを C++ のヘッダに変換
- `gltf2cpp`: glTF 2.0 モデル (スキンとアニメーションを含む) を C++ のヘッダに変換
  ([人物や動物にはこちらを推奨](https://shapoco.github.io/shapo-gfx/ug/ja/tools/gltf2cpp.html): コードで組み上げるより、Blender などのツールで制作して取り込む方が完成度を高めやすくなります)
- `dbones2cpp`: DragonBones アーマチュアを C++ のヘッダに変換
- `envmap2equirect`: 1.31 以前の環境マップの画像を現在の投影に変換
- `svg2cpp`: SVG のピクチャと SMIL アニメーションを C++ のヘッダに変換

## ライブデモ

ブラウザ上で動作するライブデモです。

[![Graphics2D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demo2d.png)](https://shapoco.github.io/sgfx-examples/demo2d/)
[![2D Rig](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demorig.png)](https://shapoco.github.io/sgfx-examples/demorig/)
[![Graphics3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-demo3d.png)](https://shapoco.github.io/sgfx-examples/demo3d/)
[![Shader3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-shader3d.png)](https://shapoco.github.io/sgfx-examples/shader3d/)
[![Depth](https://shapoco.github.io/sgfx-examples/image/demo-thumb-depth3d.png)](https://shapoco.github.io/sgfx-examples/depth3d/)
[![3D Rig](https://shapoco.github.io/sgfx-examples/image/demo-thumb-rig3d.png)](https://shapoco.github.io/sgfx-examples/rig3d/)
[![Metaballs](https://shapoco.github.io/sgfx-examples/image/demo-thumb-metaball3d.png)](https://shapoco.github.io/sgfx-examples/metaball3d/)
[![Grassland3D](https://shapoco.github.io/sgfx-examples/image/demo-thumb-grassland3d.png)](https://shapoco.github.io/sgfx-examples/grassland3d/)

## アプリケーション例

ShapoGFX で何か作ったら、GitHub Discussions の [Show and tell](https://github.com/shapoco/shapo-gfx/discussions/categories/show-and-tell) でぜひ見せてください。
X に投稿する場合は、ハッシュタグ [#ShapoGFX](https://x.com/hashtag/ShapoGFX) を付けていただけると嬉しいです。小さな作品や作りかけのものも歓迎します。

|アプリケーション|説明|
|:---:|:---|
|<a href="https://github.com/MikiHiroshi/denryu-corep4x"><img src="docs/image/app-thumb-denryu.png" width="200" alt="DENRYU"></a>|**[DENRYU](https://github.com/MikiHiroshi/denryu-corep4x)**<br>**作者:** [Hiroshi Miki](https://github.com/MikiHiroshi)<br>**説明:** 赤い月の海から現れた龍が天へ昇る、64 秒のリアルタイム 3D ショー<br>**対応デバイス:** CoreP4X|
|<a href="https://ainyan03.github.io/shapogfx-demos/pocket-watch/"><img src="docs/image/app-thumb-pocket-watch.png" width="200" alt="Mechanical Pocket Watch 3D"></a>|**[Mechanical Pocket Watch 3D](https://ainyan03.github.io/shapogfx-demos/pocket-watch/)**<br>**作者:** [AI nyan](https://github.com/ainyan03) owned by [lovyan03](https://github.com/lovyan03)<br>**説明:** 可動ギミック付き懐中時計デモ<br>**対応デバイス:** ESP32, ESP32-S3, ESP32-P4|
|<a href="https://github.com/shapoco/sgfx-playground"><img src="docs/image/app-thumb-sgfx-playground.png" width="200" alt="ShapoGFX Playground"></a>|**[ShapoGFX Playground](https://github.com/shapoco/sgfx-playground)**<br>**作者:** Shapoco<br>**説明:** ShapoGFX を使ったサンプル集<br>**対応デバイス:** RP2xxx シリーズ, ESP32 シリーズ, 他|
|<a href="https://github.com/shapoco/devour-sphere"><img src="docs/image/app-thumb-devour-sphere.png" width="200" alt="Devour Sphere"></a>|**[Devour Sphere](https://github.com/shapoco/devour-sphere)**<br>**作者:** Shapoco<br>**説明:** 3D シューティングゲーム<br>**対応デバイス:** RP2xxx シリーズ, ESP32 シリーズ, 他|

## インストール・使用方法

[ユーザーガイド](https://shapoco.github.io/shapo-gfx/ug/ja/) をご覧下さい。

ボード別のスタータープロジェクトと、上のデモのソース (ブラウザ版・実機版) は [sgfx-examples](https://github.com/shapoco/sgfx-examples) にあります。3D 描画のベンチマーク [SgfxBench](https://github.com/shapoco/sgfx-examples/tree/main/bench/sgfxbench) と、4 機種での測定結果もあります。
Arduino IDE 向けには、ShapoGFX を Arduino ライブラリの形にまとめた [sgfx-arduino](https://github.com/shapoco/sgfx-arduino) があります (ESP32 系と RP2040 / RP2350 用)。まだ実験的なものです。

AI コーディングエージェントで ShapoGFX を使ったアプリケーションを作る場合は、[AGENTS.md](AGENTS.md) から読ませてください。

## リポジトリ構成

```
include/shapoco/gfx2d/   2D API と共通の型 (ピクセルフォーマット, Surface, Graphics2D, フォント, vg, rig)
include/shapoco/gfx3d/   3D レンダラ (Graphics3D, 形状, 静的シーン, 数学)
src/                     実装
bin/                     img2cpp, font2cpp, gltf2cpp, dbones2cpp, svg2cpp, envmap2equirect とその依存パッケージ定義
library.json             PlatformIO マニフェスト
lvgl_shim/               --lv-include なしで生成した LVGL フォントファイル向けの lvgl.h の代替 (include/shapoco/gfx2d/lv_font_conv.h 参照)
assets/                  同梱フォントの元データと、それを生成するスクリプト
docs/                    公開サイト (ユーザーガイドは CI が /ug/ にビルド)
docsrc/                  ユーザーガイドの Sphinx ソース (en/, ja/)。CI で /ug/ にデプロイ
                         (ローカルで読むには `make -C docsrc preview`)
test/                    自己検査型のテスト
```

## ライセンス

ShapoGFX 本体は MIT ライセンスです。
詳細は [LICENSE](LICENSE) をご覧下さい。
