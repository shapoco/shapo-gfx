#include "water.hpp"

#include "sky.hpp"

namespace grassland3d {

namespace {
const float RADII[8] = {0.7f, 2.0f, 6.0f, 18.0f, 60.0f, 200.0f, 700.0f, 2500.0f};
const g3::Material MAT_KEY = {{1, 0, 1, 1}, {1, 0, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
const g3::Material MAT_PLAIN = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                g3::MaterialFlags::VERTEX_COLOR};
constexpr colorf DEEP = {0.05f, 0.20f, 0.28f, 1};  // the water's own color
// The waves: wave vectors (cycles per meter, over the surface) and speeds
// (cycles per second), and how far the gradient rocks, in rows per 480
constexpr float WAVE1_LEN = 1.33f, WAVE2_LEN = 1.11f;  // meters per cycle
constexpr vec2f WAVE1_K = {0.9f / WAVE1_LEN, 0.45f / WAVE1_LEN};
constexpr vec2f WAVE2_K = {-0.5f / WAVE2_LEN, 0.85f / WAVE2_LEN};
constexpr float WAVE1_HZ = 0.4f, WAVE2_HZ = 0.75f;
constexpr float WAVE_ROWS = 30.0f;

// The share of the mirrored sky in the water seen at an elevation below the
// horizon (0 = grazing): a mirror at grazing angles, mostly the water's own
// color looking down
float reflectance(float el) {
  const float c = 1.0f - std::sin(el);
  return 0.18f + 0.82f * c * c * c;
}
}  // namespace

bool Water::init(Pool &pool, int width, int height) {
  width_ = width;
  height_ = height;
  rowBase_ = pool.array<uint16_t>((size_t)height);
  rowColor_[0] = pool.array<uint16_t>((size_t)height);
  rowColor_[1] = pool.array<uint16_t>((size_t)height);
  rowPhase1_ = pool.array<int32_t>((size_t)height);
  rowPhase2_ = pool.array<int32_t>((size_t)height);
  rowAmp_ = pool.array<uint8_t>((size_t)height);
  plateVerts_ = pool.array<g3::Vertex>((size_t)(1 + RINGS * SEG));
  plateIdx_ = pool.array<uint16_t>((size_t)(SEG * 3 + (RINGS - 1) * SEG * 6));
  if (!rowBase_ || !rowColor_[0] || !rowColor_[1] || !rowPhase1_ || !rowPhase2_ || !rowAmp_ || !plateVerts_ || !plateIdx_) {
    return false;
  }
  for (int i = 0; i < 256; i++) sin8_[i] = (int8_t)std::lround(127.0f * std::sin(i * (2 * PI / 256)));
  for (int y = 0; y < height; y++) {
    rowAmp_[y] = 0;
    rowBase_[y] = rowColor_[0][y] = rowColor_[1][y] = 0;
    rowPhase1_[y] = rowPhase2_[y] = 0;
  }
  return true;
}

void Water::update(const Frame &f, int slot) {
  const Camera &cam = f.cam;
  const float fy = (height_ * 0.5f) / std::tan(cam.fovY * 0.5f);
  const float above = std::fmax(0.05f, cam.eye.y - f.waterLevel);
  const vec2f eye = {cam.eye.x, cam.eye.z};
  const float fl = std::sqrt(cam.forward.x * cam.forward.x + cam.forward.z * cam.forward.z);
  const vec2f fwd = fl > 1e-4f ? vec2f{cam.forward.x / fl, cam.forward.z / fl} : vec2f{0, -1};
  const uint16_t haze = g2::packRgb565Swapped(f.hazeColor.r, f.hazeColor.g, f.hazeColor.b);
  // The horizon's row: el = 0 at y = height / 2 - 0.5 + fy tan(pitch); the
  // water lies under it (the eye is above the surface), the scan of fill()
  // starts a row early for safety
  {
    const float yh = height_ * 0.5f - 0.5f + fy * std::tan(clampf(cam.pitch, -1.5f, 1.5f));
    const float first = std::floor(yh) - 1.0f;
    firstRow_[slot] = first <= 0 ? 0 : (first >= (float)height_ ? height_ : (int)first);
  }
  // The gradient and the phases: every other row, alternating; the first
  // call does them all
  const int step = calls_ == 0 ? 1 : 2;
  const int first = calls_ == 0 ? 0 : (int)(calls_ & 1);
  calls_++;
  for (int y = first; y < height_; y += step) {
    const float el = cam.pitch + std::atan((height_ * 0.5f - (y + 0.5f)) / fy);
    if (el >= -0.001f) {
      // Not a water row (the plate ends well under the horizon); the haze
      // in case a key pixel turns up
      rowBase_[y] = haze;
      rowAmp_[y] = 0;
      continue;
    }
    const float em = -el;  // the elevation the surface reflects
    const float dist = above / std::tan(em);
    const float hz = f.haze(dist);
    const float refl = reflectance(em);
    const colorf base = lerp(lerp(DEEP, Sky::rowColor(em), refl), f.hazeColor, hz);
    rowBase_[y] = g2::packRgb565Swapped(base.r, base.g, base.b);
    // The waves fade out towards the horizon, where a row spans a long way
    // and a wave's cycle only a few rows, which would be noise between the
    // rows: the next row down is this much nearer
    const float elNext = -(cam.pitch + std::atan((height_ * 0.5f - (y + 1.5f)) / fy));
    const float perRow = dist - above / std::tan(std::fmax(elNext, 1e-4f));
    const float a1 = smoothstep(2.0f, 8.0f, WAVE1_LEN / perRow), a2 = smoothstep(2.0f, 8.0f, WAVE2_LEN / perRow);
    const float amp = 0.6f * a1 + 0.4f * a2;
    rowAmp_[y] = (uint8_t)(amp * 255.0f);
    // The waves' phases at the point of the surface under the row's center
    const vec2f at = eye + fwd * dist;
    const float p1 = at.x * WAVE1_K.x + at.y * WAVE1_K.y;
    const float p2 = at.x * WAVE2_K.x + at.y * WAVE2_K.y;
    rowPhase1_[y] = (int32_t)((p1 - std::floor(p1)) * 65536.0f);
    rowPhase2_[y] = (int32_t)((p2 - std::floor(p2)) * 65536.0f);
  }
  // This frame's colors: the gradient rocked by the waves on every row
  const int32_t t1 = (int32_t)(f.t * WAVE1_HZ * 65536.0f), t2 = (int32_t)(f.t * WAVE2_HZ * 65536.0f);
  const int amp = (int)(WAVE_ROWS * height_ / 480.0f * 256.0f / 127.0f);  // rows per 256 of wave x 127
  uint16_t *rowColor = rowColor_[slot];
  for (int y = 0; y < height_; y++) {
    if (rowAmp_[y] == 0) {
      rowColor[y] = rowBase_[y];
      continue;
    }
    const int s = (sin8_[((rowPhase1_[y] - t1) >> 8) & 255] * 153 + sin8_[((rowPhase2_[y] - t2) >> 8) & 255] * 102) >> 8;
    const int shift = (s * rowAmp_[y] * amp) >> 16;
    int src = y + shift;
    src = src < 0 ? 0 : (src >= height_ ? height_ - 1 : src);
    rowColor[y] = rowBase_[src];
  }
}

void Water::build(g3::Graphics3D &r, const Frame &f, bool keyed) {
  const Camera &cam = f.cam;
  const vec3f c = {cam.eye.x, f.waterLevel, cam.eye.z};
  const g2::Color plain = g2::makeColorF(lerp(DEEP, Sky::rowColor(0.25f), 0.6f));
  const g2::Color col = keyed ? g2::makeColor(255, 0, 255) : plain;
  plateVerts_[0] = {c, {0, 1, 0}, {0, 0}, col};
  for (int ring = 0; ring < RINGS; ring++) {
    for (int s = 0; s < SEG; s++) {
      const float a = s * (2 * PI / SEG);
      plateVerts_[1 + ring * SEG + s] = {c + vec3f{std::sin(a) * RADII[ring], 0, std::cos(a) * RADII[ring]},
                                         {0, 1, 0}, {0, 0}, col};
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
                              keyed ? &MAT_KEY : &MAT_PLAIN};
  r.putPrimitive(prim);
}

void Water::fill(const g2::Surface &dst, int bandY, int slot) const {
  const int rows = dst.height < height_ - bandY ? dst.height : height_ - bandY;
  const int w = dst.width < width_ ? dst.width : width_;
  const int i0 = firstRow_[slot] - bandY > 0 ? firstRow_[slot] - bandY : 0;
  const uint16_t *rowColor = rowColor_[slot];
  const uint32_t key2 = (uint32_t)KEY | ((uint32_t)KEY << 16);
  for (int i = i0; i < rows; i++) {
    const int y = bandY + i;
    uint16_t *p = (uint16_t *)dst.linePtr(i);
    const uint16_t col = rowColor[y];
    int x = 0;
    if (((uintptr_t)p & 3) != 0) {  // to a word boundary
      if (p[0] == KEY) p[0] = col;
      x = 1;
    }
    // Two pixels per load: a key pixel makes a half of the xor zero
    for (; x + 1 < w; x += 2) {
      const uint32_t d = *(const uint32_t *)(p + x) ^ key2;
      if ((d & 0xFFFFu) == 0) p[x] = col;
      if ((d >> 16) == 0) p[x + 1] = col;
    }
    if (x < w && p[x] == KEY) p[x] = col;
  }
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
