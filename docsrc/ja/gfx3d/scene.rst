静的シーン (Mesh / Node / Scene)
################################################################################

概要
================================================================================

モデルを「頂点配列、マテリアル、テクスチャ、ノードツリー」の組として、**すべて const データで** 表現し、``putScene()`` で描画する仕組みです。
主に ``bin/gltf2cpp`` (:doc:`../tools/gltf2cpp`) で glTF から生成して使いますが、手で書くこともできます。

- ヒープは使いません。参照先はすべて静的記憶域期間を持つオブジェクトなので、寿命や所有権の問題は起こりません。
- ノードごとの変換はツリーに埋め込まれていますが、``NodeVisitor`` を使うと、描画時に変換を差し替えたり、サブツリーを飛ばしたりできます。

構造体
================================================================================

.. code-block:: cpp

   struct Mesh {
     const Primitive *primitives;   // マテリアルはプリミティブごとに持つ
     uint16_t primitiveCount;
     uint16_t flags;                // 予約。現在は 0
   };

   // 合成前の変換 (glTF の translation / rotation / scale。transform = T * R * S)
   struct NodeTRS {
     vec3f translation;
     float rotation[4];             // 単位クォータニオン x, y, z, w
     vec3f scale;
   };

   struct Node {
     const char *name;              // nullptr でもよい
     mat4f transform;               // 親からのローカル変換
     const Mesh *mesh;              // nullptr でもよい
     const Node *const *children;   // childCount == 0 なら nullptr でもよい
     uint16_t childCount;
     uint16_t flags;                // 予約。現在は 0
     const NodeTRS *trs;            // アニメーションの出発点 (gfx3d/rig.hpp)。nullptr でもよい
     const Skin *skin = nullptr;    // ノードのメッシュの骨格 (gfx3d/rig.hpp)、または nullptr
   };

   // glTF のスキン: SkinVertex::joints が指すジョイントを Scene::nodes のインデックスで表したもの
   struct Skin {
     const uint16_t *joints;
     const mat4f *inverseBind;      // ジョイントごと。nullptr なら単位行列
     uint16_t jointCount;
     uint16_t flags;                // 予約。現在は 0
   };

   struct Scene {
     const Node *const *roots;
     uint16_t rootCount;
     uint16_t nodeCount;            // 予約: 全ノードのテーブル (glTF のインデックス順)。nullptr / 0 でもよい
     const Node *const *nodes;
   };

.. code-block:: cpp

   // 手書きの例: 2 つの子を持つルート
   static const g3::Node wheelL = {"WheelL", g3::mat4f::translation(-1, 0, 0), &wheelMesh, nullptr, 0};
   static const g3::Node wheelR = {"WheelR", g3::mat4f::translation(1, 0, 0), &wheelMesh, nullptr, 0};
   static const g3::Node *const carChildren[] = {&wheelL, &wheelR};
   static const g3::Node car = {"Car", g3::mat4f::identity(), &bodyMesh, carChildren, 2};
   static const g3::Node *const roots[] = {&car};
   static const g3::Scene scene = {roots, 1};   // 末尾の予約メンバーは省略でき、0 / nullptr になる

将来の拡張のための予約
--------------------------------------------------------------------------------

モデルの構造体には、モーフターゲットや追加のマテリアルパラメータを後から加えられるように、予約メンバーがあります。
生成されたヘッダは位置による初期化を使うため、``MODEL_FORMAT_VERSION`` 1 以降、メンバーは **必ず末尾にだけ追加** されます。
メンバーが追加される前に生成されたヘッダでは、そのメンバーは 0 になります。追加されたメンバーは、どれも「0 = 未使用」を意味します。
gltf2cpp の出力は必要な世代を ``static_assert`` で確認するため、新しい生成ヘッダを古いライブラリと組み合わせると、コンパイル時に止まります。
レンダラは予約メンバーを読みません。
なお、次のメンバーは予約ではありません。
世代 2 で追加された ``Material::shader`` は、:doc:`shader` で使います。
世代 3 で追加された ``Material::normalMap`` と ``VertexBuffer::tangents`` は、カスタムシェーダーだけが読みます。
世代 4 で追加された ``VertexBuffer::weights`` と ``Node::skin`` は、スキニングと :doc:`rig` が読みます。
世代 5 で追加された ``Primitive::clusters`` と ``clusterCount`` は、``putPrimitive()`` が読みます (:ref:`mesh-clusters`)。

- 以前パディングだった場所にあるもの (コストなし): ``Material::alphaCutoff`` / ``wrap`` / ``shininess``、``Primitive::flags``、``Mesh::flags``、``Node::flags``、``Scene::nodeCount``。
- ``Node::trs``: 変換に合成する前の T / R / S です。:doc:`rig` のアニメーションは、これらの成分を動かします。gltf2cpp は、TRS で指定されたノードについて出力します。行列で指定されたノードでは nullptr になり、アニメーションしません。
- ``Scene::nodes``: 全ノードのテーブルです (glTF のインデックス順)。glTF のアニメーションチャンネルとスキンは、これを通してノードをインデックスで参照します。

モーフターゲットは、必要になったときに末尾へ配列として追加する想定です (そのチャンネル用に ``rig::Path::WEIGHTS`` を予約しています)。
``VertexBuffer`` と ``FixedVertex`` のパディングは途中にあり、そこにメンバーを挿入すると手書きの ``{count, vertices}`` という形が壊れるため、そのままにしています (``VertexBuffer::tangents`` と ``weights`` は ``bias`` の後に追加しました)。
