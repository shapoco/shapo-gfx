#include "crown.hpp"

#include <algorithm>
#include <cstring>

namespace grassland3d {

namespace {

constexpr float LEAVES_TILE = 1.7f;      // meters
constexpr float SHELL[4] = {1.34f, 1.17f, 1.0f, 0.84f};  // radii of the shells, of the ball's
constexpr int SHELL_FROM[4] = {207, 141, 71, 0};         // the height from which a leaf reaches the shell
constexpr float RADIUS = 3.5f;           // of the whole crown, with a margin
constexpr float CUT = 0.45f;             // half an edge of the octagon the crown is drawn as
constexpr int TEXELS_PER_FRAME = 4096;   // traced by refresh()
constexpr float NEED = 0.8f;             // pixels by which a picture may be off before it is traced anew
constexpr float TURNED_MAX = 0.2f;       // radians, about: farther off the picture is of no use

constexpr colorf DARK = {0.045f, 0.13f, 0.04f, 1}, MIDDLE = {0.17f, 0.38f, 0.09f, 1}, LIGHT = {0.55f, 0.76f, 0.26f, 1};

}  // namespace

// The leaves: pointed ovals, the halves of different brightness
void Crowns::drawLeaves(uint16_t *work) {
  constexpr int N = LEAVES_N;
  for (int i = 0; i < N * N; i++) work[i] = 0;
  Rng rng(99);
  for (int k = 0; k < 420; k++) {
    const float x = rng.range(0, N), y = rng.range(0, N), a = rng.range(0, 2 * PI);
    const float len = rng.range(6.0f, 11.0f), width = len * rng.range(0.34f, 0.48f);
    const int height = 40 + (int)(215 * std::pow(rng.uniform(), 0.8f)), tint = rng.below(8);
    const float ca = std::cos(a), sa = std::sin(a);
    for (int j = -10; j <= 10; j++) {
      for (int i = -10; i <= 10; i++) {
        const float u = (i * ca + j * sa) / len, v = (-i * sa + j * ca) / width, edge = 1.0f - u * u;
        if (edge <= 0 || std::fabs(v) > edge) continue;
        uint16_t &q = work[(((int)y + j) & (N - 1)) * N + (((int)x + i) & (N - 1))];
        const int h = height - (int)(26 * std::fabs(u)) - 8;
        if ((q >> 8) < h) q = (uint16_t)(h << 8 | (tint + (v > 0 ? 5 : 2)) >> 1);
      }
    }
  }
  for (int i = 0; i < N * N; i++) leaves_[i] = (uint8_t)(((work[i] >> 8) & 0xF8) | (work[i] & 7));
}

template <bool SOLID>
void Crowns::shade(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Show &s = ((const Show *)a.user)[a.r >> 19];
  uint16_t *const out = (uint16_t *)a.row + a.x;
  const int log2n = s.log2n, mask = (1 << log2n) - 1, sh = 16 - log2n;
  const uint32_t rows = (uint32_t)mask << log2n;
  // Half a texel of dither hides the squares of a picture enlarged
  const int32_t jitter = (a.screenY & 1) ? 0x6000 : 0x2000;
  uint32_t u = (uint32_t)a.u - 0x4000, v = (uint32_t)a.v;
  uint32_t here = (a.screenX & 1) ? (uint32_t)(0x8000 - jitter) : (uint32_t)jitter, other = 0x8000 - here;
  for (int i = 0; i < a.n; i++) {
    const int t = s.pixels[((v >> sh) & rows) | (((u + here) >> 16) & mask)];
    if (SOLID || t) out[i] = s.ramp[t];
    u += (uint32_t)a.du, v += (uint32_t)a.dv;
    std::swap(here, other);
  }
}

bool Crowns::init(Pool &pool) {
  leaves_ = pool.array<uint8_t>((size_t)LEAVES_N * LEAVES_N);
  uint16_t *const work = pool.array<uint16_t>((size_t)LEAVES_N * LEAVES_N);
  if (!leaves_ || !work) return false;
  drawLeaves(work);
  // The balls, spread over an ellipsoid; every third one large and deep
  for (int k = 0; k < KINDS; k++) {
    Rng rng(40u + (uint32_t)k * 7);
    for (int i = 0; i < BALLS; i++) {
      const bool deep = i % 3 == 0;
      const float y = 1.0f - 2.0f * (i + 0.5f) / BALLS, q = std::sqrt(1 - y * y);
      const float az = i * 2.39996f + rng.range(-0.3f, 0.3f);
      const float out = deep ? rng.range(0.45f, 0.65f) : rng.range(0.72f, 0.98f);
      balls_[k][i].c = {q * std::cos(az) * 2.7f * out, y * 2.1f * out, q * std::sin(az) * 2.7f * out};
      balls_[k][i].r = deep ? rng.range(0.85f, 1.15f) : rng.range(0.45f, 0.8f);
    }
  }
  for (Slot &s : slots_) {
    for (Picture &p : s.picture) {
      p.pixels = pool.array<uint8_t>((size_t)N_MAX * N_MAX);
      if (!p.pixels) return false;
    }
  }
  for (int solid = 0; solid < 2; solid++) {
    for (int l = 0; l <= LOG2_MAX; l++) {
      // (ARGB4444 is what makes the spans transparent)
      texture_[solid][l] = {solid ? g3::PixelFormat::RGB565_SWAPPED : g3::PixelFormat::ARGB4444, (int16_t)(1 << l),
                            (int16_t)(1 << l), (uint32_t)(2 << l), leaves_};
      for (int s = 0; s < 2; s++) {
        shader_[s][solid] = {nullptr, solid ? shade<true> : shade<false>, show_[s]};
        mat_[s][solid][l] = {{1, 1, 1, 1}, {1, 1, 1, 1}, &texture_[solid][l], g3::BlendMode::NONE, 0, 0, 0,
                             g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED,
                             &shader_[s][solid]};
      }
    }
  }
  reset();
  return true;
}

void Crowns::reset() {
  for (Slot &s : slots_) {
    s.tree = -1;
    s.used = s.freeFrom = 0;
    s.shown = s.row = -1;
  }
  frame_ = 2;
}

void Crowns::begin(const Frame &f, int slot) {
  frame_++;
  f_ = &f;
  slot_ = slot;
}

// Set up the tracing of a picture of the crown in slot s as it is put now
void Crowns::aim(View &v, const Slot &s) const {
  v.kind = s.kind;
  const float dist = std::sqrt(g3::dot(s.rel, s.rel));
  v.toEye = s.rel * (1.0f / dist);
  v.right = g3::normalize(g3::cross({0, 1, 0}, v.toEye));
  v.up = g3::cross(v.toEye, v.right);
  // The plane lies before the center, in front of the branches
  v.front = std::fmin(1.6f, dist * 0.5f);
  v.half = RADIUS * (dist - v.front) / dist * 1.08f;
  // Of a shrub what is under the ground is left out
  v.rows = (1 << v.log2n) * (s.shrub ? 11 : 16) / 16;
  const float cy = std::cos(s.yaw), sy = std::sin(s.yaw);
  auto turned = [&](const vec3f &d) { return vec3f{d.x * cy - d.z * sy, d.y, d.x * sy + d.z * cy}; };
  const float texel = 2 * v.half / (1 << v.log2n);
  v.eye = turned(s.rel);
  v.du = turned(v.right * texel);
  v.dv = turned(v.up * -texel);
  v.o = turned(v.toEye * v.front - v.right * v.half + v.up * v.half - s.rel) + (v.du + v.dv) * 0.5f;
  v.sun = turned(f_->sunDir);
  std::memset(v.texels, 0, sizeof(v.texels));
  std::memset(v.holes, 0, sizeof(v.holes));
  const vec3f w = turned(v.toEye);
  float key[BALLS];
  v.middle = s.shrub ? 0.32f : 0.0f, v.tall = s.shrub ? 0.5f : 1.0f;
  v.count = 0;
  for (int i = 0; i < BALLS; i++) {
    const Ball &b = balls_[v.kind][i];
    const float at = g3::dot(b.c, w), k = at + b.r * SHELL[0];
    if (at < -0.45f * b.r - 0.25f || (s.shrub && b.c.y + SHELL[0] * b.r < -0.1f)) continue;
    int j = v.count++;
    for (; j > 0 && key[j - 1] < k; j--) key[j] = key[j - 1], v.order[j] = v.order[j - 1];
    key[j] = k, v.order[j] = (uint8_t)i;
  }
}

void Crowns::traceRow(View &v, int y, uint8_t *out) const {
  constexpr int N = LEAVES_N, GROUP = 8;
  const int width = 1 << v.log2n;
  std::memset(out, 0, width);
  // The ray of pixel x is D0 + D1 x, its squared length A0 + A1 x + A2 x^2
  const vec3f D0 = v.o + v.dv * (float)y, D1 = v.du;
  const float A0 = g3::dot(D0, D0), A1 = 2 * g3::dot(D0, D1), A2 = g3::dot(D1, D1);
  // The balls this row meets, and where
  struct Hit {
    float B0, B1, C[SHELLS];  // a shell is met where (B0 + B1 x)^2 > C (A0 + A1 x + A2 x^2)
    float from;               // no shell is nearer to the eye
    int x0, x1;
    const Ball *ball;
    int id;
  } hits[BALLS];
  int n = 0, lo = width, hi = 0;
  for (int k = 0; k < v.count; k++) {
    const Ball &b = balls_[v.kind][v.order[k]];
    const vec3f q = v.eye - b.c;
    const float qq = g3::dot(q, q), B0 = g3::dot(q, D0), B1 = g3::dot(q, D1);
    const float C = qq - b.r * b.r * (SHELL[0] * SHELL[0]);
    const float qa = B1 * B1 - C * A2, qb = 2 * B0 * B1 - C * A1, qc = B0 * B0 - C * A0;
    const float disc = qb * qb - 4 * qa * qc;
    if (disc <= 0 || qa >= 0) continue;
    const float root = std::sqrt(disc), inv = 0.5f / qa;
    const float xa = (-qb + root) * inv, xb = (-qb - root) * inv;
    if (xb < 0 || xa > width) continue;
    Hit &h = hits[n++];
    h.B0 = B0, h.B1 = B1, h.ball = &b, h.id = v.order[k];
    h.from = std::sqrt(qq) - b.r * SHELL[0];
    for (int s = 0; s < SHELLS; s++) h.C[s] = qq - b.r * b.r * (SHELL[s] * SHELL[s]);
    h.x0 = std::max(0, (int)xa), h.x1 = std::min(width, (int)xb + 1);
    lo = std::min(lo, h.x0), hi = std::max(hi, h.x1);
  }
  for (int x0 = lo; x0 < hi; x0 += GROUP) {
    // Those these few pixels meet
    const int x1 = std::min(hi, x0 + GROUP);
    const Hit *near[BALLS];
    float from[BALLS];
    int count = 0;
    const float xm = (x0 + x1) * 0.5f, length = std::sqrt(A0 + (A1 + A2 * xm) * xm), invLength = 1.0f / length;
    const float invA = invLength * invLength;
    for (int k = 0; k < n; k++) {
      if (hits[k].x0 < x1 && hits[k].x1 > x0) from[count] = hits[k].from * length, near[count++] = &hits[k];
    }
    if (count == 0) continue;
    const float toSun = 0.52f + 0.22f * std::fmax(0.0f, g3::dot(D0 + D1 * xm, v.sun) * invLength);
    for (int x = x0; x < x1; x++) {
      const float A = A0 + (A1 + A2 * x) * x;
      for (int s = 0; s < SHELLS; s++) {
        // The nearest ball, and how far behind it the next one is
        float best = 1e9f, second = 1e9f;
        const Hit *hit = nullptr;
        for (int k = 0; k < count; k++) {
          const Hit &h = *near[k];
          if (from[k] > best) continue;
          const float B = h.B0 + h.B1 * x, disc = B * B - A * h.C[s];
          if (disc <= 0) continue;
          const float t = -B - std::sqrt(disc);
          if (t < best) second = best, best = t, hit = &h;
          else if (t < second) second = t;
        }
        if (!hit) break;
        // The leaves there, laid on along the axis the ball faces most
        const Ball &b = *hit->ball;
        const vec3f p = v.eye + (D0 + D1 * (float)x) * (best * invA), d = p - b.c;
        const float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
        const float mu = ay > ax && ay > az ? p.x : ax > az ? p.z : p.x, mv = ay > ax && ay > az ? p.z : p.y;
        constexpr float TEXELS = N / LEAVES_TILE;
        const int q = leaves_[((int)(mv * TEXELS + 1024 + hit->id * 37) & (N - 1)) * N +
                              ((int)(mu * TEXELS + 1024 + hit->id * 53) & (N - 1))];
        if ((q & 0xF8) < SHELL_FROM[s]) continue;
        // Lit by the ball's normal and the whole crown's, darker below, in
        // the crevices between the balls and deeper in
        const vec3f normal = d * (0.7f / (b.r * SHELL[s])) + p * 0.14f;
        const float lit = std::fmax(0.12f, toSun + 0.56f * g3::dot(normal, v.sun));
        const float crevice = std::fmin(1.0f, 0.753f + (second - best) * invLength * 0.608f);
        const int l = (int)(lit * (0.725f + p.y * 0.12f) * crevice * (1.06f - 0.19f * s) *
                            (0.75f + (0.5f / 7) * (q & 7)) * (1.35f * (LEVELS - 1)));
        out[x] = (uint8_t)std::max(1, std::min(LEVELS - 1, l));
        break;
      }
    }
  }
  // The holes by their place in the octagon
  const float dy = (1 - (y + 0.5f) * 2 / width - v.middle) / v.tall, yy = std::fabs(dy);
  if (yy >= 1) return;
  for (int x = width / 16; x < width - width / 16; x++) {
    const float dx = (x + 0.5f) * 2 / width - 1, xx = std::fabs(dx), both = (xx + yy) * (1.0f / (1.0f + CUT));
    const float size = std::fmax(std::fmax(xx, yy), both);
    if (size >= 1) continue;
    // The edges as in put(): clockwise from the top one
    const int edge = size == both ? (dx > 0 ? (dy > 0 ? 1 : 3) : (dy > 0 ? 7 : 5)) : size == yy ? (dy > 0 ? 0 : 4) : (dx > 0 ? 2 : 6);
    const int at = (int)(size * 16);
    v.texels[edge][at]++;
    if (!out[x]) v.holes[edge][at]++;
  }
}

// The size up to which the part of the octagon facing an edge has next to no
// holes (what there is of them becomes dark leaves)
float Crowns::closedPart(const View &v, int edge) {
  int texels = 0, holes = 0, last = 0;
  for (int i = 0; i < 15; i++) {
    texels += v.texels[edge][i], holes += v.holes[edge][i];
    if (v.holes[edge][i] * 12 > v.texels[edge][i] && i > 2) break;
    if (holes * 33 <= texels) last = i + 1;
  }
  return last / 16.0f;
}

bool Crowns::put(g3::Graphics3D &r, int id, int kind, bool shrub, const vec3f &c, float scale, float yaw,
                 const colorf &tint, const colorf &haze, bool fine) {
  // Its slot, or the one unused for longest that the frame being drawn does
  // not show
  Slot *slot = nullptr;
  for (Slot &s : slots_) {
    if (s.tree == id) slot = &s;
  }
  if (!slot) {
    for (Slot &s : slots_) {
      if (s.used + 2 <= frame_ && (!slot || s.used < slot->used)) slot = &s;
    }
    if (!slot) return false;
    slot->tree = id;
    slot->shown = slot->row = -1;
    slot->freeFrom = 0;
  }
  Slot &s = *slot;
  s.used = frame_;
  s.kind = kind, s.shrub = shrub, s.yaw = yaw;
  s.rel = (f_->cam.eye - c) * (1.0f / scale);
  const float dist = std::sqrt(g3::dot(s.rel, s.rel));
  const float focal = f_->cam.focal(f_->height), pixels = 2 * RADIUS * focal / dist;
  s.log2n = pixels < 80 ? LOG2_MAX - 2 : pixels < 220 ? LOG2_MAX - 1 : LOG2_MAX;
  // How far the parts of the picture are off by now: by the turn around the
  // crown and the change of distance, at the radius of the crown
  float turned = 2.0f;
  s.need = 0;
  if (s.shown >= 0) {
    const View &v = s.picture[s.shown].view;
    const vec3f off = v.toEye - s.rel * (1.0f / dist);
    const float was = std::sqrt(g3::dot(v.eye, v.eye));
    turned = std::sqrt(g3::dot(off, off)) + 0.3f * std::fabs(dist - was) / dist;
    s.need = pixels * 0.5f * turned;
  }
  if (turned > TURNED_MAX && s.freeFrom <= frame_) {
    // New in view, or seen from elsewhere after a cut: a coarse picture at once
    const int at = s.shown < 0 ? 0 : s.shown ^ 1;
    Picture &p = s.picture[at];
    p.view.log2n = fine ? LOG2_MAX - 1 : LOG2_MAX - 2;
    aim(p.view, s);
    for (int y = 0; y < p.view.rows; y++) traceRow(p.view, y, p.pixels + (y << p.view.log2n));
    s.shown = at;
    s.row = -1;
    s.freeFrom = frame_ + 1;  // (the frame before may still be drawn from the other)
    s.need = 0;
  }
  const Picture &p = s.picture[s.shown];
  const View &v = p.view;
  if (v.log2n != s.log2n) s.need += 4.0f;

  // What the span shader needs
  const int at = (int)(slot - slots_);
  Show &o = show_[slot_][at];
  o.pixels = p.pixels;
  o.log2n = v.log2n;
  for (int i = 0; i < LEVELS; i++) {
    const float l = (float)i / (LEVELS - 1);
    const colorf k = l < 0.5f ? lerp(DARK, MIDDLE, l * 2) : lerp(MIDDLE, LIGHT, l * 2 - 1);
    o.ramp[i] = g2::packRgb565Swapped(clampf(k.r * tint.r + haze.r, 0, 1), clampf(k.g * tint.g + haze.g, 0, 1),
                                      clampf(k.b * tint.b + haze.b, 0, 1));
  }
  o.ramp[0] = o.ramp[LEVELS / 5];  // what a hole in the solid part looks like

  // The card: an octagon, as the corners are empty, in it a smaller one that
  // is solid, each corner as far out as both edges next to it allow; a
  // shrub's end with the picture. Going around, in pairs of an outer and an
  // inner corner, and the middle.
  const float bottom = 1.0f - 2.0f * v.rows / (1 << v.log2n);
  float closed[8];
  for (int i = 0; i < 8; i++) closed[i] = closedPart(v, i);
  static const float SHAPE[8][2] = {{-CUT, 1}, {CUT, 1}, {1, CUT}, {1, -CUT}, {CUT, -1}, {-CUT, -1}, {-1, -CUT}, {-1, CUT}};
  g3::Vertex q[17];
  const vec3f m = c + v.toEye * (v.front * scale);
  for (int i = 0; i < 17; i++) {
    const int corner = (i >> 1) & 7;
    const float size = i == 16 ? 0.0f : i & 1 ? std::fmin(closed[corner], closed[(corner + 7) & 7]) : 1.0f;
    float x = SHAPE[corner][0] * size, y = SHAPE[corner][1] * size;
    if ((i & 1) || i == 16) y = v.middle + y * v.tall;
    else if (shrub && y == -1) x = x < 0 ? -1 : 1;  // straight down to the edge
    y = std::fmax(y, bottom);
    q[i] = {m + v.right * (x * v.half * scale) + v.up * (y * v.half * scale), v.toEye,
            {0.5f + 0.5f * x, 0.5f - 0.5f * y}, 0xFF000000u | (uint32_t)(at * 8 + 4) << 16};
  }
  const g3::VertexBuffer vb = {17, q};
  r.disableParallelLight();
  r.disableEnvironmentLight();
  static const uint16_t QUAD[6] = {0, 1, 2, 2, 1, 3};
  uint16_t ring[48], inner[24];
  for (int i = 0; i < 8; i++) {
    for (int k = 0; k < 6; k++) ring[i * 6 + k] = (uint16_t)((i * 2 + QUAD[k]) & 15);
    inner[i * 3] = 16, inner[i * 3 + 1] = (uint16_t)(i * 2 + 1), inner[i * 3 + 2] = (uint16_t)((i * 2 + 3) & 15);
  }
  r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 48, &vb, ring, &mat_[slot_][0][v.log2n]});
  r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 24, &vb, inner, &mat_[slot_][1][v.log2n]});
  f_->applyLights(r);
  return true;
}

void Crowns::refresh() {
  // (for pictures of 320 rows and more: a smaller one has smaller crowns)
  const float size = std::fmin(1.0f, f_->height * (1.0f / 320.0f));
  int budget = (int)(TEXELS_PER_FRAME * size * size);
  while (budget > 0) {
    // The one begun first, else the one farthest from right
    Slot *next = nullptr;
    for (Slot &s : slots_) {
      if (s.tree < 0 || s.used != frame_ || s.shown < 0 || s.freeFrom > frame_) continue;
      if (s.row >= 0) {
        next = &s;
        break;
      }
      if (s.need > NEED && (!next || s.need > next->need)) next = &s;
    }
    if (!next) return;
    Slot &s = *next;
    Picture &p = s.picture[s.shown ^ 1];
    if (s.row < 0) {
      p.view.log2n = s.log2n;
      aim(p.view, s);
      s.row = 0;
    }
    for (; s.row < p.view.rows && budget > 0; s.row++) {
      traceRow(p.view, s.row, p.pixels + (s.row << p.view.log2n));
      budget -= 1 << p.view.log2n;
    }
    if (s.row < p.view.rows) return;
    // Done: shown from the next frame on. This frame still draws the other
    // one, while the next is updated.
    s.shown ^= 1;
    s.row = -1;
    s.freeFrom = frame_ + 2;
  }
}

}  // namespace grassland3d
