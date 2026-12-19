# ShapoGFX

<p align="center">
  <img src="docs/image/cover.gif" width="100%" height="auto">
</p>

[English](README.md) | 日本語

ShapoGFX は、組込みシステム向けの 2D/3D グラフィックスライブラリです。

アルファブレンディングやアフィン変換をサポートする 2D 描画 API と、
テクスチャマッピングやカスタムシェーダーをサポートするスキャンライン方式の 3D 描画 API を備えます。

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
- フラットシェーディングとグーローシェーディング
- パースペクティブコレクトなテクスチャマッピング
- 環境マッピング
- アルファブレンディング、加算ブレンディング、キーカラー透過
- アプリケーション定義のシェーダーをレンダリングプロセスに差し込むことができる「カスタムシェーダー」
- アニメーション用のビジターフックを持つ静的シーングラフ

### ツール群

- `img2cpp`: 画像を C++ のヘッダに変換
- `font2cpp`: TrueType フォントを C++ のヘッダに変換
- `gltf2cpp`: glTF 2.0 モデルを C++ のヘッダに変換
- `dbones2cpp`: DragonBones アーマチュアを C++ のヘッダに変換
- `svg2cpp`: SVG のピクチャと SMIL アニメーションを C++ のヘッダに変換

## ライブデモ

ブラウザ上で動作するライブデモです。

[![Graphics2D](./docs/image/demo-thumb-demo2d.png)](https://shapoco.github.io/shapo-gfx/example/demo2d/)
[![2D Rig](./docs/image/demo-thumb-demorig.png)](https://shapoco.github.io/shapo-gfx/example/demorig/)
[![Graphics3D](./docs/image/demo-thumb-demo3d.png)](https://shapoco.github.io/shapo-gfx/example/demo3d/)
[![Shader3D](./docs/image/demo-thumb-shader3d.png)](https://shapoco.github.io/shapo-gfx/example/shader3d/)
[![Grassland3D](./docs/image/demo-thumb-grassland3d.png)](https://shapoco.github.io/shapo-gfx/example/grassland3d/)

## アプリケーション例

|アプリケーション|説明|デバイス|
|:---|:---|:---|
|[Devour Sphere](https://github.com/shapoco/devour-sphere)|3D シューティングゲーム|RP2350, RP2040, ESP32-S3, ESP32-P4|

## インストール・使用方法

[リファレンスマニュアル](https://shapoco.github.io/shapo-gfx/ref/) をご覧下さい。

ボード別のスタータープロジェクトは [sgfx-examples](https://github.com/shapoco/sgfx-examples) にあります。
AI コーディングエージェントで ShapoGFX を使ったアプリケーションを作る場合は、[AGENTS.md](AGENTS.md) から読ませてください。

## リポジトリ構成

```
include/shapoco/gfx2d/   2D API と共通の型 (ピクセルフォーマット, Surface, Graphics2D, フォント, vg, rig)
include/shapoco/gfx3d/   3D レンダラ (Graphics3D, 形状, 静的シーン, 数学)
src/                     実装
bin/                     img2cpp, font2cpp, gltf2cpp, dbones2cpp, svg2cpp とその依存パッケージ定義
library.json             PlatformIO マニフェスト
lvgl_shim/               --lv-include なしで生成した LVGL フォントファイル向けの lvgl.h の代替 (include/shapoco/gfx2d/lv_font_conv.h 参照)
example/wasm/            demo2d, demo3d, demorig, grassland3d, shader3d (WASM 版とネイティブ版のエントリポイント)
example/common/          各デモ (demo2d, demo3d, demorig, grassland3d, shader3d) のシーン (WASM 版と実機版で共用)
example/m5*/demorig/     M5Stack CoreS3 / Tab5 版の demorig (ESP-IDF プロジェクト)
example/m5corep4x/grassland3d/  M5Stack CoreP4X 版の grassland3d (ESP-IDF プロジェクト)
example/m5cores3/grassland3d/   M5Stack CoreS3 版の grassland3d (ESP-IDF プロジェクト)
example/m5common/        それらが共用する ESP-IDF コンポーネント (同ディレクトリの README 参照)
example/cyd/             Cheap Yellow Display (ESP32-2432S028R) 版の demo3d, shader3d (ESP-IDF プロジェクト)
example/rp2350-touch-lcd-2/  Waveshare RP2350-Touch-LCD-2 版の demo2d, demo3d, demorig, shader3d (Pico SDK、同ディレクトリの README 参照)
example/rp2common/       それらが共用する RP2350 のフロントエンド (パネル、タッチ、2 コアのフレームループ)
example/picosystem/      Pimoroni PicoSystem 版の demo3d (RP2040、Pico SDK、同ディレクトリの README 参照)
assets/                  デモのモデルや画像の元データと、それらを生成するスクリプト
docs/                    公開サイト: デモページとその WASM ビルド
docsrc/                  マニュアルの Sphinx ソース。CI で /ref/ にデプロイ
                         (ローカルで読むには `make -C docsrc preview`)
test/                    自己検査型のテスト
```

## ライセンス

ShapoGFX 本体は MIT ライセンスです。
詳細は [LICENSE](LICENSE) をご覧下さい。
