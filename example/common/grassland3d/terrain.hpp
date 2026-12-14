#ifndef GRASSLAND3D_TERRAIN_HPP
#define GRASSLAND3D_TERRAIN_HPP

// The ground: four nested rings of grid cells around the camera (0.5 m
// cells to 8 m, 2 m cells to 32 m, 8 m cells to 128 m, 32 m cells to 512 m).
// The rings snap to the grid of the next coarser ring, and the vertices on a
// ring's outer edge take the height the coarser ring interpolates there, so
// the rings meet without cracks. All of them are drawn with the grass' span
// shader (grass.hpp), whose vertex colors are set here every frame.
// The mesh is cut at the water level: cells under water are left out and the
// triangles the shore crosses are clipped to the plane, so the water's plate
// (Water) meets the ground along the mesh's own shoreline and never has to be
// sorted against ground that dips under it.

#include "common.hpp"
#include "grass.hpp"
#include "world.hpp"

// Cells per side of a ring of the terrain: 16, or 8 for a mesh of a quarter of
// the triangles that covers the same ground, for small screens on slow devices
#ifndef GRASSLAND3D_TERRAIN_CELLS
#define GRASSLAND3D_TERRAIN_CELLS 16
#endif

namespace grassland3d {

class Terrain : public HeightField {
 public:
  bool init(Pool &pool);
  // Add the rings around the camera of f to the current layer, drawn with
  // the material of the grass (Grass::material())
  void build(g3::Graphics3D &r, const Frame &f, const g3::Material &grass);
  // The height of the mesh (bilinear in the finest ring holding the point,
  // the noise outside the rings), valid after build()
  float heightAt(float x, float z) const override;

  static constexpr int RINGS = 4;
  static constexpr int CELLS = GRASSLAND3D_TERRAIN_CELLS;          // cells per side of a ring
  static constexpr int VERTS = CELLS + 1;   // vertices per side
  static constexpr int EXTRA = 512;         // vertices a ring's shoreline may add
  static constexpr int RING_VERTS = VERTS * VERTS + EXTRA;

 private:
  void buildRing(g3::Graphics3D &r, const Frame &f, const g3::Material &grass, int level);

  g3::Vertex *verts_ = nullptr;   // RINGS x RING_VERTS: the grid, then the shoreline's
  float ringCx_[RINGS] = {}, ringCz_[RINGS] = {};  // center the ring's heights were built for
  bool ringBuilt_[RINGS] = {};
  static constexpr int INDICES = CELLS * CELLS * 15;
  uint16_t *indices_ = nullptr;   // INDICES (two triangles per cell, more where one is cut)
  uint8_t *flags_ = nullptr;     // VERTS x VERTS, flags: outside of what, its color is this frame's
  uint8_t sand_[RINGS][VERTS * VERTS] = {};  // the sandiness of the grid's vertices, 0..255
};

}  // namespace grassland3d

#endif
