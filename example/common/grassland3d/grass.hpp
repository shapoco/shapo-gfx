#ifndef GRASSLAND3D_GRASS_HPP
#define GRASSLAND3D_GRASS_HPP

// Grass in two levels of detail: single blades (one triangle each, a dark
// root and a light tip, the tip swaying in the wind) within a few meters of
// the camera, and tufts (camera-facing cards with an ARGB4444 picture of a
// dozen blades, drawn at start-up with Graphics2D) in a ring beyond. Farther
// out the ground color alone stands for the grass. Blades and tufts are
// placed from hashes of their cell, so they stay where they are while the
// camera moves.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Grass {
 public:
  static constexpr int BLADES_MAX = 1500;
  static constexpr int TUFTS_MAX = 160;
  static constexpr float BLADE_RADIUS = 7.0f;
  static constexpr float TUFT_RADIUS = 26.0f;

  bool init(Pool &pool);
  void build(g3::Graphics3D &r, const Frame &f);
  // Fewer blades when the frame rate asks for it (0..1)
  void setDensity(float d) { density_ = clampf(d, 0.35f, 1.0f); }
  float density() const { return density_; }
  int bladeCount() const { return bladeCount_; }

 private:
  void buildBlades(g3::Graphics3D &r, const Frame &f);
  void buildTufts(g3::Graphics3D &r, const Frame &f);

  g3::Vertex *bladeVerts_ = nullptr;  // BLADES_MAX x 3
  uint16_t *bladeIdx_ = nullptr;
  g3::Vertex *tuftVerts_ = nullptr;   // TUFTS_MAX x 4
  uint16_t *tuftIdx_ = nullptr;       // TUFTS_MAX x 6
  uint16_t *tuftTex_ = nullptr;       // 64 x 32 ARGB4444
  g3::Texture tuftTexture_ = {};
  g3::Material tuftMat_ = {};
  float density_ = 1.0f;
  int bladeCount_ = 0;
};

}  // namespace grassland3d

#endif
