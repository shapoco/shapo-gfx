#ifndef GRASSLAND3D_FLORA_HPP
#define GRASSLAND3D_FLORA_HPP

// Trees, rocks and flowers. Near trees and rocks are drawn as geometry (a
// bent trunk forking twice under a crown of loose triangles, large and sparse
// at the heart, small and dense towards the edge; rocks are icospheres
// roughened by noise with flat shading), the far ones as impostors:
// camera-facing cards with a picture of the model that Graphics3D draws into
// an off-screen surface at start-up (key color to ARGB4444). Flowers come in
// three levels of detail by their size on the screen: near the camera a
// flower is geometry (five six-cornered petals, white at the root, on a stem
// that is a thin triangle), farther out a card with a picture of that
// geometry seen from the side (and a line for a stem), and farthest a point;
// all of them tinted yellow to red, tilted their own way and leaning in the
// wind.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Flora {
 public:
  static constexpr int FLOWERS_3D_MAX = 28;      // flowers drawn as geometry
  static constexpr int FLOWER_CARDS_MAX = 160;   // as cards
  static constexpr int FLOWER_POINTS_MAX = 320;  // as points
  static constexpr int CARDS_MAX = FLOWER_CARDS_MAX + TREE_MAX + ROCK_MAX;
  static constexpr float TREE_3D_DIST = 36.0f;  // times the tree's scale
  static constexpr float ROCK_3D_DIST = 12.0f;  // times the rock's size
  static constexpr float FLOWER_RADIUS = 48.0f;

  // `arena` is working memory for the off-screen renderer that paints the
  // impostors (at least 64 KB)
  bool init(Pool &pool, void *arena, size_t arenaBytes);
  // Add everything around the camera to the current layer. `near3d` false
  // draws every tree and rock as an impostor and no flowers (the reflection
  // map).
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
  static constexpr int TREE_TRIS = 400;  // the loose triangles of a crown
  // The bark: a trunk of three rings of 6 (bent at the middle one), two limbs
  // of two rings of 5 from its top, each forking into two branches of a ring
  // of 4 closed to a tip
  static constexpr int TRUNK_SIDES = 5, LIMB_SIDES = 4, BRANCH_SIDES = 3;
  static constexpr int BARK_VERTS = 3 * TRUNK_SIDES + 2 * 2 * LIMB_SIDES + 4 * (BRANCH_SIDES + 1);
  static constexpr int BARK_TRIS = 2 * 2 * TRUNK_SIDES + 2 * 2 * LIMB_SIDES + 4 * BRANCH_SIDES;
  static constexpr int PETALS = 5, PETAL_VERTS = 6, PETAL_TRIS = 4;
  static constexpr int FLOWER_VERTS = PETALS * PETAL_VERTS + 3;  // the petals and the stem
  static constexpr int FLOWER_TRIS = PETALS * PETAL_TRIS + 1;
  struct TreeShape {
    float forkY;  // where the trunk splits
  };

  void buildTree(int kind);
  void putTree(g3::Graphics3D &r, const Tree &t) const;
  void putRock(g3::Graphics3D &r, const Rock &k) const;
  // The geometry of one flower into v (FLOWER_VERTS vertices): the head's
  // center, its normal and the two axes of its disc, the radius of the head,
  // the turn of the petals, the foot of the stem and the direction its
  // width lies along, and the colors (petal, root of the petals, stem)
  static void putFlower(g3::Vertex *v, const vec3f &head, const vec3f &n, const vec3f &a,
                        const vec3f &b, float s, float yaw0, const vec3f &foot, const vec3f &side,
                        const colorf &petal, const colorf &root, const colorf &stem);
  void paintImpostor(g3::Graphics3D &off, uint16_t *rgb, uint16_t *out, int w, int h,
                     float halfExtent, int what, int kind);
  void flushCards(g3::Graphics3D &r, const Card *cards, int count);

  g3::Vertex *rockVerts_ = nullptr;   // ROCK_VARIANTS x ROCK_TRIS x 3
  uint16_t *rockIdx_ = nullptr;       // ROCK_TRIS x 3
  g3::Vertex *treeVerts_ = nullptr;   // TREE_KINDS x TREE_TRIS x 3 (the crowns)
  uint16_t *treeIdx_ = nullptr;       // TREE_TRIS x 3
  g3::Vertex *barkVerts_ = nullptr;   // TREE_KINDS x BARK_VERTS (the trunks and branches)
  uint16_t *barkIdx_ = nullptr;       // BARK_TRIS x 3, the same for every kind
  TreeShape treeShapes_[TREE_KINDS] = {};
  g3::Vertex *cardVerts_ = nullptr;   // CARDS_MAX x 4
  Card *cards_ = nullptr;             // CARDS_MAX, the cards of the frame being built
  uint16_t *cardIdx_ = nullptr;       // CARDS_MAX x 6
  g3::Vertex *flowerVerts_ = nullptr; // FLOWERS_3D_MAX x FLOWER_VERTS
  uint16_t *flowerIdx_ = nullptr;     // FLOWERS_3D_MAX x FLOWER_TRIS x 3
  g3::Vertex *stemVerts_ = nullptr;   // FLOWER_CARDS_MAX x 2
  uint16_t *stemIdx_ = nullptr;       // FLOWER_CARDS_MAX x 2
  g3::Vertex *pointVerts_ = nullptr;  // FLOWER_POINTS_MAX
  uint16_t *pointIdx_ = nullptr;      // FLOWER_POINTS_MAX
  uint8_t *pointSize_ = nullptr;      // FLOWER_POINTS_MAX, pixels
  uint16_t *treeTex_[TREE_KINDS] = {};  // TREE_TEX x TREE_TEX ARGB4444
  uint16_t *rockTex_ = nullptr;       // 32 x 32 ARGB4444
  uint16_t *flowerTex_ = nullptr;     // 32 x 32 ARGB4444
  g3::Texture treeTexture_[TREE_KINDS] = {}, rockTexture_ = {}, flowerTexture_ = {};
  g3::Material treeMat_[TREE_KINDS] = {}, rockMat_ = {}, flowerMat_ = {};
  float tree3d_ = TREE_3D_DIST;
};

}  // namespace grassland3d

#endif
