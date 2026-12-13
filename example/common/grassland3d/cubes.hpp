#ifndef GRASSLAND3D_CUBES_HPP
#define GRASSLAND3D_CUBES_HPP

// The object in the sky: eight mirror cubes, each 88 m across, in a 2 x 2 x 2
// block 200 m up that turns slowly while one cube at a time rolls a quarter
// turn. They mirror the environment map (envmap.hpp) as a material with the
// renderer's ENV_MAP. The faces that reflect the sun into the camera are
// reported for the lens flare.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Cubes {
 public:
  static constexpr int FLARES_MAX = 8;
  // A face is a grid of up to DIVS_MAX x DIVS_MAX quads when near: the
  // environment map's coordinates are interpolated linearly between the
  // vertices, which a face that fills the screen cannot hide
  static constexpr int DIVS_MAX = 6;

  struct Flare {
    float sx, sy;      // screen position
    float intensity;   // 0..1
  };

  // `env` is the environment map the faces reflect (it must outlive the
  // cubes: the records point at it)
  bool init(Pool &pool, const g3::Texture *env);
  void update(const Frame &f);
  void build(g3::Graphics3D &r, const Frame &f);
  // The sun's image in the faces turned towards the camera, as screen
  // positions
  int sunFlares(const Frame &f, Flare *out, int max) const;
  // Does the ray from `from` along the unit `dir` hit a cube within tMax
  // of `from`? Cube `skip` (if any) is left out.
  bool occludes(const vec3f &from, const vec3f &dir, float tMax = 1e30f, int skip = -1) const;

 private:
  mat4f cubeMatrix(int i) const;

  // The six faces of a cube as grids of divs x divs quads, for each divs the
  // distance selects (the indices are those of any face)
  struct Grid {
    int divs;
    g3::Vertex *verts;  // 6 x (divs + 1)^2
    uint16_t *idx;      // divs^2 x 6
  };
  static constexpr int GRIDS = 5;
  Grid grids_[GRIDS] = {{1, nullptr, nullptr}, {2, nullptr, nullptr}, {3, nullptr, nullptr},
                        {4, nullptr, nullptr}, {DIVS_MAX, nullptr, nullptr}};
  g3::Material mat_ = {};
  float t_ = 0;
  // Group rotation and the quarter turn in progress
  mat4f group_ = mat4f::identity();
  int turning_ = -1;
  float turnAngle_ = 0;
  int turnAxis_ = 0;
  mat4f turned_[8];  // accumulated quarter turns of each cube
};

}  // namespace grassland3d

#endif
