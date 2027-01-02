3D スケルタルアニメーション
################################################################################

ヘッダ: ``shapoco/gfx3d/rig.hpp`` (``gfx3d.hpp`` からはインクルードされません。スキニング自体は ``shapoco/gfx3d/gfx3d.hpp`` にあります)

静的シーンは動かすこともできます。ノードには glTF のアニメーションでポーズを付け、メッシュはスケルトンに従って変形します。
機能は 2 つに分かれていて、それぞれ単独でも使えます。

.. csv-table::
   :header: "機能", "オプション", "内容"

   "スキニング", "``SHAPOGFX3D_SKIN`` (デフォルトは無効)", "``VertexBuffer::weights`` を持つバッファの頂点を、``setSkin()`` で渡されたジョイント行列で ``Graphics3D`` が動かす"
   "キーフレームアニメーション", "``SHAPOGFX3D_RIG`` (デフォルトは有効)", "``rig::Instance`` が ``rig::Animation`` のデータから ``Scene`` のノードにポーズを付け、スキンのジョイント行列を計算して描画する"

データ (スキン、ウェイト、アニメーション) はフラッシュに置く静的なもので、``bin/gltf2cpp`` が glTF から生成します (:doc:`../tools/gltf2cpp`)。
どちらの機能もメモリを確保しません。ポーズは、2D の ``rig::Instance`` (:doc:`../gfx2d/rig`) と同じく、アプリケーションが用意したメモリに置かれます。

キャラクターとその動きは、Blender などの 3D モデリングツールで作成してください。
モデルについてのアドバイスは、:doc:`../tools/gltf2cpp` の「キャラクター: 3D ツールでモデリングする」にあります。

sgfx-examples の `rig3d <https://shapoco.github.io/sgfx-examples/rig3d/>`_ デモでは、スキニングされた猫が障害物のまわりを歩き回ります。7 つのアニメーションを混合し、体をコードで曲げています。

例
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx3d/rig.hpp"
   #include "model/cat.hpp"   // bin/gltf2cpp cat.glb cat.hpp --namespace cat_model

   namespace rig = shapoco::gfx3d::rig;

   static uint8_t catMemory[4096];   // rig::Instance::bytes(cat_model::scene) 以上
   static rig::Instance cat;

   void setup() {
     cat.init(cat_model::scene, catMemory, sizeof(catMemory));
   }

   void buildScene(g3::Graphics3D &g3d, float t, float run) {
     cat.pose(cat_model::anim_walk, t);           // t 秒の時点の歩き、ループ再生
     cat.blend(cat_model::anim_run, t, run);      // `run` (0～1) に応じて走りへクロスフェード
     cat.rotate(cat_model::NODE_NECK, 0.2f, {0, 0, 1});  // 独自の回転を加える
     cat.update();                                // ワールド変換とジョイント行列

     g3d.pushState();
     g3d.translate(x, 0, z);                      // シーンを置く位置
     cat.put(g3d);                                // メッシュを描画、スキン付きは setSkin() を使う
     g3d.popState();
   }

``SHAPOGFX3D_SKIN`` が無効でも、プログラムはコンパイルでき、動作もします。ノードは動きますが、スキン付きのメッシュはバインドポーズで描画されます。

データ構造
================================================================================

``gfx3d.hpp`` にあるもの (``VertexBuffer::weights`` と ``Node::skin`` は ``MODEL_FORMAT_VERSION`` 4 で末尾に追加されました):

.. code-block:: cpp

   struct SkinVertex {           // 1 頂点あたり 8 バイト
     uint8_t joints[4];          // setSkin() の行列のインデックス
     uint8_t weights[4];         // 255 を 1 とする重み。合計 255、大きい順。未使用は 0 で末尾に置く
   };

   struct Skin {                 // glTF のスキン
     const uint16_t *joints;     // ジョイントごと: 対応するノード (Scene::nodes のインデックス)
     const mat4f *inverseBind;   // ジョイントごと: バインドポーズでのワールド変換の逆行列。nullptr: 単位行列
     uint16_t jointCount;
     uint16_t flags;             // 予約。現在は 0
   };

   // VertexBuffer::weights: 1 頂点につき 1 つの SkinVertex、または nullptr
   // Node::skin: ノードのメッシュのスケルトン、または nullptr

``gfx3d/rig.hpp`` にあるもの:

.. code-block:: cpp

   namespace rig {
   constexpr uint16_t FORMAT_VERSION = 1;   // メンバーは末尾への追加のみ
   enum class Path : uint8_t { TRANSLATION, ROTATION, SCALE, WEIGHTS };  // WEIGHTS: 予約、無視される
   enum class Interpolation : uint8_t { LINEAR, STEP };

   struct Quat16 { int16_t x, y, z, w; };  // 単位クォータニオン、1.0 = 32767
   constexpr float QUAT16_SCALE = 1.0f / 32767.0f;

   struct Channel {              // 1 つのノードの 1 つの成分のキー
     const uint16_t *times;      // ティック、昇順
     const void *values;         // キーごと: vec3f (TRANSLATION, SCALE) または Quat16 (ROTATION)
     uint16_t keyCount;
     uint16_t node;              // Scene::nodes のインデックス
     Path path;
     Interpolation interpolation;
     uint16_t flags;             // 予約。現在は 0
   };

   struct Animation {
     const char *name;
     const Channel *channels;
     uint16_t channelCount;
     uint16_t rate;              // 1 秒あたりのティック数
     uint16_t duration;          // ティック単位: ループが折り返す位置
     uint16_t flags;             // 予約。現在は 0
     uint32_t signature;         // 対象のシーンの sceneSignature()。0: 任意
   };

   uint32_t sceneSignature(const Scene &scene);
   float durationOf(const Animation &anim);   // 秒
   }

スキニング
================================================================================

``Graphics3D::setSkin(joints, count)`` は、スキン付きの頂点バッファを動かすジョイント行列を設定します。
行列 j は、頂点をメッシュのバインドポーズから、現在の行列の空間に変換します。
``rig::Instance::put()`` がスキン付きのメッシュごとに設定するので、``rig`` を使うアプリケーションが自分で ``setSkin()`` を呼ぶ必要はありません。
頂点ステージの詳細 (ジョイント数の上限、固定小数点ビルド、``pushState()`` と ``beginScene()`` での行列の扱い) は、:doc:`graphics3d` の「スキニング」を参照してください。

キーフレームアニメーション
================================================================================

時刻
--------------------------------------------------------------------------------

アニメーションの時刻はティック単位で数え、1 秒は ``rate`` ティックです。
gltf2cpp は、24、25、30、48、50、60、100、120、1000 のうち、すべてのキーがティックから 1 ms 以内に収まる最小の値を選びます。
``pose(anim, seconds, loop)`` は ``seconds * rate`` ティックの時点を使います。``loop`` が true なら ``[0, duration)`` に折り返し、false なら ``[0, duration]`` にクランプします。
チャンネルの最初のキーより前では最初の値が、最後のキーより後では最後の値が保たれます。

補間
--------------------------------------------------------------------------------

LINEAR は、位置とスケールを線形に、回転を近い方の向きに補間します (クォータニオンの正規化線形補間)。
STEP は、次のキーまで値を保ちます。
glTF の CUBICSPLINE は、gltf2cpp が LINEAR のキーに再サンプリングします。
キーは ``times`` の二分探索で探します。

シーン
--------------------------------------------------------------------------------

アニメーションは ``Scene::nodes`` のインデックスでノードを参照するので、対象として作られたシーンでしか意味を持ちません。
両者を結び付けるのが ``signature`` です。これは ``Scene::nodes`` の名前を順に、それぞれ末尾に 0 のバイトを付けて並べたものの FNV-1a 32 ハッシュです。
シグネチャが 0 でなく、シーンのものと異なるアニメーションを渡すと、``pose()`` と ``blend()`` は何も変更せずに false を返します。
行列で指定されたノード (``Node::trs`` が nullptr) のチャンネルは無視され、そのノードは元の行列を保ちます。
``WEIGHTS`` チャンネル (モーフターゲット) も無視されます。

rig::Instance
================================================================================

``rig::Instance`` は、アプリケーションが用意したメモリを参照する小さなハンドルです。
このメモリには、ノードごとのローカル変換 (``NodeTRS``)、ワールド変換、親と、各スキンのジョイントごとの行列、ルートから到達できるノードを親が先になるように並べた順序が入ります。
必要な量は ``bytes(scene)`` でわかります。ノードごとに 104 バイト + 5 バイト、ジョイントごとに 64 バイトと、アラインメントの分が少し必要です。
rig3d サンプルの猫 (23 ノード、21 ジョイント) では 3.9 KB です。
``Instance`` をコピーすると、コピー同士はメモリを共有します。

.. csv-table::
   :header: "メンバー", "説明"

   "``static size_t bytes(const Scene &)``", "このシーンで ``init()`` に必要なメモリ量"
   "``bool init(const Scene &, void *memory, size_t size)``", "バインドポーズで開始する (``update()`` 済みの状態)。メモリが小さすぎる場合、シーンに ``nodes`` テーブルがない場合、ライブラリが ``SHAPOGFX3D_RIG=0`` でビルドされている場合は false"
   "``void deinit()`` / ``bool isInitialized() const``", ""
   "``const Scene *scene() const`` / ``int nodeCount() const``", ""
   "``int nodeIndex(const char *name) const``", "この名前のノードのインデックス。なければ -1 (gltf2cpp は ``NODE_<NAME>`` 定数も出力する)"
   "``void poseBind()``", "すべてのノードを自身の変換 (``Node::trs``) に戻す"
   "``bool pose(const Animation &, float seconds, bool loop = true)``", "バインドポーズにしてから、``seconds`` の時点のアニメーションのチャンネルを適用する"
   "``bool blend(const Animation &, float seconds, float weight, bool loop = true)``", "``seconds`` の時点のアニメーションを、``weight`` の割合でポーズに混ぜる (0: ポーズのまま、1: ``pose()`` と同じ)"
   "``NodeTRS *local(int node)``", "ノードのローカル変換。ポーズを付けてから ``update()`` を呼ぶまでの間に読み書きできる。範囲外の場合と、行列で指定されたノードの場合は nullptr"
   "``void rotate(int node, float angle, const vec3f &axis)``", "ノードを、自身の空間の ``axis`` まわりに回転する (ノードの回転の後に適用)"
   "``void update()``", "ローカル変換からワールド変換を計算し、続いて全スキンのジョイント行列を計算する"
   "``mat4f world(int node) const``", "ノードからシーンの空間への変換 (範囲外なら単位行列)"
   "``const mat4f *joints(const Skin &) const``", "シーンのスキンの 1 つについてのジョイント行列。シーンにそのスキンがなければ nullptr"
   "``void put(Graphics3D &) const``", "現在の行列をシーンの配置として、シーンのメッシュを現在のポーズで描画する"

アニメーションの混合
--------------------------------------------------------------------------------

``blend()`` は、平行移動とスケールを線形に、回転を正規化線形補間で混合します。
アニメーションにチャンネルがないノードは、バインドポーズに向けて混合されます。そのため、``pose(a)`` から ``blend(b, w)`` へのクロスフェードは、両端で正確に一致します。
複数のアニメーションは、合計が 1 になる重みで混合します。
最初のものを ``pose()`` で設定し、残りを、それまでに混ぜた合計に対する割合で順に ``blend()`` してください (2 番目は ``w2 / (w1 + w2)``、3 番目は ``w3 / (w1 + w2 + w3)``、以下同様)。

コードでポーズを曲げる
--------------------------------------------------------------------------------

ポーズを付けてから ``update()`` を呼ぶまでの間は、ローカル変換を変更できます。
``rotate()`` はノードを自身の空間で回転させるので、その先につながっているものも一緒に回ります。頭を何かに向けたり、体を曲線に沿って曲げたりできます。
rig3d サンプルは、猫が曲がるときに、背骨、首、尾をワールドの鉛直軸まわりに曲げています。各ボーンの空間でのこの軸は、バインドポーズでのボーンのワールド行列の行 1 から読み取っています。

描画
--------------------------------------------------------------------------------

``put()`` は各メッシュを、ノードのワールド変換に ``g`` の現在の行列を掛けた変換で描画します。
スキン付きのメッシュ (``Node::skin``) は、現在の行列をそのまま使い、``setSkin(joints(skin), jointCount)`` と ``putMesh()`` で描画します。
glTF と同じく、スキン付きのメッシュの位置はジョイントが決めるので、ノード自身の変換は適用されません。
``put()`` は、スキン付きのメッシュを描画するたびにスキンを解除します。
別の方法でメッシュを描画したい場合は、``world()`` と ``joints()`` を読み、自分で ``setSkin()`` を呼んでください。

``put()``、``world()``、``joints()`` はインスタンスを読むだけなので、1 つのポーズを複数の ``Graphics3D`` コンテキストで描画できます。
別のスレッドが同じインスタンスを読んでいる間は、ポーズの設定や ``update()`` を実行しないでください。

コスト
================================================================================

rig3d サンプル (284 三角形、154 頂点で各頂点のジョイントは最大 2 つ、21 ジョイント。毎フレーム 3 つのアニメーションを混合し、9 本のボーンをコードで回転) では、1 フレームの ``update()`` に、ESP32-P4 で 3.6 ms、RP2350 で 4.7 ms、ESP32-S3 と ESP32 で 7 ms かかりました。
この ``update()`` は、猫にポーズを付け、シーンを構築し、約 390 個の三角形をセットアップする処理です。

未対応の機能
================================================================================

- インバースキネマティクスとコンストレイント: エクスポータでアニメーションにベイクしてください (Blender は対応しています)。ボーンをコードで回転させることはできます (``rotate()``、``local()``)。
- モーフターゲット: gltf2cpp が警告を出して取り除きます。``Path::WEIGHTS`` と予約メンバーは、将来の対応のために用意したものです。
- ルートモーション: アニメーションはその場で再生されます。シーンはアプリケーションが動かします。
- 1 頂点あたり 4 つを超えるジョイント (gltf2cpp は重みの大きい 4 つを残します) と、1 スキンあたり 256 を超えるジョイント。
