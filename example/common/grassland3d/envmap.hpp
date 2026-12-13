#ifndef GRASSLAND3D_ENVMAP_HPP
#define GRASSLAND3D_ENVMAP_HPP

// The environment the cubes reflect: the world seen from the block's
// center, traced once at start-up into one map of every direction of the
// world, in the projection of the renderer's ENV_MAP (g3::envMapDir).
//
// Each texel is one ray from the block's center: above the horizon the sky
// (its gradient, the glow around the sun and the sun itself, the clouds),
// below it the terrain marched along the ray (grass shaded by the slope,
// flowers tinting the fields, the cloud shadows, the lakes where the ray
// meets the water first, all hazed by the distance), and the trees' crowns
// and the rocks as ellipsoids whose coverage of the texel's cone blends
// them in, so that even those smaller than a texel leave their color.

#include "common.hpp"
#include "sky.hpp"
#include "world.hpp"

namespace grassland3d {

class EnvMap {
 public:
  static constexpr int N = 512;  // the map is N x N RGB565_SWAPPED

  bool init(Pool &pool);
  // Trace the map for the world seen from `eye` with the lighting, the haze
  // and the clouds of f (and the cloud shadows at its wind phase). It takes
  // seconds on a device: `progress` is called with 0..1 now and then.
  // `work`: workBytes() of memory, aligned to 8
  void render(const Frame &f, const World &world, const Sky &sky, const vec3f &eye,
              void *work, void (*progress)(float) = nullptr);
  static size_t workBytes();
  const g3::Texture &texture() const { return texture_; }
  const uint16_t *texels() const { return tex_; }

 private:
  struct Object;  // a tree crown or a rock as an ellipsoid
  static constexpr int OBJECTS_MAX = TREE_MAX + ROCK_MAX;
  // `ground`: the height of the ground the last ray met, a guess for this one
  colorf trace(const Frame &f, const Sky &sky, const vec3f &eye, const vec3f &d,
               const Object *const *objs, int objCount, float &ground) const;
  uint16_t *tex_ = nullptr;
  g3::Texture texture_ = {};
  float groundMax_ = 0;  // the highest ground within the traced range
};

}  // namespace grassland3d

#endif
