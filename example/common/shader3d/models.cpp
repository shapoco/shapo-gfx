#include "models.hpp"

#include <algorithm>

namespace shader3d {

namespace {

// Fine and coarse
constexpr int SPHERE_DIVS[2] = {8, 6};  // per edge of the cube it comes from
constexpr int TORUS_AROUND[2] = {30, 24}, TORUS_TUBE[2] = {14, 12};
constexpr float POSITION_SCALE = 1.5f / 32767.0f;

g3::PackedVertex packed(const vec3f &p, const vec3f &n, float u, float v) {
  auto round = [](float x) { return (int)std::lround(x); };
  g3::PackedVertex o = {};
  o.position[0] = (int16_t)round(p.x / POSITION_SCALE);
  o.position[1] = (int16_t)round(p.y / POSITION_SCALE);
  o.position[2] = (int16_t)round(p.z / POSITION_SCALE);
  o.normal[0] = (int8_t)round(n.x * 127);
  o.normal[1] = (int8_t)round(n.y * 127);
  o.normal[2] = (int8_t)round(n.z * 127);
  o.uv[0] = (int16_t)round(u * 1024);
  o.uv[1] = (int16_t)round(v * 1024);
  o.color[0] = o.color[1] = o.color[2] = 255;
  return o;
}

// Two triangles of the quad whose corners a, b (next along u) and c, d (the
// same one further along v) go around counter-clockwise as a, b, d, c
uint16_t *quad(uint16_t *i, int a, int b, int c, int d) {
  const int v[6] = {a, b, d, a, d, c};
  for (int k = 0; k < 6; k++) *i++ = (uint16_t)v[k];
  return i;
}

}  // namespace

// The six faces of a cube, or of the sphere it is blown up to. uv runs from
// 0 to 1 over each face.
void Models::makeFaces(int divs, bool sphere) {
  const int side = divs + 1;
  g3::PackedVertex *v = vertices_;
  uint16_t *i = indices_;
  for (int f = 0; f < 6; f++) {
    const int base = f * side * side;
    const float s = f & 1 ? -1.0f : 1.0f;
    for (int y = 0; y <= divs; y++) {
      for (int x = 0; x <= divs; x++) {
        float a = 2.0f * x / divs - 1, b = 2.0f * y / divs - 1;
        // (equal angles, so that the triangles come out about the same size)
        if (sphere) a = std::tan(a * PI / 4), b = std::tan(b * PI / 4);
        const float c[3] = {s, a * s, b};
        const int axis = f / 2;
        const vec3f q = {c[(3 - axis) % 3], c[(4 - axis) % 3], c[(5 - axis) % 3]};
        vec3f n = {axis == 0 ? s : 0, axis == 1 ? s : 0, axis == 2 ? s : 0};
        if (sphere) n = unit(q);
        *v++ = packed(sphere ? n * SPHERE_R : q * CUBE_HALF, n, (float)x / divs, (float)y / divs);
      }
    }
    for (int y = 0; y < divs; y++) {
      for (int x = 0; x < divs; x++) {
        const int a = base + y * side + x;
        i = quad(i, a, a + 1, a + side, a + side + 1);
      }
    }
  }
  buffer_.vertexCount = (uint16_t)(v - vertices_);
  indexCount_ = (int)(i - indices_);
}

void Models::makeTorus(int around, int tube) {
  const int side = tube + 1;
  g3::PackedVertex *v = vertices_;
  uint16_t *i = indices_;
  for (int y = 0; y <= around; y++) {
    const float a = 2 * PI * y / around, ca = std::cos(a), sa = std::sin(a);
    for (int x = 0; x <= tube; x++) {
      const float b = 2 * PI * x / tube;
      const vec3f n = {std::cos(b) * ca, std::sin(b), std::cos(b) * sa};
      *v++ = packed(vec3f{TORUS_MAJOR * ca, 0, TORUS_MAJOR * sa} + n * TORUS_MINOR, n, (float)x / tube,
                    (float)y / around);
    }
  }
  for (int y = 0; y < around; y++) {
    for (int x = 0; x < tube; x++) {
      const int a = y * side + x;
      i = quad(i, a, a + 1, a + side, a + side + 1);
    }
  }
  buffer_.vertexCount = (uint16_t)(v - vertices_);
  indexCount_ = (int)(i - indices_);
}

bool Models::init(Pool &pool, bool fine) {
  fine_ = fine;
  const int k = fine ? 0 : 1, divs = SPHERE_DIVS[k], around = TORUS_AROUND[k], tube = TORUS_TUBE[k];
  // Room for the largest
  const int vertices = std::max(6 * (divs + 1) * (divs + 1), (around + 1) * (tube + 1));
  const int indices = 6 * std::max(6 * divs * divs, around * tube);
  vertices_ = pool.take<g3::PackedVertex>(vertices);
  indices_ = pool.take<uint16_t>(indices);
  flipped_ = pool.take<uint16_t>(indices);
  if (!vertices_ || !indices_ || !flipped_) return false;
  buffer_ = {};
  buffer_.packed = vertices_;
  buffer_.scale = {POSITION_SCALE, POSITION_SCALE, POSITION_SCALE};
  select(id_);
  return true;
}

void Models::select(ModelId id) {
  id_ = id;
  const int k = fine_ ? 0 : 1;
  switch (id) {
    case ModelId::CUBE: makeFaces(1, false); break;
    case ModelId::SPHERE: makeFaces(SPHERE_DIVS[k], true); break;
    case ModelId::TORUS: makeTorus(TORUS_AROUND[k], TORUS_TUBE[k]); break;
  }
  for (int i = 0; i < indexCount_; i += 3) {
    flipped_[i] = indices_[i];
    flipped_[i + 1] = indices_[i + 2];
    flipped_[i + 2] = indices_[i + 1];
  }
}

void Models::put(g3::Graphics3D &r, const g3::Material &mat) const {
  r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)indexCount_, &buffer_, indices_, &mat});
}

void Models::putInsideOut(g3::Graphics3D &r, const g3::Material &mat) const {
  r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)indexCount_, &buffer_, flipped_, &mat});
}

}  // namespace shader3d
