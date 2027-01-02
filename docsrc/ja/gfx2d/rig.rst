スケルタルアニメーション (rig)
################################################################################

ヘッダ: ``shapoco/gfx2d/rig.hpp`` (``gfx2d.hpp`` からはインクルードされません)

``shapoco::gfx2d::rig`` は、画像やベクター画像 (:doc:`vg`) を持つボーンのツリー (アーマチュア) をキーフレームアニメーションで動かし、``Graphics2D`` で描画します。
データ (``Armature``、``Animation``) は ``static const`` としてフラッシュに置くことができ、DragonBones からは :doc:`../tools/dbones2cpp` で、アニメーション付き SVG からは :doc:`../tools/svg2cpp` で生成できます。
1 体のキャラクターのポーズは、利用者が用意したメモリ上に ``rig::Instance`` が保持します。
アニメーションしないアーマチュアは、``drawBind()`` を使えばメモリなしで描画できます。
ライブラリがメモリを確保することはありません。

.. code-block:: cpp

   #include "shapoco/gfx2d/rig.hpp"
   #include "chara.hpp"                        // dbones2cpp の出力

   namespace rig = shapoco::gfx2d::rig;

   alignas(4) static uint8_t mem[2048];         // rig::Instance::bytes(chara::armature) 以上
   static rig::Instance inst;

   void setup() {
     inst.init(chara::armature, mem, sizeof(mem));
   }

   void frame(g2::Graphics2D &g, float seconds) {
     const rig::Animation &anim = chara::anim_walk;
     inst.pose(anim, rig::frameAt(anim, seconds));   // ポーズを更新する (小数のフレームは補間される)
     g.setTransform(g2::affine2f::translation(120, 200));  // Graphics2D の変換で配置する
     inst.draw(g);
   }

座標系は DragonBones と同じです。
y 軸は下向き、角度は画面上で時計回りで、変換行列は ``affine2f`` と同じ ``x' = a x + c y + tx`` の形です。

用語
================================================================================

.. csv-table::
   :header: "名前", "意味"

   "``Armature``", "ボーン、スロット、アタッチメント、テクスチャの集まり (静的データ)"
   "``Bone``", "親を持つツリーのノード。ワールド変換の単位"
   "``Slot``", "描画順を持つ取り付け位置。1 つのボーンに属し、アタッチメントを 1 つ表示する"
   "``Attachment``", "スロットに取り付ける画像またはベクター画像 (DragonBones のディスプレイ)。1 つのスロットに複数持たせて切り替えられる"
   "``Animation``", "チャンネルごとのタイムライン、描画順キー、イージングカーブの集まり"
   "``Instance``", "ポーズ (ボーンのワールド変換)、スロットの状態、描画順、キャッシュされた境界"
   "``angle16_t``", "角度。1 回転 = 65536 の ``int16_t`` なので、差を取ると自然に最短経路になる"
   "``scale16_t``", "スケール。Q12 の ``int16_t`` (``SCALE_ONE`` = 4096 が 1.0)"

データ構造
================================================================================

すべて集成体で、ポインタと個数の組で参照します。走査が個数を超えることはありません。

.. code-block:: cpp

   struct Bone {
     const char *name;
     float x, y;                // 親ボーンの座標系での原点 (バインドポーズ)
     angle16_t rotX, rotY;      // DragonBones の skX / skY。等しければ回転、異なればスキュー
     scale16_t scaleX, scaleY;
     uint8_t parent;            // 自分より小さいインデックス、または NO_PARENT
     uint8_t flags;             // 予約 (親の回転・スケールを継承するかどうかのフラグ)。現在は 0
   };

   struct Attachment {
     const Texture *texture;    // IMAGE: nullptr なら描画しない (未対応のディスプレイの代わり)
     Rect src;                  // texture (アトラス) 内の部分矩形
     affine2f local;            // IMAGE: src の左上 -> ボーン空間。VECTOR: ピクチャ空間 -> ボーン空間
     const int16_t *hull;       // 不透明部分を囲む凸多角形 (x, y の組、原点は src の左上)。nullptr: 矩形全体
     uint8_t hullCount;         // その頂点数 (0: 矩形全体)
     AttachmentKind kind;       // IMAGE または VECTOR。ほか (MESH, ARMATURE, BOUNDING_BOX) は予約で、描画されない
     uint8_t pad[2];
     const void *ext;           // VECTOR: const vg::Picture *。ほかの kind では予約
   };

   struct Slot {
     const char *name;
     const Attachment *attachments;
     uint8_t attachmentCount;
     int8_t defaultAttachment;  // -1: 非表示
     uint8_t bone;
     uint8_t alpha;             // 0..255
     BlendMode blend;           // ALPHA または ADD
     uint8_t colorR, colorG, colorB;  // スロットの色 (FEATURE_SLOT_COLOR があるとき有効)
     const RectF *clip;         // クリップ矩形 (ボーン clipBone の座標系)。nullptr: なし
     uint8_t clipBone;
     uint8_t pad[3];
     float strokeWidth;         // スロットのストローク幅 (FEATURE_STROKE_WIDTH があるとき有効)
   };

   struct Armature {
     const char *name;
     const Bone *bones;         // 親が子より先
     const Slot *slots;         // 基本の描画順
     uint8_t boneCount, slotCount;
     bool colorKeyEnabled;      // 画像が RGB565 + キーカラーのとき true
     Color colorKey;
     RectF bounds;              // バインドポーズの境界 (参考用)
     uint32_t signature;        // ボーン名とスロット名のハッシュ
     uint16_t features;         // 使用している機能のビット (FEATURE_SLOT_COLOR, FEATURE_STROKE_WIDTH)
   };

- ``VECTOR`` のアタッチメントは、``ext`` の ``vg::Picture`` を ``drawPicture()`` で描画します。
  ピクチャ内の図形のうち ``SHAPE_FILL_CURRENT_COLOR`` などの印が付いたものは、スロットの色 (``colorR / G / B``) で描画されます。
  SVG の ``currentColor`` と、アニメーションする ``fill`` / ``stroke`` がこれに対応します。
- スロットの色は、``Armature::features`` に ``FEATURE_SLOT_COLOR`` が立っているときだけ読まれます (それ以外は白)。
  画像に対しては色変換 (DragonBones の colorTransform) のために予約されており、まだ適用されません。
- スロットのストローク幅 (``strokeWidth``。``FEATURE_STROKE_WIDTH`` が立っているとき有効で、それ以外は 1) は、ピクチャ内で ``SHAPE_STROKE_CURRENT_WIDTH`` の印が付いたストロークの幅 (ピクチャ空間) になります。
  アニメーションする SVG の ``stroke-width`` がこれに対応します。
- ``clip`` は、``Graphics2D`` のクリップ矩形を使ってスロットをクリップします。矩形はボーン ``clipBone`` の座標系で表します。
  そのボーンが画面上で回転している場合は、外接矩形でクリップされます。

ボーンのローカル変換は ``a = cos(rotY)·scaleX, b = sin(rotY)·scaleX, c = -sin(rotX)·scaleY, d = cos(rotX)·scaleY, (tx, ty) = (x, y)`` で、ワールド変換は親のワールド変換にこれを右から掛けたものです。
ボーンとスロットのインデックスは ``uint8_t`` なので、それぞれ最大 255 個です。

アニメーション
--------------------------------------------------------------------------------

タイムラインは、ボーンの 1 チャンネル (``TRANSLATE``、``ROTATE``、``SCALE``) またはスロットの 1 チャンネル (``ATTACHMENT``、``ALPHA``、``COLOR``、``STROKE_WIDTH``) のキーの並びです。
キーはフレームの昇順に並び、最初のキーはフレーム 0 にあります。

- ボーンのキーの値は、バインドポーズからの **オフセット** です。
  位置と角度は加算、スケールはバインドのスケールに乗算されます (DragonBones と同じ意味です)。
- スロットのキーの値は、スロットの値を置き換えます。``ATTACHMENT`` は補間されません。
  ``COLOR`` (``ColorKey``: frame, curve, r, g, b) は、成分ごとに補間されます。
  ``STROKE_WIDTH`` のキーは ``StrokeWidthKey`` (frame, curve, float width) です。
- キーの ``curve`` は、次のキーまでのイージングです。``CURVE_LINEAR``、``CURVE_STEP`` (次のキーまで値を保持)、または ``Animation::curves`` のインデックスを指定します。
  ``Curve`` は、``x = i/16`` における ``y`` の値を Q14 で 17 個並べたテーブルです。
- 角度は近い方の向きに補間されます。170° から -170° へのキーは、180° を通る 20° の回転になります。
- 描画順キー (``DrawOrderKey``) は、「描画位置 -> スロット」の順序全体を保持します (``nullptr`` は基本の順序を意味します)。
- ``pose()`` は、``Animation::signature`` が ``Armature::signature`` と異なるアニメーションを拒否します。
- ``RotateKey`` の ``turns`` (追加の回転数) と ``Animation::features`` は予約されており、現在は 0 です。

``frameAt(anim, seconds, loop = true)`` は、経過秒数をフレームに変換します (``seconds × frameRate``)。
``loop`` が true なら ``[0, duration)`` に折り返し、false なら ``[0, duration]`` に収めます。
24 fps のデータを 60 Hz のディスプレイで再生する場合も、小数のフレームが補間されるので滑らかに動きます。

Instance
================================================================================

.. csv-table::
   :header: "関数", "説明"

   "``static size_t bytes(const Armature &)``", "``init()`` に必要なメモリ量 (ボーンあたり 24 バイト、スロットあたり 21 バイトを 4 の倍数に切り上げ、アラインメント用の余裕 3 バイトを加えたもの)"
   "``bool init(armature, memory, size)``", "メモリが足りない場合や、アーマチュアが ``SUPPORTED_FEATURES`` にない機能を使っている場合は false。成功するとバインドポーズになる"
   "``void deinit()`` / ``bool isInitialized()`` / ``armature()``", "解放 (メモリを使うのをやめるだけ) と状態の取得"
   "``bool pose(anim, frame, visitor = nullptr)``", "``frame`` (小数可。``[0, duration]`` に収める) のポーズにする。別のアーマチュアのアニメーションや、``SUPPORTED_FEATURES`` にない機能を使うアニメーションの場合は、何も変更せずに false を返す"
   "``void poseBind(visitor = nullptr)``", "バインドポーズにする"
   "``void draw(g, painter = nullptr)`` / ``draw(g, first, end, painter = nullptr)``", "描画する (後述)。後者は描画位置 ``[first, end)`` のスロットだけを描画する。``painter`` はカスタムペイントのスロットを描画する"
   "``int drawIndexOf(slot)`` / ``int slotAt(drawIndex)``", "スロットと現在の描画位置の対応。範囲外なら -1"
   "``int boneIndex(name)`` / ``int slotIndex(name)``", "名前からインデックスを得る (線形探索)。見つからなければ -1"
   "``affine2f boneTransform(bone)``", "ボーンのワールド変換 (アーマチュア空間。配置は含まない)"
   "``attachmentOf`` / ``setAttachment`` / ``alphaOf`` / ``setAlpha`` / ``colorOf`` / ``setColor`` / ``strokeWidthOf`` / ``setStrokeWidth``", "スロットに表示するアタッチメント (-1 で非表示)、不透明度、色 (RGB。α は無視)、ストローク幅。上書きした値は次の ``pose()`` まで有効"
   "``customPaintOf(slot)`` / ``setCustomPaint(slot, enable)``", "スロットがカスタムペイントを使うかどうか (後述)。``pose()`` では変わらず、``init()`` の後はすべて無効"
   "``bool attachmentTransform(slot, [attachment,] affine2f &out)``", "アタッチメント空間からアーマチュア空間への変換 (ボーンのワールド変換 × ``local``)。画像の場合は ``src`` の左上を原点とするピクセル座標。``attachment`` を省略すると表示中のもの。範囲外または非表示なら false"
   "``bool attachmentToArmature(slot, [attachment,] p, vec2f &out)`` / ``armatureToAttachment(...)``", "アタッチメント空間とアーマチュア空間の間で点を変換する (変換が可逆でない場合も false)"
   "``RectF bounds()`` / ``RectF bounds(placement)``", "表示中のスロットを囲む矩形。アーマチュア空間のものと、``placement`` を適用したもの (大きめに見積もる)"

``Instance`` は小さなハンドルです。コピーすると、同じメモリを指す 2 つ目のハンドルになります。

ポーズの計算
--------------------------------------------------------------------------------

``pose()`` は、ボーンのワールド変換と、各スロットのアタッチメント、不透明度、色、ストローク幅、境界、描画順を、指定したフレームのものに更新します。

``BoneVisitor`` を使うと、コードでポーズを変更できます (顔の向きを変えるなど)。
``onBone()`` は、ボーンごとに親から子の順で呼ばれます。渡されるローカルポーズ (``BonePose``) を書き換えると、子のボーンにも反映されます。

.. code-block:: cpp

   class LookAt : public rig::BoneVisitor {
    public:
     int head = -1;
     rig::angle16_t turn = 0;
     void onBone(int bone, rig::BonePose &local) override {
       if (bone == head) { local.rotX += turn; local.rotY += turn; }  // 子ボーンも追従する
     }
   };

描画
--------------------------------------------------------------------------------

``draw(g)`` は、``g`` の現在の変換をアーマチュアの配置として使い、表示中のスロットを描画順に描画します。
画像は ``drawImage()``、ベクターは ``drawPicture()`` で、配置、ボーンの変換、アタッチメントの ``local`` を掛け合わせた変換を使って描画されます。
``hull`` (不透明部分を囲む凸多角形。dbones2cpp が生成) があると、その内側だけが走査されるので速くなります。描画結果は変わりません。
``clip`` を持つスロットは、``g`` のクリップ矩形と ``clip`` の矩形が重なる範囲にだけ描画されます。

- スロットの不透明度は、``g`` の不透明度に乗算されます。``ADD`` のスロットは加算で描画されます (``g`` のブレンドモードが ``NONE`` の場合を除く)。
- クリップ矩形、ブレンドモード、不透明度は ``g`` のステートに従います。
  クリップ矩形の外にあるスロットは飛ばされるので、帯に分けて描画しても無駄がほとんどありません。
- キーカラー出力のアーマチュアは、呼び出し側が別のカラーキーを設定していても、アーマチュア自身のキーで描画されます。
- 戻るときに、``g`` の変換、不透明度、ブレンドモード、カラーキー、クリップ矩形は呼び出し前の状態に戻ります (ステートスタックは使いません)。
  ベクター画像は、``g`` のアンチエイリアスの設定で描画されます。
- ``SHAPOGFX2D_TRANSFORM=0`` の構成では、何も描画されません。

``rig::drawBind(g, armature)`` は、``Instance`` を使わずに、バインドポーズ (デフォルトのアタッチメント、不透明度、色と、基本の描画順) を同じ方法で描画します。
メモリは不要ですが、深いツリーでは ``Instance`` を使うよりコストがかかります。
アニメーションのない SVG をアーマチュアとして変換したものは、これで描画します (デフォルトでは、svg2cpp はアニメーションのない SVG に対して ``vg::Picture`` だけを出力します)。

``draw(g, first, end)`` を使うと、描画順の途中に独自の描画を挟めます。

.. code-block:: cpp

   const int k = inst.drawIndexOf(inst.slotIndex("l_hand"));
   g.setTransform(placement);
   inst.draw(g, 0, k);                                   // 手より後ろ
   const g2::vec2f p = (placement * inst.boneTransform(inst.boneIndex("l_hand"))).apply(30, 0);
   g.resetTransform();
   g.fillCircle(p, 20, g2::Colors::RED);                 // 手に持ったボール
   g.setTransform(placement);
   inst.draw(g, k, chara::armature.slotCount);           // 手とそれより手前

カスタムペイント
--------------------------------------------------------------------------------

``setCustomPaint(slot, true)`` を設定したスロットは、``draw()`` に渡した ``SlotPainter`` の ``paintSlot(g, SlotPaint)`` が描画します (``painter`` が nullptr なら描画されません)。
典型的な用途は、フラッシュ上のリグのテクスチャの一部を、RAM 上の画像に差し替えることです。

- カリングの後、描画順の中のそのスロットの位置で呼ばれます。
  ``g`` の変換は ``placement × bone world transform × attachment local`` (``attachmentTransform()`` と同じアタッチメント空間) です。
  不透明度、ブレンドモード、クリップ矩形と、キーカラー出力のアーマチュアの画像ではカラーキーも、通常の描画と同じように設定済みです。
  ``SlotPaint::alpha`` はすでに ``g`` の不透明度に乗算されているので、改めて掛ける必要はありません。
- ``paintSlot()`` が変更した不透明度、ブレンドモード、カラーキー、クリップ矩形は、変換も含めて ``draw()`` が元に戻します。
  フォントや色など、ほかのステートは元に戻りません。
- カリングと ``bounds()`` は元のアタッチメントの矩形から計算されるので、描画はその範囲内に収めてください。
  ``texture`` が nullptr のアタッチメントや、予約された種類のアタッチメントでは、スロット全体が描画の対象外になります。
- ``drawBind()`` にカスタムペイントはありません。

.. code-block:: cpp

   struct Painter : rig::SlotPainter {
     g2::Texture face;  // 元のアトラスと同じ配置の、RAM 上のテクスチャ
     void paintSlot(g2::Graphics2D &g, const rig::SlotPaint &p) override {
       g.drawImage(face, 0, 0, p.at.src, p.at.hull, p.at.hullCount);
     }
   };
   Painter painter;
   inst.setCustomPaint(inst.slotIndex("face"), true);
   g.setTransform(placement);
   inst.draw(g, &painter);

ヒットテスト
--------------------------------------------------------------------------------

画面上の点を ``Graphics2D::fromTarget()`` と ``armatureToAttachment()`` でアタッチメント空間に戻し、その位置のテクスチャを ``texturePixel()`` で読めば、ピクセルの透明度で当たり判定ができます。

.. code-block:: cpp

   bool hit(const g2::Graphics2D &g, const rig::Instance &inst, int slot, g2::vec2f screen) {
     g2::vec2f w, q;
     if (!g.fromTarget(screen, w) || !inst.armatureToAttachment(slot, w, q)) return false;
     const rig::Armature &arm = *inst.armature();
     const rig::Attachment &at = arm.slots[slot].attachments[inst.attachmentOf(slot)];
     const int x = (int)std::floor(q.x), y = (int)std::floor(q.y);
     if (x < 0 || y < 0 || x >= at.src.width || y >= at.src.height) return false;
     const g2::Color c = arm.colorKeyEnabled
         ? g2::texturePixel(*at.texture, at.src.x + x, at.src.y + y, arm.colorKey)
         : g2::texturePixel(*at.texture, at.src.x + x, at.src.y + y);
     return g2::colorA(c) >= 128;
   }

``g`` には、描画時と同じ配置を設定しておく必要があります (``draw()`` は戻るときに変換を元に戻すので、描画後の ``g`` をそのまま使えます)。
ベクターのアタッチメントにはピクセルがないため、この方法が使えるのは画像だけです。

左右反転は、配置に負のスケール (``affine2f::scaling(-1, 1)`` など) を使えば行えます。

コンパイル時オプション
================================================================================

``SHAPOGFX2D_RIG=0`` (デフォルトは 1) にすると、この機能を取り除けます。
``init()`` は false を返し、ほかの関数は何もしなくなります。

性能の目安
================================================================================

``pose()`` のコストは、ボーンの数とタイムラインの数でほぼ決まります。

FPU のないコアでは ``SHAPOGFX2D_FIXED_POINT`` がデフォルトで 1 になり、ポーズの計算から画像の描画までが固定小数点で行われます。
ただし、カスタムペイントとベクターのスロット、スケールが 128 以上の場合、位置が 32768 以上の場合は、浮動小数点の計算が使われるため遅くなります。

描画は、パーツごとに回転付きの ``drawImage()`` が 1 回で、コストはほぼ描画するピクセル数で決まります。
x86-64 で数えると (ARGB4444 から RGB565 への描画)、回転描画の 1 ピクセルは、透明なら約 25 命令、不透明なら約 50 命令、半透明 (縁) なら約 70 命令です。
斜めに描かれる手足の矩形は大部分が透明なので、dbones2cpp がデフォルトで付ける凸多角形 (``--hull 8``) の効果は大きくなります。
demorig の 1 フレームは、320x240 で 4.11M から 3.88M 命令 (−5.5%)、640x360 で 8.34M から 7.63M 命令 (−8.6%)、2 倍ズームで −10% になります (画面上の画像は同一です)。
``--fit-rotate`` で画像を回転させて余白をさらに落とすと、アトラスが 13% (338 KB → 296 KB)、ズームしたフレームがさらに約 1% 減ります (回転した画像は 1 回リサンプリングされます)。

マイコンでは、命令数と同じくらい、**テクスチャがフラッシュの前段のキャッシュに収まるかどうか** が重要です。
各パーツはフレームごとに 1 回読まれるため、合計がキャッシュより大きいと、毎フレームすべてをフラッシュから読み直すことになります。
M5Stack Tab5 (L2 256 KB) では、アトラスの行単位で 321 KB に触れる場合は 30 fps、画像ごとのテクスチャ (``--atlas-width 0``) で 216 KB の場合は 42 fps でした。
合計を減らす方法は、:doc:`../tools/dbones2cpp` の「性能のためのオプションの選び方」を参照してください。

demorig のキャラクター rgb\_chan をスケール 0.5 で変換したもの (29 ボーン、41 スロット) での測定値です (x86-64 での実行命令数)。

.. csv-table::
   :header: "処理", "命令数"

   "``pose()``", "約 17,000"
   "``draw()`` 自身のオーバーヘッド", "約 3,000 (``drawImage()`` のピクセル処理を除く)"
   "8 つの帯に分けた描画", "一度に描画する場合の 1.03 倍"
   "キャラクターと重ならない帯", "約 3,000"

コードサイズは、Cortex-M33 で 8.5 KB、Cortex-M0+ で 11.0 KB です (``-O2``)。
使わなければリンクされません。ベクター描画のコード (:doc:`vg`) は、ピクチャを描画する場合にだけリンクされます。

未対応の機能
================================================================================

メッシュの変形 (FFD、ウェイト付きメッシュ)、IK、入れ子のアーマチュア、イベント、画像スロットの RGB 色変換、追加の回転 (``clockwise`` / ``tweenRotate``)、回転やスケールを継承しないボーン、実行時のスキン切り替え、アニメーションのブレンドには対応していません。
親ボーンのスケールが縦横で異なると、子は剪断変形します。
変換ツールは、これらについて警告を出して無視します。

将来の拡張のための予約
--------------------------------------------------------------------------------

上の機能を後から追加できるように、各構造体には予約メンバーがあります。利用者が意識する必要があるのは次の点だけです。

- 構造体のメンバーは **末尾にだけ追加されます**。そのため、以前のバージョンで生成したヘッダもそのまま使えます (``-Wextra`` では ``-Wmissing-field-initializers`` の警告が出ますが、問題ありません)。
- 逆に、新しいツールで生成したヘッダを古いライブラリと組み合わせると、``rig::FORMAT_VERSION`` の ``static_assert`` によってコンパイル時に止まります。
- ``Armature::features`` / ``Animation::features`` は、データが使う機能のビットです。
  現在は ``FEATURE_SLOT_COLOR`` (スロットの色と ``COLOR`` タイムライン) と ``FEATURE_STROKE_WIDTH`` (ストローク幅と ``STROKE_WIDTH`` タイムライン) が定義されています。
  ``rig::SUPPORTED_FEATURES`` にないビットが立ったデータは、``init()`` / ``pose()`` / ``drawBind()`` が拒否します。
- データを手書きする場合、予約メンバー (``Bone::flags``、``RotateKey::turns`` など) は 0 にしてください。
