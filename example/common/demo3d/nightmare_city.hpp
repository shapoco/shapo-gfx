#ifndef DEMO3D_NIGHTMARE_CITY_HPP
#define DEMO3D_NIGHTMARE_CITY_HPP

// "Nightmare city": a big city at night, from a dark, gloomy passage between
// low buildings; far beyond its end bright towers rise into an overcast that
// the city lights from below. Nearly without color, blue-grey, with a few
// warm lights. The passage's middle has sunk and holds water, in which the
// far lights are mirrored; a drizzle falls, seen only in the light of the
// lamps, signs and windows. The buildings of the passage are black: their
// lit windows glow, and poles, wires, tanks on the roofs and the like show as
// outlines against the sky and the lights (what would only stand against the
// walls is left out of the model). The camera walks forward, looks up from
// the water to the towers, or crosses the passage.
//
// The meshes are constant data (model/nightmare_city.hpp, generated from
// assets/3d/nightmare_city/); the shaders draw what is on them:
//
//   towers    floors parted by dark lines (blended by how much of a pixel
//             they cover), the windows lit or not in blocks by a hash;
//             further away a band of floors a line
//   road      dry or under water by the height of the ground (sunk in the
//             middle, uneven by noise) against a water level that changes
//             along the passage; the water mirrors a picture of the far city
//             (model/nightmare_city_constants.hpp) and the walls; the
//             lights are mirrored as streaks, sharp in the water and
//             blurred on the wet ground; the asphalt is grained, darker by
//             the walls
//   overcast  noise of two sizes that drifts, lit from below (red)
//   glow      added light: discs (the light on the walls and the ground, the
//             halos), a lamp's halo with its bright middle, and lit
//             rectangles with a glow around them (the windows, the signs,
//             the vending machines)
//
// Fog lies thick down low and thin high up (a haze per vertex), so that the
// end of the passage sinks into the dark while the towers' tops shine.

#include "scene.hpp"

namespace demo3d {

class NightmareCity : public Scene {
 public:
  static constexpr int STREAK_MAX = 24;
  static constexpr int GLOW_MAX = 64;  // quads
  static constexpr int RAIN_MAX = 64;     // drops (lines)
  static constexpr int RAIN_SOURCES = 16;  // lights the rain is seen in
  static constexpr int LEVEL_MAX = 32;     // lamps and signs
  static constexpr int POINT_MAX = 72;  // warning lights and the aircraft's
  static constexpr int NEAR_MAX = 16;   // facades near the camera

  // A light mirrored on the wet ground: a streak down the screen
  struct Streak {
    int16_t x, y;            // the mirror image of the light on the screen
    int16_t up, down;        // how far the streak reaches above and below it
    int16_t water, wet;      // half widths in pixels, 8.8: in the water, on the wet ground
    uint32_t color;          // fields (see the .cpp)
  };

  // What the shaders know of the frame (Shader::user)
  struct Uniforms {
    float time = 0;
    vec3f eye = {};
    vec3s vsEye = {};  // (for the vertex shaders, in their numbers)
    uint32_t fog = 0, horizon = 0;  // fields
    // The overcast
    int32_t cloudDrift[2] = {};
    uint32_t cloud[32] = {};
    // The towers: the haze (0..32) by their distance (32 m) and height
    // (16 m); by the distance, floors a band (log2) and bands a row of
    // pixels (16.16); the share of lit windows and the floor's dark line
    // (16.16 of the floor) by style; the colors (fields)
    uint8_t towerHaze[64][32] = {};
    uint8_t towerLod[64] = {};
    int32_t towerRow[64] = {};
    uint16_t towerLit[4] = {};
    int32_t towerLine[4] = {};
    uint32_t towerWindow = 0, towerGlass = 0, towerSlab = 0, towerCrown = 0, towerFog = 0;
    // The road: by the brightness of what the water mirrors (0..15)
    uint32_t water[16] = {}, wet[16] = {};
    uint32_t mirroredWall = 0;
    uint32_t asphalt[5] = {};  // 4 shades and a stone
    uint8_t grainShade[3][256] = {};  // M::GRAIN to those, near, further, further still
    int32_t towerInvRow[64] = {};     // (32 << 16) / towerRow
    uint8_t edge[32] = {};     // darker by the walls: by 1/4 m from the wall, 0..32
    int streakCount = 0;
    Streak streaks[STREAK_MAX] = {};
    // The glow by the square of the radius: a soft disc, a lamp
    uint8_t glow[256] = {}, lamp[256] = {};
    // A lit rectangle's glow beyond its edge, by the distance (0..63 of the
    // way to the quad's edge), 0..32
    uint8_t bloom[64] = {};
  };

  const char *name() const override { return "nightmare city"; }
  void start(int width, int height, int take) override;
  void build(g3::Graphics3D &r, float t) override;

 private:
  struct Light {
    vec3f p;
    uint32_t rgb;
    float bright;  // 0..1, flickering
  };
  void lights(float t);
  void putRain(g3::Graphics3D &r);
  void putPoints(g3::Graphics3D &r);
  void putNearWalls(g3::Graphics3D &r);
  void addStreak(const Light &l, float size);
  // A quad of glow (see the .cpp)
  void addQuad(const vec3f &c, const vec3f &du, const vec3f &dv, uint32_t rgb, float k, float mode, bool front,
               float billboard = 0);

  int width_ = 0, height_ = 0, take_ = 0;
  Uniforms u_;
  // The camera of the frame, for the streaks
  vec3f fwd_ = {}, right_ = {}, up_ = {};
  float focal_ = 1;  // pixels

  g3::Shader ceilingShader_ = {}, towerShader_ = {}, roadShader_ = {}, glowShader_ = {}, windowShader_ = {};
  g3::Material ceilingMat_ = {}, towerMat_ = {}, wallMat_ = {}, clutterMat_ = {}, wireMat_ = {}, roadMat_ = {},
               windowMat_ = {}, glowMat_ = {}, rainMat_ = {};

  // The glow quads: from [0] up those in the passage's depth, from the end
  // down those in front of all
  g3::Vertex glow_[GLOW_MAX * 4] = {};
  uint16_t glowIndices_[GLOW_MAX * 6] = {};
  int glowCount_ = 0, frontStart_ = GLOW_MAX;
  g3::VertexBuffer glowBuffer_ = {};
  // How bright the lamps and then the signs are in the frame (lights()), for
  // the rain in their light
  float level_[LEVEL_MAX] = {};
  g3::Vertex rain_[RAIN_MAX * 2] = {};
  uint16_t rainIndices_[RAIN_MAX * 2] = {};
  g3::VertexBuffer rainBuffer_ = {};
  g3::Vertex nearWall_[NEAR_MAX * 4] = {};
  g3::VertexBuffer nearWallBuffer_ = {};
  g3::Vertex point_[POINT_MAX] = {};
  uint16_t pointIndices_[POINT_MAX] = {};
  g3::VertexBuffer pointBuffer_ = {};
};

}  // namespace demo3d

#endif
