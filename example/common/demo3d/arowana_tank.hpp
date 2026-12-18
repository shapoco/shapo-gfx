#ifndef DEMO3D_AROWANA_TANK_HPP
#define DEMO3D_AROWANA_TANK_HPP

// "Arowana tank": a dark square pillar in a dark room, whose middle is a tank
// with glass all round, lit by the whole of its ceiling. A red arowana swims
// round in it, slowly, over sand, rocks with moss and plants; bubbles rise
// from an air stone, and the lights of the room behind the camera are
// mirrored in the front glass. Three camera moves: from the front, drawing
// nearer; from low at a corner, looking up and zooming in; round the front
// of the pillar.
//
// The meshes are constant data (model/arowana_tank.hpp and model/arowana.hpp,
// generated from assets/3d/arowana_tank/ and assets/3d/arowana/); the shaders
// paint on them:
//
//   fish      bent along its way round by the vertex shader (a spine of
//             SPINE points made for the frame), the fins beating; the span
//             shader lights it by its normal map with a gloss that turns
//             from violet over green to gold, and lets the caustics pass
//             over it. The skin is one texture of 16 bits a texel: the
//             normal's x and y in 5 bits each, the color as one of 64.
//   sand,     the light from above and the caustics, two tiles that drift
//   rocks     against each other, where the faces look up; the sand's grain
//   walls     the water before the dark room, darker downwards, with shafts
//             of light that move
//   surface   the water's surface from below: the dark water mirrored, and
//             the ceiling's light let through more the steeper the eye looks
//             up (a vertex shader), tilted by three layers of waves
//   bubbles   added rings with a bright spot
//   glass     the lights of the room, added to the front glass where its
//             mirror shows them
//
// The plants (stems with round leaves, rosettes of long pointed ones) sway by
// a vertex shader.

#include "scene.hpp"

namespace demo3d {

class ArowanaTank : public Scene {
 public:
  static constexpr int SPINE = 17;        // points along the fish
  static constexpr int BUBBLE_MAX = 16;
  static constexpr int REFLECTION_MAX = 12;
  static constexpr int STEM_VERTEX_MAX = 96;

  // What the shaders know of the frame (Shader::user)
  struct Uniforms {
    float time = 0;
    vec3f eye = {};
    // The same for the vertex shaders, in their numbers
    scalar vsTime = 0;
    vec3s vsEye = {};
    // The fish: along its spine, from the snout back, where it is and its
    // axes (forward, its right side, up)
    vec3s spineAt[SPINE] = {}, spineForward[SPINE] = {}, spineSide[SPINE] = {}, spineUp[SPINE] = {};
    scalar finBeat = 0;  // the pectoral fins, -1..1
    // The caustics' tiles: where each is (1 << 16 a meter)
    int32_t causticU[2] = {}, causticV[2] = {};
    // The surface's three layers of waves: where each is (1 << 16 a texel
    // of the tile, 256 a texel)
    int32_t rippleU[3] = {}, rippleV[3] = {};
    int32_t rayShift = 0;  // the shafts of light
    // Tables
    uint8_t ground[64][3] = {};    // the ground's color by its kind: sand, rock, moss
    uint8_t water[64][3] = {};     // the walls by height
    uint8_t surface[256][3] = {};  // the surface by how much of the ceiling's light comes through
    uint8_t rays[256] = {};        // the shafts across the walls
    uint8_t gloss[64][3] = {};     // the fish's gloss by how near the normal is to the half vector
    uint8_t halfZ[257] = {};       // of the half vector, by x^2 + y^2
    uint8_t normalZ[1024] = {};    // of a normal of the skin by its x and y codes
    int8_t slope[32] = {};         // the skin's normal x or y by its code, times 127
    uint8_t palette[64][3] = {};   // the skin's colors
  };

  const char *name() const override { return "arowana tank"; }
  void start(int width, int height, int take) override;
  void build(g3::Graphics3D &r, float t) override;

 private:
  void swim(float t);
  void putFish(g3::Graphics3D &r);
  void putStems(g3::Graphics3D &r);
  void putBubbles(g3::Graphics3D &r, const vec3f &right, const vec3f &up, float pixel);
  void putReflections(g3::Graphics3D &r);

  int width_ = 0, height_ = 0, take_ = 0;
  float swimFrom_ = 0;
  Uniforms u_;
  g3::Shader groundShader_ = {}, wallShader_ = {}, surfaceShader_ = {}, fishShader_ = {};
  g3::Shader bubbleShader_ = {}, glowShader_ = {}, plantShader_ = {};
  g3::Material groundMat_ = {}, wallMat_ = {}, surfaceMat_ = {}, fishMat_ = {};
  g3::Material bubbleMat_ = {}, glowMat_ = {}, plantMat_ = {}, stemMat_ = {};
  g3::Texture skin_ = {};
  // Made for the frame
  g3::Vertex bubbles_[BUBBLE_MAX * 4] = {};
  uint16_t bubbleIndices_[BUBBLE_MAX * 6] = {};
  g3::VertexBuffer bubbleBuffer_ = {};
  int bubbleCount_ = 0;
  g3::Vertex glows_[REFLECTION_MAX * 4] = {};
  g3::VertexBuffer glowBuffer_ = {};
  int glowCount_ = 0;
  static_assert(REFLECTION_MAX <= BUBBLE_MAX, "the reflections share the bubbles' indices");
  g3::Vertex stems_[STEM_VERTEX_MAX] = {};
  g3::VertexBuffer stemBuffer_ = {};
};

}  // namespace demo3d

#endif
