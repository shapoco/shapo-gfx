ベクトルと行列
################################################################################

ヘッダ: ``shapoco/gfx2d/math2d.hpp`` (2D)、``shapoco/gfx3d/math3d.hpp`` (3D)

2D の型 (``shapoco::gfx2d``)
================================================================================

.. csv-table::
   :header: "型", "説明"

   "``vec2f { float x, y; }``", "2D ベクトル。``+``、``-``、``*`` (スカラー)、``dot()``、``lerp()``"
   "``vec2i { int x, y; }``", "整数座標。``+``、``-``、``*`` (整数)、``==``、``!=``"
   "``colorf { float r, g, b, a; }``", "浮動小数点の色 (3D API のマテリアルとライトに使う)。``+``、``*`` (色、スカラー)、``lerp()``"
   "``Rect { int x, y, width, height; }``", "半開区間の矩形。``right()``、``bottom()``、``isEmpty()``、``contains(x, y)``、``normalized()``、``intersect(r)``、``offset(dx, dy)``"
   "``clamp01(float)``、``clampf(v, lo, hi)``、``clampInt(lo, hi, v)``", "値の範囲の制限。``clampf`` は NaN を ``lo`` にする"
   "``lerp(a, b, t)``、``smoothstep(e0, e1, x)``", "浮動小数点数の線形補間と、e0 で 0、e1 で 1 になる S 字の補間"
   "``RectF { float x, y, width, height; }``", "``Rect`` の浮動小数点版 (連続座標)。``Rect`` から暗黙変換できる。``right()``、``bottom()``、``isEmpty()``、``normalized()``、``offset(dx, dy)``"
   "``affine2f { float a, b, c, d, tx, ty; }``", "2D アフィン変換。後述"

affine2f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct affine2f {  // x' = a x + c y + tx,  y' = b x + d y + ty
     float a, b, c, d, tx, ty;
     static affine2f identity();
     static affine2f translation(float x, float y);
     static affine2f scaling(float sx, float sy);
     static affine2f scaling(float s);
     static affine2f rotation(float angle);                  // 原点を中心とする
     static affine2f rotation(float angle, float cx, float cy);  // (cx, cy) を中心とする
     static affine2f shearing(float kx, float ky);           // x' = x + kx y, y' = ky x + y
     // 画像の点 (pivotX, pivotY) を (x, y) に移し、その点を中心に (sx, sy) 倍に拡大縮小して angle 回転する
     static affine2f placement(float x, float y, float angle, float sx = 1,
                               float sy = 1, float pivotX = 0, float pivotY = 0);

     // 右から乗算する (canvas のコンテキストと同じく、後に書いたものが先に作用する)
     affine2f &translate(float x, float y);
     affine2f &scale(float sx, float sy);
     affine2f &scale(float s);
     affine2f &rotate(float angle);
     affine2f &shear(float kx, float ky);
     affine2f &multiply(const affine2f &m);

     vec2f apply(float x, float y) const;  vec2f apply(const vec2f &) const;
     vec2f applyLinear(const vec2f &) const;  // 平行移動なし (方向ベクトル用)
     float determinant() const;
     bool invert(affine2f &out) const;       // 逆変換。特異なら false
   };
   affine2f operator*(const affine2f &m, const affine2f &n);  // n の後に m
   vec2f operator*(const affine2f &m, const vec2f &p);

座標は連続値で、ピクセル (x, y) は ``[x, x + 1) x [y, y + 1)`` の範囲を占めます (``translation(10, 20)`` では、画像の左上の角がピクセル (10, 20) の左上の角に重なります)。
角度の単位はラジアンです。y 軸が下向きなので、正の角度は画面上で時計回りになります。

.. code-block:: cpp

   // 中心が (x, y) に来るように画像を配置し、その中心で回転と拡大縮小をする
   g2::affine2f m = g2::affine2f::translation(x, y);
   m.rotate(angle).scale(2.0f).translate(-w * 0.5f, -h * 0.5f);
   // 同じ変換
   g2::affine2f m2 = g2::affine2f::placement(x, y, angle, 2, 2, w * 0.5f, h * 0.5f);

ハッシュとノイズ (``noise.hpp``)
================================================================================

ヘッダ: ``shapoco/gfx2d/noise.hpp`` (オプション。ほかのヘッダからはインクルードされません)

プロシージャルテクスチャ、地形、パーティクルのための関数です (``shapoco::gfx2d``)。どのプラットフォームでも、毎回同じ値を返します。

.. csv-table::
   :header: "関数", "説明"

   "``hash32(x)``、``hash32(x, y, seed)``", "よく混ざった 32 ビット値"
   "``hash01(x)``、``hash01(x, y, seed)``", "同じ値を [0, 1) の浮動小数点数にしたもの"
   "``valueNoise(x, y, seed = 0)``", "バリューノイズ (0～1)"
   "``fbm(x, y, octaves, seed = 0)``", "バリューノイズのフラクタル和 (-1～1)"
   "``Rng``", "小さな乱数生成器 (xorshift32)。``next()``、``uniform()``、``range(lo, hi)``、``below(n)``"

3D の型 (``shapoco::gfx3d``)
================================================================================

``vec2f``、``colorf``、``clamp01``、``clampf``、``lerp``、``smoothstep`` は ``gfx2d`` から再エクスポートされています。

vec3f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct vec3f { float x, y, z; };

``+``、``-``、単項の ``-``、``*`` (スカラー)、``dot()``、``cross()``、``length()``、``normalize()``、``lerp()``、``reflect(in, n)`` (進行方向 ``in`` を、単位法線 ``n`` の鏡で反射した方向)

mat4f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct mat4f {
     float m[16];   // 列優先: m[col * 4 + row] (OpenGL 互換)
   };

.. csv-table:: 生成関数 (静的)
   :header: "関数", "説明"

   "``identity()``", "単位行列"
   "``translation(x, y, z)``", "平行移動"
   "``rotation(angle, axis)``", "軸まわりの回転 (ラジアン。軸は正規化しなくてよい)"
   "``scaling(x, y, z)``", "拡大縮小"
   "``perspective(fovY, aspect, zNear, zFar)``", "透視投影"
   "``orthographic(l, r, b, t, zNear, zFar)``", "平行投影"
   "``lookAt(eye, target, up)``", "ビュー行列"
   "``fromQuaternion(x, y, z, w)``", "単位クォータニオンから作る回転行列"

.. csv-table:: 演算
   :header: "関数", "説明"

   "``operator*(const mat4f &)``", "行列の積"
   "``transformPoint(v)``", "点を変換する (w = 1、除算なし)"
   "``transformPoint4(v, wOut)``", "点を変換し、w も返す"
   "``transformDir(v)``", "方向ベクトルを変換する (平行移動は無視)"

投影と環境マップ
--------------------------------------------------------------------------------

.. csv-table::
   :header: "関数", "説明"

   "``bool projectToScreen(viewProj, p, w, h, out)``", "点 ``p`` の画面上の位置 (ピクセル単位)。3D の上に 2D のラベルなどを置くのに使う。カメラの後ろにある場合は false"
   "``bool screenToRay(viewProj, x, y, w, h, origin, dir)``", "その逆で、ニアプレーンから画面上の位置 (x, y) (ピクセル単位) を通るレイ。``dir`` は単位長。タップした場所にあるものを調べるのに使う。``viewProj`` の逆行列がない場合は false"
   "``vec2f envMapUV(d)``", "単位方向ベクトルに対応する環境マップのテクスチャ座標 (正距円筒図法)。投影法はバージョン 1.32 で変わった (:ref:`env-map-migration`)"
   "``vec3f envMapDir(u, v)``", "その逆。マップを作るときに、各テクセルの方向を求める"

``mat4f`` は集成体なので、``{{1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  tx, ty, tz, 1}}`` のように、列優先の順で直接初期化できます。
