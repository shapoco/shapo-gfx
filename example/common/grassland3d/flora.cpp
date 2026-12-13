#include "flora.hpp"

#include <algorithm>

#include "grass.hpp"

namespace grassland3d {

namespace {

constexpr int TREE_TEX = 128, ROCK_TEX = 64, FLOWER_TEX = 32;
constexpr float TREE_EXTENT = 4.4f;  // the impostor spans +-TREE_EXTENT around the trunk
constexpr float ROCK_EXTENT = 1.35f;
constexpr float FLOWER_EXTENT = 1.15f;  // around the head, in head radii
constexpr float FLOWER_MIN_UP = 1.0f;    // meters over the water: flowers grow where no sand shows
constexpr uint16_t KEY = 0x1FF8;  // magenta, RGB565 byte-swapped (0xF81F)
enum { PAINT_TREE, PAINT_ROCK, PAINT_FLOWER };

// The models near the camera get the cloud shadow and the haze of everything
// around them: a vertex shader puts them over the renderer's lighting, one
// value of each per object (neutral while the pictures are painted)
struct ObjectShade {
  colorf tint = {1, 1, 1, 1}, haze = {0, 0, 0, 1};  // color x tint + haze
};
ObjectShade g_objectShade;
void shadeObject(const g3::VertexShaderContext &ctx, const g3::Vertex &in, uint16_t,
                 g3::VertexOut &out) {
  const ObjectShade &o = *(const ObjectShade *)ctx.user;
  const vec3f c = ctx.shade(in);
  out.color = {c.x * o.tint.r + o.haze.r, c.y * o.tint.g + o.haze.g, c.z * o.tint.b + o.haze.b};
}
const g3::Shader SHADER_OBJECT = {shadeObject, nullptr, &g_objectShade};
// For the object at p, put next
void setObjectShade(const Frame &f, const vec3f &p, float dist) {
  const colorf t = f.shadowTint(World::cloudShadow(p.x, p.z, f.windPhase));
  const float h = f.haze(dist), k = 1.0f - h;
  g_objectShade.tint = {t.r * k, t.g * k, t.b * k, 1};
  g_objectShade.haze = {f.hazeColor.r * h, f.hazeColor.g * h, f.hazeColor.b * h, 1};
}

const g3::Material MAT_BARK = {{0.35f, 0.29f, 0.23f, 1}, {0.35f, 0.29f, 0.23f, 1}, nullptr,
                               g3::BlendMode::NONE, 0, 0, 0, 0, &SHADER_OBJECT};
// The crowns carry their greens in the vertex colors; their triangles face
// every which way
const g3::Material MAT_LEAVES = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                 g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED,
                                 &SHADER_OBJECT};
// The flowers' geometry and the stems of the cards are shaded on the CPU
const g3::Material MAT_FLOWER = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                 g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
// The flower for its picture: lit by the renderer, white
const g3::Material MAT_FLOWER_LIT = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                     g3::MaterialFlags::DOUBLE_SIDED};
const g3::Material MAT_STEM = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                               g3::MaterialFlags::VERTEX_COLOR};

// The rocks. Towards the ground they take on its color, as if grown over:
// the vertex shader mixes the lit stone with the lit ground by the height
// over it, which is linear in the model's position (`above` meters at the
// model's origin, `perModel` per unit of x, y and z).
struct RockShade {
  colorf tint, haze;     // as ObjectShade
  colorf ground;         // lit, divided by the texture's average, with the tint's share of haze
  vec3f perModel;
  float above;
  float invBand;         // 1 / the height at which the stone is bare
};
RockShade g_rockShade;
void shadeRock(const g3::VertexShaderContext &ctx, const g3::Vertex &in, uint16_t, g3::VertexOut &out) {
  const RockShade &o = *(const RockShade *)ctx.user;
  const vec3f c = ctx.shade(in);
  // The edge is uneven: the alpha of the vertex color, 0..255, is a noise
  const float uneven = g2::colorA(in.color) * (0.9f / 255.0f) - 0.35f;
  const float t = clampf((o.above + g3::dot(o.perModel, in.position)) * o.invBand - uneven, 0, 1);
  const float w = t * t * (3.0f - 2.0f * t);
  auto mix = [&](float stone, float ground, float tint, float haze) { return lerp(ground, stone * tint, w) + haze; };
  out.color = {mix(c.x, o.ground.r, o.tint.r, o.haze.r), mix(c.y, o.ground.g, o.tint.g, o.haze.g),
               mix(c.z, o.ground.b, o.tint.b, o.haze.b)};
}
const g3::Shader SHADER_ROCK = {shadeRock, nullptr, &g_rockShade};
constexpr colorf STONE = {0.83f, 0.79f, 0.73f, 1}, MOSS = {0.42f, 0.52f, 0.20f, 1};

const colorf STEM_GREEN = {0.22f, 0.5f, 0.14f, 1};

// Icosahedron
const float ICO_T = 0.8506508f, ICO_S = 0.5257311f;
const vec3f ICO_V[12] = {{-ICO_S, ICO_T, 0}, {ICO_S, ICO_T, 0}, {-ICO_S, -ICO_T, 0}, {ICO_S, -ICO_T, 0},
                         {0, -ICO_S, ICO_T}, {0, ICO_S, ICO_T}, {0, -ICO_S, -ICO_T}, {0, ICO_S, -ICO_T},
                         {ICO_T, 0, -ICO_S}, {ICO_T, 0, ICO_S}, {-ICO_T, 0, -ICO_S}, {-ICO_T, 0, ICO_S}};
const uint8_t ICO_F[20][3] = {{0, 11, 5}, {0, 5, 1},  {0, 1, 7},   {0, 7, 10}, {0, 10, 11},
                              {1, 5, 9},  {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                              {3, 9, 4},  {3, 4, 2},  {3, 2, 6},   {3, 6, 8},  {3, 8, 9},
                              {4, 9, 5},  {2, 4, 11}, {6, 2, 10},  {8, 6, 7},  {9, 8, 1}};

// The radius of a boulder along the unit vector d: a ball cut by planes,
// roughened by noise
float rockRadius(const vec3f &d, uint32_t seed) {
  Rng rng(seed);
  float radius = 1.25f;
  for (int i = 0; i < 13; i++) {
    const float y = rng.range(-0.5f, 1.0f), az = rng.range(0, 2 * PI), q = std::sqrt(1 - y * y);
    const float h = rng.range(0.72f, 1.0f);
    const float c = d.x * q * std::cos(az) + d.y * y + d.z * q * std::sin(az);
    if (c > 0.05f) radius = std::fmin(radius, h / c);
  }
  const float n = fbm(d.x * 3.1f + 5.0f, d.z * 3.1f + d.y * 2.7f, 3, seed) +
                  fbm(d.y * 3.3f, d.x * 2.9f - d.z * 2.3f, 3, seed + 1);
  return radius * (1.0f + 0.09f * n);
}

// The icosahedron subdivided twice: 320 triangles on the unit sphere
template <typename F>
void forEachSphereFace(F f) {
  auto split = [](const vec3f *t, auto &&g) {
    const vec3f ab = g3::normalize(t[0] + t[1]), bc = g3::normalize(t[1] + t[2]), ca = g3::normalize(t[2] + t[0]);
    const vec3f tris[4][3] = {{t[0], ab, ca}, {ab, t[1], bc}, {ca, bc, t[2]}, {ab, bc, ca}};
    for (int k = 0; k < 4; k++) g(tris[k]);
  };
  for (int i = 0; i < 20; i++) {
    const vec3f face[3] = {ICO_V[ICO_F[i][0]], ICO_V[ICO_F[i][1]], ICO_V[ICO_F[i][2]]};
    split(face, [&](const vec3f *t) { split(t, f); });
  }
}

// The outline of a petal, (along it, across it) in head radii, from the root
const float PETAL[6][2] = {{0.12f, 0}, {0.45f, 0.30f}, {0.85f, 0.26f},
                                            {1.0f, 0},  {0.85f, -0.26f}, {0.45f, -0.30f}};

}  // namespace

int Flora::treeTextureSize() { return TREE_TEX; }

// The stone (tileable): relief of four scales with cracks, lit from one
// side, and lichen. `work`: STONE_N x STONE_N floats
void Flora::paintStone(float *work) {
  constexpr int N = STONE_N;
  auto noise = [](int x, int y, int cells, uint32_t seed) {
    const float fx = (float)x * cells / N, fy = (float)y * cells / N;
    const int i = (int)fx, j = (int)fy;
    const float tx = smoothstep(0, 1, fx - i), ty = smoothstep(0, 1, fy - j);
    auto at = [&](int p, int q) { return hash01(p % cells, q % cells, seed); };
    return lerp(lerp(at(i, j), at(i + 1, j), tx), lerp(at(i, j + 1), at(i + 1, j + 1), tx), ty);
  };
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const float crack = std::fabs(noise(x, y, 5, 9) - 0.5f + 0.25f * (noise(x, y, 16, 10) - 0.5f));
      work[y * N + x] = 0.5f * noise(x, y, 6, 1) + 0.28f * noise(x, y, 14, 2) + 0.16f * noise(x, y, 32, 3) +
                        0.1f * noise(x, y, 64, 4) - 0.22f * clampf(1.0f - crack * 22.0f, 0, 1);
    }
  }
  colorf sum = {0, 0, 0, 1};
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const float h = work[y * N + x];
      const float rise = 2 * h - work[y * N + ((x - 1) & (N - 1))] - work[((y - 1) & (N - 1)) * N + x];
      const float l = clampf(0.36f + 0.55f * h + 1.5f * rise, 0.12f, 1.0f);
      const float lichen = clampf((noise(x, y, 9, 21) + 0.35f * noise(x, y, 40, 22) - 0.88f) * 6.0f, 0, 1);
      const colorf c = lerp(colorf{l, l * 0.97f, l * 0.92f, 1}, colorf{l * 0.98f, l, l * 0.70f, 1}, lichen);
      stoneTex_[y * N + x] = g2::packRgb565Swapped(c.r, c.g, c.b);
      sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b, 1};
    }
  }
  stoneMean_ = {sum.r / (N * N), sum.g / (N * N), sum.b / (N * N), 1};
  stoneTexture_ = {g3::PixelFormat::RGB565_SWAPPED, N, N, N * 2, stoneTex_};
  rockStone_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &stoneTexture_, g3::BlendMode::NONE, 0, 0, 0,
                g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::TEXTURE, &SHADER_ROCK};
}

// The boulders (a vertex per corner): normals between the smooth ones and the
// faces', the texture laid on along the axis a face looks to most, and in the
// vertex colors stone with moss on top, darkened in the hollows and towards
// the ground. Their alpha: see shadeRock()
void Flora::buildRocks() {
  for (int var = 0; var < ROCK_VARIANTS; var++) {
    const uint32_t seed = 500 + (uint32_t)var * 31;
    g3::Vertex *v = rockVerts_ + (size_t)var * ROCK_TRIS * 3;
    auto at = [&](const vec3f &d) { const vec3f u = g3::normalize(d); return u * rockRadius(u, seed); };
    forEachSphereFace([&](const vec3f *tri) {
      const vec3f p[3] = {at(tri[0]), at(tri[1]), at(tri[2])};
      const vec3f face = g3::normalize(g3::cross(p[1] - p[0], p[2] - p[0]));
      const float ax = std::fabs(face.x), ay = std::fabs(face.y), az = std::fabs(face.z);
      for (int j = 0; j < 3; j++) {
        const vec3f &d = tri[j];
        const vec3f e1 = g3::normalize(g3::cross(std::fabs(d.y) < 0.9f ? vec3f{0, 1, 0} : vec3f{1, 0, 0}, d));
        const vec3f e2 = g3::cross(d, e1);
        const vec3f smooth = g3::cross(at(d + e1 * 0.09f) - at(d - e1 * 0.09f), at(d + e2 * 0.09f) - at(d - e2 * 0.09f));
        const vec3f n = g3::normalize(g3::normalize(smooth) * 0.65f + face * 0.35f);
        float around = 0;
        for (int k = 0; k < 8; k++) {
          const float az8 = k * PI / 4;
          around += rockRadius(g3::normalize(d + (e1 * std::cos(az8) + e2 * std::sin(az8)) * 0.3f), seed) / 8;
        }
        const float hollow = clampf(1.0f - 3.0f * (around - rockRadius(d, seed)), 0.5f, 1.12f);
        const float open = hollow * (0.55f + 0.45f * smoothstep(-0.25f, 0.5f, p[j].y));
        const float moss = clampf(smoothstep(0.55f, 0.95f, n.y) * 1.3f *
                                      fbm(p[j].x * 2.3f + 9, p[j].z * 2.3f, 2, seed + 5), 0, 0.8f);
        const colorf c = lerp(STONE, MOSS, moss);
        const float uneven = clampf(0.5f + fbm(p[j].x * 2.9f + 3, p[j].z * 2.9f + p[j].y, 2, seed + 7), 0, 1);
        const vec2f uv = ay > ax && ay > az ? vec2f{p[j].x, p[j].z}
                         : ax > az          ? vec2f{p[j].z, p[j].y}
                                            : vec2f{p[j].x, p[j].y};
        *v++ = {p[j], n, {uv.x * 0.9f, uv.y * 0.9f},
                g2::makeColorF({clampf(c.r * open, 0, 1), clampf(c.g * open, 0, 1), clampf(c.b * open, 0, 1), uneven})};
      }
    });
  }
}

bool Flora::init(Pool &pool, void *arena, size_t arenaBytes) {
  stoneTex_ = pool.array<uint16_t>((size_t)STONE_N * STONE_N);
  if (!stoneTex_ || arenaBytes < sizeof(float) * STONE_N * STONE_N) return false;
  paintStone((float *)arena);
  rockVerts_ = pool.array<g3::Vertex>((size_t)ROCK_VARIANTS * ROCK_TRIS * 3);
  rockIdx_ = pool.array<uint16_t>((size_t)ROCK_TRIS * 3);
  treeVerts_ = pool.array<g3::Vertex>((size_t)TREE_KINDS * TREE_TRIS * 3);
  shrubVerts_ = pool.array<g3::Vertex>((size_t)TREE_KINDS * TREE_TRIS * 3);
  treeIdx_ = pool.array<uint16_t>((size_t)TREE_TRIS * 3);
  barkVerts_ = pool.array<g3::Vertex>((size_t)TREE_KINDS * BARK_VERTS);
  barkIdx_ = pool.array<uint16_t>((size_t)BARK_TRIS * 3);
  cardVerts_ = pool.array<g3::Vertex>((size_t)CARDS_MAX * 4);
  cardIdx_ = pool.array<uint16_t>((size_t)CARDS_MAX * 6);
  cards_ = pool.array<Card>((size_t)CARDS_MAX);
  flowerVerts_ = pool.array<g3::Vertex>((size_t)FLOWERS_3D_MAX * FLOWER_VERTS);
  flowerIdx_ = pool.array<uint16_t>((size_t)FLOWERS_3D_MAX * FLOWER_TRIS * 3);
  stemVerts_ = pool.array<g3::Vertex>((size_t)FLOWER_CARDS_MAX * 2);
  stemIdx_ = pool.array<uint16_t>((size_t)FLOWER_CARDS_MAX * 2);
  pointVerts_ = pool.array<g3::Vertex>((size_t)FLOWER_POINTS_MAX);
  pointIdx_ = pool.array<uint16_t>((size_t)FLOWER_POINTS_MAX);
  pointSize_ = pool.array<uint8_t>((size_t)FLOWER_POINTS_MAX);
  treeTex_[0] = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  treeTex_[1] = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  rockTex_ = pool.array<uint16_t>((size_t)ROCK_TEX * ROCK_TEX);
  flowerTex_ = pool.array<uint16_t>((size_t)FLOWER_TEX * FLOWER_TEX);
  uint16_t *scratch = pool.array<uint16_t>((size_t)TREE_TEX * TREE_TEX);
  if (!rockVerts_ || !rockIdx_ || !treeVerts_ || !shrubVerts_ || !treeIdx_ || !barkVerts_ || !barkIdx_ ||
      !cardVerts_ || !cardIdx_ || !cards_ ||
      !flowerVerts_ || !flowerIdx_ || !stemVerts_ || !stemIdx_ || !pointVerts_ || !pointIdx_ ||
      !pointSize_ || !treeTex_[0] || !treeTex_[1] || !rockTex_ || !flowerTex_ || !scratch) {
    return false;
  }
  for (int i = 0; i < ROCK_TRIS * 3; i++) rockIdx_[i] = (uint16_t)i;
  for (int i = 0; i < TREE_TRIS * 3; i++) treeIdx_[i] = (uint16_t)i;
  for (int i = 0; i < FLOWER_CARDS_MAX * 2; i++) stemIdx_[i] = (uint16_t)i;
  for (int k = 0; k < TREE_KINDS; k++) buildTree(k);
  for (int i = 0; i < CARDS_MAX; i++) {
    uint16_t *q = cardIdx_ + i * 6;
    const uint16_t b = (uint16_t)(i * 4);
    q[0] = b; q[1] = b + 2; q[2] = b + 1;
    q[3] = b; q[4] = b + 3; q[5] = b + 2;
  }
  // A flower: each petal a fan from its root over the five other corners,
  // then the stem
  for (int i = 0; i < FLOWERS_3D_MAX; i++) {
    uint16_t *q = flowerIdx_ + i * FLOWER_TRIS * 3;
    const uint16_t b = (uint16_t)(i * FLOWER_VERTS);
    int n = 0;
    for (int p = 0; p < PETALS; p++) {
      const uint16_t r = (uint16_t)(b + p * PETAL_VERTS);
      for (int k = 0; k < PETAL_TRIS; k++) {
        q[n++] = r; q[n++] = (uint16_t)(r + 1 + k); q[n++] = (uint16_t)(r + 2 + k);
      }
    }
    const uint16_t s = (uint16_t)(b + PETALS * PETAL_VERTS);
    q[n++] = s; q[n++] = (uint16_t)(s + 1); q[n++] = (uint16_t)(s + 2);
  }

  buildRocks();

  // Impostors
  g3::Graphics3D off;
  off.init(TREE_TEX, TREE_TEX, arena, arenaBytes);
  if (!off.isInitialized()) return false;
  paintImpostor(off, scratch, treeTex_[0], TREE_TEX, TREE_TEX, TREE_EXTENT, PAINT_TREE, 0);
  paintImpostor(off, scratch, treeTex_[1], TREE_TEX, TREE_TEX, TREE_EXTENT, PAINT_TREE, 1);
  for (int k = 0; k < TREE_KINDS; k++) {
    TreeCard &tc = treeCards_[k];
    tc = measureTree(treeTex_[k], TREE_TEX);
    // The crown's center in the picture (the picture is 2 TREE_EXTENT tall)
    const int mid = TREE_TEX - 1 - (int)((treeShapes_[k].forkY + 2.9f) / (2 * TREE_EXTENT) * TREE_TEX);
    tc.crownMid = std::max(tc.crownY0, std::min(tc.crownY1, mid));
  }
  off.deinit();
  off.init(ROCK_TEX, ROCK_TEX, arena, arenaBytes);
  paintImpostor(off, scratch, rockTex_, ROCK_TEX, ROCK_TEX, ROCK_EXTENT, PAINT_ROCK, 0);
  off.deinit();
  off.init(FLOWER_TEX, FLOWER_TEX, arena, arenaBytes);
  paintImpostor(off, scratch, flowerTex_, FLOWER_TEX, FLOWER_TEX, FLOWER_EXTENT, PAINT_FLOWER, 0);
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
  flowerTexture_ = {g3::PixelFormat::ARGB4444, FLOWER_TEX, FLOWER_TEX, FLOWER_TEX * 2, flowerTex_};
  flowerMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &flowerTexture_, g3::BlendMode::NONE, 0, 0, 0,
                g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                    g3::MaterialFlags::DOUBLE_SIDED};
  return true;
}

// Draw a unit model (a tree of scale 1 standing at the origin, the rock of
// radius 1 centered there, or a flower's head of radius 1 centered there,
// leaning towards the viewer) seen from the side, with the key color behind
// it, and turn it into an ARGB4444 picture with the key transparent
void Flora::paintImpostor(g3::Graphics3D &off, uint16_t *rgb, uint16_t *out, int w, int h,
                          float halfExtent, int what, int kind) {
  const g2::Surface s = {g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)h, (uint32_t)(w * 2), rgb};
  const bool tree = what == PAINT_TREE;
  off.setClearColor({1, 0, 1, 1});
  // The view looks at the center of the picture: for a tree that is
  // halfExtent up, so that the picture spans the ground to 2 halfExtent
  off.setOrthographicProjection(-halfExtent, halfExtent, -halfExtent, halfExtent, 1.0f, 200.0f);
  off.beginScene();
  off.loadIdentity();
  const float cy = tree ? halfExtent : 0.0f;
  // The flower from 12 degrees above
  const float eyeY = what == PAINT_FLOWER ? cy + 21.0f : cy;
  off.lookAt({0, eyeY, 100.0f}, {0, cy, 0}, {0, 1, 0});
  // Lit from the upper left front, the way the sun mostly falls in the shots
  off.enableParallelLight({-0.5f, -0.8f, -0.4f}, {1.0f, 0.97f, 0.9f, 1});
  off.enableEnvironmentLight({0.42f, 0.46f, 0.52f, 1});
  if (what == PAINT_TREE) {
    Tree t = {{0, 0, 0}, 1.0f, (uint8_t)kind, false};
    putTree(off, t);
  } else if (what == PAINT_ROCK) {
    Rock k = {{0, 0, 0}, {1, 1, 1}, 0.0f, 0};
    // Standing on level grass, under the light at noon
    Frame f;
    f.sunDir = {0, 1, 0};
    setRockShade(f, k, {0, 0.35f, 0}, {0, 1, 0}, 0, 0.5f, 0, 0);
    putRock(off, k);
  } else {
    // Seen from the side, a little above, as the camera mostly sees them
    // (the heads lean at most 20 degrees, so the cards look no different
    // from the geometry); the head leans 10 degrees towards the viewer
    // (+Z). White: the card's vertex color tints it. No stem: the card gets
    // a line for one.
    const float tilt = 10.0f * PI / 180.0f, st = std::sin(tilt), ct = std::cos(tilt);
    const vec3f n = {0, ct, st}, a = {1, 0, 0}, b = {0, st, -ct};
    g3::Vertex v[FLOWER_VERTS];
    putFlower(v, {0, 0, 0}, n, a, b, 1.0f, 0.2f, {0, -0.01f, 0}, {1, 0, 0}, {1, 1, 1, 1},
              {1, 1, 1, 1}, {1, 1, 1, 1});
    const g3::VertexBuffer vb = {(uint16_t)(PETALS * PETAL_VERTS), v};
    const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(PETALS * PETAL_TRIS * 3),
                                &vb, flowerIdx_, &MAT_FLOWER_LIT};
    off.putPrimitive(prim);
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

// The two strips of a tree's picture: the rows are scanned for their
// painted columns; the crown reaches from the first painted row down to the
// last row wider than a trunk (more than 0.5 m, with the picture 2
// TREE_EXTENT tall), and the trunk is what lies below it. A column of
// margin each side keeps the renderer's texel rounding off the edge.
Flora::TreeCard Flora::measureTree(const uint16_t *tex, int n) {
  const int trunkWidth = (int)(0.5f / (2 * TREE_EXTENT) * n);
  int rowX0[256], rowX1[256];
  int top = -1, crownEnd = -1, bottom = -1;
  for (int y = 0; y < n && y < 256; y++) {
    int x0 = n, x1 = -1;
    for (int x = 0; x < n; x++) {
      if (tex[y * n + x] >> 12) {
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
      }
    }
    rowX0[y] = x0;
    rowX1[y] = x1;
    if (x1 < 0) continue;
    if (top < 0) top = y;
    bottom = y;
    if (x1 - x0 > trunkWidth) crownEnd = y;
  }
  TreeCard c = {0, n - 1, 0, n - 1, 0, n - 1, 0, n - 1, 0};
  if (top < 0) return c;  // nothing painted: everything on one card
  if (crownEnd < 0) crownEnd = bottom;
  auto span = [&](int y0, int y1, int &outX0, int &outX1) {
    outX0 = n;
    outX1 = -1;
    for (int y = y0; y <= y1; y++) {
      if (rowX1[y] < 0) continue;
      outX0 = std::min(outX0, rowX0[y]);
      outX1 = std::max(outX1, rowX1[y]);
    }
    outX0 = std::max(0, outX0 - 1);
    outX1 = std::min(n - 1, outX1 + 1);
  };
  c.crownY0 = std::max(0, top - 1);
  c.crownY1 = crownEnd;
  span(top, crownEnd, c.crownX0, c.crownX1);
  if (bottom > crownEnd) {
    c.trunkY0 = crownEnd + 1;
    c.trunkY1 = std::min(n - 1, bottom + 1);
    span(c.trunkY0, bottom, c.trunkX0, c.trunkX1);
  } else {
    c.trunkY0 = c.trunkY1 = crownEnd;  // no trunk: an empty strip, not drawn
    c.trunkX0 = c.trunkX1 = 0;
  }
  return c;
}

// A flower: five petals, each a six-cornered fan from its root at the heart
// to its tip, bending up towards the tip so that the head is a bowl;
// the root is white and the color grows along the petal. The stem is a
// triangle, wide at the foot and ending under the head, its width across
// `side` (the camera's right, so it keeps its width from where it is seen).
void Flora::putFlower(g3::Vertex *v, const vec3f &head, const vec3f &n, const vec3f &a,
                      const vec3f &b, float s, float yaw0, const vec3f &foot, const vec3f &side,
                      const colorf &petal, const colorf &root, const colorf &stem) {
  const g2::Color cPetal = g2::makeColorF(petal), cRoot = g2::makeColorF(root), cMid = g2::makeColorF(lerp(root, petal, 0.55f));
  int k = 0;
  for (int p = 0; p < PETALS; p++) {
    const float ang = yaw0 + p * (2 * PI / PETALS);
    const float ca = std::cos(ang), sa = std::sin(ang);
    const vec3f out = a * ca + b * sa, across = a * (-sa) + b * ca;
    for (int j = 0; j < PETAL_VERTS; j++) {
      const float along = PETAL[j][0], wide = PETAL[j][1];
      // The petal bends up ever more steeply towards its tip: the head is
      // a bowl, not a plate, seen from the side too
      const vec3f pos = head + out * (along * s) + across * (wide * s) + n * (1.0f * along * along * s);
      const g2::Color c = j == 0 ? cRoot : (j == 1 || j == PETAL_VERTS - 1) ? cMid : cPetal;
      v[k++] = {pos, n, {0, 0}, c};
    }
  }
  const g2::Color cStem = g2::makeColorF(stem), cStemTop = g2::makeColorF(lerp(stem, {0.5f, 0.75f, 0.3f, 1}, 0.4f));
  const float hw = 0.11f * s;
  v[k++] = {foot - side * hw, {0, 1, 0}, {0, 0}, cStem};
  v[k++] = {foot + side * hw, {0, 1, 0}, {0, 0}, cStem};
  v[k++] = {head - n * (0.02f * s), {0, 1, 0}, {0, 0}, cStemTop};
}

// A broadleaf tree of scale 1 (about 7 m): the trunk, bowed a little to one
// side at its middle, forks at its top into two limbs, and each of them
// into two branches that reach up into the crown; three roots run out of
// its foot into the ground. The crown is a cloud of loose
// triangles in a lumpy ellipsoid: a few large ones near the heart cover it
// cheaply, and towards the edge they get smaller and denser, which is where
// the silhouette gets its detail. The triangles inside and underneath are
// dark, those on top and at the edge light, with some randomness; the
// renderer lights each with a normal pointing out of the crown.
void Flora::buildTree(int kind) {
  Rng rng(1000u + (uint32_t)kind * 77u);
  TreeShape &sh = treeShapes_[kind];
  sh.forkY = 1.6f + 0.4f * rng.uniform();

  // The bark, as rings of vertices along the trunk and the branches, the
  // normals radial (the renderer shades them smoothly, so even four sides
  // read as round): a ring of n vertices of radius rad around c across the
  // axis, the side between two such rings, and a ring closed to a tip
  g3::Vertex *bv = barkVerts_ + (size_t)kind * BARK_VERTS;
  uint16_t *bi = barkIdx_;
  int nv = 0, ni = 0;
  auto ring = [&](const vec3f &c, const vec3f &axis, float rad, int n) {
    const vec3f a = g3::normalize(axis);
    const vec3f any = std::fabs(a.y) < 0.9f ? vec3f{0, 1, 0} : vec3f{1, 0, 0};
    const vec3f u = g3::normalize(g3::cross(any, a)), w = g3::cross(a, u);
    const int first = nv;
    for (int i = 0; i < n; i++) {
      const float ang = (float)i * (2 * PI / n);
      const vec3f nr = u * std::cos(ang) + w * std::sin(ang);
      bv[nv++] = {c + nr * rad, nr, {0, 0}, g3::VERTEX_WHITE};
    }
    return first;
  };
  auto tube = [&](int r0, int r1, int n) {
    for (int i = 0; i < n; i++) {
      const int j = (i + 1) % n;
      bi[ni++] = (uint16_t)(r0 + i); bi[ni++] = (uint16_t)(r0 + j); bi[ni++] = (uint16_t)(r1 + i);
      bi[ni++] = (uint16_t)(r0 + j); bi[ni++] = (uint16_t)(r1 + j); bi[ni++] = (uint16_t)(r1 + i);
    }
  };
  auto tip = [&](int r0, int n, const vec3f &p, const vec3f &axis) {
    const int t = nv;
    bv[nv++] = {p, g3::normalize(axis), {0, 0}, g3::VERTEX_WHITE};
    for (int i = 0; i < n; i++) {
      const int j = (i + 1) % n;
      bi[ni++] = (uint16_t)(r0 + i); bi[ni++] = (uint16_t)(r0 + j); bi[ni++] = (uint16_t)t;
    }
  };
  auto dirOf = [](float yaw, float tilt) {
    return vec3f{std::sin(yaw) * std::sin(tilt), std::cos(tilt), std::cos(yaw) * std::sin(tilt)};
  };
  // The trunk, bowed out to one side at its middle
  const float bendYaw = rng.range(0, 2 * PI);
  const vec3f bend = {std::sin(bendYaw), 0, std::cos(bendYaw)};
  const vec3f foot = {0, -0.1f, 0};
  const vec3f mid = bend * rng.range(0.14f, 0.24f) + vec3f{0, sh.forkY * rng.range(0.45f, 0.6f), 0};
  const vec3f top = bend * rng.range(-0.04f, 0.08f) + vec3f{0, sh.forkY, 0};
  const vec3f d0 = g3::normalize(mid - foot), d1 = g3::normalize(top - mid);
  const int rFoot = ring(foot, d0, 0.34f, TRUNK_SIDES);
  const int rMid = ring(mid, d0 + d1, 0.25f, TRUNK_SIDES);
  const int rTop = ring(top, d1, 0.19f, TRUNK_SIDES);
  tube(rFoot, rMid, TRUNK_SIDES);
  tube(rMid, rTop, TRUNK_SIDES);
  // Three roots from the foot of the trunk, a third of a turn apart, each
  // a three-sided pyramid running out and a little down into the ground,
  // its base hidden inside the trunk
  const float rootYaw0 = rng.range(0, 2 * PI);
  for (int i = 0; i < ROOTS; i++) {
    const float yaw = rootYaw0 + i * (2 * PI / 3) + rng.range(-0.3f, 0.3f);
    const float down = rng.range(0.3f, 0.45f);
    const vec3f d = {std::sin(yaw) * std::cos(down), -std::sin(down), std::cos(yaw) * std::cos(down)};
    const vec3f base = vec3f{0, 0.4f, 0} + d * 0.1f;
    const int rr = ring(base, d, 0.17f, ROOT_SIDES);
    tip(rr, ROOT_SIDES, base + d * rng.range(1.0f, 1.3f), d);
  }
  // Two limbs from the top of the trunk, roughly opposite, each forking
  // into two branches that end in a point
  const float yaw0 = rng.range(0, 2 * PI);
  for (int i = 0; i < 2; i++) {
    const float yaw = yaw0 + i * PI + rng.range(-0.5f, 0.5f), tilt = rng.range(0.5f, 0.8f);
    const vec3f d = dirOf(yaw, tilt);
    const vec3f base = top - vec3f{0, 0.08f, 0};
    const vec3f end = base + d * rng.range(1.0f, 1.5f);
    const int rb = ring(base, d, 0.15f, LIMB_SIDES), re = ring(end, d, 0.09f, LIMB_SIDES);
    tube(rb, re, LIMB_SIDES);
    for (int k = 0; k < 2; k++) {
      const float yaw2 = yaw + (k ? 1 : -1) * rng.range(0.5f, 0.8f);
      const float tilt2 = tilt + rng.range(-0.15f, 0.3f);
      const vec3f d2 = dirOf(yaw2, tilt2);
      const int rk = ring(end - d2 * 0.05f, d2, 0.08f, BRANCH_SIDES);
      tip(rk, BRANCH_SIDES, end + d2 * rng.range(1.0f, 1.5f), d2);
    }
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
    const float size = lerp(1.5f, 0.3f, smoothstep(0.15f, 1.0f, rho)) * rng.range(0.75f, 1.25f);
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
    const g2::Color c = g2::makeColorF(lerp(dark, light, b));
    // Lit by a normal pointing out of the crown, so the sun side is brighter
    const vec3f lit = g3::normalize(vec3f{p.x - center.x, (p.y - center.y) * 1.3f, p.z - center.z});
    for (int j = 0; j < 3; j++) {
      const float a = a0 + j * (2 * PI / 3) + rng.range(-0.35f, 0.35f);
      const float rr = size * rng.range(0.8f, 1.2f);
      v[n++] = {p + e1 * (std::cos(a) * rr) + e2 * (std::sin(a) * rr), lit, {0, 0}, c};
    }
  }
  // A shrub: the crown's upper half (the triangles whose middle lies at or
  // a little under the center's height, so that the ground line is closed)
  // around the origin, which stands on the ground
  g3::Vertex *sv = shrubVerts_ + (size_t)kind * TREE_TRIS * 3;
  int ns = 0;
  for (int t = 0; t < TREE_TRIS; t++) {
    const g3::Vertex *tri = v + t * 3;
    const float midY = (tri[0].position.y + tri[1].position.y + tri[2].position.y) / 3;
    if (midY < center.y - 0.3f) continue;
    for (int j = 0; j < 3; j++) {
      sv[ns * 3 + j] = tri[j];
      sv[ns * 3 + j].position = tri[j].position - center;
    }
    ns++;
  }
  shrubTris_[kind] = ns;
}

void Flora::putShrub(g3::Graphics3D &r, const Tree &t) const {
  r.pushState();
  r.translate(t.pos);
  r.scale(t.scale, t.scale, t.scale);
  r.setMaterial(MAT_LEAVES);
  const int n = shrubTris_[t.kind] * 3;
  g3::VertexBuffer vb = {(uint16_t)n, shrubVerts_ + (size_t)t.kind * TREE_TRIS * 3};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, treeIdx_, nullptr};
  r.putPrimitive(prim);
  r.popState();
}

void Flora::putTree(g3::Graphics3D &r, const Tree &t) const {
  r.pushState();
  r.translate(t.pos);
  r.scale(t.scale, t.scale, t.scale);
  r.setMaterial(MAT_BARK);
  g3::VertexBuffer bvb = {(uint16_t)BARK_VERTS, barkVerts_ + (size_t)t.kind * BARK_VERTS};
  g3::Primitive bark = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(BARK_TRIS * 3), &bvb, barkIdx_,
                        nullptr};
  r.putPrimitive(bark);
  r.setMaterial(MAT_LEAVES);
  g3::VertexBuffer vb = {(uint16_t)(TREE_TRIS * 3), treeVerts_ + (size_t)t.kind * TREE_TRIS * 3};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(TREE_TRIS * 3), &vb, treeIdx_, nullptr};
  r.putPrimitive(prim);
  r.popState();
}

// For the rock k, put next, which stands at `foot` on ground of normal n
void Flora::setRockShade(const Frame &f, const Rock &k, const vec3f &foot, const vec3f &n, float sand,
                         float patch, float cover, float dist) const {
  RockShade &o = g_rockShade;
  const colorf t = f.shadowTint(cover), g = Grass::averageColor(f, n, cover, sand, patch);
  const float h = f.haze(dist), clear = 1.0f - h;
  o.tint = {t.r * clear, t.g * clear, t.b * clear, 1};
  o.haze = {f.hazeColor.r * h, f.hazeColor.g * h, f.hazeColor.b * h, 1};
  o.ground = {g.r * clear / stoneMean_.r, g.g * clear / stoneMean_.g, g.b * clear / stoneMean_.b, 1};
  // The height over the ground's plane at a point of the model, which is
  // scaled, turned by the yaw and moved
  const float sx = n.x / n.y, sz = n.z / n.y, c = std::cos(k.yaw), s = std::sin(k.yaw);
  o.perModel = {k.size.x * (sx * c - sz * s), k.size.y, k.size.z * (sx * s + sz * c)};
  o.above = k.pos.y - foot.y;
  o.invBand = 1.0f / (0.10f + 0.32f * k.size.y);
}

void Flora::putRock(g3::Graphics3D &r, const Rock &k) const {
  r.pushState();
  r.translate(k.pos);
  r.rotate(k.yaw, 0, 1, 0);
  r.scale(k.size);
  r.setMaterial(rockStone_);
  g3::VertexBuffer vb = {(uint16_t)(ROCK_TRIS * 3), rockVerts_ + (size_t)k.variant * ROCK_TRIS * 3};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(ROCK_TRIS * 3), &vb, rockIdx_, nullptr};
  r.putPrimitive(prim);
  r.popState();
}

void Flora::build(g3::Graphics3D &r, const Frame &f, const World &w) {
  const Camera &cam = f.cam;
  const float cosLimit = cam.cosHalfFovX(0.25f);
  Card *cards = cards_;
  int nc = 0;
  // Camera-facing cards
  const vec3f right = cam.right;
  const vec3f facing = {-cam.forward.x, 0, -cam.forward.z};

  // Trees and rocks: geometry when near, a card otherwise. Their feet are
  // put on the ground as the terrain mesh draws it (coarser far away than
  // the heightfield they were placed on), so the cards do not float
  f.applyLights(r);
  for (int i = 0; i < w.treeCount(); i++) {
    Tree t = w.tree(i);
    const float dx = t.pos.x - cam.eye.x, dz = t.pos.z - cam.eye.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 8.0f * t.scale && !cam.inHorizontalFov(t.pos, cosLimit)) continue;
    t.pos.y = f.groundAt(t.pos.x, t.pos.z) - 0.1f * t.scale;
    if (dist < tree3d_ * t.scale) {
      setObjectShade(f, t.pos, dist);
      if (t.shrub) putShrub(r, t); else putTree(r, t);
    } else if (nc < CARDS_MAX) {
      const float cover = World::cloudShadow(t.pos.x, t.pos.z, f.windPhase);
      const colorf c = f.shade({1, 1, 1, 1}, {0, 1, 0}, dist, cover);
      // The impostor was lit at paint time: only the haze and the shadow are
      // applied here, around a neutral brightness. Its foot sinks a little
      // further, under the slopes the mesh cuts across. A tree is two cards,
      // the trunk's narrow strip and the crown's wide one (see measureTree);
      // a shrub one card, the crown's upper half standing on the ground
      const vec3f base = {t.pos.x, t.pos.y - 0.25f * t.scale, t.pos.z};
      const g2::Color col = g2::makeColorF({c.r / 1.3f, c.g / 1.3f, c.b / 1.3f, 1});
      const TreeCard &tc = treeCards_[t.kind];
      const float texel = 2 * TREE_EXTENT * t.scale / TREE_TEX;  // meters per texel
      // Rows y0..y1 (inclusive) of the picture, its bottom yb meters over
      // the foot
      auto strip = [&](int x0, int x1, int y0, int y1, float yb) {
        const float h = (y1 + 1 - y0) * texel;
        const float xc = (x0 + x1 + 1) * 0.5f, hw = (x1 + 1 - x0) * 0.5f * texel;
        const vec3f at = base + right * ((xc - TREE_TEX * 0.5f) * texel) + vec3f{0, yb, 0};
        cards[nc++] = {at, right * hw, {0, h, 0}, facing, &treeMat_[t.kind], col,
                       (float)x0 / TREE_TEX, (float)y0 / TREE_TEX, (float)(x1 + 1) / TREE_TEX,
                       (float)(y1 + 1) / TREE_TEX};
      };
      if (nc + 2 > CARDS_MAX) continue;
      if (t.shrub) {
        strip(tc.crownX0, tc.crownX1, tc.crownY0, tc.crownMid, 0.0f);
      } else {
        if (tc.crownY1 >= 0) {
          strip(tc.crownX0, tc.crownX1, tc.crownY0, tc.crownY1, (TREE_TEX - 1 - tc.crownY1) * texel);
        }
        if (tc.trunkY1 > tc.trunkY0) {
          strip(tc.trunkX0, tc.trunkX1, tc.trunkY0, tc.trunkY1, (TREE_TEX - 1 - tc.trunkY1) * texel);
        }
      }
    }
  }
  for (int i = 0; i < w.rockCount(); i++) {
    Rock k = w.rock(i);
    const float dx = k.pos.x - cam.eye.x, dz = k.pos.z - cam.eye.z;
    const float dist = std::sqrt(dx * dx + dz * dz);
    const float big = std::fmax(k.size.x, std::fmax(k.size.y, k.size.z));
    if (dist > 4.0f * big && !cam.inHorizontalFov(k.pos, cosLimit)) continue;
    const float ground = f.groundAt(k.pos.x, k.pos.z);
    k.pos.y = ground - k.size.y * 0.35f;
    if (k.pos.y + k.size.y * 1.3f < f.waterLevel) continue;  // sunk
    if (dist < ROCK_3D_DIST * big) {
      const float e = 0.8f * big;
      const vec3f n = g3::normalize({f.groundAt(k.pos.x - e, k.pos.z) - f.groundAt(k.pos.x + e, k.pos.z), 2 * e,
                                     f.groundAt(k.pos.x, k.pos.z - e) - f.groundAt(k.pos.x, k.pos.z + e)});
      const vec3f foot = {k.pos.x, ground, k.pos.z};
      setRockShade(f, k, foot, n, World::sandiness(foot.x, foot.z, ground), Grass::patchAt(f, foot),
                   World::cloudShadow(k.pos.x, k.pos.z, f.windPhase), dist);
      putRock(r, k);
    } else if (nc < CARDS_MAX && dist < 260.0f) {
      const colorf c = f.shade({1, 1, 1, 1}, {0, 1, 0}, dist,
                               World::cloudShadow(k.pos.x, k.pos.z, f.windPhase));
      const float hw = std::fmax(k.size.x, k.size.z) * ROCK_EXTENT;
      cards[nc++] = {{k.pos.x, k.pos.y - k.size.y * ROCK_EXTENT, k.pos.z}, right * hw,
                     {0, 2 * k.size.y * ROCK_EXTENT, 0}, facing, &rockMat_,
                     g2::makeColorF({c.r / 1.3f, c.g / 1.3f, c.b / 1.3f, 1}), 0, 0, 1, 1};
    }
  }

  // Flowers: at most one per 1 m cell, everywhere but thicker in the patches
  // of the density map. The cells are visited by blocks of 4 m (the density
  // once per block, the view test too), nearest block first, so that a full
  // buffer drops the far ones. The level of detail follows the size of the
  // head on the screen: geometry above about 18 pixels, a card above 4, a
  // point of 2 pixels beyond and of 1 pixel farther still.
  int n3 = 0, nStems = 0, nPts = 0;
  constexpr int BLOCK = 4;
  constexpr float HEAD = 0.23f;  // the typical diameter of a head, m
  const float focal = f.height * 0.5f / std::tan(cam.fovY * 0.5f);  // pixels per radian, about
  const float d3d = std::fmin(9.0f, HEAD * focal / 18.0f);
  const float dCard = std::fmin(30.0f, HEAD * focal / 4.5f);
  const float dStem = dCard * 0.6f;
  const float dPoint2 = HEAD * focal / 2.5f;
  const int bx0 = (int)std::floor(cam.eye.x / BLOCK), bz0 = (int)std::floor(cam.eye.z / BLOCK);
  const int RB = (int)(FLOWER_RADIUS / BLOCK) + 1;
  const float cosLimitWide = cam.cosHalfFovX(0.6f);
  const float reach = FLOWER_RADIUS + BLOCK;
  for (int ring = 0; ring <= RB && nPts < FLOWER_POINTS_MAX; ring++) {
    const int blocks = ringCells(ring);
    for (int k = 0; k < blocks && nPts < FLOWER_POINTS_MAX; k++) {
      int dx, dz;
      ringCell(ring, k, dx, dz);
      const float bxc = (bx0 + dx + 0.5f) * BLOCK, bzc = (bz0 + dz + 0.5f) * BLOCK;
      const float bdx = bxc - cam.eye.x, bdz = bzc - cam.eye.z;
      const float bd2 = bdx * bdx + bdz * bdz;
      if (bd2 > reach * reach) continue;
      if (bd2 > 36.0f && !cam.inHorizontalFov({bxc, cam.eye.y, bzc}, cosLimitWide)) continue;
      const float fill = 0.05f + 0.11f * World::flowerDensity(bxc, bzc);
      for (int cj = 0; cj < BLOCK * BLOCK && nPts < FLOWER_POINTS_MAX; cj++) {
        const int cx = (bx0 + dx) * BLOCK + (cj & 3), cz = (bz0 + dz) * BLOCK + (cj >> 2);
        const uint32_t h = hash32(cx, cz, 140);
        if (hash01(h ^ 0xabcu) > fill) continue;
        const float x = cx + hash01(h), z = cz + hash01(h ^ 0x77777u);
        const float ddx = x - cam.eye.x, ddz = z - cam.eye.z;
        const float d2 = ddx * ddx + ddz * ddz;
        if (d2 > FLOWER_RADIUS * FLOWER_RADIUS) continue;
        if (d2 > 4.0f && !cam.inHorizontalFov({x, cam.eye.y, z}, cosLimit)) continue;
        const float dist = std::sqrt(d2);
        const float hue = hash01(h ^ 0x5555u);  // 0 yellow .. 1 red
        const colorf petal = hue < 0.5f ? lerp({1.0f, 0.88f, 0.12f, 1}, {1.0f, 0.55f, 0.1f, 1}, hue * 2)
                                        : lerp({1.0f, 0.55f, 0.1f, 1}, {0.92f, 0.16f, 0.1f, 1}, hue * 2 - 1);
        const float cover = World::cloudShadow(x, z, f.windPhase);
        const colorf c = f.shade(petal, {0, 1, 0}, dist, cover);
        const float s = 0.09f + 0.05f * hash01(h ^ 0x999u);
        const float ground = f.groundAt(x, z);
        if (ground < f.waterLevel + FLOWER_MIN_UP) continue;  // in the water, or on the sand
        const float height = 0.16f + 0.14f * hash01(h ^ 0x4321u);
        // The wind bends the stem: the head moves, the foot stays
        const vec2f sw = f.sway(x, z);
        const float bend = height * (0.8f + 0.4f * hash01(h ^ 0x8181u));
        const vec3f head = {x + sw.x * bend, ground + height - (sw.x * sw.x + sw.y * sw.y) * bend,
                            z + sw.y * bend};
        if (dist < d3d && n3 < FLOWERS_3D_MAX) {
          // Geometry: the head is a bowl tilted its own way, its normal
          // leaning from vertical by `tilt` (up to 20 degrees, so that the
          // switch to a card, which shows one seen from the side, does not
          // show) towards the yaw direction
          const float yaw = hash01(h ^ 0x2468u) * 2 * PI;
          const float tilt = (20.0f * PI / 180.0f) * hash01(h ^ 0x1357u);
          const float st = std::sin(tilt), ct = std::cos(tilt), sy = std::sin(yaw), cy = std::cos(yaw);
          const vec3f nrm = {st * sy, ct, st * cy};
          const vec3f a = {cy, 0, -sy};             // across the lean, horizontal
          const vec3f b = {-ct * sy, st, -ct * cy};  // along the lean, up the slope of the disc
          const colorf white = f.shade({1, 1, 0.95f, 1}, {0, 1, 0}, dist, cover);
          const colorf stem = f.shade(STEM_GREEN, {0, 1, 0}, dist, cover);
          putFlower(flowerVerts_ + n3 * FLOWER_VERTS, head, nrm, a, b, s,
                    hash01(h ^ 0x6c6cu) * 2 * PI, {x, ground - 0.01f, z}, right, c, white, stem);
          n3++;
        } else if (dist < dCard && nc < CARDS_MAX) {
          const float e = FLOWER_EXTENT * s;
          cards[nc++] = {head - vec3f{0, e, 0}, right * e, {0, 2 * e, 0}, facing, &flowerMat_, g2::makeColorF(c),
                         0, 0, 1, 1};
          if (dist < dStem && nStems < FLOWER_CARDS_MAX) {
            const g2::Color scol = g2::makeColorF(f.shade(STEM_GREEN, {0, 1, 0}, dist, cover));
            stemVerts_[nStems * 2] = {{x, ground, z}, {0, 1, 0}, {0, 0}, scol};
            stemVerts_[nStems * 2 + 1] = {head, {0, 1, 0}, {0, 0}, scol};
            nStems++;
          }
        } else {
          pointSize_[nPts] = dist < dPoint2 ? 2 : 1;
          pointVerts_[nPts++] = {head, {0, 1, 0}, {0, 0}, g2::makeColorF(c)};
        }
      }
    }
  }
  flushCards(r, cards, nc);
  r.disableParallelLight();
  r.disableEnvironmentLight();
  if (n3 > 0) {
    g3::VertexBuffer vb = {(uint16_t)(n3 * FLOWER_VERTS), flowerVerts_};
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n3 * FLOWER_TRIS * 3), &vb,
                          flowerIdx_, &MAT_FLOWER};
    r.putPrimitive(prim);
  }
  if (nStems > 0) {
    g3::VertexBuffer vb = {(uint16_t)(nStems * 2), stemVerts_};
    g3::Primitive stems = {g3::PrimitiveType::LINES, 0, (uint16_t)(nStems * 2), &vb, stemIdx_, &MAT_STEM};
    r.putPrimitive(stems);
  }
  // The points, one primitive per size
  for (int size = 2; size >= 1 && nPts > 0; size--) {
    int m = 0;
    for (int i = 0; i < nPts; i++) {
      if (pointSize_[i] == size) pointIdx_[m++] = (uint16_t)i;
    }
    if (m == 0) continue;
    g3::VertexBuffer vb = {(uint16_t)nPts, pointVerts_};
    g3::Primitive pts = {g3::PrimitiveType::POINTS, 0, (uint16_t)m, &vb, pointIdx_, &MAT_STEM};
    r.setPointSize(size);
    r.putPrimitive(pts);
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
      v[0] = {top - c.ax, c.nrm, {c.u0, c.v0}, c.color};
      v[1] = {top + c.ax, c.nrm, {c.u1, c.v0}, c.color};
      v[2] = {c.base + c.ax, c.nrm, {c.u1, c.v1}, c.color};
      v[3] = {c.base - c.ax, c.nrm, {c.u0, c.v1}, c.color};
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
