#include "grass.hpp"

namespace grassland3d {

namespace {

constexpr int TUFT_W = 64, TUFT_H = 32;
constexpr float BLADES_PER_CELL = 11.0f;  // at full density, near the camera
constexpr colorf ROOT = {0.10f, 0.33f, 0.05f, 1};
constexpr colorf TIP = {0.47f, 0.86f, 0.24f, 1};

const g3::Material MAT_BLADE = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};

// Sway of a tip at a point: two travelling waves and a gust field
vec2f sway(const Frame &f, float x, float z) {
  const float along = x * f.windDir.x + z * f.windDir.y;
  const float w = std::sin(f.windPhase * 1.6f - along * 0.45f) * 0.6f +
                  std::sin(f.windPhase * 2.7f - along * 1.3f + x * 0.4f) * 0.25f;
  const float gust = 0.5f + valueNoise(x / 9.0f - f.windPhase * 0.35f, z / 9.0f, 61);
  const float a = (0.35f + w) * gust * 0.11f * f.windStrength;
  return {f.windDir.x * a, f.windDir.y * a};
}

}  // namespace

bool Grass::init(Pool &pool) {
  bladeVerts_ = pool.array<g3::Vertex>((size_t)BLADES_MAX * 3);
  bladeIdx_ = pool.array<uint16_t>((size_t)BLADES_MAX * 3);
  tuftVerts_ = pool.array<g3::Vertex>((size_t)TUFTS_MAX * 4);
  tuftIdx_ = pool.array<uint16_t>((size_t)TUFTS_MAX * 6);
  tuftTex_ = pool.array<uint16_t>((size_t)TUFT_W * TUFT_H);
  if (!bladeVerts_ || !bladeIdx_ || !tuftVerts_ || !tuftIdx_ || !tuftTex_) return false;
  for (int i = 0; i < BLADES_MAX * 3; i++) bladeIdx_[i] = (uint16_t)i;
  for (int i = 0; i < TUFTS_MAX; i++) {
    uint16_t *q = tuftIdx_ + i * 6;
    const uint16_t b = (uint16_t)(i * 4);
    q[0] = b; q[1] = b + 2; q[2] = b + 1;
    q[3] = b; q[4] = b + 3; q[5] = b + 2;
  }

  // The tuft picture: blades fanning out from the bottom center, each a thin
  // triangle in two tones
  for (int i = 0; i < TUFT_W * TUFT_H; i++) tuftTex_[i] = 0;
  g2::Surface s = {g2::PixelFormat::ARGB4444, TUFT_W, TUFT_H, TUFT_W * 2, tuftTex_};
  g2::Graphics2D g(s);
  Rng rng(777);
  for (int k = 0; k < 16; k++) {
    const float bx = TUFT_W * 0.5f + rng.range(-10, 10), by = TUFT_H - 1;
    const float lean = rng.range(-0.9f, 0.9f);
    const float len = rng.range(TUFT_H * 0.55f, TUFT_H * 0.98f);
    const float tx = bx + lean * len * 0.6f, ty = by - len;
    const float hw = rng.range(1.2f, 2.2f);
    const float shade = rng.range(0.75f, 1.1f);
    const g2::vec2i root[3] = {{(int)(bx - hw), (int)by}, {(int)(bx + hw), (int)by},
                               {(int)((bx + tx) * 0.5f), (int)((by + ty) * 0.5f)}};
    const g2::vec2i tip[3] = {{(int)(bx - hw * 0.6f), (int)((by + ty) * 0.5f)},
                              {(int)(bx + hw * 0.6f), (int)((by + ty) * 0.5f)},
                              {(int)tx, (int)ty}};
    const colorf r = lerpc(ROOT, TIP, 0.3f), t = TIP;
    g.fillPolygon(root, 3, toColor({r.r * shade, r.g * shade, r.b * shade, 1}));
    g.fillPolygon(tip, 3, toColor({t.r * shade, t.g * shade, t.b * shade, 1}));
  }
  tuftTexture_ = {g3::PixelFormat::ARGB4444, TUFT_W, TUFT_H, TUFT_W * 2, tuftTex_};
  tuftMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &tuftTexture_, g3::BlendMode::NONE, 0, 0, 0,
              g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                  g3::MaterialFlags::DOUBLE_SIDED};
  return true;
}

void Grass::build(g3::Graphics3D &r, const Frame &f) {
  buildTufts(r, f);
  buildBlades(r, f);
}

void Grass::buildBlades(g3::Graphics3D &r, const Frame &f) {
  const Camera &cam = f.cam;
  const int cx0 = (int)std::floor(cam.eye.x), cz0 = (int)std::floor(cam.eye.z);
  const int R = (int)BLADE_RADIUS + 1;
  const float cosLimit = cam.cosHalfFovX(0.3f);
  int n = 0;
  // Nearest cells first, so that a full buffer drops the far ones
  for (int ring = 0; ring <= R && n < BLADES_MAX; ring++) {
    for (int dz = -ring; dz <= ring && n < BLADES_MAX; dz++) {
      for (int dx = -ring; dx <= ring && n < BLADES_MAX; dx++) {
        if (std::abs(dx) != ring && std::abs(dz) != ring) continue;
        const int cx = cx0 + dx, cz = cz0 + dz;
        const float ccx = cx + 0.5f, ccz = cz + 0.5f;
        const float ddx = ccx - cam.eye.x, ddz = ccz - cam.eye.z;
        const float dist = std::sqrt(ddx * ddx + ddz * ddz);
        if (dist > BLADE_RADIUS) continue;
        if (dist > 2.0f && !cam.inHorizontalFov({ccx, cam.eye.y, ccz}, cosLimit)) continue;
        const float falloff = dist < 3.0f ? 1.0f : 1.0f - 0.75f * (dist - 3.0f) / (BLADE_RADIUS - 3.0f);
        const int count = (int)(BLADES_PER_CELL * falloff * density_ + hash2(cx, cz, 90));
        if (count <= 0) continue;
        const vec2f cellSway = sway(f, ccx, ccz);  // the wind, once per cell
        for (int k = 0; k < count && n < BLADES_MAX; k++) {
          const uint32_t h = hash2u(cx, cz, 91 + (uint32_t)k * 13);
          const float ox = (float)(h & 1023) / 1024.0f, oz = (float)((h >> 10) & 1023) / 1024.0f;
          const float ang = (float)((h >> 20) & 4095) / 4096.0f * 2 * PI;
          const float r1 = hash1(h), r2 = hash1(h ^ 0x9e3779b9u);
          const float x = cx + ox, z = cz + oz;
          const float y = f.groundAt(x, z) - 0.02f;
          const float len = 0.15f + 0.22f * r1;
          const float hw = 0.016f + 0.010f * r2;
          const vec3f root = {x, y, z};
          const vec3f side = {std::cos(ang) * hw, 0, std::sin(ang) * hw};
          const vec2f sw = {cellSway.x * (0.7f + 0.6f * r1), cellSway.y * (0.7f + 0.6f * r1)};
          const vec3f tip = {x + (r2 - 0.5f) * 0.18f + sw.x, y + len - (sw.x * sw.x + sw.y * sw.y) * 2.0f,
                             z + (r1 - 0.5f) * 0.18f + sw.y};
          const float shade = 0.8f + 0.4f * hash1(h ^ 0x51ed27u);
          const g2::Color cr = toColor({ROOT.r * shade, ROOT.g * shade, ROOT.b * shade, 1});
          const g2::Color ct = toColor({TIP.r * shade, TIP.g * shade, TIP.b * shade, 1});
          g3::Vertex *v = bladeVerts_ + n * 3;
          v[0] = {root - side, {0, 1, 0}, {0, 0}, cr};
          v[1] = {root + side, {0, 1, 0}, {0, 0}, cr};
          v[2] = {tip, {0, 1, 0}, {0, 0}, ct};
          n++;
        }
      }
    }
  }
  bladeCount_ = n;
  if (n == 0) return;
  g3::VertexBuffer vb = {(uint16_t)(n * 3), bladeVerts_};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 3), &vb, bladeIdx_, &MAT_BLADE};
  f.applyLights(r);
  r.putPrimitive(prim);
}

void Grass::buildTufts(g3::Graphics3D &r, const Frame &f) {
  const Camera &cam = f.cam;
  constexpr float CELL = 3.0f;
  const int cx0 = (int)std::floor(cam.eye.x / CELL), cz0 = (int)std::floor(cam.eye.z / CELL);
  const int R = (int)(TUFT_RADIUS / CELL) + 1;
  const float cosLimit = cam.cosHalfFovX(0.15f);
  const vec3f right = cam.right;
  int n = 0;
  for (int dz = -R; dz <= R && n < TUFTS_MAX; dz++) {
    for (int dx = -R; dx <= R && n < TUFTS_MAX; dx++) {
      const int cx = cx0 + dx, cz = cz0 + dz;
      const uint32_t h = hash2u(cx, cz, 120);
      if ((h & 255) > 150) continue;  // not every cell has a tuft
      const float x = (cx + 0.15f + 0.7f * hash1(h)) * CELL;
      const float z = (cz + 0.15f + 0.7f * hash1(h ^ 0x1234567u)) * CELL;
      const float ddx = x - cam.eye.x, ddz = z - cam.eye.z;
      const float dist = std::sqrt(ddx * ddx + ddz * ddz);
      if (dist < BLADE_RADIUS * 0.8f || dist > TUFT_RADIUS) continue;
      if (!cam.inHorizontalFov({x, cam.eye.y, z}, cosLimit)) continue;
      const float s = 0.8f + 0.5f * hash1(h ^ 0xabcdefu);
      const float y = f.groundAt(x, z) - 0.03f;
      const float halfW = 0.6f * s, height = 0.62f * s;
      const vec2f sw = sway(f, x, z);
      const vec3f lean = {sw.x * 0.5f, 0, sw.y * 0.5f};
      const vec3f base = {x, y, z};
      const colorf c = f.shade({1, 1, 1, 1}, {0, 1, 0}, dist, World::cloudShadow(x, z, f.windPhase));
      const g2::Color col = toColor(c);
      g3::Vertex *v = tuftVerts_ + n * 4;
      const vec3f nrm = {-cam.forward.x, 0, -cam.forward.z};
      v[0] = {base - right * halfW + vec3f{0, height, 0} + lean, nrm, {0, 0}, col};
      v[1] = {base + right * halfW + vec3f{0, height, 0} + lean, nrm, {1, 0}, col};
      v[2] = {base + right * halfW, nrm, {1, 1}, col};
      v[3] = {base - right * halfW, nrm, {0, 1}, col};
      n++;
    }
  }
  if (n == 0) return;
  g3::VertexBuffer vb = {(uint16_t)(n * 4), tuftVerts_};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 6), &vb, tuftIdx_, &tuftMat_};
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.putPrimitive(prim);
}

}  // namespace grassland3d
