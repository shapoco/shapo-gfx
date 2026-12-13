#include "sky.hpp"

#include <algorithm>

namespace grassland3d {

namespace {

// The clouds' colors: where the sun hits them, and in their own shade (the
// undersides and the hollows, which the sky lights blue)
constexpr colorf CLOUD_LIT = {1.0f, 1.0f, 1.0f, 1};
constexpr colorf CLOUD_SHADE = {0.5f, 0.7f, 0.9f, 1};
constexpr float CLOUD_EL_MAX = 26.0f * PI / 180.0f;  // the elevation of the highest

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
// Lit by the sun from its side: a touch of warmth facing it
colorf cloudTint(const vec3f &d, const vec3f &sunDir) {
  const float toSun = clampf(g3::dot(d, sunDir) * 0.5f + 0.5f, 0, 1);
  return lerp({0.9f, 0.93f, 1.0f, 1}, {1.0f, 0.98f, 0.93f, 1}, toSun);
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
  quadVerts_ = pool.array<g3::Vertex>((CLOUDS + 3) * 4);
  glowTex_ = pool.array<uint16_t>(64 * 64);
  for (int i = 0; i < CLOUD_TEXTURES; i++) cloudTex_[i] = pool.array<uint16_t>(CLOUD_W * CLOUD_H);
  if (!quadVerts_ || !glowTex_) return false;
  for (int i = 0; i < CLOUD_TEXTURES; i++) {
    if (!cloudTex_[i]) return false;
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
    c.el = rng.range(6.0f * PI / 180.0f, CLOUD_EL_MAX);
    c.width = rng.range(300.0f, 560.0f) * (0.7f + 0.3f * (c.el / 0.45f));
    c.speed = rng.range(0.0025f, 0.005f);
    c.tex = (uint8_t)rng.below(CLOUD_TEXTURES);
  }
  std::sort(clouds_, clouds_ + CLOUDS, [](const Cloud &a, const Cloud &b) { return a.el > b.el; });
  return true;
}

void Sky::update(const Frame &f) {
  for (int i = 0; i < CLOUDS; i++) {
    clouds_[i].az += clouds_[i].speed * f.dt * f.windStrength;
    if (clouds_[i].az > 2 * PI) clouds_[i].az -= 2 * PI;
  }
}

// Where the ray at an azimuth, rising by `rise` per meter, meets the upright
// quad of a cloud, in texels of its picture; false when it misses
bool Sky::meets(const Cloud &c, float az, float rise, vec2f &at) {
  float daz = az - c.az;
  while (daz > PI) daz -= 2 * PI;
  while (daz < -PI) daz += 2 * PI;
  if (std::fabs(daz) > 1.0f) return false;
  const float away = CLOUD_DIST * std::cos(c.el), perMeter = CLOUD_W / c.width;
  at.x = CLOUD_W * 0.5f + away * std::tan(daz) * perMeter;
  if (at.x < 0 || at.x >= CLOUD_W) return false;
  at.y = CLOUD_H * 0.5f - (away / std::cos(daz) * rise - CLOUD_DIST * std::sin(c.el)) * perMeter;
  return at.y >= 0 && at.y < CLOUD_H;
}

float Sky::cover(const vec3f &d) const {
  const float el = std::asin(clampf(d.y, -1, 1));
  if (el <= 0 || el > CLOUD_EL_MAX + 0.25f) return 0;
  const float az = std::atan2(d.x, -d.z), rise = std::tan(el);
  float best = 0;
  vec2f at;
  for (const Cloud &c : clouds_) {
    if (meets(c, az, rise, at)) best = std::fmax(best, (cloudTex_[c.tex][(int)at.y * CLOUD_W + (int)at.x] >> 12) / 15.0f);
  }
  return best;
}

colorf Sky::cloudsOver(colorf sky, const vec3f &d, const vec2f &blur, const vec3f &sunDir) const {
  const float el = std::asin(clampf(d.y, -1, 1));
  if (el <= 0 || el > CLOUD_EL_MAX + 0.25f) return sky;
  const float az = std::atan2(d.x, -d.z), rise = std::tan(el);
  vec2f at;
  for (const Cloud &c : clouds_) {
    if (!meets(c, az, rise, at)) continue;
    // The mean of the texels around
    const float texels = CLOUD_DIST * CLOUD_W / c.width;  // per radian
    const float rx = std::fmax(0.5f, blur.x * texels), ry = std::fmax(0.5f, blur.y * texels);
    const int x0 = std::max(0, (int)(at.x - rx + 0.5f)), x1 = std::min(CLOUD_W, std::max((int)(at.x + rx + 0.5f), x0 + 1));
    const int y0 = std::max(0, (int)(at.y - ry + 0.5f)), y1 = std::min(CLOUD_H, std::max((int)(at.y + ry + 0.5f), y0 + 1));
    int sa = 0, sr = 0, sg = 0, sb = 0, n = 0;
    for (int j = y0; j < y1; j++) {
      for (int i = x0; i < x1; i++, n++) {
        const int p = cloudTex_[c.tex][j * CLOUD_W + i], a = p >> 12;
        sa += a, sr += a * ((p >> 8) & 15), sg += a * ((p >> 4) & 15), sb += a * (p & 15);
      }
    }
    if (sa == 0) continue;
    const colorf tint = cloudTint(dirOf(c.az, c.el), sunDir);
    const float k = 1.0f / (15 * sa);
    sky = lerp(sky, {sr * k * tint.r, sg * k * tint.g, sb * k * tint.b, 1}, sa / (15.0f * n));
  }
  return sky;
}

void Sky::build(g3::Graphics3D &r, const Frame &f, int slot) {
  r.beginLayer(g3::LayerFlags::NO_DEPTH);
  r.disableParallelLight();
  r.disableEnvironmentLight();
  buildPlate(r, f, slot);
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
  const float halfH = SKY_R * tanHalf * 1.02f;
  g3::Vertex *v = quadVerts_ + (CLOUDS + 2) * 4;
  makeQuad(v, cam.eye + cam.forward * SKY_R, cam.right, cam.up, halfH * cam.aspect, halfH,
           g3::VERTEX_WHITE);
  const g3::VertexBuffer vb = {4, v};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, QUAD_IDX, &plateMat_[slot]};
  r.putPrimitive(p);
}

void Sky::buildSun(g3::Graphics3D &r, const Frame &f) {
  // The glow (textured, additive) and the disc, both facing the camera
  const vec3f center = f.cam.eye + f.sunDir * (SKY_R * 0.95f);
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
  for (int k = 0; k < CLOUDS; k++) {
    const Cloud &c = clouds_[k];
    const vec3f d = dirOf(c.az, c.el);
    // Skip clouds well outside the view (the camera never rolls)
    const float ang = f.cam.horizontalAngle(f.cam.eye + d * CLOUD_DIST);
    const float fullW = c.width * 0.5f, fullH = fullW * ((float)CLOUD_H / CLOUD_W);
    if (ang > f.cam.fovX() * 0.5f + std::atan(fullW / CLOUD_DIST) + 0.1f) continue;
    g3::Vertex *v = quadVerts_ + k * 4;
    const colorf tint = cloudTint(d, f.sunDir);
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
