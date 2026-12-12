#ifndef GRASSLAND3D_BUTTERFLIES_HPP
#define GRASSLAND3D_BUTTERFLIES_HPP

// White butterflies wandering near the camera, two flapping wings each (a
// fore and a hind wing in one fan, of six corners at a distance and ten
// near the camera), and the glittering scales they shed: one-pixel additive
// points that drift down and fade. The scales are not in the 3D scene: they
// are projected at build time and added to the rows after the render and
// the water (an additive point on the water's key color would come out
// purple), so they are never hidden by anything.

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
  // The wings into the scene; the scales projected into slot `slot` (0 or
  // 1) for drawSparks of the same slot, which may be reading the other one
  // meanwhile
  void build(g3::Graphics3D &r, const Frame &f, int slot = 0);
  // Add the scales of slot `slot` to the rendered rows [bandY, bandY +
  // dst.height) (RGB565_SWAPPED)
  void drawSparks(const g2::Surface &dst, int bandY, int slot = 0) const;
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
  struct SparkDot {
    int16_t x, y;
    uint8_t r, g, b;
  };
  Butterfly bf_[COUNT];
  Spark sparks_[SPARKS_MAX];
  SparkDot dots_[2][SPARKS_MAX];  // a frame's scales on the screen, by slot
  int dotCount_[2] = {0, 0};
  vec3f anchor_ = {0, 0, 0};
  // A wing is a fan over its outline: a six-cornered one at a distance, a
  // ten-cornered one near the camera
  static constexpr int WING_VERTS = 10, WING_TRIS = WING_VERTS - 2;
  static constexpr int WING_VERTS_FAR = 6;
  static constexpr float NEAR_DIST = 6.0f;
  g3::Vertex *wingVerts_ = nullptr;   // COUNT x 2 x WING_VERTS
  uint16_t *wingIdx_ = nullptr;       // COUNT x 2 x WING_TRIS x 3, built per frame
  Rng rng_{99};
};

}  // namespace grassland3d

#endif
