#include "grassland3d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "shapoco/gfx2d/fonts.hpp"

namespace grassland3d {

namespace {
constexpr size_t OFF_ARENA_BYTES = 192 * 1024;  // the cube map's faces see most of the terrain
constexpr int SPAN_CAPACITY = 1024;
// The sun: afternoon, south-west, 34 degrees up
const vec3f SUN_DIR = g3::normalize({-0.62f, 0.56f, -0.55f});
}  // namespace

bool Demo::init(int width, int height, void *pool, size_t poolBytes, void *arena,
                size_t arenaBytes, int renderContexts, void *arena2, size_t arena2Bytes) {
  width_ = width;
  height_ = height;
  pool_.init(pool, poolBytes);
  g3::Config cfg = g3::defaultConfig((int16_t)width, (int16_t)height, arena, arenaBytes);
  cfg.renderContexts = renderContexts;
  cfg.spanCapacity = SPAN_CAPACITY;
  r_[0].init(cfg);
  if (!r_[0].isInitialized()) return false;
  renderers_ = 1;
  cur_ = 0;
  if (arena2 && arena2Bytes > 0) {
    cfg.arena = arena2;
    cfg.arenaSize = arena2Bytes;
    r_[1].init(cfg);
    if (!r_[1].isInitialized()) return false;
    renderers_ = 2;
  }

  world_.init();
  offArenaBytes_ = OFF_ARENA_BYTES;
  offArena_ = pool_.alloc(offArenaBytes_);
  if (!offArena_) return false;
  for (int s = 0; s < 2; s++) {
    out_[s] = FrameOut();
    out_[s].skyRows = pool_.array<uint16_t>((size_t)height);
    if (!out_[s].skyRows) return false;
    for (int y = 0; y < height; y++) out_[s].skyRows[y] = 0;
  }
  frame_ = Frame();
  if (!terrain_.init(pool_, frame_.shadowColor) || !water_.init(pool_, width, height) ||
      !sky_.init(pool_) || !grass_.init(pool_) ||
      !flora_.init(pool_, offArena_, offArenaBytes_) || !cubes_.init(pool_) ||
      !butterflies_.init(pool_)) {
    return false;
  }
  frame_.width = width;
  frame_.height = height;
  frame_.sunDir = SUN_DIR;
  frame_.waterLevel = World::waterLevel();
  frame_.ground = &terrain_;
  frame_.windDir = {0.8f, 0.6f};
  director_.init(world_, width, height, 20261211u);

  // The environment of the cubes: the world seen from their center
  Frame env = frame_;
  env.windPhase = 0;
  // Hazier than the view, so that the edge of the terrain mesh (about 300 m
  // from the block) melts into the haze under the horizon
  env.hazeDistance = 200.0f;
  cubes_.renderCubeMap(offArena_, offArenaBytes_, env,
                       [this](g3::Graphics3D &r, const Frame &f) { buildWorld(r, f, false, false, 0); });
  return true;
}

void Demo::pointerDown(int x, int y) {
  if (down_) return;
  down_ = true;
  downPending_ = true;
  px_ = downX_ = x;
  py_ = downY_ = y;
  dragDx_ = dragDy_ = 0;
}

void Demo::pointerMove(int x, int y) {
  if (!down_) return;
  dragDx_ += (float)(x - px_);
  dragDy_ += (float)(y - py_);
  px_ = x;
  py_ = y;
}

void Demo::pointerUp() {
  if (!down_) return;
  down_ = false;
  upPending_ = true;
}

bool Demo::onPlayMark(int x, int y) const {
  const float r = height_ / 16.0f;
  const float dx = x + 0.5f - (width_ - r * 1.5f), dy = y + 0.5f - (height_ - r * 1.5f);
  return dx * dx + dy * dy <= (1.5f * r) * (1.5f * r);
}

// Manual control of the camera: the first touch stops the director's move
// where it is, and from then on a drag turns the camera so that the view
// follows the finger, the pointer held still for a second walks forward
// (faster the longer, steering with the drag), and a short tap turns the
// camera towards the point tapped. Every touch pushes the next shot back
// to HOLD_SECONDS from now; a tap on the play mark cuts at once.
void Demo::updateControl(float t, float dt) {
  Camera &cam = frame_.cam;
  const float tapThreshold = height_ * 0.02f;
  auto groundUnder = [&](float x, float z) {
    return std::fmax(frame_.groundAt(x, z), frame_.waterLevel + 0.3f);
  };
  if (director_.shotStarted()) cutPending_ = false;
  if (downPending_) {
    downPending_ = false;
    if (cutPending_) {
      // The cut is on its way: this touch is not taken
      dragDx_ = dragDy_ = 0;
      upPending_ = false;
    } else {
      if (!director_.manual()) {
        // Take the camera where it is
        const float ground = groundUnder(cam.eye.x, cam.eye.z);
        eyeHeight_ = cam.eye.y - ground;
        groundSmooth_ = ground;
        speed_ = 0;
        director_.holdUntil(t + HOLD_SECONDS);
      }
      aiming_ = false;
      downT_ = t;
      moved_ = false;
      onMark_ = onPlayMark(downX_, downY_);
      gesture_ = Gesture::NONE;
    }
  }
  if (!director_.manual() || cutPending_) {
    dragDx_ = dragDy_ = 0;
    upPending_ = false;
    return;
  }
  const bool pressed = down_ || upPending_;
  if (pressed) director_.holdUntil(t + HOLD_SECONDS);

  if (pressed) {
    const float dx = (float)(px_ - downX_), dy = (float)(py_ - downY_);
    if (dx * dx + dy * dy > tapThreshold * tapThreshold) moved_ = true;
    if (moved_ && gesture_ == Gesture::NONE) gesture_ = Gesture::DRAG;
    if (moved_) {
      // The view follows the finger: a pixel of drag turns the camera by a
      // pixel of the picture. Yaw grows towards the left (-X at yaw 0).
      const float perPixel = cam.fovY / (float)height_;
      cam.yaw += dragDx_ * perPixel;
      cam.pitch += dragDy_ * perPixel;
      onMark_ = false;
      aiming_ = false;
    }
    if (down_ && !moved_ && !onMark_ && gesture_ == Gesture::NONE && t - downT_ >= HOLD_DELAY) {
      gesture_ = Gesture::WALK;
    }
  }
  dragDx_ = dragDy_ = 0;
  if (upPending_) {
    upPending_ = false;
    if (!moved_ && t - downT_ < TAP_SECONDS) {
      if (onMark_) {
        director_.cut();
        cutPending_ = true;
      } else {
        // Look at the point tapped
        const float fy = (height_ * 0.5f) / std::tan(cam.fovY * 0.5f);
        const vec3f d = cam.forward + cam.right * ((downX_ + 0.5f - width_ * 0.5f) / fy) +
                        cam.up * ((height_ * 0.5f - (downY_ + 0.5f)) / fy);
        aimYaw_ = std::atan2(-d.x, -d.z);
        aimPitch_ = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
        aiming_ = true;
      }
    }
    gesture_ = Gesture::NONE;
  }

  // Turning towards a tapped point
  if (aiming_) {
    float dy = aimYaw_ - cam.yaw;
    while (dy > PI) dy -= 2 * PI;
    while (dy < -PI) dy += 2 * PI;
    const float dp = aimPitch_ - cam.pitch;
    const float k = std::fmin(1.0f, dt * 8.0f);
    cam.yaw += dy * k;
    cam.pitch += dp * k;
    if (std::fabs(dy) < 0.002f && std::fabs(dp) < 0.002f) aiming_ = false;
  }
  cam.pitch = clampf(cam.pitch, -70.0f * PI / 180.0f, 70.0f * PI / 180.0f);

  // Walking: along the view, level, the eye at its height over the ground
  // (the ground smoothed, so that the mesh's cells do not jolt the camera);
  // the fields end at WORLD_HALF
  if (gesture_ == Gesture::WALK && down_) speed_ = std::fmin(WALK_MAX, speed_ + WALK_ACCEL * dt);
  else speed_ = std::fmax(0.0f, speed_ - WALK_DECEL * dt);
  if (speed_ > 0) {
    const float step = speed_ * dt;
    cam.eye.x += -std::sin(cam.yaw) * step;
    cam.eye.z += -std::cos(cam.yaw) * step;
    const float limit = WORLD_HALF - 2.0f;
    if (std::fabs(cam.eye.x) > limit || std::fabs(cam.eye.z) > limit) {
      cam.eye.x = clampf(cam.eye.x, -limit, limit);
      cam.eye.z = clampf(cam.eye.z, -limit, limit);
      speed_ *= 0.5f;
    }
  }
  const float ground = groundUnder(cam.eye.x, cam.eye.z);
  groundSmooth_ += (ground - groundSmooth_) * std::fmin(1.0f, dt * 5.0f);
  cam.eye.y = groundSmooth_ + eyeHeight_;
  cam.update();

  // The butterflies gather loosely a few metres ahead
  const vec3f ahead = {cam.eye.x - std::sin(cam.yaw) * 5.0f, 0, cam.eye.z - std::cos(cam.yaw) * 5.0f};
  butterflies_.setAnchor({ahead.x, groundUnder(ahead.x, ahead.z), ahead.z});
}

void Demo::buildWorld(g3::Graphics3D &r, const Frame &f, bool withCubes, bool near3d, int slot) {
  // The frame paints the sky under the render (fillSky); the cube map, drawn
  // once, takes the dome
  sky_.build(r, f, !withCubes);
  mark(ST_SKY);
  r.beginLayer();
  terrain_.build(r, f, near3d);
  if (!withCubes) putFarGround(r, f);
  mark(ST_TERRAIN);
  // The lakes: in the key color the frame paints over (its row tables for
  // the painting are made here too), plain in the cube map
  if (withCubes) water_.update(f, slot);
  water_.build(r, f, withCubes);
  mark(ST_WATER);
  flora_.build(r, f, world_, near3d);
  mark(ST_FLORA);
  if (near3d) grass_.build(r, f);
  mark(ST_GRASS);
  if (withCubes) {
    cubes_.build(r, f, slot);
    mark(ST_CUBES);
    butterflies_.build(r, f, slot);
    mark(ST_BUTTERFLIES);
  }
}

// The ground beyond the terrain mesh, for the cube map: seen from 200 m up,
// the mesh (which reaches 256 m from its center) ends well under the
// horizon, and without this the reflections showed the haze there, the same
// color as the low sky, with the mesh as a band of ground inside it. A disc
// far below the terrain, its vertices hazed by their distance, from the
// green of the grass at the center to the haze color at its far rim. The
// innermost ring starts inside the mesh: triangles crossing the near plane
// are dropped, and on the side faces those are the ones at the center, under
// the camera, so the rings must meet the mesh on their own.
void Demo::putFarGround(g3::Graphics3D &r, const Frame &f) {
  constexpr int SEG = 24;
  constexpr int RINGS = 3;
  constexpr float RADII[RINGS] = {230.0f, 700.0f, 6000.0f};
  static const g3::Material MAT = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                   g3::MaterialFlags::VERTEX_COLOR};
  const colorf grass = {0.30f, 0.62f, 0.16f, 1};
  const vec3f c = {f.cam.eye.x, -30.0f, f.cam.eye.z};
  g3::Vertex v[1 + RINGS * SEG];
  uint16_t idx[SEG * 3 + (RINGS - 1) * SEG * 6];
  v[0] = {c, {0, 1, 0}, {0, 0}, toColor(f.shade(grass, {0, 1, 0}, 0))};
  for (int ring = 0; ring < RINGS; ring++) {
    const g2::Color col = toColor(f.shade(grass, {0, 1, 0}, RADII[ring]));
    for (int s = 0; s < SEG; s++) {
      const float a = s * (2 * PI / SEG);
      v[1 + ring * SEG + s] = {c + vec3f{std::sin(a) * RADII[ring], 0, std::cos(a) * RADII[ring]},
                               {0, 1, 0}, {0, 0}, col};
    }
  }
  int n = 0;
  for (int s = 0; s < SEG; s++) {
    // Front faces are counter-clockwise seen from above (+Y), where the
    // segments run clockwise (from +Z towards +X): center, this segment,
    // then the next
    const uint16_t a = (uint16_t)(1 + s), b = (uint16_t)(1 + (s + 1) % SEG);
    idx[n++] = 0; idx[n++] = a; idx[n++] = b;
    for (int ring = 0; ring < RINGS - 1; ring++) {
      const uint16_t ia = (uint16_t)(a + ring * SEG), ib = (uint16_t)(b + ring * SEG);
      const uint16_t oa = (uint16_t)(ia + SEG), ob = (uint16_t)(ib + SEG);
      idx[n++] = ia; idx[n++] = oa; idx[n++] = ib;
      idx[n++] = ib; idx[n++] = oa; idx[n++] = ob;
    }
  }
  r.disableParallelLight();
  r.disableEnvironmentLight();
  const g3::VertexBuffer vb = {(uint16_t)(1 + RINGS * SEG), v};
  const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, idx, &MAT};
  r.putPrimitive(prim);
}

const char *Demo::stageName(int stage) {
  static const char *const NAMES[STAGE_COUNT] = {"anim",  "envmap", "sky",   "terrain",     "water",
                                                 "flora", "grass",  "cubes", "butterflies", "sort"};
  return stage >= 0 && stage < STAGE_COUNT ? NAMES[stage] : "?";
}

void Demo::update(float t) {
  Frame &f = frame_;
  if (!started_) {
    started_ = true;
    lastT_ = t;
    fpsT0_ = t;
  }
  float dt = t - lastT_;
  lastT_ = t;
  dt = clampf(dt, 0.0f, 0.1f);
  f.t = t;
  f.dt = dt;
  for (int i = 0; i < STAGE_COUNT; i++) stageUs_[i] = 0;
  if (clock_) stageT_ = clock_();

  // Frame rate (over half a second) and adaptive detail
  fpsFrames_++;
  if (t - fpsT0_ >= 0.5f) {
    fps_ = fpsFrames_ / (t - fpsT0_);
    fpsFrames_ = 0;
    fpsT0_ = t;
    std::snprintf(fpsLabel_, sizeof(fpsLabel_), "%.1f fps", (double)fps_);
    if (budget_ > 0 && fps_ > 0) {
      const float frameTime = 1.0f / fps_;
      if (frameTime > budget_ * 1.1f) grass_.setDensity(grass_.density() * 0.85f);
      else if (frameTime < budget_ * 0.8f) grass_.setDensity(grass_.density() * 1.08f);
    }
  }

  // The world moves on
  f.windStrength = 0.8f + 0.5f * valueNoise(t * 0.07f, 0.5f, 220);
  f.windPhase += dt * (1.2f + 0.8f * f.windStrength);
  director_.update(t, dt, f.cam, f.sunDir);
  if (director_.shotStarted()) {
    butterflies_.respawn(director_.interestPoint(), (uint32_t)director_.shotIndex() * 7919u + 3u);
  }
  updateControl(t, dt);
  // This frame's outputs go to the slot not being drawn (the renderer's
  // index: both slots are used only with two renderers)
  const int slot = backRenderer();
  FrameOut &o = out_[slot];
  g3::Graphics3D &r = r_[slot];
  o.gaugeShown = director_.manual() && !cutPending_;
  o.gaugeLeft = clampf((director_.shotEnd() - t) / HOLD_SECONDS, 0, 1);
  std::memcpy(o.fpsLabel, fpsLabel_, sizeof(o.fpsLabel));
  sky_.update(f);
  cubes_.update(f);
  butterflies_.update(f);
  f.sunCover = sky_.cover(f.sunDir);
  mark(ST_ANIM);
  cubes_.updateSphereMap(f, slot);
  mark(ST_ENVMAP);
  o.fade = director_.fade();
  computeFlares(o);

  // The sky of each screen row: the camera never rolls, so it depends on the
  // row's elevation alone. Below the horizon it is the haze the far ground
  // fades into.
  {
    const float fy = (height_ * 0.5f) / std::tan(f.cam.fovY * 0.5f);
    for (int y = 0; y < height_; y++) {
      const float el = f.cam.pitch + std::atan((height_ * 0.5f - (y + 0.5f)) / fy);
      const colorf c = el > 0 ? Sky::rowColor(el) : f.hazeColor;
      o.skyRows[y] = g2::packRgb565Swapped(c.r, c.g, c.b);
    }
  }

  // The scene, rendered over the sky rows; the renderer's last render (the
  // frame before the presented one, or the presented one itself with a
  // single renderer) is over by now
  r.endRender();
  r.disableClear();
  r.beginScene();
  f.cam.apply(r);
  buildWorld(r, f, true, true, slot);
  r.endScene();
  r.beginRender();
  mark(ST_SORT);
}

void Demo::present() {
  if (renderers_ == 2) cur_ ^= 1;
}

void Demo::addFlare(FrameOut &o, float sx, float sy, float intensity, float scale) {
  if (intensity <= 0.01f) return;
  const float cx = width_ * 0.5f, cy = height_ * 0.5f;
  const float ax = cx - sx, ay = cy - sy;  // towards the center
  const float k = intensity;
  auto dot = [&](float t, float r, g2::Color c, float a) {
    if (o.flareCount >= FLARE_DOTS_MAX) return;
    o.flares[o.flareCount++] = {sx + ax * t, sy + ay * t, r * scale, c,
                                (int)clampf(a * k * 255.0f, 0, 255)};
  };
  dot(0, 7, g2::makeColor(255, 255, 250), 1.0f);
  dot(0, 18, g2::makeColor(255, 245, 210), 0.35f);
  dot(0, 40, g2::makeColor(255, 230, 180), 0.13f);
  dot(0, 85, g2::makeColor(255, 220, 170), 0.05f);
  dot(0.35f, 9, g2::makeColor(255, 170, 120), 0.12f);
  dot(0.62f, 16, g2::makeColor(140, 220, 255), 0.10f);
  dot(1.25f, 26, g2::makeColor(255, 200, 140), 0.08f);
  dot(1.55f, 11, g2::makeColor(170, 255, 190), 0.12f);
  dot(1.9f, 44, g2::makeColor(180, 200, 255), 0.06f);
}

void Demo::computeFlares(FrameOut &o) {
  o.flareCount = 0;
  const Frame &f = frame_;
  // The sun itself
  float sx, sy;
  if (f.cam.project(f.cam.eye + f.sunDir * 100.0f, width_, height_, sx, sy)) {
    const float margin = 60.0f;
    if (sx > -margin && sy > -margin && sx < width_ + margin && sy < height_ + margin) {
      // Fade at the edges, dim under clouds, nothing behind a hill
      const float ex = clampf(std::fmin(sx + margin, width_ + margin - sx) / (2 * margin), 0, 1);
      const float ey = clampf(std::fmin(sy + margin, height_ + margin - sy) / (2 * margin), 0, 1);
      float vis = ex * ey * (1.0f - 0.85f * f.sunCover);
      if (!World::lineClear(f.cam.eye, f.cam.eye + f.sunDir * 300.0f, 6.0f)) vis = 0;
      if (cubes_.occludes(f.cam.eye, f.sunDir)) vis = 0;
      addFlare(o, sx, sy, vis, 1.0f);
    }
  }
  // Its image in the water
  float ws, wsx, wsy;
  if (water_.sunImage(f, wsx, wsy, ws) && !cubes_.occludes(f.cam.eye, {f.sunDir.x, -f.sunDir.y, f.sunDir.z})) {
    const float margin = 30.0f;
    if (wsx > -margin && wsy > -margin && wsx < width_ + margin && wsy < height_ + margin) {
      addFlare(o, wsx, wsy, ws * (1.0f - 0.85f * f.sunCover) * 0.8f, 0.7f);
    }
  }
  // Its reflections in the cubes
  Cubes::Flare refl[Cubes::FLARES_MAX];
  const int n = cubes_.sunFlares(f, refl, Cubes::FLARES_MAX);
  reflFlares_ = n;
  for (int i = 0; i < n; i++) {
    addFlare(o, refl[i].sx, refl[i].sy, refl[i].intensity * (1.0f - 0.85f * f.sunCover) * 0.8f, 0.5f);
  }
}

void Demo::drawBand(int ctx, g2::Graphics2D &g, int bandY) {
  const g2::Surface &dst = g.target();
  const int slot = frontRenderer();
  fillSky(g, bandY);
  r_[slot].render(ctx, 0, (int16_t)bandY, (int16_t)width_, dst.height, dst, 0, 0);
  water_.fill(dst, bandY, slot);
  butterflies_.drawSparks(dst, bandY, slot);
  drawOverlay(g, bandY);
}

void Demo::fillSky(g2::Graphics2D &g, int bandY) const {
  const g2::Surface &dst = g.target();
  const uint16_t *skyRows = out_[frontRenderer()].skyRows;
  const int rows = std::min((int)dst.height, height_ - bandY);
  const int w = std::min((int)dst.width, width_);
  for (int y = 0; y < rows; y++) {
    g2::fill16((uint16_t *)dst.linePtr(y), w, skyRows[bandY + y]);
  }
}

void Demo::drawOverlay(g2::Graphics2D &g, int bandY) const {
  const FrameOut &o = out_[frontRenderer()];
  const int rows = g.target().height;
  g.resetTransform();
  g.setClipRect(0, 0, width_, rows);
  g.translate(0, (float)-bandY);

  // Lens flare: additive discs
  if (o.flareCount > 0) {
    g.setAntialias(true);
    for (int i = 0; i < o.flareCount; i++) {
      const FlareDot &d = o.flares[i];
      if (d.alpha <= 0) continue;
      if (d.y + d.r < bandY || d.y - d.r > bandY + rows) continue;
      g.setBlend(g2::BlendMode::ADD, d.alpha);
      g.fillCircle(g2::vec2f{d.x, d.y}, d.r, d.color);
    }
    g.setAntialias(false);
    g.setBlend(g2::BlendMode::ALPHA, 255);
  }

  // Frame rate, faint, top right
  if (bandY < 20 && o.fpsLabel[0]) {
    g.setFont(&g2::ShapoSansP_s08c07);
    const g2::TextMetrics m = g.textMetrics(o.fpsLabel);
    g.setTextColor(g2::makeColor(255, 255, 255, 110));
    g.drawString(width_ - 6 - m.width, 6, o.fpsLabel);
  }

  // The hold gauge, bottom right: a ring around a play mark, the ring
  // emptying clockwise from the top as the time to the next shot runs out
  if (o.gaugeShown) {
    const float r = height_ / 16.0f;
    const float cx = width_ - r * 1.5f, cy = height_ - r * 1.5f;
    if (cy + r >= bandY && cy - r <= bandY + rows) {
      const g2::Color white = g2::makeColor(255, 255, 255, 170);
      g.setAntialias(true);
      const float top = -PI / 2;
      g.fillRingSector(g2::RectF{cx - r, cy - r, 2 * r, 2 * r}, r * 0.2f,
                       top + (1.0f - o.gaugeLeft) * 2 * PI, top + 2 * PI, white);
      const g2::vec2f mark[3] = {{cx - r * 0.32f, cy - r * 0.42f}, {cx + r * 0.46f, cy},
                                 {cx - r * 0.32f, cy + r * 0.42f}};
      g.fillPolygon(mark, 3, white);
      g.setAntialias(false);
    }
  }

  // Fade through white
  if (o.fade > 0.002f) {
    g.setBlend(g2::BlendMode::ALPHA, (int)(o.fade * 255.0f + 0.5f));
    g.fillRect(0, bandY, width_, rows, g2::makeColor(255, 255, 255));
    g.setBlend(g2::BlendMode::ALPHA, 255);
  }
  g.resetTransform();
  g.setClipRect(0, 0, width_, rows);
}

}  // namespace grassland3d
