#include "cubes.hpp"

#include "envmap.hpp"

namespace grassland3d {

namespace {
const vec3f AXES[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
// The faces of a cube: forward, up and right (= forward x up)
const vec3f FACE_FWD[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
const vec3f FACE_UP[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
const vec3f FACE_RIGHT[6] = {{0, 0, 1}, {0, 0, -1}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {1, 0, 0}};
constexpr float TURN_PERIOD = 4.8f;  // seconds between quarter turns
constexpr float TURN_TIME = 2.2f;    // duration of one
}  // namespace

bool Cubes::init(Pool &pool, const g3::Texture *env) {
  verts_ = pool.array<g3::Vertex>((size_t)FACES_MAX * FACE_VERTS);
  idx_ = pool.array<uint16_t>((size_t)FACES_MAX * FACE_IDX);
  if (!verts_ || !idx_) return false;
  // A blue-tinted mirror
  mat_ = {{0.5f, 0.7f, 1.0f, 1}, {1, 1, 1, 1}, env, g3::BlendMode::NONE, 0, 0, 0,
          g3::MaterialFlags::TEXTURE};
  for (int i = 0; i < 8; i++) turned_[i] = mat4f::identity();
  return true;
}

bool Cubes::occludes(const vec3f &from, const vec3f &dir, float tMax, int skip) const {
  const float h = CUBE_SIZE * 0.5f;
  for (int i = 0; i < 8; i++) {
    if (i == skip) continue;
    const mat4f m = cubeMatrix(i);
    const vec3f c = m.transformPoint({0, 0, 0});
    // The slab test in the cube's own axes
    float tNear = -1e30f, tFar = 1e30f;
    bool miss = false;
    for (int k = 0; k < 3 && !miss; k++) {
      const vec3f ax = g3::normalize(m.transformDir(AXES[k]));
      const float o = g3::dot(from - c, ax), d = g3::dot(dir, ax);
      if (std::fabs(d) < 1e-6f) {
        if (std::fabs(o) > h) miss = true;
        continue;
      }
      float t0 = (-h - o) / d, t1 = (h - o) / d;
      if (t0 > t1) {
        const float tmp = t0;
        t0 = t1;
        t1 = tmp;
      }
      if (t0 > tNear) tNear = t0;
      if (t1 < tFar) tFar = t1;
      if (tNear > tFar || tFar < 0 || tNear > tMax) miss = true;
    }
    if (!miss) return true;
  }
  return false;
}

void Cubes::update(const Frame &f) {
  t_ = f.t;
  group_ = mat4f::rotation(f.t * 0.055f, g3::normalize({0.3f, 1.0f, 0.2f})) *
           mat4f::rotation(f.t * 0.035f, {1, 0, 0});
  // One cube turns a quarter at a time, in sequence
  const float cycle = std::fmod(f.t, TURN_PERIOD);
  const int which = (int)(f.t / TURN_PERIOD) % 8;
  const int axis = (int)(f.t / TURN_PERIOD) % 3;
  if (turning_ >= 0 && (turning_ != which || cycle >= TURN_TIME)) {
    // Finished: fold the quarter turn into the cube's orientation
    turned_[turning_] = mat4f::rotation(PI / 2, AXES[turnAxis_]) * turned_[turning_];
    turning_ = -1;
  }
  if (cycle < TURN_TIME) {
    if (turning_ < 0) {
      turning_ = which;
      turnAxis_ = axis;
    }
    float p = cycle / TURN_TIME;  // ease in and out
    p = p < 0.5f ? 2 * p * p : 1 - 2 * (1 - p) * (1 - p);
    turnAngle_ = p * PI / 2;
  }
}

mat4f Cubes::cubeMatrix(int i) const {
  const vec3f off = {(i & 1) ? CUBE_GAP * 0.5f : -CUBE_GAP * 0.5f,
                     (i & 2) ? CUBE_GAP * 0.5f : -CUBE_GAP * 0.5f,
                     (i & 4) ? CUBE_GAP * 0.5f : -CUBE_GAP * 0.5f};
  mat4f local = mat4f::translation(off.x, off.y, off.z) * turned_[i];
  if (i == turning_) local = mat4f::translation(off.x, off.y, off.z) *
                             mat4f::rotation(turnAngle_, AXES[turnAxis_]) * turned_[i];
  return mat4f::translation(CUBES_CENTER.x, CUBES_CENTER.y, CUBES_CENTER.z) * group_ * local;
}

void Cubes::build(g3::Graphics3D &r, const Frame &f) {
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.setMaterial(mat_);
  const float h = CUBE_SIZE * 0.5f;
  int nf = 0;
  for (int i = 0; i < 8; i++) {
    const mat4f m = cubeMatrix(i);
    const vec3f c = m.transformPoint({0, 0, 0});
    // The nearer the cube, the finer its faces
    const float dist = g3::length(c - f.cam.eye);
    const int divs = dist < 130.0f ? DIVS_MAX : dist < 200.0f ? 4 : dist < 320.0f ? 3 : dist < 520.0f ? 2 : 1;
    r.pushState();
    r.transform(m);
    const int first = nf;
    for (int face = 0; face < 6 && nf < FACES_MAX; face++) {
      // Only the faces towards the camera
      const vec3f n = FACE_FWD[face];
      const vec3f nw = m.transformDir(n);
      const vec3f fc = c + nw * h;
      if (g3::dot(nw, fc - f.cam.eye) >= 0) continue;
      const vec3f u = FACE_RIGHT[face], v = FACE_UP[face];
      // The reflection of each vertex, in the world, picks its texel of the
      // environment map (the face's normal in the world is nw, unit as the
      // cube's matrix is a rotation)
      const vec3f uw = m.transformDir(u), vw = m.transformDir(v);
      g3::Vertex *vt = verts_ + (size_t)nf * FACE_VERTS;
      uint16_t *ix = idx_ + (size_t)nf * FACE_IDX;
      const int stride = divs + 1;
      for (int j = 0; j <= divs; j++) {
        for (int k = 0; k <= divs; k++) {
          const float s = (2.0f * k / divs - 1.0f) * h, t = (2.0f * j / divs - 1.0f) * h;
          const vec3f pw = fc + uw * s + vw * t;
          const vec3f in = g3::normalize(pw - f.cam.eye);
          const vec3f refl = in - nw * (2.0f * g3::dot(nw, in));
          vt[j * stride + k] = {n * h + u * s + v * t, n, EnvMap::uvOf(refl), g3::VERTEX_WHITE};
        }
      }
      // Front faces are counter-clockwise seen from outside: with right x up
      // = forward, (k, j) then (k, j + 1) then (k + 1, j) turns that way
      const uint16_t base = (uint16_t)(nf * FACE_VERTS);
      int q = 0;
      for (int j = 0; j < divs; j++) {
        for (int k = 0; k < divs; k++) {
          const uint16_t a = (uint16_t)(base + j * stride + k), b = (uint16_t)(a + 1);
          const uint16_t cc = (uint16_t)(a + stride), d = (uint16_t)(cc + 1);
          ix[q++] = a; ix[q++] = cc; ix[q++] = b;
          ix[q++] = b; ix[q++] = cc; ix[q++] = d;
        }
      }
      nf++;
    }
    if (nf > first) {
      // One primitive per face added (the indices are absolute within verts_)
      const g3::VertexBuffer vb = {(uint16_t)(nf * FACE_VERTS), verts_};
      for (int fi = first; fi < nf; fi++) {
        const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(divs * divs * 6), &vb,
                                    idx_ + (size_t)fi * FACE_IDX, nullptr};
        r.putPrimitive(prim);
      }
    }
    r.popState();
  }
}

// Where the sun's image lies in each face: a face is a plane mirror, so the
// eye sees the sun along the sun's direction mirrored in the face, D = S - 2
// (n . S) n, and the image is where that ray meets the face's plane. The
// flare is there while the image lies within the face, and gone as soon as
// it leaves it, like the sun's reflection in a window.
int Cubes::sunFlares(const Frame &f, Flare *out, int max) const {
  int n = 0;
  const float h = CUBE_SIZE * 0.5f;
  for (int i = 0; i < 8 && n < max; i++) {
    const mat4f m = cubeMatrix(i);
    for (int face = 0; face < 6 && n < max; face++) {
      const vec3f nrm = g3::normalize(m.transformDir(FACE_FWD[face]));
      const vec3f center = m.transformPoint(FACE_FWD[face] * h);
      const vec3f toCenter = center - f.cam.eye;
      if (g3::dot(nrm, toCenter) >= 0) continue;  // facing away
      const vec3f d = f.sunDir - nrm * (2 * g3::dot(nrm, f.sunDir));
      const float dn = g3::dot(d, nrm);
      if (dn >= -1e-6f) continue;  // the mirrored sun is not in front of the face
      const float t = g3::dot(toCenter, nrm) / dn;
      if (t <= 0) continue;
      const vec3f p = f.cam.eye + d * t;
      // Within the face?
      const vec3f rel = p - center;
      const float u = g3::dot(rel, g3::normalize(m.transformDir(FACE_RIGHT[face])));
      const float v = g3::dot(rel, g3::normalize(m.transformDir(FACE_UP[face])));
      if (std::fabs(u) > h || std::fabs(v) > h) continue;
      // Hidden behind a nearer cube? (The segment from the eye to the
      // image, short of the face itself.)
      if (occludes(f.cam.eye, d, t * 0.999f, i)) continue;
      float sx, sy;
      if (!f.cam.project(p, f.width, f.height, sx, sy)) continue;
      if (sx < -20 || sy < -20 || sx > f.width + 20 || sy > f.height + 20) continue;
      out[n++] = {sx, sy, 1.0f};
    }
  }
  return n;
}

}  // namespace grassland3d
