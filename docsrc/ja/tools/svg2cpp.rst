svg2cpp: SVG の C++ コードへの変換
################################################################################

``bin/svg2cpp`` は、SVG ファイルを ``static const`` データをまとめたヘッダに変換します。
出力は、:doc:`../gfx2d/vg` の ``vg::Picture`` (静止画) か、:doc:`../gfx2d/rig` の ``rig::Armature`` + ``rig::Animation`` (SMIL アニメーション付き) です。

.. code-block:: sh

   python3 -m pip install -r bin/requirements.txt      # Pillow, numpy, fonttools
   bin/svg2cpp logo.svg logo.hpp                        # 名前空間 logo、vg::Picture
   bin/svg2cpp --scale 0.5 --font-dir /usr/share/fonts logo.svg logo.hpp
   bin/svg2cpp --rig --keep head,arm --fps 24 chara.svg chara.hpp
   bin/svg2cpp --dump chara.json chara.svg chara.hpp    # JSON の要約も書き出す

.. code-block:: cpp

   #include "logo.hpp"
   g.drawPicture(logo::picture);                       // 静止画

   #include "chara.hpp"                                // アニメーション付き (リグ)
   rig::Instance inst;
   inst.init(chara::armature, mem, sizeof(mem));
   inst.pose(chara::anim_main, rig::frameAt(chara::anim_main, seconds));
   inst.draw(g);
   rig::drawBind(g, chara::armature);                  // Instance なしのバインドポーズ

ピクチャの座標系は、SVG のピクセルサイズ (``width`` / ``height``、なければ ``viewBox``) × ``--scale`` で、原点は左上です。

オプション
================================================================================

.. csv-table::
   :header: "オプション", "デフォルト", "説明"

   "``--namespace NS``", "入力名から決定", "生成するコードの名前空間 (``logo.svg`` → ``logo``)"
   "``--scale S``", "1", "ピクチャの倍率"
   "``--picture``", "", "アニメーションを無視して、1 つの ``vg::Picture`` を生成する"
   "``--rig``", "", "``rig::Armature`` とアニメーションを生成する (SMIL 要素がある場合のデフォルト)"
   "``--keep IDS``", "", "ボーンとして残す要素の id (カンマ区切り)。``boneIndex()`` で名前から検索できる"
   "``--keep-all``", "", "id を持つすべての要素をボーンにする"
   "``--fps N``", "30", "アニメーションのフレームレート (1～255)"
   "``--duration SECONDS``", "自動", "アニメーションの長さ。デフォルトは、繰り返すアニメーションの共通周期を、ほかのアニメーションが終わるまで延ばした長さ (最大 60 秒)"
   "``--anim-name NAME``", "``main``", "アニメーションの名前 (``anim_<NAME>``)"
   "``--font FAMILY=PATH``", "", "font-family に使うフォントファイル (繰り返し指定可)。FAMILY に ``*`` を指定すると、すべてのファミリーの代替になる"
   "``--font-dir DIR``", "", "name テーブルのファミリー名で .ttf / .otf を探すフォルダ (繰り返し指定可)"
   "``--text-font EXPR``", "``nullptr``", "アウトライン化できないテキストの描画に使う GFXfont の C++ の式 (例: ``'&shapoco::gfx2d::ShapoSansP_s12c09a01w02'``)。nullptr は Graphics2D のフォントを意味する"
   "``--image-format F``", "``argb4444``", "画像のフォーマット (``argb4444`` / ``rgb565_swapped`` / ``rgb565`` / ``rgb444`` / ``gray1``)"
   "``--dither D``", "``none``", "画像のディザリング (``none`` / ``diffusion`` / ``pattern``)"
   "``--dump JSON``", "", "変換結果の要約 (図形、ボーン、スロット、タイムラインのキー数) を JSON に書き出す"
   "``--verbose``", "", "近似に関する注記を表示する"

対応する SVG
================================================================================

要素
--------------------------------------------------------------------------------

svg2cpp は次の要素を変換します。

``svg`` (``width`` / ``height`` / ``viewBox`` / ``preserveAspectRatio``)、``g``、``a``、
``path`` (絶対・相対の全コマンド。円弧は 3 次ベジェに変換)、``rect`` (``rx`` / ``ry``)、``circle``、``ellipse``、``line``、``polyline``、``polygon``、
``image`` (``data:`` URI、または SVG と同じ場所にあるファイル。``preserveAspectRatio`` に対応。フォーマットは ``--image-format`` で指定)、
``text`` / ``tspan``、``defs``、``use`` (展開する。use にサイズがあれば ``symbol`` の ``viewBox`` にも対応)、
``switch`` (``systemLanguage`` が一致する最初の子)、
``linearGradient`` / ``radialGradient`` (``href`` による継承、``objectBoundingBox`` と ``userSpaceOnUse``、``gradientTransform``、``spreadMethod``、stop-opacity。``fx`` / ``fy`` は警告を出して無視)、
``clipPath`` (単一の ``rect`` のみ。``clipPathUnits`` に対応。回転している場合は警告を出して外接矩形を使用)。

スタイル
--------------------------------------------------------------------------------

svg2cpp は次のものを解釈します。

プレゼンテーション属性、``style`` 属性、``<style>`` (型、クラス、id、``*``、カンマ、子孫の各セレクタ。詳細度と後勝ちに対応し、ほかのセレクタは警告を出して無視)、継承、
``currentColor`` (``SHAPE_*_CURRENT_COLOR`` フラグ)、CSS の色の記法全般、単位 (px、pt、mm、cm、in、pc、%)、
``fill-rule``、``stroke-linecap`` / ``linejoin`` / ``miterlimit``、
静的な ``stroke-dasharray`` / ``dashoffset``、``visibility`` / ``display``。

グループの ``opacity`` は、子孫のそれぞれに適用されます (これは近似で、子孫同士が重なる部分は SVG と異なります。ヘッダのコメントに注記されます)。

テキスト
--------------------------------------------------------------------------------

``--font`` / ``--font-dir`` でファミリーが見つかれば、アウトライン化され、1 つの ``text`` 要素が 1 つのパスになります (``x`` / ``y`` のリスト、``dx`` / ``dy``、``text-anchor``、``letter-spacing``、``kern`` テーブルに対応)。
見つからなければ、警告とともに ``vg::Text`` (``--text-font`` のビットマップフォントで描画) になります。

未対応
--------------------------------------------------------------------------------

次のものは、警告とともに無視されます: ``mask``、``pattern`` (塗りはなしになる)、``filter``、``marker``、``foreignObject``、``textPath``、SVG 形式の画像、未知の要素。

アニメーション (リグモード)
================================================================================

``animate``、``set``、``animateTransform``、``animateMotion`` のいずれかを含む SVG では、アニメーションする要素 (と、そこに至る要素、``--keep`` の id、``--keep-all`` では id を持つすべての要素) がボーンになります。
残りの静的な部分は、できるだけ少ないスロットにまとめられます (連続する静的な兄弟要素ごとに 1 スロット。親の下の最初のまとまりは、``root`` のように親の名前になります)。
ボーンの名前は要素の id です。

変換
--------------------------------------------------------------------------------

要素の静的な ``transform`` は 1 つのボーンになります (アニメーションするボーンが後に続く場合は ``<id>_base``)。
任意のアフィン変換を使えますが、スケールが ``scale16_t`` の範囲 (約 ±8) を超える場合は、警告とともに範囲内に収められます。

``animateTransform`` は、1 つにつき 1 つのボーンになります。
``additive="sum"`` の連鎖はそのまま表現されます。``replace`` では、同じ型の静的な項の 1 つが基準値になり、残りは警告とともに無視されます。
追加されるボーンの名前は、要素の id に次のものを付けた形になります: ``_translate``、``_scale``、中心のある回転では ``_pivot`` + ``_rotate`` (+ ``_unpivot``)、``_skewX`` / ``_skewY`` (近似)。
``animateMotion`` は ``_motion`` ボーンになります (``keyPoints`` / ``keyTimes`` / ``calcMode`` と、``rotate`` の auto / auto-reverse / 角度に対応)。
連鎖の最後のボーンが、要素の名前を持ちます。

属性
--------------------------------------------------------------------------------

次の属性をアニメーションできます。

- ``x`` / ``y`` / ``cx`` / ``cy``: 位置用のボーン (``<id>_pos``。ほかにボーンがなければ ``<id>``) の移動になります。
- ``r`` / ``rx`` / ``ry`` / ``width`` / ``height``: ボーンの拡大縮小になります。ストロークの太さも一緒に変わるため、警告が表示されます。
- ``opacity`` (図形に及ぶ ``fill-opacity`` / ``stroke-opacity`` を含む): スロットの不透明度になります。
- ``fill`` / ``stroke`` / ``color``: スロットの色になります。アニメーションできる色は、スロットごとに 1 つです。
- ``stroke-width``: スロットのストローク幅になります (スロットごとに 1 つ)。同じ要素のサイズが同時に変わる場合も、描画される幅は SVG と一致します。
- ``visibility`` / ``display``: アタッチメントの表示 / 非表示 (0 / -1) になります。

アプリケーションから ``setColor()`` や ``setStrokeWidth()`` で上書きすることもできます (:doc:`../gfx2d/rig`)。

タイミング
--------------------------------------------------------------------------------

次の属性に対応しています。

- ``begin`` (オフセットのみ。イベントで始まるアニメーションは、警告とともに無視されます)
- ``dur``、``repeatCount`` / ``repeatDur``、``fill``
- ``calcMode`` (discrete、linear、paced、spline)、``keyTimes``、``keySplines``
- ``values`` / ``from`` / ``to`` / ``by``、``additive``

``end``、``min`` / ``max``、``accumulate`` と、``d`` / ``points`` / ``transform`` (``animate`` によるもの) / 線の端点のアニメーションは、警告とともに無視されます。

キーの時刻は ``--fps`` のフレームに丸められます (誤差は半フレーム以内)。
繰り返しは ``--duration`` の長さまで展開されるので、長いアニメーションほどデータが大きくなります。

画像、クリップ、その他の機能
--------------------------------------------------------------------------------

ボーンになる要素の直下にある画像や、アニメーションする画像は、専用のテクスチャを持つ IMAGE アタッチメントになります。
スロットのクリップは、最も内側の ``clip-path`` の矩形です。

出力の構造
================================================================================

.. csv-table::
   :header: "名前", "内容"

   "``path<i>Ops``, ``path<i>Coords``, ``path<i>``", "パスのオペコード列、座標列、``vg::Path`` (塗りつぶし規則、制御点の境界)"
   "``stops<i>``, ``gradient<i>`` (ストロークでは ``gradient<i>s``)", "グラデーションのストップの配列と ``vg::Gradient`` (同一のストップの配列は共有する)"
   "``clip<i>``, ``text<i>``, ``img<i>Data`` / ``img<i>``", "クリップ矩形、``vg::Text``、画像のピクセル配列と ``Texture`` (同一の画像は共有する)"
   "``shapes[]``, ``picture``", "図形の配列と ``vg::Picture`` (ピクチャモード)"
   "``picture_<slot name>`` とその ``path_<slot name>_<i>`` など", "各 VECTOR アタッチメントのピクチャ (リグモード)"
   "``attachments_<slot name>``, ``clip_<slot name>``", "スロットのアタッチメントの配列とクリップ矩形"
   "``bones``, ``slots``, ``armature``", "ボーン、スロット、``rig::Armature``"
   "``anim_<name>``, ``animations[]``, ``ANIMATION_COUNT``", "``rig::Animation`` (キーの配列、タイムライン、カーブのテーブルがその前に置かれる) と、そのポインタの配列"

定数 ``OP_MOVE``～``OP_CLOSE`` が名前空間内に定義され、オペコード列で使われます。
識別子に使えない文字は ``_`` に置き換えられます (``name`` の文字列は SVG の id のままです)。
先頭のコメントには、入力ファイル、使用したオプション、グループの不透明度に関する注記、警告の一覧が書かれます。

制限事項
================================================================================

上限は、ボーン、スロット、タイムラインがそれぞれ 255 個、カーブのテーブルが 253 個、フレームが 65535、パスあたりのオペコードが 65535 個、ストップが 255 個、``use`` の入れ子が 8 段です。
グループの不透明度、キーの時刻のフレームへの丸め、入れ子の不透明度の積とスキューの補間 (区分線形)、3 次ベジェ 4 本で表す円、角度 (1/65536 回転) と拡大率 (Q12) の量子化は近似です。

複雑なイラストは、組込みシステムでの描画には向いていません (ボーンとスロットが 255 個までなのもそのためです)。
アイコン、メーター、小さなキャラクターでの利用を想定しています。
