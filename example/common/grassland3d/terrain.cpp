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

// Vertex shader of the coarse rings: the vertex color is the ground's own,
// lit, under the cloud shadow and hazed here. The user pointer is the Frame.
void shadeFarGround(const g3::VertexShaderContext &ctx, const g3::Vertex &in, uint16_t,
                    g3::VertexOut &out) {
  const Frame &f = *(const Frame *)ctx.user;
  const vec3f &p = in.position;
  const float dx = p.x - f.cam.eye.x, dz = p.z - f.cam.eye.z;
  const colorf base = {g2::colorR(in.color) / 255.0f, g2::colorG(in.color) / 255.0f,
                       g2::colorB(in.color) / 255.0f, 1};
  const colorf c = f.shade(base, in.normal, std::sqrt(dx * dx + dz * dz),
                           World::cloudShadow(p.x, p.z, f.windPhase));
  out.color = {c.r, c.g, c.b};
}

// How many of n pixels have one shade (16.16 at the first of them, stepping
// by dlv), and which
inline int shadeRun(int32_t lv, int32_t dlv, int n, int &step) {
  step = lv >> 16;
  if (dlv != 0) {
    // Pixels until the shade reaches the next step
    const int32_t left = dlv > 0 ? ((step + 1) << 16) - lv : lv - (step << 16) + 1;
    const int32_t rate = dlv > 0 ? dlv : -dlv;
    const int32_t pixels = (left + rate - 1) / rate;
    if (pixels < n) n = pixels;
  }
  step = step < 0 ? 0 : (step >= Terrain::TINT_LEVELS ? Terrain::TINT_LEVELS - 1 : step);
  return n;
}

// Span shader of the textured rings: the vertex color is the tint of the
// cloud shadow (white in the open). Instead of multiplying the texels by it,
// each run of the span with one step of it is drawn with the texture of that
// shade. The user pointer is the Terrain's GroundShades.
void shadeNearGround(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  const Terrain::GroundShades &s = *(const Terrain::GroundShades *)a.user;
  // The shade in 16.16: 0 at white, TINT_LEVELS - 1 at the full shadow's red
  int32_t lv = (int32_t)(((int64_t)(255 << 16) - a.r) * s.perRed >> 16) + (1 << 15);
  const int32_t dlv = (int32_t)(-(int64_t)a.dr * s.perRed >> 16);
  a.setColor(g3::VERTEX_WHITE);
  while (a.n > 0) {
    int step;
    const int k = shadeRun(lv, dlv, a.n, step);
    a.setTexture(&s.texture[step]);
    if (k == a.n) {
      ctx.drawStandard(a);
      return;
    }
    ctx.drawStandard(a.first(k));
    a.advance(k);
    lv += dlv * k;
  }
}

// Span shader of the beaches in the textured rings: the red of the vertex
// color is the shade, as above, the blue the sandiness (255 grass, 0 wet
// sand). Where grass gives way to sand it does so texel by texel, in the
// order of a noise, so the turf ends in tufts and patches.
void shadeBeach(const g3::SpanShaderContext &ctx, g3::SpanArgs &a) {
  const Terrain::GroundShades &s = *(const Terrain::GroundShades *)a.user;
  if (a.format != g3::PixelFormat::RGB565_SWAPPED) {
    shadeNearGround(ctx, a);
    return;
  }
  uint16_t *out = (uint16_t *)a.row + a.x;
  int32_t lv = (int32_t)(((int64_t)(255 << 16) - a.r) * s.perRed >> 16) + (1 << 15);
  const int32_t dlv = (int32_t)(-(int64_t)a.dr * s.perRed >> 16);
  uint32_t u = (uint32_t)a.u, v = (uint32_t)a.v;
  int32_t code = (255 << 16) - a.b;
  constexpr int32_t ALL = (int32_t)(SAND_ALL * 255.0f);
  while (a.n > 0) {
    int step;
    const int k = shadeRun(lv, dlv, a.n, step);
    const uint16_t *grass = (const uint16_t *)s.texture[step].pixels;
    const uint16_t *const *sand = s.sand[step * Terrain::SAND_SHADES / Terrain::TINT_LEVELS];
    for (int i = 0; i < k; i++) {
      const uint32_t t = ((v >> 16) & (TEX_N - 1)) * TEX_N + ((u >> 16) & (TEX_N - 1));
      const int32_t c = code >> 16;
      if (c <= s.turf[t]) {
        *out++ = grass[t];
      } else {
        // Dry to wet in steps, their edges broken up by the same noise
        int32_t wet = c > ALL ? (c - ALL + (s.turf[t] >> 3)) >> 4 : 0;
        if (wet > Terrain::SAND_WETS - 1) wet = Terrain::SAND_WETS - 1;
        *out++ = sand[wet][t];
      }
      u += (uint32_t)a.du;
      v += (uint32_t)a.dv;
      code -= a.db;
    }
    a.n -= k;
    lv += dlv * k;
  }
}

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
  indices_ = pool.array<uint16_t>(INDICES);
  inView_ = pool.array<float>((size_t)VERTS * VERTS);
  if (!verts_ || !indices_ || !inView_) return false;
  for (int k = 0; k < TINT_LEVELS; k++) {
    groundTex_[k] = pool.array<uint16_t>((size_t)TEX_N * TEX_N);
    if (!groundTex_[k]) return false;
  }
  uint16_t *sandTex = pool.array<uint16_t>((size_t)SAND_SHADES * SAND_WETS * TEX_N * TEX_N);
  if (!sandTex) return false;
  turf_ = pool.array<uint8_t>((size_t)TEX_N * TEX_N);
  if (!turf_) return false;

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
      // The sand, fine grain, in its shades and wetnesses; and the
      // sandiness (0 .. 255 x SAND_ALL) up to which the texel is turf
      const float grain = 0.91f + 0.07f * a + 0.10f * (hash01(x, y, 104) - 0.5f) + 0.06f * b;
      for (int lv = 0; lv < SAND_SHADES; lv++) {
        const colorf t = lerp({1, 1, 1, 1}, shadowColor, (float)lv / (SAND_SHADES - 1));
        for (int w = 0; w < SAND_WETS; w++) {
          const colorf q = lerp(SAND_DRY, SAND_WET, (float)w / (SAND_WETS - 1));
          uint16_t *tex = sandTex + (size_t)(lv * SAND_WETS + w) * TEX_N * TEX_N;
          shades_.sand[lv][w] = tex;
          tex[y * TEX_N + x] = g2::packRgb565Swapped(clampf(q.r * flatLight.r * grain * t.r, 0, 1),
                                                     clampf(q.g * flatLight.g * grain * t.g, 0, 1),
                                                     clampf(q.b * flatLight.b * grain * t.b, 0, 1));
        }
      }
      const float order = clampf(0.5f + 1.1f * (0.45f * a + 0.35f * b + 0.20f * s - 0.5f), 0.04f, 0.96f);
      turf_[y * TEX_N + x] = (uint8_t)(order * SAND_ALL * 255.0f);
    }
  }
  for (int lv = 0; lv < TINT_LEVELS; lv++) {
    shades_.texture[lv] = {g3::PixelFormat::RGB565_SWAPPED, TEX_N, TEX_N, TEX_N * 2, groundTex_[lv]};
  }
  shades_.turf = turf_;
  shades_.perRed = (int32_t)((TINT_LEVELS - 1) * 65536.0f / (255.0f * (1.0f - shadowColor.r)));
  nearShader_ = {nullptr, shadeNearGround, &shades_};
  nearMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &shades_.texture[0], g3::BlendMode::NONE, 0, 0, 0,
              g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR, &nearShader_};
  beachShader_ = {nullptr, shadeBeach, &shades_};
  beachMat_ = nearMat_;
  beachMat_.shader = &beachShader_;
  // Under an even sky the textures go to the screen as they are
  openMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &shades_.texture[0], g3::BlendMode::NONE, 0, 0, 0,
              g3::MaterialFlags::TEXTURE};
  shadowMat_ = openMat_;
  shadowMat_.texture = &shades_.texture[TINT_LEVELS - 1];
  fullShadow_ = g2::makeColorF(shadowColor) | 255u;
  farShader_ = {shadeFarGround, nullptr, nullptr};  // the Frame is set by build()
  farMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
             g3::MaterialFlags::VERTEX_COLOR, &farShader_};
  return true;
}

void Terrain::build(g3::Graphics3D &r, const Frame &f) {
  farShader_.user = (void *)&f;
  for (int level = 0; level < RINGS; level++) buildRing(r, f, level);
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

void Terrain::buildRing(g3::Graphics3D &r, const Frame &f, int level) {
  const Camera &cam = f.cam;
  const float cell = RING_CELL[level];
  const float half = cell * CELLS * 0.5f;
  const float cx = snapTo(cam.eye.x, RING_SNAP[level]);
  const float cz = snapTo(cam.eye.z, RING_SNAP[level]);
  const float x0 = cx - half, z0 = cz - half;
  g3::Vertex *vb = verts_ + (size_t)level * RING_VERTS;
  const bool inner = level <= 1;
  const bool edgeFit = level < RINGS - 1;  // outer edge follows the coarser ring
  const float cosLimit = cam.cosHalfFovX(0.4f);
  // The horizontal test means nothing to a camera looking up or down:
  // everything is in view then
  const bool allInView = std::fabs(cam.forward.y) > 0.8f;

  // Heights, normals and ground colors: the ring moves in steps, so they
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
        v.uv = {x * 0.5f, z * 0.5f};  // the 64-texel tile every 2 m
        // Slight variation of the green, flowers tint the far fields (the
        // textured rings replace it by the tint of the cloud shadow below)
        const float var = 0.9f + 0.2f * valueNoise(x / 40.0f, z / 40.0f, 51);
        const float fl = World::flowerDensity(x, z) * 0.35f;
        const float sand = World::sandiness(x, z, h);
        sand_[level][j * VERTS + i] = (uint8_t)(sand * 255.0f + 0.5f);
        v.color = g2::makeColorF(World::sandy(
            {GRASS.r * var + fl * 0.5f, GRASS.g * var + fl * 0.15f, GRASS.b * var, 1}, sand));
      }
    }
  }

  // Per frame: the view test, and the cloud shadow on the textured rings (the
  // coarse ones are shaded by their vertex shader)
  for (int j = 0; j < VERTS; j++) {
    for (int i = 0; i < VERTS; i++) {
      g3::Vertex &v = vb[j * VERTS + i];
      inView_[j * VERTS + i] = allInView || cam.inHorizontalFov(v.position, cosLimit) ? 1.0f : 0.0f;
      if (!inner) continue;
      const float cover = World::cloudShadow(v.position.x, v.position.z, f.windPhase);
      const g2::Color tint = cover > 0 ? g2::makeColorF(f.shadowTint(cover)) : g3::VERTEX_WHITE;
      v.color = (tint | 255u) - sand_[level][j * VERTS + i];  // the blue: see shadeBeach()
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
    nv.normal = g3::lerp(v0.normal, v1.normal, t);
    nv.uv = {lerp(v0.uv.x, v1.uv.x, t), lerp(v0.uv.y, v1.uv.y, t)};
    if (inner) {
      // The tint between the two, and wet sand
      const int ti = (int)(t * 256.0f);
      const uint32_t c0 = v0.color, c1 = v1.color;
      const uint32_t rr = (((c0 >> 16) & 255) * (256 - ti) + ((c1 >> 16) & 255) * ti) >> 8;
      const uint32_t gg = (((c0 >> 8) & 255) * (256 - ti) + ((c1 >> 8) & 255) * ti) >> 8;
      nv.color = 0xFF000000u | (rr << 16) | (gg << 8);
    } else {
      nv.color = shore ? g2::makeColorF(SAND_WET) : (v0.position.y > v1.position.y ? v0 : v1).color;
    }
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
  r.disableParallelLight();
  r.disableEnvironmentLight();
  auto put = [&](int first, int end, const g3::Material &mat) {
    if (first == end) return;
    r.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(end - first), &vbuf,
                    indices_ + first, &mat});
  };
  if (!inner) {
    put(0, n, farMat_);
    return;
  }
  // The textured rings, in runs of triangles wholly in the open, wholly in
  // the shadow, across its edge or with sand: only the last two need a span
  // shader
  auto materialOf = [&](int k) -> const g3::Material & {
    const g2::Color c = vb[indices_[k]].color, c1 = vb[indices_[k + 1]].color, c2 = vb[indices_[k + 2]].color;
    if ((c & c1 & c2 & 255u) != 255u) return beachMat_;
    if (c != c1 || c != c2) return nearMat_;
    return c == g3::VERTEX_WHITE ? openMat_ : c == fullShadow_ ? shadowMat_ : nearMat_;
  };
  int first = 0;
  for (int k = 3; k < n; k += 3) {
    if (&materialOf(k) == &materialOf(first)) continue;
    put(first, k, materialOf(first));
    first = k;
  }
  put(first, n, materialOf(first));
}

}  // namespace grassland3d
