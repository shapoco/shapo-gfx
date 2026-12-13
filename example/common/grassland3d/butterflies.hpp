#ifndef GRASSLAND3D_BUTTERFLIES_HPP
#define GRASSLAND3D_BUTTERFLIES_HPP

// White butterflies wandering near the camera, two flapping wings each (a
// fore and a hind wing in one fan, of six corners at a distance and ten
// near the camera), and the glittering scales they shed: one-pixel additive
// points of the scene that drift down and fade.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Butterflies {
 public:
  static constexpr int COUNT = 12;
  static constexpr int SPARKS_MAX = 160;

  bool init(Pool &pool);
  // Place the butterflies around a point (at a camera cut)
  void respawn(const vec3f &around, uint32_t seed);
  // Where the butterflies drift back to when they have wandered far
  void setAnchor(const vec3f &p) { anchor_ = p; }
  void update(const Frame &f);
  // Add the wings and the scales to the current layer
  void build(g3::Graphics3D &r, const Frame &f);
  vec3f position(int i) const { return bf_[i].pos; }

 private:
  struct Butterfly {
    vec3f pos;
    float heading, speed, phase, bob;
    float emit;  // time to the next spark
  };
  struct Spark {
    vec3f pos, vel;
    float life;  // seconds left; 0 = free
  };
  Butterfly bf_[COUNT];
  Spark sparks_[SPARKS_MAX];
  vec3f anchor_ = {0, 0, 0};
  // A wing is a fan over its outline: a six-cornered one at a distance, a
  // ten-cornered one near the camera
  static constexpr int WING_VERTS = 10, WING_TRIS = WING_VERTS - 2;
  static constexpr int WING_VERTS_FAR = 6;
  static constexpr float NEAR_DIST = 6.0f;
  g3::Vertex *wingVerts_ = nullptr;   // COUNT x 2 x WING_VERTS
  uint16_t *wingIdx_ = nullptr;       // COUNT x 2 x WING_TRIS x 3, built per frame
  g3::Vertex *sparkVerts_ = nullptr;  // SPARKS_MAX
  uint16_t *sparkIdx_ = nullptr;      // SPARKS_MAX: 0, 1, 2 ...
  Rng rng_{99};
};

}  // namespace grassland3d

#endif
