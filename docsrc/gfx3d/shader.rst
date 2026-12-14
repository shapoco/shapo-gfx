カスタムシェーダー
################################################################################

頂点の処理とスパン (横 1 行の連続したピクセル) の塗りつぶしを、マテリアル単位でアプリケーションの関数に
置き換えられます。ヘッダは ``shapoco/gfx3d/shader.hpp`` です。

既定では無効です。ライブラリを ``SHAPOGFX3D_SHADER=1`` (ESP-IDF では ``CONFIG_SHAPOGFX3D_SHADER=y``) で
ビルドしてください。無効のライブラリでもシェーダー付きのシーンはコンパイルでき、標準の描き方になります。

ブラウザで動くサンプル `shader3d <../../example/shader3d/>`__ で、水面・氷・岩・金属・草・爬虫類の鱗・溶岩・トゥーン・木目の
シェーダーを試せます。モデルと光の向きはドラッグで動かせます。ソースは
`example/common/shader3d/shaders.cpp <https://github.com/shapoco/shapo-gfx/blob/main/example/common/shader3d/shaders.cpp>`__
です (解説は :doc:`../samples`)。

.. code-block:: cpp

   #include "shapoco/gfx3d/shader.hpp"

   // 画面の行ごとに色を変える
   static void stripes(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
     if (a.screenY & 4) a.setColor(g2::RED);
     ctx.drawStandard(a);
   }
   static const g3::Shader STRIPES = {nullptr, stripes};

   g3::Material mat = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
   mat.shader = &STRIPES;

Shader
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``VertexShader vertex``", "頂点シェーダー。nullptr なら標準の頂点処理"
   "``SpanShader span``", "スパンシェーダー。nullptr なら標準の塗りつぶし"
   "``void *user``", "両方のシェーダーに渡る任意のポインタ"
   "``uint32_t flags``", "``ShaderFlags`` の組み合わせ"

マテリアルと同じく ``endRender()`` まで有効である必要があります。対象は三角形だけで、点と線は標準の描き方になります。
スパンシェーダーを持つ ``Shader`` は 1 シーンに 7 個 (``SPAN_SHADER_MAX``) まで使えます。それを超えた分は標準の
塗りつぶしになり、``Stats::shadersDropped`` に数えます。

頂点シェーダー
================================================================================

.. code-block:: cpp

   void vertexShader(const g3::VertexShaderContext &ctx, const g3::Vertex &in,
                     uint16_t index, g3::VertexOut &out);

``putPrimitive()`` の中で、頂点ごとに 1 回呼ばれます (頂点キャッシュが効きます)。

.. csv-table::
   :header: "``VertexOut``", "初期値", "説明"

   "``position``", "頂点の座標", "モデル空間。変換と投影はライブラリが行う"
   "``viewOffset``", "0", "ビュー空間で足すオフセット。ビルボードの展開用"
   "``color``", "白", "0〜1。そのまま格納され、ライト・頂点色・不透明度は適用されない"
   "``uv``", "頂点の UV", "``Vertex::uv`` と同じ単位。``ENV_MAP`` でも頂点の UV が入っている"

ライティングは自動では行いません。標準と同じ色は ``ctx.shade(in)``、環境マップの UV は ``ctx.environmentUV(in)`` で
得られます。ほかに ``modelView`` (現在の行列)、``material``、``user``、``viewPosition()``、``viewNormal()``、
ライトの値が使えます。

インタフェースは ``SHAPOGFX3D_FIXED_POINT=1`` でも float です。頂点シェーダー付きのマテリアルの頂点だけを変換するので、
FPU のないコアではその分遅くなります。

スパンシェーダー
================================================================================

.. code-block:: cpp

   void spanShader(const g3::SpanShaderContext &ctx, g3::SpanArgs &args);

``render()`` の中で、実際に見えるスパンごとに呼ばれます。``args`` はシェーダー専用のコピーなので書き換えて構いません。

.. csv-table::
   :header: "``SpanArgs``", "説明"

   "``row``, ``format``", "描画先の行の先頭 (ピクセル 0) と形式"
   "``x``, ``n``", "行の中の最初のピクセルとピクセル数"
   "``screenX``, ``screenY``", "最初のピクセルの画面上の位置"
   "``r, g, b``, ``dr, dg, db``", "頂点色 (0〜255 の 16.16) と 1 ピクセルあたりの増分"
   "``u, v``, ``du, dv``", "テクスチャ座標 (テクセル単位の 16.16) と増分。スパンの両端で正確、間は線形"
   "``z``, ``dz``", "NDC 深度 (8.24、小さいほど手前) と増分。``NO_DEPTH`` のレイヤでは 0"
   "``texture``, ``log2w``, ``log2h``", "テクスチャとそのサイズの対数。なければ nullptr"
   "``blend``, ``alpha64``", "ブレンドモードと不透明度 (0〜64)"
   "``ctx``", "レンダコンテキストの番号"
   "``user``", "``Shader::user``"

``ctx.drawStandard(args)`` は、``args`` の内容で標準の塗りつぶしを行います。何度呼んでもよく、次のような使い方ができます。

- ``setColor()`` / ``setTexture()``、``blend``、``alpha64`` を書き換えて描く
- ``first(k)`` と ``advance(k)`` でスパンを分けて描く
- 重ね描きする (下の例)
- ``row`` / ``x`` / ``format`` を自前の行バッファに向けて描き、加工してから書き出す

範囲のクリップは行わないので、``x`` と ``n`` は行の中に収めてください。

.. code-block:: cpp

   // 標準の絵の上に、距離に応じた霧を重ねる
   static void fog(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
     ctx.drawStandard(a);
     a.setTexture(nullptr);
     a.setColor(FOG_COLOR);
     a.blend = g3::BlendMode::ALPHA;
     a.alpha64 = fogAt(a.z);  // 0〜64
     ctx.drawStandard(a);
   }

ピクセル単位で書くときは ``texelAt()``、``readPixel()``、``writePixel()`` がどの形式でも使えます。ピクセルごとに形式を
判定するので、速さが必要なら ``(uint16_t *)args.row + args.x`` や ``gfx2d`` のカーソルを直接使ってください。

注意点
--------------------------------------------------------------------------------

- 不透明なマテリアル (``BlendMode::NONE`` で、テクスチャが ARGB4444 でないもの) は背後を描かないので、
  **全ピクセルを書く必要があります**。ピクセルを抜いたり背後と混ぜたりするなら ``ALPHA`` か ``ADD`` にします。
- コンテキストを分けて 2 コアで描画すると、シェーダーも同時に動きます。作業領域は ``args.ctx`` で分けてください。
- テクスチャ付きの ``u, v`` には、三角形ごとに異なるテクスチャサイズの整数倍のずれがあります。
- 透視補正レベル 2 でも、シェーダー付きのスパンはレベル 1 と同じ補正になります。
- RP2040 / RP2350 では interpolator を使えますが、``drawStandard()`` が ``interp0`` / ``interp1`` を上書きします。
  シェーダーは RAM に置いてください (``__not_in_flash_func``)。

頂点シェーダーからスパンシェーダーへ値を渡す
================================================================================

色 (8 bit x 3、線形補間) と UV (16.16 x 2、透視補正付き) は、任意の値の受け渡しに使えます。
``ShaderFlags::UV`` を付けると、テクスチャのないマテリアルでも UV が補間されます。このとき UV の 1.0 は
``SpanArgs`` では 65536 で、範囲は ±30000、繰り返しの処理はされません。
三角形のレコードはテクスチャ付きと同じ大きさになります。
