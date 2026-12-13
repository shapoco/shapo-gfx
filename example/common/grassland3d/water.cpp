#include "water.hpp"

#include <algorithm>

#include "grass.hpp"
#include "sky.hpp"

namespace grassland3d {

namespace {

const float RADII[8] = {0.7f, 2.0f, 6.0f, 18.0f, 60.0f, 200.0f, 700.0f, 2500.0f};
constexpr colorf DEEP = {0.055f, 0.22f, 0.29f, 1};  // the water's own color

// The waves: the shortest, the ratio from one to the next, the peak slope of
// each (that is how rough the water is) and how far their directions fan out
// around the wind's
constexpr float WAVE_SHORTEST = 0.20f, WAVE_RATIO = 1.37f;  // meters
constexpr float WAVE_SLOPE = 0.030f;
constexpr float WAVE_FAN = 1.5f;  // radians to either side
// The wind's patches: meters per texel of their map, and their drift in m/s
constexpr float WIND_CELL = 2.2f;
constexpr vec2f WIND_DRIFT = {1.2f, 0.9f};

constexpr float SLOPE_ONE = 4096.0f;  // a slope of 1 in the shader's units (knots carry 16 of them)
constexpr int16_t NO_ISLAND = -30000;  // Slot::shore where there is one stretch of land
constexpr int32_t GLINT_REACH = 256;  // where glint_ ends, in slope units

// The share of the mirrored sky in the water seen at an elevation below the
// horizon (0 = grazing): a mirror at grazing angles, mostly the water's own
// color looking down
float reflectance(float el) {
  const float c = 1.0f - std::sin(el);
  return 0.07f + 0.93f * c * c * c * c;
}

inline uint32_t spread565(uint32_t c) { return (c | (c << 16)) & 0x07E0F81Fu; }
// a to b by k / 32
inline uint16_t mix565(uint16_t a, uint16_t b, uint32_t k) {
  const uint32_t x = spread565(a), y = spread565(b);
  const uint32_t m = (x + (((y - x) * k) >> 5)) & 0x07E0F81Fu;
  return (uint16_t)(m | (m >> 16));
}
uint16_t pack565(const colorf &c) {
  return g2::bswap16(g2::packRgb565Swapped(clampf(c.r, 0, 1), clampf(c.g, 0, 1), clampf(c.b, 0, 1)));
}

// Cycles to a phase where 2^32 is a whole one
inline uint32_t phaseOf(float cycles) {
  const float frac = cycles - (float)(int32_t)cycles;  // -1..1
  return (uint32_t)(int32_t)(frac * 16777216.0f) << 8;
}

// The grid of what is left of the sun under the clouds, for the bottom: a
// point per 4 cells and LIT_ROWS rows
constexpr int LIT_ROWS = 8;
inline int litColumns(int cells) { return cells / 4 + 2; }

// A map of (1 << LOG2) texels a side at (u, v), 2^32 = the whole map, bilinear, x 256
template <int LOG2>
inline int32_t sampleMap(const uint8_t *map, uint32_t u, uint32_t v) {
  constexpr uint32_t MASK = (1u << LOG2) - 1;
  const uint32_t x0 = u >> (32 - LOG2), y0 = v >> (32 - LOG2);
  const uint32_t x1 = (x0 + 1) & MASK;
  const uint8_t *r0 = map + (y0 << LOG2), *r1 = map + (((y0 + 1) & MASK) << LOG2);
  const int32_t fx = (u >> (24 - LOG2)) & 255, fy = (v >> (24 - LOG2)) & 255;
  const int32_t a = r0[x0] * 256 + (r0[x1] - r0[x0]) * fx;
  const int32_t b = r1[x0] * 256 + (r1[x1] - r1[x0]) * fx;
  return a + (((b - a) * fy) >> 8);
}

}  // namespace

bool Water::init(Pool &pool, int width, int height, const Frame &f) {
  width_ = width;
  height_ = height;
  cells_ = width / CELL + 2;
  wind_ = pool.array<uint8_t>(64 * 64);
  depth_ = pool.array<uint8_t>((size_t)MAP_N * MAP_N);
  ramps_ = pool.array<uint16_t>((size_t)3 * HAZES * RAMP);
  plateVerts_ = pool.array<g3::Vertex>((size_t)(1 + RINGS * SEG));
  plateIdx_ = pool.array<uint16_t>((size_t)(SEG * 3 + (RINGS - 1) * SEG * 6));
  if (!wind_ || !depth_ || !ramps_ || !plateVerts_ || !plateIdx_) return false;
  const colorf plain = lerp(DEEP, Sky::rowColor(0.25f), 0.6f);  // without custom shaders
  for (int i = 0; i < 2; i++) {
    Slot &s = slots_[i];
    s.water = this;
    s.rows = pool.array<Row>((size_t)height);
    int16_t *rows = pool.array<int16_t>((size_t)cells_ * 4);
    uint16_t *colors = pool.array<uint16_t>((size_t)cells_ * 3);
    s.lit = pool.array<uint8_t>((size_t)(height / LIT_ROWS + 1) * litColumns(cells_));
    if (!s.rows || !rows || !colors || !s.lit) return false;
    s.hill[0] = rows, s.hill[1] = rows + cells_, s.tree = rows + cells_ * 2, s.shore = rows + cells_ * 3;
    s.hillColor[0] = colors, s.hillColor[1] = colors + cells_, s.treeColor = colors + cells_ * 2;
    s.sunColor = pack565({1.0f, 0.97f, 0.88f, 1});
    shader_[i] = {nullptr, shade, &s};
    mat_[i] = {plain, plain, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0, &shader_[i]};
  }

  // The waves: their speed is that of waves on deep water
  Rng rng(77);
  float len = WAVE_SHORTEST;
  const float wind = std::atan2(0.6f, 0.8f);
  for (int i = 0; i < WAVES; i++) {
    const float a = wind + rng.range(-WAVE_FAN, WAVE_FAN);
    const float l = len * rng.range(0.92f, 1.08f);
    const float dx = std::cos(a), dz = std::sin(a);
    waves_[i] = {dx / l, dz / l, std::sqrt(9.8f / (2 * PI * l)), dx, dz};
    phase_[i] = rng.uniform();
    len *= WAVE_RATIO;
  }
  // Their profile: crests narrower than the troughs, the slope of exp(cos)
  for (int i = 0; i < 256; i++) {
    const float a = i * (2 * PI / 256);
    profile_[i] = -std::sin(a) * std::exp(0.8f * (std::cos(a) - 0.45f));
  }
  for (int i = 0; i < 256; i++) {
    const float d = i / 255.0f;
    glint_[i] = (uint8_t)(32.0f * std::exp(-5.0f * d * d) * (1.0f - d) + 0.3f);
  }
  // The wind: three octaves of tileable noise
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 64; x++) {
      float v = 0, amp = 0.5f;
      for (int period = 8, o = 0; o < 3; o++, period *= 2, amp *= 0.5f) {
        const float u = (float)(x * period) / 64, w = (float)(y * period) / 64;
        const int x0 = (int)u, y0 = (int)w, x1 = (x0 + 1) % period, y1 = (y0 + 1) % period;
        const float fx = smoothstep(0, 1, u - x0), fy = smoothstep(0, 1, w - y0);
        const uint32_t seed = 900u + (uint32_t)o;
        v += amp * lerp(lerp(hash01(x0, y0, seed), hash01(x1, y0, seed), fx),
                        lerp(hash01(x0, y1, seed), hash01(x1, y1, seed), fx), fy);
      }
      wind_[y * 64 + x] = (uint8_t)(255.0f * smoothstep(0.25f, 0.62f, v));
    }
  }
  // The depths
  for (int z = 0; z < MAP_N; z++) {
    for (int x = 0; x < MAP_N; x++) {
      const float d = f.waterLevel - World::heightAt((x - MAP_N / 2) * MAP_CELL, (z - MAP_N / 2) * MAP_CELL);
      depth_[z * MAP_N + x] = (uint8_t)clampf((d + 0.5f) * 100.0f + 0.5f, 0, 255);
    }
  }
  // The ramps: the sky as a rough surface mirrors it (from a little higher
  // up), over the water's own color or over the sand seen through a little of
  // it, hazed. The sand is lit like the beach beside it
  deepColor_ = pack565(DEEP);
  const colorf light = f.shade({1, 1, 1, 1}, {0, 1, 0}, 0);
  const colorf sand = {SAND_WET.r * light.r * 0.94f, SAND_WET.g * light.g * 1.04f, SAND_WET.b * light.b * 1.06f, 1};
  for (int i = 0; i < RAMP; i++) {
    const float el = i * (PI / 2) / RAMP, share = reflectance(el);
    fresnel_[i] = (uint8_t)(share * 32.0f + 0.5f);
    const colorf sky = Sky::rowColor(el * 1.3f);
    for (int h = 0; h < HAZES; h++) {
      const float haze = (float)h / (HAZES - 1);
      ramps_[h * RAMP + i] = pack565(lerp(lerp(DEEP, sky, share), f.hazeColor, haze));
      ramps_[(2 * HAZES + h) * RAMP + i] = g2::bswap16(ramps_[h * RAMP + i]);
      ramps_[(HAZES + h) * RAMP + i] = pack565(lerp(lerp(sand, sky, share), f.hazeColor, haze));
    }
  }
  return true;
}

float Water::depthAt(float x, float z) const {
  constexpr float TO_MAP = 1.0f / (MAP_N * MAP_CELL);
  return (float)sampleMap<8>(depth_, phaseOf(x * TO_MAP + 0.5f), phaseOf(z * TO_MAP + 0.5f)) / 25600.0f - 0.5f;
}

void Water::update(const Frame &f, const World &world, float sun, int slot) {
  Slot &s = slots_[slot];
  s.sunGain = (int)(clampf(sun, 0, 1) * 32.0f + 0.5f);
  for (int i = 0; i < WAVES; i++) {
    phase_[i] += waves_[i].speed * f.dt;
    phase_[i] -= (float)(int)phase_[i];
  }
  int first, end;
  updateLand(f, world, s, first, end);
  inView_ = first < end;
  if (inView_) updateRows(f, s, first, end);
}

void Water::updateRows(const Frame &f, Slot &s, int firstRow, int endRow) {
  const Camera &cam = f.cam;
  const float fy = (height_ * 0.5f) / std::tan(cam.fovY * 0.5f);
  const float above = std::fmax(0.05f, cam.eye.y - f.waterLevel);
  const float sp = std::sin(cam.pitch), cp = std::cos(cam.pitch);
  const vec2f fwd = {-std::sin(cam.yaw), -std::cos(cam.yaw)}, rt = {cam.right.x, cam.right.z};
  const float halfW = width_ * 0.5f - 0.5f;
  s.rowsPerSlope = (int32_t)(2.0f * fy * 16.0f * 4096.0f / (16.0f * SLOPE_ONE));

  // The waves as this camera sees them: the slopes along the view and
  // sideways by phase, the phase under the eye, and its change per meter
  // ahead and to the right
  float at[WAVES], ahead[WAVES], side[WAVES];
  for (int i = 0; i < WAVES; i++) {
    const Wave &w = waves_[i];
    const float along = (w.dx * fwd.x + w.dz * fwd.y) * (WAVE_SLOPE * SLOPE_ONE);
    const float across = (w.dx * rt.x + w.dz * rt.y) * (WAVE_SLOPE * SLOPE_ONE);
    uint32_t *t = s.table[i];
    for (int p = 0; p < 256; p++) {
      t[p] = ((uint32_t)(int32_t)(along * profile_[p]) << 16) + (uint32_t)(int32_t)(across * profile_[p]);
    }
    const float c = cam.eye.x * w.kx + cam.eye.z * w.kz;
    at[i] = c - (float)(int)c - phase_[i];
    ahead[i] = fwd.x * w.kx + fwd.y * w.kz;
    side[i] = rt.x * w.kx + rt.y * w.kz;
  }

  constexpr float TO_MAP = 1.0f / (MAP_N * MAP_CELL), TO_WIND = 1.0f / (64 * WIND_CELL);
  const float perOctave = 1.0f / std::log(WAVE_RATIO);
  const vec2f drift = {WIND_DRIFT.x * f.t * TO_WIND, WIND_DRIFT.y * f.t * TO_WIND};
  const vec2f windShift = {drift.x - (float)(int)drift.x, drift.y - (float)(int)drift.y};
  for (int y = 0; y < height_; y++) {
    Row &r = s.rows[y];
    // The ray through the row, 1 m deep in the view
    const float up = (height_ * 0.5f - (y + 0.5f)) / fy;
    const float dy = sp + cp * up;
    r.water = dy < -0.002f;
    if (!r.water) {
      r.deep = ramps_ + (HAZES - 1) * RAMP;
      continue;
    }
    const float depth = above / -dy;                 // in the view
    const float dist = depth * (cp - sp * up);       // ahead, level
    const float perPixel = depth / fy;               // meters, sideways
    const float below = dy - cp / fy;                // the next row's ray
    const float perRow = dist - above / -below * (cp - sp * (up - 1.0f / fy));
    const float left = -perPixel * halfW;            // column 0
    const float haze = f.haze(dist);
    const int h = (int)(haze * (HAZES - 1) + 0.5f);
    r.deep = ramps_ + h * RAMP;
    r.base = (int32_t)(std::atan2(above, dist) * (RAMP * 256 / (PI / 2)));
    if (y < firstRow || y >= endRow) {
      // No water was found there: in case there is some, one color
      r.water = false;
      r.deep += r.base >> 8;
      continue;
    }
    r.shallow = r.deep + HAZES * RAMP;
    r.land = dist < 400.0f;
    // The waves from the finest the row resolves (9 pixels a cycle sideways,
    // 2 rows ahead) up, the first and the last ones faded
    const float finest = std::fmax(perPixel * 9.0f, perRow * 2.1f);
    const float first = std::fmax(-1.5f, std::log(finest * (1.0f / WAVE_SHORTEST)) * perOctave);
    int n = 0;
    for (int i = std::max(0, (int)std::ceil(first)); i < WAVES && n < ACTIVE; i++) {
      const float k = (float)i - first;
      const int w = (int)(16.0f * clampf(k * 0.5f, 0, 1) * clampf((ACTIVE - k) * 0.5f, 0, 1) + 0.5f);
      if (w == 0) continue;
      r.wave[n] = (uint8_t)i;
      r.weight[n] = (uint8_t)w;
      r.phase[n] = phaseOf(at[i] + ahead[i] * dist + side[i] * left);
      r.step[n] = phaseOf(side[i] * perPixel);
      n++;
    }
    r.count = (uint8_t)n;
    // The maps of the wind and of the depth
    const float x0 = cam.eye.x + fwd.x * dist + rt.x * left;
    const float z0 = cam.eye.z + fwd.y * dist + rt.y * left;
    const float dx = rt.x * perPixel * CELL;
    const float dz = rt.y * perPixel * CELL;
    r.windU = phaseOf(x0 * TO_WIND - windShift.x), r.windV = phaseOf(z0 * TO_WIND - windShift.y);
    r.windDu = phaseOf(dx * TO_WIND), r.windDv = phaseOf(dz * TO_WIND);
    r.calm = (int16_t)(256.0f * clampf((6.0f * WIND_CELL / std::fmax(perRow, perPixel * CELL) - 1.0f) / 3.0f, 0, 1));
    r.mapU = phaseOf(x0 * TO_MAP + 0.5f), r.mapV = phaseOf(z0 * TO_MAP + 0.5f);
    r.mapDu = phaseOf(dx * TO_MAP), r.mapDv = phaseOf(dz * TO_MAP);
    if (y % LIT_ROWS == 0 || y == firstRow) {
      uint8_t *const lit = s.lit + (y / LIT_ROWS) * litColumns(cells_);
      for (int c = 0; c < litColumns(cells_); c++) {
        lit[c] = (uint8_t)(255.0f - 100.0f * World::cloudShadow(x0 + dx * (c * 4), z0 + dz * (c * 4), f.windPhase));
      }
    }
#if GRASSLAND3D_WATER_DETAIL >= 2
    // The slope that mirrors the sun: its normal halves the angle between the
    // sun and the eye. Taken at both ends of the row, linear in between
    auto mirror = [&](float right, float &along, float &across) {
      const vec3f d = cam.forward + cam.right * right + cam.up * up;
      const vec3f n2 = f.sunDir - d * (1.0f / std::sqrt(1.0f + right * right + up * up));
      const float q = -1.0f / n2.y;
      along = (n2.x * fwd.x + n2.z * fwd.y) * q;
      across = (n2.x * rt.x + n2.z * rt.y) * q;
    };
    float along0, across0, along1, across1;
    const float edge = width_ * 0.5f / fy;
    mirror(-edge, along0, across0);
    mirror(edge, along1, across1);
    r.sunSide = (int32_t)(across0 * SLOPE_ONE * 256.0f);
    r.sunSideStep = (int32_t)((across1 - across0) * SLOPE_ONE * 256.0f / width_);
    r.sunAlong = (int32_t)((along0 + along1) * 0.5f * SLOPE_ONE);
#endif
  }
}

// The silhouettes of what the surface mirrors. The mirror image of a point
// of height h over the water is the point h under it, whatever part of the
// water shows it, so the land's image reaches down to one row per column.
// The march over the ground also tells the rows water shows on
void Water::updateLand(const Frame &f, const World &world, Slot &s, int &firstRow, int &endRow) {
  const Camera &cam = f.cam;
  const float fy = (height_ * 0.5f) / std::tan(cam.fovY * 0.5f);
  const float above = std::fmax(0.05f, cam.eye.y - f.waterLevel);
  const float sp = std::sin(cam.pitch), cp = std::cos(cam.pitch);
  const vec2f fwd = {-std::sin(cam.yaw), -std::cos(cam.yaw)}, rt = {cam.right.x, cam.right.z};
  // The row (in 1/16) of a point some meters ahead and over the eye
  auto rowOf = [&](float dist, float up) {
    const float y = height_ * 0.5f - (up * cp - dist * sp) / (dist * cp + up * sp) * fy;
    return (int16_t)clampf(y * 16.0f, -30000, 30000);
  };
  int16_t nearest = -30000, farthest = 30000;  // the rows (1/16) of the water met
  const int16_t horizon = (int16_t)clampf((height_ * 0.5f + fy * sp / cp) * 16.0f, -30000, 30000);
  // Every other cell's edge; those between take the middle
  constexpr float STEP = 1.16f;
  // From 2 m ahead, or from nearer when the bottom of the picture shows that
  const float down = sp - cp * height_ * 0.5f / fy;
  const float bottom = down < 0 ? above / -down * (cp + sp * height_ * 0.5f / fy) : 2.0f;
  float start = 2.0f;
  while (start > bottom && start > 0.5f) start /= STEP;
  for (int c = 0; c < cells_; c += 2) {
    // March over the ground of the mesh: the land after the first water (what
    // is before it is on this side), then the land after the next
    const float right = (c * CELL - width_ * 0.5f) / (fy * cp);
    const float hx = fwd.x + rt.x * right, hz = fwd.y + rt.y * right;
    int run = -1;
    bool wet = false;
    float prev = 0, prevDist = start, wetFrom = 0, wetTo = 0;
    struct { int16_t row; float dist, rise, up; } top[2] = {{horizon, 0, 0, 0}, {horizon, 0, 0, 0}};
    s.shore[c] = NO_ISLAND;
    for (float d = start; d < 400.0f; d *= STEP) {
      const float g = f.groundAt(cam.eye.x + hx * d, cam.eye.z + hz * d) - f.waterLevel;
      if (g < 0) {
        wet = true;
        if (wetFrom == 0) wetFrom = prevDist;
        wetTo = d * STEP;
      } else {
        if (wet && run < 1) {
          if (++run == 0) s.shore[c] = rowOf(d, -above);
        }
        wet = false;
        if (run >= 0) {
          const int16_t row = rowOf(d, -above - g);
          if (row > top[run].row) top[run] = {row, d, (g - prev) / (d - prevDist), g};
        }
      }
      prev = g;
      prevDist = d;
    }
    if (wetFrom > 0) {
      nearest = std::max(nearest, wetFrom > start ? rowOf(wetFrom, -above) : (int16_t)30000);
      farthest = std::min(farthest, wetTo > 400.0f ? horizon : rowOf(wetTo, -above));
    }
#if GRASSLAND3D_WATER_DETAIL >= 1
    for (int k = 0; k < 2; k++) {
      s.hill[k][c] = top[k].row;
      if (top[k].dist == 0) {
        s.hillColor[k][c] = pack565(f.hazeColor);
        continue;
      }
      // Grass, lit by its slope along the view
      const float q = 1.0f / std::sqrt(1.0f + top[k].rise * top[k].rise);
      const vec3f n = {-fwd.x * top[k].rise * q, q, -fwd.y * top[k].rise * q};
      const vec3f p = {cam.eye.x + hx * top[k].dist, f.waterLevel + top[k].up, cam.eye.z + hz * top[k].dist};
      const float cover = World::cloudShadow(p.x, p.z, f.windPhase);
      const colorf grass = Grass::averageColor(f, n, cover, 0, Grass::patchAt(f, p));
      s.hillColor[k][c] = pack565(lerp(grass, f.hazeColor, f.haze(top[k].dist * 1.2f)));
    }
    if (run < 1) {
      // One stretch of land: in front of it and, for want of water, behind
      s.hill[1][c] = s.hill[0][c];
      s.hillColor[1][c] = s.hillColor[0][c];
      s.shore[c] = NO_ISLAND;
    }
#endif
  }
  firstRow = std::max(0, farthest / 16 - 4);
  endRow = std::min(height_, nearest / 16 + 5);
#if GRASSLAND3D_WATER_DETAIL >= 1
  if (firstRow >= endRow) return;
  for (int c = 1; c < cells_; c += 2) {
    // (Nothing in the middle of an island and open water: the one or the other)
    int b = c + 1 < cells_ ? c + 1 : c - 1;
    if ((s.shore[c - 1] == NO_ISLAND) != (s.shore[b] == NO_ISLAND)) b = c - 1;
    for (int k = 0; k < 2; k++) {
      s.hill[k][c] = (int16_t)((s.hill[k][c - 1] + s.hill[k][b]) >> 1);
      s.hillColor[k][c] = mix565(s.hillColor[k][c - 1], s.hillColor[k][b], 16);
    }
    s.shore[c] = (int16_t)((s.shore[c - 1] + s.shore[b]) >> 1);
  }
  for (int c = 0; c < cells_; c++) {
    s.tree[c] = s.hill[1][c];
    s.treeColor[c] = 0;
  }
  // The trees beyond water, as the tops of their crowns
  for (int i = 0; i < world.treeCount(); i++) {
    const Tree &t = world.tree(i);
    const float dx = t.pos.x - cam.eye.x, dz = t.pos.z - cam.eye.z;
    const float ahead = dx * fwd.x + dz * fwd.y, side = dx * rt.x + dz * rt.y;
    if (ahead < 10.0f || ahead > 350.0f) continue;
    const float R = 2.3f * t.scale, H = (t.shrub ? 2.2f : 6.9f) * t.scale;
    const float perMeter = fy / (ahead * cp);
    const int c0 = std::max(0, (int)std::ceil(((side - R) * perMeter + width_ * 0.5f) / CELL));
    const int c1 = std::min(cells_ - 1, (int)std::floor(((side + R) * perMeter + width_ * 0.5f) / CELL));
    if (c0 > c1) continue;
    bool over = false;
    for (int k = 1; k < 12 && !over; k++) over = depthAt(cam.eye.x + dx * k / 12, cam.eye.z + dz * k / 12) > 0;
    if (!over) continue;
    const uint16_t color = pack565(f.shade({0.10f, 0.26f, 0.07f, 1}, {0, 1, 0}, ahead));
    for (int c = c0; c <= c1; c++) {
      const float q = ((c * CELL - width_ * 0.5f) / perMeter - side) / R;
      const float top = t.pos.y - f.waterLevel + H - R * (1.0f - std::sqrt(std::fmax(0.0f, 1.0f - q * q)));
      const int16_t row = rowOf(ahead, -above - top);
      if (row <= s.tree[c]) continue;
      s.tree[c] = row;
      s.treeColor[c] = color;
    }
  }
  // The cells beside a crown slope up to it in its color
  for (int c = cells_ - 2; c >= 0; c--) {
    if (s.treeColor[c] == 0) s.treeColor[c] = s.treeColor[c + 1];
  }
#else
  (void)world;
#endif
}

// The surface at the edge of a cell
struct Water::Knot {
  int32_t along, across;  // the slope, 16 x slope units
  int32_t place;          // on the ramp, 24.8
  int32_t sand;           // the share of the bottom, 0..32, 24.8
};

void Water::shade(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Slot &s = *(const Slot *)a.user;
  const Water &w = *s.water;
  const Row &r = s.rows[a.screenY];
  if (a.format != g3::PixelFormat::RGB565_SWAPPED) return;
  uint16_t *const out = (uint16_t *)a.row + a.x - a.screenX;  // by column of the screen
  const int end = a.screenX + a.n;
  const uint16_t *const deep = r.deep;
  if (!r.water) {
    const uint16_t c = g2::bswap16(deep[0]);
    for (int x = a.screenX; x < end; x++) out[x] = c;
    return;
  }

  const uint8_t *const lit = s.lit + (a.screenY / LIT_ROWS) * litColumns(w.cells_);
  // The fade of the bottom is slow: its steps are broken up
  const int32_t dither[2] = {a.screenY & 1 ? 224 : 32, a.screenY & 1 ? 96 : 160};
  // Every other cell's edge: the strength of the waves by the wind, x 256
  // (0.2 to 1.45), and the share of the bottom
  auto groundAt = [&](int e, int32_t &wind, int32_t &sand) {
    const uint32_t c = (uint32_t)e * 2;
    const int32_t p = sampleMap<6>(w.wind_, r.windU + r.windDu * c, r.windV + r.windDv * c);
    wind = ((((32768 * (256 - r.calm) + p * r.calm) >> 8) * 5 / 4) + 13107) >> 8;
    const int32_t d = sampleMap<8>(w.depth_, r.mapU + r.mapDu * c, r.mapV + r.mapDv * c);
    sand = 0;
    constexpr int32_t ZERO = 50 * 256, ONE = 100 * 256;
    if (d < ZERO + ONE) {
      // It fades as (1 - d)^3, d in meters
      const int32_t q = d < ZERO ? 256 : 256 - (d - ZERO) / 100;
      sand = 30 * lit[e >> 1] * ((q * q >> 8) * q >> 8) >> 8;
      if (sand < 160) sand = 0;
    }
  };
  int edge = -2;
  int32_t wind0 = 0, wind1 = 0, sand0 = 0, sand1 = 0;
  auto knotAt = [&](int c) {
    Knot k;
    // The waves; the three longest bend the crests of the others
    uint32_t sum = 0;
    const uint32_t x = (uint32_t)c * CELL;
    int i = r.count - 1;
    for (const int e = r.count > 3 ? r.count - 3 : 0; i >= e; i--) {
      sum += s.table[r.wave[i]][(r.phase[i] + r.step[i] * x) >> 24] * r.weight[i];
    }
    int32_t lo = (int16_t)sum;
    const uint32_t bend = (uint32_t)(((int32_t)(sum - (uint32_t)lo) >> 16) + lo) << 18;
    for (; i >= 0; i--) {
      sum += s.table[r.wave[i]][(r.phase[i] + bend + r.step[i] * x) >> 24] * r.weight[i];
    }
    lo = (int16_t)sum;
    if (c >> 1 != edge) {
      if (c >> 1 == edge + 1) wind0 = wind1, sand0 = sand1;
      else groundAt(c >> 1, wind0, sand0);
      edge = c >> 1;
      groundAt(edge + 1, wind1, sand1);
    }
    const int32_t wind = c & 1 ? (wind0 + wind1) >> 1 : wind0;
    k.sand = c & 1 ? (sand0 + sand1) >> 1 : sand0;
    // The shallows calm the waves
    const int32_t g = (wind * (256 - (k.sand >> 6))) >> 8;
    k.along = (((int32_t)(sum - (uint32_t)lo) >> 16) * g) >> 8;
    k.across = (lo * g) >> 8;
    // On the ramp: between what the slope does to the Fresnel share (once)
    // and to the mirrored ray (twice). Where the wind roughens the water the
    // faces that show lean towards the viewer and mirror more of the zenith
    constexpr int32_t PER_SLOPE = (int32_t)(1.5f * RAMP * 256 / (PI / 2) * 256 / (16 * SLOPE_ONE));
    k.place = r.base + ((k.along * PER_SLOPE) >> 8) + (wind - 207) * 6;
    return k;
  };

  int c = a.screenX / CELL;
  Knot k0 = knotAt(c);
  for (int x = a.screenX; x < end; c++) {
    const Knot k1 = knotAt(c + 1);
    const int in = x - c * CELL, stop = std::min(end, (c + 1) * CELL);
    const int32_t step = (k1.place - k0.place) / CELL;
    int32_t place = k0.place + step * in;
    // Is there any land or sun in this cell? The slopes are linear over it,
    // so its edges tell
    bool land = false, sun = false;
    int32_t hill = 0, dHill = 0, tree = 0, dTree = 0, row = 0, dRow = 0;
    const uint16_t *hillColor = nullptr;
#if GRASSLAND3D_WATER_DETAIL >= 1
    if (r.land) {
      const int32_t y = a.screenY * 16;
      const int which = y > s.shore[c] && s.hill[0][c] > s.hill[1][c] ? 0 : 1;
      const int16_t *const h = s.hill[which] + c, *const t = s.tree + c;
      // A slope turns the mirrored ray by twice its angle: rows (1/16)
      const int32_t y0 = y + ((k0.along * s.rowsPerSlope) >> 12), y1 = y + ((k1.along * s.rowsPerSlope) >> 12);
      if (std::min(y0, y1) < std::max(std::max(h[0], h[1]), std::max(t[0], t[1]))) {
        land = true;
        hillColor = s.hillColor[which] + c;
        dHill = (h[1] - h[0]) * (256 / CELL), hill = h[0] * 256 + dHill * in;
        dTree = (t[1] - t[0]) * (256 / CELL), tree = t[0] * 256 + dTree * in;
        dRow = (y1 - y0) / CELL, row = y0 + dRow * in;
      }
    }
#endif
    int32_t along = 0, dAlong = 0, across = 0, dAcross = 0;
#if GRASSLAND3D_WATER_DETAIL >= 2
    {
      const int32_t a0 = (k0.along >> 4) - r.sunAlong, a1 = (k1.along >> 4) - r.sunAlong;
      const int32_t side = (r.sunSide + r.sunSideStep * (c * CELL)) >> 8;
      const int32_t b0 = (k0.across >> 4) - side, b1 = (k1.across >> 4) - side - (r.sunSideStep * CELL >> 8);
      constexpr int32_t R = GLINT_REACH;
      sun = !((a0 > R && a1 > R) || (a0 < -R && a1 < -R) || (b0 > R && b1 > R) || (b0 < -R && b1 < -R));
      if (sun) {
        dAlong = (a1 - a0) / CELL, along = a0 + dAlong * in;
        dAcross = (b1 - b0) / CELL, across = b0 + dAcross * in;
      }
    }
#endif
    const bool onRamp = k0.place >= 0 && k1.place >= 0 && k0.place < RAMP * 256 && k1.place < RAMP * 256;
    const int32_t dSand = (k1.sand - k0.sand) / CELL;
    int32_t sand = k0.sand + dSand * in;
    if (!land && !sun && onRamp) {
      if (k0.sand + k1.sand == 0) {
        const uint16_t *const swapped = deep + 2 * HAZES * RAMP;
        for (; x < stop; x++, place += step) out[x] = swapped[place >> 8];
      } else {
        const uint16_t *const shallow = r.shallow;
        for (; x < stop; x++, place += step, sand += dSand) {
          const int32_t i = place >> 8;
          out[x] = g2::bswap16(mix565(deep[i], shallow[i], (uint32_t)(sand + dither[x & 1]) >> 8));
        }
      }
    } else {
      for (; x < stop; x++, place += step) {
        int32_t i = place >> 8;
        if (i < 0) i = -i >> 1;  // a face turned away: what it hides is about as steep
        if (i > RAMP - 1) i = RAMP - 1;
        uint16_t color = deep[i];
        if (sand >= 256) color = mix565(color, r.shallow[i], (uint32_t)(sand + dither[x & 1]) >> 8);
        sand += dSand;
        if (land) {
          // The edges fade over four rows; land is mirrored with the share
          // the sky would be, over the water's own color
          const int32_t h = ((hill >> 8) - row) >> 1, t = ((tree >> 8) - row) >> 1;
          if (t > 0 && h < 28) {
            color = mix565(color, mix565(w.deepColor_, s.treeColor[c], w.fresnel_[i]), t > 28 ? 28 : t);
          }
          if (h > 0) {
            const uint16_t green = mix565(hillColor[0], hillColor[1], (x & (CELL - 1)) * (32 / CELL));
            color = mix565(color, mix565(w.deepColor_, green, w.fresnel_[i]), h > 28 ? 28 : h);
          }
          hill += dHill, tree += dTree, row += dRow;
        }
        if (sun) {
          const int32_t d2 = (along * along + across * across) >> 8;
          if (d2 < 256) color = mix565(color, s.sunColor, (uint32_t)(w.glint_[d2] * s.sunGain) >> 5);
          along += dAlong, across += dAcross;
        }
        out[x] = g2::bswap16(color);
      }
    }
    k0 = k1;
  }
}

void Water::build(g3::Graphics3D &r, const Frame &f, int slot) {
  if (!inView_) return;
  const Camera &cam = f.cam;
  const vec3f c = {cam.eye.x, f.waterLevel, cam.eye.z};
  plateVerts_[0] = {c, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE};
  for (int ring = 0; ring < RINGS; ring++) {
    for (int s = 0; s < SEG; s++) {
      const float a = s * (2 * PI / SEG);
      plateVerts_[1 + ring * SEG + s] = {c + vec3f{std::sin(a) * RADII[ring], 0, std::cos(a) * RADII[ring]},
                                         {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE};
    }
  }
  // Sectors behind the camera are left out beyond the second ring
  const float cosLimit = cam.cosHalfFovX(2 * PI / SEG + 0.1f);
  int n = 0;
  for (int s = 0; s < SEG; s++) {
    const float am = (s + 0.5f) * (2 * PI / SEG);
    const bool inView = cam.inHorizontalFov(c + vec3f{std::sin(am), 0, std::cos(am)}, cosLimit);
    const uint16_t a = (uint16_t)(1 + s), b = (uint16_t)(1 + (s + 1) % SEG);
    // Counter-clockwise seen from above, where the segments run clockwise
    plateIdx_[n++] = 0; plateIdx_[n++] = a; plateIdx_[n++] = b;
    for (int ring = 0; ring < RINGS - 1; ring++) {
      if (ring >= 1 && !inView) break;
      const uint16_t ia = (uint16_t)(a + ring * SEG), ib = (uint16_t)(b + ring * SEG);
      const uint16_t oa = (uint16_t)(ia + SEG), ob = (uint16_t)(ib + SEG);
      plateIdx_[n++] = ia; plateIdx_[n++] = oa; plateIdx_[n++] = ib;
      plateIdx_[n++] = ib; plateIdx_[n++] = oa; plateIdx_[n++] = ob;
    }
  }
  r.disableParallelLight();
  r.disableEnvironmentLight();
  const g3::VertexBuffer vb = {(uint16_t)(1 + RINGS * SEG), plateVerts_};
  const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, plateIdx_,
                              &mat_[slot]};
  r.putPrimitive(prim);
}

bool Water::sunImage(const Frame &f, float &sx, float &sy, float &strength) const {
  const Camera &cam = f.cam;
  const vec3f m = {f.sunDir.x, -f.sunDir.y, f.sunDir.z};  // the sun mirrored in the surface
  if (m.y >= -1e-4f || cam.eye.y <= f.waterLevel) return false;
  const float t = (f.waterLevel - cam.eye.y) / m.y;
  const vec3f p = cam.eye + m * t;
  if (World::heightAt(p.x, p.z) >= f.waterLevel) return false;  // ground there, not water
  if (!World::lineClear(cam.eye, p, 3.0f)) return false;
  if (!cam.project(p, f.width, f.height, sx, sy)) return false;
  strength = reflectance(std::asin(clampf(f.sunDir.y, 0, 1)));
  return true;
}

}  // namespace grassland3d
