#ifndef DEMO3D_SCENE_HPP
#define DEMO3D_SCENE_HPP

// A scene of demo3d: one of the pictures it shows in turn. A scene keeps its
// meshes and textures in constant data (flash on a device) and paints with
// custom shaders where a picture of a material would be large, so it needs
// no memory beyond its own members and the renderer's arena.

#include "common.hpp"

namespace demo3d {

class Scene {
 public:
  virtual ~Scene() = default;
  // For the display
  virtual const char *name() const = 0;
  // Called before the scene is shown, every time: `take` counts its showings,
  // for a scene with several camera moves
  virtual void start(int width, int height, int take) = 0;
  // Build the frame `t` seconds after start(): the projection, the camera and
  // beginScene() .. endScene(). The scene fills the whole screen or sets the
  // clear color.
  virtual void build(g3::Graphics3D &r, float t) = 0;
};

}  // namespace demo3d

#endif
