導入
################################################################################

必要なもの
================================================================================

- **C++17 に対応したコンパイラ** (GCC、Clang、Emscripten で確認済み)。
  ライブラリのソースだけでなく、ヘッダをインクルードする利用者側のコードも C++17 としてコンパイルしてください。
- CMake でビルドする場合は、CMake 3.13 以降。CMake は必須ではありません。
- ツール (``bin/``) の利用やドキュメントの生成には、Python 3 と ``requirements.txt`` のパッケージ。

インストール
================================================================================

標準的な構成では、リポジトリを一度だけクローンし、環境変数 ``SHAPOGFX_PATH`` でその場所を指します。
ビルドファイルにはパスを直接書かず、CMake と ESP-IDF では ``$ENV{SHAPOGFX_PATH}``、PlatformIO では ``${sysenv.SHAPOGFX_PATH}`` としてこの変数を参照します。

1. ``${HOME}/sgfx/`` を作成し、その中に移動します。

   .. code-block:: sh

      mkdir -p ${HOME}/sgfx
      cd ${HOME}/sgfx

2. リポジトリをクローンします。

   .. code-block:: sh

      git clone https://github.com/shapoco/shapo-gfx.git

3. 環境変数 ``SHAPOGFX_PATH`` を ``${HOME}/sgfx/shapo-gfx`` に設定します。
   新しく開くシェルでも有効になるように、同じ行を ``~/.bashrc`` (お使いのシェルの設定ファイル) にも追加します。

   .. code-block:: sh

      export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx
      echo 'export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx' >> ~/.bashrc

CMake で使う
================================================================================

``add_subdirectory`` でライブラリをプロジェクトに追加し、ターゲット ``shapoco::gfx`` をリンクします。
Pico SDK のプロジェクトでも同じです。

.. code-block:: cmake

   add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)
   target_link_libraries(your_target PRIVATE shapoco::gfx)

ライブラリを単体でビルドしてテストを実行するには、次のようにします。

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure

.. csv-table:: CMake のオプション
   :header: "オプション", "デフォルト", "説明"

   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "空 (ライブラリのデフォルトは 1)", "パースペクティブ補正レベル 0 / 1 / 2 (:doc:`../gfx3d/concepts` を参照)"
   "``SHAPOGFX_BUILD_TESTS``", "トップレベルの場合は ON", "テストをビルドする"

ESP-IDF で使う
================================================================================

このリポジトリは、そのまま ESP-IDF のコンポーネントとして使えます。コンポーネント名はディレクトリ名の ``shapo-gfx`` です。
プロジェクトの ``CMakeLists.txt`` で、コンポーネントのディレクトリに追加してください。

.. code-block:: cmake

   cmake_minimum_required(VERSION 3.16)
   set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})
   include($ENV{IDF_PATH}/tools/cmake/project.cmake)
   project(your_project)

ローカルにクローンせずに使う場合は、代わりに ``main/idf_component.yml`` の依存関係に追加します。
最初のビルド時に ``managed_components/shapo-gfx/`` へダウンロードされます。

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       git: https://github.com/shapoco/shapo-gfx.git
       version: v1.6.0    # タグ、ブランチ、またはコミット

どちらの場合も、ShapoGFX を使うコンポーネントの ``REQUIRES`` に記載します。

.. code-block:: cmake

   idf_component_register(SRCS "app_main.cpp" REQUIRES shapo-gfx)

コンパイル時オプションは、``idf.py menuconfig`` の「ShapoGFX」で設定します。
シンボル名はマクロ名の先頭に ``CONFIG_`` を付けたもので、``sdkconfig.defaults`` には次のように書きます。
ピクセルフォーマット、``SHAPOGFX_COORD_BITS``、``SHAPOGFX3D_FIXED_POINT``、``SHAPOGFX3D_ENV_MAP_DISC`` は、``REQUIRES`` で参照しているコンポーネントにも同じ値で渡されるため、翻訳単位の間で食い違うことはありません。

.. code-block:: kconfig

   CONFIG_SHAPOGFX_FORMAT_GRAY1=n
   CONFIG_SHAPOGFX_FORMAT_RGB444=n

``SHAPOGFX3D_DEPTH_BITS`` は ``CONFIG_SHAPOGFX3D_DEPTH_BITS_32`` / ``_16`` から、``SHAPOGFX2D_FPU_SQRT`` は ``CONFIG_SHAPOGFX2D_FPU_SQRT_AUTO`` / ``_ON`` / ``_OFF`` から、``SHAPOGFX2D_FIXED_POINT`` は ``CONFIG_SHAPOGFX2D_FIXED_POINT_AUTO`` / ``_ON`` / ``_OFF`` から選びます。

クローンしたリポジトリを ``idf_component.yml`` から参照することもできます。

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       path: ${SHAPOGFX_PATH}

.. note::

   ``EXTRA_COMPONENT_DIRS`` や、``idf_component.yml`` の ``path:`` で参照した場合、コンポーネント名はクローンしたディレクトリの名前になります。
   ``idf_component.yml`` のキーと ``REQUIRES`` には、その名前 (標準的な構成では ``shapo-gfx``) を使う必要があります。
   キーが異なると ``Failed to resolve component`` エラーになります。

ESP-IDF のバージョンと描画タスクのメモリ (ESP32-S3 / ESP32-P4)
--------------------------------------------------------------------------------

``SHAPOGFX_PIE`` (これらのチップではデフォルトで有効) は、チップの SIMD 命令をインラインアセンブリで記述しています。
そのため、使用する ESP-IDF のアセンブラがこれらの命令に対応している必要があります。

ESP-IDF のバージョン
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

ライブラリのビルドと動作確認には ESP-IDF 6.1.1 を使っています。5.5.7 でもビルドできます。
ESP-IDF 5.5.1 では ESP32-P4 の命令がエラーになるという報告があります。古い ESP-IDF では ``CONFIG_SHAPOGFX_PIE=n`` を設定してください。

ESP32-P4 のチップリビジョン
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

デフォルトでどのチップリビジョン向けにビルドするか (``CONFIG_ESP32P4_REV_MIN_*``) は、ESP-IDF のリリースによって異なります。
v3 未満のリビジョン向けのイメージは、v3 のチップでは起動しません (CoreP4X は v3.2 です)。画面は暗いままで、USB シリアルポートも現れません。
ボードのリビジョンを調べ (``esptool chip-id`` で表示されます)、``sdkconfig.defaults`` で最小リビジョンを設定してください。

描画するタスクのスタック
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

PIE カーネルは、呼び出し元のタスクのスタックに 16 バイトのバッファを置きます。
ESP32-P4 では、スタックが内蔵 SRAM か PSRAM にあれば動作しますが、LP SRAM (``0x5010xxxx``) にあるとフォルトが発生します。
ESP-IDF は、ほかの内蔵メモリを使い切ると LP SRAM を内蔵ヒープとして割り当てます (``CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP``、デフォルトで有効)。
そのため、``xTaskCreate()`` で遅い時期に作成した描画タスクのスタックが、そこに置かれることがあります。
描画タスクは早めに作成するか、``MALLOC_CAP_INTERNAL`` で確保したスタックを与えるか (``xTaskCreateStatic()``)、このオプションを無効にしてください (`仕様書のアーキテクチャの章 <https://github.com/shapoco/shapo-gfx/blob/main/spec/02_architecture_layer.md#pie-simd-kernels-shapogfx_pie>`__ の「PIE SIMD kernels」を参照)。

PlatformIO で使う
================================================================================

リポジトリのルートに ``library.json`` があるので、そのまま PlatformIO のライブラリとして使えます。

.. code-block:: ini

   [env:my_board]
   platform = espressif32
   board = seeed_xiao_esp32s3
   framework = arduino
   lib_deps = symlink://${sysenv.SHAPOGFX_PATH}
   ; ヘッダには C++17 が必要。多くのコアのデフォルトは gnu++11 なので上書きする
   build_unflags = -std=gnu++11
   build_flags = -std=gnu++17

``lib_deps`` には、GitHub の URL (``https://github.com/shapoco/shapo-gfx.git``。ブランチやタグを指定する場合は ``...git#v0.1.0``) や相対パス (``symlink://../shapo-gfx``) も指定できます。

``build_unflags`` / ``build_flags`` は、**利用者のコード** のための設定です。
ライブラリ自身のソースは、``library.json`` で ``-std=gnu++17`` を指定しているため、これらがなくてもビルドできます。
一方、ヘッダをインクルードするコードは C++17 としてコンパイルする必要があります (C++17 未満の場合は、``config.hpp`` が分かりやすいエラーメッセージを出します)。
デフォルトの規格はコアによって異なるので、``build_unflags`` には ``-std=gnu++11 -std=gnu++14`` のように複数を並べても構いません (存在しないフラグは無視されます)。

ピクセルフォーマットの無効化などのコンパイル時オプションも、``build_flags`` に書きます。

.. code-block:: ini

   build_flags =
       -std=gnu++17
       -D SHAPOGFX_FORMAT_GRAY1=0
       -D SHAPOGFX_FORMAT_RGB444=0

Arduino IDE で使う (実験的)
================================================================================

このリポジトリを、そのまま Arduino ライブラリとしてインストールすることはできません。
`sgfx-arduino <https://github.com/shapoco/sgfx-arduino>`__ は、ShapoGFX を Arduino IDE と arduino-cli 向けにまとめ直したもので、ESP32 ファミリ (arduino-esp32) と RP2040 / RP2350 (arduino-pico) に対応しています。
まだ実験的なもので、ライブラリマネージャには登録されていません。
リポジトリを ZIP ファイルとしてダウンロードし、**Sketch > Include Library > Add .ZIP Library...** でインストールしてください。

.. code-block:: cpp

   #include <ShapoGFX.h>                // 最初に書く: Arduino はこれを手がかりにライブラリを見つける
   #include <shapoco/gfx2d/fonts.hpp>   // ほかのヘッダはその後に書ける

このリポジトリとは、`コンパイル時オプション`_ のデフォルト値が異なります。
こちらではオプトインの機能が有効になっており、RP2040 では ``SHAPOGFX3D_FIXED_POINT`` も有効です。
変更方法とサンプルスケッチは、`README <https://github.com/shapoco/sgfx-arduino#readme>`__ にあります。

PlatformIO を使う場合は、``framework = arduino`` でもこのリポジトリを使ってください (上記を参照)。

CMake も PlatformIO も使わない場合
================================================================================

``include/`` をインクルードパスに追加し、``src/gfx2d/*.cpp``、``src/gfx2d/font/*.cpp`` (同梱の LVGL フォント)、``src/gfx3d/*.cpp`` を C++17 としてコンパイルします。
コンパイル時オプションは、すべて通常のマクロです。

コンパイル時オプション
================================================================================

.. csv-table::
   :header: "マクロ", "デフォルト", "効果"

   "``SHAPOGFX_FORMAT_GRAY1`` / ``SHAPOGFX_FORMAT_RGB444`` / ``SHAPOGFX_FORMAT_ARGB4444`` / ``SHAPOGFX_FORMAT_RGB565_SWAPPED``", "1", "0 で、そのピクセルフォーマットのコードを 2D と 3D の両方から取り除く。無効にしたフォーマットの Surface / Texture は無視される"
   "``SHAPOGFX_FORMAT_RGB565``", "0", "1 で、ネイティブのバイト順の RGB565 を有効にする"
   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "1", "テクスチャ座標のパースペクティブ補正レベル (``gfx3d.cpp`` のコンパイルにのみ影響)"
   "``SHAPOGFX3D_PERSPECTIVE_STEP``", "16", "レベル 2 でテクスチャ座標を正確に計算する間隔 (ピクセル数、2 のべき乗。``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_GOURAUD_STEP``", "1 (RP2040 / RP2350 では 4)", "グーロー補間されたテクスチャ付きのスパンで、テクセルに乗算する頂点カラーを更新する間隔 (ピクセル数、16 以下の 2 のべき乗)。4 にするとテクスチャ付きピクセルの処理が少し軽くなり、色は 4 ピクセルごとに一定になる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX_COORD_BITS``", "11", "画面座標と Surface の幅・高さのビット数 (1～15)。``2^bits - 1`` ピクセルより大きい Surface は 2D の描画先として拒否され、3D の ``init()`` は失敗する。すべての翻訳単位で同じ値にする必要がある"
   "``SHAPOGFX3D_RP2_INTERP``", "RP2 では 1、それ以外は 0", "RP2040 / RP2350 (Pico SDK) で、16 ビットテクセルの参照とグーロー補間された色の更新に SIO 補間器 (``interp0`` / ``interp1``) を使う。RP2 が検出され (``PICO_RP2040`` / ``PICO_RP2350``)、``hardware/interp.h`` が見える場合はデフォルトで有効。``hardware_interp`` のリンクが必要。0 で無効 (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX2D_RP2_INTERP``", "RP2 では 1、それ以外は 0", "RP2040 / RP2350 (Pico SDK) で、ストライドが 2 のべき乗の 16 ビット画像を回転またはせん断して ``drawImage()`` で描画するときのピクセル参照に、SIO 補間器 (``interp0``) を使う。検出方法は ``SHAPOGFX3D_RP2_INTERP`` と同じ。``hardware_interp`` のリンクが必要。0 で無効 (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_FPU_SQRT``", "FPU があれば 1、なければ 0", "軸に平行な楕円の各行の幅を求める整数平方根を、FPU の ``sqrtf()`` の値から始めて正確な切り捨て値に補正する (結果は、FPU のないコアで使われる純粋な整数平方根と同じ)。コンパイラの FPU 検出 (``__ARM_FP``、``__riscv_flen``、ESP32-S3 / P4、x86、AArch64、WebAssembly) で決まり、0 または 1 で上書きできる (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_FIXED_POINT``", "FPU があれば 0、なければ 1", "1 で、変換を伴う ``drawImage()`` / ``drawSilhouette()`` の画像ごとの準備 (逆行列、バウンディングボックス、ポリゴンの境界) と ``rig::Instance`` の行列計算を、浮動小数点ではなく固定小数点で行う。浮動小数点演算がライブラリ呼び出しになる、FPU のないコア向け (Cortex-M3 では、リグの描画が多いフレームの命令数が約 0.7 倍)。FPU のあるコアでは浮動小数点の方が短い。検出方法は ``SHAPOGFX2D_FPU_SQRT`` と同じで、0 / 1 で上書きできる。テクセルの境界にあるピクセルは、隣の色になることがある (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_TRANSFORM``", "1", "0 で 2D の変換行列を取り除く。``setTransform()`` などは何もせず、行列は常に単位行列になる (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_BLEND``", "1", "0 で、2D のブレンドモード (``ALPHA`` 以外) と不透明度を取り除く。``setBlend()`` は何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_COLOR_KEY``", "1", "0 で ``drawImage()`` のカラーキーを取り除く。``setColorKey()`` は何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_STACK_DEPTH``", "16", "2D のステートスタックの深さ (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_RIG``", "1", "0 でスケルタルアニメーション (``rig.hpp``) を取り除く。``rig::Instance::init()`` は false を返し、ほかは何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_ANTIALIAS``", "1", "0 で、ベクター描画 (``fillPath()`` など) と塗りつぶしのアンチエイリアスを取り除く。``setAntialias()`` の設定にかかわらず、ポリゴンと同じ方法で描画される (``src/gfx2d`` のみ)"
   "``SHAPOGFX_ARCH_SPLIT_MUL64``", "Cortex-M0/M0+ と ESP8266 では 1、それ以外は 0", "1 で、32x32→64 ビットの積を、ライブラリ呼び出しではなく 4 つの 16x16 ビットの積から求める (乗算器が下位 32 ビットしか出力しないコア向け。固定小数点の頂点ステージ、セットアップ、パースペクティブ補正の除算で使用)。結果は同じ"
   "``SHAPOGFX_PIE``", "ESP32-S3 / ESP32-P4 では 1、それ以外は 0", "1 で、描画先が RGB565 / RGB565\_SWAPPED の場合の行処理を、チップの 128 ビット SIMD (PIE、``src/common/pie.hpp``) で行う。対象は、単色の塗りつぶし、ブレンドと加算、アルファ付き Color の書き込み (グラデーション、アンチエイリアスされたエッジ、LVGL フォント)、ARGB4444 のスプライト (等倍、拡大縮小、変換あり)、1 ビットマスク (テキスト、``drawBitmap()``)、3D の 16 ビットテクスチャのスパン (不透明、またはテクセルのアルファでブレンド。スムーズシェーディングの色は 8 ピクセルごとで、``SHAPOGFX3D_GOURAUD_STEP`` の 8 に相当)。結果は同じで、1 ピクセルあたりのサイクル数は 1/3～1/7。割り込みハンドラからの描画には使えない。また、描画タスクのスタックを ESP32-P4 の LP SRAM に置いてはならない (上の「ESP-IDF のバージョンと描画タスクのメモリ」を参照)。Kconfig では ``CONFIG_SHAPOGFX_PIE``"
   "``SHAPOGFX_ARCH_WORD_LOADS``", "ESP8266 では 1、それ以外は 0", "1 で、拡大縮小や変換を伴う ``drawImage()`` / ``drawSilhouette()`` の元画像のピクセル (GRAY1 と 16 ビットのフォーマット) と、``drawBitmap()`` やテキストのビットを、それを含むアラインされた 32 ビットワード経由で読む (定数データからの 8 / 16 ビットロードが遅いコア向け。ESP8266 は、フラッシュ上のデータに対するこれらのロードを例外ハンドラでエミュレートする)。リトルエンディアンを前提とする。結果は同じ"
   "``SHAPOGFX3D_DEPTH_BITS``", "32", "レコードの深度の精度 (32 または 16)。16 にすると、深度を持つレコードが 4 バイト小さくなる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_COMPACT_RECORDS``", "0", "プリミティブのレコードを小さくする (0、1、2)。1 では深度とテクスチャ座標の勾配を 16 ビットで格納し、2 ではさらにヘッダのエッジの傾きも 16 ビットにする。デモシーンの三角形バッファは、レベル 1 で 7～13%、レベル 2 で 17～19% 小さくなり、フレームレートは 1～4% 下がる (``gfx3d.cpp`` のみ、:doc:`../gfx3d/concepts`)"
   "``SHAPOGFX3D_TEXTURE``", "1", "0 でテクスチャマッピングと環境マッピングを取り除く (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_GOURAUD``", "1", "0 でフラットシェーディングになる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_BLEND``", "1", "0 で半透明を取り除き、すべてを不透明で描画する (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_LINES`` / ``SHAPOGFX3D_POINTS``", "1", "0 で線 / 点のプリミティブを取り除く (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_FIXED_POINT``", "0", "1 で、頂点ステージとプリミティブのセットアップを固定小数点で行う。FPU のないコア向け。API は浮動小数点のままだが、頂点シェーダーの数値型 (``scalar``) だけは 16.16 固定小数点になる。そのため、**頂点シェーダーを使うアプリケーションは同じ値でコンパイルする必要がある** (CMake と ESP-IDF では値が伝わる。食い違うとリンクできない。:doc:`../gfx3d/shader`)"
   "``SHAPOGFX3D_ENV_MAP_DISC``", "0", "**非推奨 (削除予定)。** 1 で、バージョン 1.31 以前の投影法の環境マップを使う (:ref:`env-map-migration`)。アプリケーションも同じ値でコンパイルする必要がある (CMake と ESP-IDF では値が伝わる)"
   "``SHAPOGFX3D_SHADER``", "0", "1 でカスタムシェーダーを有効にする (:doc:`../gfx3d/shader`)。0 では ``Material::shader`` は無視される (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_FOG``", "0", "1 でフォグを有効にする (:doc:`../gfx3d/depth`)。0 では ``enableFog()`` / ``enableFogExp()`` は何もしない (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_DEPTH_OUTPUT``", "0", "1 で、``render()`` とストリーム描画が各ピクセルの深度を書き出せるようになる (:doc:`../gfx3d/depth`)。0 では ``DepthOutput`` と ``StreamConfig::depth`` は無視される (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_DEPTH_MAP``", "0", "1 で、シーンの構築中に描画する、シャドウマップ用の深度マップを有効にする (:doc:`../gfx3d/depth`)。0 では ``beginDepthMap()`` は何もしない (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_INTERSECT``", "0", "1 で、互いに貫通する面を交線で分割する。速度は多少低下する (:doc:`../gfx3d/concepts` の「ポリゴンの交差」を参照)。0 では、交わる部分の境界がギザギザになる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_SKIN``", "0", "1 でスキニングを有効にする。``VertexBuffer::weights`` を持つ頂点バッファが、``setSkin()`` のジョイント行列で動く (:doc:`../gfx3d/rig`)。0 ではどちらも無視され、スキンメッシュはバインドポーズで描画される (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_SKIN_JOINTS``", "64", "``setSkin()`` のジョイント行列のうち、使用する数 (1～256)。固定小数点ビルドでは、変換後の行列を 1 つあたり 48 バイトでアリーナに保持する (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_RIG``", "1", "0 で 3D シーンのキーフレームアニメーション (``gfx3d/rig.hpp``) を取り除く。``rig::Instance::init()`` は false を返し、ほかは何もしない (``rig.cpp`` のみ)"
   "``SHAPOGFX3D_STACK_DEPTH``", "16", "行列スタックの深さ (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_VCACHE_SIZE``", "64", "頂点キャッシュのエントリ数 (2 のべき乗。``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_LAYER_MAX``", "8", "1 つのシーンが持てるレイヤーの数 (1～128。``gfx3d.cpp`` のみ)"

``gfx3d.cpp`` / ``src/gfx2d`` だけに影響するマクロは、公開されている型を変えません。そのため、翻訳単位の間で値が異なっていても問題は起きません。
2D の機能を無効にしても、関数は残ります (何もしなくなるだけです)。そのため、同じアプリケーションコードを変更せずにコンパイルできます。
機能を無効にすると、そのコードと作業メモリが減り、同じアリーナにより多くの形状を格納できます (:doc:`../gfx3d/concepts` の「オプション機能」を参照)。

3D レンダラの出力フォーマットが 1 つ増えるごとに、ピクセルループのコードが約 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) 増えます。
このため、``RGB565`` (ネイティブのバイト順) はデフォルトで無効です。
``SHAPOGFX_FORMAT_RGB565=1`` にして使い、``RGB565_SWAPPED`` を使わない場合は、``SHAPOGFX_FORMAT_RGB565_SWAPPED=0`` を設定してください。

フォーマットのマクロと ``SHAPOGFX_COORD_BITS`` は、ヘッダをインクルードするすべての翻訳単位で同じ値にする必要があります (CMake のオプションとして与えた ``SHAPOGFX_COORD_BITS`` は、ライブラリを使う側にも伝わります)。

バージョン
================================================================================

ライブラリのバージョンは ``include/shapoco/gfx2d/version.hpp`` で定義されています。``config.hpp`` を通じて、``gfx2d.hpp`` と ``gfx3d.hpp`` のどちらからも参照できます。
2D と 3D は、共通のバージョン番号で一緒にリリースされます。

.. csv-table::
   :header: "名前", "内容"

   "``SHAPOGFX_VERSION_MAJOR`` / ``_MINOR`` / ``_PATCH``", "バージョンの各要素"
   "``SHAPOGFX_VERSION_STRING``", "``major.minor.patch`` 形式の文字列リテラル (例: ``""1.0.0""``)"
   "``SHAPOGFX_VERSION``", "``#if`` での比較に使う、1 つの整数 ``0x00MMmmpp``。``SHAPOGFX_MAKE_VERSION(major, minor, patch)`` で同じ形式の値を作れる"
   "``shapoco::gfx::VERSION_MAJOR`` / ``VERSION_MINOR`` / ``VERSION_PATCH`` / ``VERSION`` / ``VERSION_STRING``", "上記と同じ値の ``constexpr`` 定数"

.. code-block:: cpp

   #if SHAPOGFX_VERSION < SHAPOGFX_MAKE_VERSION(1, 0, 0)
   #error "ShapoGFX 1.0.0 or later is required"
   #endif
   printf("ShapoGFX %s\n", shapoco::gfx::VERSION_STRING);

``library.json`` の ``version`` も同じ番号です。各リリースには、git で ``v<version>`` のタグを付けています。

プラットフォーム別の設定
================================================================================

ライブラリはアーキテクチャに依存しませんが、ターゲットごとに次の設定が適しています (クロスコンパイルとホスト上での検証に基づくもので、実機では確認していません)。

.. csv-table::
   :header: "ターゲット", "推奨設定"

   "RP2350 (Cortex-M33 + FPU)", "デフォルトの浮動小数点ビルド。``hardware_interp`` が使える場合、``SHAPOGFX3D_RP2_INTERP`` と ``SHAPOGFX2D_RP2_INTERP`` はデフォルトで有効 (後者は、幅 16 / 32 / 64 などストライドが 2 のべき乗のスプライトを回転・拡大縮小するときに効果がある)。``SHAPOGFX3D_HOT_ATTR`` と ``SHAPOGFX3D_HOT_INSTANTIATE=1`` でラスタライズ側を RAM に置き、``Config::renderContexts = 2`` で 2 コア描画を行う。RISC-V (Hazard3) モードでは FPU がないため、``SHAPOGFX3D_FIXED_POINT=1`` を使う"
   "RP2040 (Cortex-M0+、FPU なし)", "``SHAPOGFX3D_FIXED_POINT=1``、ラスタライズ側を RAM に配置、2 コア描画。XIP フラッシュ上のテクスチャは 16 KB のキャッシュをコードと奪い合うので、小さくてよく使うテクスチャは RAM にコピーする。使わない 16 ビットの出力フォーマットは無効にする (RAM 上のコードを約 20 KB 節約できる)。メモリや速度が足りない場合は、``SHAPOGFX3D_DEPTH_BITS=16`` と ``SHAPOGFX3D_GOURAUD_STEP=4``"
   "ESP32-S3 (Xtensa LX7 + FPU)", "浮動小数点ビルド。アリーナは PSRAM ではなく内蔵 SRAM に置く。``RGB565`` に描画して ``esp_lcd`` 側でバイトスワップし、レンダリングコンテキストを 2 つ使って 2 コアで描画する (各コアに固定したタスクから)。``SHAPOGFX_PIE`` (デフォルトで有効) により、描画先が RGB565 系の場合の行処理が SIMD でベクトル化される"
   "ESP32-P4 (RISC-V + FPU、2 コア)", "S3 と同じ (``SHAPOGFX_PIE`` も含む)。アリーナは内蔵メモリ (L2MEM) に置く。大きな 2D の転送や塗りつぶしは、アプリケーション側で PPA / 2D-DMA に任せられる (3D レンダラからは使えない)"

最小のサンプル: 2D
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/gfx2d.hpp"
   #include "shapoco/gfx2d/fonts.hpp"

   namespace g2 = shapoco::gfx2d;

   static uint16_t fb[320 * 240];  // RGB565_SWAPPED のフレームバッファ
   static const g2::Surface screen = {g2::PixelFormat::RGB565_SWAPPED, 320, 240, 320 * 2, fb};

   void draw() {
     g2::Graphics2D g(screen);
     g.clear(g2::makeColor(20, 24, 40));
     g.fillRoundRect(20, 20, 200, 100, 12, g2::makeColor(255, 255, 255, 40));  // 半透明
     g.drawCircle(260, 120, 40, g2::Colors::CYAN);
     g.setFont(&g2::ShapoSansP_s12c09a01w02);
     g.setTextColor(g2::Colors::WHITE);
     g.drawString(32, 32, "Hello, ShapoGFX");
     // ... fb をディスプレイに転送する ...
   }

最小のサンプル: 3D
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx3d/gfx3d.hpp"

   namespace g2 = shapoco::gfx2d;
   namespace g3 = shapoco::gfx3d;

   static uint8_t arena[64 * 1024];   // 3D レンダラの作業メモリ
   static uint16_t band[320 * 40];    // 40 行分の転送バッファ (RGB565_SWAPPED)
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
     g3d.lookAt({0, 2, 5}, {0, 0, 0});          // カメラ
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
       g3d.render(0, y, 320, 40, bandSurface);  // 画面の領域 -> band の (0, 0)
       // ... band をディスプレイの (0, y) に転送する ...
     }
     g3d.endRender();
   }

3D シーンの構築 (``beginScene()`` から ``endScene()`` まで) で頂点処理までをすべて行い、``render()`` で領域ごとにラスタライズします。
これにより、フレームバッファなしで帯ごとに転送できます。詳しくは :doc:`../gfx3d/concepts` を参照してください。

ツールとドキュメントの依存パッケージ
================================================================================

.. code-block:: sh

   python3 -m pip install -r requirements.txt

これで、``bin/requirements.txt`` のパッケージ (Pillow、numpy、pygltflib) と Sphinx 関連のパッケージがインストールされます。
``bin/`` のツールには依存関係がインラインで宣言されている (PEP 723) ので、``uv run bin/img2cpp ...`` のように実行することもできます。
