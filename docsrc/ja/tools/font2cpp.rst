font2cpp: TrueType フォントの C++ コードへの変換
################################################################################

``bin/font2cpp`` は、TrueType / OpenType フォントを、アンチエイリアスされたビットマップフォント (LVGL フォント。:doc:`../gfx2d/fonts` を参照) の C++ ヘッダに変換します。
フォントはサイズごとに 1 つ作られ、指定した文字だけを含みます。
内部で `lv_font_conv <https://github.com/lvgl/lv_font_conv>`_ を実行し、ヘッダをそのままインクルードできるように出力を包みます。

.. code-block:: sh

   bin/font2cpp --size 24 MyFont.ttf my_font.hpp                       # ASCII、24 px: fonts::MyFont24
   bin/font2cpp --size 18 --size 32 --name Jp --chars-from 'app/*.cpp' NotoSansJP-Bold.ttf jp.hpp
   bin/font2cpp --size 40 --no-ascii --chars "0123456789:." --name Digits MyFont.ttf digits.hpp
   bin/font2cpp --size 16 --range 0x3040-0x30FF --range 0xA0-0xFF MyFont.ttf kana.hpp

.. code-block:: cpp

   #include "jp.hpp"

   g.setFont(&fonts::Jp32);
   g.drawString(10, 10, "東京 晴れ");

.. important::

   ``--chars-from`` は読み込んだファイルに含まれる文字を取り込むので、プログラムのソースに書かれたテキストだけが対象になります。
   実行時に届くテキスト (天気、地名、サーバーからのメッセージなど) に必要な文字は、``--chars`` や ``--range`` で指定するか、現れうる文字列を書いたファイルを ``--chars-from`` に渡してください。
   フォントにない文字は何も描画されません。実際のデータを使って画面を確認してください。
   CJK の範囲を丸ごと含めると数 MB になります。可能であれば、代わりにサービスが送ってくる文字列を列挙してください。

Node.js が必要です。ツールは、パスに ``lv_font_conv`` があればそれを、なければ ``npx --yes lv_font_conv`` を実行します (初回にダウンロードされます)。
スクリプト自身に Python パッケージは必要ありません。

オプション
================================================================================

.. csv-table::
   :header: "オプション", "デフォルト", "説明"

   "``--size N``", "必須", "高さ (ピクセル)。複数のサイズを作るには繰り返し指定する。それぞれ ``<name><size>`` という名前のフォントになる"
   "``--name``", "ファイル名から決定 (CamelCase)", "フォントのベース名"
   "``--namespace``", "``fonts``", "フォントの名前空間"
   "``--bpp``", "``4``", "1 ピクセルあたりのビット数。1、2、4、8 のいずれか。4 なら 16 階調で、滑らかな文字には十分。1 が最もデータが小さい"
   "``--chars TEXT``", "なし", "含める文字を並べた文字列"
   "``--chars-from FILE``", "なし", "UTF-8 ファイルに現れるすべての文字を含める。繰り返し指定できる。引用符で囲んだパターン (``'app/*.cpp'``) はツールが展開するので、文字セットをプログラムの文字列リテラルに追従させられる"
   "``--range R``", "なし", "lv\_font\_conv の構文によるコードポイントの範囲 (``0x3040-0x309F``、``0xE9``)。繰り返し指定できる"
   "``--no-ascii``", "オフ", "ASCII (0x20～0x7E) を除く。指定しなければ常に含まれる"
   "``--compress``", "オフ", "ビットマップを RLE 圧縮したままにする。小さくなるが、描画に ``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` とアリーナが必要で、遅くなる"
   "``--no-kerning``", "オフ", "カーニングテーブルを除く"
   "``--lv-font-conv CMD``", "自動検出", "lv\_font\_conv を実行するコマンド"

フォントにグリフのない文字は、一覧を表示して除かれます (描画しても位置は進みません)。

出力
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/lv_font_conv.h"

   namespace fonts {
   namespace Jp32_data {              // lv_font_conv のテーブル。フォントごとに 1 つの名前空間
   using namespace shapoco::gfx2d;
   inline const uint8_t glyph_bitmap[] = { ... };
   ...
   }
   inline const shapoco::gfx2d::lv_font_t &Jp32 = Jp32_data::Jp32;
   }  // namespace fonts

- 定義は ``inline`` です。テキストを描画するすべてのファイルからインクルードでき、プログラムが持つデータのコピーは 1 つだけです (ほかのツールのヘッダは ``static`` のデータを定義するので、1 つの .cpp ファイルからインクルードします)。
- データサイズは、おおよそグリフ数 × 面積 × ``bpp / 8`` です。太字の書体の ASCII と日本語 64 文字を 32 px、1 ピクセルあたり 4 ビットで変換すると、フラッシュを 45 KB 使います。
  プログラムが表示する文字だけを変換してください。
- **行ボックスは、変換したグリフに応じて決まります。** lv\_font\_conv は、文字セットの中で最も高いグリフと最も低いグリフから行の高さとベースラインを決めます。
  そのため、数字だけのフォントにはベースラインの下に余地がなく、同じ書体でもサイズや文字セットが違うと行の高さは比例しません。
  行ボックスではなく見えている部分を基準にテキストを配置するには、``textMetrics()`` のインクボックスを使ってください (:doc:`../gfx2d/graphics2d`)。
- 生成されたビットマップには、書体のライセンスが適用されます (:doc:`../gfx2d/fonts` の「自分のフォントを使う」を参照)。
