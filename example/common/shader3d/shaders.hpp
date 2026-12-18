#ifndef SHADER3D_SHADERS_HPP
#define SHADER3D_SHADERS_HPP

// The shaders of the sample (Material::shader, needs SHAPOGFX3D_SHADER=1).
//
// They share one vertex shader, which sends the normal to the span shader in
// place of a color and can blow the model up. From the depth of a pixel the
// span shader knows the point of the model it shows, so the materials are
// solid: a pattern is a function of the point (Field::at() is the noise most
// of them are made of), not a picture wrapped around the mesh, and has no
// seams. Grass and scales, which have a direction on the surface, ask the
// formula of the model (models.hpp).

#include "common.hpp"
#include "models.hpp"

namespace shader3d {

enum class ShaderId : uint8_t {
  NONE,
  WATER,
  ICE,
  ROCK,
  METAL,
  GRASS,
  SCALES,
  LAVA,
  TOON,
  WOOD,
};
constexpr int SHADER_COUNT = 10;
const char *shaderName(ShaderId id);

// Smooth noise in space, with its slope
class Field {
 public:
  static constexpr int N = 16;
  bool init(Pool &pool);
  // About -1..1 at p, repeating every N; the slope goes to `slope`
  float at(const vec3f &p, vec3f &slope) const;
  float at(const vec3f &p) const {
    vec3f ignored;
    return at(p, ignored);
  }
  // Noise of flat facets with sharp edges between them, for broken surfaces:
  // the slope is the same all over a facet
  float facetsAt(const vec3f &p, vec3f &slope) const;
  // Along a line only, -1..1 and linear between the integers; t >= 0
  float lineAt(float t) const {
    const int i = (int)t;
    const int a = v_[i & (N * N * N - 1)], b = v_[(i + 1) & (N * N * N - 1)];
    return (a + (b - a) * (t - i)) * (1.0f / 127);
  }

 private:
  int8_t *v_ = nullptr;
};

// What the shaders know of the frame (Shader::user)
struct Uniforms {
  const Field *field = nullptr;
  const uint8_t *blades = nullptr;  // the height map of the grass, BLADES_N square
  const float *cosine = nullptr;    // of 0..255 / 256 turns
  Backdrop backdrop;
  int originX = 0, originY = 0;  // of the 3D picture on the screen, pixels
  float time = 0;
  // The camera: at `eye` in front of the model, looking at its center
  float eye = 0, focal = 0, invFocal = 0, centerX = 0, centerY = 0;
  float invDepth0 = 0, invDepthZ = 0;  // 1 / depth = invDepth0 - invDepthZ * SpanArgs::z
  vec3f axis[3] = {};                  // the axes of the model, in view space
  vec3f axisZ = {};                    // towards the viewer, in model space
  vec3f light = {};                    // towards the light, in model space
  g3::scalar grow = 0;                 // how far the mesh is blown up (in the vertex shader's numbers)

  vec3f toModel(const vec3f &v) const { return {dot(axis[0], v), dot(axis[1], v), dot(axis[2], v)}; }
  vec3f toView(const vec3f &m) const { return axis[0] * m.x + axis[1] * m.y + axis[2] * m.z; }
};

class Shaders {
 public:
  static constexpr int LOG2_BLADES = 7, BLADES_N = 1 << LOG2_BLADES;

  bool init(Pool &pool);
  // Camera of the 3D picture of width x height pixels
  void setCamera(int width, int height, float eye, float focal, float zNear, float zFar);
  void setBackdrop(const Backdrop &b, int originX, int originY);
  // The turn of the model (rotation only) and the way the light travels,
  // in view space
  void setPose(const g3::mat4f &turn, const vec3f &lightDir);
  void setTime(float t) { uniforms_.time = t; }

  // Add the model in this shader to the scene; the current matrix holds the
  // camera and the turn
  void put(g3::Graphics3D &r, const Models &models, ShaderId id);

 private:
  Field field_;
  Uniforms uniforms_, outline_;
  g3::Shader shader_, outlineShader_;
  g3::Material mat_, outlineMat_;
};

}  // namespace shader3d

#endif
