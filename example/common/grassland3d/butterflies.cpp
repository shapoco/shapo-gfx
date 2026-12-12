#include "butterflies.hpp"

namespace grassland3d {

namespace {
const g3::Material MAT_WING = {{0.97f, 0.97f, 1.0f, 1}, {0.97f, 0.97f, 1.0f, 1}, nullptr,
                               g3::BlendMode::NONE, 0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
constexpr float WING = 0.11f;  // half span
constexpr float ROAM = 18.0f;  // from the anchor
// A butterfly farther than this from the camera sheds no scales: the scales
// are added over the picture without depth, so from far away (the camera
// walked off) they would show through the ground in front of them
constexpr float SPARK_DIST = 20.0f;
}  // namespace

bool Butterflies::init(Pool &pool) {
  wingVerts_ = pool.array<g3::Vertex>((size_t)COUNT * 2 * WING_VERTS);
  wingIdx_ = pool.array<uint16_t>((size_t)COUNT * 2 * WING_TRIS * 3);
  if (!wingVerts_ || !wingIdx_) return false;
  for (int i = 0; i < SPARKS_MAX; i++) sparks_[i].life = 0;
  respawn({0, 0, 0}, 1);
  return true;
}

void Butterflies::respawn(const vec3f &around, uint32_t seed) {
  rng_ = Rng(seed | 1);
  anchor_ = around;
  for (int i = 0; i < COUNT; i++) {
    Butterfly &b = bf_[i];
    const float a = rng_.range(0, 2 * PI), d = rng_.range(2.0f, 14.0f);
    b.pos = {around.x + std::sin(a) * d, 0, around.z - std::cos(a) * d};
    b.pos.y = std::fmax(World::heightAt(b.pos.x, b.pos.z), World::waterLevel()) + rng_.range(0.5f, 2.2f);
    b.heading = rng_.range(0, 2 * PI);
    b.speed = rng_.range(0.6f, 1.3f);
    b.phase = rng_.range(0, 2 * PI);
    b.bob = rng_.range(0.6f, 1.4f);
    b.emit = rng_.range(0, 0.1f);
  }
  for (int i = 0; i < SPARKS_MAX; i++) sparks_[i].life = 0;
}

void Butterflies::update(const Frame &f) {
  const float dt = f.dt;
  for (int i = 0; i < COUNT; i++) {
    Butterfly &b = bf_[i];
    // Wander: the heading drifts with noise, and turns home when far
    b.heading += (valueNoise(f.t * 0.6f + i * 10.0f, i * 3.0f, 170) - 0.5f) * 3.0f * dt;
    const float dx = b.pos.x - anchor_.x, dz = b.pos.z - anchor_.z;
    if (dx * dx + dz * dz > ROAM * ROAM) {
      const float home = std::atan2(-dx, dz);
      float diff = home - b.heading;
      while (diff > PI) diff -= 2 * PI;
      while (diff < -PI) diff += 2 * PI;
      b.heading += diff * dt * 1.5f;
    }
    b.pos.x += -std::sin(b.heading) * b.speed * dt;
    b.pos.z += -std::cos(b.heading) * b.speed * dt;
    const float ground = std::fmax(World::heightAt(b.pos.x, b.pos.z), World::waterLevel());
    const float want = ground + 0.9f + 0.7f * std::sin(f.t * b.bob + b.phase);
    b.pos.y += (want - b.pos.y) * std::fmin(1.0f, dt * 1.5f);
    // Scales, from the butterflies near the camera
    const float cdx = b.pos.x - f.cam.eye.x, cdz = b.pos.z - f.cam.eye.z;
    if (cdx * cdx + cdz * cdz > SPARK_DIST * SPARK_DIST) {
      b.emit = std::fmax(b.emit, 0.0f);
    } else {
      b.emit -= dt;
    }
    while (b.emit <= 0) {
      b.emit += 0.09f;
      for (int k = 0; k < SPARKS_MAX; k++) {
        if (sparks_[k].life > 0) continue;
        Spark &s = sparks_[k];
        s.pos = b.pos + vec3f{rng_.range(-0.05f, 0.05f), rng_.range(-0.03f, 0.03f),
                              rng_.range(-0.05f, 0.05f)};
        s.vel = {rng_.range(-0.08f, 0.08f), rng_.range(-0.2f, -0.05f), rng_.range(-0.08f, 0.08f)};
        s.life = rng_.range(1.0f, 1.8f);
        break;
      }
    }
  }
  for (int k = 0; k < SPARKS_MAX; k++) {
    Spark &s = sparks_[k];
    if (s.life <= 0) continue;
    s.life -= dt;
    s.pos = s.pos + s.vel * dt;
    s.vel.x += f.windDir.x * 0.02f * dt;
    s.vel.z += f.windDir.y * 0.02f * dt;
  }
}

void Butterflies::build(g3::Graphics3D &r, const Frame &f, int slot) {
  // The outline of a wing, from the front hinge around the fore wing (its
  // leading edge and tip), the notch and the rounder hind wing to the back
  // hinge, as (along the body, out from it) in units of the span. Each wing
  // is a fan from the front hinge over the outer corners to the back hinge.
  static const float OUTLINE_FAR[WING_VERTS_FAR][2] = {{0.6f, 0}, {0.9f, 0.55f}, {0.3f, 1.0f},
                                                       {-0.3f, 0.7f}, {-0.9f, 0.5f}, {-0.6f, 0}};
  static const float OUTLINE_NEAR[WING_VERTS][2] = {
      {0.6f, 0},      {0.88f, 0.35f}, {0.85f, 0.7f},  {0.5f, 0.98f},  {0.1f, 0.95f},
      {-0.25f, 0.75f}, {-0.6f, 0.7f}, {-0.9f, 0.45f}, {-0.8f, 0.12f}, {-0.6f, 0}};
  // Wings: two fans hinged on the body, flapping about it
  int nv = 0, ni = 0;
  for (int i = 0; i < COUNT; i++) {
    const Butterfly &b = bf_[i];
    const vec3f fwd = {-std::sin(b.heading), 0, -std::cos(b.heading)};
    const vec3f side = {std::cos(b.heading), 0, -std::sin(b.heading)};
    const float flap = std::sin(f.t * 13.0f + b.phase) * 0.95f;
    const vec3f lift = {0, std::sin(flap), 0};
    const vec3f spreadL = side * (-std::cos(flap) * WING) + lift * WING;
    const vec3f spreadR = side * (std::cos(flap) * WING) + lift * WING;
    const vec3f nL = g3::normalize(g3::cross(fwd, spreadL));
    const vec3f nR = g3::normalize(g3::cross(spreadR, fwd));
    const float dx = b.pos.x - f.cam.eye.x, dz = b.pos.z - f.cam.eye.z;
    const bool near = dx * dx + dz * dz < NEAR_DIST * NEAR_DIST;
    const int verts = near ? WING_VERTS : WING_VERTS_FAR;
    const float (*outline)[2] = near ? OUTLINE_NEAR : OUTLINE_FAR;
    for (int w = 0; w < 2; w++) {
      const vec3f &spread = w == 0 ? spreadL : spreadR;
      const vec3f &nrm = w == 0 ? nL : nR;
      g3::Vertex *v = wingVerts_ + nv;
      for (int k = 0; k < verts; k++) {
        const vec3f along = fwd * (outline[k][0] * 0.1f);
        v[k] = {b.pos + along + spread * outline[k][1], nrm, {0, 0}, g3::VERTEX_WHITE};
      }
      for (int k = 0; k < verts - 2; k++) {
        wingIdx_[ni++] = (uint16_t)nv;
        wingIdx_[ni++] = (uint16_t)(nv + 1 + k);
        wingIdx_[ni++] = (uint16_t)(nv + 2 + k);
      }
      nv += verts;
    }
  }
  g3::VertexBuffer vb = {(uint16_t)nv, wingVerts_};
  g3::Primitive wings = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)ni, &vb, wingIdx_, &MAT_WING};
  f.applyLights(r);
  r.putPrimitive(wings);

  // Scales: white to gold, fading out, projected for drawSparks (clamped
  // to 16 bits; those off the screen are kept out)
  SparkDot *dots = dots_[slot];
  int n = 0;
  for (int k = 0; k < SPARKS_MAX; k++) {
    const Spark &s = sparks_[k];
    if (s.life <= 0) continue;
    float sx, sy;
    if (!f.cam.project(s.pos, f.width, f.height, sx, sy)) continue;
    const int x = (int)std::floor(sx), y = (int)std::floor(sy);
    if (x < 0 || y < 0 || x >= f.width || y >= f.height) continue;
    const float a = clampf(s.life / 0.8f, 0, 1);
    const float twinkle = 0.6f + 0.4f * std::sin(f.t * 23.0f + k);
    const colorf c = lerpc({1.0f, 0.85f, 0.4f, 1}, {1, 1, 1, 1}, a);
    const float m = a * twinkle * 255.0f;
    dots[n++] = {(int16_t)x, (int16_t)y, (uint8_t)(c.r * m), (uint8_t)(c.g * m), (uint8_t)(c.b * m)};
  }
  dotCount_[slot] = n;
}

void Butterflies::drawSparks(const g2::Surface &dst, int bandY, int slot) const {
  const int rows = dst.height;
  for (int i = 0; i < dotCount_[slot]; i++) {
    const SparkDot &d = dots_[slot][i];
    const int y = d.y - bandY;
    if (y < 0 || y >= rows || d.x >= dst.width) continue;
    uint16_t *p = (uint16_t *)dst.linePtr(y) + d.x;
    // Add in RGB565 (byte-swapped), saturating
    const uint16_t v = (uint16_t)((*p >> 8) | (*p << 8));
    int r = (v >> 11) + (d.r >> 3), g = ((v >> 5) & 63) + (d.g >> 2), b = (v & 31) + (d.b >> 3);
    r = r > 31 ? 31 : r;
    g = g > 63 ? 63 : g;
    b = b > 31 ? 31 : b;
    const uint16_t o = (uint16_t)((r << 11) | (g << 5) | b);
    *p = (uint16_t)((o >> 8) | (o << 8));
  }
}

}  // namespace grassland3d
