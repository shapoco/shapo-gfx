#ifndef DEMO3D_SNOWY_MOUNTAIN_HPP
#define DEMO3D_SNOWY_MOUNTAIN_HPP

// "Snowy mountain": standing on a glacier in a wide U-shaped valley that
// winds away out of sight, under a deep blue sky; beyond the clouds over the
// valley's far end rises a range of snowy peaks. Diamond dust glitters in the
// air. The camera pans and zooms a little.
//
// The ground is one mesh (constant data, model/snowy_mountain.hpp, generated
// from assets/3d/snowy_mountain/), finer where the camera sees it edge on or
// its light or snow changes, coarse where it faces the camera, is flat or is
// hidden. Its vertices carry their light, with the shadows, and how well the
// snow lies there (or the glacier); one shader paints it all:
//
//   rock or snow   by noise against how well the snow lies: snow in the
//                  hollows and on gentle slopes, rock on ridges and steep
//                  faces; their light from the vertices, the snow turning
//                  white in the sun
//   glacier        ice with light blue crevasses across it, by formula from
//                  the place along the valley; its edge melts into the snow
//   haze           by the distance and less high up, where the air is clear
//
// The sky is a gradient by the height above the horizon, per row; the clouds
// are upright banks whose density is noise of two sizes that drift at their
// own speeds (the noise: model/snowy_mountain_constants.hpp, 4 bits a value).

#include "scene.hpp"

namespace demo3d {

class SnowyMountain : public Scene {
 public:
  static constexpr int DUST_COUNT = 40;

  // What the shaders know of the frame (Shader::user)
  struct Uniforms {
    float time = 0;
    vec3f eye = {};
    vec3s vsEye = {};  // (for the vertex shaders, in their numbers)
    // The sky: its table's entry at the screen's row y is skyAt + skyPerRow * y
    float skyAt = 0, skyPerRow = 0;
    int32_t cloudDrift[2] = {};  // of the clouds' two sizes of noise, as SpanArgs::u
    uint32_t sky[64] = {};       // 0xRRGGBB by the height above the horizon, -4 .. 59 degrees
    // Colors as 0x07e0f81f & (rgb565 << 16 | rgb565), by the light
    uint32_t rock[32] = {}, snow[32] = {}, ice[32] = {}, crevasse[32] = {}, cloud[32] = {};
    uint32_t haze = 0;
  };

  const char *name() const override { return "snowy mountain"; }
  void start(int width, int height, int take) override;
  void build(g3::Graphics3D &r, float t) override;

 private:
  void putDust(g3::Graphics3D &r);

  int width_ = 0, height_ = 0, take_ = 0;
  Uniforms u_;
  g3::Shader skyShader_ = {}, groundShader_ = {}, cloudShader_ = {};
  g3::Material skyMat_ = {}, groundMat_ = {}, cloudMat_ = {}, dustMat_ = {};
  g3::Vertex dust_[DUST_COUNT] = {};
  uint16_t bright_[DUST_COUNT] = {};  // the dust that flashes the brightest now
  g3::VertexBuffer dustBuffer_ = {};
};

}  // namespace demo3d

#endif
