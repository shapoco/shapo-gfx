#ifndef GRASSLAND3D_DIRECTOR_HPP
#define GRASSLAND3D_DIRECTOR_HPP

// The camera director: every twenty seconds (or at a tap) a new shot of some
// subject -- the cubes, a tree, a rock, a flower patch, the butterflies or
// the landscape -- framed off-center from a few candidate viewpoints scored
// for composition, with a slow move (pan, dolly, zoom, tilt-up, orbit, rise)
// and a fade through white between shots. Under manual control (the demo
// takes the camera when the screen is touched) the move stops and the shot
// runs on until a time the demo keeps pushing back; the next shot then comes
// as usual and ends the manual control.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Director {
 public:
  enum class Subject { CUBES, TREE, ROCK, FLOWERS, BUTTERFLIES, LANDSCAPE, LAKE };
  enum class Move { PAN, DOLLY, ZOOM, TILT_UP, ORBIT, RISE };

  static constexpr float SHOT_SECONDS = 20.0f;
  static constexpr float FADE_IN = 0.7f, FADE_OUT = 0.5f, TAP_FADE = 0.3f;

  void init(const World &w, int width, int height, uint32_t seed);
  // Advance to time t; sets the camera (eye, yaw, pitch, fov)
  void update(float t, float dt, Camera &cam, const vec3f &sunDir);
  void cut();  // switch to the next shot now (the play mark)
  // Manual control: the camera is left as the demo sets it (the shot's move
  // and the hand-held drift stop) and the shot ends at `until`; call again
  // to push that back. The next shot ends the manual control.
  void holdUntil(float until);
  bool manual() const { return manual_; }
  float shotEnd() const { return shotEnd_; }

  float fade() const { return fade_; }  // 0..1 white over the picture
  // True in the first update() of a new shot
  bool shotStarted() const { return started_; }
  Subject subject() const { return shot_.subject; }
  // Every shot from now on is of this subject (for looking at one thing)
  void forceSubject(Subject s) { forced_ = s; hasForced_ = true; }
  vec3f subjectPosition() const { return shot_.target; }
  // Where the butterflies should be spawned for this shot
  vec3f interestPoint() const { return shot_.interest; }
  int shotIndex() const { return shotIndex_; }

 private:
  struct Shot {
    Subject subject;
    Move move;
    vec3f target;    // what the shot looks at
    vec3f interest;  // where the life (butterflies) is
    vec3f eye0, eye1;
    float yaw0, yaw1, pitch0, pitch1, fov0, fov1;
  };
  void nextShot(float t, const vec3f &sunDir);
  bool frame(const vec3f &subjectPos, float subjectHeight, float distMin, float distMax,
             float eyeHeight, const vec3f &sunDir, bool wantSun, Shot &out, int &scoreOut,
             float fovY = 55.0f * PI / 180.0f);
  // The ground, or the water where the ground is under it: what the camera
  // and the subjects stand on
  static float groundAt(float x, float z) {
    return std::fmax(World::heightAt(x, z), World::waterLevel() + 0.3f);
  }

  const World *world_ = nullptr;
  int width_ = 0, height_ = 0;
  Rng rng_{1};
  Subject forced_ = Subject::LANDSCAPE;
  bool hasForced_ = false;
  bool onShore_ = false;  // frame(): prefer viewpoints on land (the lake shots)
  Shot shot_ = {};
  float shotStart_ = 0, shotEnd_ = 0;
  float fade_ = 1.0f;
  bool started_ = false, first_ = true;
  int shotIndex_ = -1;
  float lastYaw_ = 0;
  float fadeOutLen_ = FADE_OUT;
  float progress_ = 0;
  bool cutRequested_ = false;
  bool manual_ = false;
};

}  // namespace grassland3d

#endif
