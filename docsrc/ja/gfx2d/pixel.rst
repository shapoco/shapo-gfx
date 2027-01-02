ピクセルフォーマットと色
################################################################################

ヘッダ: ``shapoco/gfx2d/pixel.hpp`` (``shapoco/gfx2d/gfx2d.hpp`` からインクルードされます)

PixelFormat
================================================================================

.. code-block:: cpp

   enum class PixelFormat : uint8_t { GRAY1, RGB444, ARGB4444, RGB565_SWAPPED, RGB565 };

.. csv-table::
   :header: "値", "ビット/px", "メモリ配置", "ネイティブピクセル (レジスタ上の表現)"

   "``GRAY1``", "1", "バイト内で MSB ファースト、1 = 白", "0 または 1"
   "``RGB444``", "12", "2 ピクセルを 3 バイトに格納: ``R1G1``、``B1R2``、``G2B2``", "``0x0RGB``"
   "``ARGB4444``", "16", "ネイティブの ``uint16_t``", "``0xARGB``、A = 15 で不透明"
   "``RGB565_SWAPPED``", "16", "CPU のバイト順に対してバイトスワップして格納した ``uint16_t``。リトルエンディアンの CPU では byte0 = ``RRRRRGGG``、byte1 = ``GGGBBBBB``", "``RRRRRGGGGGGBBBBB`` (5/6/5)"
   "``RGB565``", "16", "ネイティブの ``uint16_t`` (CPU のバイト順)", "``RRRRRGGGGGGBBBBB`` (5/6/5)"

各行はバイト境界から始まり、行と行の間隔は ``stride`` バイトです。
``minStride(format, width)`` は、``width`` ピクセルを格納できる最小のストライドを返します。

「ネイティブピクセル」とは、後述のカーソルや変換関数がレジスタ上で扱う、1 ピクセル分の値のことです。
``RGB565_SWAPPED`` はメモリ上ではバイトスワップされていますが、レジスタ上では通常の 5/6/5 のビット配置になります。
2 つの 16 ビットフォーマットの名前は、固定のバイト順ではなく、CPU のバイト順との関係を表します (``RGB565`` は CPU の順序のまま、``RGB565_SWAPPED`` はアクセスのたびに 2 つのバイトを入れ替えます)。
対象の CPU (ARM、Xtensa、RISC-V、x86、WebAssembly) はすべてリトルエンディアンなので、``RGB565_SWAPPED`` はメモリ上で上位バイトが先になり、8 ビットバスのディスプレイへの転送順と一致します。
``RGB565`` (デフォルトでは無効、``SHAPOGFX_FORMAT_RGB565=1`` で有効) は、同じピクセルを CPU のバイト順で保持するため、読み書きのたびのバイトスワップが不要です (バイト反転命令を持たない Xtensa (ESP32-S3) と RISC-V (ESP32-P4) で特に効果があります)。

BlendMode
--------------------------------------------------------------------------------

.. code-block:: cpp

   enum class BlendMode : uint8_t { NONE, ALPHA, ADD };

.. csv-table::
   :header: "値", "説明"

   "``NONE``", "上書き"
   "``ALPHA``", "アルファブレンド"
   "``ADD``", "加算ブレンド (飽和あり)"

ヘルパー関数
--------------------------------------------------------------------------------

.. csv-table::
   :header: "関数", "説明"

   "``int bitsPerPixel(PixelFormat)``", "1 ピクセルあたりのビット数"
   "``uint32_t minStride(PixelFormat, int width)``", "最小の行ピッチ (バイト)"
   "``bool isFormatEnabled(PixelFormat)``", "そのフォーマットがコンパイル時に有効にされているか"

Color (ARGB8888)
================================================================================

.. code-block:: cpp

   using Color = uint32_t;  // 0xAARRGGBB

2D API が受け取る唯一の色の型です。アルファは 255 で不透明、0 で完全に透明です。
描画を呼び出すたびに描画先のフォーマットへ変換されるため、フォーマットによらず同じコードが動作します。

.. csv-table:: 定数 (``Colors`` 名前空間)
   :header: "値", "色"

   "``Colors::TRANSPARENT``", "完全に透明 (0x00000000)"
   "``Colors::BLACK`` / ``WHITE`` / ``GRAY`` / ``SILVER``", "黒 / 白 / 灰色 / 銀色"
   "``Colors::RED`` / ``GREEN`` / ``BLUE``", "赤 / 緑 / 青"
   "``Colors::YELLOW`` / ``CYAN`` / ``MAGENTA``", "黄 / シアン / マゼンタ"

.. csv-table:: 生成と分解
   :header: "関数", "説明"

   "``Color makeColor(int r, int g, int b, int a = 255)``", "0～255 の成分から生成 (範囲外の値はクランプする)"
   "``Color makeColorF(float r, float g, float b, float a = 1)``", "0～1 の浮動小数点数から生成"
   "``Color makeColorF(const colorf &)``", "``colorf`` (3D API の浮動小数点の色) から生成"
   "``Color makeColorHsv(int h, int s, int v, int a = 255)``", "HSV から生成。h は度数 (どのような値も 0～359 に折り返す)、s と v は 0～255"
   "``Color colorWithAlpha(Color, int a)``", "アルファだけを置き換える"
   "``Color lerpColor(Color a, Color b, int t)``", "補間。t は 0～256 (256 で b になる)"
   "``int colorA/R/G/B(Color)``", "成分を取り出す"
   "``uint32_t colorAlpha64(Color)``", "アルファを 0～64 に変換する (ブレンド用)"

フォーマットごとの変換
================================================================================

各フォーマットのネイティブピクセルとの相互変換や、アルファブレンド、加算ブレンドを行う関数です。
すべて ``inline`` で、ピクセルごとのループの中で使うことを想定しています。

.. csv-table::
   :header: "関数", "説明"

   "``uint32_t colorToNative(PixelFormat, Color)`` / ``Color nativeToColor(PixelFormat, uint32_t)``", "任意のフォーマットとの相互変換"
   "``makeRgb565(r5, g6, b5)``, ``colorToRgb565``, ``rgb565ToColor``", "RGB565 (5/6/5)"
   "``packRgb565(float r, g, b)`` / ``packRgb565(colorf)``", "浮動小数点数から RGB565 へ変換 (最も近い値に丸める)"
   "``packRgb565Swapped(...)``", "同上。ただし RGB565\_SWAPPED のメモリ順 (バイトスワップ済み) で返す"
   "``blendAlphaRgb565(dst, src, alpha64)``", "アルファブレンド (アルファは 0～64)"
   "``addSaturateRgb565(dst, r5, g6, b5)`` / ``addSaturateRgb565(dst, src)``", "飽和加算"
   "``blendRowRgb565<SWAP>(dst, n, src, alpha64)``, ``addRowRgb565<SWAP>(dst, n, src)``", "上の 2 つを、``n`` ピクセルの行に対して 1 色で行う。可能なところでは 32 ビットワードごとに 2 ピクセルずつ処理する (``SWAP``: ピクセルが RGB565\_SWAPPED であることを示す。``src`` はネイティブ)"
   "``makeRgb444``, ``colorToRgb444``, ``rgb444ToColor``, ``rgb565ToRgb444``, ``rgb444ToRgb565``, ``blendAlphaRgb444``, ``addSaturateRgb444``", "RGB444"
   "``makeArgb4444``, ``colorToArgb4444``, ``argb4444ToColor``, ``blendAlphaArgb4444``, ``addSaturateArgb4444``", "ARGB4444。ブレンド結果のアルファは、両者を合成した不透明度になる"
   "``colorToGray1``, ``rgb565ToGray1``, ``gray1ToColor``", "GRAY1 (輝度でしきい値処理する)"
   "``bswap16(uint16_t)``", "バイトスワップ"
   "``fill16(uint16_t *dst, int n, uint16_t v)``", "16 ビット値の高速な塗りつぶし (可能なところでは 32 ビットで書き込む)"
   "``log2Floor(int)``", "floor(log2(v))"

ピクセルカーソル
================================================================================

1 行のピクセルに順番にアクセスするための小さな構造体です。
フォーマットごとに ``CursorGray1``、``CursorRgb444``、``CursorArgb4444``、``CursorRgb565Swapped``、``CursorRgb565`` があり、インタフェースはすべて同じです。
2D と 3D の両方のラスタライザを構成する部品で、アプリケーションからも利用できます。

.. code-block:: cpp

   struct CursorRgb565Swapped {
     void init(void *line, int x);   // line から始まる行のピクセル x に移動する
     uint32_t read() const;          // 現在のピクセル (ネイティブ表現)
     void write(uint32_t native);    // 現在のピクセルに書き込む
     void next();                    // 1 ピクセル進む
     void skip(int n);               // n ピクセル進む
     void fill(int n, uint32_t v);   // n ピクセルを v で塗って進む
   };

``RGB444`` のカーソルは x が奇数のときのニブル境界を、``GRAY1`` のカーソルはビット位置を、それぞれ内部で管理します。

テンプレートヘルパー
--------------------------------------------------------------------------------

.. csv-table::
   :header: "名前", "説明"

   "``FormatTraits<F>``", "``Cursor`` 型、``fromColor()``、``toColor()``、``fromRgb565()`` を提供する"
   "``blendNative<F>(dst, src, alpha64)``", "ネイティブピクセル同士のアルファブレンド"
   "``addNative<F>(dst, src)``", "ネイティブピクセル同士の飽和加算"

例: 自作のループで市松模様を描く
--------------------------------------------------------------------------------

.. code-block:: cpp

   uint16_t pixels[64 * 64];  // RGB565_SWAPPED
   for (int y = 0; y < 64; y++) {
     g2::CursorRgb565Swapped cur;
     cur.init(pixels + y * 64, 0);
     for (int x = 0; x < 64; x++) {
       bool c = ((x >> 3) ^ (y >> 3)) & 1;
       cur.write(g2::makeRgb565(c ? 31 : 8, c ? 63 : 16, c ? 31 : 8));  // ネイティブの 5/6/5
       cur.next();
     }
   }
