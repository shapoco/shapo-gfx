#ifndef GRASSLAND3D_FLORA_HPP
#define GRASSLAND3D_FLORA_HPP

// Trees, rocks and flowers. Near trees and rocks are drawn as geometry (a
// trunk forking into limbs under a crown of loose triangles, large and sparse
// at the heart, small and dense towards the edge; rocks are icospheres
// roughened by noise with flat shading), the far ones as impostors: camera-facing cards with a picture of the model that
// Graphics3D draws into an off-screen surface at start-up (key color to
// ARGB4444). Flowers are small cards tinted yellow to red by the vertex
// color, each tilted its own way on a stem.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Flora {
 public:
  static constexpr int FLOWERS_MAX = 150;
  static constexpr int CARDS_MAX = FLOWERS_MAX + TREE_MAX + ROCK_MAX;
  static constexpr float TREE_3D_DIST = 36.0f;  // times the tree's scale
  static constexpr float ROCK_3D_DIST = 12.0f;  // times the rock's size
  static constexpr float FLOWER_RADIUS = 20.0f;

  // `arena` is working memory for the off-screen renderer that paints the
  // impostors (at least 64 KB)
  bool init(Pool &pool, void *arena, size_t arenaBytes);
  // Add everything around the camera to the current layer. `near3d` false
  // draws every tree and rock as an impostor (the reflection map).
  void build(g3::Graphics3D &r, const Frame &f, const World &w, bool near3d);
  void setTree3dDistance(float d) { tree3d_ = d; }
  float tree3dDistance() const { return tree3d_; }

 private:
  struct Card {
    vec3f base;       // bottom center
    vec3f ax, ay;     // half width and full height, as vectors
    vec3f nrm;
    const g3::Material *mat;
    g2::Color color;
  };
  static constexpr int ROCK_TRIS = 80;
  static constexpr int TREE_KINDS = 2;
  static constexpr int LIMBS = 4;
  static constexpr int TREE_TRIS = 400;  // the loose triangles of a crown
  struct Limb {
    float yaw, tilt, len;
  };
  struct TreeShape {
    float forkY;  // where the trunk splits
    Limb limbs[LIMBS];
  };

  void buildTree(int kind);
  void putTree(g3::Graphics3D &r, const Tree &t) const;
  void putRock(g3::Graphics3D &r, const Rock &k) const;
  void paintImpostor(g3::Graphics3D &off, uint16_t *rgb, uint16_t *out, int w, int h,
                     float halfExtent, bool tree, int kind);
  void flushCards(g3::Graphics3D &r, const Card *cards, int count);

  g3::Vertex *rockVerts_ = nullptr;   // ROCK_VARIANTS x ROCK_TRIS x 3
  uint16_t *rockIdx_ = nullptr;       // ROCK_TRIS x 3
  g3::Vertex *treeVerts_ = nullptr;   // TREE_KINDS x TREE_TRIS x 3 (the crowns)
  uint16_t *treeIdx_ = nullptr;       // TREE_TRIS x 3
  TreeShape treeShapes_[TREE_KINDS] = {};
  g3::Vertex *cardVerts_ = nullptr;   // CARDS_MAX x 4
  Card *cards_ = nullptr;             // CARDS_MAX, the cards of the frame being built
  uint16_t *cardIdx_ = nullptr;       // CARDS_MAX x 6
  g3::Vertex *stemVerts_ = nullptr;   // FLOWERS_MAX x 2
  uint16_t *stemIdx_ = nullptr;       // FLOWERS_MAX x 2
  uint16_t *treeTex_[TREE_KINDS] = {};  // TREE_TEX x TREE_TEX ARGB4444
  uint16_t *rockTex_ = nullptr;       // 32 x 32 ARGB4444
  uint16_t *flowerTex_ = nullptr;     // 32 x 32 ARGB4444
  g3::Texture treeTexture_[TREE_KINDS] = {}, rockTexture_ = {}, flowerTexture_ = {};
  g3::Material treeMat_[TREE_KINDS] = {}, rockMat_ = {}, flowerMat_ = {};
  float tree3d_ = TREE_3D_DIST;
};

}  // namespace grassland3d

#endif
