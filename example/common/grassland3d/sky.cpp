#include "sky.hpp"

#include <algorithm>

namespace grassland3d {

namespace {

constexpr int DOME_SEG = 16;
constexpr float DOME_EL[] = {-20, -5, 0, 6, 15, 30, 50};  // degrees; plus the pole
// The clouds' colors: where the sun hits them, and in their own shade (the
// undersides and the hollows, which the sky lights blue)
constexpr colorf CLOUD_LIT = {1.0f, 1.0f, 1.0f, 1};
constexpr colorf CLOUD_SHADE = {0.5f, 0.7f, 0.9f, 1};
constexpr int DOME_ROWS = sizeof(DOME_EL) / sizeof(DOME_EL[0]);

const g3::Material MAT_DOME = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE,
                               0, 0, 0,
                               g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
const g3::Material MAT_SUN = {{1.0f, 0.97f, 0.85f, 1}, {1, 1, 1, 1}, nullptr,
                              g3::BlendMode::ADD, 0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
const uint16_t QUAD_IDX[6] = {0, 2, 1, 0, 3, 2};

// Sky color at an elevation (radians above the horizon)
colorf skyColor(float el) {
  const colorf zenith = {0.15f, 0.40f, 0.86f, 1};
  const colorf mid = {0.40f, 0.63f, 0.94f, 1};
  const colorf horizon = {0.76f, 0.85f, 0.96f, 1};
  if (el < 0) return lerp(horizon, {0.66f, 0.76f, 0.88f, 1}, clampf(-el / 0.35f, 0, 1));
  const float t = el / (PI / 2);
  return t < 0.3f ? lerp(horizon, mid, t / 0.3f) : lerp(mid, zenith, (t - 0.3f) / 0.7f);
}

vec3f dirOf(float az, float el) {
  const float c = std::cos(el);
  return {std::sin(az) * c, std::sin(el), -std::cos(az) * c};
}
vec3f rightOf(float az) { return {std::cos(az), 0, std::sin(az)}; }

// A camera-facing quad (cylindrical: its up axis stays vertical) showing the
// box (u0, v0)-(u1, v1) of its texture, which spans the whole quad
void makeQuad(g3::Vertex *v, const vec3f &center, const vec3f &right, const vec3f &up,
              float halfW, float halfH, g2::Color color, float u0 = 0, float v0 = 0,
              float u1 = 1, float v1 = 1) {
  const vec3f n = g3::normalize(g3::cross(right, up));
  v[0] = {center - right * halfW + up * halfH, n, {u0, v0}, color};
  v[1] = {center + right * halfW + up * halfH, n, {u1, v0}, color};
  v[2] = {center + right * halfW - up * halfH, n, {u1, v1}, color};
  v[3] = {center - right * halfW - up * halfH, n, {u0, v1}, color};
}

}  // namespace

bool Sky::init(Pool &pool, int height) {
  height_ = height;
  const colorf plain = skyColor(0.25f);  // without custom shaders
  for (int s = 0; s < 2; s++) {
    rowColor_[s] = pool.array<uint16_t>((size_t)height);
    if (!rowColor_[s]) return false;
    plateShader_[s] = {nullptr, shadeRows, rowColor_[s]};
    plateMat_[s] = {plain, plain, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0, &plateShader_[s]};
  }
  // Dome: rows of DOME_SEG vertices and the pole
  domeVertCount_ = DOME_ROWS * DOME_SEG + 1;
  domeIdxCount_ = (DOME_ROWS - 1) * DOME_SEG * 6 + DOME_SEG * 3;
  domeVerts_ = pool.array<g3::Vertex>(domeVertCount_);
  domeIdx_ = pool.array<uint16_t>(domeIdxCount_);
  quadVerts_ = pool.array<g3::Vertex>((CLOUDS + 3) * 4);
  glowTex_ = pool.array<uint16_t>(64 * 64);
  for (int i = 0; i < CLOUD_TEXTURES; i++) cloudTex_[i] = pool.array<uint16_t>(CLOUD_W * CLOUD_H);
  if (!domeVerts_ || !domeIdx_ || !quadVerts_ || !glowTex_) return false;
  for (int i = 0; i < CLOUD_TEXTURES; i++) {
    if (!cloudTex_[i]) return false;
  }
  int n = 0;
  for (int row = 0; row + 1 < DOME_ROWS; row++) {
    for (int s = 0; s < DOME_SEG; s++) {
      const int a = row * DOME_SEG + s, b = row * DOME_SEG + (s + 1) % DOME_SEG;
      const int c = a + DOME_SEG, d = b + DOME_SEG;
      domeIdx_[n++] = a; domeIdx_[n++] = b; domeIdx_[n++] = c;
      domeIdx_[n++] = b; domeIdx_[n++] = d; domeIdx_[n++] = c;
    }
  }
  const int pole = DOME_ROWS * DOME_SEG;
  for (int s = 0; s < DOME_SEG; s++) {
    const int a = (DOME_ROWS - 1) * DOME_SEG + s;
    const int b = (DOME_ROWS - 1) * DOME_SEG + (s + 1) % DOME_SEG;
    domeIdx_[n++] = a; domeIdx_[n++] = b; domeIdx_[n++] = pole;
  }

  // Sun glow: a radial falloff
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 64; x++) {
      const float dx = (x + 0.5f) / 32.0f - 1.0f, dy = (y + 0.5f) / 32.0f - 1.0f;
      const float d = std::sqrt(dx * dx + dy * dy);
      const float a = clampf(1.0f - d, 0, 1);
      glowTex_[y * 64 + x] = g2::makeArgb4444((uint32_t)(a * a * a * 15.0f + 0.5f), 15, 14, 11);
    }
  }
  glowTexture_ = {g3::PixelFormat::ARGB4444, 64, 64, 128, glowTex_};
  glowMat_ = {{1, 1, 1, 0.75f}, {1, 1, 1, 1}, &glowTexture_, g3::BlendMode::ADD, 0, 0, 0,
              g3::MaterialFlags::TEXTURE | g3::MaterialFlags::DOUBLE_SIDED};

  // Clouds: an ellipse of fractal noise, flat underneath, white on top and a
  // little gray below
  for (int k = 0; k < CLOUD_TEXTURES; k++) {
    uint16_t *px = cloudTex_[k];
    const uint32_t seed = 300 + (uint32_t)k * 17;
    for (int y = 0; y < CLOUD_H; y++) {
      for (int x = 0; x < CLOUD_W; x++) {
        const float u = (x + 0.5f) / CLOUD_W, v = (y + 0.5f) / CLOUD_H;
        const float ex = (u - 0.5f) / 0.46f;
        const float ey = v < 0.62f ? (v - 0.62f) / 0.5f : (v - 0.62f) / 0.3f;
        const float e = 1.0f - ex * ex - ey * ey;
        const float nse = fbm(u * 6.0f + k * 3.0f, v * 3.0f, 3, seed);
        const float body = e + 0.55f * nse;
        const float a = smoothstep(0.08f, 0.42f, body);
        if (a <= 0.02f) {
          px[y * CLOUD_W + x] = 0;
          continue;
        }
        // Shaded: lit from above, into the shade towards the bottom and
        // the hollows
        const float lit = clampf(0.3f + 0.9f * (0.62f - v) + 0.4f * nse, 0.0f, 1.0f);
        const colorf c = lerp(CLOUD_SHADE, CLOUD_LIT, lit);
        px[y * CLOUD_W + x] =
            g2::makeArgb4444((uint32_t)(a * 15.0f + 0.5f), (uint32_t)(c.r * 15.0f + 0.5f),
                             (uint32_t)(c.g * 15.0f + 0.5f), (uint32_t)(c.b * 15.0f + 0.5f));
      }
    }
    cloudTexture_[k] = {g3::PixelFormat::ARGB4444, CLOUD_W, CLOUD_H, CLOUD_W * 2, px};
    // The box holding the cloud: the quad is cut down to it, since every
    // texel of a translucent quad costs, transparent ones too
    int x0 = CLOUD_W, y0 = CLOUD_H, x1 = -1, y1 = -1;
    for (int y = 0; y < CLOUD_H; y++) {
      for (int x = 0; x < CLOUD_W; x++) {
        if (px[y * CLOUD_W + x] == 0) continue;
        x0 = std::min(x0, x), x1 = std::max(x1, x);
        y0 = std::min(y0, y), y1 = std::max(y1, y);
      }
    }
    cloudBox_[k][0] = (float)x0 / CLOUD_W;
    cloudBox_[k][1] = (float)y0 / CLOUD_H;
    cloudBox_[k][2] = (float)(x1 + 1) / CLOUD_W;
    cloudBox_[k][3] = (float)(y1 + 1) / CLOUD_H;
    cloudMat_[k] = {{1, 1, 1, 1}, {1, 1, 1, 1}, &cloudTexture_[k], g3::BlendMode::ALPHA, 0, 0, 0,
                    g3::MaterialFlags::TEXTURE | g3::MaterialFlags::VERTEX_COLOR |
                        g3::MaterialFlags::DOUBLE_SIDED};
  }
  // Cloud placement: spread around the horizon, lower ones farther apart
  Rng rng(4242);
  for (int i = 0; i < CLOUDS; i++) {
    Cloud &c = clouds_[i];
    c.az = (i + rng.range(0.1f, 0.9f)) * (2 * PI / CLOUDS);
    c.el = rng.range(6.0f, 26.0f) * PI / 180.0f;
    c.width = rng.range(300.0f, 560.0f) * (0.7f + 0.3f * (c.el / 0.45f));
    c.speed = rng.range(0.0025f, 0.005f);
    c.tex = (uint8_t)rng.below(CLOUD_TEXTURES);
  }
  return true;
}

void Sky::update(const Frame &f) {
  for (int i = 0; i < CLOUDS; i++) {
    clouds_[i].az += clouds_[i].speed * f.dt * f.windStrength;
    if (clouds_[i].az > 2 * PI) clouds_[i].az -= 2 * PI;
  }
}

float Sky::cover(const vec3f &d) const {
  const float el = std::asin(clampf(d.y, -1, 1));
  const float az = std::atan2(d.x, -d.z);
  float best = 0;
  for (int i = 0; i < CLOUDS; i++) {
    const Cloud &c = clouds_[i];
    float daz = az - c.az;
    while (daz > PI) daz -= 2 * PI;
    while (daz < -PI) daz += 2 * PI;
    const float halfW = c.width * 0.5f, halfH = halfW * ((float)CLOUD_H / CLOUD_W);
    const float x = CLOUD_DIST * std::tan(daz), y = CLOUD_DIST * (el - c.el);
    if (std::fabs(daz) > PI / 2 || std::fabs(x) >= halfW || std::fabs(y) >= halfH) continue;
    const int tx = (int)((x / halfW * 0.5f + 0.5f) * CLOUD_W);
    const int ty = (int)((0.5f - y / halfH * 0.5f) * CLOUD_H);
    const uint16_t p = cloudTex_[c.tex][ty * CLOUD_W + tx];
    best = std::fmax(best, (float)(p >> 12) / 15.0f);
  }
  return best;
}

void Sky::build(g3::Graphics3D &r, const Frame &f, bool withDome, int slot) {
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  r.disableParallelLight();
  r.disableEnvironmentLight();
  if (withDome) buildDome(r, f); else buildPlate(r, f, slot);
  buildSun(r, f);
  buildClouds(r, f);
}

colorf Sky::rowColor(float el) { return skyColor(el); }

// A plate across the view, a little larger than it, and the colors of its
// rows: below the horizon the haze the far ground fades into
void Sky::buildPlate(g3::Graphics3D &r, const Frame &f, int slot) {
  const Camera &cam = f.cam;
  const float tanHalf = std::tan(cam.fovY * 0.5f);
  const float fy = (height_ * 0.5f) / tanHalf;
  uint16_t *rows = rowColor_[slot];
  for (int y = 0; y < height_; y++) {
    const float el = cam.pitch + std::atan((height_ * 0.5f - (y + 0.5f)) / fy);
    const colorf c = el > 0 ? skyColor(el) : f.hazeColor;
    rows[y] = g2::packRgb565Swapped(c.r, c.g, c.b);
  }
  const float halfH = DOME_R * tanHalf * 1.02f;
  g3::Vertex *v = quadVerts_ + (CLOUDS + 2) * 4;
  makeQuad(v, cam.eye + cam.forward * DOME_R, cam.right, cam.up, halfH * cam.aspect, halfH,
           g3::VERTEX_WHITE);
  const g3::VertexBuffer vb = {4, v};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, QUAD_IDX, &plateMat_[slot]};
  r.putPrimitive(p);
}

void Sky::buildDome(g3::Graphics3D &r, const Frame &f) {
  const vec3f eye = f.cam.eye;
  for (int row = 0; row < DOME_ROWS; row++) {
    const float el = DOME_EL[row] * PI / 180.0f;
    for (int s = 0; s < DOME_SEG; s++) {
      const float az = s * (2 * PI / DOME_SEG);
      const vec3f d = dirOf(az, el);
      // Warmer and brighter around the sun, strongest near the horizon
      const float toSun = std::fmax(0.0f, g3::dot(d, f.sunDir));
      const float glow = std::pow(toSun, 6.0f) * 0.25f + std::pow(toSun, 24.0f) * 0.35f;
      colorf c = skyColor(el);
      c = lerp(c, {1.0f, 0.95f, 0.85f, 1}, glow);
      domeVerts_[row * DOME_SEG + s] = {eye + d * DOME_R, -d, {0, 0}, g2::makeColorF(c)};
    }
  }
  domeVerts_[DOME_ROWS * DOME_SEG] = {eye + vec3f{0, DOME_R, 0}, {0, -1, 0}, {0, 0},
                                      g2::makeColorF(skyColor(PI / 2))};
  g3::VertexBuffer vb = {(uint16_t)domeVertCount_, domeVerts_};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)domeIdxCount_, &vb, domeIdx_,
                        &MAT_DOME};
  r.putPrimitive(prim);
}

void Sky::buildSun(g3::Graphics3D &r, const Frame &f) {
  // The glow (textured, additive) and the disc, both facing the camera
  const vec3f center = f.cam.eye + f.sunDir * (DOME_R * 0.95f);
  const vec3f right = g3::normalize(g3::cross(f.sunDir, {0, 1, 0}));
  const vec3f up = g3::cross(right, f.sunDir);
  g3::Vertex *glow = quadVerts_ + CLOUDS * 4, *disc = glow + 4;
  const float dim = 1.0f - 0.6f * f.sunCover;
  makeQuad(glow, center, right, up, 110.0f, 110.0f, g3::VERTEX_WHITE);
  makeQuad(disc, center, right, up, 20.0f, 20.0f, g3::VERTEX_WHITE);
  g3::VertexBuffer vbg = {4, glow}, vbd = {4, disc};
  g3::Material glowMat = glowMat_;
  glowMat.diffuse.a *= dim;
  g3::Material sunMat = MAT_SUN;
  sunMat.diffuse.a = dim;
  g3::Primitive pg = {g3::PrimitiveType::TRIANGLES, 0, 6, &vbg, QUAD_IDX, &glowMat};
  g3::Primitive pd = {g3::PrimitiveType::TRIANGLES, 0, 6, &vbd, QUAD_IDX, &sunMat};
  r.putPrimitive(pg);
  r.putPrimitive(pd);
}

void Sky::buildClouds(g3::Graphics3D &r, const Frame &f) {
  // Higher clouds first: a lower one in front of it covers it
  int order[CLOUDS];
  for (int i = 0; i < CLOUDS; i++) order[i] = i;
  for (int i = 1; i < CLOUDS; i++) {
    for (int j = i; j > 0 && clouds_[order[j]].el > clouds_[order[j - 1]].el; j--) {
      const int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
    }
  }
  for (int k = 0; k < CLOUDS; k++) {
    const Cloud &c = clouds_[order[k]];
    const vec3f d = dirOf(c.az, c.el);
    // Skip clouds well outside the view (the camera never rolls)
    const float ang = f.cam.horizontalAngle(f.cam.eye + d * CLOUD_DIST);
    const float fullW = c.width * 0.5f, fullH = fullW * ((float)CLOUD_H / CLOUD_W);
    if (ang > f.cam.fovX() * 0.5f + std::atan(fullW / CLOUD_DIST) + 0.1f) continue;
    g3::Vertex *v = quadVerts_ + order[k] * 4;
    // Lit by the sun from its side: a touch of warmth facing it
    const float toSun = clampf(g3::dot(d, f.sunDir) * 0.5f + 0.5f, 0, 1);
    const colorf tint = lerp({0.9f, 0.93f, 1.0f, 1}, {1.0f, 0.98f, 0.93f, 1}, toSun);
    // The part of the quad the picture occupies
    const float *box = cloudBox_[c.tex];
    const vec3f right = rightOf(c.az), up = {0, 1, 0};
    const vec3f center = f.cam.eye + d * CLOUD_DIST + right * ((box[0] + box[2] - 1.0f) * fullW) +
                         up * ((1.0f - box[1] - box[3]) * fullH);
    makeQuad(v, center, right, up, (box[2] - box[0]) * fullW, (box[3] - box[1]) * fullH,
             g2::makeColorF(tint), box[0], box[1], box[2], box[3]);
    g3::VertexBuffer vb = {4, v};
    g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, QUAD_IDX, &cloudMat_[c.tex]};
    r.putPrimitive(p);
  }
}

}  // namespace grassland3d
