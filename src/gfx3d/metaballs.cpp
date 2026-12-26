// Metaballs for Graphics3D: Graphics3D::putMetaballs().
//
// The field of the balls is sampled on a lattice of cubic cells, two slices of
// samples at a time, and its surface is turned into triangles by "surface
// nets": every cell the surface passes through gets one vertex, and every edge
// of the lattice whose ends lie on different sides a quad between the vertices
// of the four cells around it. That takes no table of cases, and each vertex is
// then moved onto the surface and given the normal of the field there.
//
// Two slices of samples and the vertices of two layers of cells are all that is
// held; they lie in the free part of the triangle buffer (beginScratch()).

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace shapoco::gfx3d {

namespace {

// Cells grow by this factor when they do not fit (about four steps to twice
// the size): in steps, so that the lattice does not change with every frame
constexpr float COARSER = 1.1892071f;
constexpr int COARSER_MAX = 160;  // steps tried
constexpr float REACH_MIN = 1.1f, REACH_MAX = 4.0f;
constexpr int GRID_MAX = 1000;  // cells along x and y
constexpr uint16_t NO_VERTEX = 0xFFFF;
constexpr int INDICES = 384;                  // of a primitive: whole quads
constexpr int FLAT_VERTICES = 64;             // the same, with a normal per quad

// The bits of a sample: negative outside of the surface
typedef int32_t __attribute__((may_alias)) sample_bits_t;

struct Ball {
  vec3f c;
  float r2, invR2;  // of the influence
  float w;          // the field is w (1 - d^2 / r2)^2, 1 on the surface
};
struct Range {
  int16_t lo, hi;  // lo > hi: empty
};

struct Mesher {
  Graphics3D *g;
  float cell;
  bool flat;
  int x0, y0, z0, nx, ny, nz;  // the first sample and the number of cells
  Ball *balls;
  int count;
  uint16_t *active;  // the balls that reach the current layer of cells
  int activeCount;
  float *samples[2];  // field - 1, (nx + 1) x (ny + 1), by the parity of z
  Range *rows[2];     // where balls reach, per row of samples
  uint16_t *ids[2];   // the vertex of each cell, by the parity of its layer
  Range *cellRows;    // of the current layer: the cells looked at
  // Vertices of the layers: the even ones from the start on, the odd ones
  // from the end down
  Vertex *vertices;
  int capacity, used[2];
  VertexBuffer buffer, flatBuffer;
  Vertex *flatVertices;
  uint16_t *indices;
  int indexCount, flatCount;

  // Bytes of everything but the vertices
  static size_t fixedBytes(int nx, int ny, int count) {
    const size_t s = (size_t)(nx + 1) * (ny + 1), c = (size_t)nx * ny;
    return s * 2 * sizeof(float) + (size_t)(ny + 1) * 3 * sizeof(Range) +
           count * (sizeof(Ball) + sizeof(uint16_t)) + c * 2 * sizeof(uint16_t) +
           INDICES * sizeof(uint16_t) + FLAT_VERTICES * sizeof(Vertex) + 16;
  }

  // Lay the memory out; the balls are there already, at its start
  void place(uint8_t *mem, size_t bytes) {
    uint8_t *p = mem + (size_t)count * sizeof(Ball);
    auto take = [&p](size_t n) {
      uint8_t *q = p;
      p += n;
      return q;
    };
    const size_t s = (size_t)(nx + 1) * (ny + 1), c = (size_t)nx * ny;
    flatVertices = (Vertex *)take(FLAT_VERTICES * sizeof(Vertex));
    for (float *&f : samples) f = (float *)take(s * sizeof(float));
    for (Range *&r : rows) r = (Range *)take((size_t)(ny + 1) * sizeof(Range));
    cellRows = (Range *)take((size_t)(ny + 1) * sizeof(Range));
    for (uint16_t *&i : ids) i = (uint16_t *)take(c * sizeof(uint16_t));
    active = (uint16_t *)take((size_t)count * sizeof(uint16_t));
    indices = (uint16_t *)take(INDICES * sizeof(uint16_t));
    p = (uint8_t *)(((uintptr_t)p + 3) & ~(uintptr_t)3);
    vertices = (Vertex *)p;
    capacity = (int)std::min((size_t)(mem + bytes - p) / sizeof(Vertex),
                             (size_t)NO_VERTEX);
    used[0] = used[1] = 0;
    buffer = {(uint16_t)capacity, vertices};
    flatBuffer = {FLAT_VERTICES, flatVertices};
    indexCount = flatCount = 0;
  }

  // Sample the field on slice k. Along a row (1 - d^2 / r2) is a parabola,
  // followed by its differences.
  void sample(int k) {
    float *const out = samples[k & 1];
    Range *const range = rows[k & 1];
    const int side = nx + 1;
    for (int i = 0; i < side * (ny + 1); i++) out[i] = -1.0f;
    for (int j = 0; j <= ny; j++) range[j] = {INT16_MAX, -1};
    const float z = (float)(z0 + k) * cell, invCell = 1.0f / cell;
    for (int i = 0; i < count; i++) {
      const Ball &b = balls[i];
      const float dz = z - b.c.z, disc = b.r2 - dz * dz;
      if (!(disc > 0)) continue;
      const float cx = b.c.x * invCell - (float)x0, cy = b.c.y * invCell - (float)y0;
      const float half = std::sqrt(disc) * invCell;
      const int j0 = std::max(0, (int)std::ceil(cy - half));
      const int j1 = std::min(ny, (int)std::floor(cy + half));
      const float ddt = -2 * cell * cell * b.invR2;
      for (int j = j0; j <= j1; j++) {
        const float dy = ((float)j - cy) * cell, chord = disc - dy * dy;
        if (!(chord > 0)) continue;
        const float reach = std::sqrt(chord) * invCell;
        const int i0 = std::max(0, (int)std::ceil(cx - reach));
        const int i1 = std::min(nx, (int)std::floor(cx + reach));
        if (i0 > i1) continue;
        const float dx = ((float)i0 - cx) * cell;
        float t = (chord - dx * dx) * b.invR2;
        float dt = -(2 * dx + cell) * cell * b.invR2;
        const float w = b.w;
        float *p = out + j * side + i0;
        for (int n = i1 - i0; n >= 0; n--) {
          *p++ += w * t * t;
          t += dt;
          dt += ddt;
        }
        if (w > 0) {
          range[j].lo = (int16_t)std::min<int>(range[j].lo, i0);
          range[j].hi = (int16_t)std::max<int>(range[j].hi, i1);
        }
      }
    }
  }

  // The vertex near p: on the surface (one step of Newton's method along the
  // slope, half a cell at most), with the normal of the field
  void makeVertex(const vec3f &p, Vertex &out) const {
    float f = -1.0f;
    vec3f outwards = {0, 0, 0};
    for (int i = 0; i < activeCount; i++) {
      const Ball &b = balls[active[i]];
      const vec3f d = p - b.c;
      const float t = 1.0f - dot(d, d) * b.invR2;
      if (t <= 0) continue;
      const float wt = b.w * t;
      f += wt * t;
      outwards = outwards + d * (4 * wt * b.invR2);
    }
    const float slope2 = dot(outwards, outwards);
    out.position = p;
    out.normal = {0, 1, 0};
    if (slope2 > 1e-20f) {
      const float inv = 1.0f / std::sqrt(slope2);
      out.normal = outwards * inv;
      out.position =
          p + out.normal * std::clamp(f * inv, -0.5f * cell, 0.5f * cell);
    }
    out.uv = {0, 0};
    out.color = VERTEX_WHITE;
  }

  // The vertices of the cells between slices k and k + 1. False when there is
  // no room for them.
  bool makeVertices(int k) {
    const int parity = k & 1, side = nx + 1;
    const float zNear = (float)(z0 + k) * cell, zFar = zNear + cell;
    activeCount = 0;
    for (int i = 0; i < count; i++) {
      const float d = std::max(std::max(zNear - balls[i].c.z, balls[i].c.z - zFar), 0.0f);
      if (d * d < balls[i].r2) active[activeCount++] = (uint16_t)i;
    }
    used[parity] = 0;
    for (int j = 0; j < ny; j++) {
      const Range &r0 = rows[0][j], &r1 = rows[0][j + 1], &r2 = rows[1][j],
                  &r3 = rows[1][j + 1];
      const int lo = std::min(std::min(r0.lo, r1.lo), std::min(r2.lo, r3.lo));
      const int hi = std::max(std::max(r0.hi, r1.hi), std::max(r2.hi, r3.hi));
      const int first = std::max(0, lo - 1), last = std::min(nx - 1, hi);
      cellRows[j] = {(int16_t)first, (int16_t)last};
      if (hi < 0) {
        cellRows[j] = {0, -1};
        continue;
      }
      const float *const a = samples[parity] + j * side;
      const float *const b = samples[parity ^ 1] + j * side;
      const auto *const ia = (const sample_bits_t *)a;
      const auto *const ib = (const sample_bits_t *)b;
      uint16_t *const id = ids[parity] + j * nx;
      // Are all the corners at x outside, or inside?
      int32_t allOut = ia[first] & ia[first + side] & ib[first] & ib[first + side];
      int32_t anyOut = ia[first] | ia[first + side] | ib[first] | ib[first + side];
      for (int i = first; i <= last; i++) {
        const int32_t s0 = ia[i + 1], s1 = ia[i + 1 + side], s2 = ib[i + 1],
                      s3 = ib[i + 1 + side];
        const int32_t nextOut = s0 & s1 & s2 & s3, nextAny = s0 | s1 | s2 | s3;
        const bool crossed = (allOut & nextOut) >= 0 && (anyOut | nextAny) < 0;
        allOut = nextOut, anyOut = nextAny;
        if (!crossed) continue;
        if (used[0] + used[1] >= capacity) return false;
        // The mean of the points where the surface cuts the cell's edges
        const float v[8] = {a[i], a[i + 1], a[i + side], a[i + side + 1],
                            b[i], b[i + 1], b[i + side], b[i + side + 1]};
        float sum[3] = {0, 0, 0};
        int cuts = 0;
        for (int axis = 0; axis < 3; axis++) {
          const int step = 1 << axis, u = (axis + 1) % 3, w = (axis + 2) % 3;
          for (int e = 0; e < 4; e++) {
            const int from = (e & 1) << u | (e >> 1) << w;
            const float v0 = v[from], v1 = v[from + step];
            if ((v0 < 0) == (v1 < 0)) continue;
            sum[axis] += v0 / (v0 - v1);
            sum[u] += (float)(e & 1);
            sum[w] += (float)(e >> 1);
            cuts++;
          }
        }
        const float inv = 1.0f / (float)cuts;
        const int n = used[parity]++;
        const int at = parity ? capacity - 1 - n : n;
        makeVertex({((float)(x0 + i) + sum[0] * inv) * cell,
                    ((float)(y0 + j) + sum[1] * inv) * cell,
                    ((float)(z0 + k) + sum[2] * inv) * cell},
                   vertices[at]);
        id[i] = (uint16_t)at;
      }
    }
    return true;
  }

  void flush() {
    if (!indexCount) return;
    g->putPrimitive({PrimitiveType::TRIANGLES, 0, (uint16_t)indexCount,
                     flat ? &flatBuffer : &buffer, indices, nullptr});
    indexCount = flatCount = 0;
  }

  // The vertices of a quad, counter-clockwise seen from the side the lattice
  // edge points to; `forward`: that is the outer one
  void quad(int a, int b, int c, int d, bool forward) {
    if (!forward) std::swap(b, d);
    if (flat) {
      Vertex *const v = flatVertices + flatCount;
      v[0] = vertices[a], v[1] = vertices[b], v[2] = vertices[c], v[3] = vertices[d];
      const vec3f n = cross(v[2].position - v[0].position, v[3].position - v[1].position);
      const float n2 = dot(n, n);
      // (a quad without an area keeps the normal of the field)
      const vec3f normal = n2 > 0 ? n * (1.0f / std::sqrt(n2)) : v[0].normal;
      for (int i = 0; i < 4; i++) v[i].normal = normal;
      a = flatCount, b = a + 1, c = a + 2, d = a + 3;
      flatCount += 4;
    }
    uint16_t *const o = indices + indexCount;
    o[0] = o[3] = (uint16_t)a, o[1] = (uint16_t)b, o[2] = o[4] = (uint16_t)c,
    o[5] = (uint16_t)d;
    indexCount += 6;
    if (indexCount == INDICES || flatCount == FLAT_VERTICES) flush();
  }

  // The quads around the lattice edges that start at slice k, those along z
  // to slice k + 1. (The outermost samples are all outside of the surface, so
  // the cells before the first and slice 0 are never asked for.)
  void makeQuads(int k) {
    const int parity = k & 1, side = nx + 1;
    for (int j = 1; j < ny; j++) {
      const auto *const a = (const sample_bits_t *)samples[parity] + j * side;
      const auto *const b = (const sample_bits_t *)samples[parity ^ 1] + j * side;
      const uint16_t *const now = ids[parity] + j * nx;
      const uint16_t *const before = ids[parity ^ 1] + j * nx;
      for (int i = cellRows[j].lo; i <= cellRows[j].hi; i++) {
        const int32_t s = a[i];
        const int32_t x = s ^ a[i + 1], y = s ^ a[i + side], z = s ^ b[i];
        if ((x | y | z) >= 0) continue;
        const bool inside = s >= 0;
        if (z < 0) quad(now[i - 1 - nx], now[i - nx], now[i], now[i - 1], inside);
        if (x < 0) quad(before[i - nx], before[i], now[i], now[i - nx], inside);
        if (y < 0) quad(before[i - 1], now[i - 1], now[i], before[i], inside);
      }
    }
    // The next layer but one takes the place of these vertices
    if (!flat) flush();
  }

  // False when the vertices do not fit
  bool run() {
    sample(0);
    for (int k = 0; k < nz; k++) {
      sample(k + 1);
      if (!makeVertices(k)) return false;
      makeQuads(k);
    }
    flush();
    return true;
  }
};

}  // namespace

float Graphics3D::putMetaballs(const Metaball *balls, int count,
                               const MetaballParams &params) {
  if (!recBase_ || !curMat_ || !balls || count <= 0) return 0;
  uint8_t *mem;
  const size_t space = beginScratch(mem);
  const int triCount = triCount_, triDropped = triDropped_;
  const int depthMapTris = depthMapTris_;
  uint8_t *const recTop = recTop_;

  // (a NaN becomes the smallest)
  const float reach =
      params.reach > REACH_MIN ? std::min(params.reach, REACH_MAX) : REACH_MIN;
  const float atSurface = 1 - 1 / (reach * reach);  // 1 - d^2 / r2 there
  Mesher m;
  m.g = this;
  m.flat = params.flat;
  m.balls = (Ball *)mem;
  m.count = 0;
  constexpr float FAR = 1e15f;
  vec3f lo = {FAR, FAR, FAR}, hi = {-FAR, -FAR, -FAR};
  float area = 0, largest = 0;  // the area over 4 pi
  bool fits = true;
  for (int i = 0; i < count; i++) {
    const Metaball &b = balls[i];
    // (written so that a NaN is left out too)
    if (!(b.radius > 0) || !(b.radius < FAR) || b.strength == 0 ||
        !(std::fabs(b.strength) < FAR) ||
        !(std::fabs(b.center.x) + std::fabs(b.center.y) + std::fabs(b.center.z) < FAR)) {
      continue;
    }
    if ((size_t)(m.count + 1) * sizeof(Ball) > space || m.count == INT16_MAX) {
      fits = false;
      break;
    }
    const float r = b.radius * reach;
    m.balls[m.count++] = {b.center, r * r, 1 / (r * r), b.strength / (atSurface * atSurface)};
    if (b.strength < 0) continue;
    lo = {std::min(lo.x, b.center.x - r), std::min(lo.y, b.center.y - r), std::min(lo.z, b.center.z - r)};
    hi = {std::max(hi.x, b.center.x + r), std::max(hi.y, b.center.y + r), std::max(hi.z, b.center.z + r)};
    largest = std::max(largest, b.radius);
    // Of the ball alone, which a strength above 1 makes larger
    const float s = std::max(1.0f, b.strength);
    area += r * r * (1 - atSurface / std::sqrt(s));
  }
  if (largest <= 0 && fits) return 0;  // nothing that has a surface

  // The smallest cells, from the size asked for on, whose triangles and
  // working memory should fit; if they turn out not to, what was put is taken
  // back and larger ones are tried
  const float facing = curMat_->flags & MaterialFlags::DOUBLE_SIDED ? 3.2f : 1.6f;
  bool textured = curMat_->texture != nullptr;
#if SHAPOGFX3D_SHADER
  // (coordinates for a shader take the same room)
  if (curMat_->shader && (curMat_->shader->flags & ShaderFlags::UV)) textured = true;
#endif
  const float triBytes = (float)primitiveBytes(true, !m.flat, textured);
  float cell = params.cellSize > 0 ? params.cellSize : largest / 3;
  for (int step = 0; fits && step < COARSER_MAX; step++, cell *= COARSER) {
    if (cell > 2 * largest * reach) break;  // hardly a sample in a ball
    const float inv = 1 / cell;
    const float x0 = std::floor(lo.x * inv), y0 = std::floor(lo.y * inv), z0 = std::floor(lo.z * inv);
    const float nx = std::ceil(hi.x * inv) - x0, ny = std::ceil(hi.y * inv) - y0, nz = std::ceil(hi.z * inv) - z0;
    constexpr float INDEX_MAX = 1e6f;
    if (!(nx <= GRID_MAX && ny <= GRID_MAX && nz <= INDEX_MAX) ||
        !(std::fabs(x0) + std::fabs(y0) + std::fabs(z0) < INDEX_MAX)) {
      continue;
    }
    // A surface has about 1.5 vertices per cell^2 of its area, twice as many
    // triangles, of which about half face the viewer
    const float cells = area * (4 * 3.14159265f) * inv * inv;
    const float triangles = cells * facing * triBytes;
    const float fixed = (float)Mesher::fixedBytes((int)nx, (int)ny, m.count);
    // The vertices of two layers: they are not spread evenly
    const float layers = std::min(2 * nx * ny, 12 * cells / nz + 64);
    if (fixed + layers * sizeof(Vertex) + triangles > (float)space) continue;
    // What nothing is planned for goes to the vertices, up to all they may need
    const float most = fixed + 2 * nx * ny * sizeof(Vertex);
    const size_t bytes = (size_t)std::min(most, (float)space - triangles) & ~(size_t)7;
    m.cell = cell;
    m.x0 = (int)x0, m.y0 = (int)y0, m.z0 = (int)z0;
    m.nx = (int)nx, m.ny = (int)ny, m.nz = (int)nz;
    m.place(mem, bytes);
    recFloor_ = mem + bytes;
    const bool done = m.run();
    recFloor_ = nullptr;
    if (done && triDropped_ == triDropped) return cell;
    // (records and entries only; the entries lie below the scratch memory)
    triCount_ = triCount;
    triDropped_ = triDropped;
    recTop_ = recTop;
    depthMapTris_ = depthMapTris;
    step++, cell *= COARSER;
  }
  triDropped_++;  // no room at all: not to go unnoticed
  return 0;
}

}  // namespace shapoco::gfx3d
