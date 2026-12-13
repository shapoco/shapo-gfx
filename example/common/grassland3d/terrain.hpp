#ifndef GRASSLAND3D_TERRAIN_HPP
#define GRASSLAND3D_TERRAIN_HPP

// The ground: four nested rings of grid cells around the camera (0.5 m
// cells to 8 m, 2 m cells to 32 m, 8 m cells to 128 m, 32 m cells to 512 m).
// The rings snap to the grid of the next coarser ring, and the vertices on a
// ring's outer edge take the height the coarser ring interpolates there, so
// the rings meet without cracks. The inner rings are textured; the outer two
// get lighting, cloud shadows and distance haze from a vertex shader and no
// texture, which the renderer fills three times faster than a textured span.
// The mesh is cut at the water level: cells under water are left out and the
// triangles the shore crosses are clipped to the plane, so the water's plate
// (Water) meets the ground along the mesh's own shoreline and never has to be
// sorted against ground that dips under it. The shores are sand
// (World::sandiness): texel by texel in the textured rings, where the
// triangles with sand have a span shader of their own, by vertex elsewhere.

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
  // Add the rings around the camera of f to the current layer
  void build(g3::Graphics3D &r, const Frame &f);
  // The height of the mesh (bilinear in the finest ring holding the point,
  // the noise outside the rings), valid after build()
  float heightAt(float x, float z) const override;

  static constexpr int RINGS = 4;
  static constexpr int CELLS = 16;          // cells per side of a ring
  static constexpr int VERTS = CELLS + 1;   // vertices per side
  static constexpr int EXTRA = 512;         // vertices a ring's shoreline may add
  static constexpr int RING_VERTS = VERTS * VERTS + EXTRA;

  // The ground texture (64 x 64 RGB565_SWAPPED) in TINT_LEVELS shades of the
  // cloud shadow, from none to full: a span shader draws each piece of the
  // textured rings with the texture of its shade, which keeps the
  // rasterizer's copy path, where a tinted material would cost it the
  // unpacking and the color multiply of the general loop on every pixel
  static constexpr int TINT_LEVELS = 16;
  // The sand of the beaches likewise, in fewer shades, each from dry to wet
  static constexpr int SAND_SHADES = 8, SAND_WETS = 4;
  struct GroundShades {
    g3::Texture texture[TINT_LEVELS];
    const uint16_t *sand[SAND_SHADES][SAND_WETS];
    const uint8_t *turf;  // per texel: the sandiness up to which it is grass
    int32_t perRed;  // shades per step of the tint's red (0..255), 16.16
  };

 private:
  void buildRing(g3::Graphics3D &r, const Frame &f, int level);

  g3::Vertex *verts_ = nullptr;   // RINGS x RING_VERTS: the grid, then the shoreline's
  float ringCx_[RINGS] = {}, ringCz_[RINGS] = {};  // center the ring's heights were built for
  bool ringBuilt_[RINGS] = {};
  static constexpr int INDICES = CELLS * CELLS * 15;
  uint16_t *indices_ = nullptr;   // INDICES (two triangles per cell, more where one is cut)
  float *inView_ = nullptr;       // VERTS x VERTS, 1 where the vertex is in view
  uint8_t sand_[RINGS][VERTS * VERTS] = {};  // the sandiness of the grid's vertices, 0..255
  uint16_t *groundTex_[TINT_LEVELS] = {};
  uint8_t *turf_ = nullptr;
  GroundShades shades_ = {};
  g3::Shader nearShader_ = {}, beachShader_ = {}, farShader_ = {};  // of the textured and the coarse rings
  g3::Material nearMat_ = {}, beachMat_ = {}, farMat_ = {};
  g3::Material openMat_ = {}, shadowMat_ = {};  // of the textured rings off the shadow's edge
  g2::Color fullShadow_ = 0;  // the tint of a vertex under full cover
};

}  // namespace grassland3d

#endif
