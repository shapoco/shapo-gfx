#ifndef GRASSLAND3D_WORLD_HPP
#define GRASSLAND3D_WORLD_HPP

// The world: a rolling heightfield from value noise, the fixed objects placed
// on it (trees, rocks), the flower density map and the sun. Everything is
// derived from a fixed seed, so the world is the same on every run and every
// platform.

#include "common.hpp"

namespace grassland3d {

constexpr float WORLD_HALF = 240.0f;  // the camera roams within +-WORLD_HALF
constexpr int TREE_MAX = 96;
constexpr int ROCK_MAX = 96;
constexpr int ROCK_VARIANTS = 3;
// The edge of the cloud shadows: the value of their noise field where a
// shadow begins and where it is full. The closer the two, the sharper the
// edge; their middle sets how much of the land lies in shadow
constexpr float SHADOW_BEGIN = 0.57f, SHADOW_FULL = 0.65f;

// The beaches. The height over the water up to which the ground is all sand,
// the one from which it is all grass (both vary along the shore by a third),
// and up to which the sand is wet
constexpr float SAND_FULL = 0.22f, SAND_END = 0.55f, SAND_WET_END = 0.12f;
constexpr colorf SAND_DRY = {0.80f, 0.70f, 0.47f, 1}, SAND_WET = {0.54f, 0.46f, 0.31f, 1};
// The sandiness of the ground: 0 grass, SAND_ALL dry sand, 1 wet sand
constexpr float SAND_ALL = 0.75f;

struct Tree {
  vec3f pos;    // base on the ground
  float scale;  // 1 = a 7 m tree
  uint8_t kind; // one of the broadleaf shapes (Flora builds TREE_KINDS)
  bool shrub;   // a shrub: the upper half of the crown alone, on the ground, no trunk
};

struct Rock {
  vec3f pos;
  vec3f size;   // half extents
  float yaw;
  uint8_t variant;
};

// The floating object of eight cubes
constexpr vec3f CUBES_CENTER = {40.0f, 205.0f, -60.0f};
constexpr float CUBE_SIZE = 88.0f;   // edge of one cube
constexpr float CUBE_GAP = 104.0f;   // center distance between neighbors

class World {
 public:
  void init();

  static float heightAt(float x, float z);
  // The water level: the hollows of the hills below it are lakes. Set by
  // init(): a fifth of the way up from the lowest to the highest point.
  static float waterLevel() { return waterLevel_; }
  static vec3f normalAt(float x, float z);
  // 0..1 density of flowers at a point
  static float flowerDensity(float x, float z);
  static float flowerNoise(float x, float z);  // the noise behind the density, 0..1
  // The sandiness (see SAND_ALL) of a point whose ground is at height h,
  // and the color of ground that is `grass` inland
  static float sandiness(float x, float z, float h);
  static colorf sandy(const colorf &grass, float sandiness);
  // 0..1 cover of a point by the shadow of the clouds (moves with the
  // wind); Frame::shadowColor is what the shadow does to the colors
  static float cloudShadow(float x, float z, float windPhase);

  int treeCount() const { return treeCount_; }
  const Tree &tree(int i) const { return trees_[i]; }
  int rockCount() const { return rockCount_; }
  const Rock &rock(int i) const { return rocks_[i]; }
  // Is the point within `margin` of a tree's trunk or crown, a shrub or a
  // rock (their bounding shapes)? For keeping the camera out of them
  bool insideObject(const vec3f &p, float margin) const;

  // Is the line from a to b clear of terrain (sampled every `step` m)?
  static bool lineClear(const vec3f &a, const vec3f &b, float step = 4.0f);
  // How much of the ground around a point (height h) lies higher than it:
  // 0 on a hilltop, 1 in a hollow
  static float lowness(float x, float z, float h);

 private:
  static float waterLevel_;
  Tree trees_[TREE_MAX];
  Rock rocks_[ROCK_MAX];
  int treeCount_ = 0, rockCount_ = 0;
};

}  // namespace grassland3d

#endif
