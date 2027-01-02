Graphics3D API
################################################################################

ヘッダ: ``shapoco/gfx3d/gfx3d.hpp``

データ構造
================================================================================

Vertex / VertexBuffer
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Vertex {
     vec3f position;
     vec3f normal;
     vec2f uv;            // 環境マッピングでは使わない
     gfx2d::Color color;  // ARGB8888。MaterialFlags::VERTEX_COLOR で使う (アルファは無視)
   };
   constexpr gfx2d::Color VERTEX_WHITE = 0xFFFFFFFFu;

   // 16 バイトに詰めた頂点。フラッシュ上のモデルデータを小さくする
   struct PackedVertex {
     int16_t position[3];  // 座標 = 値 * VertexBuffer::scale + bias
     int16_t uv[2];        // 1/1024 単位 (範囲は -32～32)
     int8_t normal[3];     // 1/127 単位
     uint8_t color[3];     // R, G, B
   };

   // 法線マップ用の接線 (glTF の TANGENT)。xyz: u が増える方向、モデル空間、1/127 単位
   // w: 向き +127 / -127。従接線 = cross(normal, xyz) * w (v が減る方向)
   struct PackedTangent {
     int8_t xyz[3];
     int8_t w;
   };

   struct VertexBuffer {
     uint16_t vertexCount;
     const Vertex *vertices;                // nullptr なら packed を使う
     const PackedVertex *packed = nullptr;  // 16 バイトの頂点
     const FixedVertex *fixed = nullptr;    // 28 バイトの固定小数点頂点。上の 2 つがどちらも nullptr の場合に使う
     vec3f scale = {1, 1, 1};               // packed の座標のスケール
     vec3f bias = {0, 0, 0};                // packed の座標のオフセット
     const PackedTangent *tangents = nullptr;  // 頂点ごとに 1 つ、または nullptr。頂点シェーダー専用
     const SkinVertex *weights = nullptr;      // 頂点ごとに 1 つ、または nullptr: ジョイントとウェイト (SHAPOGFX3D_SKIN)
   };

   // スキニングする頂点のジョイント: setSkin() の行列のインデックスと、合計が 255 になるウェイト。
   // ウェイトの大きい順に並べる (使わないものは 0 で、最後に置く)
   struct SkinVertex {
     uint8_t joints[4];
     uint8_t weights[4];
   };

``VertexBuffer`` は、36 バイトの ``Vertex`` と 16 バイトの ``PackedVertex`` のどちらの要素も保持できます。
詰めた頂点の座標は、プリミティブのバウンディングボックスを 65534 段階に分割した精度で、法線は約 1% の誤差で単位長になります。どちらも出力フォーマットの分解能より十分に細かい精度です。
デコードは頂点ごとに 1 回だけなので (頂点キャッシュが吸収します)、フラッシュの使用量を減らす目的で使えます。
``bin/gltf2cpp --vertex-format packed`` は、この形式で出力します (:doc:`../tools/gltf2cpp`)。

``VertexBuffer`` は、どの形式を指す場合でも ``packed``、``fixed``、スケールとオフセット、``tangents``、``weights`` を持つため、32 ビットのターゲットで 48 バイトになります (ポインタと個数だけなら 8 バイトです)。
``Vertex`` を使うバッファではこの 40 バイトが余分にかかり、詰めた頂点では 1 頂点あたり 20 バイト節約できます。
1 つのプリミティブに 2 頂点以上あれば詰めた方が小さくなりますが、数頂点だけのプリミティブが多いモデルでは、効果はわずかです。

``weights`` を持つバッファは、スキニングの対象です。``SHAPOGFX3D_SKIN`` を有効にすると、頂点は取得されるときに ``setSkin()`` のジョイント行列で動かされます (後述の「スキニング」と :doc:`rig` を参照)。
オプションが無効の場合や行列がない場合は、格納されたまま、バインドポーズで描画されます。

Texture
--------------------------------------------------------------------------------

``gfx2d::Texture`` をそのまま使います (:doc:`../gfx2d/surface`)。有効にしたフォーマットであればどれでも使えますが、幅と高さは 2 のべき乗でなければなりません。

Material
--------------------------------------------------------------------------------

.. code-block:: cpp

   namespace MaterialFlags {
   constexpr uint32_t TEXTURE = 1u << 0;       // テクスチャを使う
   constexpr uint32_t ENV_MAP = 1u << 1;       // テクスチャをワールド全方向の環境マップとして使う
   constexpr uint32_t DOUBLE_SIDED = 1u << 2;  // 両面を描画する (裏面カリング無効)
   constexpr uint32_t VERTEX_COLOR = 1u << 3;  // Vertex::color を乗算する
   }

   struct Material {
     colorf diffuse;          // 拡散色。a は不透明度
     colorf ambient;          // 環境色
     const Texture *texture;  // 使わない場合は nullptr
     BlendMode blendMode;     // NONE, ALPHA, ADD
     uint8_t alphaCutoff;     // 予約 (MASK のアルファしきい値)。現在は 0
     uint8_t wrap;            // 予約 (テクスチャのラップ / サンプリング)。現在は 0
     uint8_t shininess;       // 予約 (鏡面反射の指数)。現在は 0
     uint32_t flags;          // MaterialFlags の組み合わせ
     const Shader *shader = nullptr;  // カスタムシェーダー (オプション。「カスタムシェーダー」の章を参照)
     const Texture *normalMap = nullptr;  // 接空間の法線マップ (オプション)。カスタムシェーダー専用
   };

``alphaCutoff`` / ``wrap`` / ``shininess`` は以前パディングだった場所にあり、レンダラはこれらを読みません (:doc:`scene` の「将来の拡張のための予約」を参照)。

``normalMap`` は glTF の ``normalTexture`` です (x は接線方向、y は従接線方向、z は面の外向きで、それぞれ -1～1 を 0～255 として格納)。
``VertexBuffer::tangents`` とともに、:doc:`shader` のために受け渡されます。ピクセル単位のライティングは、対象とするマイコンのスパン処理では負荷が大きすぎるため、レンダラ自身はどちらも無視します。
マップをどこまで使うかはシェーダーが決めます。頂点シェーダーは ``ctx.tangent()`` で接線を読み、スパンシェーダーはこのマップや独自のテクスチャをサンプリングします。

.. code-block:: cpp

   static const g3::Material matGlass = {
       {0.4f, 0.7f, 1.0f, 0.45f}, {0.4f, 0.7f, 1.0f, 1.0f},
       nullptr, g3::BlendMode::ALPHA,  0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED,
   };

Primitive
--------------------------------------------------------------------------------

.. code-block:: cpp

   enum class PrimitiveType : uint8_t {
     TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN,   // ライティング、テクスチャ、カリングあり
     POINTS, LINES, LINE_STRIP, LINE_LOOP       // ライティングなし、1 px (点は pointSize)、カリングなし
   };

点と線については、:doc:`concepts` の「点と線」を参照してください。

.. code-block:: cpp

   struct Primitive {
     PrimitiveType type;
     uint8_t flags;             // 予約 (プリミティブ単位のオプション)。現在は 0
     uint16_t indexCount;
     const VertexBuffer *vertexBuffer;
     const uint16_t *indices;
     const Material *material;  // nullptr なら setMaterial() で設定したマテリアル
     const MeshCluster *clusters = nullptr;  // TRIANGLES のみ。nullptr ならなし
     uint16_t clusterCount = 0;
   };

``flags`` は以前パディングだった場所にあり、``indexCount`` はその隣に移されました。この構造体は、32 ビットのターゲットで 24 バイトです。

.. _mesh-clusters:

MeshCluster
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct MeshCluster {
     vec3f center;         // 三角形を囲む球。頂点の空間で表す
     float radius;         //   (VertexBuffer::scale と bias を適用した後)
     int8_t axis[3];       // 頂点の並び順から求めた法線を囲む円錐: 軸 x 127
     int8_t cutoff;        // 円錐の半角の正弦 x 127、切り上げ。127 なら円錐なし
     uint16_t indexCount;  // インデックスは前のクラスタの続きから
   };

クラスタは、``TRIANGLES`` プリミティブのインデックスを、近くにある三角形の連続した区間に分割し、それぞれに境界情報を付けたものです (1 つ 24 バイト)。
``putPrimitive()`` は、クラスタが画面の外にある場合、``setBuildRows()`` の行の外にある場合、またはすべての三角形が裏を向いている場合に、頂点を読まずにクラスタごと飛ばします。描画される画像は変わりません。
クラスタは ``gltf2cpp --clusters 32`` で生成できます (:doc:`../tools/gltf2cpp`)。どのような場合に効果があるかは、:doc:`../performance_tuning` の「シーンの構築 (更新) が遅い」で説明しています。

境界情報が成り立たない場合は、何も飛ばしません。頂点シェーダーを使う場合、``setSkin()`` が有効な間にスキニング用のバッファを描く場合、深度マップを開いている間がこれに当たります。
``DOUBLE_SIDED`` のマテリアルの三角形は、位置だけで判定します。
境界情報が正しいかどうかは検査しないので、境界が小さすぎるクラスタでは三角形が消えます。クラスタの範囲を超えるインデックスは、常に描画されます。

Config / LayerFlags
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Config {
     int16_t screenWidth = 0, screenHeight = 0;
     void *arena = nullptr;   // 作業メモリ
     size_t arenaSize = 0;
     int spanCapacity = 0;    // 1 行あたりのスパン数 (レンダリングコンテキストごと)。0 ならデフォルト
     int renderContexts = 1;  // 同時に実行できる render() の数 (1～4)
   };
   Config defaultConfig(int16_t w, int16_t h, void *arena, size_t arenaSize);

   namespace LayerFlags {
   constexpr uint32_t NO_DEPTH = 1u << 0;   // 深度なし。前後関係は投入順で決まる
   }

``defaultConfig()`` でデフォルト値を取得し、変更したいメンバーだけを書き換えて ``init()`` に渡してください。
今後、後方互換のデフォルト値を持つメンバーが追加されることがあります。

Stats
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct Stats {
     size_t arenaSize;      // init() に渡したアリーナのサイズ
     size_t arenaUsed;      // 直前のフレームで実際に使った量 (固定部分 + 三角形 + スパンのピーク)
     size_t triBytes;       // 三角形バッファの使用量 (レコード + それぞれ 8 バイトのエントリ。コンテキストを 1 つ増やすごとに + 2 バイト)
     size_t triBytesTotal;  // 三角形バッファに使える量
     int triCount;          // 現在のシーンの三角形の数 (カリング後)
     int triDropped;        // バッファがあふれて破棄された数 (beginScene() でリセット)
     int layerCount;        // 現在のシーンのレイヤー数 (beginScene() でリセット)
     int layersDropped;     // 空きがなく無視された beginLayer() の回数 (beginScene() でリセット)
     int spanCapacity;      // スパンプールの容量 (コンテキストごと)
     int spanPeak;          // 1 行で同時に使われたスパンの最大数。最も多く使ったコンテキストの値 (beginRender() でリセット)
     int spanDropped;       // プールがあふれて破棄された数。全コンテキストの合計 (beginRender() でリセット)
     int badIndices;        // 範囲外のインデックス参照の数。そのプリミティブは破棄される (beginScene() でリセット)
     int nodesDropped;      // スタックが満杯で飛ばされたノードの数 (beginScene() でリセット)
     int shadersDropped;    // スパンシェーダーのスロットに空きがなく、標準の方法で描画されたプリミティブの数 (beginScene() でリセット)
     int depthMapTriangles; // 深度マップに渡された三角形の数。カリングされたものも含む (beginScene() でリセット。depth を参照)
   };

初期化
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void init(const Config &)``", "初期化パラメータを設定する。アリーナが小さすぎる場合は未初期化のままになる"
   "``void init(int16_t w, int16_t h, void *arena, size_t arenaSize)``", "``init(defaultConfig(w, h, arena, arenaSize))`` と同じ"
   "``void deinit()``", "アリーナを手放す。以降の描画の呼び出しは何もしない"
   "``bool isInitialized() const``", "初期化済みかどうか"
   "``int16_t screenWidth() const`` / ``screenHeight() const``", "画面サイズ"

シーンの構築
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void beginScene()``", "三角形バッファ、レイヤー、スタック、現在の行列をリセットし、構築を始める"
   "``void endScene()``", "構築を終える"
   "``void setBuildRows(int y, int rows)``", "次に呼び出すまで、画面の [y, y + rows) の行にかかるプリミティブだけを格納する (``init()`` の直後は画面全体)。`例: 帯に分けた構築`_ を参照"
   "``void beginLayer(uint32_t flags = 0)``", "新しいレイヤーを開く。以降のプリミティブは、それまでのすべてより手前に描画される。空きがない場合は無視される"
   "``void endLayer()``", "現在のレイヤーを閉じる。以降のプリミティブは、デフォルトのフラグを持つ新しいレイヤーに入る (すでに ``SHAPOGFX3D_LAYER_MAX`` 個のレイヤーがある場合は、最後のレイヤーに入る)"
   "``void loadIdentity()``", "現在の行列を単位行列にする"
   "``void translate(const vec3f &)`` / ``translate(x, y, z)``", "平行移動を右から乗算する"
   "``void rotate(float angle, const vec3f &axis)`` / ``rotate(angle, x, y, z)``", "回転 (ラジアン。軸は正規化しなくてよい)"
   "``void scale(const vec3f &)`` / ``scale(x, y, z)``", "拡大縮小"
   "``void transform(const mat4f &)``", "任意の行列を右から乗算する"
   "``void lookAt(const vec3f &eye, const vec3f &target, const vec3f &up = {0, 1, 0})``", "ビュー行列を右から乗算する (gluLookAt 相当)。スタックが空なら ``setEnvironmentMapAxes()`` も行う"
   "``bool pushState()``", "現在の行列とマテリアルをスタックに保存する。満杯なら false を返し、何もしない"
   "``void popState()``", "それらを復元する"
   "``void setMaterial(const Material &)``", "現在のマテリアルを設定する (ポインタを保持するので、endRender() まで有効なオブジェクトを渡すこと)"
   "``void putPrimitive(const Primitive &)``", "プリミティブを追加する。頂点処理はこの時点で行われる"
   "``void setPointSize(int pixels)`` / ``int pointSize() const``", "POINTS のサイズ (正方形、1～64 px、デフォルトは 1)"
   "``void setDepthBias(float bias)`` / ``float depthBias() const``", "以降のプリミティブの NDC 深度 (-1～1) に加える値。負の値で手前になる。同一平面上のポリゴンにワイヤーフレームを重ねるときなどに使う (例: -0.002)"
   "``void setSkin(const mat4f *joints, int count)``", "スキニング用の頂点バッファを動かすジョイント行列 (``SHAPOGFX3D_SKIN``。nullptr / 0 ならなし)。読むのは ``putPrimitive()`` だけ。後述の「スキニング」を参照"

スキニング
--------------------------------------------------------------------------------

``SHAPOGFX3D_SKIN`` (デフォルトは無効) を有効にすると、``weights`` を持つ頂点バッファは、``setSkin()`` で渡した行列で動かされます。
行列 j は、頂点をメッシュのバインドポーズから現在の行列の空間に移すものです。:doc:`rig` を使う場合は、ジョイントのワールド変換と逆バインド行列の積で、``rig::Instance::put()`` が自動的に設定します。
使われる行列は最大 ``SHAPOGFX3D_SKIN_JOINTS`` 個 (デフォルトは 64、1～256) です。

頂点は、頂点処理の前、取得されるときに動かされます。そのため、頂点キャッシュには動かした結果が入り、ライティング、頂点シェーダー、深度マップはいずれも動かした後の頂点を使います。
位置と法線は、対応するジョイントの行列の上 3 x 4 部分を重み付けして合計したもので変換し、法線はその後で単位長に戻します。
``count`` 以上の番号のジョイントに対するウェイトは無視し、その分を補うようにほかのウェイトを拡大します。
固定小数点の頂点処理では、同じことを Q18 の行列で行います。この行列は、``setSkin()`` の後で最初にスキニング用のプリミティブを処理するときに、アリーナ内に変換して作ります (ジョイントあたり 48 バイト)。

配列を読むのは ``putPrimitive()`` だけなので、``render()`` までではなく、プリミティブを投入し終えるまで有効であれば十分です。
この設定は ``pushState()`` では保存されず、``beginScene()`` でクリアされます。
コストはピクセル単位ではなく、取得する頂点単位でかかります。浮動小数点のビルドでは、行列の合成にジョイントあたり約 12 回、変換に 18 回の積和演算と、正規化 1 回です。

ライトと背景
--------------------------------------------------------------------------------

.. csv-table::
   :header: "メンバー", "説明"

   "``void enableParallelLight(const vec3f &dir, const colorf &col)``", "平行光源。``dir`` は呼び出した時点の行列で変換される"
   "``void setEnvironmentMapAxes()``", "現在の行列の軸を、環境マップ (``ENV_MAP``) のワールド軸として使う。カメラを設定した直後に呼び出す"
   "``void disableParallelLight()``", ""
   "``void enableEnvironmentLight(const colorf &col)`` / ``disableEnvironmentLight()``", "環境光"
   "``void setClearColor(const colorf &)``", "背景色を設定し、背景の塗りつぶしを有効にする"
   "``void disableClear()``", "背景を塗りつぶさず、描画先の内容を残す"
   "``bool isClearEnabled() const``", ""
   "``enableFog()`` / ``enableFogExp()`` / ``disableFog()``", "フォグ (``SHAPOGFX3D_FOG``、:doc:`depth` を参照)"
   "``beginDepthMap()`` / ``endDepthMap()`` / ``setDepthMapFlags()``", "深度マップ (シャドウマップ。``SHAPOGFX3D_DEPTH_MAP``、:doc:`depth` を参照)"

投影
--------------------------------------------------------------------------------

.. csv-table::
   :header: "メンバー", "説明"

   "``void setPerspectiveProjection(float fovY, float aspect, float zNear, float zFar)``", "透視投影 (fovY はラジアン)"
   "``void setOrthographicProjection(float l, float r, float b, float t, float zNear, float zFar)``", "平行投影"

レンダリング
================================================================================

.. csv-table::
   :header: "メンバー", "説明"

   "``void beginRender()``", "三角形を深度順にソートする"
   "``void render(int16_t x, int16_t y, int16_t w, int16_t h, const Surface &dst, int16_t dstX = 0, int16_t dstY = 0)``", "画面の領域 (x, y, w, h) を ``dst`` の (dstX, dstY) に描画する。画面と ``dst`` の両方でクリップする。``dst`` は RGB565\_SWAPPED、RGB565、RGB444 のいずれかでなければならない"
   "``void render(int ctx, int16_t x, int16_t y, int16_t w, int16_t h, const Surface &dst, int16_t dstX = 0, int16_t dstY = 0)``", "レンダリングコンテキスト ``ctx`` (0～ ``Config::renderContexts`` - 1) で描画する。コンテキストが異なる呼び出しは同時に実行できる (コアごとに別の帯を描画する場合など)。同じコンテキストの呼び出しを重ねてはならない"
   "``void render(int ctx, ..., int16_t dstX, int16_t dstY, const DepthOutput *depth)``", "同上。さらに、各ピクセルの深度を ``depth`` に書き込む (``SHAPOGFX3D_DEPTH_OUTPUT``、:doc:`depth` を参照)。``dst`` にピクセルがなくてもよい"
   "``void endRender()``", "レンダリングを終える"
   "``Stats getStats() const``", "統計 (``endRender()`` の後に呼び出すと、そのフレームの値になる)"
   "``size_t primitiveBytes(bool depth, bool smooth, bool textured) const``", "1 つのプリミティブが三角形バッファで使うバイト数 (レコード + エントリ)。深度平面、補間する色、テクスチャ座標の有無を指定する。ビルド設定と ``Config::renderContexts`` によって変わるため、アリーナの見積もりにはこの関数を使う"

形状と静的シーン
================================================================================

``putCube()`` などの形状の関数については :doc:`shapes` を、``putMesh()`` / ``putNode()`` / ``putScene()`` については :doc:`scene` を参照してください。

例: 帯単位のレンダリングと統計
================================================================================

.. code-block:: cpp

   g3d.beginRender();
   for (int y = 0; y < SCREEN_H; y += BAND_H) {
     g3d.render(0, y, SCREEN_W, BAND_H, band);
     lcd.writeAsync(0, y, band);
   }
   g3d.endRender();

例: デュアルコア
================================================================================

``Config::renderContexts = 2`` にすると、2 つのコアで画面の上半分と下半分を同時に描画できます。
シーンの構築と ``beginRender()`` の呼び出しは一方のコアで行い、``endRender()`` は両方の ``render()`` が終わってから呼び出します。

.. code-block:: cpp

   g3::Config cfg = g3::defaultConfig(W, H, arena, sizeof(arena));
   cfg.renderContexts = 2;
   g3d.init(cfg);

   // コア 1
   void core1Main() {
     for (;;) {
       multicore_fifo_pop_blocking();                 // フレームの準備ができた
       g3d.render(1, 0, H / 2, W, H / 2, fb, 0, H / 2);
       multicore_fifo_push_blocking(1);
     }
   }

   // コア 0
   buildScene();
   g3d.beginRender();
   multicore_fifo_push_blocking(1);
   g3d.render(0, 0, 0, W, H / 2, fb);
   multicore_fifo_pop_blocking();
   g3d.endRender();

コンテキストを 1 つ増やすごとに、スパンプール 1 つ、画面の 1 行あたり 4 バイト、画面の 16 列あたり 4 バイト、プリミティブあたり 2 バイトを使います。

.. _building-in-bands:

例: 帯に分けた構築
================================================================================

三角形がアリーナに収まらないシーンは、帯に分けて構築、レンダリングできます。
``setBuildRows()`` で帯の行にかかるものだけを残すようにし、帯ごとに同じ描画の呼び出しを繰り返します。
画像は、シーン全体を一度に描いた場合と同じになります。

.. code-block:: cpp

   for (int y = 0; y < H; y += H / 2) {     // 2 つの帯
     g3d.setBuildRows(y, H / 2);
     buildScene(g3d);                       // beginScene() ... endScene()。どの帯でも同じ
     g3d.beginRender();
     g3d.render(0, y, W, H / 2, fb, 0, y);  // 帯の行だけ
     g3d.endRender();
   }

帯の外の行はレンダリングしないでください。そこでは三角形が欠けています。
``getStats()`` が返すのは最後に構築した帯の値なので、``triDropped`` は帯ごとに確認してください。
頂点は帯ごとに 1 回ずつ計算されるため、帯の数は、アリーナに収まる範囲でできるだけ少なくします (大きなメッシュでは、:ref:`クラスタ <mesh-clusters>` でその大部分を避けられます)。

この方法で、構築を 2 つのコアで分担することもできます。
アリーナを半分ずつ使う ``Graphics3D`` をコアごとに用意し、アトミックなカウンタから次の帯を取り出します。
レンダラの間で共有するのは定数データだけです。
帯をコアの数より多くすると、負荷が均等になります。

.. code-block:: cpp

   std::atomic<int> nextBand;               // 毎フレームの前に 0 にする

   void drawBands(g3::Graphics3D &g3d) {    // 各コアで、それぞれのレンダラを使って実行する
     for (int i; (i = nextBand.fetch_add(1)) < BANDS;) {
       const int y = i * BAND_H;
       g3d.setBuildRows(y, BAND_H);
       buildScene(g3d);                     // アプリケーションの状態は読むだけ
       g3d.beginRender();
       g3d.render(0, y, W, BAND_H, fb, 0, y);
       g3d.endRender();
     }
   }

深度マップは帯ごとに描き直されます。レンダラが 2 つある場合は、マップもそれぞれに必要です。
``putMetaballs()`` は空きメモリに応じてセルの大きさを決めるため、小さなアリーナでは、帯によって表面の形が変わることがあります。

.. _different-scene-per-band:

例: 帯ごとに異なるシーン
================================================================================

通常、1 フレームの帯はすべて同じシーンを映しますが、そうしなければならないわけではありません。
それぞれの帯は独立した完全なシーンで、ほかの帯のことは何も知りません。
帯ごとに別の時刻のシーンを構築すると、画面の上端が現在、下端が過去を映すスリットスキャンになります。
フレームバッファを使う方法では過去のフレームの履歴が必要ですが、この方法に必要なのは、任意の時刻について計算できるアニメーションだけです。

.. code-block:: cpp

   constexpr int BAND_H = 8;
   constexpr float SECONDS_PER_ROW = 2.0f / H;     // 画面の下端は 2 秒遅れ

   void drawSlitScan(g3::Graphics3D &g3d, float now) {
     for (int y = 0; y < H; y += BAND_H) {
       const float t = now - SECONDS_PER_ROW * (y + BAND_H * 0.5f);  // 帯の中央の行の時刻
       g3d.setBuildRows(y, BAND_H);
       buildScene(g3d, t);                         // 動くものすべてを、時刻 t のポーズにする
       g3d.beginRender();
       g3d.render(0, y, W, BAND_H, fb, 0, y);
       g3d.endRender();
     }
   }

この例はフレームバッファに描画していますが、各帯のレンダリングは 1 回だけで、必要なのは帯が占める行だけなので、ストリップバッファでも同じように動作します。
シーンは ``t`` だけの関数でなければなりません。1 フレームの帯は時間をさかのぼり、2 つのコアがどの順で構築するかもわからないため、描画中に状態を進めてはいけません。
``now`` はフレームごとに 1 回だけ読みます。

帯の中ではすべての行が同じ時刻を映すため、動いている輪郭には、帯の境界ごとに段差ができます。
帯を短くすると段差は小さくなり、1 行ずつにすれば正確になりますが、帯ごとに ``buildScene()`` 1 回分のコストがかかります。
帯の行にかからないものは、頂点を計算する前に飛ばしてください。別の時刻には、物体が画面上の別の位置にあるかもしれないことに注意が必要です。
それでも足りない場合は、頂点を自分で計算し、それぞれの頂点が乗っている行の時刻まで速度に沿って動かすと、帯の間が滑らかにつながります。

同じループで、行によって変えるものを時刻以外にすると、別の効果も得られます。カメラの角度、ライト、画面の下に向かって形が変わるモデルの状態などです。

例: ストリップのストリーム描画
================================================================================

``beginStream()`` は、``StripQueue`` (:doc:`../gfx2d/strip_queue`) を通してフレームをレンダリングします。
2 枚の縦に長いバッファの代わりに、数本の短いストリップバッファのリングを使い、コアが描画を進める間に順にパネルへ送ります。
各コアは、それぞれのレンダリングコンテキストで ``finishStream()`` を呼び出します。

.. code-block:: cpp

   // ストリップの 3D 画像の上に、呼び出したコアの Graphics2D で 2D を描く
   void overlay(void *user, const g2::Strip &strip) {
     g2::Graphics2D &g = *(g2::Graphics2D *)user;
     g.setTarget(strip.target);
     g.setTransform(g2::affine2f::translation(-strip.x, -strip.y));
     g.drawString(4, 4, fpsLabel);            // ストリップの外への描画はすぐに戻る
   }

   // コア 1: フレームの準備ができたとき
   g3d.finishStream(1, &gfx[1]);

   // コア 0
   buildScene();
   g3d.beginRender();
   g3::StreamConfig sc;
   sc.queue = &queue;
   sc.overlay = overlay;
   g3d.beginStream(sc);
   wakeCore1();
   g3d.finishStream(0, &gfx[0]);              // すべての行が描画されると戻る
   waitForCore1();
   g3d.endRender();                           // 最後の数本のストリップは、まだ転送中かもしれない

.. csv-table::
   :header: "関数", "説明"

   "``bool beginStream(const StreamConfig &)``", "``beginRender()`` の後、フレームごとに 1 回呼び出す。``StreamConfig`` には、``queue``、領域 ``x``、``y``、``w``、``h`` (0 なら画面の端まで)、ストリップのレンダリングの前後に呼ばれるフック ``underlay`` / ``overlay`` を指定する。領域が空の場合や、キューより幅が広い場合は false"
   "``StreamStatus stepStream(int ctx = 0, void *user = nullptr)``", "ストリップを 1 本レンダリングする。結果は ``DREW``、``BUSY`` (空いているストリップがなく、何も描画しなかった)、``DONE`` (すべての行が割り当て済み) のいずれか。合間に別の処理をするアプリケーション向け"
   "``void finishStream(int ctx = 0, void *user = nullptr)``", "``DONE`` になるまで ``stepStream()`` を繰り返し、空いているストリップがない間は待つ"

``user`` はフックに渡されます。
``underlay`` で描いたものが、プリミティブに覆われていない部分に見えるのは、``disableClear()`` を呼び出している場合だけです。
画像は ``render()`` と同じになります。

統計の確認
--------------------------------------------------------------------------------

.. code-block:: cpp

   g3::Stats st = g3d.getStats();
   if (st.triDropped || st.spanDropped) {
     // アリーナが小さすぎる。大きくするか、シーンを単純にする
   }
