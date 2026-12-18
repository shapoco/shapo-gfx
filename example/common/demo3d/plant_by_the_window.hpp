#ifndef DEMO3D_PLANT_BY_THE_WINDOW_HPP
#define DEMO3D_PLANT_BY_THE_WINDOW_HPP

// "Plant by the window": an umbrella plant in a terracotta pot on the sill of
// a white wooden window, between lace curtains that a breeze moves; the
// garden beyond is out of focus, and drops of water glitter on the leaves.
// The camera pans slowly.
//
// The meshes and textures are constant data (model/plant_by_the_window.hpp,
// generated from assets/3d/plant_by_the_window/). What a picture would be
// large for is painted by span shaders instead:
//
//   garden   64 x 32 texels enlarged smoothly, with a dither
//   sill     the sun and the shadows of the frame, the pot and the leaves,
//            by formula from the place on the sill
//   pot      the clay's texture by coordinates sent as colors, which makes
//            its triangles no larger than plain shaded ones
//   drops    added over the leaf on billboards: a glass ball, its ring, the
//            sun's image and the light gathered opposite
//   lace     the density of the cloth: its pattern from an array of 4 bits
//            a texel (the smaller of three sizes the farther it hangs), its
//            pleats from a table
//
// Vertex shaders move the curtains and light the pot and the leaves (green
// from a ramp by the light of both sides of a leaf, and a gloss). The midribs
// are lines, the glints of the drops stars over everything; the breeze is
// 1/f noise.

#include "scene.hpp"

namespace demo3d {

class PlantByTheWindow : public Scene {
 public:
  static constexpr int UMBRELLA_MAX = 8, DUST_COUNT = 24, GLINT_MAX = 12, MIDRIB_SHADES = 16;

  // Where a group of leaves shades the sill: 1 - d^2 * invR2, squared
  // (in the shaders' numbers)
  struct Blob {
    scalar x, z, invR2;
  };
  // What the shaders know of the frame (Shader::user)
  struct Uniforms {
    float time = 0;
    // For the vertex shaders, in their numbers (float, or fixed point where
    // the library's vertex stage is)
    scalar vsTime = 0;
    scalar gust = 0;      // the strength of the breeze, 0..1
    vec3s sun = {};       // towards the sun, view space
    vec3s window = {};    // towards the window, the same
    vec3s up = {};
    vec3s tint = {};      // the color of the next plain primitive
    scalar leafTone = 0;  // the next leaflet's own shade, added
    scalar glint = 0;     // the next glint: its size in the view's units
    vec3s dropAt = {};    // the next drop billboard: its middle (model space)
    scalar dropSize = 0;  // and its radius in the view's units
    scalar potX = 0, potZ = 0;
    Blob blobs[UMBRELLA_MAX] = {};
    int blobCount = 0;
    const g2::Texture *clay = nullptr;
    uint32_t leafRamp[64] = {};          // 0xRRGGBB by the light on a leaf
    uint16_t pleats[256] = {};           // across the curtain's pleats: how dense
                                         // the cloth looks << 8 | how light
    uint32_t laceColors[32] = {};        // the cloth by its light, as
                                         // 0x07e0f81f & (rgb565 << 16 | rgb565)
    int8_t sine[256] = {};               // of 0..255 / 256 turns, times 127
  };

  const char *name() const override { return "plant by the window"; }
  void start(int width, int height, int take) override;
  void build(g3::Graphics3D &r, float t) override;

 private:
  void putGarden(g3::Graphics3D &r);
  void putPlant(g3::Graphics3D &r);
  void putDust(g3::Graphics3D &r);
  void putGlints(g3::Graphics3D &r);

  // A glint to be put: where (world space), and how bright, 0..1
  struct Glint {
    vec3f at;
    float bright;
  };

  int width_ = 0, height_ = 0, take_ = 0;
  vec3f eye_ = {};
  Uniforms u_;
  g3::Shader gardenShader_ = {}, sillShader_ = {}, clayShader_ = {}, leafShader_ = {}, laceShader_ = {};
  g3::Shader dropShader_ = {};
  g3::Shader tintShader_ = {}, glintShader_ = {};
  g3::Material gardenMat_ = {}, sillMat_ = {}, clayMat_ = {}, leafMat_ = {}, laceMat_ = {};
  g3::Material spotMat_ = {}, glintMat_ = {}, dropMat_ = {}, dustMat_ = {};
  g3::Material midribMats_[MIDRIB_SHADES] = {};
  Glint glints_[GLINT_MAX] = {};
  int glintCount_ = 0;
  g3::Vertex dust_[DUST_COUNT] = {};
  g3::VertexBuffer dustBuffer_ = {};
};

}  // namespace demo3d

#endif
