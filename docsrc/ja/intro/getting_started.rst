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

``SHAPOGFX_PIE`` (これらのチップではデフォルトで有効) は、チップの SIMD 命令を使います。使用する ESP-IDF が、これらの命令に対応している必要があります。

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

``SHAPOGFX_PIE`` を有効にした ESP32-P4 では、描画するタスクのスタックの置き場所に注意が必要です。
スタックが内蔵 SRAM か PSRAM にあれば動作しますが、LP SRAM (``0x5010xxxx``) にあるとフォルトが発生します。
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

オプションはすべて、コンパイラに与えるマクロです。
ほとんどのオプションはライブラリ自身のソースにだけ影響するため、アプリケーションを同じ値でコンパイルする必要はありません。
例外には「全体で同じ値」と記しています。これらは、ヘッダをインクルードするすべての翻訳単位で同じ値にする必要があります。
CMake のオプションと ESP-IDF では、ライブラリを使う側のコードにも値が伝わります。

機能を無効にすると、コードと作業メモリが減ります。
無効にした機能の関数は、何もしない関数として残るため、同じアプリケーションコードを変更せずにコンパイルできます (:doc:`../gfx3d/concepts` の「オプション機能」を参照)。

2D と 3D に共通のオプション
--------------------------------------------------------------------------------

``SHAPOGFX_FORMAT_GRAY1`` / ``SHAPOGFX_FORMAT_RGB444`` / ``SHAPOGFX_FORMAT_ARGB4444`` / ``SHAPOGFX_FORMAT_RGB565_SWAPPED`` (デフォルト: 1)
   0 で、そのピクセルフォーマットのコードが取り除かれます。無効にしたフォーマットの Surface と Texture は無視されます。全体で同じ値。

``SHAPOGFX_FORMAT_RGB565`` (デフォルト: 0)
   1 で、ネイティブのバイト順の RGB565 が有効になります。全体で同じ値。
   3D レンダラの出力フォーマットが 1 つ増えるごとに、コードが約 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) 増えます。そのため、``RGB565_SWAPPED`` を使わない場合は ``SHAPOGFX_FORMAT_RGB565_SWAPPED=0`` も設定してください。

``SHAPOGFX_COORD_BITS`` (デフォルト: 11)
   画面座標と Surface の幅・高さのビット数 (1～15) です。全体で同じ値。
   ``2^bits - 1`` ピクセル (デフォルトでは 2047) より大きい Surface は 2D の描画先として拒否され、3D の ``init()`` は失敗します。

``SHAPOGFX_PIE`` (デフォルト: ESP32-S3 / ESP32-P4 では 1、それ以外は 0)
   1 で、RGB565 / RGB565\_SWAPPED への描画にチップの SIMD 命令 (PIE) が使われます。塗りつぶし、ブレンド、ARGB4444 のスプライト、テキスト、3D のテクスチャが対象で、1 ピクセルあたりのサイクル数が 1/3～1/7 になります。
   割り込みハンドラからの描画には使えません。また、描画タスクのスタックを ESP32-P4 の LP SRAM に置いてはいけません (上の「ESP-IDF のバージョンと描画タスクのメモリ」を参照)。

2D のオプション
--------------------------------------------------------------------------------

``SHAPOGFX2D_TRANSFORM`` (デフォルト: 1)
   0 で変換行列が取り除かれます。``setTransform()`` などは何もしなくなります。

``SHAPOGFX2D_BLEND`` (デフォルト: 1)
   0 で、``ALPHA`` 以外のブレンドモードと不透明度が取り除かれます。``setBlend()`` は何もしなくなります。

``SHAPOGFX2D_COLOR_KEY`` (デフォルト: 1)
   0 で ``drawImage()`` のカラーキーが取り除かれます。``setColorKey()`` は何もしなくなります。

``SHAPOGFX2D_ANTIALIAS`` (デフォルト: 1)
   0 で、ベクター描画と塗りつぶしのアンチエイリアスが取り除かれ、``setAntialias()`` の設定にかかわらずアンチエイリアスなしで描画されます。

``SHAPOGFX2D_RIG`` (デフォルト: 1)
   0 でスケルタルアニメーション (``rig.hpp``) が取り除かれます。``rig::Instance::init()`` は false を返します。

``SHAPOGFX2D_LVGL_FONT`` / ``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` / ``SHAPOGFX2D_TEXT_EFFECT`` / ``SHAPOGFX2D_UNICODE`` (デフォルト: 1)
   テキストに関するオプションです。:doc:`../gfx2d/fonts` を参照してください。

``SHAPOGFX2D_STACK_DEPTH`` (デフォルト: 16)
   ステートスタックの深さです。

``SHAPOGFX2D_FIXED_POINT`` (デフォルト: FPU があれば 0、なければ 1)
   1 で、変換を伴う画像の準備と ``rig`` の行列計算が、浮動小数点ではなく固定小数点で行われます。FPU のないコアでは速くなり、FPU のあるコアでは遅くなります。テクセルの境界にあるピクセルは、隣の色になることがあります。

3D レンダラの機能のオプション
--------------------------------------------------------------------------------

``SHAPOGFX3D_TEXTURE`` (デフォルト: 1)
   0 でテクスチャマッピングと環境マッピングが取り除かれます。

``SHAPOGFX3D_GOURAUD`` (デフォルト: 1)
   0 でフラットシェーディングになります。

``SHAPOGFX3D_BLEND`` (デフォルト: 1)
   0 で半透明が取り除かれ、すべてが不透明で描画されます。

``SHAPOGFX3D_LINES`` / ``SHAPOGFX3D_POINTS`` (デフォルト: 1)
   0 で線 / 点のプリミティブが取り除かれます。

``SHAPOGFX3D_RIG`` (デフォルト: 1)
   0 でキーフレームアニメーション (``gfx3d/rig.hpp``) が取り除かれます。``rig::Instance::init()`` は false を返します。

``SHAPOGFX3D_SHADER`` (デフォルト: 0)
   1 でカスタムシェーダーが有効になります (:doc:`../gfx3d/shader`)。0 では ``Material::shader`` は無視されます。

``SHAPOGFX3D_FOG`` (デフォルト: 0)
   1 でフォグが有効になります (:doc:`../gfx3d/depth`)。

``SHAPOGFX3D_DEPTH_OUTPUT`` (デフォルト: 0)
   1 で、``render()`` とストリーム描画が各ピクセルの深度を書き出せるようになります (:doc:`../gfx3d/depth`)。0 では ``DepthOutput`` と ``StreamConfig::depth`` は無視されます。

``SHAPOGFX3D_DEPTH_MAP`` (デフォルト: 0)
   1 でシャドウマップ用の深度マップが有効になります (:doc:`../gfx3d/depth`)。0 では ``beginDepthMap()`` は何もしません。

``SHAPOGFX3D_INTERSECT`` (デフォルト: 0)
   1 で、互いに貫通する面が交線で分割されます。速度は多少低下します (:doc:`../gfx3d/concepts` の「ポリゴンの交差」を参照)。0 では、交わる部分の境界がギザギザになります。

``SHAPOGFX3D_SKIN`` (デフォルト: 0)
   1 でスキニングが有効になります (:doc:`../gfx3d/rig`)。0 では、スキンメッシュはバインドポーズで描画されます。

``SHAPOGFX3D_ENV_MAP_DISC`` (デフォルト: 0)
   **非推奨 (削除予定)。** 1 で、バージョン 1.31 以前の投影法の環境マップが使われます (:ref:`env-map-migration`)。全体で同じ値。

3D レンダラの画質、速度、メモリのオプション
--------------------------------------------------------------------------------

``SHAPOGFX3D_FIXED_POINT`` (デフォルト: 0)
   1 で、頂点の処理が固定小数点で行われます。FPU のないコア向けです。API は浮動小数点のままですが、頂点シェーダーの数値型 (``scalar``) だけは 16.16 固定小数点になります。
   **頂点シェーダーを使うアプリケーションは、同じ値でコンパイルする必要があります。** 食い違うとリンクできません (:doc:`../gfx3d/shader`)。

``SHAPOGFX3D_CORRECT_PERSPECTIVE`` (デフォルト: 1)
   テクスチャ座標のパースペクティブ補正レベル (0～2) です (:doc:`../gfx3d/concepts` の「パースペクティブ補正」を参照)。

``SHAPOGFX3D_PERSPECTIVE_STEP`` (デフォルト: 16)
   レベル 2 でテクスチャ座標が正確に計算される間隔です (ピクセル数、2 のべき乗)。

``SHAPOGFX3D_GOURAUD_STEP`` (デフォルト: 1、RP2040 / RP2350 では 4)
   スムーズシェーディングされたテクスチャ付きの面で、テクスチャに乗算される頂点カラーが更新される間隔です (ピクセル数、16 以下の 2 のべき乗)。大きくすると、テクスチャ付きのピクセルが少し速くなり、色の変化は粗くなります。

``SHAPOGFX3D_DEPTH_BITS`` (デフォルト: 32)
   深度の精度 (32 または 16) です。16 にすると、深度を持つプリミティブ 1 つにつき 4 バイト節約できます。

``SHAPOGFX3D_COMPACT_RECORDS`` (デフォルト: 0)
   1 または 2 で、アリーナに格納されるプリミティブが小さくなります。デモシーンでは、レベル 1 で 7～13%、レベル 2 で 17～19% 小さくなり、フレームレートは 1～4% 下がりました (:doc:`../gfx3d/concepts`)。

``SHAPOGFX3D_SKIN_JOINTS`` (デフォルト: 64)
   ``setSkin()`` のジョイント行列のうち、使われる数 (1～256) です。``SHAPOGFX3D_FIXED_POINT=1`` では、1 つあたり 48 バイトのアリーナを使います。

``SHAPOGFX3D_LAYER_MAX`` (デフォルト: 8)
   1 つのシーンが持てるレイヤーの数 (1～128) です。

``SHAPOGFX3D_STACK_DEPTH`` (デフォルト: 16)
   行列スタックの深さです。

``SHAPOGFX3D_VCACHE_SIZE`` (デフォルト: 64)
   頂点キャッシュのエントリ数 (2 のべき乗) です。影響するのは速度とアリーナの使用量だけです。

自動的に選ばれるオプション
--------------------------------------------------------------------------------

ターゲットに応じて自動的に決まり、設定が必要になることはほとんどありません。どちらの値でも、描画結果はほぼ同じです。0 または 1 を与えると、自動判定を上書きできます。

``SHAPOGFX2D_RP2_INTERP`` / ``SHAPOGFX3D_RP2_INTERP`` (デフォルト: Pico SDK を使う RP2040 / RP2350 では 1、それ以外は 0)
   16 ビットの画像とテクスチャの描画に、チップの補間器が使われます。``hardware_interp`` のリンクが必要です。2D では、ストライドが 2 のべき乗の画像を回転またはせん断して描画する場合に使われます。

``SHAPOGFX2D_FPU_SQRT`` (デフォルト: FPU があれば 1、なければ 0)
   楕円の描画に FPU が使われます。

``SHAPOGFX_ARCH_SPLIT_MUL64`` (デフォルト: Cortex-M0/M0+ と ESP8266 では 1、それ以外は 0)
   64 ビットの積を求める命令がないコアで、計算を速くします。

``SHAPOGFX_ARCH_WORD_LOADS`` (デフォルト: ESP8266 では 1、それ以外は 0)
   フラッシュからの 8 / 16 ビットのロードが遅いコアで、フラッシュ上の画像とフォントの読み出しを速くします。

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

ライブラリはアーキテクチャに依存しませんが、ターゲットごとに次の設定が適しています。効果については :doc:`../performance_tuning` を参照してください。

RP2350 (Cortex-M33 + FPU)
--------------------------------------------------------------------------------

- デフォルトの浮動小数点ビルドを使います。RISC-V (Hazard3) モードでは FPU がないため、``SHAPOGFX3D_FIXED_POINT=1`` を使います。
- ``SHAPOGFX3D_HOT_ATTR`` と ``SHAPOGFX3D_HOT_INSTANTIATE=1`` で、ラスタライズ側を RAM に置きます。
- ``Config::renderContexts = 2`` で 2 コア描画を行います。
- ``hardware_interp`` をリンクして、補間器を使えるようにします。2D では、幅 16 / 32 / 64 などストライドが 2 のべき乗のスプライトを回転・拡大縮小するときに効果があります。

RP2040 (Cortex-M0+、FPU なし)
--------------------------------------------------------------------------------

- ``SHAPOGFX3D_FIXED_POINT=1`` を使い、ラスタライズ側を RAM に置き、2 コア描画を行います。
- フラッシュ上のテクスチャは 16 KB のキャッシュをコードと奪い合うので、小さくてよく使うテクスチャは RAM にコピーします。
- 使わない 16 ビットの出力フォーマットは無効にします (RAM 上のコードを約 20 KB 節約できます)。
- メモリや速度が足りない場合は、``SHAPOGFX3D_DEPTH_BITS=16`` と ``SHAPOGFX3D_GOURAUD_STEP=4`` を使います。

ESP32-S3 (Xtensa LX7 + FPU)
--------------------------------------------------------------------------------

- デフォルトの浮動小数点ビルドを、``SHAPOGFX_PIE`` (デフォルトで有効) とともに使います。
- アリーナは PSRAM ではなく内蔵 SRAM に置きます。
- レンダリングコンテキストを 2 つ使い、各コアに固定したタスクから 2 コアで描画します。
- ``esp_lcd`` がバイトスワップを行う場合は、``RGB565`` に描画します。

ESP32-P4 (RISC-V + FPU、2 コア)
--------------------------------------------------------------------------------

- ESP32-S3 と同じ設定を使います。
- 大きな 2D の転送や塗りつぶしは、アプリケーション側で PPA / 2D-DMA に任せられます (3D レンダラからは使えません)。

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

``beginScene()`` から ``endScene()`` までで構築したシーンが、``render()`` で領域ごとに描画されます。
これにより、フレームバッファなしで帯ごとに転送できます。詳しくは :doc:`../gfx3d/concepts` を参照してください。

ツールとドキュメントの依存パッケージ
================================================================================

.. code-block:: sh

   python3 -m pip install -r requirements.txt

これで、``bin/requirements.txt`` のパッケージ (Pillow、numpy、pygltflib) と Sphinx 関連のパッケージがインストールされます。
``bin/`` のツールには依存関係がインラインで宣言されている (PEP 723) ので、``uv run bin/img2cpp ...`` のように実行することもできます。
