Vectors and Matrices
################################################################################

Headers: ``shapoco/gfx2d/math2d.hpp`` (2D), ``shapoco/gfx3d/math3d.hpp`` (3D)

2D Types (``shapoco::gfx2d``)
================================================================================

.. csv-table::
   :header: "Type", "Description"

   "``vec2f { float x, y; }``", "2D vector. ``+``, ``-``, ``*`` (scalar), ``dot()``, ``lerp()``"
   "``vec2i { int x, y; }``", "Integer coordinates. ``+``, ``-``, ``*`` (integer), ``==``, ``!=``"
   "``colorf { float r, g, b, a; }``", "Float color (used for materials and lights in the 3D API). ``+``, ``*`` (color, scalar), ``lerp()``"
   "``Rect { int x, y, width, height; }``", "Half-open rectangle. ``right()``, ``bottom()``, ``isEmpty()``, ``contains(x, y)``, ``normalized()``, ``intersect(r)``, ``offset(dx, dy)``"
   "``clamp01(float)``, ``clampf(v, lo, hi)``, ``clampInt(lo, hi, v)``", "Clamping. ``clampf`` turns NaN into ``lo``"
   "``lerp(a, b, t)``, ``smoothstep(e0, e1, x)``", "Linear interpolation of floats, and S-shaped interpolation that is 0 at e0 and 1 at e1"
   "``RectF { float x, y, width, height; }``", "Float version of ``Rect`` (continuous coordinates). Implicitly convertible from ``Rect``. ``right()``, ``bottom()``, ``isEmpty()``, ``normalized()``, ``offset(dx, dy)``"
   "``affine2f { float a, b, c, d, tx, ty; }``", "2D affine transform. See below"

affine2f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct affine2f {  // x' = a x + c y + tx,  y' = b x + d y + ty
     float a, b, c, d, tx, ty;
     static affine2f identity();
     static affine2f translation(float x, float y);
     static affine2f scaling(float sx, float sy);
     static affine2f scaling(float s);
     static affine2f rotation(float angle);                  // around the origin
     static affine2f rotation(float angle, float cx, float cy);  // around (cx, cy)
     static affine2f shearing(float kx, float ky);           // x' = x + kx y, y' = ky x + y
     // Maps image point (pivotX, pivotY) to (x, y), scaled by (sx, sy) and rotated by angle around that point
     static affine2f placement(float x, float y, float angle, float sx = 1,
                               float sy = 1, float pivotX = 0, float pivotY = 0);

     // Multiply on the right (the one written later takes effect first, same as a canvas context)
     affine2f &translate(float x, float y);
     affine2f &scale(float sx, float sy);
     affine2f &scale(float s);
     affine2f &rotate(float angle);
     affine2f &shear(float kx, float ky);
     affine2f &multiply(const affine2f &m);

     vec2f apply(float x, float y) const;  vec2f apply(const vec2f &) const;
     vec2f applyLinear(const vec2f &) const;  // without translation (for direction vectors)
     float determinant() const;
     bool invert(affine2f &out) const;       // inverse transform; false if singular
   };
   affine2f operator*(const affine2f &m, const affine2f &n);  // m after n
   vec2f operator*(const affine2f &m, const vec2f &p);

Coordinates are continuous, and pixel (x, y) covers ``[x, x + 1) x [y, y + 1)`` (with ``translation(10, 20)``, the top-left corner of the image
lands on the top-left corner of pixel (10, 20)). Angles are in radians, and since the y axis points down, positive angles are clockwise on screen.

.. code-block:: cpp

   // Place an image centered at (x, y), rotated and scaled around its center
   g2::affine2f m = g2::affine2f::translation(x, y);
   m.rotate(angle).scale(2.0f).translate(-w * 0.5f, -h * 0.5f);
   // The same thing
   g2::affine2f m2 = g2::affine2f::placement(x, y, angle, 2, 2, w * 0.5f, h * 0.5f);

Hashing and Noise (``noise.hpp``)
================================================================================

Header: ``shapoco/gfx2d/noise.hpp`` (optional; not included by any other header)

Functions for procedural textures, terrain, and particles (``shapoco::gfx2d``). They return the same values every time on every platform.

.. csv-table::
   :header: "Function", "Description"

   "``hash32(x)``, ``hash32(x, y, seed)``", "Well-mixed 32-bit value"
   "``hash01(x)``, ``hash01(x, y, seed)``", "The same as a float in [0, 1)"
   "``valueNoise(x, y, seed = 0)``", "Value noise (0..1)"
   "``fbm(x, y, octaves, seed = 0)``", "Fractal sum of value noise (-1..1)"
   "``Rng``", "Small random number generator (xorshift32). ``next()``, ``uniform()``, ``range(lo, hi)``, ``below(n)``"

3D Types (``shapoco::gfx3d``)
================================================================================

``vec2f``, ``colorf``, ``clamp01``, ``clampf``, ``lerp``, and ``smoothstep`` are re-exported from ``gfx2d``.

vec3f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct vec3f { float x, y, z; };

``+``, ``-``, unary ``-``, ``*`` (scalar), ``dot()``, ``cross()``, ``length()``, ``normalize()``, ``lerp()``,
``reflect(in, n)`` (the direction of travel ``in`` reflected by a mirror with unit normal ``n``)

mat4f
--------------------------------------------------------------------------------

.. code-block:: cpp

   struct mat4f {
     float m[16];   // column-major: m[col * 4 + row] (OpenGL compatible)
   };

.. csv-table:: Factory functions (static)
   :header: "Function", "Description"

   "``identity()``", "Identity matrix"
   "``translation(x, y, z)``", "Translation"
   "``rotation(angle, axis)``", "Rotation around an axis (radians; the axis need not be normalized)"
   "``scaling(x, y, z)``", "Scaling"
   "``perspective(fovY, aspect, zNear, zFar)``", "Perspective projection"
   "``orthographic(l, r, b, t, zNear, zFar)``", "Orthographic projection"
   "``lookAt(eye, target, up)``", "View matrix"
   "``fromQuaternion(x, y, z, w)``", "Rotation matrix from a unit quaternion"

.. csv-table:: Operations
   :header: "Function", "Description"

   "``operator*(const mat4f &)``", "Matrix product"
   "``transformPoint(v)``", "Transforms a point (w = 1, no division)"
   "``transformPoint4(v, wOut)``", "Transforms a point and also returns w"
   "``transformDir(v)``", "Transforms a direction vector (ignores translation)"

Projection and Environment Maps
--------------------------------------------------------------------------------

.. csv-table::
   :header: "Function", "Description"

   "``bool projectToScreen(viewProj, p, w, h, out)``", "Screen position (in pixels) of point ``p``. Used to place 2D labels etc. over 3D. false if behind the camera"
   "``bool screenToRay(viewProj, x, y, w, h, origin, dir)``", "The inverse: the ray from the near plane through screen position (x, y) in pixels, ``dir`` unit length. For finding what a tap points at. false if ``viewProj`` cannot be inverted"
   "``vec2f envMapUV(d)``", "Environment map texture coordinates (equirectangular) corresponding to a unit direction vector. The projection changed in version 1.32 (:ref:`env-map-migration`)"
   "``vec3f envMapDir(u, v)``", "The inverse. Gives the direction of each texel when building a map"

``mat4f`` is an aggregate, so it can be initialized directly in column-major order, like ``{{1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  tx, ty, tz, 1}}``.
