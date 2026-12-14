#include "grass.hpp"

#include <algorithm>
#include <cstring>

// Put before the shader of the grass, where most of the drawing time goes: an
// attribute that places it in RAM, where code runs from a slow flash
#ifndef GRASSLAND3D_HOT_ATTR
#define GRASSLAND3D_HOT_ATTR
#endif

namespace grassland3d {

namespace {

constexpr float HEIGHT = 0.30f;  // meters: the full height of the map, where the grass is tallest
constexpr int BLADES = 1750;     // in the map
constexpr int RUN = 32;          // pixels between two evaluations of everything but the blades,
constexpr float NEAR_RUN = 5.0f;  // twice as many nearer than this, meters
constexpr float LAYERS_PER_PIXEL = 0.4f;
constexpr int LAYERS_MAX = 20;
constexpr int BAND = 8;          // rows: what the heights of the drawn bands are multiples of
constexpr float WARP = 0.45f;    // meters by which the map is pushed around at most
constexpr float WIND_CELL = 4.8f, WIND_LEAN = 0.28f;  // meters; meters per meter of height

constexpr colorf ROOT = {0.05f, 0.12f, 0.03f, 1}, MIDDLE = {0.17f, 0.40f, 0.07f, 1}, TIP = {0.40f, 0.68f, 0.20f, 1};
constexpr colorf AVERAGE = {0.317f, 0.564f, 0.137f, 1};  // of what is seen of them
// What they are multiplied by over the tints: deep green, bright green, the
// yellow green of the shores
constexpr colorf DEEP = {0.34f, 0.53f, 0.76f, 1}, BRIGHT = {0.92f, 1.0f, 1.0f, 1}, YELLOW = {1.75f, 1.16f, 0.70f, 1};
colorf tintOf(float t) { return t < 0.5f ? lerp(DEEP, BRIGHT, t * 2) : lerp(BRIGHT, YELLOW, t * 2 - 1); }
// A tint is the sum of the patch of the meadow, 0..PATCH_MAX, and the blade's
// own (0..7) * BLADE_TINT; 256 per step of the ramps
constexpr int BLADE_TINT = 64, PATCH_MAX = 7 * 256 - 7 * BLADE_TINT;
// The patches: three scales of noise, in cells per meter, each 0..255
constexpr float PATCH_FINE = 0.588f, PATCH_MIDDLE = 0.12f, PATCH_COARSE = 0.0213f;
// Towards a lake it is yellow green, up to SHORE_LOW over the water wholly
constexpr float SHORE_LOW = 0.6f, SHORE_HIGH = 4.0f;
// `up`: meters over the water
inline int patchOf(int fine, int middle, int coarse, float up) {
  // (steeper than the range asks for: the sum of three rarely comes near its ends)
  const int p = std::max(0, std::min(PATCH_MAX, 4 * coarse + 7 * middle + 2 * fine - 985));
  if (up >= SHORE_HIGH) return p;
  return p + (int)((PATCH_MAX - p) * std::fmin(1.0f, (SHORE_HIGH - up) * (1.0f / (SHORE_HIGH - SHORE_LOW))));
}
constexpr colorf LIGHT_SHADOW = {0.36f, 0.42f, 0.52f, 1}, LIGHT_SUN = {1.38f, 1.34f, 1.22f, 1};

// 1 / n for the number of layers
struct Inverse {
  float of[LAYERS_MAX + 1];
  Inverse() {
    of[0] = 0;
    for (int i = 1; i <= LAYERS_MAX; i++) of[i] = 1.0f / i;
  }
};
const Inverse INVERSE;

}  // namespace

// The blades, seen from above: each a line from its foot to its tip, rising
// and thinning, bent the way its neighbors are; where they overlap the
// higher one counts. Height << 8 | tint (0..7).
void Grass::drawBlades(uint16_t *map) const {
  // Value noise over the tile
  auto tile = [](float x, float y, int cells, uint32_t seed) {
    const float fx = x * cells / N, fy = y * cells / N;
    const int i = (int)fx, j = (int)fy;
    auto at = [&](int p, int q) { return hash01(p % cells, q % cells, seed); };
    return lerp(lerp(at(i, j), at(i + 1, j), fx - i), lerp(at(i, j + 1), at(i + 1, j + 1), fx - i), fy - j);
  };
  for (int i = 0; i < N * N; i++) map[i] = 10 << 8 | 7;
  Rng rng(4711);
  for (int b = 0; b < BLADES; b++) {
    const float x = rng.range(0, N), y = rng.range(0, N);
    const float dir = 4 * PI * tile(x, y, 5, 6) + rng.range(-1.0f, 1.0f);
    const float h = (0.35f + 0.45f * tile(x, y, 8, 5)) * rng.range(0.55f, 1.25f);
    const float len = h * N * HEIGHT / TILE * rng.range(0.15f, 0.65f);
    const int tint = rng.below(8);
    const float width = rng.range(0.8f, 1.6f);  // half of it, in texels
    const int steps = (int)(len * 1.5f) + 2;
    for (int s = 0; s <= steps; s++) {
      const float t = (float)s / steps, r = width * (1.0f - 0.75f * t);
      const float px = x + std::cos(dir) * len * t * t, py = y + std::sin(dir) * len * t * t;
      const int hh = (int)clampf(h * t * 255, 0, 255);
      for (int j = (int)std::floor(py - r); j <= (int)(py + r); j++) {
        for (int i = (int)std::floor(px - r); i <= (int)(px + r); i++) {
          const float dx = i + 0.5f - px, dy = j + 0.5f - py;
          if (dx * dx + dy * dy > r * r + 0.2f) continue;
          uint16_t &q = map[(j & (N - 1)) * N + (i & (N - 1))];
          if ((q >> 8) < hh) q = (uint16_t)(hh << 8 | tint);
        }
      }
    }
  }
}

bool Grass::init(Pool &pool, const Frame &f, int width, int renderContexts) {
  hitsPerRow_ = width / 2 + 1;
  hits_ = pool.array<uint8_t>((size_t)hitsPerRow_ * renderContexts);
  if (!hits_) return false;
  std::memset(hits_, 0, (size_t)hitsPerRow_ * renderContexts);
  for (int m = 0; m < MIPS; m++) {
    map_[m] = pool.array<uint8_t>((size_t)(N >> m) * (N >> m));
    if (!map_[m]) return false;
  }
  noise_ = pool.array<uint32_t>((size_t)NOISE_N * NOISE_N);
  ramps_ = pool.array<uint16_t>((size_t)LIGHTS * HAZES * RAMP);
  sands_ = pool.array<uint16_t>((size_t)LIGHTS * HAZES * SANDS);
  uint16_t *const work = pool.array<uint16_t>((size_t)N * N);
  if (!noise_ || !ramps_ || !sands_ || !work) return false;
  for (int i = 0; i < NOISE_N * NOISE_N; i++) {
    const int x = i % NOISE_N, z = i / NOISE_N;
    noise_[i] = (uint32_t)(hash01(x, z, 31) * 255) | (uint32_t)(hash01(x, z, 32) * 255) << 16;
  }

  drawBlades(work);
  for (int m = 0, n = N; m < MIPS; m++, n >>= 1) {
    for (int i = 0; i < n * n; i++) map_[m][i] = (uint8_t)(((work[i] >> 8) & 0xF8) | (work[i] & 7));
    // The next level, in place: the second highest of four texels, which
    // keeps the blades and their contrast where a mean would be a flat green
    for (int y = 0; y < n / 2; y++) {
      for (int x = 0; x < n / 2; x++) {
        uint16_t q[4];
        for (int k = 0; k < 4; k++) q[k] = work[(y * 2 + (k >> 1)) * n + x * 2 + (k & 1)];
        std::sort(q, q + 4);
        work[y * (n / 2) + x] = q[2];
      }
    }
  }

  for (int l = 0; l < LIGHTS; l++) {
    const colorf light = lerp(LIGHT_SHADOW, LIGHT_SUN, (float)l / (LIGHTS - 1));
    for (int z = 0; z < HAZES; z++) {
      auto put = [&](const colorf &c) {
        const colorf o = lerp({c.r * light.r, c.g * light.g, c.b * light.b, 1}, f.hazeColor, (float)z / (HAZES - 1));
        return g2::packRgb565Swapped(clampf(o.r, 0, 1), clampf(o.g, 0, 1), clampf(o.b, 0, 1));
      };
      for (int i = 0; i < RAMP; i++) {
        const float h = std::min(i % SHADES, 15) / 15.0f, t = (i / SHADES) / 7.0f;
        const colorf c = h < 0.5f ? lerp(ROOT, MIDDLE, h * 2) : lerp(MIDDLE, TIP, h * 2 - 1);
        const colorf k = tintOf(t);
        ramps_[(l * HAZES + z) * RAMP + i] = put({c.r * k.r, c.g * k.g, c.b * k.b, 1});
      }
      for (int i = 0; i < SANDS; i++) {
        const colorf s = lerp(SAND_DRY, SAND_WET, (float)(i / GRAINS) / (WETS - 1));
        const float k = 0.69f + 0.016f * (i % GRAINS);
        sands_[(l * HAZES + z) * SANDS + i] = put({s.r * k, s.g * k, s.b * k, 1});
      }
    }
  }
  for (int s = 0; s < 2; s++) {
    slots_[s].grass = this;
    shader_[s] = {nullptr, shade, &slots_[s]};
    mat_[s] = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
               g3::MaterialFlags::VERTEX_COLOR, &shader_[s]};
  }
  return true;
}

void Grass::update(const Frame &f, int slot) {
  Slot &s = slots_[slot];
  const Camera &c = f.cam;
  s.eye = c.eye;
  s.ahead = {-std::sin(c.yaw), -std::cos(c.yaw)};
  s.right = {c.right.x, c.right.z};
  s.sinPitch = std::sin(c.pitch), s.cosPitch = std::cos(c.pitch);
  s.focal = c.focal(f.height);
  s.cx = f.width * 0.5f, s.cy = f.height * 0.5f;
  const float nf2 = 1.0f / (2 * c.zNear * c.zFar);
  s.invDepth0 = (c.zFar + c.zNear) * nf2;
  s.invDepthZ = (c.zFar - c.zNear) * nf2 * (1.0f / 16777216.0f);
  s.invHaze = 1.0f / f.hazeDistance;
  s.waterLevel = f.waterLevel;
  s.windDir = f.windDir;
  const float shift = f.windPhase * 0.6f;
  s.windShift = {f.windDir.x * shift, f.windDir.y * shift};
  s.layersPerPixel = LAYERS_PER_PIXEL * detail_;
  s.layersMax = (int)(LAYERS_MAX * detail_);
}

float Grass::light(const Frame &f, const vec3f &n, float cover) {
  const float sun = std::fmax(0.0f, g3::dot(n, f.sunDir)) / std::fmax(0.2f, f.sunDir.y);
  return clampf(0.72f * (0.35f + 0.65f * sun) * (1.0f - 0.62f * cover), 0, 1);
}

g2::Color Grass::vertexColor(const Frame &f, const vec3f &p, const vec3f &n, float sand) {
  const vec3f v = f.cam.eye - p;
  const float level = std::sqrt(v.x * v.x + v.z * v.z) + 1e-3f;
  // How far the ray to the eye rises over the ground per meter, c, as
  // c / (1 + c)
  const float c = std::fmax(0.0f, (v.y + (n.x * v.x + n.z * v.z) / n.y) / level);
  return g2::makeColorF({light(f, n, World::cloudShadow(p.x, p.z, f.windPhase)), c / (1 + c), sand, 1});
}

float Grass::patchAt(const Frame &f, const vec3f &p) {
  // As noisesAt(), without its table
  auto noise = [](float x, float z) {
    const float fx = std::floor(x), fz = std::floor(z);
    const int i = (int)fx, j = (int)fz;
    auto at = [](int a, int b) { return hash01(a & (NOISE_N - 1), b & (NOISE_N - 1), 31) * 255; };
    return (int)lerp(lerp(at(i, j), at(i + 1, j), x - fx), lerp(at(i, j + 1), at(i + 1, j + 1), x - fx), z - fz);
  };
  const int patch = patchOf(noise(p.x * PATCH_FINE, p.z * PATCH_FINE), noise(p.x * PATCH_MIDDLE + 9, p.z * PATCH_MIDDLE),
                            noise(p.x * PATCH_COARSE, p.z * PATCH_COARSE + 7), p.y - f.waterLevel);
  return (float)patch / PATCH_MAX;
}

colorf Grass::averageColor(const Frame &f, const vec3f &n, float cover, float sand, float patch) {
  const colorf t = tintOf((patch * PATCH_MAX + 3.5f * BLADE_TINT) / (7 * 256));
  const colorf l = lerp(LIGHT_SHADOW, LIGHT_SUN, light(f, n, cover));
  const colorf c = World::sandy({AVERAGE.r * t.r, AVERAGE.g * t.g, AVERAGE.b * t.b, 1}, sand);
  const float k = sand > 0 ? 0.8f : 1.0f;  // as the grains
  return {c.r * l.r * k, c.g * l.g * k, c.b * l.b * k, 1};
}

inline uint32_t Grass::noisesAt(float x, float z) const {
  const int32_t u = (int32_t)(x * 256.0f), v = (int32_t)(z * 256.0f);
  constexpr int MASK = NOISE_N - 1;
  const int i = (u >> 8) & MASK, i1 = (i + 1) & MASK;
  const uint32_t a = u & 255, b = v & 255;
  const uint32_t *const r0 = noise_ + ((v >> 8) & MASK) * NOISE_N, *const r1 = noise_ + (((v >> 8) + 1) & MASK) * NOISE_N;
  const uint32_t n0 = ((r0[i] * (256 - a) + r0[i1] * a) >> 8) & 0xFF00FF;
  const uint32_t n1 = ((r1[i] * (256 - a) + r1[i1] * a) >> 8) & 0xFF00FF;
  return ((n0 * (256 - b) + n1 * b) >> 8) & 0xFF00FF;
}
inline int Grass::noiseAt(float x, float z) const { return noisesAt(x, z) & 255; }

GRASSLAND3D_HOT_ATTR void Grass::shade(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Slot &s = *(const Slot *)a.user;
  const Grass &g = *s.grass;
  uint16_t *out = (uint16_t *)a.row + a.x;
  constexpr float ONE = 1.0f / (255.0f * 65536.0f);  // the colors to 0..1
  // Positions on the map: the tile is 2^32 and wraps by itself. Computed as
  // 2^(32 - FINE) in floating point, which leaves room for several tiles.
  constexpr int FINE = 9;
  constexpr float UNITS = (float)(1 << (32 - FINE)) / TILE;
  // Dithers steps of light, haze and mip level, 0..255
  static const uint8_t DITHER[2][2] = {{0, 128}, {192, 64}};
  const uint8_t *const dither = DITHER[a.screenY & 1];
  // Where the marches of the row above ended: a blade is mostly upright, so
  // one found there is not missed here. Bands of the picture may be drawn in
  // any order, so it is not asked across them.
  uint8_t *const hits = g.hits_ + a.ctx * g.hitsPerRow_;
  const int known = (a.screenY & (BAND - 1)) ? 255 : 0;

  // The ray of a pixel goes `level` meters ahead and `side` to the right
  // per meter of depth
  const float invFocal = 1.0f / s.focal;
  const float level = s.cosPitch - (s.cy - (a.screenY + 0.5f)) * invFocal * s.sinPitch;
  const float invLevel = 1.0f / level;
  const vec2f ahead = s.ahead * level;
  auto depthOf = [&](int32_t z) { return 1.0f / std::fmax(5e-4f, s.invDepth0 - (float)z * s.invDepthZ); };
  auto warped = [&](const vec2f &p) {
    const uint32_t n = g.noisesAt(p.x * 0.31f, p.y * 0.31f);
    constexpr float K = WARP / 128.0f;
    return vec2f{p.x + ((int)(n & 255) - 128) * K, p.y + ((int)(n >> 16) - 128) * K};
  };
  float side = (a.screenX + 0.5f - s.cx) * invFocal, depth0 = depthOf(a.z);
  vec2f ray = ahead + s.right * side;
  vec2f p0 = {s.eye.x + ray.x * depth0, s.eye.z + ray.y * depth0};
  vec2f w0 = warped(p0);
  // The height of the row's points over the water, per meter of depth
  const float rise = s.sinPitch + (s.cy - (a.screenY + 0.5f)) * invFocal * s.cosPitch, eyeUp = s.eye.y - s.waterLevel;
  // The noises at a point, and the patch of color there
  struct Place { int n1, n2, patch; };
  auto placeOf = [&](const vec2f &p, float depth) {
    const int n1 = g.noiseAt(p.x * PATCH_FINE, p.y * PATCH_FINE);
    const int n2 = g.noiseAt(p.x * PATCH_MIDDLE + 9, p.y * PATCH_MIDDLE);
    const int n3 = g.noiseAt(p.x * PATCH_COARSE, p.y * PATCH_COARSE + 7);
    return Place{n1, n2, patchOf(n1, n2, n3, eyeUp + rise * depth)};
  };
  Place place0 = placeOf(p0, depth0);

  while (a.n > 0) {
    const int run = depth0 < NEAR_RUN ? 2 * RUN : RUN;
    const int k = std::min(a.n, run - (a.screenX & (run - 1)));
    const float perPixel = k == RUN ? 1.0f / RUN : k == 2 * RUN ? 0.5f / RUN : 1.0f / k;
    // Where the run begins and ends, on the ground and in the warped map
    side += k * invFocal;
    const vec2f ray1 = ahead + s.right * side;
    const float depth1 = depthOf(a.z + a.dz * k);
    const vec2f p1 = {s.eye.x + ray1.x * depth1, s.eye.z + ray1.y * depth1}, w1 = warped(p1);
    const float depth = 0.5f * (depth0 + depth1), invDepth = 1.0f / depth;
    const float light = a.r * ONE, steep = a.g * ONE, sand = a.b * ONE;

    // Its patches of color, how tall it is, and where it ends
    const Place place1 = placeOf(p1, depth1);
    const int n1 = place0.n1, n2 = place0.n2, patch = place0.patch;
    const int dPatch = (int)((place1.patch - patch) * perPixel * 256.0f);
    float tall = 0.2f + (0.55f / 255) * n1 + (0.5f / 255) * n2;
    // Sand shows up to a height that rises with the sandiness, so the tallest
    // blades go last; 24.8, and its step per pixel
    int32_t sandTop = 0, dSandTop = 0;
    const bool sandy = (a.b | a.db) != 0;
    if (sandy) {
      auto top = [](float sand, int n) { return (sand - 0.10f - (0.3f / 255) * (n - 128)) * (675.0f * 256.0f); };
      const float top0 = top(sand, n1), top1 = top(sand + (a.db * k) * ONE, place1.n1);
      sandTop = (int32_t)top0, dSandTop = (int32_t)((top1 - top0) * perPixel);
      tall *= 1.0f - 0.9f * clampf(top0 * (1.0f / (270.0f * 256.0f)), 0, 1);
    }
    const float gust = (g.noiseAt(p0.x * (1 / WIND_CELL) - s.windShift.x, p0.y * (1 / WIND_CELL) - s.windShift.y) - 90) *
                       (WIND_LEAN * HEIGHT / 128);

    // The layers: as many as the grass is high on the screen asks for, and
    // the way on the ground from one to the next higher
    const float pixels = HEIGHT * tall * s.focal * invDepth;
    const int layers = (int)clampf(pixels * s.layersPerPixel + 2.0f, 2.0f, (float)s.layersMax);
    const float invLayers = INVERSE.of[layers];
    const float invSteep = std::fmin(20.0f, (1.0f - steep) / std::fmax(0.02f, steep));
    const float back = -HEIGHT * tall * invSteep * invLevel * UNITS * invLayers;
    const float lean = -gust * tall * UNITS * invLayers;
    const uint32_t bu = (uint32_t)(int32_t)(clampf(ray.x * back, -6e7f, 6e7f) + lean * s.windDir.x) << FINE;
    const uint32_t bv = (uint32_t)(int32_t)(clampf(ray.y * back, -6e7f, 6e7f) + lean * s.windDir.y) << FINE;
    const int32_t step = (int32_t)(255 * 256 * invLayers);  // of height, 256 per unit of the map
    const uint32_t halfU = (uint32_t)((int32_t)bu >> 1), halfV = (uint32_t)((int32_t)bv >> 1);
    const bool close = layers > 9;
    const int above = close && !known ? 2 + (layers >> 3) : 2;  // the start over the pair before's hit
    // Where few layers would show as lines, they are jittered
    const int jitter = (int)(256 * clampf(1.4f - pixels * 0.04f, 0.0f, 0.9f));

    // The map: its level by the size of a pixel (log2 by the exponent,
    // linear in between, 8 bits of fraction)
    const float texels = depth * invFocal * (N / TILE) * 1.32f;
    int32_t bits;
    std::memcpy(&bits, &texels, sizeof(bits));
    const int lod = std::max(0, std::min((MIPS - 1) * 256 - 1, (int)(bits >> 15) - 127 * 256));
    const float fu = w0.x * (1 / TILE), fv = w0.y * (1 / TILE);
    uint32_t u = (uint32_t)(int32_t)((fu - (float)(int)fu) * (UNITS * TILE)) << FINE;
    uint32_t v = (uint32_t)(int32_t)((fv - (float)(int)fv) * (UNITS * TILE)) << FINE;
    const uint32_t du = (uint32_t)(int32_t)((w1.x - w0.x) * UNITS * perPixel) << FINE;
    const uint32_t dv = (uint32_t)(int32_t)((w1.y - w0.y) * UNITS * perPixel) << FINE;

    // The ramps
    const float hx = depth * s.invHaze;  // as Frame::haze()
    const int haze = (int)((1.0f - 1.0f / (1.0f + hx + 0.5f * hx * hx)) * ((HAZES - 1) * 256));
    const int lit = (int)(clampf(light, 0, 1) * ((LIGHTS - 1) * 256));
    auto rampOf = [&](int l, int h) { return std::min((lit + l) >> 8, LIGHTS - 1) * HAZES + std::min((haze + h) >> 8, HAZES - 1); };
    // Far out the blades are too fine to tell apart: less contrast
    const int contrast = (int)(256 * clampf(1.0f - (depth - 25.0f) * (1.0f / 120.0f), 0.25f, 1.0f));

    // All that depends on the dither, which has two values along a row
    struct {
      const uint8_t *map;
      const uint16_t *ramp, *sand;
      int shift;              // position to texel
      uint32_t du, dv;        // the jitter
      int32_t dh;
      int by, tint, shade;    // the dither, and what is added to the two
    } two[2];
    for (int i = 0; i < 2; i++) {
      auto &q = two[i];
      const int by = dither[i], mip = (lod + by) >> 8, r = rampOf(by + 32, 224 - by);
      const int j = (by * jitter) >> 8;  // of a layer, x 256
      q.map = g.map_[mip];
      q.shift = 32 - LOG2N + mip;
      q.ramp = g.ramps_ + r * RAMP, q.sand = g.sands_ + r * SANDS;
      q.du = (uint32_t)(((int32_t)bu >> 8) * j), q.dv = (uint32_t)(((int32_t)bv >> 8) * j), q.dh = (j * step) >> 8;
      q.by = by, q.tint = patch + by, q.shade = (by >> 1) - 8 * 256;
    }

    int from = layers;
    int width = ((a.screenX + (close ? 0 : a.screenY)) & 1) ? 1 : 2;
    for (int i = 0; i < k;) {
      const int pair = (a.screenX + i + 1) >> 1;
      const auto &q = two[pair & 1];
      const int shift = q.shift, lg = 32 - shift;
      const uint8_t *const map = q.map;
      auto texel = [&](uint32_t x, uint32_t y) -> int { return map[(y >> shift) << lg | x >> shift]; };
      int layer = std::min(layers, std::max(from, (hits[pair] & known) + 1));
      int32_t h = layer * step - q.dh;
      uint32_t x = u + bu * layer - q.du, y = v + bv * layer - q.dv;
      int t = texel(x, y);
      // (ends at layer 0 at the latest, where h <= 0)
      while ((t << 8) < h) {
        layer--, h -= step, x -= bu, y -= bv;
        t = texel(x, y);
      }
      if (close) {
        // Was it met half a layer higher already?
        const int t2 = texel(x + halfU, y + halfV);
        if ((t2 << 8) >= h + (step >> 1)) t = t2, h += step >> 1;
      }
      hits[pair] = (uint8_t)layer;
      from = layer + above;
      // The height at which the blade was met, between this layer and the next
      const int at = std::min((int32_t)(t << 8), h + step) >> 8;
      uint16_t color;
      if (sandy && (at << 8) < sandTop + dSandTop * i) {
        // From dry to wet, the edge of each step uneven
        const int wet = (((a.b + a.db * i) >> 16) - (int)(SAND_ALL * 255) + (t & 7) * 2) >> 4;
        color = q.sand[(wet < 0 ? 0 : wet > WETS - 1 ? WETS - 1 : wet) * GRAINS + (t & 7)];
      } else {
        const int shade = (((at * 23 + q.shade) * contrast) >> 16) + 10;  // 2..25
        color = q.ramp[(((t & 7) * BLADE_TINT + q.tint + ((dPatch * i) >> 8)) >> 8) * SHADES + shade];
      }
      out[i] = color;
      if (width == 2 && i + 1 < k) out[i + 1] = color;
      i += width;
      u += du * width, v += dv * width;
      width = 2;
    }
    out += k;
    a.advance(k);
    ray = ray1, depth0 = depth1, p0 = p1, w0 = w1, place0 = place1;
  }
}

}  // namespace grassland3d
