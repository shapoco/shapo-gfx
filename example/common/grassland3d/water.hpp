#ifndef GRASSLAND3D_WATER_HPP
#define GRASSLAND3D_WATER_HPP

// The lakes: the hollows of the hills under the water level. The surface is
// a plate at that height drawn into the 3D scene in a key color (the terrain
// mesh is cut at the plane, so the plate meets the ground along the mesh's
// shoreline, and what stands in the water -- rocks, tufts -- is sorted
// against it span by span and sinks); after the scene is rendered the rows
// are scanned and the key pixels painted with the water, one color per row:
// the sky mirrored in the surface (the row's elevation reflected), mixed
// with the water's own color by a Fresnel-like share that grows as the view
// gets steeper, and hazed by the distance to the surface. Two waves
// travelling over the surface rock that gradient up and down: a row shows
// the color of the row a few above or below, by the wave height at the
// point of the surface under the row's center, so the gradient shimmers
// with no pattern of its own. Nothing else is reflected. (The plate can
// also be drawn in a plain water color, for an off-screen view; the cubes'
// environment map traces the lakes itself, see envmap.hpp.)

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Water {
 public:
  static constexpr uint16_t KEY = 0x1FF8;  // magenta, RGB565 byte-swapped (0xF81F)

  bool init(Pool &pool, int width, int height);
  // The row colors into slot `slot` (0 or 1): the gradient hangs on the
  // camera alone, which moves little from one frame to the next, so every
  // call does every other row of it; the waves are stepped on every row.
  // fill() of the other slot may run meanwhile.
  void update(const Frame &f, int slot = 0);
  // Add the plate to the current layer: in the key color, or in a plain
  // water color
  void build(g3::Graphics3D &r, const Frame &f, bool keyed);
  // Paint the water of slot `slot` over the key pixels of the rendered rows
  // [bandY, bandY + dst.height) (RGB565_SWAPPED). Only the rows under the
  // horizon are scanned: the eye is always above the surface, so the plate
  // never rises over it.
  void fill(const g2::Surface &dst, int bandY, int slot = 0) const;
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
  int firstRow_[2] = {0, 0};  // by slot: the first row that can hold water (just above the horizon)
  int8_t sin8_[256];
  g3::Vertex *plateVerts_ = nullptr;  // 1 + RINGS x SEG
  uint16_t *plateIdx_ = nullptr;      // SEG x 3 + (RINGS - 1) x SEG x 6
};

}  // namespace grassland3d

#endif
