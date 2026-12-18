#include "shaders.hpp"

#include <algorithm>
#include <cstring>

#include "shapoco/gfx2d/noise.hpp"

namespace shader3d {

// ---------------------------------------------------------------------------
// Noise

bool Field::init(Pool &pool) {
  v_ = pool.take<int8_t>(N * N * N);
  if (!v_) return false;
  g2::Rng rng(20261214);
  for (int i = 0; i < N * N * N; i++) v_[i] = (int8_t)(rng.below(255) - 127);
  return true;
}

// Random values at the integer points, blended by 3 f^2 - 2 f^3 along each
// axis, so that the slope has no steps either. In integers, which is the
// faster way on a small core.
float Field::at(const vec3f &p, vec3f &slope) const {
  // Coordinates in 20.12; the bias keeps them positive (floor() would be a call)
  constexpr float BIAS = 1024;
  const int xi = (int)((p.x + BIAS) * 4096), yi = (int)((p.y + BIAS) * 4096), zi = (int)((p.z + BIAS) * 4096);
  const int fx = xi & 4095, fy = yi & 4095, fz = zi & 4095;
  auto ease = [](int f) { return ((f * f >> 12) * (3 * 4096 - 2 * f)) >> 12; };
  const int sx = ease(fx), sy = ease(fy), sz = ease(fz);
  constexpr int M = N - 1;
  const int x0 = (xi >> 12) & M, x1 = (x0 + 1) & M;
  const int y0 = ((yi >> 12) & M) * N, y1 = (y0 + N) & (M * N);
  const int z0 = ((zi >> 12) & M) * N * N, z1 = (z0 + N * N) & (M * N * N);
  const int8_t *near = v_ + z0, *far = v_ + z1;
  // Along x, then y, then z; values in 8.8
  const int a = near[y0 + x0], b = near[y0 + x1] - a, c = near[y1 + x0], d = near[y1 + x1] - c;
  const int e = far[y0 + x0], f = far[y0 + x1] - e, g = far[y1 + x0], h = far[y1 + x1] - g;
  const int ab = a * 256 + (b * sx >> 4), cd = c * 256 + (d * sx >> 4);
  const int ef = e * 256 + (f * sx >> 4), gh = g * 256 + (h * sx >> 4);
  const int dy0 = cd - ab, dy1 = gh - ef;
  const int front = ab + (dy0 * sy >> 12), back = ef + (dy1 * sy >> 12);
  const int dx0 = b * 256 + ((d - b) * sy >> 4), dx1 = f * 256 + ((h - f) * sy >> 4);
  const int dx = dx0 + ((dx1 - dx0) * sz >> 12), dy = dy0 + ((dy1 - dy0) * sz >> 12), dz = back - front;
  constexpr float UNIT = 1.0f / (127 * 256), SLOPE = 6 * UNIT / 4096;
  slope.x = (float)dx * (float)(fx * (4096 - fx) >> 12) * SLOPE;
  slope.y = (float)dy * (float)(fy * (4096 - fy) >> 12) * SLOPE;
  slope.z = (float)dz * (float)(fz * (4096 - fz) >> 12) * SLOPE;
  return (float)(front + (dz * sz >> 12)) * UNIT;
}

// The same random values, but each cube of the grid is cut into the six
// tetrahedra around its diagonal and the noise is linear within each: walk
// from corner to corner along the axes, the one with the largest fraction
// first.
float Field::facetsAt(const vec3f &p, vec3f &slope) const {
  constexpr float BIAS = 1024;
  const float x = p.x + BIAS, y = p.y + BIAS, z = p.z + BIAS;
  const int xi = (int)x, yi = (int)y, zi = (int)z;
  const float fx = x - xi, fy = y - yi, fz = z - zi;
  constexpr int M = N - 1;
  const int x0 = xi & M, x1 = (xi + 1) & M;
  const int y0 = (yi & M) * N, y1 = ((yi + 1) & M) * N;
  const int z0 = (zi & M) * N * N, z1 = ((zi + 1) & M) * N * N;
  const int a = v_[x0 + y0 + z0], d = v_[x1 + y1 + z1];
  int dx, dy, dz;
  if (fx >= fy) {
    if (fy >= fz) {
      const int b = v_[x1 + y0 + z0], c = v_[x1 + y1 + z0];
      dx = b - a, dy = c - b, dz = d - c;
    } else if (fx >= fz) {
      const int b = v_[x1 + y0 + z0], c = v_[x1 + y0 + z1];
      dx = b - a, dz = c - b, dy = d - c;
    } else {
      const int b = v_[x0 + y0 + z1], c = v_[x1 + y0 + z1];
      dz = b - a, dx = c - b, dy = d - c;
    }
  } else {
    if (fx >= fz) {
      const int b = v_[x0 + y1 + z0], c = v_[x1 + y1 + z0];
      dy = b - a, dx = c - b, dz = d - c;
    } else if (fy >= fz) {
      const int b = v_[x0 + y1 + z0], c = v_[x0 + y1 + z1];
      dy = b - a, dz = c - b, dx = d - c;
    } else {
      const int b = v_[x0 + y0 + z1], c = v_[x0 + y1 + z1];
      dz = b - a, dy = c - b, dx = d - c;
    }
  }
  constexpr float UNIT = 1.0f / 127;
  slope = {dx * UNIT, dy * UNIT, dz * UNIT};
  return a * UNIT + slope.x * fx + slope.y * fy + slope.z * fz;
}

namespace {

// ---------------------------------------------------------------------------
// From the span to its pixels

// What is under a pixel, in the space of the model
struct Pixel {
  int x, y;   // in the 3D picture
  vec3f p;    // the point
  vec3f n;    // its normal, unit length or nearly so
  vec3f eye;  // the way the line of sight runs, the same
};

// A color, 0..1 per channel and beyond
using Rgb = vec3f;
constexpr Rgb WHITE = {1, 1, 1};
inline Rgb operator*(const Rgb &a, const Rgb &b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

// To 16 bits, with an ordered dither against bands
inline uint16_t toRgb565(const Rgb &c, int x, int y) {
  static constexpr uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  const int d = BAYER[(y & 3) * 4 + (x & 3)];
  auto quantize = [d](float v, int max) {
    // (16ths of a step)
    const int q = ((int)(v * (max * 16)) + d) >> 4;
    return q < 0 ? 0 : (q > max ? max : q);
  };
  return (uint16_t)(quantize(c.x, 31) << 11 | quantize(c.y, 63) << 5 | quantize(c.z, 31));
}

// Call `shade(pixel, slow, color)` for the pixels of the span and write the
// colors of those for which it returns true. The point, the normal and the
// line of sight are exact every RUN pixels and linear in between, and so are
// the N values of `slow`, which `prepare(pixel, slow)` computes there: the
// place for noise that is large on the screen, the expensive part of most
// shaders.
template <int N, class P, class F>
inline void eachPixel(const g3::SpanArgs &a, const Uniforms &u, P prepare, F shade) {
  constexpr int RUN = N > 0 ? 4 : 8, SLOTS = N > 0 ? N : 1;
  static constexpr float INVERSE[9] = {0, 1, 1.0f / 2, 1.0f / 3, 1.0f / 4, 1.0f / 5, 1.0f / 6, 1.0f / 7, 1.0f / 8};
  const float invFocal = u.invFocal;
  const vec3f camera = u.axisZ * u.eye;  // (at the origin of the view, the model at -eye)
  const float vy = (u.centerY - (a.screenY + 0.5f)) * invFocal;
  auto knot = [&](int i, Pixel &o, float *slow) {
    const float vx = (a.screenX + i + 0.5f - u.centerX) * invFocal;
    const float depth = inverse(u.invDepth0 - (float)g3::SpanArgs::step(a.z, a.dz, i) * u.invDepthZ);
    const vec3f sight = u.toModel({vx, vy, -1});
    o.p = sight * depth + camera;
    o.eye = unit(sight);
    constexpr float UNIT = 1.0f / (127 * 65536.0f), ZERO = 128.0f / 127;
    o.n = unit(vec3f{(float)g3::SpanArgs::step(a.r, a.dr, i) * UNIT - ZERO,
                     (float)g3::SpanArgs::step(a.g, a.dg, i) * UNIT - ZERO,
                     (float)g3::SpanArgs::step(a.b, a.db, i) * UNIT - ZERO});
    if (N > 0) prepare((const Pixel &)o, slow);
  };
  uint16_t *out = (uint16_t *)a.row + a.x;
  const bool swapped = a.format == g3::PixelFormat::RGB565_SWAPPED;
  Pixel q, end;
  float slow[SLOTS] = {}, slowEnd[SLOTS] = {}, slowStep[SLOTS] = {};
  knot(0, q, slow);
  q.x = a.screenX, q.y = a.screenY;
  for (int i = 0; i < a.n; i += RUN) {
    const int n = std::min(RUN, a.n - i);
    knot(i + n, end, slowEnd);
    const float k = INVERSE[n];
    const vec3f dp = (end.p - q.p) * k, dn = (end.n - q.n) * k, de = (end.eye - q.eye) * k;
    for (int m = 0; m < N; m++) slowStep[m] = (slowEnd[m] - slow[m]) * k;
    for (int j = 0; j < n; j++) {
      Rgb c;
      if (shade((const Pixel &)q, (const float *)slow, c)) {
        const uint16_t v = toRgb565(c, q.x, q.y);
        *out = swapped ? g2::bswap16(v) : v;
      }
      out++, q.x++;
      q.p = q.p + dp, q.n = q.n + dn, q.eye = q.eye + de;
      for (int m = 0; m < N; m++) slow[m] += slowStep[m];
    }
    q.p = end.p, q.n = end.n, q.eye = end.eye;
    for (int m = 0; m < N; m++) slow[m] = slowEnd[m];
  }
}
// The same without slow values: `shade(pixel, color)`
template <class F>
inline void eachPixel(const g3::SpanArgs &a, const Uniforms &u, F shade) {
  eachPixel<0>(
      a, u, [](const Pixel &, float *) {}, [&shade](const Pixel &q, const float *, Rgb &c) { return shade(q, c); });
}

// Vectors among the slow values
inline void put3(float *slow, const vec3f &v) { slow[0] = v.x, slow[1] = v.y, slow[2] = v.z; }
inline vec3f get3(const float *slow) { return {slow[0], slow[1], slow[2]}; }

const Uniforms &uniformsOf(const g3::SpanArgs &a) { return *(const Uniforms *)a.user; }

// ---------------------------------------------------------------------------
// Light

// The parallel light on a surface, 0..1
inline float diffuse(const Uniforms &u, const vec3f &n) { return larger(0.0f, dot(n, u.light)); }
// With what comes from all around, a little more from above
inline float lit(const Uniforms &u, const vec3f &n) {
  const float up = u.axis[0].y * n.x + u.axis[1].y * n.y + u.axis[2].y * n.z;
  return 0.27f + 0.07f * up + 0.78f * diffuse(u, n);
}
// x^(2^LOG2)
template <int LOG2>
inline float power(float x) {
  for (int i = 0; i < LOG2; i++) x *= x;
  return x;
}
// The highlight: how near the mirrored line of sight comes to the light
template <int LOG2>
inline float highlight(const Uniforms &u, const vec3f &mirrored) {
  return power<LOG2>(larger(0.0f, dot(mirrored, u.light)));
}
// The share of light a smooth surface mirrors (Schlick); c = cosine of the
// angle of incidence
inline float fresnel(float c, float atFront) {
  const float x = 1.0f - clamp01(c);
  return atFront + (1.0f - atFront) * x * x * x * x * x;
}
// The normal n tilted against the slope of a relief
inline vec3f bumped(const vec3f &n, const vec3f &slope, float depth) {
  return unit(n - (slope - n * dot(n, slope)) * depth);
}

// The line of sight q.eye in a material that light enters from the air
// (Snell's law); eta = 1 / its refractive index, front = the cosine of the
// angle of incidence
inline vec3f bentSight(const Pixel &q, const vec3f &n, float front, float eta) {
  return q.eye * eta + n * (eta * front - squareRoot(1 - eta * eta * (1 - front * front)));
}
// What is seen through the model, 0 (dark) .. 1 (light). The backdrop is a
// formula, so it is looked up where the bent line of sight meets it.
inline float behind(const Uniforms &u, const Pixel &q, const vec3f &bent, float blur) {
  const vec3f shift = u.toView(bent * inverse(larger(0.2f, dot(bent, q.eye))) - q.eye);
  const float k = u.focal * 0.42f;
  return u.backdrop.softAt(q.x + u.originX + 0.5f + shift.x * k, q.y + u.originY + 0.5f - shift.y * k, blur);
}

// A surface broken into facets, from coarse to fine. The grid is turned
// against the axes, differently for each size, or the cube would show it.
struct Broken {
  vec3f slope;
  float height;                // about -1..1
  float coarse, medium, fine;  // what it is made of
};
inline Broken brokenAt(const Field &f, const vec3f &p) {
  constexpr vec3f A = {0.36f, 0.48f, -0.80f}, B = {-0.80f, 0.60f, 0.0f}, C = {0.48f, 0.64f, 0.60f};
  vec3f s1, s2, s3;
  const vec3f t = {dot(A, p), dot(B, p), dot(C, p)};
  Broken o;
  o.coarse = f.facetsAt(t * 2.3f, s1);
  o.medium = f.facetsAt(vec3f{t.y + t.x * 0.5f, t.z + 0.3f, t.x - t.y * 0.5f} * 4.3f, s2);
  o.fine = f.facetsAt(vec3f{t.z - t.y * 0.4f, t.x + 0.7f, t.y + t.z * 0.4f} * 9.7f, s3);
  // Back through both turns
  const vec3f s = s1 * 0.40f + vec3f{s2.z + s2.x * 0.5f, s2.x - s2.z * 0.5f, s2.y} * 0.28f +
                  vec3f{s3.y, s3.z - s3.x * 0.4f, s3.x + s3.z * 0.4f} * 0.14f;
  o.slope = A * s.x + B * s.y + C * s.z;
  o.height = o.coarse * 0.55f + o.medium * 0.30f + o.fine * 0.15f;
  return o;
}

// ---------------------------------------------------------------------------
// The vertex shader: the normal goes where the color would, 128 + 127 n

void passNormal(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  using g3::absolute;
  using g3::scalar;
  using g3::vec3s;
  using namespace g3::literals;
  const Uniforms &u = *(const Uniforms *)ctx.user;
  constexpr scalar SCALE = scalar(127.0f / 255), ZERO = scalar(128.0f / 255);
  out.color = {in.normal.x * SCALE + ZERO, in.normal.y * SCALE + ZERO, in.normal.z * SCALE + ZERO};
  // Blown up by `grow` along the normal; at the corner of a cube, where the
  // faces have normals of their own, along all three axes
  out.position = in.position;
  if (u.grow != 0_s) {
    constexpr scalar HALF = scalar(CUBE_HALF);
    const vec3s a = {absolute(in.position.x), absolute(in.position.y), absolute(in.position.z)};
    const bool corner = absolute(a.x - HALF) + absolute(a.y - HALF) + absolute(a.z - HALF) < scalar(1e-3f);
    out.position = corner ? in.position * (1_s + u.grow / HALF) : in.position + in.normal * u.grow;
  }
}

// ---------------------------------------------------------------------------
// Water: no waves in the mesh, only in the normal. They are sines that run
// through space in all directions, as on the lakes of grassland3d. They bend
// what is seen through the water and mirror a sky that is brightest at the
// horizon.

struct Wave {
  vec3f k;      // turns per unit of length
  float speed;  // turns per second
  float slope;
};
// Directions spread evenly, so that they make no stripes on a flat side; longest first
constexpr Wave WAVES[] = {
    {{0.63f, -0.16f, 0.47f}, 0.31f, 0.130f},
    {{0.91f, 0.10f, -0.25f}, 0.37f, 0.120f},
    {{0.83f, -0.79f, -0.07f}, 0.42f, 0.110f},
    {{-0.50f, -1.34f, 0.46f}, 0.55f, 0.090f},
    {{0.11f, -1.73f, -1.09f}, 0.63f, 0.080f},
    {{-0.02f, -1.22f, 2.46f}, 0.74f, 0.065f},
    {{1.65f, 1.77f, 3.06f}, 0.86f, 0.055f},
    {{-2.54f, 1.58f, 4.73f}, 1.00f, 0.042f},
};

Rgb skyTowards(const vec3f &view) {
  if (view.y < 0) return lerp(Rgb{0.74f, 0.86f, 0.93f}, Rgb{0.04f, 0.20f, 0.28f}, squareRoot(clamp01(view.y * -1.3f)));
  return lerp(Rgb{0.74f, 0.86f, 0.93f}, Rgb{0.16f, 0.40f, 0.78f}, squareRoot(view.y));
}

// The first ones are slow enough on the screen to be computed every few pixels
constexpr int SLOW_WAVES = 6, WAVE_COUNT = sizeof(WAVES) / sizeof(WAVES[0]);

struct Surface {
  vec3f slope = {0, 0, 0};
  float height = 0, bend = 0;
  void add(const Wave &w, const Uniforms &u, const vec3f &p) {
    const int phase = (int)((dot(w.k, p) + w.speed * u.time + bend + 64.0f) * 256);
    slope = slope + w.k * (u.cosine[phase & 255] * w.slope * 0.62f);
    const float s = u.cosine[(phase + 64) & 255];
    height += s * w.slope;
    bend += s * 0.06f;
  }
};

void water(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  eachPixel<7>(
      a, u,
      [&u](const Pixel &q, float *slow) {
        Surface w;
        // Crests are no straight lines: noise bends them, and the long waves
        // push the short ones around
        w.bend = 0.45f * u.field->at(q.p * 1.4f + vec3f{0, u.time * -0.12f, u.time * 0.09f});
        for (int i = 0; i < SLOW_WAVES; i++) w.add(WAVES[i], u, q.p);
        put3(slow, w.slope), slow[3] = w.height, slow[4] = w.bend;
        // Below the surface the net of light the waves focus, drifting
        const vec3f at = q.p * 2.4f + q.eye * 0.5f + vec3f{w.bend * 1.2f, u.time * 0.22f, w.bend};
        slow[5] = u.field->at(at), slow[6] = u.field->at(at * 1.9f);
      },
      [&u](const Pixel &q, const float *slow, Rgb &c) {
        Surface w = {get3(slow), slow[3], slow[4]};
        for (int i = SLOW_WAVES; i < WAVE_COUNT; i++) w.add(WAVES[i], u, q.p);
        const vec3f n = bumped(q.n, w.slope, 1.0f);
        const float front = larger(0.02f, -dot(q.eye, n));
        const vec3f mirrored = g3::reflect(q.eye, n);
        // Through the water the backdrop, sharp; the crests are greener. (The
        // full waves would leave nothing of its squares.)
        const vec3f calm = bumped(q.n, w.slope, 0.30f);
        const float light = behind(u, q, bentSight(q, calm, larger(0.02f, -dot(q.eye, calm)), 1 / 1.33f), 0.12f);
        const Rgb tint = lerp(Rgb{0.40f, 0.80f, 0.98f}, Rgb{0.58f, 1.00f, 0.96f}, clamp01(0.45f + w.height * 1.2f));
        const float l = 0.66f + 0.42f * diffuse(u, n);
        const float net = power<3>(1 - std::fabs(slow[5])) * power<2>(1 - 0.7f * std::fabs(slow[6]));
        c = tint * ((0.40f + 0.42f * light) * l + 0.30f * net * l);
        c = lerp(c, skyTowards(u.toView(mirrored)), fresnel(front, 0.06f));
        c = c + WHITE * (highlight<7>(u, mirrored) * 1.6f + highlight<3>(u, mirrored) * 0.14f);
        return true;
      });
}

// ---------------------------------------------------------------------------
// Ice: broken into facets like the rock below. The backdrop shows through
// each of them at another place and out of focus, as through ground glass.
// Frost lies in patches, where little is seen through and little is mirrored.

void ice(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  eachPixel<2>(
      a, u,
      [&u](const Pixel &q, float *slow) {
        const Field &f = *u.field;
        slow[0] = f.at(q.p * 1.9f + vec3f{4, 1, 6}) * 0.9f - f.at(q.p * 4.3f + vec3f{5, 2, 7}) * 0.6f - 0.16f;  // frost
        slow[1] = f.at(q.p * 2.9f);  // how clear it is inside
      },
      [&u](const Pixel &q, const float *slow, Rgb &c) {
        const Broken b = brokenAt(*u.field, q.p);
        vec3f grain;
        const float g = u.field->facetsAt(q.p * 27.0f, grain);
        const float frost = clamp01((slow[0] + b.medium * 0.25f + g * 0.22f) * 3.2f);
        const vec3f n = bumped(q.n, b.slope + grain * (0.22f * frost), 0.62f);
        const float front = larger(0.02f, -dot(q.eye, n));
        // (the facets shift what is behind, but leave it recognizable)
        const vec3f calm = bumped(q.n, b.slope, 0.13f);
        const float light = behind(u, q, bentSight(q, calm, larger(0.02f, -dot(q.eye, calm)), 1 / 1.31f), 0.9f);
        const Rgb in = Rgb{0.66f, 0.87f, 1.0f} * (0.62f + 0.44f * (light - 0.5f) + 0.08f * slow[1] + 0.08f * b.height);
        const vec3f mirrored = g3::reflect(q.eye, n);
        const Rgb around = lerp(Rgb{0.50f, 0.66f, 0.80f}, Rgb{0.95f, 0.99f, 1.0f},
                                clamp01(0.5f + 0.5f * u.toView(mirrored).y));
        c = in * (0.62f + 0.55f * diffuse(u, n));
        c = lerp(c, around, fresnel(front, 0.07f));
        c = c + WHITE * (highlight<5>(u, mirrored) * 0.8f + highlight<3>(u, mirrored) * 0.12f);
        c = lerp(c, Rgb{0.93f, 0.97f, 1.0f} * ((0.92f + 0.10f * g) * (0.22f + 0.88f * lit(u, n))), frost * 0.85f);
        return true;
      });
}

// ---------------------------------------------------------------------------
// Rock: broken into facets of three sizes, with grain on them and lichen in
// patches

void rock(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  eachPixel<2>(
      a, u,
      [&u](const Pixel &q, float *slow) {
        const Field &f = *u.field;
        const float n1 = f.at(q.p * 2.1f), n2 = f.at(q.p * 4.7f + vec3f{5, 2, 7});
        slow[0] = 0.45f + n1 * 0.16f + n2 * 0.12f;  // tone
        slow[1] = n1 * 0.6f - n2 * 0.7f - 0.34f;    // lichen
      },
      [&u](const Pixel &q, const float *slow, Rgb &c) {
        const Broken b = brokenAt(*u.field, q.p);
        vec3f grain;
        const float g = u.field->facetsAt(q.p * 25.0f, grain);
        const vec3f n = bumped(q.n, b.slope + grain * 0.07f, 1.0f);
        // Darker where it is low
        const float tone = clamp01(slow[0] + b.height * 0.30f + g * 0.12f);
        Rgb stone = lerp(Rgb{0.33f, 0.31f, 0.30f}, Rgb{0.84f, 0.80f, 0.73f}, tone);
        const float lichen = clamp01((slow[1] + b.medium * 0.25f + g * 0.22f) * 5);
        stone = lerp(stone, Rgb{0.55f, 0.58f, 0.27f} * (0.75f + 0.5f * tone), lichen * 0.8f);
        c = stone * lit(u, n);
        return true;
      });
}

// ---------------------------------------------------------------------------
// Metal: polished steel that mirrors a studio: a bright ceiling with two
// lamps, a dark floor, a sharp horizon. The light is one more lamp. The tool
// has left fine marks, side by side across the surface and nearly even; their
// flanks are tilted, so that all they mirror is drawn out across them.

Rgb studioTowards(const vec3f &view) {
  if (view.y < 0) {
    // Dark at the far end, with the glow of the lamps on it nearby
    const float near = clamp01(view.y * -1.5f), x = std::fabs(view.x + 0.1f);
    const float glow = larger(0.0f, 1 - x * 1.6f);
    return lerp(Rgb{0.17f, 0.18f, 0.21f}, Rgb{0.66f, 0.66f, 0.67f}, near * (0.55f + 0.75f * glow * glow));
  }
  const Rgb wall = lerp(Rgb{0.86f, 0.89f, 0.93f}, Rgb{0.23f, 0.29f, 0.40f}, squareRoot(clamp01(view.y * 1.1f)));
  // The lamps are long boxes on both sides
  const float x = std::fabs(view.x), edge = 0.10f - std::fabs(x - 0.52f);
  const float lamp = clamp01(edge * 22) * clamp01((view.y - 0.22f) * 14) * clamp01((0.88f - view.y) * 14);
  return lerp(wall, {1.15f, 1.15f, 1.12f}, lamp * 0.85f);
}

template <class Model>
void metal(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // Marks per unit of length: as fine as the screen can show
  const float marks = clampf(0.5f * u.focal * inverse(u.eye), 16, 30);
  auto dented = [&u](const Pixel &q, float *slow) {
    vec3f dents;
    const float deep = u.field->at(q.p * 1.6f, dents);
    put3(slow, dents * 0.022f);
    slow[3] = 0.17f + 0.06f * deep;
  };
  eachPixel<4>(a, u, dented, [&u, marks](const Pixel &q, const float *slow, Rgb &c) {
    vec3f across;
    const float at = Model::cutAt(q.p, across) * marks;
    // No two are quite alike in width and depth
    const float uneven = u.field->lineAt(at);
    const float mark = u.cosine[(int)((at + uneven * 1.00f) * 256 + 256) & 255] * (0.2f + 0.10f * uneven);
    const vec3f n = bumped(q.n, get3(slow) + across * (mark * slow[3]), 1.0f);
    const vec3f mirrored = g3::reflect(q.eye, n);
    const float shade = (0.60f + 0.55f * diffuse(u, n)) * (1 + 0.22f * mark);
    // (the studio is not infinitely large: what a flat side mirrors changes
    // along it)
    c = studioTowards(unit(u.toView(mirrored + q.p * 0.45f))) * Rgb{0.90f, 0.93f, 0.97f} * shade;
    c = c + Rgb{1.0f, 0.98f, 0.93f} * (highlight<5>(u, mirrored) * 1.3f + highlight<3>(u, mirrored) * 0.28f);
    return true;
  });
}

// ---------------------------------------------------------------------------
// Grass: the mesh is blown up to the tips of the blades, and the line of
// sight is followed from there down to the surface through a height map of
// blades, as on the hills of grassland3d, but along the formula of the model.
// Where it leaves the layer again without meeting a blade nothing is drawn:
// the outline of the model is the grass itself. (That takes a material with
// BlendMode::ALPHA: what lies behind must have been drawn.)

constexpr float BLADES_PER_UNIT = 48;  // texels of the height map

template <class Model>
void grass(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // Layers of the grass: about as many as it is high in pixels
  const int layers = (int)clampf(GRASS_HEIGHT * 1.15f * u.focal / u.eye, 8, 14);
  const float layer = GRASS_HEIGHT * inverse((float)layers);
  auto weather = [&u](const Pixel &q, float *slow) {
    // Gusts run over the model
    const float gust = u.field->at(q.p * 1.3f + vec3f{u.time * 0.9f, 0, u.time * 0.5f});
    slow[0] = 4.5f + 5.0f * gust;                  // how far the blades lean
    slow[1] = 0.5f + 0.55f * u.field->at(q.p * 1.7f);  // patches of color
  };
  eachPixel<2>(a, u, weather, [&u, layers, layer](const Pixel &q, const float *slow, Rgb &c) {
    constexpr int MASK = Shaders::BLADES_N - 1;
    const vec3f way = unit(q.eye);
    // Steps of one layer of the grass, but not too long at a grazing sight
    const float step = layer * inverse(larger(0.45f, -dot(way, q.n)));
    const float lean = slow[0];
    vec3f p = q.p;
    float h = 1;
    int tint = 0;
    bool hit = false;
    for (int i = 0; i < 4 * layers; i++) {
      h = Model::heightAt(p) * (1 / GRASS_HEIGHT);
      if (h > 1.05f) break;
      if (h <= 0) {
        h = 0, hit = true;
        break;
      }
      const vec2f g = Model::gridAt(p);
      const float bent = lean * h * h;
      const int x = (int)(g.x * BLADES_PER_UNIT + bent + 1024), y = (int)(g.y * BLADES_PER_UNIT + bent * 0.4f + 1024);
      const uint8_t blade = u.blades[(y & MASK) * Shaders::BLADES_N + (x & MASK)];
      if ((blade >> 3) > h * 31) {
        tint = blade & 7, hit = true;
        break;
      }
      p = p + way * step;
    }
    if (!hit) return false;
    const vec3f n = Model::normalAt(p);
    const float patch = clamp01(slow[1] + (tint - 3.5f) * 0.07f);
    const Rgb tip = lerp(Rgb{0.24f, 0.62f, 0.14f}, Rgb{0.70f, 0.80f, 0.22f}, patch);
    // Dark between the blades; light also comes through them
    const float light = 0.26f + 0.82f * clamp01(dot(n, u.light) * 0.8f + 0.2f);
    c = tip * ((0.16f + 0.84f * h) * light);
    return true;
  });
}

// The height map: each blade a cone, its tint in the lower three bits
void makeBlades(uint8_t *map) {
  constexpr int N = Shaders::BLADES_N, R = 3;
  std::memset(map, 4 << 3, N * N);
  g2::Rng rng(7);
  for (int i = 0; i < 1500; i++) {
    const int cx = rng.below(N), cy = rng.below(N), tint = rng.below(8);
    const float tall = rng.range(15, 31), slope = rng.range(6, 10);
    for (int y = -R; y <= R; y++) {
      for (int x = -R; x <= R; x++) {
        const int h = (int)(tall - slope * squareRoot((float)(x * x + y * y)));
        uint8_t &o = map[((cy + y) & (N - 1)) * N + ((cx + x) & (N - 1))];
        if (h > (o >> 3)) o = (uint8_t)(h << 3 | tint);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Scales of a reptile: shaped like leaves, in rows shifted by half a scale,
// the tip of each on the roots of the two below. Each rises towards its tip,
// is vaulted across and has a keel, the ridge along its middle. The pattern
// of the skin is noise at the middle of the scale: one color for all of it.

// Half the width of a scale at s = 0 (root) .. 1 (tip), in widths
inline float scaleHalf(float s) {
  const float t = larger(0.0f, s * 2 - 1);
  return 0.53f * (1 - t * t * (0.55f + 0.45f * t));
}

template <class Model>
void scales(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  eachPixel(a, u, [&u](const Pixel &q, Rgb &c) {
    const ScaleGrid g = Model::scalesAt(q.p);
    const int row = (int)(g.along + 256) - 256;
    // Above the pixel is either the lower half of a scale of the row before
    // or the upper half of one of this row
    int r = row - 1;
    float at = g.around + (r & 1) * 0.5f;
    float x = at - (int)at - 0.5f, s = (g.along - r) * 0.5f;
    const float rim = std::fabs(x) - scaleHalf(s);  // how far beyond the edge, in widths
    float shadow = 0;
    if (rim > 0) {
      r = row, s -= 0.5f;
      at = g.around + (r & 1) * 0.5f;
      x = at - (int)at - 0.5f;
      shadow = clamp01(1 - rim * 5.5f);
    }
    const uint32_t dice = g2::hash32((int)at % g.inRow, (r + g.rowCount) % g.rowCount, 17u + (uint32_t)g.id);
    const float jitter = (dice & 255) * (1.0f / 255);

    // The middle of what is seen of the scale
    const vec3f middle = q.p - g.side * (x * g.width) + g.down * ((0.62f - s) * 2 * g.rowSize);
    vec3f ignored;
    const float spots = u.field->at(middle * 2.1f, ignored) + (jitter - 0.5f) * 0.22f;
    // Dark saddles with a pale border on green
    const Rgb green = lerp(Rgb{0.22f, 0.42f, 0.12f}, Rgb{0.42f, 0.60f, 0.18f}, jitter);
    Rgb color = lerp(green, Rgb{0.80f, 0.74f, 0.36f}, smoothstep(0.02f, 0.14f, spots));
    color = lerp(color, Rgb{0.17f, 0.13f, 0.08f}, smoothstep(0.17f, 0.27f, spots));
    color = color * (0.72f + 0.36f * s);

    // Too small to be seen one by one, as at the poles of the sphere?
    const float clear = clamp01(g.width * u.focal * inverse(u.eye) * 0.30f - 0.5f);
    const float keel = clampf(x * 14, -1, 1) * clamp01(2.2f - std::fabs(x) * 16) * clamp01((1 - s) * 4);
    const float tip = larger(0.0f, s - 0.80f);
    const vec3f n = unit(q.n + (g.side * (x * 1.15f + keel * 0.22f) + g.down * (tip * 2.2f - 0.20f)) * clear);
    const vec3f mirrored = g3::reflect(q.eye, n);
    c = color * (lit(u, n) * 1.12f * (1 - 0.62f * shadow * clear));
    // Horn: a dull gloss, and the sky at a grazing sight
    const float gloss = highlight<5>(u, mirrored) * 0.42f + highlight<2>(u, mirrored) * 0.08f;
    c = c + Rgb{0.95f, 1.0f, 0.95f} * (gloss * (1 - 0.7f * shadow));
    c = c + Rgb{0.40f, 0.55f, 0.62f} * (fresnel(-dot(q.eye, n), 0.0f) * 0.30f);
    return true;
  });
}

// ---------------------------------------------------------------------------
// Lava: a crust that the light falls on, open where a slowly changing noise
// passes through zero. What is seen there glows, whatever the light.

void lava(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // How far the noises have moved; they repeat every Field::N
  auto moved = [&u](float speed) {
    const float d = u.time * speed;
    return d - (int)(d * (1.0f / Field::N)) * Field::N;
  };
  const float warpY = moved(0.30f), riverY = moved(-0.15f), veinX = moved(0.18f), pulseY = moved(1.5f);
  eachPixel<6>(
      a, u,
      [&](const Pixel &q, float *slow) {
        const Field &f = *u.field;
        vec3f s2, s3;
        const float warp = f.at(q.p * 2.6f + vec3f{0, warpY, 0});
        slow[3] = f.at(q.p * 1.8f + vec3f{warp * 0.30f, riverY, warp * 0.22f}, s2);
        slow[4] = f.at(q.p * 4.1f + vec3f{veinX, warp * 0.4f, 3}, s3);
        slow[5] = 0.80f + 0.35f * f.at(vec3f{q.p.x, q.p.y + pulseY, q.p.z + 6});  // it pulses
        put3(slow, s2 * 0.30f + s3 * 0.16f);
      },
      [&u](const Pixel &q, const float *slow, Rgb &c) {
        vec3f s4;
        const float grain = u.field->at(q.p * 26.0f, s4);
        const float river = clamp01(1 - std::fabs(slow[3]) * 4.6f), vein = clamp01(1 - std::fabs(slow[4]) * 4.25f);
        // (squared: hot in the middle only)
        const float heat = clamp01((river * river + vein * vein * 0.42f) * slow[5] - 0.05f + grain * 0.05f);
        const vec3f n = bumped(q.n, get3(slow) + s4 * 0.22f, 1.0f);
        const Rgb crust = Rgb{0.23f, 0.20f, 0.20f} * ((0.85f + 0.4f * grain) * (1 - heat) * lit(u, n) * 1.15f);
        // Black body, roughly: red comes first, then green, then blue
        const Rgb glow = {clamp01(heat * 3.0f), clamp01(heat * 1.75f - 0.38f), clamp01(heat * 2.4f - 1.55f)};
        c = crust + glow;
        return true;
      });
}

// ---------------------------------------------------------------------------
// Toon: three steps of light and a spot. The outline is the model once more,
// blown up, inside out and black (see put()).

void toon(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  eachPixel(a, u, [&u](const Pixel &q, Rgb &c) {
    const float l = dot(q.n, u.light);
    const bool spot = dot(g3::reflect(q.eye, q.n), u.light) > 0.955f;
    c = spot ? Rgb{1.0f, 0.97f, 0.90f} : (l > 0.55f ? Rgb{1.0f, 0.62f, 0.16f} : (l > 0.08f ? Rgb{0.88f, 0.42f, 0.12f} : Rgb{0.56f, 0.22f, 0.16f}));
    return true;
  });
}

// The outline needs no span shader: one color, and the standard rasterizer
void ink(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t index, g3::VertexOut &out) {
  using namespace g3::literals;
  passNormal(ctx, in, index, out);
  out.color = {0.11_s, 0.07_s, 0.09_s};
}

// ---------------------------------------------------------------------------
// Wood: rings around an axis that runs through the block at a slant, so each
// side shows its own cut of them

void wood(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = uniformsOf(a);
  // Into the trunk: x along it, y and z across
  auto inTrunk = [](const vec3f &p) {
    return vec3f{p.x * 0.96f + p.y * 0.28f, p.y * 0.96f - p.x * 0.28f + 0.42f, p.z + 0.55f};
  };
  auto growth = [&u, inTrunk](const Pixel &q, float *slow) {
    const vec3f t = inTrunk(q.p);
    slow[0] = 8 + 1.15f * u.field->at({t.x * 0.8f, t.y * 1.3f, t.z * 1.3f}) +
              0.16f * u.field->at({t.x * 2.0f, t.y * 4.0f + 3, t.z * 4.0f});
  };
  eachPixel<1>(a, u, growth, [&u, inTrunk](const Pixel &q, const float *slow, Rgb &c) {
    const Field &f = *u.field;
    const vec3f t = inTrunk(q.p);
    const float rings = squareRoot(t.y * t.y + t.z * t.z) * 10.5f + slow[0];
    const float ring = rings - (int)rings;
    // Darker and darker through the year, then sharply bright again
    const float late = ring * ring * (1 - clamp01((ring - 0.90f) * 10));
    // Pores: long along the trunk, thin across
    const float pore = f.at({t.x * 3.2f, t.y * 34.0f, t.z * 34.0f});
    const float fiber = f.at({t.x * 1.1f, t.y * 15.0f, t.z * 15.0f});
    Rgb color = lerp(Rgb{0.87f, 0.63f, 0.37f}, Rgb{0.50f, 0.27f, 0.12f}, clamp01(late * 0.95f + fiber * 0.10f));
    color = color * (1 - 0.30f * clamp01(pore * 2.2f - 0.8f));
    const vec3f mirrored = g3::reflect(q.eye, q.n);
    c = color * lit(u, q.n) + WHITE * (highlight<5>(u, mirrored) * 0.30f);
    return true;
  });
}

// The span shader of a material, for those that know the model by its formula
g3::SpanShader grassOf(ModelId m) {
  return m == ModelId::CUBE ? grass<Cube> : (m == ModelId::SPHERE ? grass<Sphere> : grass<Torus>);
}
g3::SpanShader scalesOf(ModelId m) {
  return m == ModelId::CUBE ? scales<Cube> : (m == ModelId::SPHERE ? scales<Sphere> : scales<Torus>);
}

g3::SpanShader metalOf(ModelId m) {
  return m == ModelId::CUBE ? metal<Cube> : (m == ModelId::SPHERE ? metal<Sphere> : metal<Torus>);
}

g3::SpanShader spanShaderOf(ShaderId id, ModelId model) {
  switch (id) {
    case ShaderId::WATER: return water;
    case ShaderId::ICE: return ice;
    case ShaderId::ROCK: return rock;
    case ShaderId::METAL: return metalOf(model);
    case ShaderId::GRASS: return grassOf(model);
    case ShaderId::SCALES: return scalesOf(model);
    case ShaderId::LAVA: return lava;
    case ShaderId::TOON: return toon;
    case ShaderId::WOOD: return wood;
    default: return nullptr;
  }
}

constexpr float OUTLINE = 0.035f;

}  // namespace

// ---------------------------------------------------------------------------

const char *shaderName(ShaderId id) {
  static const char *const NAMES[SHADER_COUNT] = {"No shader", "Water",    "Ice",  "Rock", "Metal",
                                                  "Grass",     "Scales",   "Lava", "Toon", "Wood"};
  return NAMES[(int)id];
}

bool Shaders::init(Pool &pool) {
  auto *blades = pool.take<uint8_t>(BLADES_N * BLADES_N);
  auto *cosine = pool.take<float>(256);
  if (!field_.init(pool) || !blades || !cosine) return false;
  makeBlades(blades);
  for (int i = 0; i < 256; i++) cosine[i] = std::cos(i * (2 * PI / 256));
  uniforms_.field = &field_;
  uniforms_.blades = blades;
  uniforms_.cosine = cosine;
  return true;
}

void Shaders::setCamera(int width, int height, float eye, float focal, float zNear, float zFar) {
  uniforms_.eye = eye, uniforms_.focal = focal, uniforms_.invFocal = 1 / focal;
  uniforms_.centerX = width * 0.5f, uniforms_.centerY = height * 0.5f;
  const float k = 1.0f / (2 * zNear * zFar);
  uniforms_.invDepth0 = (zFar + zNear) * k;
  uniforms_.invDepthZ = (zFar - zNear) * k * (1.0f / 16777216.0f);
}

void Shaders::setBackdrop(const Backdrop &b, int originX, int originY) {
  uniforms_.backdrop = b, uniforms_.originX = originX, uniforms_.originY = originY;
}

void Shaders::setPose(const g3::mat4f &turn, const vec3f &lightDir) {
  uniforms_.axis[0] = turn.transformDir({1, 0, 0});
  uniforms_.axis[1] = turn.transformDir({0, 1, 0});
  uniforms_.axis[2] = turn.transformDir({0, 0, 1});
  uniforms_.axisZ = uniforms_.toModel({0, 0, 1});
  uniforms_.light = uniforms_.toModel(unit(-lightDir));
}

void Shaders::put(g3::Graphics3D &r, const Models &models, ShaderId id) {
  // Without a shader: gray, lit by the renderer
  mat_ = {{0.72f, 0.72f, 0.72f, 1}, {0.72f, 0.72f, 0.72f, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
  if (id != ShaderId::NONE) {
    uniforms_.grow = g3::toScalar(id == ShaderId::GRASS ? GRASS_HEIGHT : 0.0f);
    shader_ = {passNormal, spanShaderOf(id, models.selected()), &uniforms_};
    mat_.shader = &shader_;
    if (id == ShaderId::GRASS) mat_.blendMode = g3::BlendMode::ALPHA;
  }
  if (id == ShaderId::TOON) {
    outline_ = uniforms_;
    outline_.grow = g3::toScalar(OUTLINE);
    outlineShader_ = {ink, nullptr, &outline_};
    outlineMat_ = mat_;
    outlineMat_.shader = &outlineShader_;
    models.putInsideOut(r, outlineMat_);
  }
  models.put(r, mat_);
}

}  // namespace shader3d
