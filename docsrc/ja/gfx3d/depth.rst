フォグ、深度出力、深度マップ
################################################################################

ヘッダ: ``shapoco/gfx3d/gfx3d.hpp`` (``DepthMapWalker`` は ``shapoco/gfx3d/shader.hpp``)

レンダラは深度バッファを持たず、各行の前後関係をスパンから求めます。
それでもその深度を利用する、3 つのオプション機能があります。
どれもデフォルトでは無効で、それぞれのオプション (同名の CMake オプション、Kconfig シンボル、またはマクロ。:doc:`../intro/getting_started` を参照) で有効にします。

.. csv-table::
   :header: "オプション", "機能"

   "``SHAPOGFX3D_FOG``", "フォグ: プリミティブを、距離に応じて指定の色に近づけてブレンドする"
   "``SHAPOGFX3D_DEPTH_OUTPUT``", "``render()`` が各ピクセルの深度も書き出す。``depthOfField()`` などの後処理に使う"
   "``SHAPOGFX3D_DEPTH_MAP``", "シーンの構築中に、別の視点から深度マップを描く。スパンシェーダーから読むシャドウマップとして使う"

オプションが無効でも関数は残り、何もしないだけなので、同じアプリケーションコードをどちらの設定でもコンパイルできます。
どの機能も、アリーナのメモリは使いません。

sgfx-examples の `depth3d <https://shapoco.github.io/sgfx-examples/depth3d/>`_ デモは 3 つすべてを使っており、ボタンで切り替えられます。

フォグ
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void enableFog(const colorf &color, float start, float end)``", "線形フォグ。距離 ``start`` まではかからず、``end`` 以降はフォグの色だけになる"
   "``void enableFogExp(const colorf &color, float density, bool squared = false)``", "指数フォグ。``1 - exp(-density d)``、``squared`` なら ``1 - exp(-(density d)^2)``"
   "``void disableFog()``", "フォグなし"
   "``FogMode fogMode() const``", "``NONE``、``LINEAR``、``EXP``、``EXP2`` のいずれか"

距離 ``d`` は、透視投影でも平行投影でも、視線軸に沿って測ります (OpenGL の eye-plane distance と同じです)。
設定は ``beginRender()`` が読み取ります。
``LayerFlags::NO_DEPTH`` のレイヤーと背景にはフォグがかからないので、クリア色 (または 3D 画像の下に描く空) をフォグの色に合わせてください。
半透明のスパンには、不透明度で重み付けしたフォグがかかります。加算ブレンドのスパンは、フォグの色に近づく代わりに薄くなります。
スパンシェーダーが描くピクセルには、シェーダーの描画後にフォグをブレンドします。ただし、シェーダーに ``ShaderFlags::NO_FOG`` があればブレンドしません。

.. code-block:: cpp

   const colorf haze = {0.78f, 0.75f, 0.67f, 1};
   g3d.setClearColor(haze);
   g3d.enableFogExp(haze, 0.02f, true);  // 距離 100 でほぼ不透明になる

コストは、スパンの 32 ピクセルごとに除算 1 回と、ピクセルごとにブレンド 1 回です (テクスチャのないスパンでは、色にフォグを含めるため、2 回目のパスは不要です)。

深度出力
================================================================================

.. code-block:: cpp

   struct DepthOutput {
     uint16_t *pixels = nullptr;
     int stride = 0;        // 次の行までの要素数
     int16_t x = 0, y = 0;  // pixels[0] の画面上の位置
     int16_t rows = 0;
     float scale = 256.0f;  // ビュー空間の 1 単位あたりの出力値
   };

   void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h,
               const Surface &dst, int16_t dstX, int16_t dstY,
               const DepthOutput *depth);

``[depth.y, depth.y + depth.rows)`` の行の、描画領域の列にある各ピクセルに、視線軸に沿った距離に ``scale`` を掛けた値 (0～0xFFFE) が書き込まれます。深度を持つ不透明なプリミティブに覆われていないピクセルは 0xFFFF になります。
出力の行のうち、呼び出しの描画領域の外にあるものは、深度だけがレンダリングされます。そのため、帯の周囲の行を読むフィルタは、必要な行を同じ呼び出しで得られます。
``dst`` にピクセルのない ``Surface`` を渡すと、深度だけをレンダリングできます。

ストリーム描画では、``StreamConfig::depth[ctx]`` でレンダリングコンテキストごとに ``(strip rows + 2 x depthMargin)`` 行のバッファを渡し、ストリップの overlay フックからそれを読みます。

被写界深度
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct DepthOfField {
     float focus = 10.0f;    // ピントの合う距離 (ビュー空間の単位)
     float aperture = 1.0f;  // そこから離れるにつれてボケが大きくなる速さ
     float zone = 0.0f;      // |d - focus| / d がこれより小さければぼかさない
     float scale = 256.0f;   // 深度の DepthOutput::scale
     int size = 2;           // 1～3: 4、8、16 ピクセルのボックス
     uint8_t weights[LUT_SIZE] = {};  // prepare() が設定する
     void prepare();
     int margin() const;               // 上下に必要な行数: 2^size
     int readRows(int h) const;        // 読まれる rows[i]: i がこれより小さい偶数のもの
     size_t workBytes(int w, int h) const;
   };

   void depthOfField(const DepthOfField &dof, PixelFormat format,
                     uint16_t *const *rows, int x, int w, int h,
                     const uint16_t *depth, int stride, void *work);

RGB565 または RGB565\_SWAPPED の画像のうち、ピントの合う距離から外れた部分を、その場で (インプレースで) ぼかします。
2 つのレイヤーによる粗いぼかしです。まず領域を半分の解像度に縮小し、そこでボックスブラーをかけます。
次に各ピクセルを、元の色からぼかした色に向けて ``aperture x (|d - focus| / d - zone)`` (0～1) の割合でブレンドします。``d`` はそのピクセルの深度です。
重みが 0 のピクセルには書き込みません。
フィールドを変更したら、``prepare()`` を呼び出してください (深度ごとの重みの表を作ります)。

ぼかし処理は、領域の上下 ``margin()`` 行も読みます。行はポインタで渡すので、領域と離れた場所にあってもかまいません。領域はストリップに直接描画し、余白は専用のバッファにレンダリングできます。
余白のうち読まれるのは ``readRows(h)`` 未満の偶数行だけなので、その行だけをレンダリングしてください。
深度は領域の分だけで済みます。
``work`` には ``workBytes(w, h)`` バイトが必要です。``size = 2``、幅 480 の場合は、高さにかかわらず 3840 です。

.. code-block:: cpp

   // [y, y + H) の行からなる 1 つの帯を `band` に、余白を `margins` に描画する
   const int M = dof.margin();
   DepthOutput out;
   out.pixels = depthRows, out.stride = W;  // W x H
   out.x = 0, out.y = y, out.rows = H;
   g3d.render(0, 0, y, W, H, band, 0, 0, &out);
   uint16_t *rows[H + 2 * M];
   for (int i = 0; i < H + 2 * M; i++) {
     const bool margin = i < M || i >= M + H;
     uint16_t *p = !margin ? bandRow(i - M) : marginRow(i < M ? i : i - H);
     if (margin && i % 2 == 0 && i < dof.readRows(H)) {
       // (画面の上や下にはみ出す行は、代わりに端の行を指すようにする)
       g3d.render(0, 0, y - M + i, W, 1, marginSurface, 0, i < M ? i : i - H);
     }
     rows[i] = p;
   }
   depthOfField(dof, band.format, rows, 0, W, H, depthRows, W, work);

余白は 2 回レンダリングされます (上または下の帯の分としてもう 1 回)。その負担は、ストリップが短いほど大きくなります。
このぼかしでは、ピントの合った物体の色が、周囲のぼけた背景ににじみます (ハロー)。また、手前のぼけた物体が、その奥のピントの合ったものの上に広がることもありません。

深度マップ (シャドウマップ)
================================================================================

.. code-block:: cpp

   struct DepthMap {
     uint16_t *pixels = nullptr;  // width x height
     int16_t width = 0, height = 0;
     mat4f matrix = mat4f::identity();  // beginDepthMap() の時点の座標からマップのクリップ空間へ
     float screenToMap[16] = {};        // beginRender() が設定する
     static constexpr int TILE = 8;
     uint16_t *tiles = nullptr;         // オプション: tileBytes() バイトのメモリ
     int tileColumns() const; int tileRows() const; size_t tileBytes() const;
   };

.. csv-table::
   :header: "メンバー", "説明"

   "``void beginDepthMap(DepthMap &map)``", "マップをクリアし、以降に追加する三角形をマップにも描画する。``beginScene()`` の後、現在の行列がカメラを表している時点で呼び出す。``map.matrix`` はその座標系 (ワールド) を基準とする"
   "``void endDepthMap()``", "マップへの描画を終える (``endScene()`` でも終わる)"
   "``void setDepthMapFlags(uint32_t flags)`` / ``depthMapFlags()``", "以降の三角形に適用する ``DepthMapFlags``"

.. csv-table::
   :header: "DepthMapFlags", "意味"

   "``WRITE``", "マップに描画する (デフォルト)"
   "``INCLUDE_ADD``", "加算ブレンドのマテリアルの三角形も描画する (指定しなければ除外)"
   "``MAP_ONLY``", "シーンには描画せず、マップにだけ描画する。見えない物体の影を落とすのに使う"
   "``CULL_FRONT`` / ``CULL_BACK``", "マップの視点の方を向いた三角形 / 反対を向いた三角形を除外する。``CULL_FRONT`` ではライトと反対を向いた面だけが残るため、光の当たる面が自分自身に影を落とさない"

テクセルには最も近い深度が、マップの NDC z を 0～65535 に対応付けた値で格納されます。
テクスチャのアルファは無視されます。
``tiles`` を設定すると、``beginRender()`` が 8 x 8 テクセルごとに最も近い深度と最も遠い深度を記録します。これにより、スパンシェーダーは、影のない地面や影の内側を、テクセルを読まずに処理できます。

.. code-block:: cpp

   static uint16_t mapPixels[256 * 176];
   static uint16_t mapTiles[32 * 22 * 2];
   DepthMap map;
   map.pixels = mapPixels, map.width = 256, map.height = 176, map.tiles = mapTiles;

   g3d.beginScene();
   g3d.lookAt(eye, target);
   const mat4f lightView = mat4f::lookAt(center + toSun * 60, center, {0, 1, 0});
   map.matrix = mat4f::orthographic(-15, 15, -10, 10, 30, 90) * lightView;
   g3d.beginDepthMap(map);
   g3d.setDepthMapFlags(0);  // 地面は影を受けるが、落とさない
   putGround();
   g3d.setDepthMapFlags(DepthMapFlags::WRITE | DepthMapFlags::CULL_FRONT);
   putStones();
   g3d.endScene();

スパンシェーダーで深度マップを読む
--------------------------------------------------------------------------------

``DepthMapWalker`` (``shader.hpp``、:doc:`shader` を参照) は、マップの視点からの見え方が同じピクセルの連なりにスパンを分割します。
見え方は 0 (隠れている、影の中) から ``LIT_MAX`` (16、見えている) までの値です。
``bias`` は、自分自身に影が落ちるのを防ぐためにピクセルの深度から引く値 (マップの単位) です。
``filter`` を有効にすると、最も近い 2 x 2 テクセルを重み付けして、影の輪郭を柔らかくします。

.. code-block:: cpp

   void groundSpan(const SpanShaderContext &ctx, SpanArgs &a) {
     const DepthMap &map = *(const DepthMap *)a.user;
     DepthMapWalker w(map, a, 48, true);
     int lit;
     while (int k = w.next(lit)) {
       SpanArgs part = a.first(k);
       part.setColor(lit == DepthMapWalker::LIT_MAX ? SUNLIT : lit == 0 ? SHADED : mix(lit));
       ctx.drawStandard(part);
       a.advance(k);
     }
   }

``Stats::depthMapTriangles`` は、マップに渡された三角形の数です。
