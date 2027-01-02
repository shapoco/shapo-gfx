ベクターグラフィックス (vg)
################################################################################

ヘッダ: ``shapoco/gfx2d/vg.hpp`` (``graphics2d.hpp`` からインクルードされます)

``shapoco::gfx2d::vg`` は、直線とベジェ曲線からなるパスを、ブラシ (単色またはグラデーション) で塗りつぶしたり、指定した幅、線端、角の形状でストロークしたり、ピクチャ (シェイプの列) として扱ったりするためのデータ型を提供します。
描画には、``Graphics2D`` の ``fillPath()``、``strokePath()``、``drawPicture()`` を使います。
データは ``static const`` の構造体としてフラッシュに置くことができ、:doc:`../tools/svg2cpp` で SVG から生成するか、``PathBuilder`` で組み立てます。
名前は SVG 固有のものではなく、ベクター形式一般のものを使っています。

.. code-block:: cpp

   #include "shapoco/gfx2d/gfx2d.hpp"
   #include "logo.hpp"                          // svg2cpp の出力 (名前空間 logo)

   namespace g2 = shapoco::gfx2d;
   namespace vg = shapoco::gfx2d::vg;

   void frame(g2::Graphics2D &g) {
     g.setTransform(g2::affine2f::translation(20, 20).scale(2));
     g.drawPicture(logo::picture);              // 2 倍に拡大しても曲線は滑らか

     // 手作業で組み立てる
     uint8_t ops[16]; float coords[64];
     vg::PathBuilder pb(ops, 16, coords, 64);
     pb.roundRect(0, 0, 100, 40, 8, 8);
     g.resetTransform();
     g.setFillColor(0xFF4080FF);
     g.setStrokeColor(g2::Colors::WHITE);
     g.setStrokeStyle(vg::strokeStyle(2, vg::LineCap::ROUND, vg::LineJoin::ROUND));
     g.drawPath(pb.path());                     // 塗りつぶしてからストローク
   }

座標は ``affine2f`` と同じく連続座標です。矩形 ``(x, y)-(x + w, y + h)`` の辺をなぞるパスは、``Rect{x, y, w, h}`` のピクセルを塗りつぶします。
曲線は描画時に、現在の変換行列に合わせた細かさで折れ線に分割されるため、拡大してもギザギザになりません。

データ構造
================================================================================

.. code-block:: cpp

   enum class PathOp : uint8_t { MOVE, LINE, QUAD, CUBIC, CLOSE };   // 座標の数は 2, 2, 4, 6, 0
   enum class FillRule : uint8_t { NONZERO, EVEN_ODD };

   struct Path {
     const uint8_t *ops;        // PathOp の列
     const float *coords;       // 各 op の座標 (それぞれ pathOpCoords(op) 個)
     uint16_t opCount, coordCount;
     FillRule rule;
     uint8_t pad[3];
     RectF bounds;              // 制御点を含む点の範囲。空なら描画時に計算される
   };

   enum class GradientKind : uint8_t { LINEAR, RADIAL };
   enum class Spread : uint8_t { PAD, REFLECT, REPEAT };   // 両端の外側: 端の色 / 折り返し / 繰り返し
   struct GradientStop { float offset; Color color; };     // offset は 0～1 の昇順
   struct Gradient {
     GradientKind kind; Spread spread; uint8_t stopCount, pad;
     const GradientStop *stops;
     affine2f toGradient;       // 描画座標 → グラデーション座標 (後述)
   };
   struct Brush { Color color; const Gradient *gradient; };   // gradient が nullptr なら単色

   enum class LineCap : uint8_t { BUTT, ROUND, SQUARE };
   enum class LineJoin : uint8_t { MITER, ROUND, BEVEL };
   struct StrokeStyle { float width; LineCap cap; LineJoin join; uint8_t pad[2]; float miterLimit; };

   enum class ShapeKind : uint8_t { PATH, IMAGE, TEXT };
   enum ShapeFlags : uint8_t { SHAPE_FILL_CURRENT_COLOR = 1, SHAPE_STROKE_CURRENT_COLOR = 2,
                              SHAPE_STROKE_CURRENT_WIDTH = 4 };
   struct Text { const char *text; Font font; float x, y; };   // (x, y) はベースライン
   struct Shape {
     ShapeKind kind; uint8_t flags, pad[2];
     const void *data;          // kind に応じて const Path * / const Texture * / const Text *
     Brush fill, stroke;        // stroke は PATH 専用
     StrokeStyle strokeStyle;
     affine2f transform;        // シェイプ空間 → ピクチャ空間
     const RectF *clip;         // ピクチャ空間でのクリップ矩形。nullptr: なし
   };
   struct Picture { const Shape *shapes; uint16_t shapeCount, features; RectF bounds; };

Path
--------------------------------------------------------------------------------

最初の op を除き、どの op も現在の点から続きます。
``CLOSE`` の直後 (または先頭) にある ``LINE`` / ``QUAD`` / ``CUBIC`` は、最後の ``MOVE`` の点から始まります。
塗りつぶしではすべてのサブパスが閉じられ、ストロークでは ``CLOSE`` で終わるサブパスだけが閉じられます。
重なった領域の扱いは、``NONZERO`` (SVG のデフォルト。巻き数を数える) または ``EVEN_ODD`` (交互に塗る) で決まります。

Brush
--------------------------------------------------------------------------------

単色またはグラデーションです (グラデーションの場合、``color`` の α が不透明度になり、RGB は無視されます)。
グラデーションは独自の座標系を持ちます。``LINEAR`` は x 軸に沿って 0 から 1 まで、``RADIAL`` は原点から単位円まで変化します。
``toGradient`` は、描画座標 (``Graphics2D`` の変換行列を適用する前) をこの座標系に写します。これにより、2 点間の線形グラデーションも、楕円形や斜めに歪んだ放射状グラデーションも、同じ仕組みで表せます。
よく使うものは、``linearGradient(p0, p1, stops, n, spread)`` と ``radialGradient(center, radius, stops, n, spread)`` で作成できます。

Stroke
--------------------------------------------------------------------------------

``width`` はパスを中心とする幅で、描画座標で指定します。そのため、変換行列によって拡大縮小されます (縦横の倍率が異なる場合も正しく処理されます)。
線端は ``BUTT`` / ``ROUND`` / ``SQUARE``、角は ``MITER`` / ``ROUND`` / ``BEVEL`` です。
``miterLimit`` の意味は SVG と同じです (マイターの先端が角から ``miterLimit × width / 2`` より離れる場合は BEVEL になります)。
長さゼロのサブパス (同じ点への ``M L``、または ``M Z``) では、``ROUND`` なら円形の点、``SQUARE`` なら正方形が描かれます。``MOVE`` だけのサブパスでは何も描かれません (SVG と同じです)。
破線には対応していません (静的な破線は、svg2cpp がサブパスに分割します)。

Picture
--------------------------------------------------------------------------------

シェイプは順番に描画されます。
``SHAPE_FILL_CURRENT_COLOR`` / ``SHAPE_STROKE_CURRENT_COLOR`` の付いたシェイプでは、ブラシの色の RGB が、``drawPicture()`` に渡した色に置き換えられます (SVG の ``currentColor`` に相当。rig ではスロットの色)。α とグラデーションは維持されます。
``SHAPE_STROKE_CURRENT_WIDTH`` の付いたシェイプでは、ストロークの幅が、``drawPicture()`` に渡した幅に置き換えられます (rig ではスロットのストローク幅で、アニメーションさせることができます)。
``clip`` は ``Graphics2D`` のクリップ矩形として適用されるため、回転しているときは外接矩形になります。
``IMAGE`` は、テクスチャをシェイプ空間の ``(0, 0)-(width, height)`` に配置し (変換行列を通した ``drawImage()`` と同じです)、``fill.color`` の α を不透明度とします。
``TEXT`` は、``text`` をビットマップフォント ``font`` (GFXfont または LVGL フォント。nullptr ならコンテキストのフォント) で、``fill.color`` の色で描画します (``(x, y)`` がベースラインになります)。

フォーマットのバージョン
--------------------------------------------------------------------------------

新しいバージョンで構造体にメンバーが増えても、以前に生成したヘッダはそのままコンパイルできます。
``Picture::features`` に、``SUPPORTED_FEATURES`` にないビット (そのバージョンが対応していない機能) が立っているピクチャは描画されません。

PathBuilder
================================================================================

利用者が用意した配列の中に ``Path`` を組み立てます。容量を超えた op は破棄され、``overflowed()`` が true になります。

.. csv-table::
   :header: "関数", "説明"

   "``PathBuilder(ops, opCapacity, coords, coordCapacity)``", "書き込み先の配列とその容量"
   "``moveTo`` / ``lineTo`` / ``quadTo`` / ``cubicTo`` / ``close``", "op を 1 つ追加する (メソッドチェーンが可能)"
   "``rect(x, y, w, h)`` / ``roundRect(x, y, w, h, rx, ry)``", "矩形、角丸矩形 (角は 3 次ベジェ曲線)"
   "``ellipse(cx, cy, rx, ry)`` / ``circle(cx, cy, r)``", "楕円 (3 次ベジェ曲線 4 本)、円"
   "``arc(cx, cy, rx, ry, startAngle, endAngle)``", "楕円弧 (角度は ``drawArc()`` と同じく媒介変数の角度で、時計回り)。現在の点から始点への直線 (パスが空なら moveTo) に、それぞれ 1/4 周以下の 3 次ベジェ曲線が続く"
   "``polyline(points, n, closed)``", "折れ線 (閉じればポリゴン)"
   "``Path path(FillRule = NONZERO) const``", "ここまでに組み立てた ``Path`` (``bounds`` は計算済み)"

``pathBounds(path)`` は、制御点を含む点の範囲を返します。

Graphics2D でのベクター描画
================================================================================

ブラシ、ストロークのスタイル、アンチエイリアスのフラグはステートの一部で、``pushState()`` / ``popState()`` で保存、復元されます。

.. csv-table::
   :header: "メンバー", "説明"

   "``void setAntialias(bool)`` / ``bool antialias() const``", "アンチエイリアス (デフォルトは false)。ベクター描画とほかの描画関数に適用される (後述)"
   "``void setFillBrush(const vg::Brush &)`` / ``setFillColor(Color)`` / ``fillBrush()``", "塗りつぶしのブラシ (デフォルトは不透明の白)"
   "``void setStrokeBrush(const vg::Brush &)`` / ``setStrokeColor(Color)`` / ``strokeBrush()``", "ストロークのブラシ"
   "``void setStrokeStyle(const vg::StrokeStyle &)`` / ``setStrokeWidth(float)`` / ``strokeStyle()``", "ストロークのスタイル (デフォルトは幅 1、BUTT、MITER、4)"
   "``void fillPath(const vg::Path &)``", "塗りつぶしのブラシで塗る"
   "``void strokePath(const vg::Path &)``", "ストロークのブラシとスタイルでストロークする"
   "``void drawPath(const vg::Path &)``", "塗りつぶしてからストロークする"
   "``void strokePolyline(const vec2f *, int n, bool closed = false)``", "折れ線を、直線からなるパスとしてストロークする (64 点を超えると分割される)"
   "``void drawPicture(const vg::Picture &, Color currentColor = BLACK, float currentStrokeWidth = 1)``", "ピクチャのシェイプを、それぞれのブラシで描画する。描画後もステートは変わらない"

いずれも、変換行列、クリップ矩形、ブレンドモード、不透明度に従います。

``fillRect()`` など、``Color`` を引数に取る関数はブラシを使いません。

アンチエイリアス
--------------------------------------------------------------------------------

``setAntialias(true)`` (デフォルトは OFF) にすると、輪郭のピクセルが、図形に覆われた割合に応じてブレンドされます。
ベクター描画だけでなく、``Graphics2D`` のほかの描画関数にも適用されます。

.. csv-table::
   :header: "対象", "アンチエイリアス時の描画"

   "パス、ピクチャ", "塗りつぶしとストロークの輪郭が滑らかになる"
   "塗りつぶし: ``fillRect()``、``fillEllipse()``、``fillRoundRect()``、``fillPolygon()``、``fillSector()``、``fillRing()`` など", "同上"
   "線と輪郭: ``drawLine()``、``drawPolygon()``、``drawEllipse()``、``drawArc()``、``drawRoundRect()``、``drawRect()`` など", "滑らかな線になる。幅は変わらず、輪郭は塗りつぶしの内側に収まる"
   "拡大縮小や回転をしたテキストとビットマップ", "縁が 5 段階の階調になる (2 ビット以上の LVGL フォントではバイリニア補間)"
   "拡大縮小や回転をした画像、ポリゴンで切り抜いた画像", "バイリニア補間され、輪郭も滑らかになる。透明な部分やカラーキーの色はにじまない"

次の場合は、アンチエイリアスを有効にしても結果は変わりません。

- ブレンドモードが ``NONE`` (上書き) の塗りつぶしと線
- 平行移動だけが適用された整数座標の矩形と枠、水平線と垂直線 (もともとピクセルの境界に揃っているため)
- 変換なし、または平行移動だけのテキスト、ビットマップ、(ポリゴンで切り抜かない) 画像
- 頂点が 64 個を超える ``fillPolygon()``

線の頂点や、ストロークの線分が重なる部分は、半透明でも二重に塗られません。

アンチエイリアスにはコストがかかります。塗りつぶしと線は約 2 倍、画像のバイリニア補間は 5～7 倍です (ホスト PC での測定)。

メモリ
--------------------------------------------------------------------------------

パスの描画には、アリーナのスクラッチメモリが使われます。

- エッジ 1 本あたり 18 バイト。曲線は、変換後の長さが ``L`` ピクセルなら約 ``sqrt(1.5 L)`` 本 (最大 64 本) の線分に分割されます。ストロークでは、線分 1 本あたり約 7 本のエッジが必要です。
- アンチエイリアスでは、さらにパスの幅 1 ピクセルあたり 2 バイト。

メモリが足りなくても描画はされますが、次のように品質が下がります。

- 塗りつぶしの曲線が粗くなります。
- それでも足りなければ、パスが部分に分けて描画されます。凹のある形では切り分けた線が、半透明では部分同士の継ぎ目が見えることがあります。
- アリーナがない場合は、幅 128 ピクセルを超えるパスにアンチエイリアスがかかりません。

1 スキャンラインあたりの交点は、最大 64 個です。

コンパイル時オプション
================================================================================

``SHAPOGFX2D_ANTIALIAS=0`` (デフォルトは 1) にすると、アンチエイリアスのコードが取り除かれます。
``setAntialias()`` を呼んでも効果はありません。

コードサイズと性能の目安
================================================================================

ベクター描画のコードは、Cortex-M33 で 26.0 KB、Cortex-M0+ で 31.4 KB です (``-O2``)。
塗りつぶしと線がアンチエイリアスのために参照するので、``Graphics2D`` を使うすべてのプログラムにリンクされます。
このほか、テキスト、ビットマップ、画像のアンチエイリアスが 11.4 KB を占めます。
使わない場合は、``SHAPOGFX2D_ANTIALIAS=0`` で減らせます。

AA を ON にした demorig の 1 フレームのコストは、ホスト PC での測定で OFF のときの約 7 倍です。そのほとんどは、キャラクターの画像のバイリニア補間です。
ストロークのコストは線分の数に比例し、角や線端を丸くすると増えます。

複雑なイラストを毎フレーム描画するのは、組込みシステムには向いていません。
静的な絵なら、一度だけ ``Surface`` に描画しておき、``drawImage()`` で使うほうが低コストです。
