#ifndef GRASSLAND3D_GRASS_HPP
#define GRASSLAND3D_GRASS_HPP

// Grass: tufts scattered over the field around the camera, camera-facing
// cards with an ARGB4444 picture of a bunch of blades (a few pictures, drawn
// at start-up with Graphics2D), of sizes from a hand's breadth to a bush,
// leaning in the wind. Farther out the ground color alone stands for the
// grass. The tufts are placed from hashes of their cell, so they stay where
// they are while the camera moves.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Grass {
 public:
  static constexpr int TUFTS_MAX = 360;
  static constexpr int VARIANTS = 3;
  static constexpr float TUFT_RADIUS = 34.0f;

  bool init(Pool &pool);
  void build(g3::Graphics3D &r, const Frame &f);
  // Fewer tufts when the frame rate asks for it (0..1)
  void setDensity(float d) { density_ = clampf(d, 0.35f, 1.0f); }
  float density() const { return density_; }
  int tuftCount() const { return tuftCount_; }

 private:
  static constexpr int TEX_W = 256, TEX_H = 32;

  void paintTuft(uint16_t *tex, uint32_t seed);

  g3::Vertex *tuftVerts_ = nullptr;   // TUFTS_MAX x 4
  uint16_t *tuftIdx_ = nullptr;       // TUFTS_MAX x 6, rebuilt per picture when flushing
  uint8_t *tuftVar_ = nullptr;        // TUFTS_MAX, the picture of each tuft of the frame
  uint16_t *tuftTex_[VARIANTS] = {};  // TEX_W x TEX_H ARGB4444 each
  g3::Texture tuftTexture_[VARIANTS] = {};
  g3::Material tuftMat_[VARIANTS] = {};
  float density_ = 1.0f;
  int tuftCount_ = 0;
};

}  // namespace grassland3d

#endif
