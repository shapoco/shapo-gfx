#ifndef GRASSLAND3D_SKY_HPP
#define GRASSLAND3D_SKY_HPP

// The sky: a plate behind everything that a span shader paints one color per
// row of the screen, the sun as an additive disc with a soft glow, and
// cumulus clouds as billboards (ARGB4444 textures from noise) drifting with
// the wind. All of it goes into a layer without depth at the back of the scene, so the
// ground and everything on it hides the sun and the clouds behind the hills.

#include "common.hpp"

namespace grassland3d {

class Sky {
 public:
  static constexpr int CLOUDS = 10;
  static constexpr int CLOUD_TEXTURES = 3;
  static constexpr int CLOUD_W = 128, CLOUD_H = 64;

  bool init(Pool &pool, int height);
  void update(const Frame &f);
  // Open the sky layer (no depth) and fill it; the caller opens the next
  // layer for the world. The camera never rolls, so the sky depends on the
  // row's elevation alone. The colors of the rows go into slot `slot` (0 or
  // 1); a scene with those of the other slot may be rendered meanwhile.
  void build(g3::Graphics3D &r, const Frame &f, int slot = 0);
  // The sky color at an elevation (radians), without the glow around the
  // sun (the sun's own quad adds that)
  static colorf rowColor(float el);
  // Cloud cover (0..1) in the direction of a unit vector from the eye
  float cover(const vec3f &dir) const;
  // The color c of the sky in the direction of a unit vector from the eye
  // with the clouds over it, as build() shows them, averaged over `blur`
  // radians to each side in azimuth and in elevation
  colorf cloudsOver(colorf c, const vec3f &dir, const vec2f &blur, const vec3f &sunDir) const;

 private:
  struct Cloud {
    float az, el;      // direction from the eye, radians
    float width;       // meters at CLOUD_DIST
    float speed;       // radians per second of azimuth
    uint8_t tex;
  };
  static constexpr float SKY_R = 1000.0f;  // meters to the plate and the sun
  static constexpr float CLOUD_DIST = 1300.0f;

  static bool meets(const Cloud &c, float az, float rise, vec2f &at);
  void buildPlate(g3::Graphics3D &r, const Frame &f, int slot);
  void buildSun(g3::Graphics3D &r, const Frame &f);
  void buildClouds(g3::Graphics3D &r, const Frame &f);

  int height_ = 0;
  uint16_t *rowColor_[2] = {};   // height each: the sky of each row by slot, RGB565_SWAPPED
  g3::Shader plateShader_[2] = {};
  g3::Material plateMat_[2] = {};
  uint16_t *cloudTex_[CLOUD_TEXTURES] = {};
  g3::Texture cloudTexture_[CLOUD_TEXTURES] = {};
  float cloudBox_[CLOUD_TEXTURES][4] = {};  // u0, v0, u1, v1 of the texels with alpha
  g3::Material cloudMat_[CLOUD_TEXTURES] = {};
  uint16_t *glowTex_ = nullptr;
  g3::Texture glowTexture_ = {};
  g3::Material glowMat_ = {};
  g3::Vertex *quadVerts_ = nullptr;  // CLOUDS x 4 + 8 for the sun + 4 for the plate
  Cloud clouds_[CLOUDS];         // the highest first: a lower one covers it
};

}  // namespace grassland3d

#endif
