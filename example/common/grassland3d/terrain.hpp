#ifndef GRASSLAND3D_TERRAIN_HPP
#define GRASSLAND3D_TERRAIN_HPP

// The ground: four nested rings of grid cells around the camera (0.5 m
// cells to 8 m, 2 m cells to 32 m, 8 m cells to 128 m, 32 m cells to 512 m).
// The rings snap to the grid of the next coarser ring, and the vertices on a
// ring's outer edge take the height the coarser ring interpolates there, so
// the rings meet without cracks. The inner rings are textured; the outer two
// are colored on the CPU (lighting, cloud shadows and distance haze baked
// into the vertex color), which the renderer fills three times faster than a
// textured span. The mesh is cut at the water level: cells under water are
// left out and the triangles the shore crosses are clipped to the plane, so
// the water's plate (Water) meets the ground along the mesh's own shoreline
// and never has to be sorted against ground that dips under it.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Terrain : public HeightField {
 public:
  // The shadow color: what the ground is multiplied by under full cloud cover
  // (Frame::shadowColor); the textures of the shaded ground are made here
  // `flatLight` is what the CPU lighting multiplies level ground by in the
  // open (Frame::shade of white, normal up, no distance), baked into the
  // texture so that the textured ground matches the lit rings around it;
  // `shadowColor` the tint under full cloud cover
  bool init(Pool &pool, const colorf &flatLight, const colorf &shadowColor);
  // Add the rings around the camera of f to the current layer. `textured`
  // false draws the inner ring like the others (for the reflection map).
  void build(g3::Graphics3D &r, const Frame &f, bool textured);
  // The height of the mesh (bilinear in the finest ring holding the point,
  // the noise outside the rings), valid after build()
  float heightAt(float x, float z) const override;

  static constexpr int RINGS = 4;
  static constexpr int CELLS = 16;          // cells per side of a ring
  static constexpr int VERTS = CELLS + 1;   // vertices per side
  static constexpr int EXTRA = 512;         // vertices a ring's shoreline may add
  static constexpr int RING_VERTS = VERTS * VERTS + EXTRA;

 private:
  void buildRing(g3::Graphics3D &r, const Frame &f, int level, bool textured);

  g3::Vertex *verts_ = nullptr;   // RINGS x RING_VERTS: the grid, then the shoreline's
  colorf *base_ = nullptr;        // RINGS x VERTS x VERTS, the ground color before lighting
  float ringCx_[RINGS] = {}, ringCz_[RINGS] = {};  // center the ring's heights were built for
  bool ringBuilt_[RINGS] = {};
  uint32_t frame_ = 0;
  uint16_t *indices_ = nullptr;   // CELLS x CELLS x 12 (a clipped cell may need four triangles)
  float *inView_ = nullptr;       // VERTS x VERTS, 1 where the vertex is in view
  // The ground texture (64 x 64 RGB565_SWAPPED) in TINT_LEVELS shades of the
  // cloud shadow, from none to full: the whole inner ring is under one
  // cover, and a white material with the texture of that shade keeps the
  // rasterizer's copy path, where a tinted material would cost it the
  // unpacking and the color multiply of the general loop on every pixel
  static constexpr int TINT_LEVELS = 16;
  uint16_t *groundTex_[TINT_LEVELS] = {};
  g3::Texture texGround_[TINT_LEVELS] = {};
  g3::Material matTex_[TINT_LEVELS] = {};
};

}  // namespace grassland3d

#endif
