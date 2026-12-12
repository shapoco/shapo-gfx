#include "cubes.hpp"

#include <cstring>

namespace grassland3d {

namespace {
const vec3f AXES[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
// The cube map faces: forward, up and right (= forward x up)
const vec3f FACE_FWD[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
const vec3f FACE_UP[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
const vec3f FACE_RIGHT[6] = {{0, 0, 1}, {0, 0, -1}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {1, 0, 0}};
constexpr float TURN_PERIOD = 4.8f;  // seconds between quarter turns
constexpr float TURN_TIME = 2.2f;    // duration of one
}  // namespace

bool Cubes::init(Pool &pool) {
  for (int i = 0; i < 6; i++) {
    faces_[i] = pool.array<uint16_t>((size_t)FACE_N * FACE_N);
    if (!faces_[i]) return false;
    for (int k = 0; k < FACE_N * FACE_N; k++) faces_[i][k] = g2::packRgb565Swapped(0.6f, 0.75f, 0.95f);
  }
  verts_ = pool.array<g3::Vertex>((size_t)FACES_MAX * FACE_VERTS);
  idx_ = pool.array<uint16_t>((size_t)FACES_MAX * FACE_IDX);
  if (!verts_ || !idx_) return false;
  for (int s = 0; s < 2; s++) {
    sphere_[s] = pool.array<uint16_t>((size_t)SPHERE_N * SPHERE_N);
    if (!sphere_[s]) return false;
    for (int k = 0; k < SPHERE_N * SPHERE_N; k++) sphere_[s][k] = g2::packRgb565Swapped(0.6f, 0.75f, 0.95f);
    sphereTex_[s] = {g3::PixelFormat::RGB565_SWAPPED, SPHERE_N, SPHERE_N, SPHERE_N * 2, sphere_[s]};
    mat_[s] = {{0.5f, 0.7f, 1.0f, 1}, {1, 1, 1, 1}, &sphereTex_[s], g3::BlendMode::NONE, 0, 0, 0,
               g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP};
  }
  for (int i = 0; i < 8; i++) turned_[i] = mat4f::identity();
  return true;
}

vec3f Cubes::faceForward(int face) { return FACE_FWD[face]; }
vec3f Cubes::faceUp(int face) { return FACE_UP[face]; }

// Two passes of a 3 x 3 box blur over one face (scratch: FACE_N x FACE_N)
void Cubes::blurFace(uint16_t *face, uint16_t *scratch) {
  for (int pass = 0; pass < 2; pass++) {
    for (int y = 0; y < FACE_N; y++) {
      for (int x = 0; x < FACE_N; x++) {
        int r = 0, g = 0, b = 0;
        for (int dy = -1; dy <= 1; dy++) {
          const int yy = y + dy < 0 ? 0 : (y + dy >= FACE_N ? FACE_N - 1 : y + dy);
          for (int dx = -1; dx <= 1; dx++) {
            const int xx = x + dx < 0 ? 0 : (x + dx >= FACE_N ? FACE_N - 1 : x + dx);
            const uint16_t e = g2::bswap16(face[yy * FACE_N + xx]);
            r += e >> 11;
            g += (e >> 5) & 63;
            b += e & 31;
          }
        }
        scratch[y * FACE_N + x] =
            g2::bswap16((uint16_t)((((r + 4) / 9) << 11) | (((g + 4) / 9) << 5) | ((b + 4) / 9)));
      }
    }
    for (int i = 0; i < FACE_N * FACE_N; i++) face[i] = scratch[i];
  }
}

uint16_t Cubes::lookup(const vec3f &d) const {
  const float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
  int face;
  float w;
  if (ax >= ay && ax >= az) {
    face = d.x > 0 ? 0 : 1;
    w = ax;
  } else if (ay >= az) {
    face = d.y > 0 ? 2 : 3;
    w = ay;
  } else {
    face = d.z > 0 ? 4 : 5;
    w = az;
  }
  if (w <= 1e-6f) return faces_[face][0];
  const float k = (0.5f * FACE_N) / w;
  int u = (int)(g3::dot(d, FACE_RIGHT[face]) * k + 0.5f * FACE_N);
  int v = (int)(0.5f * FACE_N - g3::dot(d, FACE_UP[face]) * k);
  u = u < 0 ? 0 : (u >= FACE_N ? FACE_N - 1 : u);
  v = v < 0 ? 0 : (v >= FACE_N ? FACE_N - 1 : v);
  return faces_[face][v * FACE_N + u];
}

void Cubes::updateSphereMap(const Frame &f, int slot) {
  // The renderer maps the view-space reflection R to u = 0.5 + 0.5 R.x,
  // v = 0.5 - 0.5 R.y; the hemisphere facing the camera (R.z >= 0) is what
  // the visible faces reflect. Every other row is refilled per frame (the
  // camera moves slowly), and outside the disc the rim's texel is repeated.
  // The rows not redone are the previous frame's: when that frame used the
  // other slot, its map is copied over first.
  uint16_t *sphere = sphere_[slot];
  if (slot != sphereSlot_) {
    std::memcpy(sphere, sphere_[sphereSlot_], sizeof(uint16_t) * SPHERE_N * SPHERE_N);
    sphereSlot_ = slot;
  }
  const vec3f cr = f.cam.right, cu = f.cam.up, cf = f.cam.forward;
  const int j0 = sphereRow_;
  sphereRow_ ^= 1;
  for (int j = j0; j < SPHERE_N; j += 2) {
    uint16_t *row = sphere + j * SPHERE_N;
    const float ry = 1 - (j + 0.5f) / SPHERE_N * 2;
    const float ry2 = ry * ry;
    // The disc's span on this row
    const float half = ry2 < 1.0f ? std::sqrt(1.0f - ry2) : 0.0f;
    int i0 = (int)((1.0f - half) * 0.5f * SPHERE_N), i1 = (int)((1.0f + half) * 0.5f * SPHERE_N);
    if (i0 < 0) i0 = 0;
    if (i1 >= SPHERE_N) i1 = SPHERE_N - 1;
    if (i0 > i1) {
      i0 = i1 = SPHERE_N / 2;
    }
    for (int i = i0; i <= i1; i++) {
      float rx = (i + 0.5f) / SPHERE_N * 2 - 1;
      float rr = rx * rx + ry2, rz, ryy = ry;
      if (rr >= 1.0f) {
        const float inv = 1.0f / std::sqrt(rr);
        rx *= inv;
        ryy *= inv;
        rz = 0;
      } else {
        rz = std::sqrt(1.0f - rr);
      }
      const vec3f d = {cr.x * rx + cu.x * ryy - cf.x * rz, cr.y * rx + cu.y * ryy - cf.y * rz,
                       cr.z * rx + cu.z * ryy - cf.z * rz};
      row[i] = lookup(d);
    }
    for (int i = 0; i < i0; i++) row[i] = row[i0];
    for (int i = i1 + 1; i < SPHERE_N; i++) row[i] = row[i1];
  }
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

void Cubes::build(g3::Graphics3D &r, const Frame &f, int slot) {
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.setMaterial(mat_[slot]);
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
      g3::Vertex *vt = verts_ + (size_t)nf * FACE_VERTS;
      uint16_t *ix = idx_ + (size_t)nf * FACE_IDX;
      const int stride = divs + 1;
      for (int j = 0; j <= divs; j++) {
        for (int k = 0; k <= divs; k++) {
          const float s = (2.0f * k / divs - 1.0f) * h, t = (2.0f * j / divs - 1.0f) * h;
          vt[j * stride + k] = {n * h + u * s + v * t, n, {0, 0}, g3::VERTEX_WHITE};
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
