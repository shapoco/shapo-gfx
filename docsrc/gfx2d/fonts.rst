フォント
################################################################################

ヘッダ: ``shapoco/gfx2d/fonts.hpp`` (同梱 GFXfont 全部)、``shapoco/gfx2d/gfxfont.h`` (GFXfont の構造体のみ)、
``shapoco/gfx2d/lvfonts.hpp`` (同梱 LVGL フォント)、``shapoco/gfx2d/lvfont.h`` (LVGL フォントの構造体のみ)、
``shapoco/gfx2d/lv_font_conv.h`` (lv_font_conv の出力をコンパイルするためのヘッダ)

``Graphics2D::setFont()`` は 2 種類のビットマップフォントを受け付けます: Adafruit GFX 互換の **GFXfont**
(1 bit/pixel) と、lv_font_conv が生成する **LVGL フォント** (1〜8 bit/pixel のアンチエイリアス付きグリフ、
カーニング、圧縮)。どちらもポインタをそのまま ``setFont(&font)`` に渡します (``Font`` 型に暗黙変換されます)。

GFXfont 形式
================================================================================

フォントは Adafruit GFX ライブラリの ``GFXfont`` 形式です。``gfxfont.h`` は Adafruit のものを同梱しており
(BSD ライセンス)、Adafruit 向けに公開されている多数のフォントや、フォント生成ツールの出力を使えます。

構造体は ``shapoco::gfx2d`` 名前空間にあり (``gfx2d::GFXglyph``、``gfx2d::GFXfont``)、インクルードガードも
独自のものなので、Adafruit GFX や LovyanGFX / M5GFX など ``GFXfont`` を定義する他のライブラリと同時に使えます。
レイアウトは Adafruit のものと同一です。

.. code-block:: cpp

   namespace shapoco::gfx2d {

   typedef struct {
     uint16_t bitmapOffset;  // GFXfont::bitmap 内のオフセット
     uint8_t width, height;  // グリフのビットマップサイズ
     uint8_t xAdvance;       // カーソルの進み幅
     int8_t xOffset, yOffset;// カーソル位置からグリフ左上へのオフセット (yOffset はベースライン基準)
   } GFXglyph;

   typedef struct {
     uint8_t *bitmap;   // 全グリフのビットマップ (1bpp、MSB ファースト)
     GFXglyph *glyph;   // グリフ配列
     uint16_t first, last;  // 文字コードの範囲
     uint8_t yAdvance;  // 行送り
   } GFXfont;

   }  // namespace shapoco::gfx2d

同梱フォント
================================================================================

ShapoFont で生成した ShapoSans / ShapoSquareRound / MameSans ファミリと MameSeg7 を ``include/shapoco/gfx2d/font/`` に同梱しています。
フォントオブジェクトは ``shapoco::gfx2d`` 名前空間の ``const GFXfont`` です。
各フォントのヘッダは単独でもインクルードできます。

.. csv-table::
   :header: "名前", "種類", "サイズ", "備考"

   "``ShapoSansMono_s08c07``", "等幅", "8 px (大文字 7 px)", "行送り 10"
   "``ShapoSansP_s05``", "プロポーショナル", "5 px", "行送り 6"
   "``ShapoSansP_s07c05a01``", "プロポーショナル", "7 px", "行送り 8"
   "``ShapoSansP_s08c07``", "プロポーショナル", "8 px", "行送り 10"
   "``ShapoSansP_s12c09a01w02``", "プロポーショナル", "12 px", "行送り 14"
   "``ShapoSansP_s21c16a01w03``", "プロポーショナル", "21 px", "行送り 24"
   "``ShapoSansP_s27c22a01w04``", "プロポーショナル", "27 px", "行送り 32"
   "``ShapoSquareRoundP_s12c09a01w02``", "プロポーショナル (角丸の角ゴシック)", "12 px", "行送り 14"
   "``ShapoSquareRoundP_s21c16a01w03``", "プロポーショナル (角丸の角ゴシック)", "21 px", "行送り 24"
   "``ShapoSquareRoundP_s27c22a01w04``", "プロポーショナル (角丸の角ゴシック)", "27 px", "行送り 32"
   "``MameSansP_s15c12``", "プロポーショナル", "15 px", "行送り 18"
   "``MameSansP_s15c12w02``", "プロポーショナル (太字)", "15 px", "行送り 18"
   "``MameSeg7_s40c38w06``", "7 セグメント", "40 px", "行送り 48"

ShapoSans、ShapoSquareRound、MameSans はいずれも ASCII (0x20〜0x7E) を収録しています。
MameSeg7 は ``.``、``0``〜``9``、``A``〜``F`` のみを収録しています (``.`` は送り幅 0 で直前の文字に重ねて描かれます)。

使い方
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/fonts.hpp"

   g.setFont(&g2::ShapoSansP_s12c09a01w02);
   g.setTextColor(g2::Colors::WHITE);           // 前景のみ (背景は透過)
   g.drawString(8, 8, "Hello");
   g.setFont(&g2::ShapoSansMono_s08c07);
   g.setTextColor(g2::Colors::YELLOW, g2::makeColor(0, 0, 128));  // 背景色付き
   g.drawString(" world");                      // カーソル位置から続けて描く
   g.pushState();                               // 拡大・回転は変換行列で
   g.translate(8, 30);
   g.scale(2);
   g.drawString(0, 0, "x2");
   g.popState();

文字描画の詳細 (カーソルの意味、行送り、計測) は :doc:`graphics2d` を参照してください。

他のフォントを使う
================================================================================

Adafruit GFX 向けのフォント (ヘッダ形式) は、``gfx2d::GFXfont`` で組み立てられるように
名前空間の中でインクルードします。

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

   LovyanGFX / M5GFX の ``lgfx::GFXfont`` (``fonts::FreeSans9pt7b`` など) は別の構造体で、
   ``setFont()`` には渡せません (渡そうとするとコンパイルエラーになります)。

LVGL フォント形式
================================================================================

LVGL のビットマップフォント (``lv_font_t`` と ``lv_font_fmt_txt_dsc_t``、`lv_font_conv
<https://github.com/lvgl/lv_font_conv>`_ の ``--format lvgl`` 出力、および `lvgl.io のオンライン変換器
<https://lvgl.io/tools/fontconverter>`_ の出力) をそのまま読みます。構造体は ``lvfont.h`` に定義してあり
(LVGL v9 由来、MIT ライセンス、LICENSE 参照)、フィールド名と意味は LVGL と同じなので、生成された .c ファイルは
無修正でコンパイルできます。LVGL 本体は不要です。

対応範囲:

- 1 / 2 / 4 / 8 bit/pixel の非圧縮グリフと、2 / 3 / 4 bit/pixel の圧縮グリフ (``--no-compress`` なしの出力。
  XOR プリフィルタあり・なしの両方)。2 bit 以上のグリフは被覆率で文字色をブレンドします (GRAY1 ターゲットでは 50% で二値化)。
- 4 種類の文字マップ (FORMAT0 / SPARSE の tiny / full)、クラス形式とペア形式のカーニング、``fallback`` の連鎖、
  ``--stride`` の行揃え、``LV_FONT_FMT_TXT_LARGE`` = 0 (既定。グリフは最大 255×255 px)。
- 非対応: サブピクセル (``--lcd``) フォント、LVGL 本体でコンパイルしたフォントオブジェクトの受け渡し
  (``lv_font_t`` のメンバ順が異なります。後述)。使えないフォントを ``setFont()`` に渡すとフォントなしになります。

マクロ (既定はいずれも有効、CMake のオプション / ESP-IDF の Kconfig にもあります):

.. csv-table::
   :header: "マクロ", "既定", "効果"

   "``SHAPOGFX2D_LVGL_FONT``", "1", "LVGL フォント対応。0 にすると LVGL フォントは ``setFont()`` でフォントなしになる"
   "``SHAPOGFX2D_LVGL_FONT_COMPRESSED``", "1", "圧縮フォント対応 (RLE デコーダ)。0 にすると圧縮フォントは使えない"
   "``SHAPOGFX2D_UNICODE``", "1", "文字列を UTF-8 として解釈する (LVGL に限らず全文字描画)。0 にすると 1 バイト 1 文字"

メモリ
--------------------------------------------------------------------------------

LVGL フォントのデータはフラッシュ上をそのまま参照します。非圧縮フォントを変換行列なしで描くときは追加メモリを
使いません。**圧縮フォントのグリフと、拡大・回転した 2 bit 以上のグリフ** は、描く前にアリーナのスクラッチメモリへ
8 bit の被覆率として展開します (1 グリフあたり ``(box_w + 2) × (box_h + 2)`` バイト)。アリーナがない、または足りない
ときはそのグリフを描かずに送り幅だけ進めます。``Graphics2D::glyphScratchBytes(&font)`` が最大グリフの所要量を返すので、
``Graphics2D::arenaBytes(glyphScratchBytes(&font))`` 以上のアリーナを ``init()`` に渡してください
(既定の ``arenaBytes()`` のスクラッチ 2048 バイトは、同梱の 16 px フォントや 4 bit の 40 px 級のフォントに足ります)。

同梱 LVGL フォント
--------------------------------------------------------------------------------

``shapoco/gfx2d/lvfonts.hpp`` が宣言し、``shapoco::gfx2d`` 名前空間の ``const lv_font_t`` です。フォントごとに
別の翻訳単位 (``src/gfx2d/font/*.cpp``) なので、参照したものだけがリンクされます。

.. csv-table::
   :header: "名前", "元フォント", "サイズ", "備考"

   "``Unscii8``", "unscii-8 (パブリックドメイン)", "8 px、1 bit/pixel、ASCII", "行送り 9"
   "``DejaVuSans16``", "DejaVu Sans (Bitstream Vera ライセンス)", "16 px、4 bit/pixel、ASCII + Latin-1 補助", "クラスカーニング付き、行送り 20、データ約 13 KB"
   "``DejaVuSans16Compressed``", "同上", "同上を圧縮", "データ約 11 KB。``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` とアリーナが必要"
   "``MameSansP_s15c12g02``", "ShapoFont MameSansP (BSD 2-Clause)", "15 px、2 bit/pixel、ASCII", "GFXfont の ``MameSansP_s15c12`` のグレー版、行送り 18、データ約 2.5 KB"
   "``MameSansP_s15c12w02g02``", "同上 (太字)", "15 px、2 bit/pixel、ASCII", "行送り 18、データ約 2.7 KB"
   "``MameSeg7_s22c20w03g02``", "ShapoFont MameSeg7 (BSD 2-Clause)", "22 px、2 bit/pixel、7 セグメント", "``.``、``0``〜``9``、``A``〜``F`` のみ (``.`` は送り幅 0 で直前の文字に重ねて描かれます)、行送り 27、データ約 1.1 KB"
   "``MameSeg7_s40c38w06g02``", "同上", "40 px、2 bit/pixel、7 セグメント", "同上、行送り 48、データ約 3.4 KB"

.. code-block:: cpp

   #include "shapoco/gfx2d/lvfonts.hpp"

   static uint8_t arena[2048 + 2048];
   g.init(arena, sizeof(arena));             // 圧縮フォントと変換行列付きの描画に使う
   g.setFont(&g2::DejaVuSans16);
   g.setTextColor(g2::Colors::WHITE);
   g.drawString(8, 8, "Héllo, wörld");       // UTF-8、カーニング付き
   g.setFont(&g2::Unscii8);
   g.drawString(8, 32, "8x8 PIXEL FONT");

生成は ``assets/2d/lvfont/make_fonts.py`` で行います (lv_font_conv と fontTools が必要。ShapoFont のフォントは
`ShapoFont リポジトリ <https://github.com/shapoco/shapofont>`_ の ``lvgl/`` にある LVGL 形式のファイルをそのまま名前空間で包みます)。
ライセンス表記は LICENSE にあります。

自分のフォントを使う
--------------------------------------------------------------------------------

lv_font_conv (``npm install -g lv_font_conv``) またはオンライン変換器でフォントを生成します。
``--lv-include`` に ShapoGFX のヘッダを指定すると、生成ファイルがそれをインクルードします:

.. code-block:: sh

   lv_font_conv --font MyFont.ttf -r 0x20-0x7E,0x3040-0x309F --size 16 --bpp 4 \
       --format lvgl --lv-include shapoco/gfx2d/lv_font_conv.h --lv-font-name MyFont16 -o MyFont16.c

``--lv-include`` を指定しなかったファイル (``lvgl.h`` / ``lvgl/lvgl.h`` をインクルードする) は、リポジトリの
``lvgl_shim/`` ディレクトリをそのファイルをコンパイルする翻訳単位のインクルードパスに加えると、そのままコンパイル
できます (LVGL も使うプロジェクトでは、このディレクトリを LVGL 側のソースに見せないこと)。

生成した .c ファイルの使い方は 2 通りあります。

1. **C としてコンパイルする** (PlatformIO、Arduino、ESP-IDF、Pico SDK など、プロジェクトのソースを自動でコンパイルする
   環境ではそのまま)。C++ 側では ``LV_FONT_DECLARE()`` で宣言します:

   .. code-block:: cpp

      #include "shapoco/gfx2d/lv_font_conv.h"
      LV_FONT_DECLARE(MyFont16)      // extern "C" const shapoco::gfx2d::lv_font_t MyFont16;

      g.setFont(&MyFont16);

2. **C++ から名前空間の中でインクルードする** (GFXfont と同じやり方。CMake で C を有効にしていないプロジェクト向け):

   .. code-block:: cpp

      #include "shapoco/gfx2d/lv_font_conv.h"   // 先にインクルードしておく
      namespace shapoco {
      namespace gfx2d {
      #include "MyFont16.c"
      }
      }

      g.setFont(&g2::MyFont16);

圧縮フォント (``--no-compress`` なし) は小さくなりますが、グリフごとにアリーナへ展開するぶん描画が遅くなります。
変換元フォントのライセンスはビットマップにも及びます (SIL OFL は変換を Modified Version と見なし、Reserved Font
Name を使えません。商用フォントは変換を禁じていることが多いです)。

.. note::

   ``lv_font_t`` のメンバは lv_font_conv の初期化子の順に並べてあります (C++ は宣言順と異なる指示初期化子を
   受け付けないため)。そのため LVGL 本体の ``lv_font_t`` とはレイアウトが異なり、LVGL でコンパイルしたフォント
   オブジェクトを ShapoGFX に渡すことはできません。また ``lv_font_conv.h`` を LVGL の ``lvgl.h`` と同じ翻訳単位で
   インクルードしないでください (マクロが衝突します)。LVGL と同居するプロジェクトでは、ShapoGFX 用のフォントは
   必ず ``--lv-include shapoco/gfx2d/lv_font_conv.h`` で生成してください。
