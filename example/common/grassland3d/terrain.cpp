#include "terrain.hpp"

#include <cstdio>

namespace grassland3d {

namespace {

constexpr int TEX_N = 64;
// The innermost ring is fine so that the triangles dropped for crossing the
// near plane (right under the camera) leave no visible hole
constexpr float RING_CELL[Terrain::RINGS] = {0.5f, 2.0f, 8.0f, 32.0f};
constexpr float RING_SNAP[Terrain::RINGS] = {2.0f, 8.0f, 32.0f, 32.0f};
// Average color of the ground texture, and the color of the coarse rings
constexpr colorf GRASS = {0.30f, 0.62f, 0.16f, 1};

const g3::Material MAT_GROUND_FLAT = {
    {1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
    g3::MaterialFlags::VERTEX_COLOR};

// Value noise on a lattice of `period` cells (tileable)
float tileNoise(float x, float y, int period, uint32_t seed) {
  const float fx0 = std::floor(x), fy0 = std::floor(y);
  int xi = (int)fx0 % period, yi = (int)fy0 % period;
  if (xi < 0) xi += period;
  if (yi < 0) yi += period;
  const int xj = (xi + 1) % period, yj = (yi + 1) % period;
  float fx = x - fx0, fy = y - fy0;
  fx = fx * fx * (3 - 2 * fx);
  fy = fy * fy * (3 - 2 * fy);
  const float n0 = lerp(hash01(xi, yi, seed), hash01(xj, yi, seed), fx);
  const float n1 = lerp(hash01(xi, yj, seed), hash01(xj, yj, seed), fx);
  return lerp(n0, n1, fy);
}

float snapTo(float v, float step) { return std::floor(v / step + 0.5f) * step; }

}  // namespace

bool Terrain::init(Pool &pool, const colorf &flatLight, const colorf &shadowColor) {
  verts_ = pool.array<g3::Vertex>((size_t)RINGS * RING_VERTS);
  indices_ = pool.array<uint16_t>((size_t)CELLS * CELLS * 12);
  base_ = pool.array<colorf>((size_t)RINGS * VERTS * VERTS);
  inView_ = pool.array<float>((size_t)VERTS * VERTS);
  if (!verts_ || !base_ || !indices_ || !inView_) return false;
  for (int k = 0; k < TINT_LEVELS; k++) {
    groundTex_[k] = pool.array<uint16_t>((size_t)TEX_N * TEX_N);
    if (!groundTex_[k]) return false;
  }

  // Tileable grass texture whose average is GRASS under the flat light
  // (the textured rings are unlit, so the light is baked in; the rings
  // around them are lit on the CPU from the same GRASS): blotches of two
  // scales and fine streaks
  const colorf lit = {GRASS.r * flatLight.r, GRASS.g * flatLight.g, GRASS.b * flatLight.b, 1};
  for (int y = 0; y < TEX_N; y++) {
    for (int x = 0; x < TEX_N; x++) {
      const float u = (float)x / TEX_N, v = (float)y / TEX_N;
      const float a = tileNoise(u * 16, v * 16, 16, 101);
      const float b = tileNoise(u * 32, v * 32, 32, 102);
      const float s = tileNoise(u * 64, v * 64, 64, 103);
      const float k = 0.975f + 0.1f * a + 0.1f * (b - 0.5f) + 0.05f * (s - 0.5f);
      const float yellow = 0.08f * (b - 0.5f);
      const colorf c = {clampf(lit.r * k + yellow, 0, 1), clampf(lit.g * k, 0, 1),
                        clampf(lit.b * k - yellow * 0.5f, 0, 1), 1};
      // The same texel in every shade of the cloud shadow
      for (int lv = 0; lv < TINT_LEVELS; lv++) {
        const colorf t = lerp({1, 1, 1, 1}, shadowColor, (float)lv / (TINT_LEVELS - 1));
        groundTex_[lv][y * TEX_N + x] = g2::packRgb565Swapped(c.r * t.r, c.g * t.g, c.b * t.b);
      }
    }
  }
  for (int lv = 0; lv < TINT_LEVELS; lv++) {
    texGround_[lv] = {g3::PixelFormat::RGB565_SWAPPED, TEX_N, TEX_N, TEX_N * 2, groundTex_[lv]};
    matTex_[lv] = {{1, 1, 1, 1}, {1, 1, 1, 1}, &texGround_[lv], g3::BlendMode::NONE, 0, 0, 0,
                   g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR};
  }
  return true;
}

void Terrain::build(g3::Graphics3D &r, const Frame &f, bool textured) {
  frame_++;
  // An untextured build (an off-screen view from far up) has no use for the
  // fine rings
  for (int level = textured ? 0 : 2; level < RINGS; level++) buildRing(r, f, level, textured);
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

void Terrain::buildRing(g3::Graphics3D &r, const Frame &f, int level, bool textured) {
  const Camera &cam = f.cam;
  const float cell = RING_CELL[level];
  const float half = cell * CELLS * 0.5f;
  const float cx = snapTo(cam.eye.x, RING_SNAP[level]);
  const float cz = snapTo(cam.eye.z, RING_SNAP[level]);
  const float x0 = cx - half, z0 = cz - half;
  g3::Vertex *vb = verts_ + (size_t)level * RING_VERTS;
  const bool inner = level <= 1 && textured;
  const bool edgeFit = level < RINGS - 1;  // outer edge follows the coarser ring
  const float cosLimit = cam.cosHalfFovX(0.4f);
  // The horizontal test means nothing to a camera looking up or down:
  // everything is in view then
  const bool allInView = std::fabs(cam.forward.y) > 0.8f;

  // Heights, normals and ground colors: the ring moves in steps, so they
  // are kept until it does (the noise is what costs)
  colorf *base = base_ + (size_t)level * VERTS * VERTS;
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
        v.uv = {x * 0.5f, z * 0.5f};  // the 64-texel tile every 2 m
        // Slight variation of the green, flowers tint the far fields
        const float var = 0.9f + 0.2f * valueNoise(x / 40.0f, z / 40.0f, 51);
        const float fl = World::flowerDensity(x, z) * 0.35f;
        base[j * VERTS + i] = {GRASS.r * var + fl * 0.5f, GRASS.g * var + fl * 0.15f,
                               GRASS.b * var, 1};
      }
    }
  }

  // Per frame: the view test; the lighting, the haze and the cloud shadows
  // every frame on the nearest ring, every second on the next and every
  // fourth on the far ones, where they change slowly
  const bool recolor = fresh || level == 0 || !textured ||
                       ((frame_ + (uint32_t)level) & (level < 2 ? 1u : 3u)) == 0;
  for (int j = 0; j < VERTS; j++) {
    for (int i = 0; i < VERTS; i++) {
      g3::Vertex &v = vb[j * VERTS + i];
      inView_[j * VERTS + i] = allInView || cam.inHorizontalFov(v.position, cosLimit) ? 1.0f : 0.0f;
      if (!recolor) continue;
      if (inner) {
        // Unlit and white: the texels go to the screen as they are (the
        // renderer copies such spans); the cloud shadow, one value per ring,
        // selects a pre-shaded texture
        v.color = g3::VERTEX_WHITE;
      } else {
        const float x = v.position.x, z = v.position.z;
        const float cover = World::cloudShadow(x, z, f.windPhase);
        const float dx = x - cam.eye.x, dz = z - cam.eye.z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        v.color = g2::makeColorF(f.shade(base[j * VERTS + i], v.normal, dist, cover));
      }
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
  // goes in whole and the water's plate has to sort it)
  const float wl = f.waterLevel;
  int nExtra = 0;
  auto tri = [&](int a, int b, int c) {
    const int ids[3] = {a, b, c};
    int above = 0;
    for (int k = 0; k < 3; k++) above += vb[ids[k]].position.y >= wl ? 1 : 0;
    if (above == 0) return;
    if (above == 3 || nExtra > EXTRA - 2) {
      indices_[n++] = (uint16_t)a; indices_[n++] = (uint16_t)b; indices_[n++] = (uint16_t)c;
      return;
    }
    int poly[4], np = 0;
    for (int e = 0; e < 3; e++) {
      const int i0 = ids[e], i1 = ids[(e + 1) % 3];
      const g3::Vertex &v0 = vb[i0], &v1 = vb[i1];
      const bool in0 = v0.position.y >= wl, in1 = v1.position.y >= wl;
      if (in0) poly[np++] = i0;
      if (in0 != in1) {
        const float t = (wl - v0.position.y) / (v1.position.y - v0.position.y);
        g3::Vertex &nv = vb[VERTS * VERTS + nExtra];
        nv.position = g3::lerp(v0.position, v1.position, t);
        nv.position.y = wl;
        nv.normal = g3::lerp(v0.normal, v1.normal, t);
        nv.uv = {lerp(v0.uv.x, v1.uv.x, t), lerp(v0.uv.y, v1.uv.y, t)};
        const int ti = (int)(t * 256.0f);
        const uint32_t c0 = v0.color, c1 = v1.color;
        const uint32_t rr = (((c0 >> 16) & 255) * (256 - ti) + ((c1 >> 16) & 255) * ti) >> 8;
        const uint32_t gg = (((c0 >> 8) & 255) * (256 - ti) + ((c1 >> 8) & 255) * ti) >> 8;
        const uint32_t bb = ((c0 & 255) * (256 - ti) + (c1 & 255) * ti) >> 8;
        nv.color = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
        poly[np++] = VERTS * VERTS + nExtra;
        nExtra++;
      }
    }
    indices_[n++] = (uint16_t)poly[0]; indices_[n++] = (uint16_t)poly[1]; indices_[n++] = (uint16_t)poly[2];
    if (np == 4) {
      indices_[n++] = (uint16_t)poly[0]; indices_[n++] = (uint16_t)poly[2]; indices_[n++] = (uint16_t)poly[3];
    }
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
  const g3::Material *mat = &MAT_GROUND_FLAT;
  if (inner) {
    // The texture shaded for the cover at the ring's center (the shades are
    // of Frame::shadowColor, the frame's shadowTint() at full cover)
    const float cover = World::cloudShadow(cx, cz, f.windPhase);
    int lv = (int)(cover * (TINT_LEVELS - 1) + 0.5f);
    lv = lv < 0 ? 0 : (lv >= TINT_LEVELS ? TINT_LEVELS - 1 : lv);
    mat = &matTex_[lv];
  }
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vbuf, indices_, mat};
  r.disableParallelLight();
  r.disableEnvironmentLight();
  r.putPrimitive(prim);
}

}  // namespace grassland3d
