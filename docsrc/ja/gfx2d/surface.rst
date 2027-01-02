Surface と Texture
################################################################################

ヘッダ: ``shapoco/gfx2d/surface.hpp``、``shapoco/gfx2d/surface_alloc.hpp`` (オプション)

Texture (読み取り専用の画像)
================================================================================

.. code-block:: cpp

   struct Texture {
     PixelFormat format;
     int16_t width;
     int16_t height;
     uint32_t stride;     // 行ピッチ (バイト)
     const void *pixels;

     const uint8_t *linePtr(int y) const;
   };

3D のテクスチャや、2D の ``drawImage()`` / ``drawBitmap()`` の入力になります。
集成体なので、``const`` データとして初期化し、フラッシュに置くことができます。

.. code-block:: cpp

   alignas(4) static const uint16_t checkerData[64 * 64] = { /* RGB565_SWAPPED */ };
   static const g2::Texture checker = {g2::PixelFormat::RGB565_SWAPPED, 64, 64, 128, checkerData};

3D レンダラで使う場合、幅と高さは 2 のべき乗でなければなりません。
``bin/img2cpp`` を使うと、画像ファイルからこの形式のヘッダを生成できます (:doc:`../tools/img2cpp`)。

Surface (書き込み可能な画像)
================================================================================

.. code-block:: cpp

   struct Surface {
     PixelFormat format;
     int16_t width;
     int16_t height;
     uint32_t stride;
     void *pixels;

     uint8_t *linePtr(int y) const;
     Texture asTexture() const;
     operator Texture() const;      // Texture に暗黙変換できる
   };

``Graphics2D`` の描画先や、``Graphics3D::render()`` の出力先になります。
``Surface`` は、そのまま別の描画の ``Texture`` として使えます (オフスクリーンに描画した結果を貼り付ける場合など)。

ヘルパー関数
--------------------------------------------------------------------------------

.. csv-table::
   :header: "関数", "説明"

   "``Texture makeTexture(PixelFormat, int w, int h, const void *pixels, uint32_t stride = 0)``", "stride = 0 は最小のストライドを意味する"
   "``Surface makeSurface(PixelFormat, int w, int h, void *pixels, uint32_t stride = 0)``", "同上"
   "``size_t surfaceBytes(PixelFormat, int w, int h)``", "隙間なく詰めた場合のバイト数"

OwnedSurface (オプション)
================================================================================

ヘッダ ``shapoco/gfx2d/surface_alloc.hpp`` は、ピクセルバッファをヒープに確保し、自動的に解放する ``OwnedSurface`` を提供します。
ライブラリ自身がメモリを確保することはないので、オフスクリーンバッファなどの寿命管理をアプリケーション側で楽にしたい場合にだけ、このヘッダをインクルードしてください。

.. code-block:: cpp

   #include "shapoco/gfx2d/surface_alloc.hpp"

   g2::OwnedSurface offscreen = g2::createSurface(g2::PixelFormat::RGB444, 96, 64);  // ゼロで初期化される
   g2::Graphics2D g(offscreen);          // const Surface & に暗黙変換される
   g.clear(g2::Colors::BLACK);
   screen.drawImage(offscreen, 10, 10);  // Texture にも暗黙変換される

- ストレージは ``std::unique_ptr<uint8_t[]>`` で所有します。ムーブはできますが、コピーはできません。
- ``valid()``、``surface()``、``format()``、``width()``、``height()``、``stride()``、``pixels()``、``bytes()`` を備えています。
- ムーブ元のオブジェクトは無効になります (``valid() == false``)。

半透明オーバーレイのキャッシュ
================================================================================

動く背景の上に重ねる、テキストやアイコンの入ったパネルは、内容がめったに変わらなくても、直接描画すると毎フレーム、すべてのストリップで描き直すことになります。
代わりに ARGB4444 のサーフェスに一度だけ描いておき、各ストリップではそのサーフェスを ``drawImage()`` で描画してください。
画面の 1 行ごとに ARGB4444 のスプライトを 1 行描くだけで済みます (ESP32-S3 / P4 では、``SHAPOGFX_PIE`` ありで 1 ピクセルあたり約 15 サイクル、なしで 57 サイクル)。
キャッシュは、内容が変わったときにだけ描き直します。

.. code-block:: cpp

   // 最初に 1 回と、テキストが変わるたびに実行する
   g2::Graphics2D c;
   c.init(arena, arenaBytes);
   c.setTarget(cache);                              // ARGB4444、パネルと同じサイズ
   c.clear(g2::makeColor(255, 255, 255, 0));        // パネルの色、アルファ 0
   c.fillRoundRect(0, 0, w, h, 10, g2::makeColor(255, 255, 255, 90));
   c.setTextOutline(g2::Colors::BLACK, 2);
   c.drawString(10, 10, "Sunny 12.3 C");

   // app::draw() の中で、ストリップごとに実行する
   g.drawImage(cache, panelX, panelY);

**クリアには** ``TRANSPARENT`` **ではなく、半透明レイヤーの色を使ってください。**
ARGB4444 の描画先への ``ALPHA`` ブレンドは、描画先のピクセルを不透明とみなして色を補間し、アルファを累積します (:doc:`graphics2d` の「ブレンドとカラーキー」を参照)。
そのため、透明な黒でクリアしたサーフェスにアルファ 90 の白いパネルを描くと、灰色として格納され、表示が暗くなってしまいます。

同じパネルを直接描画した場合との差を、PC 上で 200 × 80 のパネルを使って調べました (3 チャンネルの差の最大値、0～255)。
``TRANSPARENT`` でクリアした場合、パネルの無地の部分の差は平均 59 でした。
パネルの色、アルファ 0 でクリアした場合は平均 7 で、縁取り文字のアンチエイリアスされた輪郭では最大 40 でした。
残りの差は、ARGB4444 の色とアルファが 4 ビットしかないことによるもので、柔らかい影やグラデーションには縞 (バンディング) が現れます。

オーバーレイの中で、複数の色の半透明部分が、下に不透明なものがない状態で並ぶ場合は、最も面積の大きい部分の色でクリアしてください。
ほかの部分には、その色が少し混ざります。

圧縮画像 (オプション)
================================================================================

``shapoco/gfx2d/compressed.hpp``

フラッシュの容量が足りず、RAM (PSRAM など) には余裕がある場合は、画像を圧縮したままフラッシュに置き、使う前に RAM へ展開できます。
``img2cpp --compress`` (:doc:`../tools/img2cpp`) は、次の ``CompressedTexture`` を出力します。

.. code-block:: cpp

   struct CompressedTexture {
     PixelFormat format;
     int16_t width, height;
     uint32_t stride;         // 展開後の 1 行あたりのバイト数
     uint32_t dataBytes;      // 圧縮ストリームのサイズ
     const uint8_t *data;     // ピクセルメモリを圧縮した raw DEFLATE (RFC 1951)
     size_t pixelBytes() const;   // stride * height: decompress() に必要なメモリ
   };

.. csv-table::
   :header: "関数", "説明"

   "``bool decompress(const CompressedTexture &src, void *pixels, size_t pixelCapacity, Texture &out)``", "``src`` を ``pixels`` に展開し、``out`` をそれを参照するテクスチャにする。``pixels`` には ``src.pixelBytes()`` バイト以上が必要で、16 ビットのフォーマットでは 2 バイト境界に揃える。バッファが小さすぎる場合やデータが壊れている場合は、``out`` を変更せずに false を返す"
   "``size_t inflate(const uint8_t *src, size_t srcBytes, void *dst, size_t dstCapacity)``", "デコーダ単体。raw DEFLATE ストリーム (zlib や gzip のヘッダなし) を展開し、書き込んだバイト数を返す。エラーの場合や ``dstCapacity`` が小さすぎる場合は 0 を返す。ほかの圧縮データにも使える"

- デコーダはメモリを確保せず、スタックを約 1.5 KB 使います。どのような入力に対しても、2 つのバッファの外を読み書きすることはありません。
- 展開後のテクスチャは通常の ``Texture`` で、描画中にデコードは行いません。画像を差し替えるには、次の画像を同じメモリに展開します。
- 展開した画像は RAM 上で本来のサイズを占めます。そのため、RAM に余裕のあるボードで、画像を入れ替えながら使う場合 (背景や、画面ごとの画像など) に向いています。フラッシュに収まる画像は、圧縮せずにフラッシュに置くほうがよいでしょう。
- ストリームは、ピクセルをリトルエンディアンのメモリ順で保持します。これは、対応するすべてのターゲットのメモリ順と同じです。
