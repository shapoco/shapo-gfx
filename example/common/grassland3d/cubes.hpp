#ifndef GRASSLAND3D_CUBES_HPP
#define GRASSLAND3D_CUBES_HPP

// The object in the sky: eight mirror cubes, each 88 m across, in a 2 x 2 x 2
// block 200 m up that turns slowly while one cube at a time rolls a quarter
// turn. Their environment map
// is the world itself: at start-up the scene (without the cubes) is drawn
// from the block's center into the six faces of a cube map, and every frame
// the sphere map the renderer samples (a view-space map: the reflection
// vector's x and y pick the texel) is refilled from it for the current
// camera, so the reflections stay put while the camera turns. The faces that
// reflect the sun into the camera are reported for the lens flare.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Cubes {
 public:
  static constexpr int FACE_N = 128;   // cube map face
  static constexpr int SPHERE_N = 128; // sphere map (the cubes fill the screen)
  static constexpr int FLARES_MAX = 8;
  // A face is a grid of up to DIVS_MAX x DIVS_MAX quads when near: the
  // environment map's coordinates are interpolated linearly between the
  // vertices, which a face that fills the screen cannot hide
  static constexpr int DIVS_MAX = 6;
  static constexpr int FACE_VERTS = (DIVS_MAX + 1) * (DIVS_MAX + 1);
  static constexpr int FACE_IDX = DIVS_MAX * DIVS_MAX * 6;
  static constexpr int FACES_MAX = 8 * 3;  // at most three faces of a cube show

  struct Flare {
    float sx, sy;      // screen position
    float intensity;   // 0..1
  };

  bool init(Pool &pool);
  // Draw the six faces of the cube map with `build(renderer, frame)` for the
  // scene; `arena` is working memory for the off-screen renderer
  template <typename Build>
  void renderCubeMap(void *arena, size_t arenaBytes, const Frame &base, Build build) {
    g3::Graphics3D off;
    off.init(FACE_N, FACE_N, arena, arenaBytes);
    if (!off.isInitialized()) return;
    Frame f = base;
    f.width = f.height = FACE_N;
    for (int face = 0; face < 6; face++) {
      f.cam.setBasis(CUBES_CENTER, faceForward(face), faceUp(face), PI / 2, 1.0f);
      off.setClearColor(f.hazeColor);
      off.beginScene();
      f.cam.apply(off);
      build(off, f);
      off.endScene();
      off.beginRender();
      off.render(0, 0, FACE_N, FACE_N, faceSurface(face), 0, 0);
      off.endRender();
    }
    off.deinit();
    // Softened a little, as a brushed surface reflects: the faces fill the
    // screen when near, and the texels of the map would show as steps along
    // the horizon and the clouds
    for (int face = 0; face < 6; face++) blurFace(faces_[face], (uint16_t *)arena);
  }
  void update(const Frame &f);
  // Refill sphere map `slot` (0 or 1) for the camera of f: the other slot's
  // map, which the previous frame used, with every other row redone. Call
  // before build() of the same slot; the other slot may be read meanwhile.
  void updateSphereMap(const Frame &f, int slot = 0);
  void build(g3::Graphics3D &r, const Frame &f, int slot = 0);
  // The sun's image in the faces turned towards the camera, as screen
  // positions
  int sunFlares(const Frame &f, Flare *out, int max) const;
  // Does the ray from `from` along the unit `dir` hit a cube within tMax
  // of `from`? Cube `skip` (if any) is left out.
  bool occludes(const vec3f &from, const vec3f &dir, float tMax = 1e30f, int skip = -1) const;
  // The maps, for inspection (RGB565_SWAPPED, FACE_N x FACE_N and
  // SPHERE_N x SPHERE_N)
  const uint16_t *cubeMapFace(int face) const { return faces_[face]; }
  const uint16_t *sphereMap(int slot = 0) const { return sphere_[slot]; }

 private:
  static vec3f faceForward(int face);
  static vec3f faceUp(int face);
  g2::Surface faceSurface(int face) const {
    return {g2::PixelFormat::RGB565_SWAPPED, FACE_N, FACE_N, FACE_N * 2, faces_[face]};
  }
  uint16_t lookup(const vec3f &dir) const;
  static void blurFace(uint16_t *face, uint16_t *scratch);
  mat4f cubeMatrix(int i) const;

  uint16_t *faces_[6] = {};
  g3::Vertex *verts_ = nullptr;  // FACES_MAX x FACE_VERTS, the faces of a frame
  uint16_t *idx_ = nullptr;      // FACES_MAX x FACE_IDX
  // The sphere map in two slots: a frame's renderer reads one while the
  // next frame's is filled (the records point at the texture)
  uint16_t *sphere_[2] = {};
  g3::Texture sphereTex_[2] = {};
  g3::Material mat_[2] = {};
  float t_ = 0;
  // Group rotation and the quarter turn in progress
  mat4f group_ = mat4f::identity();
  int sphereRow_ = 0;   // the sphere map is refilled every other row per frame
  int sphereSlot_ = 0;  // the slot updateSphereMap() filled last
  int turning_ = -1;
  float turnAngle_ = 0;
  int turnAxis_ = 0;
  mat4f turned_[8];  // accumulated quarter turns of each cube
};

}  // namespace grassland3d

#endif
