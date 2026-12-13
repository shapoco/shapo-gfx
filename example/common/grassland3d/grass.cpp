#include "grass.hpp"

namespace grassland3d {

namespace {

constexpr float CELL = 2.0f;        // one tuft at most per cell
constexpr float FILL = 0.62f;       // the share of cells with a tuft, at full density
constexpr colorf GROUND = {0.4f, 0.7f, 0.2f, 1};  // the terrain texture's average
constexpr colorf TIP = {0.6f, 1.0f, 0.4f, 1};

}  // namespace

bool Grass::init(Pool &pool) {
  tuftVerts_ = pool.array<g3::Vertex>((size_t)TUFTS_MAX * 4);
  tuftIdx_ = pool.array<uint16_t>((size_t)TUFTS_MAX * 6);
  tuftVar_ = pool.array<uint8_t>((size_t)TUFTS_MAX);
  if (!tuftVerts_ || !tuftIdx_ || !tuftVar_) return false;
  for (int k = 0; k < VARIANTS; k++) {
    tuftTex_[k] = pool.array<uint16_t>((size_t)TEX_W * TEX_H);
    if (!tuftTex_[k]) return false;
    paintTuft(tuftTex_[k], 777u + (uint32_t)k * 131u);
    tuftTexture_[k] = {g3::PixelFormat::ARGB4444, TEX_W, TEX_H, TEX_W * 2, tuftTex_[k]};
    tuftMat_[k] = {{1, 1, 1, 1}, {1, 1, 1, 1}, &tuftTexture_[k], g3::BlendMode::NONE, 0, 0, 0,
                   g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                       g3::MaterialFlags::DOUBLE_SIDED};
  }
  return true;
}

// The picture of a tuft: a mound of blades, tall in the middle and low at
// the sides, each a thin triangle in three tones from the ground's green at
// the foot (every foot is on the bottom row, so the tuft grows out of the
// ground without a seam) to the light green of the tip; the blades behind
// are darker above the foot, the ones in front lighter and drawn last
void Grass::paintTuft(uint16_t *tex, uint32_t seed) {
  for (int i = 0; i < TEX_W * TEX_H; i++) tex[i] = 0;
  g2::Surface s = {g2::PixelFormat::ARGB4444, TEX_W, TEX_H, TEX_W * 2, tex};
  g2::Graphics2D g(s);
  Rng rng(seed);
  const int blades = 44 + rng.below(12);
  const float cx = TEX_W * 0.5f, halfW = TEX_W * 0.47f;
  for (int k = 0; k < blades; k++) {
    const float depth = (float)k / (float)(blades - 1);  // 0 behind .. 1 in front
    const float u = rng.range(-1.0f, 1.0f);              // where along the mound
    const float bx = cx + u * halfW, by = TEX_H - 1;
    // Tall in the middle, low at the sides; leaning outwards
    const float mound = 1.0f - 0.8f * u * u;
    const float len = TEX_H * 0.98f * mound * rng.range(0.55f, 1.0f) * (0.8f + 0.2f * depth);
    const float lean = u * 0.7f + rng.range(-0.6f, 0.6f);
    const float tx = bx + lean * len * 0.6f, ty = by - len;
    const float hw = rng.range(1.2f, 2.6f);
    const float shade = (0.55f + 0.45f * depth) * rng.range(0.85f, 1.1f);
    // Three segments: foot, middle, tip
    const colorf c0 = GROUND, c1 = lerp(GROUND, TIP, 0.45f), c2 = TIP;
    const colorf cols[3] = {{c0.r * shade, c0.g * shade, c0.b * shade, 1},
                            {c1.r * shade, c1.g * shade, c1.b * shade, 1},
                            {c2.r * shade, c2.g * shade, c2.b * shade, 1}};
    for (int seg = 0; seg < 3; seg++) {
      const float t0 = seg / 3.0f, t1 = (seg + 1) / 3.0f;
      const float w0 = hw * (1.0f - t0), w1 = hw * (1.0f - t1);
      const float x0 = lerp(bx, tx, t0), y0 = lerp(by, ty, t0);
      const float x1 = lerp(bx, tx, t1), y1 = lerp(by, ty, t1);
      const g2::vec2i quad[4] = {{(int)(x0 - w0), (int)y0}, {(int)(x0 + w0), (int)y0},
                                 {(int)(x1 + w1 + 0.5f), (int)y1}, {(int)(x1 - w1), (int)y1}};
      g.fillPolygon(quad, 4, g2::makeColorF(cols[seg]));
    }
  }
}

void Grass::build(g3::Graphics3D &r, const Frame &f) {
  const Camera &cam = f.cam;
  const int cx0 = (int)std::floor(cam.eye.x / CELL), cz0 = (int)std::floor(cam.eye.z / CELL);
  const int R = (int)(TUFT_RADIUS / CELL) + 1;
  const float cosLimit = cam.cosHalfFovX(0.2f);
  const vec3f right = cam.right;
  const vec3f nrm = {-cam.forward.x, 0, -cam.forward.z};
  const float fill = FILL * density_;
  int n = 0;
  // Nearest cells first, so that a full buffer drops the far ones
  for (int ring = 0; ring <= R && n < TUFTS_MAX; ring++) {
    const int cells = ringCells(ring);
    for (int k = 0; k < cells && n < TUFTS_MAX; k++) {
      int dx, dz;
      ringCell(ring, k, dx, dz);
      const int cx = cx0 + dx, cz = cz0 + dz;
      const uint32_t h = hash32(cx, cz, 120);
      if (hash01(h ^ 0x3c3c3cu) > fill) continue;
      const float x = (cx + 0.1f + 0.8f * hash01(h)) * CELL;
      const float z = (cz + 0.1f + 0.8f * hash01(h ^ 0x1234567u)) * CELL;
      const float ddx = x - cam.eye.x, ddz = z - cam.eye.z;
      const float dist = std::sqrt(ddx * ddx + ddz * ddz);
      // Not right under the camera, where a picture would be blown up
      // into its texels
      if (dist > TUFT_RADIUS || dist < 1.2f) continue;
      if (dist > 2.5f && !cam.inHorizontalFov({x, cam.eye.y, z}, cosLimit)) continue;
      // Sizes from a hand's breadth to a bush, most of them small
      const float u = hash01(h ^ 0xabcdefu);
      const float s = 0.45f + 1.4f * u * u * u;
      const float ground = f.groundAt(x, z);
      const float y = ground - 0.04f * s;
      // Few on the dry sand; reeds at the water's edge stay
      if (ground > f.waterLevel + 0.08f && (h & 0x30000u) && World::sandiness(x, z, ground) > 0.5f * SAND_ALL) continue;
      const float halfW = 1.2f * s, height = 0.4f * s * (0.85f + 0.3f * hash01(h ^ 0x5a5au));
      if (y + height < f.waterLevel) continue;  // sunk (the water hides the rest of a wet one)
      const vec2f sw = f.sway(x, z);
      const vec3f lean = {sw.x * height * 0.9f, 0, sw.y * height * 0.9f};
      const vec3f base = {x, y, z};
      const float tone = 0.85f + 0.25f * hash01(h ^ 0x777u);
      const colorf c = f.shade({tone, tone, tone, 1}, {0, 1, 0}, dist,
                               World::cloudShadow(x, z, f.windPhase));
      const g2::Color col = g2::makeColorF(c);
      // Mirrored by its hash, for twice the variety
      const float u0 = (h & 0x8000u) ? 1.0f : 0.0f, u1 = 1.0f - u0;
      g3::Vertex *v = tuftVerts_ + n * 4;
      v[0] = {base - right * halfW + vec3f{0, height, 0} + lean, nrm, {u0, 0}, col};
      v[1] = {base + right * halfW + vec3f{0, height, 0} + lean, nrm, {u1, 0}, col};
      v[2] = {base + right * halfW, nrm, {u1, 1}, col};
      v[3] = {base - right * halfW, nrm, {u0, 1}, col};
      tuftVar_[n] = (uint8_t)(h % VARIANTS);
      n++;
    }
  }
  tuftCount_ = n;
  if (n == 0) return;
  r.disableParallelLight();
  r.disableEnvironmentLight();
  // One primitive per picture: the indices of each variant's cards are
  // gathered at the end of the index buffer
  for (int k = 0; k < VARIANTS; k++) {
    int m = 0;
    for (int i = 0; i < n; i++) {
      if (tuftVar_[i] != k) continue;
      uint16_t *q = tuftIdx_ + m * 6;
      const uint16_t b = (uint16_t)(i * 4);
      q[0] = b; q[1] = b + 2; q[2] = b + 1;
      q[3] = b; q[4] = b + 3; q[5] = b + 2;
      m++;
    }
    if (m == 0) continue;
    g3::VertexBuffer vb = {(uint16_t)(n * 4), tuftVerts_};
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(m * 6), &vb, tuftIdx_, &tuftMat_[k]};
    r.putPrimitive(prim);
  }
}

}  // namespace grassland3d
