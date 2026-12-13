#ifndef GRASSLAND3D_GRASS_HPP
#define GRASSLAND3D_GRASS_HPP

// The grass: the ground as fur. The span shader of the terrain follows the
// ray of each pixel from the top of the grass down to the mesh, layer by
// layer, until it meets a blade, as shell texturing does with a stack of
// meshes ("Instant Animated Grass", Habel et al. 2007, traces planes of
// grass in the same spirit). What it meets is a height map of blades, drawn
// at start-up; no picture is involved:
//
// - A row of the screen: the camera never rolls, so the way from one layer
//   to the next is nearly the same along it, and the march is a few integer
//   additions per layer. It starts a little above the layer where the pixel
//   before and the one over it ended. Two pixels share one march, staggered
//   like bricks in the distance.
// - The color by the height at which the blade is met (dark at the root,
//   light and yellowish at the tip), the blade's own tint and large patches.
// - Patches from deep green over bright to yellow green, and yellow green
//   towards the lakes. They and the height vary by noise, and the map is warped by noise, so its
//   tile does not show. Gusts of wind lean the blades by shearing the march.
// - The map has mip levels that keep the contrast of the blades.
// - Sand (World::sandiness) shows where the grass gives way to the beaches.
//
// The vertex color carries what the shader cannot know, see vertexColor().
// Needs SHAPOGFX3D_SHADER.

#include "common.hpp"
#include "world.hpp"

namespace grassland3d {

class Grass {
 public:
  bool init(Pool &pool, const Frame &f, int width, int renderContexts);
  // Take over the camera and the wind of the frame for slot `slot` (0 or 1);
  // a scene with the material of the other slot may be rendered meanwhile
  void update(const Frame &f, int slot);
  // The material of the ground in slot `slot`; vertices as by vertexColor()
  const g3::Material &material(int slot) const { return mat_[slot]; }
  // For a vertex of the ground at p with the unit normal n: red the light,
  // green the steepness at which the eye's ray meets the ground, blue the sand
  static g2::Color vertexColor(const Frame &f, const vec3f &p, const vec3f &n, float sand);
  // Where p lies among the patches of color: 0 deep green .. 1 yellow green
  static float patchAt(const Frame &f, const vec3f &p);
  // What ground of normal n looks like from afar, under `cover` (0..1) of
  // cloud shadow but without the haze: for what has to match it
  static colorf averageColor(const Frame &f, const vec3f &n, float cover, float sand, float patch);
  // Fewer layers when the frame rate asks for it (0..1)
  void setDetail(float d) { detail_ = clampf(d, 0.5f, 1.0f); }
  float detail() const { return detail_; }

 private:
  static float light(const Frame &f, const vec3f &n, float cover);  // 0..1
  static constexpr int LOG2N = 7, N = 1 << LOG2N, MIPS = 5;  // the map of blades
  static constexpr float TILE = 1.0f;                        // meters
  static constexpr int NOISE_N = 32;
  static constexpr int LIGHTS = 8, HAZES = 16;  // steps of the color ramps
  static constexpr int SHADES = 32;             // by height, from the root; the tip from 15 on
  static constexpr int RAMP = 8 * SHADES;       // tint (0..7) * SHADES + shade
  static constexpr int WETS = 4, GRAINS = 8, SANDS = WETS * GRAINS;  // from dry to wet

  struct Slot {
    const Grass *grass;
    vec3f eye;
    vec2f ahead, right;   // unit, level
    float sinPitch, cosPitch;
    float focal, cx, cy;  // pixels
    float invDepth0, invDepthZ;  // 1 / depth = invDepth0 - invDepthZ * z (z as SpanArgs::z)
    float invHaze;
    float waterLevel;
    vec2f windDir, windShift;
    float layersPerPixel;
    int layersMax;
  };

  void drawBlades(uint16_t *map) const;
  static void shade(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);
  // Two smooth noises at x, z (in cells), each 0..255: bits 0-7 and 16-23
  uint32_t noisesAt(float x, float z) const;
  int noiseAt(float x, float z) const;  // the first

  uint8_t *map_[MIPS] = {};     // height (5 bits) << 3 | tint
  uint32_t *noise_ = nullptr;   // NOISE_N x NOISE_N, two in each
  uint16_t *ramps_ = nullptr;   // LIGHTS x HAZES x RAMP, RGB565_SWAPPED
  uint16_t *sands_ = nullptr;   // LIGHTS x HAZES x SANDS
  uint8_t *hits_ = nullptr;     // per render context and pair of pixels: the layer met in the row above
  int hitsPerRow_ = 0;
  float detail_ = 1.0f;
  Slot slots_[2] = {};
  g3::Shader shader_[2] = {};
  g3::Material mat_[2] = {};
};

}  // namespace grassland3d

#endif
