#include "terrain.hpp"

namespace grassland3d {

namespace {

// The innermost ring is fine so that the triangles dropped for crossing the
// near plane (right under the camera) leave no visible hole
constexpr float RING_CELL[Terrain::RINGS] = {0.5f, 2.0f, 8.0f, 32.0f};
constexpr float RING_SNAP[Terrain::RINGS] = {2.0f, 8.0f, 32.0f, 32.0f};

float snapTo(float v, float step) { return std::floor(v / step + 0.5f) * step; }

}  // namespace

bool Terrain::init(Pool &pool) {
  verts_ = pool.array<g3::Vertex>((size_t)RINGS * RING_VERTS);
  indices_ = pool.array<uint16_t>(INDICES);
  inView_ = pool.array<float>((size_t)VERTS * VERTS);
  if (!verts_ || !indices_ || !inView_) return false;
  return true;
}

void Terrain::build(g3::Graphics3D &r, const Frame &f, const g3::Material &grass) {
  r.disableParallelLight();
  r.disableEnvironmentLight();
  for (int level = 0; level < RINGS; level++) buildRing(r, f, grass, level);
}

float Terrain::heightAt(float x, float z) const {
  for (int level = 0; level < RINGS; level++) {
    if (!ringBuilt_[level]) continue;
    const float cell = RING_CELL[level];
    const float half = cell * CELLS * 0.5f;
    const float u = (x - (ringCx_[level] - half)) / cell, v = (z - (ringCz_[level] - half)) / cell;
    if (u < 0 || v < 0 || u >= CELLS || v >= CELLS) continue;
    const int i = (int)u, j = (int)v;
    const float fu = u - i, fv = v - j;
    const g3::Vertex *vb = verts_ + (size_t)level * RING_VERTS + j * VERTS + i;
    const float ha = vb[0].position.y, hb = vb[1].position.y;
    const float hc = vb[VERTS].position.y, hd = vb[VERTS + 1].position.y;
    // On the triangle the cell is drawn with (see buildRing), so that what
    // stands on the ground meets it exactly, however coarse the ring
    if ((i + j) & 1) {
      // Split along b-c
      return fu + fv < 1.0f ? ha + (hb - ha) * fu + (hc - ha) * fv
                            : hd + (hc - hd) * (1.0f - fu) + (hb - hd) * (1.0f - fv);
    }
    // Split along a-d
    return fu > fv ? ha + (hb - ha) * fu + (hd - hb) * fv : ha + (hc - ha) * fv + (hd - hc) * fu;
  }
  return World::heightAt(x, z);
}

void Terrain::buildRing(g3::Graphics3D &r, const Frame &f, const g3::Material &grass, int level) {
  const Camera &cam = f.cam;
  const float cell = RING_CELL[level];
  const float half = cell * CELLS * 0.5f;
  const float cx = snapTo(cam.eye.x, RING_SNAP[level]);
  const float cz = snapTo(cam.eye.z, RING_SNAP[level]);
  const float x0 = cx - half, z0 = cz - half;
  g3::Vertex *vb = verts_ + (size_t)level * RING_VERTS;
  const bool inner = level <= 1;  // its cells resolve a beach
  const bool edgeFit = level < RINGS - 1;  // outer edge follows the coarser ring
  const float cosLimit = cam.cosHalfFovX(0.4f);
  // The horizontal test means nothing to a camera looking up or down:
  // everything is in view then
  const bool allInView = std::fabs(cam.forward.y) > 0.8f;

  // Heights, normals and sand: the ring moves in steps, so they
  // are kept until it does (the noise is what costs)
  const bool fresh = !ringBuilt_[level] || ringCx_[level] != cx || ringCz_[level] != cz;
  if (fresh) {
    ringBuilt_[level] = true;
    ringCx_[level] = cx;
    ringCz_[level] = cz;
    for (int j = 0; j < VERTS; j++) {
      for (int i = 0; i < VERTS; i++) {
        const float x = x0 + i * cell, z = z0 + j * cell;
        float h;
        vec3f n;
        const bool onEdge = i == 0 || i == CELLS || j == 0 || j == CELLS;
        if (edgeFit && onEdge && (i & 3) + (j & 3) != 0) {
          // Between two vertices of the coarser ring (4 cells apart): the
          // coarser surface is linear there
          const bool alongX = (j == 0 || j == CELLS);
          const int k = alongX ? i : j;
          const int k0 = k & ~3, k1 = k0 + 4;
          const float t = (float)(k - k0) * 0.25f;
          const float ax = alongX ? x0 + k0 * cell : x, az = alongX ? z : z0 + k0 * cell;
          const float bx = alongX ? x0 + k1 * cell : x, bz = alongX ? z : z0 + k1 * cell;
          h = lerp(World::heightAt(ax, az), World::heightAt(bx, bz), t);
          n = g3::normalize(g3::lerp(World::normalAt(ax, az), World::normalAt(bx, bz), t));
        } else {
          h = World::heightAt(x, z);
          n = World::normalAt(x, z);
        }
        g3::Vertex &v = vb[j * VERTS + i];
        v.position = {x, h, z};
        v.normal = n;
        v.uv = {0, 0};
        sand_[level][j * VERTS + i] = (uint8_t)(World::sandiness(x, z, h) * 255.0f + 0.5f);
      }
    }
  }

  // Per frame: the view test, and what the shader of the grass needs
  for (int j = 0; j < VERTS; j++) {
    for (int i = 0; i < VERTS; i++) {
      g3::Vertex &v = vb[j * VERTS + i];
      inView_[j * VERTS + i] = allInView || cam.inHorizontalFov(v.position, cosLimit) ? 1.0f : 0.0f;
      v.color = Grass::vertexColor(f, v.position, v.normal, sand_[level][j * VERTS + i] / 255.0f);
    }
  }

  // Cells: skip the hole of the finer ring and the cells behind the camera
  int hole0 = -1, hole1 = -1;
  if (level > 0) {
    const float fcell = RING_CELL[level - 1], fhalf = fcell * CELLS * 0.5f;
    const float fx = snapTo(cam.eye.x, RING_SNAP[level - 1]) - fhalf;
    const float fz = snapTo(cam.eye.z, RING_SNAP[level - 1]) - fhalf;
    hole0 = (int)std::floor((fx - x0) / cell + 0.5f);
    hole1 = (int)std::floor((fz - z0) / cell + 0.5f);
  }
  const int holeCells = (int)(RING_CELL[level > 0 ? level - 1 : 0] * CELLS / cell + 0.5f);
  int n = 0;
  // A triangle of the grid, cut at the water level: whole when above it,
  // left out when under it, otherwise clipped to the plane (the crossing
  // points go after the grid's vertices; when they run out the triangle
  // goes in whole and the water's plate has to sort it). In the coarse
  // rings, whose cells are wider than a beach, it is cut once more where
  // the beach ends, so that the sand does not run up to the next vertex.
  const float wl = f.waterLevel;
  int nExtra = 0;
  // The point of the edge from v0 to v1 at height y
  auto cut = [&](int i0, int i1, float y, bool shore) {
    const g3::Vertex &v0 = vb[i0], &v1 = vb[i1];
    const float t = (y - v0.position.y) / (v1.position.y - v0.position.y);
    const int at = VERTS * VERTS + nExtra++;
    g3::Vertex &nv = vb[at];
    nv.position = g3::lerp(v0.position, v1.position, t);
    nv.position.y = y;
    nv.normal = g3::normalize(g3::lerp(v0.normal, v1.normal, t));
    nv.uv = {0, 0};
    nv.color = Grass::vertexColor(f, nv.position, nv.normal, shore ? 1.0f : 0.0f);  // wet sand or grass
    return at;
  };
  // Cut a polygon at height y: what lies above it into `up`, below into `down`
  auto split = [&](const int *poly, int np, float y, bool shore, int *up, int &nu, int *down, int &nd) {
    nu = nd = 0;
    for (int e = 0; e < np; e++) {
      const int i0 = poly[e], i1 = poly[(e + 1) % np];
      const float h0 = vb[i0].position.y, h1 = vb[i1].position.y;
      if (h0 >= y) up[nu++] = i0; else down[nd++] = i0;
      if ((h0 >= y) != (h1 >= y)) {
        const int at = h0 == y ? i0 : h1 == y ? i1 : cut(i0, i1, y, shore);
        if (at != i0 && at != i1) up[nu++] = at;
        down[nd++] = at;
      }
    }
  };
  auto fan = [&](const int *poly, int np) {
    for (int k = 2; k < np && n + 3 <= INDICES; k++) {
      indices_[n++] = (uint16_t)poly[0];
      indices_[n++] = (uint16_t)poly[k - 1];
      indices_[n++] = (uint16_t)poly[k];
    }
  };
  const float sandTop = wl + SAND_END;
  auto tri = [&](int a, int b, int c) {
    const int ids[3] = {a, b, c};
    const float ha = vb[a].position.y, hb = vb[b].position.y, hc = vb[c].position.y;
    const float lo = std::fmin(ha, std::fmin(hb, hc)), hi = std::fmax(ha, std::fmax(hb, hc));
    if (hi < wl) return;
    const bool beach = !inner && lo < sandTop && hi > sandTop;
    if ((lo >= wl && !beach) || nExtra > EXTRA - 4 || n > INDICES - 18) {
      fan(ids, 3);
      return;
    }
    int dry[8], under[8], grass[8], sand[8], nd = 3, nu, ng, ns;
    if (lo < wl) split(ids, 3, wl, true, dry, nd, under, nu);
    else dry[0] = a, dry[1] = b, dry[2] = c;
    if (!beach) {
      fan(dry, nd);
      return;
    }
    split(dry, nd, sandTop, false, grass, ng, sand, ns);
    fan(grass, ng);
    fan(sand, ns);
  };
  for (int j = 0; j < CELLS; j++) {
    for (int i = 0; i < CELLS; i++) {
      if (level > 0 && i >= hole0 && i < hole0 + holeCells && j >= hole1 &&
          j < hole1 + holeCells) {
        continue;
      }
      const int a = j * VERTS + i, b = a + 1, c = a + VERTS, d = c + 1;
      if (inView_[a] + inView_[b] + inView_[c] + inView_[d] == 0) {
        // Behind or beside the camera, unless it is the cell under it
        const float px = x0 + (i + 0.5f) * cell, pz = z0 + (j + 0.5f) * cell;
        const float dx = px - cam.eye.x, dz = pz - cam.eye.z;
        if (dx * dx + dz * dz > cell * cell * 2.5f) continue;
      }
      // Front faces: seen from above (+Y)
      if ((i + j) & 1) {
        tri(a, c, b);
        tri(b, c, d);
      } else {
        tri(a, c, d);
        tri(a, d, b);
      }
    }
  }
  if (n == 0) return;

  g3::VertexBuffer vbuf = {(uint16_t)(VERTS * VERTS + nExtra), vb};
  r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vbuf, indices_, &grass});
}

}  // namespace grassland3d
