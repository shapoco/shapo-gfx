#ifndef GRASSLAND3D_ENVMAP_HPP
#define GRASSLAND3D_ENVMAP_HPP

// The environment the cubes reflect: the world seen from the block's
// center, traced once at start-up into one world-space map (a sphere map
// whose axis points down: the direction R maps to the disc point
// (R.x, R.z) / (2 sqrt(R.x^2 + R.z^2 + (1 - R.y)^2)) + 1/2, so straight down
// is the center, the horizon the ring at radius 0.354 and the zenith the
// rim; it has no seam, and the only direction it stretches is the zenith,
// which is plain sky). The cubes compute the map's coordinates of each
// vertex's reflection themselves, so the map covers every direction and
// never has to be re-projected for the camera.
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
  static constexpr int N = 256;  // the map is N x N RGB565_SWAPPED

  bool init(Pool &pool);
  // Trace the map for the world seen from `eye` with the lighting, the haze
  // and the clouds of f (and the cloud shadows at its wind phase)
  void render(const Frame &f, const World &world, const Sky &sky, const vec3f &eye);
  // The map's coordinates (0..1) of a unit direction
  static vec2f uvOf(const vec3f &d);
  // The unit direction of the map's coordinates (the inverse of uvOf;
  // beyond the rim the zenith)
  static vec3f dirOf(float u, float v);
  const g3::Texture &texture() const { return texture_; }
  const uint16_t *texels() const { return tex_; }

 private:
  struct Object;  // a tree crown or a rock as an ellipsoid
  static constexpr int OBJECTS_MAX = TREE_MAX + ROCK_MAX;
  colorf trace(const Frame &f, const Sky &sky, const vec3f &eye, const vec3f &d, float coneHalf,
               const Object *objs, int objCount) const;
  uint16_t *tex_ = nullptr;
  g3::Texture texture_ = {};
  float groundMax_ = 0;  // the highest ground within the traced range
};

}  // namespace grassland3d

#endif
