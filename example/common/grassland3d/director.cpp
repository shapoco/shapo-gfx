#include "director.hpp"

namespace grassland3d {

namespace {
constexpr float DEG = PI / 180.0f;
constexpr float CLEARANCE = 0.8f;       // the camera keeps this far out of trees and rocks
constexpr float NEAR_CLEARANCE = 3.0f;  // and prefers viewpoints this far from them
float wrapAngle(float a) {
  while (a > PI) a -= 2 * PI;
  while (a < -PI) a += 2 * PI;
  return a;
}
// Yaw and pitch that put a point at the screen center
void aimAt(const vec3f &eye, const vec3f &p, float &yaw, float &pitch) {
  const vec3f d = p - eye;
  const float h = std::sqrt(d.x * d.x + d.z * d.z);
  yaw = std::atan2(-d.x, -d.z);
  pitch = std::atan2(d.y, h);
}
}  // namespace

void Director::init(const World &w, int width, int height, uint32_t seed) {
  world_ = &w;
  width_ = width;
  height_ = height;
  rng_ = Rng(seed | 1);
  first_ = true;
}

void Director::cut() { cutRequested_ = true; }

void Director::holdUntil(float until) {
  manual_ = true;
  shotEnd_ = until;
  fadeOutLen_ = FADE_OUT;
}

void Director::update(float t, float dt, Camera &cam, const vec3f &sunDir) {
  (void)dt;
  started_ = false;
  if (first_ || t >= shotEnd_) {
    nextShot(t, sunDir);
    first_ = false;
    started_ = true;
  }
  if (cutRequested_) {
    cutRequested_ = false;
    if (shotEnd_ - t > TAP_FADE) {
      // Fade out now; the move keeps its own time base, so the camera
      // goes on as it was until the picture is white
      fadeOutLen_ = TAP_FADE;
      shotEnd_ = t + TAP_FADE;
    }
  }
  if (!manual_) {
    const float s = clampf((t - shotStart_) / SHOT_SECONDS, 0, 1);
    progress_ = s;
    const float e = s * s * (3 - 2 * s);  // ease
    const Shot &sh = shot_;
    cam.eye = g3::lerp(sh.eye0, sh.eye1, e);
    cam.yaw = sh.yaw0 + wrapAngle(sh.yaw1 - sh.yaw0) * e;
    cam.pitch = lerpf(sh.pitch0, sh.pitch1, e);
    cam.fovY = lerpf(sh.fov0, sh.fov1, e);
    // Hand-held drift
    cam.yaw += (valueNoise(t * 0.5f, 3.0f, 210) - 0.5f) * 0.6f * DEG;
    cam.pitch += (valueNoise(t * 0.45f, 9.0f, 211) - 0.5f) * 0.45f * DEG;
  }
  cam.aspect = (float)width_ / (float)height_;
  cam.update();
  // Fade: in at the start, out at the end
  const float since = t - shotStart_, left = shotEnd_ - t;
  float f = 0;
  if (since < FADE_IN) f = 1.0f - since / FADE_IN;
  if (left < fadeOutLen_) f = std::fmax(f, 1.0f - left / fadeOutLen_);
  fade_ = clampf(f, 0, 1);
}

// Try a few viewpoints around a subject and keep the best framed one
bool Director::frame(const vec3f &subjectPos, float subjectHeight, float distMin, float distMax,
                     float eyeHeight, const vec3f &sunDir, bool wantSun, Shot &out, int &scoreOut,
                     float fovY) {
  int best = -1000;
  bool found = false;
  const float fovX = 2.0f * std::atan(std::tan(fovY * 0.5f) * (float)width_ / (float)height_);
  for (int k = 0; k < 14; k++) {
    const float az = rng_.range(0, 2 * PI);
    const float dist = rng_.range(distMin, distMax);
    vec3f eye = {subjectPos.x + std::sin(az) * dist, 0, subjectPos.z + std::cos(az) * dist};
    if (std::fabs(eye.x) > WORLD_HALF || std::fabs(eye.z) > WORLD_HALF) continue;
    eye.y = groundAt(eye.x, eye.z) + eyeHeight;
    // Aim at the subject's middle, then push it to a thirds point
    const vec3f mid = {subjectPos.x, subjectPos.y + subjectHeight * 0.5f, subjectPos.z};
    float yaw, pitch;
    aimAt(eye, mid, yaw, pitch);
    const float sideX = rng_.uniform() < 0.5f ? -1.0f : 1.0f;
    const float sideY = rng_.uniform() < 0.6f ? -1.0f : 1.0f;  // mostly lower third
    yaw += sideX * fovX / 6.0f;
    pitch += sideY * fovY / 6.0f;
    int score = 0;
    // Never from inside a tree, a shrub or a rock, and better not right
    // beside one (its triangles would fill the frame)
    if (world_->insideObject(eye, CLEARANCE)) score -= 100;
    else if (world_->insideObject(eye, NEAR_CLEARANCE)) score -= 8;
    if (world_->lineClear(eye, mid, 3.0f)) score += 4; else score -= 6;
    // A lake is best seen from its shore, the water in front of the camera
    if (onShore_) score += World::heightAt(eye.x, eye.z) > World::waterLevel() + 0.2f ? 5 : -2;
    // A ground subject wants a level camera; the horizon stays in frame
    if (pitch > -14 * DEG && pitch < 16 * DEG) score += 2;
    if (pitch < -25 * DEG) score -= 3;
    // Yaw unlike the previous shot
    if (std::fabs(wrapAngle(yaw - lastYaw_)) > 1.0f) score += 1;
    // The cubes in the background, the sun in frame when wanted
    const vec3f fwd = {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    const vec3f toCubes = g3::normalize(CUBES_CENTER - eye);
    if (g3::dot(fwd, toCubes) > std::cos(fovY * 0.45f)) score += 2;
    const float sunIn = g3::dot(fwd, sunDir);
    if (wantSun) score += sunIn > std::cos(fovY * 0.5f) ? 3 : -1;
    else if (sunIn > std::cos(fovY * 0.6f)) score -= 1;
    if (score > best) {
      best = score;
      found = true;
      out.eye0 = out.eye1 = eye;
      out.yaw0 = out.yaw1 = yaw;
      out.pitch0 = out.pitch1 = pitch;
      out.fov0 = out.fov1 = fovY;
      out.target = mid;
    }
  }
  scoreOut = best;
  return found;
}

void Director::nextShot(float t, const vec3f &sunDir) {
  shotIndex_++;
  Shot sh = {};
  const float roll = rng_.uniform();
  sh.subject = roll < 0.28f   ? Subject::CUBES
               : roll < 0.46f ? Subject::TREE
               : roll < 0.59f ? Subject::ROCK
               : roll < 0.69f ? Subject::FLOWERS
               : roll < 0.78f ? Subject::BUTTERFLIES
               : roll < 0.88f ? Subject::LANDSCAPE
                              : Subject::LAKE;
  if (shotIndex_ == 0) sh.subject = Subject::LANDSCAPE;  // open on the fields
  if (hasForced_) sh.subject = forced_;
  float eyeHeight = rng_.uniform() < 0.2f ? 0.55f : rng_.range(1.25f, 1.8f);
  const bool wantSun = rng_.uniform() < 0.3f;
  int score = 0;
  switch (sh.subject) {
    case Subject::CUBES: {
      // From under it to far enough that the whole block is in the frame
      frame(CUBES_CENTER, 0, 120.0f, 480.0f, eyeHeight, sunDir, wantSun, sh, score,
            rng_.range(36.0f, 55.0f) * DEG);
      break;
    }
    case Subject::TREE: {
      // A tree, not a shrub (the next one along when the draw is a shrub)
      int ti = rng_.below(world_->treeCount());
      for (int k = 0; k < world_->treeCount() && world_->tree(ti).shrub; k++) {
        ti = (ti + 1) % world_->treeCount();
      }
      const Tree &tr = world_->tree(ti);
      frame(tr.pos, 7.0f * tr.scale, 9.0f * tr.scale, 30.0f * tr.scale, eyeHeight, sunDir, wantSun,
            sh, score);
      break;
    }
    case Subject::ROCK: {
      const Rock &rk = world_->rock(rng_.below(world_->rockCount()));
      const float big = std::fmax(rk.size.x, std::fmax(rk.size.y, rk.size.z));
      frame(rk.pos, rk.size.y * 2, 2.5f * big + 1.5f, 8.0f * big + 4.0f, eyeHeight, sunDir, wantSun,
            sh, score);
      break;
    }
    case Subject::FLOWERS: {
      // The densest of a few random spots
      vec3f best = {0, 0, 0};
      float bestD = -1;
      for (int i = 0; i < 24; i++) {
        const float x = rng_.range(-WORLD_HALF + 30, WORLD_HALF - 30);
        const float z = rng_.range(-WORLD_HALF + 30, WORLD_HALF - 30);
        const float d = World::flowerDensity(x, z);
        if (World::heightAt(x, z) < World::waterLevel() + 0.5f) continue;  // no flowers in the lakes
        if (d > bestD) {
          bestD = d;
          best = {x, groundAt(x, z), z};
        }
      }
      eyeHeight = rng_.uniform() < 0.5f ? 0.5f : 1.0f;
      frame(best, 0.3f, 2.0f, 6.0f, eyeHeight, sunDir, wantSun, sh, score);
      break;
    }
    case Subject::LAKE: {
      // A point on a lake, seen from near its shore: the camera is kept
      // above the water, so a spot over it is a view from the water
      vec3f spot = {0, 0, 0};
      bool found = false;
      for (int i = 0; i < 400 && !found; i++) {
        const float x = rng_.range(-WORLD_HALF + 20, WORLD_HALF - 20);
        const float z = rng_.range(-WORLD_HALF + 20, WORLD_HALF - 20);
        if (World::heightAt(x, z) < World::waterLevel() - 0.5f) {
          spot = {x, World::waterLevel(), z};
          found = true;
        }
      }
      if (!found) {
        sh.subject = Subject::LANDSCAPE;
        const float x = rng_.range(-WORLD_HALF + 40, WORLD_HALF - 40);
        const float z = rng_.range(-WORLD_HALF + 40, WORLD_HALF - 40);
        spot = {x, groundAt(x, z), z};
      }
      onShore_ = found;
      frame(spot, 0.5f, 6.0f, 40.0f, eyeHeight, sunDir, wantSun, sh, score);
      onShore_ = false;
      sh.pitch0 = sh.pitch1 = rng_.range(-9 * DEG, 2 * DEG);
      break;
    }
    case Subject::BUTTERFLIES:
    case Subject::LANDSCAPE: {
      const float x = rng_.range(-WORLD_HALF + 40, WORLD_HALF - 40);
      const float z = rng_.range(-WORLD_HALF + 40, WORLD_HALF - 40);
      const vec3f spot = {x, groundAt(x, z), z};
      frame(spot, 1.0f, 4.0f, 9.0f, eyeHeight, sunDir, wantSun, sh, score);
      // Look out over the fields: level the pitch
      sh.pitch0 = sh.pitch1 = rng_.range(-4 * DEG, 7 * DEG);
      if (sh.subject == Subject::BUTTERFLIES) sh.pitch0 = sh.pitch1 = rng_.range(-8 * DEG, 2 * DEG);
      break;
    }
  }
  sh.interest = sh.eye0 + vec3f{-std::sin(sh.yaw0) * 6.0f, 0, -std::cos(sh.yaw0) * 6.0f};
  sh.interest.y = groundAt(sh.interest.x, sh.interest.z);

  // The move
  const int mv = rng_.below(6);
  sh.move = (Move)mv;
  const vec3f fwd = {-std::sin(sh.yaw0), 0, -std::cos(sh.yaw0)};
  const vec3f right = {std::cos(sh.yaw0), 0, -std::sin(sh.yaw0)};
  auto reground = [&](vec3f &e, float h) { e.y = groundAt(e.x, e.z) + h; };
  switch (sh.move) {
    case Move::PAN:
      sh.yaw1 = sh.yaw0 + rng_.range(4.0f, 8.0f) * DEG * (rng_.uniform() < 0.5f ? -1 : 1);
      sh.yaw0 -= (sh.yaw1 - sh.yaw0) * 0.5f;
      sh.yaw1 = sh.yaw0 + (sh.yaw1 - sh.yaw0) * 1.5f;
      break;
    case Move::DOLLY: {
      const float dir = rng_.uniform() < 0.7f ? 1.0f : -1.0f;
      sh.eye1 = sh.eye0 + (fwd + right * rng_.range(-0.3f, 0.3f)) * (3.0f * dir);
      reground(sh.eye1, eyeHeight);
      break;
    }
    case Move::ZOOM:
      sh.fov1 = sh.fov0 * rng_.range(0.72f, 0.85f);
      break;
    case Move::TILT_UP:
      sh.pitch0 = sh.pitch1 - rng_.range(14.0f, 24.0f) * DEG;
      break;
    case Move::ORBIT: {
      // Around the target by a few degrees
      const vec3f d = sh.eye0 - sh.target;
      const float a = rng_.range(6.0f, 11.0f) * DEG * (rng_.uniform() < 0.5f ? -1 : 1);
      const float c = std::cos(a), s = std::sin(a);
      sh.eye1 = {sh.target.x + d.x * c - d.z * s, 0, sh.target.z + d.x * s + d.z * c};
      reground(sh.eye1, eyeHeight);
      float y1, p1;
      aimAt(sh.eye1, sh.target, y1, p1);
      float y0, p0;
      aimAt(sh.eye0, sh.target, y0, p0);
      sh.yaw1 = sh.yaw0 + wrapAngle(y1 - y0);
      sh.pitch1 = sh.pitch0 + (p1 - p0);
      break;
    }
    case Move::RISE:
      sh.eye0.y = groundAt(sh.eye0.x, sh.eye0.z) + 0.45f;
      sh.eye1.y = groundAt(sh.eye1.x, sh.eye1.z) + std::fmax(eyeHeight, 1.3f);
      sh.pitch0 = sh.pitch1 - 6.0f * DEG;
      break;
  }
  // A move that travels (dolly, orbit) runs on a straight line between its
  // two ends, each on the ground: a ridge between them would rise through
  // the line. Where the ground gets closer to the line than the clearance,
  // the whole line is lifted by what it lacks (sampled every metre, the
  // ground's finest bumps are 7 m wide). The far end must not land in a
  // tree or a rock: the travel is halved until it is clear, or dropped
  if (sh.move == Move::DOLLY || sh.move == Move::ORBIT) {
    const vec3f eye0 = sh.eye0, eye1 = sh.eye1;
    float travel = 1.0f;
    for (int attempt = 0; attempt < 4; attempt++) {
      sh.eye0 = eye0;
      sh.eye1 = g3::lerp(eye0, eye1, travel);
      const float clearance = std::fmin(eyeHeight, 0.6f);
      const float len = g3::length(sh.eye1 - sh.eye0);
      const int n = (int)clampf(std::ceil(len), 2.0f, 128.0f);
      float lift = 0;
      for (int i = 1; i < n; i++) {
        const vec3f e = g3::lerp(sh.eye0, sh.eye1, (float)i / (float)n);
        lift = std::fmax(lift, groundAt(e.x, e.z) + clearance - e.y);
      }
      sh.eye0.y += lift;
      sh.eye1.y += lift;
      if (!world_->insideObject(sh.eye1, CLEARANCE) && !world_->insideObject(sh.eye0, CLEARANCE)) break;
      travel *= 0.5f;
    }
    if (world_->insideObject(sh.eye1, CLEARANCE)) {
      // Still in something: stay put, keep the aim
      sh.eye1 = sh.eye0 = eye0;
      sh.yaw1 = sh.yaw0;
      sh.pitch1 = sh.pitch0;
    }
  } else if (sh.move == Move::RISE && world_->insideObject(sh.eye0, CLEARANCE)) {
    // The low start would be in a rock: rise from the ordinary height
    sh.eye0.y = sh.eye1.y;
    sh.pitch0 = sh.pitch1;
  }
  lastYaw_ = sh.yaw1;
  shot_ = sh;
  manual_ = false;
  shotStart_ = t;
  shotEnd_ = t + SHOT_SECONDS;
  fadeOutLen_ = FADE_OUT;
  progress_ = 0;
}

}  // namespace grassland3d
