#include "flora.hpp"

namespace grassland3d {

namespace {

constexpr int TREE_TEX = 128, ROCK_TEX = 32, FLOWER_TEX = 32;
constexpr float TREE_EXTENT = 4.4f;  // the impostor spans +-TREE_EXTENT around the trunk
constexpr float ROCK_EXTENT = 1.35f;
constexpr uint16_t KEY = 0x1FF8;  // magenta, RGB565 byte-swapped (0xF81F)

const g3::Material MAT_BARK = {{0.38f, 0.26f, 0.15f, 1}, {0.38f, 0.26f, 0.15f, 1}, nullptr,
                               g3::BlendMode::NONE, 0, 0, 0, 0};
// The crowns carry their greens in the vertex colors; their triangles face
// every which way
const g3::Material MAT_LEAVES = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                 g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
const g3::Material MAT_STEM = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                               g3::MaterialFlags::VERTEX_COLOR};
const g3::Material MAT_ROCK = {{0.93f, 0.91f, 0.87f, 1}, {0.93f, 0.91f, 0.87f, 1}, nullptr,
                               g3::BlendMode::NONE, 0, 0, 0, 0};

// Icosahedron
const float ICO_T = 0.8506508f, ICO_S = 0.5257311f;
const vec3f ICO_V[12] = {{-ICO_S, ICO_T, 0}, {ICO_S, ICO_T, 0}, {-ICO_S, -ICO_T, 0}, {ICO_S, -ICO_T, 0},
                         {0, -ICO_S, ICO_T}, {0, ICO_S, ICO_T}, {0, -ICO_S, -ICO_T}, {0, ICO_S, -ICO_T},
                         {ICO_T, 0, -ICO_S}, {ICO_T, 0, ICO_S}, {-ICO_T, 0, -ICO_S}, {-ICO_T, 0, ICO_S}};
const uint8_t ICO_F[20][3] = {{0, 11, 5}, {0, 5, 1},  {0, 1, 7},   {0, 7, 10}, {0, 10, 11},
                              {1, 5, 9},  {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                              {3, 9, 4},  {3, 4, 2},  {3, 2, 6},   {3, 6, 8},  {3, 8, 9},
                              {4, 9, 5},  {2, 4, 11}, {6, 2, 10},  {8, 6, 7},  {9, 8, 1}};

vec3f roughen(const vec3f &d, uint32_t seed) {
  const float n = fbm(d.x * 1.7f + 5.0f, d.z * 1.7f + d.y * 1.1f, 3, seed);
  const float n2 = fbm(d.y * 3.1f, d.x * 2.9f - d.z * 2.3f, 2, seed + 1);
  return d * (1.0f + 0.22f * n + 0.08f * n2);
}
// The icosahedron subdivided once: 80 triangles on the unit sphere
template <typename F>
void forEachSphereFace(F f) {
  for (int fi = 0; fi < 20; fi++) {
    const vec3f a = ICO_V[ICO_F[fi][0]], b = ICO_V[ICO_F[fi][1]], c = ICO_V[ICO_F[fi][2]];
    const vec3f ab = g3::normalize(a + b), bc = g3::normalize(b + c), ca = g3::normalize(c + a);
    const vec3f tris[4][3] = {{a, ab, ca}, {ab, b, bc}, {ca, bc, c}, {ab, bc, ca}};
    for (int k = 0; k < 4; k++) f(tris[k]);
  }
}

}  // namespace

bool Flora::init(Pool &pool, void *arena, size_t arenaBytes) {
  rockVerts_ = pool.array<g3::Vertex>((size_t)ROCK_VARIANTS * ROCK_TRIS * 3);
  rockIdx_ = pool.array<uint16_t>((size_t)ROCK_TRIS * 3);
  treeVerts_ = pool.array<g3::Vertex>((size_t)TREE_KINDS * TREE_TRIS * 3);
  treeIdx_ = pool.array<uint16_t>((size_t)TREE_TRIS * 3);
  cardVerts_ = pool.array<g3::Vertex>((size_t)CARDS_MAX * 4);
  cardIdx_ = pool.array<uint16_t>((size_t)CARDS_MAX * 6);
  cards_ = pool.array<Card>((size_t)CARDS_MAX);
  stemVerts_ = pool.array<g3::Vertex>((size_t)FLOWERS_MAX * 2);
  stemIdx_ = pool.array<uint16_t>((size_t)FLOWERS_MAX * 2);
  treeTex_[0] = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  treeTex_[1] = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  rockTex_ = pool.array<uint16_t>((size_t)ROCK_TEX * ROCK_TEX);
  flowerTex_ = pool.array<uint16_t>((size_t)FLOWER_TEX * FLOWER_TEX);
  uint16_t *scratch = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  if (!rockVerts_ || !rockIdx_ || !treeVerts_ || !treeIdx_ || !cardVerts_ || !cardIdx_ || !cards_ ||
      !stemVerts_ || !stemIdx_ || !treeTex_[0] || !treeTex_[1] || !rockTex_ || !flowerTex_ || !scratch) {
    return false;
  }
  for (int i = 0; i < ROCK_TRIS * 3; i++) rockIdx_[i] = (uint16_t)i;
  for (int i = 0; i < TREE_TRIS * 3; i++) treeIdx_[i] = (uint16_t)i;
  for (int i = 0; i < FLOWERS_MAX * 2; i++) stemIdx_[i] = (uint16_t)i;
  for (int k = 0; k < TREE_KINDS; k++) buildTree(k);
  for (int i = 0; i < CARDS_MAX; i++) {
    uint16_t *q = cardIdx_ + i * 6;
    const uint16_t b = (uint16_t)(i * 4);
    q[0] = b; q[1] = b + 2; q[2] = b + 1;
    q[3] = b; q[4] = b + 3; q[5] = b + 2;
  }

  // Rocks: the icosahedron subdivided once (80 faces), each vertex pushed
  // in or out by noise, flat shaded (a vertex per corner)
  for (int var = 0; var < ROCK_VARIANTS; var++) {
    g3::Vertex *v = rockVerts_ + (size_t)var * ROCK_TRIS * 3;
    const uint32_t seed = 500 + (uint32_t)var * 31;
    int n = 0;
    forEachSphereFace([&](const vec3f *tri) {
      vec3f p[3];
      for (int j = 0; j < 3; j++) p[j] = roughen(tri[j], seed);
      const vec3f nrm = g3::normalize(g3::cross(p[1] - p[0], p[2] - p[0]));
      for (int j = 0; j < 3; j++) v[n++] = {p[j], nrm, {0, 0}, g3::VERTEX_WHITE};
    });
  }

  // Flower: five white petals around a yellow heart (the petals take the
  // tint of the vertex color)
  for (int y = 0; y < FLOWER_TEX; y++) {
    for (int x = 0; x < FLOWER_TEX; x++) {
      const float px = (x + 0.5f) * (16.0f / FLOWER_TEX) - 8.0f;
      const float py = (y + 0.5f) * (16.0f / FLOWER_TEX) - 8.0f;
      float a = 0;
      for (int k = 0; k < 5; k++) {
        const float ang = k * (2 * PI / 5) + 0.3f;
        const float cx = std::cos(ang) * 4.0f, cy = std::sin(ang) * 4.0f;
        const float d = std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
        a = std::fmax(a, clampf((3.4f - d) * (FLOWER_TEX / 16.0f), 0, 1));
      }
      const float dc = std::sqrt(px * px + py * py);
      const bool heart = dc < 2.2f;
      const uint32_t a4 = (uint32_t)(std::fmax(a, heart ? 1.0f : 0.0f) * 15.0f + 0.5f);
      flowerTex_[y * FLOWER_TEX + x] =
          heart ? g2::makeArgb4444(a4, 15, 12, 3) : g2::makeArgb4444(a4, 15, 15, 15);
    }
  }
  flowerTexture_ = {g3::PixelFormat::ARGB4444, FLOWER_TEX, FLOWER_TEX, FLOWER_TEX * 2, flowerTex_};
  flowerMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &flowerTexture_, g3::BlendMode::NONE, 0, 0, 0,
                g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                    g3::MaterialFlags::DOUBLE_SIDED};

  // Impostors
  g3::Graphics3D off;
  off.init(TREE_TEX, TREE_TEX, arena, arenaBytes);
  if (!off.isInitialized()) return false;
  paintImpostor(off, scratch, treeTex_[0], TREE_TEX, TREE_TEX, TREE_EXTENT, true, 0);
  paintImpostor(off, scratch, treeTex_[1], TREE_TEX, TREE_TEX, TREE_EXTENT, true, 1);
  off.deinit();
  off.init(ROCK_TEX, ROCK_TEX, arena, arenaBytes);
  paintImpostor(off, scratch, rockTex_, ROCK_TEX, ROCK_TEX, ROCK_EXTENT, false, 0);
  off.deinit();
  for (int k = 0; k < 2; k++) {
    treeTexture_[k] = {g3::PixelFormat::ARGB4444, TREE_TEX, TREE_TEX, TREE_TEX * 2, treeTex_[k]};
    treeMat_[k] = {{1, 1, 1, 1}, {1, 1, 1, 1}, &treeTexture_[k], g3::BlendMode::NONE, 0, 0, 0,
                   g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                       g3::MaterialFlags::DOUBLE_SIDED};
  }
  rockTexture_ = {g3::PixelFormat::ARGB4444, ROCK_TEX, ROCK_TEX, ROCK_TEX * 2, rockTex_};
  rockMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &rockTexture_, g3::BlendMode::NONE, 0, 0, 0,
              g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                  g3::MaterialFlags::DOUBLE_SIDED};
  return true;
}

// Draw a unit model (tree of scale 1 standing at the origin, or the rock of
// radius 1 centered there) seen from the side, with the key color behind it,
// and turn it into an ARGB4444 picture with the key transparent
void Flora::paintImpostor(g3::Graphics3D &off, uint16_t *rgb, uint16_t *out, int w, int h,
                          float halfExtent, bool tree, int kind) {
  const g2::Surface s = {g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)h, (uint32_t)(w * 2), rgb};
  off.setClearColor({1, 0, 1, 1});
  off.setOrthographicProjection(-halfExtent, halfExtent, tree ? 0.0f : -halfExtent,
                                tree ? 2 * halfExtent : halfExtent, 1.0f, 200.0f);
  off.beginScene();
  off.loadIdentity();
  off.lookAt({0, tree ? halfExtent : 0.0f, 100.0f}, {0, tree ? halfExtent : 0.0f, 0}, {0, 1, 0});
  // Lit from the upper left front, the way the sun mostly falls in the shots
  off.enableParallelLight({-0.5f, -0.8f, -0.4f}, {1.0f, 0.97f, 0.9f, 1});
  off.enableEnvironmentLight({0.42f, 0.46f, 0.52f, 1});
  if (tree) {
    Tree t = {{0, 0, 0}, 1.0f, (uint8_t)kind};
    putTree(off, t);
  } else {
    Rock k = {{0, 0, 0}, {1, 1, 1}, 0.0f, 0};
    putRock(off, k);
  }
  off.endScene();
  off.beginRender();
  off.render(0, 0, (int16_t)w, (int16_t)h, s, 0, 0);
  off.endRender();
  for (int i = 0; i < w * h; i++) {
    const uint16_t p = rgb[i];
    if (p == KEY) {
      out[i] = 0;
      continue;
    }
    const g2::Color c = g2::rgb565ToColor(g2::bswap16(p));
    out[i] = g2::colorToArgb4444(c | 0xFF000000u);
  }
}

// A broadleaf tree of scale 1 (about 7 m): the trunk forks a little under
// the crown into limbs that reach up into it. The crown is a cloud of loose
// triangles in a lumpy ellipsoid: a few large ones near the heart cover it
// cheaply, and towards the edge they get smaller and denser, which is where
// the silhouette gets its detail. The triangles inside and underneath are
// dark, those on top and at the edge light, with some randomness; the
// renderer lights each with a normal pointing out of the crown.
void Flora::buildTree(int kind) {
  Rng rng(1000u + (uint32_t)kind * 77u);
  TreeShape &sh = treeShapes_[kind];
  sh.forkY = 1.6f + 0.4f * rng.uniform();
  for (int i = 0; i < LIMBS; i++) {
    Limb &l = sh.limbs[i];
    l.yaw = (i + rng.range(-0.3f, 0.3f)) * (2 * PI / LIMBS);
    l.tilt = rng.range(0.45f, 0.75f);
    l.len = rng.range(2.2f, 2.8f);
  }
  // The crown: an ellipsoid whose radius varies with the direction, so it
  // is lumpy as a whole
  const vec3f center = {0, sh.forkY + 2.9f, 0};
  const vec3f radii = {2.7f, 2.3f, 2.7f};
  const uint32_t seed = 700 + (uint32_t)kind * 31;
  const colorf dark = {0.09f, 0.30f, 0.09f, 1}, light = {0.62f, 0.86f, 0.40f, 1};
  g3::Vertex *v = treeVerts_ + (size_t)kind * TREE_TRIS * 3;
  int n = 0;
  for (int t = 0; t < TREE_TRIS; t++) {
    // A direction on the sphere and a depth: 0 at the heart, 1 at the edge,
    // most of them near the edge
    const float z = rng.range(-1.0f, 1.0f), az = rng.range(0, 2 * PI);
    const float rxy = std::sqrt(1.0f - z * z);
    const vec3f dir = {rxy * std::cos(az), z, rxy * std::sin(az)};
    const float rho = std::pow(rng.uniform(), 0.4f);
    const float lump = 1.0f + 0.28f * fbm(dir.x * 1.6f + dir.y * 0.9f + 3.0f, dir.z * 1.5f - dir.y * 1.2f, 2, seed);
    const vec3f p = center + vec3f{dir.x * radii.x, dir.y * radii.y, dir.z * radii.z} * (rho * lump);
    // Large at the heart, small at the edge
    const float size = lerpf(1.5f, 0.3f, smoothstep(0.15f, 1.0f, rho)) * rng.range(0.75f, 1.25f);
    // The plane: inner triangles lie roughly along the surface (they are
    // there to cover the inside), the outer ones face every which way
    vec3f nrm = {rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f)};
    nrm = g3::normalize(dir * (1.0f - rho) + nrm * (0.3f + 0.7f * rho));
    const vec3f any = std::fabs(nrm.y) < 0.9f ? vec3f{0, 1, 0} : vec3f{1, 0, 0};
    const vec3f e1 = g3::normalize(g3::cross(nrm, any)), e2 = g3::cross(nrm, e1);
    const float a0 = rng.range(0, 2 * PI);
    // Shade: up and out are light, in and under dark, with a random spread
    const float up = (p.y - center.y) / radii.y;  // -1..1
    float b = 0.2f + 0.45f * rho + 0.35f * clampf(up * 0.5f + 0.5f, 0, 1);
    b = clampf(b * rng.range(0.8f, 1.2f), 0, 1);
    const g2::Color c = toColor(lerpc(dark, light, b));
    // Lit by a normal pointing out of the crown, so the sun side is brighter
    const vec3f lit = g3::normalize(vec3f{p.x - center.x, (p.y - center.y) * 1.3f, p.z - center.z});
    for (int j = 0; j < 3; j++) {
      const float a = a0 + j * (2 * PI / 3) + rng.range(-0.35f, 0.35f);
      const float rr = size * rng.range(0.8f, 1.2f);
      v[n++] = {p + e1 * (std::cos(a) * rr) + e2 * (std::sin(a) * rr), lit, {0, 0}, c};
    }
  }
}

void Flora::putTree(g3::Graphics3D &r, const Tree &t) const {
  const TreeShape &sh = treeShapes_[t.kind];
  r.pushState();
  r.translate(t.pos);
  r.scale(t.scale, t.scale, t.scale);
  r.setMaterial(MAT_BARK);
  r.putCone({0, sh.forkY * 0.5f, 0}, 0.32f, 0.2f, sh.forkY, 6, 1, false);
  for (int i = 0; i < LIMBS; i++) {
    const Limb &l = sh.limbs[i];
    r.pushState();
    r.translate(0, sh.forkY - 0.1f, 0);
    r.rotate(l.yaw, 0, 1, 0);
    r.rotate(l.tilt, 1, 0, 0);
    r.putCone({0, l.len * 0.5f, 0}, 0.17f, 0.06f, l.len, 5, 1, false);
    r.popState();
  }
  r.setMaterial(MAT_LEAVES);
  g3::VertexBuffer vb = {(uint16_t)(TREE_TRIS * 3), treeVerts_ + (size_t)t.kind * TREE_TRIS * 3};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(TREE_TRIS * 3), &vb, treeIdx_, nullptr};
  r.putPrimitive(prim);
  r.popState();
}

void Flora::putRock(g3::Graphics3D &r, const Rock &k) const {
  r.pushState();
  r.translate(k.pos);
  r.rotate(k.yaw, 0, 1, 0);
  r.scale(k.size);
  r.setMaterial(MAT_ROCK);
  g3::VertexBuffer vb = {(uint16_t)(ROCK_TRIS * 3), rockVerts_ + (size_t)k.variant * ROCK_TRIS * 3};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(ROCK_TRIS * 3), &vb, rockIdx_, nullptr};
  r.putPrimitive(prim);
  r.popState();
}

void Flora::build(g3::Graphics3D &r, const Frame &f, const World &w, bool near3d) {
  const Camera &cam = f.cam;
  const float cosLimit = cam.cosHalfFovX(0.25f);
  Card *cards = cards_;
  int nc = 0;
  // Camera-facing cards
  const vec3f right = cam.right;
  const vec3f facing = {-cam.forward.x, 0, -cam.forward.z};

  // Trees and rocks: geometry when near, a card otherwise
  f.applyLights(r);
  for (int i = 0; i < w.treeCount(); i++) {
    const Tree &t = w.tree(i);
    const float dx = t.pos.x - cam.eye.x, dz = t.pos.z - cam.eye.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 8.0f * t.scale && !cam.inHorizontalFov(t.pos, cosLimit)) continue;
    if (near3d && dist < tree3d_ * t.scale) {
      putTree(r, t);
    } else if (nc < CARDS_MAX) {
      const float cover = World::cloudShadow(t.pos.x, t.pos.z, f.windPhase);
      const colorf c = f.shade({1, 1, 1, 1}, {0, 1, 0}, dist, cover);
      // The impostor was lit at paint time: only the haze and the shadow are
      // applied here, around a neutral brightness
      cards[nc++] = {t.pos, right * (TREE_EXTENT * t.scale), {0, 2 * TREE_EXTENT * t.scale, 0},
                     facing, &treeMat_[t.kind], toColor({c.r / 1.3f, c.g / 1.3f, c.b / 1.3f, 1})};
    }
  }
  for (int i = 0; i < w.rockCount(); i++) {
    const Rock &k = w.rock(i);
    const float dx = k.pos.x - cam.eye.x, dz = k.pos.z - cam.eye.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    const float big = std::fmax(k.size.x, std::fmax(k.size.y, k.size.z));
    if (dist > 4.0f * big && !cam.inHorizontalFov(k.pos, cosLimit)) continue;
    if (near3d && dist < ROCK_3D_DIST * big) {
      putRock(r, k);
    } else if (nc < CARDS_MAX && dist < 260.0f) {
      const colorf c = f.shade({1, 1, 1, 1}, {0, 1, 0}, dist,
                               World::cloudShadow(k.pos.x, k.pos.z, f.windPhase));
      const float hw = std::fmax(k.size.x, k.size.z) * ROCK_EXTENT;
      cards[nc++] = {{k.pos.x, k.pos.y - k.size.y * ROCK_EXTENT, k.pos.z}, right * hw,
                     {0, 2 * k.size.y * ROCK_EXTENT, 0}, facing, &rockMat_,
                     toColor({c.r / 1.3f, c.g / 1.3f, c.b / 1.3f, 1})};
    }
  }

  // Flowers: cells of a meter in the dense patches of the density map. The
  // cells are visited by blocks of 4 m, nearest block first; a block whose
  // center is well below the density threshold holds none (the noise behind
  // the density has a 26 m scale, so it cannot rise that much within one)
  int nStems = 0;
  if (near3d) {
    constexpr int BLOCK = 4;
    const int bx0 = (int)std::floor(cam.eye.x / BLOCK), bz0 = (int)std::floor(cam.eye.z / BLOCK);
    const int RB = (int)(FLOWER_RADIUS / BLOCK) + 1;
    const float cosLimitWide = cam.cosHalfFovX(0.6f);
    const float reach = FLOWER_RADIUS + BLOCK;
    for (int ring = 0; ring <= RB && nc < CARDS_MAX; ring++) {
      for (int dz = -ring; dz <= ring && nc < CARDS_MAX; dz++) {
        for (int dx = -ring; dx <= ring && nc < CARDS_MAX; dx++) {
          if (std::abs(dx) != ring && std::abs(dz) != ring) continue;
          const float bxc = (bx0 + dx + 0.5f) * BLOCK, bzc = (bz0 + dz + 0.5f) * BLOCK;
          const float bdx = bxc - cam.eye.x, bdz = bzc - cam.eye.z;
          const float bd2 = bdx * bdx + bdz * bdz;
          if (bd2 > reach * reach) continue;
          if (bd2 > 36.0f && !cam.inHorizontalFov({bxc, cam.eye.y, bzc}, cosLimitWide)) continue;
          if (World::flowerNoise(bxc, bzc) < 0.45f) continue;
          for (int cj = 0; cj < BLOCK * BLOCK && nc < CARDS_MAX; cj++) {
          const int cx = (bx0 + dx) * BLOCK + (cj & 3), cz = (bz0 + dz) * BLOCK + (cj >> 2);
          const uint32_t h = hash2u(cx, cz, 140);
          const float x = cx + hash1(h), z = cz + hash1(h ^ 0x77777u);
          const float ddx = x - cam.eye.x, ddz = z - cam.eye.z;
          const float d2 = ddx * ddx + ddz * ddz;
          if (d2 > FLOWER_RADIUS * FLOWER_RADIUS) continue;
          if (d2 > 4.0f && !cam.inHorizontalFov({x, cam.eye.y, z}, cosLimit)) continue;
          const float dens = World::flowerDensity(x, z);
          if (dens * 1.4f < hash1(h ^ 0xabcu)) continue;
          const float dist = std::sqrt(d2);
          const float hue = hash1(h ^ 0x5555u);  // 0 yellow .. 1 red
          const colorf petal = hue < 0.5f ? lerpc({1.0f, 0.88f, 0.12f, 1}, {1.0f, 0.55f, 0.1f, 1}, hue * 2)
                                          : lerpc({1.0f, 0.55f, 0.1f, 1}, {0.92f, 0.16f, 0.1f, 1}, hue * 2 - 1);
          const colorf c = f.shade(petal, {0, 1, 0}, dist, World::cloudShadow(x, z, f.windPhase));
          const float s = 0.09f + 0.05f * hash1(h ^ 0x999u);
          const float ground = f.groundAt(x, z);
          const vec3f head = {x, ground + 0.16f + 0.14f * hash1(h ^ 0x4321u), z};
          // The head is a disc tilted its own way: the normal leans from
          // vertical by `tilt` towards the yaw direction
          const float yaw = hash1(h ^ 0x2468u) * 2 * PI, tilt = 0.55f + 0.5f * hash1(h ^ 0x1357u);
          const float st = std::sin(tilt), ct = std::cos(tilt), sy = std::sin(yaw), cy = std::cos(yaw);
          const vec3f n = {st * sy, ct, st * cy};
          const vec3f a = {cy, 0, -sy};         // across the lean, horizontal
          const vec3f b = {-ct * sy, st, -ct * cy};  // along the lean, up the slope of the disc
          const g2::Color col = toColor(c);
          cards[nc++] = {head - b * s, a * s, b * (2 * s), n, &flowerMat_, col};
          if (nStems < FLOWERS_MAX) {
            const colorf sc = f.shade({0.22f, 0.5f, 0.14f, 1}, {0, 1, 0}, dist,
                                      World::cloudShadow(x, z, f.windPhase));
            const g2::Color scol = toColor(sc);
            stemVerts_[nStems * 2] = {{x, ground, z}, {0, 1, 0}, {0, 0}, scol};
            stemVerts_[nStems * 2 + 1] = {head, {0, 1, 0}, {0, 0}, scol};
            nStems++;
          }
          }
        }
      }
    }
  }
  flushCards(r, cards, nc);
  if (nStems > 0) {
    r.disableParallelLight();
    r.disableEnvironmentLight();
    g3::VertexBuffer vb = {(uint16_t)(nStems * 2), stemVerts_};
    g3::Primitive stems = {g3::PrimitiveType::LINES, 0, (uint16_t)(nStems * 2), &vb, stemIdx_, &MAT_STEM};
    r.putPrimitive(stems);
  }
}

// The cards, as one primitive per material. The pictures' alpha is a key
// (NONE blend: transparent texels are skipped), so the cards need no depth
// order, only one primitive per material
void Flora::flushCards(g3::Graphics3D &r, const Card *cards, int count) {
  if (count == 0) return;
  r.disableParallelLight();
  r.disableEnvironmentLight();
  const g3::Material *const mats[4] = {&treeMat_[0], &treeMat_[1], &rockMat_, &flowerMat_};
  int start = 0;
  for (const g3::Material *mat : mats) {
    g3::Vertex *v = cardVerts_ + start * 4;
    int n = 0;
    for (int k = 0; k < count; k++) {
      const Card &c = cards[k];
      if (c.mat != mat) continue;
      const vec3f top = c.base + c.ay;
      v[0] = {top - c.ax, c.nrm, {0, 0}, c.color};
      v[1] = {top + c.ax, c.nrm, {1, 0}, c.color};
      v[2] = {c.base + c.ax, c.nrm, {1, 1}, c.color};
      v[3] = {c.base - c.ax, c.nrm, {0, 1}, c.color};
      v += 4;
      n++;
    }
    if (n == 0) continue;
    g3::VertexBuffer vb = {(uint16_t)((start + n) * 4), cardVerts_};
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 6), &vb,
                          cardIdx_ + start * 6, mat};
    r.putPrimitive(prim);
    start += n;
  }
}

}  // namespace grassland3d
