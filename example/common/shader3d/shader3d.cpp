#include "shader3d.hpp"

#include <algorithm>
#include <cstdio>

#include "shapoco/gfx2d/fonts.hpp"

namespace shader3d {

namespace {

// The camera looks at the model from far enough for a calm perspective; the
// 3D picture shows VIEW_HALF units up and down from the middle of the model
constexpr float EYE = 8.0f, Z_NEAR = 5.0f, Z_FAR = 11.0f;
constexpr float VIEW_HALF = 1.80f;

// The arrow of the light: from its tail to its tip, distances from the
// middle of the model
constexpr float ARROW_TAIL = 1.80f, ARROW_NECK = 1.54f, ARROW_TIP = 1.22f;
constexpr float SHAFT_R = 0.10f, HEAD_R = 0.21f;

constexpr float TURN_PER_SECOND = 0.45f;  // radians
constexpr float REST_SECONDS = 3.0f;      // until it turns by itself again
constexpr vec3f TURN_AXIS = {0, 0.92f, 0.39f};  // leaning towards the viewer, so the top shows
constexpr float TOUCH_R = 1.3f;                 // of the model, units

constexpr g2::Color BUTTON = g2::makeColor(112, 112, 116);
constexpr g2::Color RIM = g2::makeColor(188, 188, 192);

// The arrow is lit from the eye, not by the light it stands for
void arrowColor(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  using g3::scalar;
  using namespace g3::literals;
  const scalar facing = ctx.viewNormal(in.normal).z;
  const scalar l = 0.45_s + 0.55_s * (facing > 0_s ? facing : 0_s);
  out.color = {1_s * l, 0.80_s * l, 0.16_s * l};
}
const g3::Shader ARROW_SHADER = {arrowColor, nullptr};
g3::Material arrowMaterial() {
  g3::Material m = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
  m.shader = &ARROW_SHADER;
  return m;
}
const g3::Material ARROW = arrowMaterial();

// Put the columns of a rotation back at right angles: thousands of small
// turns add up to a skew otherwise
void straighten(g3::mat4f &m) {
  const vec3f x = unit(vec3f{m.m[0], m.m[1], m.m[2]});
  const vec3f z = unit(cross(x, vec3f{m.m[4], m.m[5], m.m[6]}));
  const vec3f y = cross(z, x);
  const float c[9] = {x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z};
  for (int i = 0; i < 9; i++) m.m[i / 3 * 4 + i % 3] = c[i];
}

}  // namespace

bool Demo::init(int width, int height, int renderContexts) {
  width_ = width, height_ = height, contexts_ = renderContexts;
  arena_ = pool_.take<uint8_t>(ARENA_BYTES);
  if (!arena_ || !models_.init(pool_, width >= 300) || !shaders_.init(pool_)) return false;
  backdrop_.cell = std::max(8, width / 18);
  layout();
  setLight({-0.62f, 0.58f, 0.52f});
  turn_ = g3::mat4f::rotation(0.42f, {1, 0, 0}) * g3::mat4f::rotation(0.6f, {0, 1, 0});
  if (!makePictures()) return false;
  setUpCamera(width_, viewH_, VIEW_HALF * std::max(1.0f, (float)viewH_ / width_));
  shaders_.setBackdrop(backdrop_, 0, viewY_);
  started_ = rendering_ = false;
  controlsChanged_ = true;
  return true;
}

void Demo::layout() {
  // Two rows of five shaders at the bottom, the models at the top, the
  // picture in what is left
  const int pitch = std::min(width_ / 5, height_ / 6);
  buttonR_ = pitch * 41 / 100;
  for (int i = 0; i < SHADER_COUNT; i++) {
    shaderButtons_[i].x = width_ / 2 + (i % 5 - 2) * pitch;
    shaderButtons_[i].y = height_ - pitch * (i < 5 ? 3 : 1) / 2 - (i < 5 ? 0 : pitch / 24);
  }
  for (int i = 0; i < MODEL_COUNT; i++) {
    modelButtons_[i].x = width_ / 2 + (i - 1) * pitch * 5 / 4;
    modelButtons_[i].y = pitch / 2 + pitch / 24;
  }
  viewY_ = pitch + pitch / 24;
  viewH_ = height_ - 2 * pitch - viewY_;
}

void Demo::setUpCamera(int w, int h, float halfHeight) {
  g3::Config cfg = g3::defaultConfig((int16_t)w, (int16_t)h, arena_, ARENA_BYTES);
  cfg.renderContexts = contexts_;
  cfg.spanCapacity = 192;  // (up to 150 are used, by the torus with an outline)
  g3d_.init(cfg);
  g3d_.disableClear();
  const float fov = 2 * std::atan(halfHeight / EYE);
  g3d_.setPerspectiveProjection(fov, (float)w / h, Z_NEAR, Z_FAR);
  focal_ = h * 0.5f * EYE / halfHeight;
  shaders_.setCamera(w, h, EYE, focal_, Z_NEAR, Z_FAR);
}

// ---------------------------------------------------------------------------
// The pictures on the buttons, drawn once by the same renderer and shaders

void Demo::drawPicture(const g2::Texture &o, uint16_t *pixels, ShaderId shader, float halfHeight) {
  const int n = o.width;
  const g2::Surface s = {o.format, o.width, o.height, o.stride, pixels};
  g2::Graphics2D g(s);
  g.clear(BUTTON);
  setUpCamera(n, n, halfHeight);
  // (as much of the squares behind the ice as on the screen)
  Backdrop b;
  b.cell = std::max(3, n / 5);
  shaders_.setBackdrop(b, 0, 0);
  g3d_.beginScene();
  g3d_.loadIdentity();
  g3d_.enableParallelLight(-light_, {0.85f, 0.85f, 0.85f, 1});
  g3d_.enableEnvironmentLight({0.30f, 0.30f, 0.30f, 1});
  g3d_.translate(0, 0, -EYE);
  g3d_.transform(turn_);
  shaders_.setPose(turn_, -light_);
  shaders_.setTime(0);
  shaders_.put(g3d_, models_, shader);
  g3d_.endScene();
  g3d_.beginRender();
  g3d_.render(0, 0, (int16_t)n, (int16_t)n, s, 0, 0);
  g3d_.endRender();
}

bool Demo::makePictures() {
  const int n = buttonR_ * 2;
  const g2::Color key = g2::makeColor(255, 0, 255);
  auto make = [&](Button &b, ShaderId shader, float halfHeight) {
    auto *pixels = pool_.take<uint16_t>((size_t)n * n);
    if (!pixels) return false;
    b.picture = {g2::PixelFormat::RGB565_SWAPPED, (int16_t)n, (int16_t)n, (uint32_t)n * 2, pixels};
    drawPicture(b.picture, pixels, shader, halfHeight);
    // Around the disc nothing is to be drawn
    const uint16_t hole = g2::bswap16(g2::colorToRgb565(key));
    const float r = buttonR_ - 0.5f;
    for (int y = 0; y < n; y++) {
      for (int x = 0; x < n; x++) {
        const float dx = x + 0.5f - buttonR_, dy = y + 0.5f - buttonR_;
        if (dx * dx + dy * dy > r * r) pixels[y * n + x] = hole;
      }
    }
    return true;
  };
  for (int i = 0; i < MODEL_COUNT; i++) {
    models_.select((ModelId)i);
    if (!make(modelButtons_[i], ShaderId::NONE, 1.75f)) return false;
  }
  models_.select(ModelId::SPHERE);
  for (int i = 0; i < SHADER_COUNT; i++) {
    // A sphere that fills the disc
    if (!make(shaderButtons_[i], (ShaderId)i, SPHERE_R * 0.97f)) return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Input

void Demo::setLight(const vec3f &towards) {
  light_ = unit(vec3f{towards.x, towards.y, larger(0.0f, towards.z)});
}

vec2f Demo::arrowOnScreen() const {
  const vec3f p = light_ * ((ARROW_TAIL + ARROW_TIP) / 2);
  const float k = focal_ / (EYE - p.z);
  return {width_ * 0.5f + p.x * k, viewY_ + viewH_ * 0.5f - p.y * k};
}

void Demo::pointerDown(int x, int y) {
  lastX_ = x, lastY_ = y;
  auto over = [&](const Button &b) {
    const int dx = x - b.x, dy = y - b.y, r = buttonR_ + buttonR_ / 8;
    return dx * dx + dy * dy <= r * r;
  };
  for (int i = 0; i < MODEL_COUNT; i++) {
    if (over(modelButtons_[i])) return select((ModelId)i);
  }
  for (int i = 0; i < SHADER_COUNT; i++) {
    if (over(shaderButtons_[i])) return select((ShaderId)i);
  }
  // The arrow is small and may lie over the model: it comes first, with room
  // for a finger
  const vec2f arrow = arrowOnScreen();
  const float unit = focal_ / EYE;
  const float ax = arrow.x - x, ay = arrow.y - y, ar = larger(0.45f * unit, 20.0f);
  if (ax * ax + ay * ay <= ar * ar) {
    grab_ = Grab::LIGHT;
    grabOffset_ = {ax, ay};
    return;
  }
  const float mx = x - width_ * 0.5f, my = y - (viewY_ + viewH_ * 0.5f), mr = TOUCH_R * unit;
  if (mx * mx + my * my <= mr * mr) {
    grab_ = Grab::MODEL;
    spin_ = 0;
  }
}

void Demo::pointerMove(int x, int y) {
  const float unit = focal_ / EYE;
  if (grab_ == Grab::MODEL) {
    // As if the finger rolled a ball of the size of the model
    const float k = 1 / (SPHERE_R * unit);
    const float dx = (x - lastX_) * k, dy = (y - lastY_) * k;
    const float angle = std::sqrt(dx * dx + dy * dy);
    if (angle > 0) {
      turn_ = g3::mat4f::rotation(angle, {dy, dx, 0}) * turn_;
      straighten(turn_);
    }
  } else if (grab_ == Grab::LIGHT) {
    // Where the arrow is dragged to, on the near half of the ball it moves
    // on: beyond its outline the light comes straight from the side
    const float sx = x + grabOffset_.x - width_ * 0.5f, sy = viewY_ + viewH_ * 0.5f - (y + grabOffset_.y);
    constexpr float R = (ARROW_TAIL + ARROW_TIP) / 2;
    float z = 0;
    // (the perspective depends on how near the arrow is: a few rounds do)
    float lx = 0, ly = 0;
    for (int i = 0; i < 4; i++) {
      const float k = (EYE - z * R) / (focal_ * R);
      lx = sx * k, ly = sy * k;
      z = std::sqrt(larger(0.0f, 1 - lx * lx - ly * ly));
    }
    if (lx * lx + ly * ly > 1e-6f || z > 0) setLight({lx, ly, z});
  }
  lastX_ = x, lastY_ = y;
}

void Demo::pointerUp() {
  if (grab_ == Grab::MODEL) releasedAt_ = time_;
  grab_ = Grab::NONE;
}

// ---------------------------------------------------------------------------
// Frame

// The frame rate, from the calls of update() in half a second
void Demo::countFrame(float t) {
  if (!started_) countedFrom_ = t, frames_ = 0;
  else frames_++;
  const float span = t - countedFrom_;
  if (span < 0.5f) return;
  std::snprintf(rate_, sizeof(rate_), "%.1f FPS", (double)(frames_ / span));
  countedFrom_ = t, frames_ = 0;
}

void Demo::update(float t) {
  countFrame(t);
  const float dt = started_ ? clampf(t - time_, 0.0f, 0.1f) : 0.0f;
  time_ = t, started_ = true;
  if (grab_ != Grab::MODEL && t - releasedAt_ >= REST_SECONDS) {
    spin_ = std::fmin(1.0f, spin_ + dt);  // gently
    if (dt > 0) {
      turn_ = g3::mat4f::rotation(TURN_PER_SECOND * spin_ * dt, TURN_AXIS) * turn_;
      straighten(turn_);
    }
  }
  buildScene();
}

void Demo::buildScene() {
  if (rendering_) g3d_.endRender();
  if (models_.selected() != model_) models_.select(model_);
  shaders_.setPose(turn_, -light_);
  // (the shaders add it to coordinates: more than an hour of it would cost
  // them precision)
  shaders_.setTime(std::fmod(time_, 3600.0f));
  g3d_.beginScene();
  g3d_.loadIdentity();
  g3d_.enableParallelLight(-light_, {0.85f, 0.85f, 0.85f, 1});
  g3d_.enableEnvironmentLight({0.30f, 0.30f, 0.30f, 1});
  g3d_.translate(0, 0, -EYE);

  g3d_.pushState();
  g3d_.transform(turn_);
  shaders_.put(g3d_, models_, shader_);
  g3d_.popState();

  // The arrow, along +Y of its own: its tip towards the model
  g3d_.pushState();
  const vec3f down = light_;
  const vec3f side = unit(std::fabs(down.x) < 0.9f ? cross(down, {1, 0, 0}) : cross(down, {0, 0, 1}));
  const vec3f front = cross(side, down);
  g3::mat4f m = g3::mat4f::identity();
  const vec3f axes[3] = {side, down, front};
  for (int i = 0; i < 3; i++) m.m[i * 4] = axes[i].x, m.m[i * 4 + 1] = axes[i].y, m.m[i * 4 + 2] = axes[i].z;
  g3d_.transform(m);
  g3d_.setMaterial(ARROW);
  g3d_.putCylinder({0, (ARROW_TAIL + ARROW_NECK) / 2, 0}, SHAFT_R, ARROW_TAIL - ARROW_NECK, 12);
  g3d_.putCone({0, (ARROW_NECK + ARROW_TIP) / 2, 0}, 0.0f, HEAD_R, ARROW_NECK - ARROW_TIP, 16);
  g3d_.popState();
  g3d_.endScene();
  g3d_.beginRender();
  rendering_ = true;
}

void Demo::drawButton(g2::Graphics2D &g, const Button &b, bool selected) const {
  g.setColorKey(g2::makeColor(255, 0, 255));
  g.drawImage(b.picture, b.x - buttonR_, b.y - buttonR_);
  g.clearColorKey();
  const float thin = larger(1.5f, buttonR_ * 0.06f), thick = larger(3.0f, buttonR_ * 0.15f);
  const float t = selected ? thick : thin;
  g.fillCircleRing(vec2f{(float)b.x, (float)b.y}, buttonR_ + (selected ? thick * 0.4f : 0.5f), t,
                   selected ? g2::makeColor(255, 255, 255) : RIM);
}

void Demo::draw(g2::Graphics2D &g, int bandY, int renderContext) {
  const g2::Surface &target = g.target();
  g.resetClipRect();
  g.setAntialias(true);
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setTransform(g2::affine2f::translation(0, (float)-bandY));
  const int endY = std::min(height_, bandY + target.height);

  const int cell = backdrop_.cell;
  const g2::Color gray[2] = {g2::makeColor(Backdrop::DARK, Backdrop::DARK, Backdrop::DARK),
                             g2::makeColor(Backdrop::LIGHT, Backdrop::LIGHT, Backdrop::LIGHT)};
  for (int y = bandY / cell * cell; y < endY; y += cell) {
    for (int x = 0; x < width_; x += cell) g.fillRect(x, y, cell, cell, gray[backdrop_.isLight(x, y)]);
  }

  const int y0 = std::max(bandY, viewY_), y1 = std::min(endY, viewY_ + viewH_);
  if (y0 < y1) {
    g3d_.render(renderContext, 0, (int16_t)(y0 - viewY_), (int16_t)width_, (int16_t)(y1 - y0), target, 0,
                (int16_t)(y0 - bandY));
  }

  auto visible = [&](const Button &b) {
    return b.y + buttonR_ * 2 > bandY && b.y - buttonR_ * 2 < endY;
  };
  for (int i = 0; i < MODEL_COUNT; i++) {
    if (visible(modelButtons_[i])) drawButton(g, modelButtons_[i], i == (int)model_);
  }
  for (int i = 0; i < SHADER_COUNT; i++) {
    if (visible(shaderButtons_[i])) drawButton(g, shaderButtons_[i], i == (int)shader_);
  }

  // The frame rate below the buttons of the models, the name of the shader in
  // the lower left corner of the picture
  g.setFont(&g2::ShapoSansP_s12c09a01w02);
  auto label = [&g](int x, int y, const char *text) {
    g.setTextColor(g2::makeColor(0, 0, 0));
    g.drawString(x + 1, y + 1, text);
    g.setTextColor(g2::makeColor(255, 255, 255));
    g.drawString(x, y, text);
  };
  label((width_ - g.textMetrics(rate_).width) / 2, viewY_ + 2, rate_);
  label(6, viewY_ + viewH_ - 18, shaderName(shader_));
}

}  // namespace shader3d
