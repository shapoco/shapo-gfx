#ifndef GRASSLAND3D_WATER_HPP
#define GRASSLAND3D_WATER_HPP

// The lakes: the hollows of the hills under the water level. The surface is
// a plate at that height drawn into the 3D scene (the terrain mesh is cut at
// the plane, so the plate meets the ground along the mesh's shoreline, and
// what stands in the water -- rocks, tufts -- is sorted against it span by
// span and sinks). Its span shader paints it one color per row: the sky
// mirrored in the surface (the row's elevation reflected), mixed with the
// water's own color by a Fresnel-like share that grows as the view gets
// steeper, and hazed by the distance to the surface. Two waves travelling
// over the surface rock that gradient up and down: a row shows the color of
// the row a few above or below, by the wave height at the point of the
// surface under the row's center, so the gradient shimmers with no pattern
// of its own. Nothing else is reflected. (Custom shaders are an option of the
// library, SHAPOGFX3D_SHADER; without it the water has one plain color. The
// cubes' environment map traces the lakes itself, see envmap.hpp.)

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Water {
 public:
  bool init(Pool &pool, int width, int height);
  // The row colors into slot `slot` (0 or 1): the gradient hangs on the
  // camera alone, which moves little from one frame to the next, so every
  // call does every other row of it; the waves are stepped on every row.
  // A scene with the plate of the other slot may be rendered meanwhile.
  void update(const Frame &f, int slot = 0);
  // Add the plate to the current layer, in the colors of slot `slot`
  void build(g3::Graphics3D &r, const Frame &f, int slot = 0);
  // The screen position of the sun's image in the surface, when it lies on
  // water in view of the camera (the lens flare goes there); the strength
  // of the reflection at that angle in `strength`
  bool sunImage(const Frame &f, float &sx, float &sy, float &strength) const;

 private:
  static constexpr int SEG = 16;  // sectors of the plate
  static constexpr int RINGS = 8;
  int width_ = 0, height_ = 0;
  uint16_t *rowBase_ = nullptr;   // height: the gradient, RGB565_SWAPPED
  uint16_t *rowColor_[2] = {};    // height each: a frame's colors by slot, the gradient rocked by the waves
  int32_t *rowPhase1_ = nullptr;  // height: the waves' phases at the row's center, 16.16 cycles,
  int32_t *rowPhase2_ = nullptr;  // without the time
  uint8_t *rowAmp_ = nullptr;     // height: 0 = the row is no water
  uint32_t calls_ = 0;
  g3::Shader shader_[2] = {};  // by slot: shadeRows() with the slot's row colors
  g3::Material mat_[2] = {};
  int8_t sin8_[256];
  g3::Vertex *plateVerts_ = nullptr;  // 1 + RINGS x SEG
  uint16_t *plateIdx_ = nullptr;      // SEG x 3 + (RINGS - 1) x SEG x 6
};

}  // namespace grassland3d

#endif
