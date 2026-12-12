サンプル
################################################################################

ブラウザで動くデモ
================================================================================

- `demo2d <../example/demo2d/>`__: ``Graphics2D`` の主な機能 (背景パターン、多角形の星、α と加算合成のスプライト、
  GRAY1 アイコン、RGB444 オフスクリーンの転送とカラーキー、拡大・鏡像・回転した画像と、一緒に回転する枠と文字、
  図形、円グラフ、クリップ、複数のフォントと変換行列による拡大)。``shapoco::gfx2d`` だけを使います。
- `demo3d <../example/demo3d/>`__: テクスチャ付きの床、環境マップのトーラス (``putTorus``)、不透明・半透明・加算合成のキューブ、
  glTF から生成した頂点カラーの風車 (``putScene`` と ``NodeVisitor``)。``Graphics2D`` で描いた背景の上に、
  背景クリアを無効にして 3D を重ねています。マウスドラッグ / 矢印キーで回転、ホイール / PageUp・PageDown でズームします。

- `demorig <../example/demorig/>`__: DragonBones のキャラクタ (``dbones2cpp`` で変換) を ``rig::Instance`` で動かします。
  キャラクタの背後では、アニメーション付き SVG (``assets/2d/pop_star.svg``、``svg2cpp`` で変換) の
  2 つのインスタンスが 1 秒ごとに交互に、ランダムな位置・大きさ・角度で弾けます。左下の (AA) ボタンで
  アンチエイリアス (ピクチャと面の塗りつぶし) を切り替えられます。
  24 fps のアニメーションを毎フレーム補間し、上下に揺れるキャラクタの周りを加算合成の矩形のリングが回ります。
  リングの奥半分、キャラクタの左腕より奥 (``draw(g, 0, k)``)、リングの手前半分、キャラクタの残り (``draw(g, k, n)``)
  の順に描くので、左腕だけがリングの手前に出ます。背景では、demo2d と同じ線と塗りつぶしのカラフルな星が
  回転しながら斜めに降ります。右端の (+) / (-) ボタンで 2 倍ずつズームイン / ズームアウト (1/4 〜 16 倍、滑らかに変化)、
  それ以外の部分をドラッグ (タッチパネルならスワイプ) するとスクロールします。左上にフレームレートと倍率を表示します。
  マウスカーソル (またはタッチしている指) の下にあるキャラクタのパーツはピンク色に光ります。毎フレーム、ポインタの位置を
  アーマチュア座標に戻し、描画順の最後のスロットから順に各スロットの画像の座標に変換して (``armatureToAttachment()``)
  不透明なピクセルに当たった最初のスロット (つまり最前面のパーツ) を求め、そのスロットだけカスタム描画を有効にして
  (``setCustomPaint()``)、``rig::SlotPainter`` が画像の代わりに ``drawSilhouette()`` でシルエットを描きます。
  URL に ``?screen=WxH`` を付けると画面サイズを変えられます (例: `320x240 <../example/demorig/?screen=320x240>`__、
  既定は 480x320)。
- `grassland3d <../example/grassland3d/>`__: 夏空の下の草原。M5Stack CoreP4X (480x480) 向けに作ったデモで、
  世界は全て手続き的に生成します (``world.cpp``: 丘・花畑・雲の濃さはバリューノイズ、木と岩はシード付きの配置)。
  地形 (``terrain.cpp``) はカメラを中心にした 4 重のリング (セル 0.5 / 2 / 8 / 32 m、各リングはグリッドにスナップ) で、
  高さ・法線・基本色をリングごとにキャッシュし、スナップ位置が動いたときだけ作り直します。内側 2 つのリングは
  テクスチャ付き・ライティングなし・白の頂点色で、ラスタライザのコピー経路 (後述) に乗ります。
  草 (``grass.cpp``) はテクスチャの房 (起動時に ``Graphics2D`` で描いた 3 種類の絵のビルボード。中央が高く
  周辺が低い山形で、葉の根元は全て最下行に地面の緑で置き、地面と継ぎ目なくつながる) で、
  34 m 以内の 2 m セルに最大 1 つずつ (目から 1.2 m 以内には置かない)、手のひら大から茂みまで大きさに
  ばらつきがあり (小さいものが多数)、風に傾きます。房のあるセルの割合はフレーム時間の目標に合わせて増減します。
  木と岩 (``flora.cpp``) は起動時にメッシュを描いたテクスチャのビルボードで、近いものだけメッシュそのものになります
  (広葉樹は幹が樹冠の下で 4 本の枝に分かれ、樹冠はでこぼこした楕円体の中にばらまいた 400 枚の三角形。
  中心付近は大きな三角形をまばらに置いて内側を安く覆い、外側ほど小さな三角形を密に散らしてシルエットに
  ディテールを出します。内側と下側は暗く、上と外側は明るく、ランダム性を加え、樹冠の外向きの法線で照らします。
  岩は正二十面体球の頂点をノイズで出し入れし、方向のハッシュで表面に沿ってずらしたもの (隣り合う面で共有する
  頂点は一緒に動く) で、面の大きさがまちまちになります)。ビルボードの足元は、ハイトフィールドではなく地形メッシュが
  描く地面 (``Terrain::heightAt`` はメッシュの三角形に沿う) に置くので、遠くの粗いリングが斜面を横切る場所でも
  浮きません。花は 48 m 以内の 1 m セルに最大 1 つずつ (どこにでもあり、密度マップの濃い場所ではより多く)、
  4 m ブロック単位 (密度と視野判定はブロックごと、近い順) に訪れ、思い思いの向きに最大 20° 傾き
  (LOD の切り替わりが目立たないように)、風に揺れます。
  画面上の大きさで 3 段階の LOD があります: 約 18 ピクセル以上はポリゴン (6 角形の花びら 5 枚、
  付け根が白で先端に向かって色づき、椀状に曲がる。茎はカメラを向いた細い三角形。計 21 三角形)、
  4 ピクセル以上はそのポリゴンを横やや上から描いた絵のビルボード (頂点色で着色、カード距離の 60% までは線分の茎付き)、
  それより遠くは点 (2 ピクセル、さらに遠くは 1 ピクセル) です。
  空 (``sky.cpp``) のグラデーションは ``Graphics2D`` が 1 行ごとの色で描き、その上に背景クリアなしで 3D を重ねます。
  雲は α 付きテクスチャの板、太陽はグローとレンズフレアで、フレアの強さは太陽方向の雲の濃さで変わり、
  キューブの面に映った太陽の像の位置にも小さなフレアが出ます (面は平面鏡なので、太陽の方向を面で鏡映した
  向きに目から視線を飛ばし、面の平面と交わる点が像。像が面の内側にあり、目との間に他の立方体がない間だけ出て
  (像までの線分と他の 7 個の立方体のスラブ判定)、面から外れた瞬間に消えます。
  キューブが太陽を隠している間は太陽のフレアは出ません)。白い蝶 (``butterflies.cpp``) は
  羽根 (輪郭を扇状に張ったもので、遠くでは 6 角形、カメラから 6 m 以内では 10 角形) を羽ばたかせながら
  加算合成の 1 ピクセルの鱗粉を落とします。一辺 88 m の鏡面キューブ 8 個 (``cubes.cpp``) が
  200 m 上空でゆっくり回っていて (1 個ずつ順に 4 分の 1 回転)、起動時に周囲の世界をキューブマップ (面 128x128、
  もやを強めにして少しぼかしたもの。地形メッシュは ±256 m しかなく 200 m 上空からは縁が水平線よりかなり下に
  見えるので、メッシュの下に遠くまで続く地面の円盤を置いて水平線まで地面をつなげています) に描いてから ``ENV_MAP`` 用の 128x128 のスフィアマップに畳み込み、
  毎フレーム (1 行おきに) ビュー空間へ再投影します。環境マップの座標は頂点間で線形補間されるため、画面を覆うほど
  近い面では補間の誤差が見えてしまいます (マップの中で地平線は曲線なので、面を横切る座標の直線が空→地面→空と
  通ることがある)。そこでカメラに向いた面は近いほど細かく最大 6x6 の格子に分割して投入し、裏向きの面は投入しません。ディレクタ (``director.cpp``) は 20 秒ごとにカットを切り替えます
  (キューブ・木・岩・花・蝶・風景を画面の中央から外して構図を取り、パン・ドリー・ズーム・ティルト・
  オービット・上昇のいずれかで動かし、白にフェードアウト / フェードイン)。タップまたはクリックですぐに
  フェードアウトに入ります (カメラの動きは白くなるまで続き、飛びません)。右上に薄くフレームレートを表示します。
  ``?screen=WxH`` で画面サイズを変えられます (例: `480x480 <../example/grassland3d/?screen=480x480>`__、既定は 480x320)。

いずれも 480x320 (demorig と grassland3d は指定したサイズ) の RGB565_SWAPPED バッファに描画し、``docs/example/viewer.js`` が RGB565_SWAPPED をキャンバスに展開しています。

ソース
================================================================================

.. csv-table::
   :header: "パス", "内容"

   "``example/wasm/demo2d/``", "``main.cpp`` (WASM エクスポートとネイティブ ``main()``)、``Makefile``、``CMakeLists.txt``"
   "``example/wasm/demo3d/``", "同上"
   "``example/common/demo2d/``", "demo2d のシーン (``scene.cpp``)。480x320 と 320x240 (コンパクト) の 2 つのレイアウトを持ち、帯単位で描画可能"
   "``example/common/demo3d/``", "demo3d のシーンと 2D の背景 (``scene.cpp``)、タッチ端末向けのカメラ操作・ボタン・FPS 表示 (``demo3d.cpp``)。``model/`` に風車の生成スクリプト、``.glb``、生成ヘッダ"
   "``example/wasm/demorig/``", "``main.cpp`` (WASM エクスポートとネイティブ ``main()``)、``Makefile``、``CMakeLists.txt``"
   "``example/common/demorig/``", "demorig のシーン (``scene.cpp``) とビュー・ボタン・FPS 表示 (``demorig.cpp``)。ShapoGFX だけに依存し、WASM 版と M5Stack 版で共有。``model/rgb_chan.hpp`` と ``model/pop_star.hpp`` は ``make -C example/wasm/demorig model`` で ``assets/2d/`` から生成"
   "``example/wasm/grassland3d/``", "``main.cpp`` (WASM エクスポートとネイティブ ``main()``)、``Makefile``、``CMakeLists.txt``"
   "``example/common/grassland3d/``", "grassland3d のシーン (``grassland3d.cpp`` と、地形・草・花木岩・空・蝶・キューブ・ディレクタの各ファイル)。ShapoGFX だけに依存し、WASM 版と CoreP4X 版で共有"
   "``example/m5cores3/demorig/`` ほか", "M5Stack 版 demorig の ESP-IDF プロジェクト (下記)"
   "``example/m5corep4x/grassland3d/``", "M5Stack CoreP4X 版 grassland3d の ESP-IDF プロジェクト (下記)"
   "``example/m5common/``", "M5Stack 版の共通コンポーネント (ShapoGFX、demorig / grassland3d の共通コード、M5Unified を使うフロントエンド)"
   "``example/rp2350-touch-lcd-2/``", "Waveshare RP2350-Touch-LCD-2 版の demo2d / demo3d / demorig (Pico SDK のプロジェクト、下記)"
   "``example/rp2common/``", "RP2350 版の共通部分 (ボード定義、クロック設定、パネル・タッチのドライバ、2 コアのフレームループ)"
   "``docs/example/``", "``viewer.js`` (共通ビューア)、``style.css``、各デモの ``index.html`` と ``.wasm``"

ネイティブ版は 1 フレームを PPM ファイルに書き出します (ブラウザなしで動作確認するため)。

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
   ./build/example/wasm/demo3d/demo3d frame.ppm 1.5    # 第 2 引数は経過秒
   # demo2d: 経過秒、画面サイズ (320x240 以下はコンパクトなレイアウト)、バンド数
   ./build/example/wasm/demo2d/demo2d frame.ppm 1.5 320x240 4
   # demorig: 経過秒、画面サイズ、倍率、画面中央に来るシーン上の点、バンド数、アンチエイリアス (1)、
   # ポインタの画面座標 (その下のパーツが光る)
   ./build/example/wasm/demorig/demorig frame.ppm 1.5 320x240 16 160 120 5 1 200 100
   # grassland3d: 経過秒、画面サイズ、フレーム数、フレーム間隔 (秒)、環境マップの書き出し先 (省略可)。
   # 複数フレームは frame-000.ppm, frame-001.ppm, ... に。書き出し先にはキューブマップの 6 面 (face0..5.ppm、
   # +X -X +Y -Y +Z -Z) と最後のフレームのスフィアマップ (sphere.ppm) が書かれる
   ./build/example/wasm/grassland3d/grassland3d frame.ppm 3 480x480 6 10 envmap_dir

WASM のビルド
================================================================================

`Emscripten <https://emscripten.org/>`__ が必要です。

.. code-block:: sh

   (cd example/wasm/demo2d && make)   # docs/example/demo2d/demo2d.wasm
   (cd example/wasm/demo3d && make)   # docs/example/demo3d/demo3d.wasm
   (cd example/wasm/demorig && make)  # docs/example/demorig/demorig.wasm
   (cd example/wasm/grassland3d && make)  # docs/example/grassland3d/grassland3d.wasm
   ./launch_web_server.sh             # docs/ を http://localhost:52880/ で配信

``fetch()`` を使うため ``file://`` では動きません。WASM バイナリはリポジトリにコミットされており、
``docs/`` を GitHub Pages でそのまま公開できます。

M5Stack 版 demorig
================================================================================

demorig は M5Stack CoreS3 と Tab5 でも動きます。ESP-IDF 5.5 のプロジェクトで、画面の初期化とタッチパネルに
M5Unified / M5GFX を使います (依存コンポーネントは初回ビルド時にダウンロードされます)。
ShapoGFX はリポジトリ自身をコンポーネントとして取り込みます (:doc:`intro/getting_started` の「ESP-IDF で使う」参照)。

.. csv-table::
   :header: "機種", "プロジェクト", "画面", "操作"

   "M5Stack CoreS3", "``example/m5cores3/demorig/``", "320x240 (SPI 40 MHz)", "ボタンとスワイプ"
   "M5Stack Tab5", "``example/m5tab5/demorig/``", "640x360 に描画し PPA で 2 倍に拡大して 1280x720 へ", "ボタンとスワイプ"

.. code-block:: sh

   cd example/m5cores3/demorig
   ./build.sh          # ビルド (ESP-IDF は IDF_ROOT、既定 ~/esp/5.5)
   ./run.sh [PORT]     # ビルドして書き込み
   ./monitor.sh [PORT] # シリアルログ

フレームは 60 行のストリップ単位で描画します。1 つのストリップの上半分をコア 0、
下半分をコア 1 が同時に描き、描き終えたストリップを SPI DMA (Tab5 は PPA) で送る間に次のストリップを
もう一方のバッファに描きます。シリアルログには 2 秒ごとにフレームレート、倍率、1 フレームあたりの時間
(シーンの更新、コア 0 / コア 1 の描画、コア 1 の待ち、パネル転送の待ち) が出ます。
``idf.py -DM5DEMORIG_DUAL_CORE=0 build`` でビルドすると、コア 0 だけで描画します (比較用、元に戻すには ``-DM5DEMORIG_DUAL_CORE=1``)。
M5Stack 版はアトラスではなく画像ごとのテクスチャ (``model/rgb_chan_sep.hpp``、``--atlas-width 0``) を使います。
パーツはフラッシュからキャッシュ経由で読まれ、行に余白のないぶんフレームあたりのキャッシュラインが 3 分の 1 減るためです
(rgb_chan で 64 バイト 5133 ラインに対して 3464)。``scene.cpp`` は ``DEMORIG_MODEL_HEADER`` が定義されていればそのヘッダを使います。

CoreS3 は SPI 40 MHz で全画面を送るのに約 31 ms かかるので、フレームレートの上限は約 32 fps です。
実測は等倍で CoreS3 24 fps、Tab5 42 fps です (2026-09-27、``--scale 0.4 --fit-rotate`` を 2 倍解像度の
アセットに適用し、M5Stack 版は ``--atlas-width 0``)。経緯: ``--hull`` の前は CoreS3 23 fps / Tab5 26 fps、
アトラスのモデルでは Tab5 が 30 fps。``--out-format auto`` (tie と bracelet 以外をキーカラー) では
CoreS3 27 fps / Tab5 56 fps になりましたが、縁の画質が落ちすぎるので demorig では採用していません。
Tab5 の伸びが大きいのは、パーツ全体が L2 キャッシュ (256 KB) に収まるかどうかで決まっているためです。
オプションの効き方は :doc:`../tools/dbones2cpp` の「性能のためのオプションの選び方」を参照してください。キャラクタを拡大すると、重なったパーツの描画面積が増えるため描画が重くなります
(320x240、x86-64 の実行命令数で、等倍の約 380 万に対して 2 倍以上では約 840 万)。

M5Stack CoreP4X 版 grassland3d
================================================================================

grassland3d は M5Stack CoreP4X (ESP32-P4 400 MHz、480x480 の MIPI-DSI パネル、タッチ) で動きます。
demorig と同じく ESP-IDF 5.5 のプロジェクトで、``example/m5common/components/`` の ``grassland3d`` (シーン) と
``m5grassland3d`` (M5Unified を使うフロントエンド。Tab5 版の PPA 出力を回転 0 と中央寄せに一般化したもの) を使い、
M5GFX / M5Unified は 0.3.1 に固定しています。

.. code-block:: sh

   cd example/m5corep4x/grassland3d
   ./build.sh          # ビルド
   ./run.sh [PORT]     # ビルドして書き込み
   ./monitor.sh [PORT] # シリアルログ

フレームは 40 行のストリップ単位で、上半分をコア 0、下半分をコア 1 が (コアごとのレンダーコンテキストで)
内部 RAM の 2 つのバッファに描き、描き終えたストリップを PPA で DSI のフレームバッファへ転送する間に次のストリップを描きます。
デモのプール (1 MB) とアリーナ (512 KB) は PSRAM にあります (256 KB の L2 キャッシュのおかげで内部 RAM と速度が変わりません)。
コードはフラッシュ (QIO 80 MHz) と PSRAM (XIP) から実行します。草の密度は 1/20 秒のフレーム時間を目標に増減します。
シリアルログには 2 秒ごとにフレームレート、更新と各コアの描画時間、三角形・草・線分の数、更新の段階ごとの時間が出ます。
実測 (2026-12-12) は更新 14〜23 ms、描画 11〜23 ms/コアで、多くのカットで 30〜39 fps、
木や岩がメッシュで描かれるほど近いカットやキューブが画面を覆うカットで 21〜28 fps です。

RP2350 版 (Waveshare RP2350-Touch-LCD-2)
================================================================================

demo2d、demo3d、demorig は `Waveshare RP2350-Touch-LCD-2 <https://www.waveshare.com/wiki/RP2350-Touch-LCD-2>`__
(カメラ付きの -C も同じ) でも動きます。Pico SDK のプロジェクトで、2 インチ 240x320 のパネル (ST7789T3、SPI) を
横に倒して 320x240 で使い、demo3d と demorig はタッチパネル (CST816D) で操作します。

.. csv-table::
   :header: "デモ", "プロジェクト", "操作"

   "demo2d", "``example/rp2350-touch-lcd-2/demo2d/``", "なし (320x240 用のレイアウト、左下に FPS)"
   "demo3d", "``example/rp2350-touch-lcd-2/demo3d/``", "ドラッグでカメラを回転、(+) / (-) で距離"
   "demorig", "``example/rp2350-touch-lcd-2/demorig/``", "ボタンとスワイプ (M5Stack 版と同じ)"

.. code-block:: sh

   cd example/rp2350-touch-lcd-2
   ./build.sh               # 3 つともビルド (<demo>/build/<demo>.uf2)
   ./flash.sh demorig       # picotool で書き込み (.uf2 を RP2350 ドライブにコピーしても可)

Pico SDK は ``PICO_SDK_PATH`` (既定 ``~/pico/pico-sdk``) を使います。CPU は ARM (Cortex-M33) で、
250 MHz (1.20 V) にオーバークロックし、パネルの SPI を 62.5 MHz で駆動します。フラッシュのクロックは
クロックを上げる前に clk_sys / 3 (83 MHz) に設定します。SDK はシステムクロックの変更時に clk_peri を 48 MHz の
USB PLL に切り替えるため、clk_peri を clk_sys / 2 (125 MHz) に設定し直しています。
HardFault やハングでリブートした場合、次の起動時にその内容 (PC、各コアの位置) をシリアルに出します。フレームの描画は M5Stack 版と同じく 60 行のストリップ単位で、
上半分をコア 0、下半分をコア 1 が同時に描き、前のストリップを DMA で送る間に次のストリップを描きます。
demo3d はコアごとにレンダーコンテキストを使い (``Config::renderContexts = 2``)、3D 描画のコード全体を RAM に置きます
(フラッシュから XIP キャッシュ経由で実行するとシーンの構築に 12.3 ms かかり 31 fps、RAM では 5.4 ms で 41 fps)。
USB のシリアルには起動時にクロック設定、その後 2 秒ごとにフレームレートと各処理の時間が出ます。
オプション (補間器パスの無効化、1 コア描画、画面の 180 度回転、demorig のアトラス版モデルなど) は
``example/rp2350-touch-lcd-2/README.md`` を参照してください。
1 フレームの転送に 19.7 ms かかるため、フレームレートの上限は約 50 fps です。

新しいデモを作る
================================================================================

``example/wasm/`` の既存デモをコピーし、``Makefile`` の ``demo3d`` を新しい名前に置き換えます。
エクスポート関数は ``<name>_init``, ``<name>_frame(t[, yaw, pitch, dist])``, ``<name>_get_fb``,
``<name>_get_width``, ``<name>_get_height`` の 5 つで、``docs/example/<name>/index.html`` から
``startDemoViewer({wasm, prefix, camera})`` を呼ぶだけです。
``startDemoViewer`` に ``screenQuery: true`` を渡すと URL の ``?screen=WxH`` を ``<name>_set_screen(w, h)`` に、
``pointer: true`` を渡すとマウス / タッチを ``<name>_pointer_down(x, y)``, ``<name>_pointer_move(x, y)``,
``<name>_pointer_up()`` に渡します (demorig が使っています)。モジュールが ``<name>_pointer_hover(x, y)`` と
``<name>_pointer_leave()`` もエクスポートしていれば、ボタンを押していないマウスの移動とキャンバスからの退出も渡します。
