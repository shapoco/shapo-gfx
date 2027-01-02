Graphics2D
################################################################################

ヘッダ: ``shapoco/gfx2d/graphics2d.hpp``

概要
================================================================================

``Graphics2D`` は、``Surface`` に描画するためのコンテキストです。

- 描画先のサーフェスは、コンストラクタか ``setTarget()`` で指定します。``Surface`` 構造体のコピーだけを保持し、ピクセルバッファの寿命は利用者が管理します。
- 色はすべて ``Color`` (ARGB8888) です。色の適用方法は、ステートのブレンドモードと不透明度で決まります (``setBlend()``)。
  デフォルト (``ALPHA``、255) では、アルファが 255 なら上書き、0 なら何も描画せず、その間ならブレンドします。
- 座標は、ステートの変換行列 (``setTransform()`` など) で変換された後、クリップ矩形 (デフォルトでは描画先サーフェス全体) でクリップされます。
- メモリは確保しません。``pushState()`` と、変換された一部の図形は、``init()`` に渡されたアリーナを使います。
  アリーナがなくても、``pushState()`` 以外はすべて描画できます。

.. code-block:: cpp

   static uint8_t arena[4096];

   g2::Graphics2D g(surface);
   g.init(arena, sizeof(arena));      // ステートスタックとスクラッチメモリ (省略可)
   g.clear(g2::makeColor(20, 24, 40));
   g.fillRect(10, 10, 100, 50, g2::Colors::RED);
   g.drawLine(0, 0, 319, 239, g2::makeColor(255, 255, 255, 128));

   g.pushState();
   g.translate(160, 120);
   g.rotate(0.3f);
   g.fillRect(-40, -20, 80, 40, g2::Colors::YELLOW);   // 回転した矩形
   g.popState();

メモリとステート
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``bool init(const Config &, void *arena, size_t arenaSize)`` / ``init(arena, arenaSize)``", "アリーナを渡す。ステートスタック (``SHAPOGFX2D_STACK_DEPTH`` 段) をその中に置き、残りをスクラッチメモリにする。スタックより小さい場合は ``false`` を返す。``Config`` は現在のところ空"
   "``void deinit()`` / ``bool isInitialized() const``", "アリーナの使用をやめる / アリーナが設定されているか"
   "``static size_t arenaBytes(size_t scratchBytes = 2048)``", "スタックと ``scratchBytes`` バイトのスクラッチに必要なアリーナのサイズ"
   "``bool pushState()``", "ステート全体 (変換行列、クリップ、ブレンド、カラーキー、フォント、テキストの色) をスタックに積む。スタックが一杯の場合やアリーナがない場合は、何もせずに ``false`` を返す"
   "``void popState()``", "積んだステートを復元する。テキストカーソルだけは復元しない"
   "``int stateDepth() const``", "積まれている段数"
   "``const GraphicsState2D &state() const`` / ``void setState(const GraphicsState2D &)``", "ステート全体を一度に取得 / 設定する (アリーナは不要)"

スクラッチメモリは、エッジが 12 本を超えるポリゴン (エッジ 1 本あたり 24 バイト)、回転した角丸矩形の角の細かい分割、ベクター描画のエッジとカバレッジのバッファ (:doc:`vg`) に使われます。
不足した場合、ポリゴンは行ごとにすべてのエッジを頂点から計算し直し (遅くなりますが結果は同じです)、角丸矩形は各角を 4 本の線分で近似し、パスは曲線を粗くするか部分に分けて描画します。

描画先サーフェスとクリップ
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``Graphics2D()`` / ``explicit Graphics2D(const Surface &)``", "コンストラクタ"
   "``void setTarget(const Surface &)``", "描画先サーフェスを設定し、クリップ矩形をリセットする。無効にしたフォーマットのサーフェスや、幅または高さが ``SHAPOGFX_COORD_MAX`` を超えるサーフェスは、描画先として受け付けない"
   "``const Surface &target() const`` / ``bool hasTarget() const``", "描画先サーフェスを取得する / 設定されているか"
   "``PixelFormat format() const`` / ``Rect bounds() const``", "描画先サーフェスのフォーマット / 全体の矩形"
   "``void setClipRect(const Rect &)`` / ``setClipRect(x, y, w, h)``", "クリップ矩形 (描画先サーフェスとの共通部分をとる)。描画先のピクセル座標で指定し、変換行列は適用しない"
   "``void resetClipRect()`` / ``Rect clipRect() const``", "クリップ矩形をリセット / 取得する"

矩形は半開区間 ``[x, x + w) x [y, y + h)`` です。負のサイズは正規化されます (:doc:`../gfx3d/math` の ``Rect`` を参照)。

変換行列
================================================================================

描画関数に渡した座標を、描画先のピクセル座標に変換するアフィン変換です (:doc:`../gfx3d/math` の ``affine2f``)。
透視変換はできません。

.. csv-table::
   :header: "メンバー", "説明"

   "``void setTransform(const affine2f &)`` / ``void resetTransform()``", "設定する / 単位行列に戻す"
   "``const affine2f &transform() const``", "取得する"
   "``void applyTransform(const affine2f &m)``", "``transform = transform * m`` (``m`` が先に適用される)"
   "``void translate(x, y)`` / ``scale(sx, sy)`` / ``scale(s)`` / ``rotate(angle)`` / ``rotate(angle, cx, cy)``", "右から掛ける (canvas と同じく、後に書いたものが先に適用される)。角度はラジアンで、画面上で時計回り"
   "``vec2f toTarget(const vec2f &p) const``", "描画関数の座標を描画先のピクセル座標に変換する (連続座標。ピクセルは結果の小数点以下を切り捨てたもの)"
   "``bool fromTarget(const vec2f &p, vec2f &out) const``", "描画先のピクセル座標を描画関数の座標に変換する。変換行列に逆行列がなければ false を返す (``out`` は変更しない)"
   "``TransformKind transformKind() const``", "行列の種類: ``IDENTITY`` / ``TRANSLATE`` (平行移動のみ) / ``SCALE`` (拡大縮小、反転、平行移動) / ``AFFINE`` (回転やせん断を含む)"

行列の種類は行列が変わったときに 1 回だけ判定され、描画関数はそれに応じて処理を選びます。

- ``IDENTITY`` / ``TRANSLATE`` では、変換行列がない場合と同じコードで描画します (整数座標に整数のオフセットを加えるだけです)。
  小数の平行移動はピクセル単位に丸められます。
- ``SCALE`` では、矩形、楕円、画像を、角をピクセル単位に丸めた、軸に平行な矩形として描画します。
- ``AFFINE`` では、矩形をポリゴン、楕円を一般の楕円、画像をアフィンマッピングとして描画します。
- π の倍数の回転で残る、1e-6 未満のサイン成分は無視します (180° の回転は ``SCALE`` として扱われます)。

座標の規則は次のとおりです。

- 座標は連続座標で、ピクセル ``(x, y)`` は ``[x, x + 1) x [y, y + 1)`` を占めます。
  **領域** (矩形、楕円、画像) は、中心がその内側にあるピクセルを塗りつぶします。変換後の辺がちょうど中心を通る場合、そのピクセルは右側 / 下側に属します。
- **点** (線分の端点、ポリゴンの頂点、``setPixel()``、円の中心) は、ピクセルを指します。ピクセルの中心を変換し、その結果を含むピクセルになります。
- **線** (``drawLine()``、``drawHLine()``、楕円や角丸矩形の輪郭など) の幅は、変換後も 1 ピクセルのままです。
  ``drawRect()`` の ``thickness`` は領域として扱われるため、拡大すると太くなります。
- 楕円の角度は変換前の角度です。反転を含む変換では、向きが逆になります。

ブレンドとカラーキー
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void setBlend(BlendMode mode, int opacity = 255)``", "ブレンドモードと不透明度 (0～255)"
   "``void setBlendMode(BlendMode)`` / ``void setOpacity(int)``", "どちらか一方だけを変更する"
   "``BlendMode blendMode() const`` / ``int opacity() const``", "取得する"
   "``void setColorKey(Color)`` / ``void clearColorKey()``", "``drawImage()`` のカラーキーを設定 / 解除する"
   "``bool hasColorKey() const`` / ``Color colorKey() const``", "取得する"

.. csv-table::
   :header: "``BlendMode``", "図形とテキスト", "画像"

   "``ALPHA`` (デフォルト)", "色のアルファ x 不透明度でブレンドする", "ピクセルのアルファ (ARGB4444 のみ) x 不透明度でブレンドする。アルファのないフォーマットで不透明度が 255 ならコピーする"
   "``ADD``", "アルファ x 不透明度で重み付けした色を飽和加算する", "左に同じ"
   "``NONE``", "色で上書きする。描画先が ARGB4444 の場合は、色のアルファも書き込む", "コピーする。ARGB4444 のサーフェス同士ではアルファもコピーする"

``clear()`` は、ブレンドの設定にかかわらず上書きします。
描画先が ARGB4444 の場合、``ALPHA`` は、不透明なピクセルの上に描く場合と同じように色のチャンネルを補間し、描画先のアルファを両者を合成した不透明度 (``a_d + (1 - a_d) × a``) にします。描画先のアルファによる色の重み付けは行いません。
半透明の描画を ARGB4444 のサーフェスにキャッシュする場合は、先に、その半透明レイヤーの色、アルファ 0 でクリアしてください (:doc:`surface` の「半透明オーバーレイのキャッシュ」を参照)。
``bitOpPhysRect()`` / ``darkenPhysRect()`` / ``lightenPhysRect()`` も変換行列、ブレンド、不透明度を無視し、描画先のピクセル座標の矩形を、クリップ矩形でクリップして処理します。

カラーキーは ``drawImage()`` にだけ適用されます。画像のうち、キーの色と一致するピクセルは描画されません。
比較には、画像のフォーマットに変換したキーを使います (ARGB4444 ではアルファも比較します)。

ピクセルと矩形
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void clear(Color)``", "クリップ矩形全体を上書きする (変換行列とブレンドは適用しない)"
   "``void setPixel(int x, int y, Color, bool transformed = true)``", "1 ピクセルを描画する。``transformed`` が false なら変換行列を適用しない"
   "``Color getPixel(int x, int y, bool transformed = true) const``", "1 ピクセルを読み取る (描画先サーフェスの外では ``TRANSPARENT``)"
   "``void bitOpPhysRect(const Rect &, BitOp op, uint32_t operand = 0)`` / ``bitOpPhysRect(x, y, w, h, op, operand)``", "矩形内の各ピクセルを ``pixel op operand`` にする (``BitOp``: ``NOT`` / ``OR`` / ``AND`` / ``XOR``。``NOT`` はオペランドを無視する)。オペランドは色変換をしないネイティブのピクセル値で、下位 ``bitsPerPixel()`` ビットを使う (RGB565\_SWAPPED では、スワップ前の RRRRRGGGGGGBBBBB)"
   "``void darkenPhysRect(const Rect &)`` / ``darkenPhysRect(x, y, w, h)``", "矩形を暗くする。各チャンネルを半分にする (``v >> 1``)。ARGB4444 のアルファは維持する。GRAY1 では x + y が奇数のピクセルを 0 にする (市松模様)"
   "``void lightenPhysRect(const Rect &)`` / ``lightenPhysRect(x, y, w, h)``", "矩形を明るくする。各チャンネルの最大値との差を半分にする (``(v >> 1) | MSB``)。ARGB4444 のアルファは維持する。GRAY1 では x + y が奇数のピクセルを 1 にする"
   "``Color texturePixel(const Texture &, int x, int y)``", "(メンバーではない関数) テクスチャの 1 ピクセルを読み取る。範囲外と、ビルドから除いたピクセルフォーマットでは ``TRANSPARENT``"
   "``Color texturePixel(const Texture &, int x, int y, Color key)``", "(メンバーではない関数) 上記に加え、``drawImage()`` と同じ比較でカラーキー ``key`` と一致したピクセルを ``TRANSPARENT`` とする"
   "``void fillRect(const Rect &, Color)`` / ``fillRect(x, y, w, h, Color)`` / ``fillRect(const RectF &, Color)``", "矩形の塗りつぶし"
   "``void drawRect(const Rect &, Color, int thickness = 1)`` / ``drawRect(x, y, w, h, Color, thickness)`` / ``drawRect(const RectF &, Color, float thickness = 1)``", "矩形の輪郭。矩形の内側に幅 ``thickness`` で描画する"
   "``void fillRoundRect(const Rect &, int radius, Color)`` / ``fillRoundRect(x, y, w, h, radius, Color)`` / ``fillRoundRect(const RectF &, float, Color)``", "角丸矩形の塗りつぶし"
   "``void drawRoundRect(...)``", "角丸矩形の輪郭 (幅 1 ピクセル)"
   "``void drawHLine(x, y, w, Color)`` / ``drawVLine(x, y, h, Color)``", "幅 1 ピクセルの水平線 / 垂直線"

楕円と円
================================================================================

楕円は、指定した矩形に内接します。輪郭は、塗りつぶしの形に一致する、幅 1 ピクセルの閉じた線です。
軸に平行な楕円 (平行移動と拡大縮小まで) では、各行の幅を整数の平方根で計算します (FPU のあるコアでは、``SHAPOGFX2D_FPU_SQRT`` により ``sqrtf()`` で初期値を求め、同じ整数になるように補正します)。

.. csv-table::
   :header: "メンバー", "説明"

   "``void fillEllipse(const Rect &, Color)`` / ``fillEllipse(x, y, w, h, Color)`` / ``fillEllipse(const RectF &, Color)``", "楕円の塗りつぶし"
   "``void drawEllipse(...)``", "楕円の輪郭"
   "``void fillCircle(int cx, int cy, int radius, Color)`` / ``fillCircle(const vec2f &center, float radius, Color)``", "円の塗りつぶし (直径 ``2 * radius + 1``)"
   "``void drawCircle(...)``", "円の輪郭"

円弧と扇形
================================================================================

(矩形に内接する) 楕円のうち、角度が ``startAngle`` から ``endAngle`` までの部分を描画します。
``drawArc`` は ``drawEllipse`` の、``fillSector`` は ``fillEllipse`` のピクセルのうち範囲内のものだけを描画するので、形は楕円と一致します。

.. csv-table::
   :header: "メンバー", "説明"

   "``void drawArc(const Rect &, float startAngle, float endAngle, Color)`` / ``drawArc(x, y, w, h, ...)`` / ``drawArc(const RectF &, ...)``", "楕円弧"
   "``void fillSector(...)``", "扇形の塗りつぶし (パイ形)"
   "``void drawCircleArc(int cx, int cy, int radius, float startAngle, float endAngle, Color)`` / ``drawCircleArc(const vec2f &, float, ...)``", "円弧"
   "``void fillCircleSector(...)``", "円の扇形"

- 角度はラジアンで、+x 軸から画面上で時計回りに測ります。
- 角度は **媒介変数の角度** です。楕円を引き伸ばした円とみなし、その円の上での角度をとります (角度 ``t`` は ``(rx cos t, ry sin t)`` の方向を指します)。
  したがって、45° は外接矩形の角を指し、同じ角度の扇形は同じ面積になります (楕円形の円グラフでも比率が保たれます)。変換行列がある場合も、角度は変換前の楕円に対するものです。
- ``endAngle`` は、2π を法として ``startAngle`` より後の角度とみなします。``(0, -π/2)`` は 3/4 周です。
  ``endAngle - startAngle >= 2π`` なら楕円全体を描画し、``endAngle == startAngle`` なら何も描画しません。
- 同じ角度で隣り合う扇形の間には、重なりも隙間もできません (境界上のピクセルは、必ずどちらか一方に属します)。
  円グラフを半透明で描いても、継ぎ目が二重になりません。これは、回転、せん断、反転を含む変換でも成り立ちます。

.. code-block:: cpp

   // 円グラフ
   float a = 0;
   for (int i = 0; i < n; i++) {
     const float sweep = values[i] * (2 * PI / total);
     g.fillSector(40, 40, 120, 80, a, a + sweep, colors[i]);
     a += sweep;
   }

リング (ドーナツ形)
================================================================================

楕円から、矩形の四辺を ``thickness`` だけ縮めた矩形に内接する (同じ中心の) 楕円を除いた部分を塗りつぶします。
``fillRing(r, t)`` と、内側の矩形の ``fillEllipse()`` を重ねると、重なりも隙間もなく ``fillEllipse(r)`` と完全に一致します (変換行列があっても同じです)。
そのため、ドーナツの中央に別の色の円やテキストの背景を置く用途に、そのまま使えます。

.. csv-table::
   :header: "メンバー", "説明"

   "``void fillRing(const Rect &, int thickness, Color)`` / ``fillRing(x, y, w, h, thickness, Color)`` / ``fillRing(const RectF &, float thickness, Color)``", "リング (楕円から内側の楕円を除いたもの)"
   "``void fillRingSector(const Rect &, int thickness, float startAngle, float endAngle, Color)`` / ``fillRingSector(x, y, w, h, thickness, ...)`` / ``fillRingSector(const RectF &, float thickness, ...)``", "リングの扇形 (ドーナツグラフの 1 切れ)"
   "``void fillCircleRing(int cx, int cy, int radius, int thickness, Color)`` / ``fillCircleRing(const vec2f &, float radius, float thickness, Color)``", "円形のリング。``radius`` は外側の半径で、穴の半径は ``radius - thickness``"
   "``void fillCircleRingSector(...)``", "円形のリングの扇形"

- ``thickness`` は、矩形と同じ変換前の座標で指定します。``scale(2)`` では太さも 2 倍になります。
- ``thickness <= 0`` の場合や、``2 * thickness`` が矩形の短辺以上の場合 (内側の矩形が空になる場合) は、楕円全体を塗りつぶします。
- ``fillSector()`` と同じく、角度は外側の楕円の媒介変数の角度です。切り口は中心から延びる直線なので、同じ角度で隣り合うリングの扇形の間には、重なりも隙間もできません。
  ``fillRingSector()`` は、``fillSector()`` から内側の楕円を除いたものと一致します。
- ``setAntialias(true)`` では、外側と内側の楕円からなる偶奇規則のパスとして塗りつぶします (扇形は、外側の弧、切り口、逆向きの内側の弧をたどる 1 つのループです)。
  アリーナがなくても穴は残りますが、曲線が粗くなります。

.. code-block:: cpp

   // 中央にラベルのあるドーナツグラフ
   float a = 0;
   for (int i = 0; i < n; i++) {
     const float sweep = values[i] * (2 * PI / total);
     g.fillRingSector(40, 40, 120, 80, 14, a, a + sweep, colors[i]);
     a += sweep;
   }
   g.fillEllipse(54, 54, 92, 52, g2::Colors::WHITE);   // 内側の矩形: 穴にぴったり収まる

   // 進捗を示すリング
   g.fillCircleRing(cx, cy, 20, 4, g2::makeColor(40, 40, 70, 80));
   g.fillCircleRingSector(cx, cy, 20, 4, -PI / 2, -PI / 2 + progress * 2 * PI,
                          g2::makeColor(230, 90, 40));

線とポリゴン
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void drawLine(int x0, int y0, int x1, int y1, Color)`` / ``drawLine(const vec2i &, const vec2i &, Color)`` / ``drawLine(const vec2f &, const vec2f &, Color)``", "線分。両端の点を含む"
   "``void drawPolyline(const vec2i *points, int count, Color)`` / ``vec2f`` 版", "折れ線"
   "``void drawPolygon(const vec2i *points, int count, Color)`` / ``vec2f`` 版", "閉じたポリゴンの輪郭"
   "``void fillPolygon(const vec2i *points, int count, Color)`` / ``vec2f`` 版", "ポリゴンの塗りつぶし (偶奇規則、1 スキャンラインあたり最大 32 交点)"
   "``void fillTriangle(x0, y0, x1, y1, x2, y2, Color)`` / ``fillTriangle(const vec2f &, const vec2f &, const vec2f &, Color)`` / ``drawTriangle(...)``", "三角形の塗りつぶし / 輪郭"

- 線分は、長軸に沿って 16.16 固定小数点でたどります。クリップ範囲の外の部分は、たどる前に切り落とします。同じ行に連続するピクセルは、スパンとしてまとめて塗ります。
- ポリゴンの頂点は、線分の端点と同じくピクセルを指し、辺は頂点のピクセルの中心を通ります (変換行列がある場合は、``drawLine()`` と同じく、頂点の中心を変換した点が入るピクセルの中心です)。
  中心が内側にあるピクセルを塗るので (辺の上にある場合は、左と上の辺だけを塗ります)、同じ頂点の ``drawPolygon()`` が描く輪郭から塗りつぶしがはみ出すことはありません。
  矩形の角 ``(x, y)``-``(x + w, y + h)`` を頂点とするポリゴンは、``Rect{x, y, w, h}`` のピクセルを塗りつぶします。
- 各辺は、最初の行で除算を 1 回行い、その後は整数 DDA で正確にたどります。そのため、2 つのポリゴンが共有する辺は、どちらでも同じ列に落ち、隙間も重なりもできません。

画像
================================================================================

.. code-block:: cpp

   void drawImage(const Texture &img, int dx, int dy);
   void drawImage(const Texture &img, int dx, int dy, const Rect &src);
   void drawImage(const Texture &img, int dx, int dy, const Rect &src,
                  const int16_t *polygon, int count);                   // 凸ポリゴンの内側だけ
   void drawImage(const Texture &img, const Rect &dst, const Rect &src);   // 拡大縮小
   void drawImage(const Texture &img, const Rect &dst);
   void drawImage(const Texture &img, int dx, int dy, int dw, int dh,
                  int sx, int sy, int sw, int sh);

任意のフォーマットの画像を描画します。描画先サーフェスとフォーマットが異なる場合は変換します。
ブレンドモード、不透明度、カラーキーはステートのものを使い、位置とサイズには変換行列が適用されます。

- ``src`` を指定すると、画像の一部だけを描画します。``src`` のうち画像の外にはみ出した部分は描画されず、その領域は変更されません。
- ``dst`` を指定すると、``src`` をそのサイズに引き伸ばします (最近傍)。描画先のピクセル ``t`` (全 ``dw`` ピクセル中) には、その中心の下にある元のピクセル ``floor((2t + 1) sw / 2dw)`` が表示されます。
  ``dst`` の幅や高さを負にすると、その方向に反転します。幅と高さの上限は 32767 です (超えると何も描画されません)。
- ``polygon`` を指定すると、``src`` のうち凸ポリゴンの内側だけを描画します。頂点は、``src`` の左上を原点とする画像のピクセル座標 (テクセルの角) での x, y の組で、3～``IMAGE_POLYGON_MAX`` (16) 個です。巻き方向は問いません。
  描画先のピクセルは、その中心に対応する元画像の点が、``src`` とポリゴンの両方の内側 (辺を含む) にあるときに描画されます。
  変換行列にかかわらず、常にアフィンマッピングの経路で描画されます (``SHAPOGFX2D_TRANSFORM=0`` でも有効です)。
  頂点が 3 個未満ならポリゴンなしとみなし (1 つ上の呼び出しと同じです)、頂点が多すぎる場合やポリゴンの面積がゼロの場合は何も描画しません。
  透明な余白の多いスプライトでは、余白のピクセルにも走査とアルファの判定のコストがかかるため、不透明な部分を囲むポリゴンを指定すると、その分だけ速くなります (``rig`` はこの方法でパーツを描画します。ポリゴンは dbones2cpp が作成します)。

処理の経路は、必要な処理の量によって変わります。

.. csv-table::
   :header: "条件", "処理"

   "平行移動のみで、同じ 16 ビットフォーマット間のコピー (``NONE``、またはアルファのない画像で ``ALPHA`` 255)", "行ごとの ``memcpy``"
   "平行移動のみで、カラーキーなし", "フォーマットの組ごとの行ループ (変換、ARGB4444 スプライトのブレンド、同じフォーマット間での不透明度付きブレンド)。それ以外 (加算など) は、64 ピクセル単位で ``Color`` を経由する"
   "拡大縮小 (``dst`` の指定、または ``SCALE`` の変換行列)、またはカラーキーあり", "軸ごとの整数 DDA。拡大時は、元の 1 ピクセルに対応する描画先のピクセル列を ``fill()`` で書き込む (コピー、カラーキー付きコピー、ARGB4444 スプライト)"
   "回転 / せん断 (``AFFINE``)", "アフィンマッピング。逆変換を 1 回計算し (FPU のないコアでは ``SHAPOGFX2D_FIXED_POINT`` により整数で計算)、各行を、画像の内側にとどまる範囲に 16.16 固定小数点で正確に切り詰めてから、ピクセルごとに ``u += du``、``v += dv`` と進める (ピクセルごとの範囲判定なし)"

- ``SCALE`` の変換行列では、領域と同じ規則で画像の角をピクセル単位に丸め、その矩形への拡大縮小として描画します。
  同じ変換での ``fillRect()`` と同じピクセルを覆います。
- アフィンマッピングでは、幅または高さが 16384 ピクセルを超える画像や、1/4096 より小さく縮小する変換では、何も描画しません (固定小数点の値を 32 ビットに収めるための制限です)。
- ポリゴンは、行の範囲をさらに狭めます。各辺は元画像の座標での半平面であり、1 つの行の上では列に対する線形の境界になります。
  そこで、呼び出し時に辺ごとの「最初の行での境界の列」と「行ごとの変化量」を計算しておき、各行では、辺ごとに積和 1 回と丸め 2 回を行います (浮動小数点。画像の外に出ないことは、矩形での切り詰めが保証します)。
- RP2040 / RP2350 では、``SHAPOGFX2D_RP2_INTERP`` (デフォルトで有効) により、ストライドが 2 のべき乗の 16 ビット画像 (幅 16 / 32 / 64 などの ARGB4444 / RGB565 スプライト) のアフィンマッピングで、SIO の補間器 ``interp0`` を使ってピクセルを参照します。
  ``interp0`` は呼び出しの間だけ退避、復元されるので、その間は割り込みハンドラから ``interp0`` を使わないでください。

.. code-block:: cpp

   // スプライトを (x, y) を中心に angle だけ回転し、1.5 倍に拡大して描画する
   g.pushState();
   g.setTransform(g2::affine2f::placement(x, y, angle, 1.5f, 1.5f,
                                          sprite.width * 0.5f, sprite.height * 0.5f));
   g.drawImage(sprite, 0, 0);
   g.popState();

   // マゼンタを透過色として描画する
   g.setColorKey(g2::Colors::MAGENTA);
   g.drawImage(sheet, 10, 10, g2::Rect{32, 0, 16, 16});
   g.clearColorKey();

   // 16x16 のスプライトの角を落とした八角形の内側だけを描画する
   static const int16_t octagon[] = {4, 0, 12, 0, 16, 4, 16, 12, 12, 16, 4, 16, 0, 12, 0, 4};
   g.drawImage(sprite, x, y, g2::Rect{0, 0, 16, 16}, octagon, 8);

ビットマップ
--------------------------------------------------------------------------------

.. code-block:: cpp

   void drawBitmap(const Texture &bitmap, int dx, int dy, Color fg,
                   Color bg = Colors::TRANSPARENT);
   void drawBitmap(const Texture &bitmap, int dx, int dy, const Rect &src, Color fg,
                   Color bg = Colors::TRANSPARENT);

GRAY1 の画像を、2 色のマスクとして描画します。1 のビットを ``fg``、0 のビットを ``bg`` で塗ります。
``bg`` が ``TRANSPARENT`` なら、0 のビットの位置は変更しません。変換行列とブレンドが適用されます。

シルエット
--------------------------------------------------------------------------------

.. code-block:: cpp

   void drawSilhouette(const Texture &img, int dx, int dy, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, const Rect &src, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, const Rect &src,
                       const int16_t *polygon, int count, Color c);          // 凸ポリゴンの内側だけ
   void drawSilhouette(const Texture &img, const Rect &dst, const Rect &src, Color c);  // 拡大縮小
   void drawSilhouette(const Texture &img, const Rect &dst, Color c);
   void drawSilhouette(const Texture &img, int dx, int dy, int dw, int dh,
                       int sx, int sy, int sw, int sh, Color c);

画像の形を色 ``c`` で塗りつぶします。描画先の各ピクセルに、``c`` のアルファに画像側のピクセルの不透明度を掛けた色を描画します。
不透明度は、ARGB4444 ではアルファ (16 段階)、カラーキーと一致するピクセルでは 0 で、ほかのフォーマットのピクセルは不透明として扱います。
画像が透明な部分には、ブレンドモードにかかわらず何も書き込みません。
ダメージを受けたキャラクターを白く光らせたり、影を落としたりする用途を想定しています。

オーバーロードは ``drawImage()`` と同じで (ポリゴン版を含みます)、変換行列、ブレンドモード、不透明度、カラーキー、クリップ、アンチエイリアスも、すべて ``drawImage()`` と同じように適用されます。
処理の経路も共通です。色をブレンド用の形に変換するのは、不透明度の段階ごとに 1 回だけで、各ピクセルでは対応する段階を参照するだけです。
そのため、速度は ARGB4444 スプライトの ``drawImage()`` とほぼ同じです (透明なピクセルでは、1 ピクセルあたりシフト 1 回と分岐 1 回)。

.. code-block:: cpp

   // 攻撃を受けたスプライトを白く光らせる (強さは白のアルファで調整する)
   g.drawImage(sprite, x, y);
   if (hitTimer > 0) g.drawSilhouette(sprite, x, y, g2::makeColor(255, 255, 255, 180));

   // 右下に落ちる半透明の影
   g.drawSilhouette(sprite, x + 2, y + 2, g2::makeColor(0, 0, 0, 96));
   g.drawImage(sprite, x, y);

テキスト
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void setFont(Font font)`` / ``Font font() const``", "フォントを設定する (``&gfxFont`` と ``&lvFont`` のどちらも渡せる。アセントと行ボックスの高さを計算する)。使えない LVGL フォントを渡すとフォントなしになる"
   "``static size_t glyphScratchBytes(Font font)``", "LVGL フォントの最大のグリフを展開するのに必要なスクラッチメモリ (GFXfont では 0)。``arenaBytes()`` の引数の目安になる"
   "``static size_t glyphScratchBytes(Font font, int outlineWidth, int shadowX = 0, int shadowY = 0)``", "拡大縮小や回転をして、縁取りと影を付けたテキストを描画する場合の必要量 (グリフの効果をアリーナに展開する。GFXfont でも同様)"
   "``void setTextColor(Color fg, Color bg = Colors::TRANSPARENT)``", "前景色と背景色。背景が ``TRANSPARENT`` でなければ、グリフのボックスを背景色で塗る"
   "``void setTextOutline(Color c, int width = 1, OutlineShape shape = OutlineShape::ROUND)``", "グリフの周囲の縁取り。幅はグリフのピクセル単位で ``width`` (1～3)、形は ``CROSS``、``SQUARE``、``ROUND``。``TRANSPARENT`` で無効になる"
   "``void setTextShadow(Color c, int dx = 1, int dy = 1)``", "グリフとその縁取りの影。グリフのピクセル単位で (dx, dy) (-4～4) だけずらす。``TRANSPARENT`` で無効になる"
   "``void clearTextEffects()``", "縁取りと影を無効にする"
   "``void setCursor(int x, int y)`` / ``vec2i cursor() const``", "カーソル (次のグリフの行ボックスの左上)"
   "``void setTextAlign(TextAlign)`` / ``TextAlign textAlign() const``", "``drawString()`` が x に対して各行をどう配置するか。``LEFT`` (デフォルト) は x から始まり、``CENTER`` は x を中心とし、``RIGHT`` は x で終わる。ステートの一部"
   "``int drawChar(int x, int y, int code, int next = 0)``", "1 文字 (コードポイント) を、行ボックスの左上を (x, y) として描画し、送り幅を返す。``next`` は次の文字 (0: なし) で、LVGL フォントのカーニングを送り幅に適用するのに使う"
   "``void drawString(const char *)``", "カーソル位置から描画し、カーソルを進める。``'\\n'`` で改行する。文字列は UTF-8 (``SHAPOGFX2D_UNICODE``、デフォルト)"
   "``void drawString(int x, int y, const char *)``", "``setCursor()`` を呼んでから描画する"
   "``TextMetrics charMetrics(int code, int next = 0) const``", "1 文字の寸法 (フォントにない文字の幅は 0)。整数だけで計算する。``next`` は ``drawChar()`` と同じ"
   "``TextMetrics textMetrics(const char *) const``", "文字列の寸法 (幅は最も広い行)。整数だけで計算する"
   "``TextMetricsF deviceCharMetrics(int code, int next = 0) const`` / ``TextMetricsF deviceTextMetrics(const char *) const``", "同じ寸法を描画先のピクセル単位で測り、float で返す (浮動小数点演算を使う)"
   "``const TextState &textState() const``", "テキストの設定を取得する"

.. code-block:: cpp

   struct TextMetrics {     // 整数 (フォントの寸法はピクセル単位なので正確)
     int width;             // 送り幅 (複数行の場合は最も幅の広い行)
     int height;            // 行ボックスの高さ + 2 行目以降の行送り
     int ascent;            // 行ボックスの上端からベースラインまで
     int lineAdvance;       // 行送り (フォントの yAdvance)
     int inkX, inkY;        // グリフ自体を囲むボックスの左上。描画位置からの相対座標
     int inkWidth, inkHeight;  // そのサイズ (見えるものがなければ 4 つとも 0)
   };

   struct TextMetricsF {    // 同じものを描画先のピクセル単位で表す (テキストの軸に沿って測るので、回転しても変わらない)
     float width;           // 変換行列の x 軸の長さを掛けたもの
     float height, ascent, lineAdvance;  // 変換行列の y 軸の長さを掛けたもの
     float inkX, inkY, inkWidth, inkHeight;  // インクボックス。同様に拡大縮小したもの
   };

``width`` と ``height`` は行ボックスの寸法です。行ボックスはカーソルの移動の単位で、通常はグリフよりも高くなります (アクセント記号やディセンダのための余白があるためです)。
インクボックスは、そのテキストのグリフのビットマップを囲む外接矩形です。描画位置の ``x``、``y`` からの相対座標で、行揃えは反映されますが、縁取りと影は含みません。
見えている部分を基準にテキストを中央に置きたい場合や、テキストにぴったり合う枠を描きたい場合に使います。

.. code-block:: cpp

   g.setTextAlign(g2::TextAlign::CENTER);
   const g2::TextMetrics m = g.textMetrics("12:34");
   const int y = box.y + (box.height - m.inkHeight) / 2 - m.inkY;   // 数字をボックスの中央に置く
   g.drawString(box.x + box.width / 2, y, "12:34");

寸法は、描画関数に渡す座標の単位 (変換行列を適用する前) なので、変換行列を使ったテキストの配置にそのまま利用できます。
``charMetrics()`` / ``textMetrics()`` は浮動小数点を使わないため、FPU のないコア (Cortex-M0+、ESP8266 など) でも低コストです。
``deviceCharMetrics()`` / ``deviceTextMetrics()`` は、描画先サーフェス上でのサイズが必要なときにだけ使ってください (変換行列の軸の長さを求めるために、平方根などの浮動小数点演算を行います)。

カーソルは **行ボックスの左上** を指します。
GFXfont の場合、``setFont()`` がすべてのグリフを調べて、ベースラインより上の最大の高さ (アセント) とボックスの高さを求め (LVGL フォントでは ``line_height`` と ``base_line`` から直接求めます)、グリフをベースライン基準で配置します。
この規則により、フォントを切り替えても、同じ ``y`` を渡せば上端が揃います。
拡大縮小と回転は変換行列で行います (整数倍率の設定はありません)。

文字列は UTF-8 として解釈します (``SHAPOGFX2D_UNICODE=0`` でビルドすると、1 バイトが 1 文字になります)。
UTF-8 として不正なバイトは Latin-1 の文字として扱うので、ASCII や Latin-1 の文字列はそのまま使えます。
LVGL フォントでは、グリフ間のカーニングが送り幅に含まれます (``textMetrics()`` と ``drawString()`` では自動的に、``charMetrics()`` / ``drawChar()`` では ``next`` によって)。
フォントの種類と使い方は :doc:`fonts` を参照してください。

縁取りと影
--------------------------------------------------------------------------------

``setTextOutline()`` はグリフの周囲に縁取りを、``setTextShadow()`` はグリフと縁取りの影を、それぞれ専用の色で描画します (デフォルトの ``TRANSPARENT`` では無効です。``clearTextEffects()`` は両方を無効にします)。
テキストを少しずつずらして何度も描く方法の代わりになります。その方法では、ずらした回数だけグリフを描くコストがかかるうえ、半透明の縁が重なる部分で何度もブレンドされてしまいます。

- 縁取りの幅 (1～3) と影のオフセット (-4～4) はグリフのピクセル単位なので、変換行列を使うと、効果もテキストと一緒に拡大縮小、回転します。
- 縁取りの形は、``CROSS`` (``|dx| + |dy| <= width``)、``SQUARE`` (``|dx|`` と ``|dy| <= width``)、``ROUND`` (``dx * dx + dy * dy <= width * width``。デフォルト。幅 1 では ``CROSS`` と同じ) です。
- ``drawString()`` は、文字列全体を 1 層ずつ、影、縁取り、グリフの順に描画します。そのため、縁取りが次のグリフを覆うことはありません。
- 縁取りはグリフの不透明なピクセルには触れず、アンチエイリアスされたグリフの縁は縁取りの上にブレンドされます。影は、グリフや不透明な縁取りの下には描画されません。
- 変換なしのテキストではメモリは不要です。拡大縮小や回転をする場合は、グリフごとの効果をアリーナに展開します。必要なサイズは ``glyphScratchBytes(font, width, dx, dy)`` で求めてください。
  容量が足りない場合は、代わりにグリフをすべてのオフセットで描画します。
- (効果の余白を含めて) クリップ範囲の行から完全に外れた文字列は、カーソルを動かすだけです。そのため、ラベルをフレームのすべてのストリップで描画しても、ほかのストリップではほとんどコストがかかりません。

.. code-block:: cpp

   g.setTextColor(g2::Colors::WHITE);
   g.setTextOutline(g2::makeColor(20, 30, 40, 150), 1, g2::OutlineShape::CROSS);  // 半透明の暗い縁
   g.setTextShadow(g2::makeColor(0, 0, 0, 96), 2, 2);
   g.drawString(8, 8, "34.5 fps");
   g.clearTextEffects();

.. code-block:: cpp

   // 右揃え: 文字列の各行が指定した x で終わる
   g.setFont(&g2::ShapoSansP_s12c09a01w02);
   g.setTextAlign(g2::TextAlign::RIGHT);
   g.drawString(box.right() - 8, box.y + 4, "12.3 s\n4 fps");
   g.setTextAlign(g2::TextAlign::LEFT);

   // (x, y) から 2 倍で描画する
   g.pushState();
   g.translate(x, y);
   g.scale(2);
   g.drawString(0, 0, "x2");
   g.popState();

ベクターグラフィックス
================================================================================

パス (直線とベジェ曲線) をブラシ (単色とグラデーション) で塗りつぶしたり、指定した幅でストロークしたりする ``fillPath()`` / ``strokePath()`` / ``drawPath()`` / ``strokePolyline()``、SVG から変換したピクチャを描画する ``drawPicture()``、ブラシ、ストローク、アンチエイリアスのステート (``setFillBrush()``、``setStrokeStyle()``、``setAntialias()`` など) については、:doc:`vg` を参照してください。

``setAntialias(true)`` では、領域の塗りつぶし (``fillRect()``、``fillEllipse()``、``fillRoundRect()``、``fillPolygon()`` と、それらを使う円や三角形) と、線や輪郭など (``drawLine()`` の仲間、``drawEllipse()`` / ``drawArc()`` / ``drawRoundRect()``、``drawRect()`` の枠、``fillSector()``、``fillRing()`` / ``fillRingSector()``) も、同じラスタライザでアンチエイリアスされます。
変換されたテキストとビットマップは 2×2 のサンプリングで縁が滑らかになり、変換された画像はバイリニア補間と輪郭のカバレッジを使って描画されます。

GraphicsState2D / TextState
================================================================================

.. code-block:: cpp

   enum class FontKind : uint8_t { NONE, GFX, LVGL };
   struct Font {                 // font.hpp: const GFXfont * / const lv_font_t * / nullptr から暗黙に構築される
     const void *data;
     FontKind kind;
     const GFXfont *gfx() const;    // GFXfont ならそのポインタ、そうでなければ nullptr
     const lv_font_t *lvgl() const; // LVGL フォントならそのポインタ、そうでなければ nullptr
     explicit operator bool() const;
   };

   struct TextState {
     Font font;
     Color color, background;
     int cursorX, cursorY, lineStartX;
     int16_t ascent, lineHeight;
   };

   struct GraphicsState2D {
     affine2f transform;
     TextState text;
     Color colorKey;
     vg::Brush fillBrush, strokeBrush;              // ベクター描画のブラシ
     vg::StrokeStyle strokeStyle;                   // ベクター描画のストローク
     ucoord_t clipX, clipY, clipWidth, clipHeight;   // SHAPOGFX_COORD_BITS に応じて 8 / 16 ビット
     BlendMode blendMode;
     uint8_t opacity;
     bool colorKeyEnabled;
     bool antialias;                                // ベクター描画と領域の塗りつぶしのアンチエイリアス (デフォルトは false)
   };

``pushState()`` は、この構造体全体をアリーナに積みます (32 ビットのターゲットでは 1 段あたり 112 バイト、デフォルトの 16 段で約 1.8 KB)。
``setState()`` に渡したクリップ矩形は、描画先サーフェスとの共通部分がとられ、行列の種類は改めて判定されます。

実装上の注意
================================================================================

- 描画関数は、フォーマットによる分岐を呼び出しごと (または行ごと) に 1 回だけ行い、ピクセルのループはテンプレートでフォーマットごとに特殊化されています。
- 図形のブレンドの分岐は、1 行分のスパンを塗る関数 1 か所に集約されています (不透明な塗りつぶしが最初の分岐です)。
  色とブレンドの設定を描画先のネイティブ値と重みに変換するのは、呼び出しごとに 1 回だけです。
- 楕円と角丸矩形は行ごとの水平方向の範囲で表し、輪郭は「上下の隣り合う行の両方には覆われていない部分 + 端点」として描画します。
  軸に平行な楕円では整数の平方根を使い (1 行に 1 回)、回転した楕円では浮動小数点で 2 次方程式を解きます (1 行に平方根 1 回)。
- 回転した角丸矩形は、角を弦で近似した凸ポリゴンとして塗りつぶし、輪郭はそのポリゴンの行ごとの範囲から描画します。
- 円弧と扇形は、角度の範囲の両側を、方向ベクトルを 1 回だけ整数に丸めた半平面として表し、楕円の各行を整数の除算 2 回で切り詰めます。
- テキストとビットマップは、画像と同じ拡大縮小とアフィンの走査を使って 1 ビットのマスクとして描画し、同じビットが続く区間をスパンにします。
  変換行列のない不透明なテキストは、ピクセルごとに直接書き込みます。
