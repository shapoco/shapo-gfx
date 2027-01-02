フォント
################################################################################

ヘッダ: ``shapoco/gfx2d/fonts.hpp`` (同梱のすべての GFXfont)、``shapoco/gfx2d/gfxfont.h`` (GFXfont の構造体のみ)、
``shapoco/gfx2d/lvfonts.hpp`` (同梱の LVGL フォント)、``shapoco/gfx2d/lvfont.h`` (LVGL フォントの構造体のみ)、
``shapoco/gfx2d/lv_font_conv.h`` (lv\_font\_conv の出力をコンパイルするためのヘッダ)

``Graphics2D::setFont()`` には、2 種類のビットマップフォントを渡せます。
Adafruit GFX 互換の **GFXfont** (1 ビット/ピクセル) と、lv\_font\_conv で生成した **LVGL フォント** (1～8 ビット/ピクセルのアンチエイリアス付きグリフ、カーニング、圧縮に対応) です。
どちらも、ポインタをそのまま ``setFont(&font)`` に渡してください (``Font`` 型に暗黙変換されます)。

GFXfont 形式
================================================================================

Adafruit GFX ライブラリの ``GFXfont`` 形式のフォントを使います。
``gfxfont.h`` は Adafruit のもの (BSD ライセンス) を同梱しているので、Adafruit 向けに公開されている多くのフォントや、フォント生成ツールの出力を利用できます。

構造体は ``shapoco::gfx2d`` 名前空間にあり (``gfx2d::GFXglyph``、``gfx2d::GFXfont``)、インクルードガードも ShapoGFX 独自のものです。
そのため、Adafruit GFX や LovyanGFX / M5GFX など、``GFXfont`` を定義するほかのライブラリと併用できます。
メモリ配置は Adafruit のものと同じです。

.. code-block:: cpp

   namespace shapoco::gfx2d {

   typedef struct {
     uint16_t bitmapOffset;  // GFXfont::bitmap 内のオフセット
     uint8_t width, height;  // グリフのビットマップのサイズ
     uint8_t xAdvance;       // カーソルの送り幅
     int8_t xOffset, yOffset;// カーソル位置からグリフの左上までのオフセット (yOffset はベースライン基準)
   } GFXglyph;

   typedef struct {
     uint8_t *bitmap;   // 全グリフのビットマップ (1bpp、MSB ファースト)
     GFXglyph *glyph;   // グリフの配列
     uint16_t first, last;  // 文字コードの範囲
     uint8_t yAdvance;  // 行送り
   } GFXfont;

   }  // namespace shapoco::gfx2d

同梱フォント
================================================================================

ShapoFont で生成した ShapoSans / ShapoSquareRound / MameSans の各ファミリーと MameSeg7 を、``include/shapoco/gfx2d/font/`` に同梱しています。
フォントオブジェクトは、``shapoco::gfx2d`` 名前空間の ``const GFXfont`` です。
フォントごとのヘッダを個別にインクルードすることもできます。

.. csv-table::
   :header: "名前", "種類", "サイズ", "備考"

   "``ShapoSansMono_s08c07``", "等幅", "8 px (大文字 7 px)", "行送り 10"
   "``ShapoSansP_s05``", "プロポーショナル", "5 px", "行送り 6"
   "``ShapoSansP_s07c05a01``", "プロポーショナル", "7 px", "行送り 8"
   "``ShapoSansP_s08c07``", "プロポーショナル", "8 px", "行送り 10"
   "``ShapoSansP_s12c09a01w02``", "プロポーショナル", "12 px", "行送り 14"
   "``ShapoSansP_s21c16a01w03``", "プロポーショナル", "21 px", "行送り 24"
   "``ShapoSansP_s27c22a01w04``", "プロポーショナル", "27 px", "行送り 32"
   "``ShapoSquareRoundP_s12c09a01w02``", "プロポーショナル (角の丸い四角形のサンセリフ体)", "12 px", "行送り 14"
   "``ShapoSquareRoundP_s21c16a01w03``", "プロポーショナル (角の丸い四角形のサンセリフ体)", "21 px", "行送り 24"
   "``ShapoSquareRoundP_s27c22a01w04``", "プロポーショナル (角の丸い四角形のサンセリフ体)", "27 px", "行送り 32"
   "``MameSansP_s15c12``", "プロポーショナル", "15 px", "行送り 18"
   "``MameSansP_s15c12w02``", "プロポーショナル (太字)", "15 px", "行送り 18"
   "``MameSeg7_s40c38w06``", "7 セグメント", "40 px", "行送り 48"

ShapoSans、ShapoSquareRound、MameSans には、いずれも ASCII (0x20～0x7E) が含まれます。
MameSeg7 に含まれるのは、``.``、``0``～``9``、``A``～``F`` だけです (``.`` は送り幅がゼロで、直前の文字に重ねて描画されます)。

使い方
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/fonts.hpp"

   g.setFont(&g2::ShapoSansP_s12c09a01w02);
   g.setTextColor(g2::Colors::WHITE);           // 前景色のみ (背景は透明)
   g.drawString(8, 8, "Hello");
   g.setFont(&g2::ShapoSansMono_s08c07);
   g.setTextColor(g2::Colors::YELLOW, g2::makeColor(0, 0, 128));  // 背景色あり
   g.drawString(" world");                      // カーソル位置から続ける
   g.pushState();                               // 拡大縮小と回転は変換行列で行う
   g.translate(8, 30);
   g.scale(2);
   g.drawString(0, 0, "x2");
   g.popState();

テキスト描画の詳細 (カーソルの意味、行送り、寸法の測定) は :doc:`graphics2d` を参照してください。

ほかのフォントを使う
================================================================================

Adafruit GFX 用のフォント (ヘッダ形式) は、``gfx2d::GFXfont`` を使ってビルドされるように、名前空間の中でインクルードしてください。

.. code-block:: cpp

   #include "shapoco/gfx2d/gfxfont.h"

   #ifndef PROGMEM
   #define PROGMEM
   #endif

   namespace shapoco {
   namespace gfx2d {
   #include "FreeSans9pt7b.h"
   }
   }

   g.setFont(&g2::FreeSans9pt7b);

.. note::

   LovyanGFX / M5GFX の ``lgfx::GFXfont`` (``fonts::FreeSans9pt7b`` など) は別の構造体なので、``setFont()`` には渡せません (渡そうとするとコンパイルエラーになります)。

LVGL フォント形式
================================================================================

LVGL のビットマップフォント (``lv_font_t`` と ``lv_font_fmt_txt_dsc_t``) をそのまま読み込めます。
これは、`lv_font_conv <https://github.com/lvgl/lv_font_conv>`_ の ``--format lvgl`` や、`lvgl.io のオンラインコンバータ <https://lvgl.io/tools/fontconverter>`_ が出力する形式です。
構造体は ``lvfont.h`` で定義しています (LVGL v9 に由来、MIT ライセンス、LICENSE を参照)。
フィールドの名前と意味は LVGL のものと同じなので、生成された .c ファイルは修正なしでコンパイルできます。LVGL 本体は不要です。

対応している機能は次のとおりです。

- 1 / 2 / 4 / 8 ビット/ピクセルの非圧縮グリフと、2 / 3 / 4 ビット/ピクセルの圧縮グリフ (``--no-compress`` を付けない出力。XOR プレフィルタの有無は問いません)。
  2 ビット以上のグリフは、カバレッジに応じてテキストの色をブレンドします (描画先が GRAY1 の場合は 50% をしきい値とします)。
- 4 種類の文字マップ (FORMAT0 / SPARSE、tiny / full)、クラス単位とペア単位のカーニング、``fallback`` の連鎖、``--stride`` による行の境界揃え、``LV_FONT_FMT_TXT_LARGE`` = 0 (デフォルト。255×255 px までのグリフ)。
- 未対応: サブピクセル (``--lcd``) のフォントと、LVGL 自身がコンパイルしたフォントオブジェクト (後述のとおり、``lv_font_t`` のメンバーの順序が異なるため)。
  使えないフォントを ``setFont()`` に渡すと、フォントなしの状態になります。

次のマクロがあります (デフォルトではすべて有効。CMake のオプションや ESP-IDF の Kconfig でも設定できます)。

.. csv-table::
   :header: "マクロ", "デフォルト", "効果"

   "``SHAPOGFX2D_LVGL_FONT``", "1", "LVGL フォントへの対応。0 にすると、LVGL フォントを ``setFont()`` に渡してもフォントなしになる"
   "``SHAPOGFX2D_LVGL_FONT_COMPRESSED``", "1", "圧縮フォントへの対応 (RLE デコーダ)。0 にすると、圧縮フォントは使えない"
   "``SHAPOGFX2D_TEXT_EFFECT``", "1", "テキストの縁取りと影 (``setTextOutline()``、``setTextShadow()``)。0 にすると、設定は保持されるが描画されない"
   "``SHAPOGFX2D_UNICODE``", "1", "文字列を UTF-8 として解釈する (LVGL だけでなく、すべてのテキスト描画が対象)。0 にすると、1 バイトを 1 文字とする"

メモリ
--------------------------------------------------------------------------------

LVGL フォントのデータは、フラッシュ上のものを直接参照します。非圧縮フォントを変換行列なしで描画する場合、追加のメモリは使いません。
**圧縮フォントのグリフと、拡大縮小や回転をした 2 ビット以上のグリフ** は、描画前に、8 ビットのカバレッジとしてアリーナのスクラッチメモリに展開されます (1 グリフあたり ``(box_w + 2) × (box_h + 2)`` バイト)。
アリーナがない場合や小さすぎる場合、そのグリフは描画されず、送り幅だけが適用されます。
``Graphics2D::glyphScratchBytes(&font)`` は最大のグリフに必要な量を返すので、``Graphics2D::arenaBytes(glyphScratchBytes(&font))`` 以上のアリーナを ``init()`` に渡してください (``arenaBytes()`` のデフォルトである 2048 バイトのスクラッチは、同梱の 16 px フォントや、40 px 程度の 4 ビットフォントには十分です)。

同梱の LVGL フォント
--------------------------------------------------------------------------------

``shapoco/gfx2d/lvfonts.hpp`` で、``shapoco::gfx2d`` 名前空間の ``const lv_font_t`` として宣言されています。
フォントごとに別の翻訳単位 (``src/gfx2d/font/*.cpp``) になっているので、参照したものだけがリンクされます。

.. csv-table::
   :header: "名前", "元のフォント", "サイズ", "備考"

   "``Unscii8``", "unscii-8 (パブリックドメイン)", "8 px、1 ビット/ピクセル、ASCII", "行送り 9"
   "``DejaVuSans16``", "DejaVu Sans (Bitstream Vera ライセンス)", "16 px、4 ビット/ピクセル、ASCII + Latin-1 Supplement", "クラスカーニング付き、行送り 20、データは約 13 KB"
   "``DejaVuSans16Compressed``", "同上", "上記の圧縮版", "データは約 11 KB。``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` とアリーナが必要"
   "``MameSansP_s15c12g02``", "ShapoFont MameSansP (BSD 2-Clause)", "15 px、2 ビット/ピクセル、ASCII", "GFXfont の ``MameSansP_s15c12`` のグレースケール版、行送り 18、データは約 2.5 KB"
   "``MameSansP_s15c12w02g02``", "同上 (太字)", "15 px、2 ビット/ピクセル、ASCII", "行送り 18、データは約 2.7 KB"
   "``MameSeg7_s22c20w03g02``", "ShapoFont MameSeg7 (BSD 2-Clause)", "22 px、2 ビット/ピクセル、7 セグメント", "``.``、``0``～``9``、``A``～``F`` のみ (``.`` は送り幅がゼロで、直前の文字に重ねて描画される)、行送り 27、データは約 1.1 KB"
   "``MameSeg7_s40c38w06g02``", "同上", "40 px、2 ビット/ピクセル、7 セグメント", "同上、行送り 48、データは約 3.4 KB"

.. code-block:: cpp

   #include "shapoco/gfx2d/lvfonts.hpp"

   static uint8_t arena[2048 + 2048];
   g.init(arena, sizeof(arena));             // 圧縮フォントと、変換行列を使う描画で使われる
   g.setFont(&g2::DejaVuSans16);
   g.setTextColor(g2::Colors::WHITE);
   g.drawString(8, 8, "Héllo, wörld");       // UTF-8、カーニングあり
   g.setFont(&g2::Unscii8);
   g.drawString(8, 32, "8x8 PIXEL FONT");

これらのフォントは ``assets/2d/lvfont/make_fonts.py`` で生成しています (lv\_font\_conv と fontTools が必要です)。
ShapoFont のフォントは、`ShapoFont リポジトリ <https://github.com/shapoco/shapofont>`_ の ``lvgl/`` にある LVGL 形式のファイルを、そのまま名前空間で囲んだものです。
ライセンス表示は LICENSE にあります。

自分のフォントを使う
--------------------------------------------------------------------------------

手軽なのは :doc:`../tools/font2cpp` を使う方法です。指定した文字とサイズで lv\_font\_conv を実行し、そのままインクルードできるヘッダを出力します。
この節の残りでは、手作業で変換したファイルの使い方を説明します。

lv\_font\_conv (``npm install -g lv_font_conv``) かオンラインコンバータで、フォントを生成します。
``--lv-include`` に ShapoGFX のヘッダを指定すると、生成されるファイルがそのヘッダをインクルードします。

.. code-block:: sh

   lv_font_conv --font MyFont.ttf -r 0x20-0x7E,0x3040-0x309F --size 16 --bpp 4 \
       --format lvgl --lv-include shapoco/gfx2d/lv_font_conv.h --lv-font-name MyFont16 -o MyFont16.c

``--lv-include`` なしで生成したファイル (``lvgl.h`` / ``lvgl/lvgl.h`` をインクルードするもの) も、そのファイルをコンパイルする翻訳単位のインクルードパスに、リポジトリの ``lvgl_shim/`` ディレクトリを加えれば、そのままコンパイルできます (LVGL も使うプロジェクトでは、このディレクトリが LVGL のソースから見えないようにしてください)。

生成された .c ファイルの使い方は 2 通りあります。

1. **C としてコンパイルする** (PlatformIO、Arduino、ESP-IDF、Pico SDK など、プロジェクトのソースを自動的にコンパイルする環境では、そのまま動作します)。
   C++ 側では ``LV_FONT_DECLARE()`` で宣言します。

   .. code-block:: cpp

      #include "shapoco/gfx2d/lv_font_conv.h"
      LV_FONT_DECLARE(MyFont16)      // extern "C" const shapoco::gfx2d::lv_font_t MyFont16;

      g.setFont(&MyFont16);

2. **C++ から名前空間の中でインクルードする** (GFXfont と同じ方法です。CMake で C を有効にしていないプロジェクト向け)。

   .. code-block:: cpp

      #include "shapoco/gfx2d/lv_font_conv.h"   // これを先にインクルードする
      namespace shapoco {
      namespace gfx2d {
      #include "MyFont16.c"
      }
      }

      g.setFont(&g2::MyFont16);

   lv\_font\_conv が生成するファイルは、どれも同じ static な名前 (``glyph_bitmap``、``glyph_dsc``、``cmaps``、``font_dsc`` など) を定義します。
   そのため、この方法で 2 つのフォントを 1 つの翻訳単位にインクルードすると、名前が衝突します。
   ``shapoco::gfx2d`` の中で、フォントごとに専用の名前空間 (または専用の .cpp ファイル) を用意してください。

   .. code-block:: cpp

      #include "shapoco/gfx2d/lv_font_conv.h"
      namespace shapoco { namespace gfx2d {
      namespace my_font16 {
      #include "MyFont16.c"
      }
      namespace my_font24 {
      #include "MyFont24.c"
      }
      } }

      g.setFont(&g2::my_font16::MyFont16);

   見つかった .c ファイルをすべてコンパイルするビルドシステムでは、C として二重にコンパイルされないように、生成されたファイルの拡張子を変えてください (``.inc`` など)。

TTF から変換したフォントの行ボックスは、グリフよりも高くなります (フォントのアセントとディセントの合計で、多くの場合 ``--size`` の約 1.4 倍)。
また、``drawString()`` は、大文字の上端ではなく行ボックスの上端を ``y`` に合わせます。
大きなテキストのレイアウトは、実際に描画した画像で確認してください。

圧縮フォント (``--no-compress`` なし) はサイズが小さくなりますが、グリフごとにアリーナへ展開するため、描画は遅くなります。
元のフォントのライセンスは、ビットマップにも適用されます (SIL OFL では変換も Modified Version とみなされるため、Reserved Font Name は使えません。商用フォントでは変換が禁止されていることもよくあります)。

.. note::

   ``lv_font_t`` のメンバーは、lv\_font\_conv が出力する初期化子と同じ順序に並べてあります (C++ の指示付き初期化子は、宣言と異なる順序では使えないためです)。
   そのため、LVGL 自身の ``lv_font_t`` とはメモリ配置が異なり、LVGL がコンパイルしたフォントオブジェクトを ShapoGFX に渡すことはできません。
   また、``lv_font_conv.h`` を LVGL の ``lvgl.h`` と同じ翻訳単位でインクルードしないでください (マクロが衝突します)。
   LVGL と共存するプロジェクトでは、ShapoGFX 用のフォントを必ず ``--lv-include shapoco/gfx2d/lv_font_conv.h`` を付けて生成してください。
