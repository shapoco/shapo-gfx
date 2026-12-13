導入
################################################################################

必要なもの
================================================================================

- **C++17 対応コンパイラ** (GCC、Clang、Emscripten で確認)。
  ライブラリのソースだけでなく、ヘッダをインクルードする利用側のコードも C++17 でコンパイルしてください。
- ビルドに CMake 3.13 以降を使う場合は CMake。使わなくても構いません。
- ツール (``bin/``) とドキュメント生成には Python 3 と ``requirements.txt`` の依存パッケージ。

インストール
================================================================================

リポジトリを一度 clone し、環境変数 ``SHAPOGFX_PATH`` でその場所を指すのが標準的な使い方です。
ビルドファイルからはパスを直接書かず、CMake と ESP-IDF では ``$ENV{SHAPOGFX_PATH}``、PlatformIO では
``${sysenv.SHAPOGFX_PATH}`` としてこの変数を参照します。

1. ``${HOME}/sgfx/`` を作成し、そこに移動します。

   .. code-block:: sh

      mkdir -p ${HOME}/sgfx
      cd ${HOME}/sgfx

2. リポジトリを clone します。

   .. code-block:: sh

      git clone https://github.com/shapoco/shapo-gfx.git

3. 環境変数 ``SHAPOGFX_PATH`` に ``${HOME}/sgfx/shapo-gfx`` を設定します。
   新しいシェルでも有効にするには ``~/.bashrc`` (使っているシェルの設定ファイル) にも同じ行を追加してください。

   .. code-block:: sh

      export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx
      echo 'export SHAPOGFX_PATH=${HOME}/sgfx/shapo-gfx' >> ~/.bashrc

CMake で使う
================================================================================

自分のプロジェクトから ``add_subdirectory`` で取り込み、ターゲット ``shapoco::gfx`` にリンクします。
Pico SDK のプロジェクトでも同じです。

.. code-block:: cmake

   add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)
   target_link_libraries(your_target PRIVATE shapoco::gfx)

ライブラリ単体でビルドしてサンプルとテストを実行するには次のようにします。

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ./build/example/wasm/demo2d/demo2d out2d.ppm   # 1 フレームを PPM に書き出す
   ./build/example/wasm/demo3d/demo3d out3d.ppm
   ctest --test-dir build --output-on-failure

.. csv-table:: CMake オプション
   :header: "オプション", "既定値", "説明"

   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "空 (ライブラリ既定の 1)", "透視補正レベル 0 / 1 / 2 (:doc:`../gfx3d/concepts` 参照)"
   "``SHAPOGFX_BUILD_EXAMPLES``", "トップレベル時 ON", "ネイティブ版サンプルをビルドする"
   "``SHAPOGFX_BUILD_TESTS``", "トップレベル時 ON", "テストをビルドする"

ESP-IDF で使う
================================================================================

リポジトリはそのまま ESP-IDF のコンポーネントになっています。コンポーネント名はディレクトリ名の ``shapo-gfx`` です。
プロジェクトの ``CMakeLists.txt`` でコンポーネントのディレクトリに加えます。

.. code-block:: cmake

   cmake_minimum_required(VERSION 3.16)
   set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})
   include($ENV{IDF_PATH}/tools/cmake/project.cmake)
   project(your_project)

ローカルに clone せずに使う場合は、代わりに ``main/idf_component.yml`` の依存関係に加えます。
初回ビルド時に ``managed_components/shapo-gfx/`` へダウンロードされます。

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       git: https://github.com/shapoco/shapo-gfx.git
       version: v1.6.0    # タグ、ブランチまたはコミット

どちらの場合も、ShapoGFX を使うコンポーネントの ``REQUIRES`` に指定します。

.. code-block:: cmake

   idf_component_register(SRCS "app_main.cpp" REQUIRES shapo-gfx)

コンパイル時オプションは ``idf.py menuconfig`` の「ShapoGFX」で設定します。シンボル名はマクロ名に ``CONFIG_`` を
付けたもので、``sdkconfig.defaults`` には次のように書きます。ピクセルフォーマットと ``SHAPOGFX_COORD_BITS`` は
``REQUIRES`` したコンポーネントにも同じ値が渡るので、翻訳単位の間で食い違うことはありません。

.. code-block:: kconfig

   CONFIG_SHAPOGFX_FORMAT_GRAY1=n
   CONFIG_SHAPOGFX_FORMAT_RGB444=n

``SHAPOGFX3D_DEPTH_BITS`` は ``CONFIG_SHAPOGFX3D_DEPTH_BITS_32`` / ``_16``、``SHAPOGFX2D_FPU_SQRT`` は
``CONFIG_SHAPOGFX2D_FPU_SQRT_AUTO`` / ``_ON`` / ``_OFF``、``SHAPOGFX2D_FIXED_POINT`` は
``CONFIG_SHAPOGFX2D_FIXED_POINT_AUTO`` / ``_ON`` / ``_OFF`` から選びます。

clone したリポジトリを ``idf_component.yml`` から参照することもできます。

.. code-block:: yaml

   dependencies:
     shapo-gfx:
       path: ${SHAPOGFX_PATH}

.. note::

   ``EXTRA_COMPONENT_DIRS`` や ``idf_component.yml`` の ``path:`` で参照した場合、コンポーネント名は clone した
   ディレクトリの名前になります。``idf_component.yml`` のキーと ``REQUIRES`` は必ずその名前 (標準の配置では
   ``shapo-gfx``) にしてください。キーが違うと ``Failed to resolve component`` のエラーになります。

PlatformIO で使う
================================================================================

リポジトリのルートに ``library.json`` があるので、PlatformIO のライブラリとしてそのまま利用できます。

.. code-block:: ini

   [env:my_board]
   platform = espressif32
   board = seeed_xiao_esp32s3
   framework = arduino
   lib_deps = symlink://${sysenv.SHAPOGFX_PATH}
   ; ヘッダが C++17 を要求する。多くのコアは既定が gnu++11 のため上書きする
   build_unflags = -std=gnu++11
   build_flags = -std=gnu++17

``lib_deps`` には GitHub の URL (``https://github.com/shapoco/shapo-gfx.git``、ブランチやタグは ``...git#v0.1.0``)
や相対パス (``symlink://../shapo-gfx``) も指定できます。

``build_unflags`` / ``build_flags`` は **利用側のコード** のためのものです。
ライブラリ自身のソースは ``library.json`` が ``-std=gnu++17`` を指定するので、これがなくてもビルドできますが、
ヘッダをインクルードする側のコードは C++17 でコンパイルする必要があります
(C++17 未満の場合は ``config.hpp`` が分かりやすいエラーメッセージを出します)。
既定の規格はコアによって異なるため、``build_unflags`` には ``-std=gnu++11 -std=gnu++14`` のように
複数列挙しても構いません (存在しないフラグは無視されます)。

ピクセルフォーマットの無効化などのコンパイル時オプションも ``build_flags`` に書きます。

.. code-block:: ini

   build_flags =
       -std=gnu++17
       -D SHAPOGFX_FORMAT_GRAY1=0
       -D SHAPOGFX_FORMAT_RGB444=0

CMake も PlatformIO も使わない
================================================================================

``include/`` をインクルードパスに加え、``src/gfx2d/*.cpp``、``src/gfx2d/font/*.cpp`` (同梱 LVGL フォント)、``src/gfx3d/*.cpp`` を C++17 でコンパイルします。
コンパイル時オプションは全て単純なマクロです。

コンパイル時オプション
================================================================================

.. csv-table::
   :header: "マクロ", "既定値", "効果"

   "``SHAPOGFX_FORMAT_GRAY1`` / ``SHAPOGFX_FORMAT_RGB444`` / ``SHAPOGFX_FORMAT_ARGB4444`` / ``SHAPOGFX_FORMAT_RGB565_SWAPPED``", "1", "0 にするとそのピクセルフォーマットのコードを 2D・3D 両方から除去する。無効化したフォーマットの Surface / Texture は無視される"
   "``SHAPOGFX_FORMAT_RGB565``", "0", "1 でネイティブバイト順の RGB565 を有効にする"
   "``SHAPOGFX3D_CORRECT_PERSPECTIVE``", "1", "テクスチャ座標の透視補正レベル (``gfx3d.cpp`` のコンパイルにのみ影響)"
   "``SHAPOGFX3D_PERSPECTIVE_STEP``", "16", "レベル 2 でテクスチャ座標を正確に求める間隔 (ピクセル、2 の冪。``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_GOURAUD_STEP``", "1 (RP2040 / RP2350 では 4)", "テクスチャ付き・グーロー補間の線分で、テクセルに乗じる頂点色を更新する間隔 (ピクセル、16 以下の 2 の冪)。4 にするとテクスチャ付きピクセルの処理が少し軽くなり、色は 4 ピクセル単位で一定になる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX_COORD_BITS``", "11", "スクリーン座標と Surface の幅・高さのビット数 (1〜15)。``2^bits - 1`` ピクセルを超える Surface は 2D の描画先として拒否され、3D の ``init()`` は失敗する。全翻訳単位で同じ値にすること"
   "``SHAPOGFX3D_RP2_INTERP``", "RP2 で 1、他は 0", "RP2040 / RP2350 (Pico SDK) で 16 ビットテクセルの参照とグーロー補間の色の歩進に SIO interpolator (``interp0`` / ``interp1``) を使う。RP2 と判定され (``PICO_RP2040`` / ``PICO_RP2350``)、``hardware/interp.h`` が見えるとき既定で有効。``hardware_interp`` のリンクが必要。0 で無効 (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX2D_RP2_INTERP``", "RP2 で 1、他は 0", "RP2040 / RP2350 (Pico SDK) で、回転・せん断した ``drawImage()`` のうちストライドが 2 の冪の 16 ビット画像のピクセル参照に SIO interpolator (``interp0``) を使う。判定は ``SHAPOGFX3D_RP2_INTERP`` と同じ。``hardware_interp`` のリンクが必要。0 で無効 (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_FPU_SQRT``", "FPU があれば 1、他は 0", "軸に平行な楕円の各行の幅を求める整数平方根を FPU の ``sqrtf()`` から始めて正確な床に補正する (結果は純整数の平方根と同じで、FPU のないコアはそちらを使う)。コンパイラの FPU 判定 (``__ARM_FP``、``__riscv_flen``、ESP32-S3 / P4、x86、AArch64、WebAssembly) で決まり、0 か 1 で上書きできる (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_FIXED_POINT``", "FPU があれば 0、他は 1", "1 で、変換付きの ``drawImage()`` / ``drawSilhouette()`` の画像ごとの準備 (逆行列、バウンディングボックス、多角形の境界) と ``rig::Instance`` の行列計算を float ではなく固定小数点で行う。float がライブラリ呼び出しになる FPU のないコア向け (Cortex-M3 でリグ主体の 1 フレームの命令数が約 0.7 倍)。FPU のあるコアでは float のほうが短い。判定は ``SHAPOGFX2D_FPU_SQRT`` と同じで、0 / 1 で上書きできる。テクセルの境界上のピクセルが隣の色になることがある (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_TRANSFORM``", "1", "0 で 2D の変換行列を除去する。``setTransform()`` などは何もせず、常に単位行列になる (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_BLEND``", "1", "0 で 2D のブレンドモード (``ALPHA`` 以外) と不透明度を除去する。``setBlend()`` は何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_COLOR_KEY``", "1", "0 で ``drawImage()`` のカラーキーを除去する。``setColorKey()`` は何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_STACK_DEPTH``", "16", "2D のステートスタックの段数 (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_RIG``", "1", "0 でボーンアニメーション (``rig.hpp``) を除去する。``rig::Instance::init()`` は false を返し、他は何もしない (``src/gfx2d`` のみ)"
   "``SHAPOGFX2D_ANTIALIAS``", "1", "0 でベクタ描画 (``fillPath()`` など) と面の塗りつぶしのアンチエイリアスを除去する。``setAntialias()`` に関係なく多角形と同じ描き方になる (``src/gfx2d`` のみ)"
   "``SHAPOGFX_ARCH_SPLIT_MUL64``", "Cortex-M0/M0+ と ESP8266 で 1、他は 0", "1 にすると 32x32→64 ビットの積をライブラリ呼び出しでなく 16x16 ビットの積 4 つで作る (乗算器が下位 32 ビットしか出さないコア向け。固定小数点の頂点段・セットアップ・透視補正除算)。結果は同じ"
   "``SHAPOGFX_PIE``", "ESP32-S3 / ESP32-P4 で 1、他は 0", "1 にすると、RGB565 / RGB565_SWAPPED のターゲットの行処理をチップの 128 ビット SIMD (PIE、``src/common/pie.hpp``) で行う: 単色の塗り・ブレンド・加算、アルファ付き Color の書き込み (グラデーション、アンチエイリアスの縁、LVGL フォント)、ARGB4444 スプライト (等倍・拡大縮小・変換付き)、1 ビットマスク (文字、``drawBitmap()``)、3D の 16 ビットテクスチャのスパン (不透明またはテクセルのアルファでブレンド。スムーズシェーディングの色は 8 ピクセルごと、``SHAPOGFX3D_GOURAUD_STEP`` 8 相当)。結果は同じで、ピクセルあたりのサイクルは 1/3〜1/7。割り込みハンドラからの描画には使えない。Kconfig では ``CONFIG_SHAPOGFX_PIE``"
   "``SHAPOGFX_ARCH_WORD_LOADS``", "ESP8266 で 1、他は 0", "1 にすると、拡大縮小・変換付きの ``drawImage()`` / ``drawSilhouette()`` の元画像の画素 (GRAY1 と 16 ビットのフォーマット) と、``drawBitmap()`` や文字のビットを、それを含む 4 バイト境界の 32 ビットワードで読む (定数データの 8 / 16 ビットのロードが遅いコア向け。ESP8266 は Flash 上のデータに対するそれを例外ハンドラでエミュレートする)。リトルエンディアンが前提。結果は同じ"
   "``SHAPOGFX3D_DEPTH_BITS``", "32", "レコードの深度の精度 (32 または 16)。16 で深度付きレコードが 4 バイト小さくなる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_TEXTURE``", "1", "0 でテクスチャ/環境マッピングを除去 (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_GOURAUD``", "1", "0 でフラットシェーディングになる (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_BLEND``", "1", "0 で半透明を除去し、全て不透明に描く (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_LINES`` / ``SHAPOGFX3D_POINTS``", "1", "0 で線分 / 点のプリミティブを除去 (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_SHADER``", "0", "1 でカスタムシェーダー (:doc:`../gfx3d/shader`) を有効にする。0 では ``Material::shader`` を無視する (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_STACK_DEPTH``", "16", "行列スタックの段数 (``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_VCACHE_SIZE``", "64", "頂点キャッシュのエントリ数 (2 の冪。``gfx3d.cpp`` のみ)"
   "``SHAPOGFX3D_LAYER_MAX``", "8", "1 シーンに持てるレイヤ数 (1〜128。``gfx3d.cpp`` のみ)"

``gfx3d.cpp`` / ``src/gfx2d`` のみに影響するマクロは公開型を変えないので、翻訳単位ごとに食い違っても壊れません。
2D の機能を無効にした場合も、その関数は残り (何もしないだけ)、同じアプリケーションコードがそのままコンパイルできます。
機能を無効にするとそのコードと作業メモリが減り、同じアリーナにより多くの形状を保持できます
(:doc:`../gfx3d/concepts` の「省略できる機能」参照)。

3D レンダラの出力フォーマット 1 つにつき、ピクセルループが約 14 KB (Cortex-M33) / 20 KB (Cortex-M0+) 増えます。
このため ``RGB565`` (ネイティブ順) は既定で無効です。``SHAPOGFX_FORMAT_RGB565=1`` で使う場合、``RGB565_SWAPPED`` を使わないなら ``SHAPOGFX_FORMAT_RGB565_SWAPPED=0`` にしてください。

フォーマットのマクロと ``SHAPOGFX_COORD_BITS`` は、ヘッダを含む全ての翻訳単位で同じ値にしてください
(CMake のオプションで指定した ``SHAPOGFX_COORD_BITS`` はライブラリの利用側にも伝わります)。

バージョン
================================================================================

ライブラリのバージョンは ``include/shapoco/gfx2d/version.hpp`` で定義され、``config.hpp`` 経由で
``gfx2d.hpp`` / ``gfx3d.hpp`` のどちらからも見えます。2D と 3D は同時にリリースされ、番号は一つです。

.. csv-table::
   :header: "名前", "内容"

   "``SHAPOGFX_VERSION_MAJOR`` / ``_MINOR`` / ``_PATCH``", "バージョンの各成分"
   "``SHAPOGFX_VERSION_STRING``", "``major.minor.patch`` 形式の文字列リテラル (例: ``""1.0.0""``)"
   "``SHAPOGFX_VERSION``", "``#if`` で比較するための単一の整数 ``0x00MMmmpp``。``SHAPOGFX_MAKE_VERSION(major, minor, patch)`` で同じ形式の値を作れる"
   "``shapoco::gfx::VERSION_MAJOR`` / ``VERSION_MINOR`` / ``VERSION_PATCH`` / ``VERSION`` / ``VERSION_STRING``", "上記と同じ値の ``constexpr`` 定数"

.. code-block:: cpp

   #if SHAPOGFX_VERSION < SHAPOGFX_MAKE_VERSION(1, 0, 0)
   #error "ShapoGFX 1.0.0 or later is required"
   #endif
   printf("ShapoGFX %s\n", shapoco::gfx::VERSION_STRING);

``library.json`` の ``version`` も同じ番号で、リリースごとに git で ``v<version>`` のタグを打ちます。

プラットフォーム別の設定
================================================================================

ライブラリはアーキテクチャに依存しませんが、次の設定が各ターゲットに向いています
(クロスコンパイルとホストでの検証によるもので、実機では未確認です)。

.. csv-table::
   :header: "ターゲット", "推奨"

   "RP2350 (Cortex-M33 + FPU)", "既定の float ビルド。``SHAPOGFX3D_RP2_INTERP`` と ``SHAPOGFX2D_RP2_INTERP`` は ``hardware_interp`` があれば既定で有効 (回転・拡大するスプライトは幅 16 / 32 / 64 などストライドが 2 の冪になるようにすると後者が効く)。``SHAPOGFX3D_HOT_ATTR`` と ``SHAPOGFX3D_HOT_INSTANTIATE=1`` でラスタライズ側を RAM に置き、``Config::renderContexts = 2`` で 2 コア描画。RISC-V (Hazard3) モードでは FPU がないので ``SHAPOGFX3D_FIXED_POINT=1``"
   "RP2040 (Cortex-M0+、FPU なし)", "``SHAPOGFX3D_FIXED_POINT=1``、ラスタライズ側を RAM に、2 コア描画。XIP フラッシュ上のテクスチャはコードと 16 KB のキャッシュを奪い合うので、小さくよく使うテクスチャは RAM へコピーする。使わない 16 ビット出力フォーマットは無効化 (RAM 上のコードが約 20 KB 減る)。メモリや速度が足りなければ ``SHAPOGFX3D_DEPTH_BITS=16``、``SHAPOGFX3D_GOURAUD_STEP=4``"
   "ESP32-S3 (Xtensa LX7 + FPU)", "float ビルド。アリーナは PSRAM ではなく内部 SRAM に置く。``RGB565`` に描いて ``esp_lcd`` 側でバイトスワップし、2 つのレンダリングコンテキストで 2 コア描画 (各コアに固定したタスクから)。``SHAPOGFX_PIE`` (既定で有効) が RGB565 系ターゲットの行処理を SIMD 化する"
   "ESP32-P4 (RISC-V + FPU、2 コア)", "S3 と同様 (``SHAPOGFX_PIE`` も)。アリーナは内部メモリ (L2MEM) に。大きな 2D の転送や塗りはアプリ側で PPA / 2D-DMA に任せられる (3D レンダラでは使えない)"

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
     // ... fb をディスプレイへ転送 ...
   }

最小のサンプル: 3D
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx3d/gfx3d.hpp"

   namespace g2 = shapoco::gfx2d;
   namespace g3 = shapoco::gfx3d;

   static uint8_t arena[64 * 1024];   // 3D レンダラの作業メモリ
   static uint16_t band[320 * 40];    // 40 ライン分の転送バッファ (RGB565_SWAPPED)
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
       // ... band をディスプレイの (0, y) へ転送 ...
     }
     g3d.endRender();
   }

3D シーンの構築 (``beginScene()`` 〜 ``endScene()``) では頂点処理まで行い、``render()`` で領域ごとにラスタライズします。
そのためフレームバッファを持たずに帯状の転送が可能です。詳しくは :doc:`../gfx3d/concepts` を参照してください。

ツールとドキュメントの依存パッケージ
================================================================================

.. code-block:: sh

   python3 -m pip install -r requirements.txt

``bin/requirements.txt`` (Pillow, numpy, pygltflib) と Sphinx 関連が入ります。
``bin/`` のツールはインライン依存宣言 (PEP 723) を持つので ``uv run bin/img2cpp ...`` でも実行できます。
