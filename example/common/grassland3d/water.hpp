#ifndef GRASSLAND3D_WATER_HPP
#define GRASSLAND3D_WATER_HPP

// The lakes: the hollows of the hills under the water level. The surface is
// a plate at that height drawn into the 3D scene (the terrain mesh is cut at
// the plane, so the plate meets the ground along the mesh's shoreline, and
// what stands in the water -- rocks -- is sorted against it span by
// span and sinks). A span shader paints it:
//
// - Waves: the slope of the surface is the sum of sines of 16 lengths from
//   0.2 to 20 m, each travelling its own way at the speed of a wave of its
//   length, so the pattern never repeats. A row of the screen shows the 8
//   that are neither too fine for it nor too coarse to matter. The camera
//   never rolls: along a row the point of the surface moves evenly, so the
//   phase of a wave is a linear function of the column. The long waves bend
//   the crests of the short ones, and patches of wind drift over it all.
// - Color: a ramp by the elevation the surface reflects (the row's, rocked
//   by the slope), the sky mirrored in it mixed with the water's own color by
//   a Fresnel-like share; one ramp per step of the haze.
// - Land: the hills and trees beyond the water, as silhouettes: per 8
//   columns the row down to which their mirror image reaches.
// - The sun: bright where the slope is near the one that mirrors it.
// - Shallows: the ramp of sand under water shines through by the depth, from
//   a map of it, and the waves calm down.
//
// The slopes are evaluated every 8 pixels, linear in between. (Custom
// shaders are an option of the library, SHAPOGFX3D_SHADER, which the demo
// needs.)

#include "common.hpp"
#include "world.hpp"

// How much of it: 0 waves, 1 + reflected land, 2 + the sun's glitter
#ifndef GRASSLAND3D_WATER_DETAIL
#define GRASSLAND3D_WATER_DETAIL 2
#endif

namespace grassland3d {

class Water {
 public:
  bool init(Pool &pool, int width, int height, const Frame &f);
  // The surface of this frame into slot `slot` (0 or 1); a scene with the
  // plate of the other slot may be rendered meanwhile. `sun` (0..1): how
  // much of the sun reaches the surface.
  void update(const Frame &f, const World &world, float sun, int slot = 0);
  // Add the plate to the current layer, as updated in slot `slot`
  void build(g3::Graphics3D &r, const Frame &f, int slot = 0);
  // The color of calm deep water seen at an elevation (radians) below the
  // horizon, without the haze
  static colorf surfaceColor(float el);
  // The screen position of the sun's image in the surface, when it lies on
  // water in view of the camera (the lens flare goes there); the strength
  // of the reflection at that angle in `strength`
  bool sunImage(const Frame &f, float &sx, float &sy, float &strength) const;

 private:
  static constexpr int SEG = 16;  // sectors of the plate
  static constexpr int RINGS = 8;
  static constexpr int WAVES = 16, ACTIVE = 8;
  static constexpr int RAMP = 512;    // steps of elevation, 0 to 90 degrees
  static constexpr int HAZES = 48;  // steps fine enough not to show as lines
  static constexpr int CELL = 8;      // columns per cell of silhouettes, wind and depth
  static constexpr int MAP_N = 256;   // the depth map, MAP_CELL meters per texel
  static constexpr float MAP_CELL = 4.0f;

  struct Wave {
    float kx, kz;  // cycles per meter
    float speed;   // cycles per second
    float dx, dz;  // the unit direction
  };
  // What a row of the screen shares
  struct Row {
    uint32_t phase[ACTIVE], step[ACTIVE];  // at column 0 and per column, 2^32 = a cycle
    uint8_t wave[ACTIVE], weight[ACTIVE];  // coarsest last; weight in 1/16
    uint8_t count;
    bool water, land;          // any water; near enough to mirror land
    int16_t calm;              // 0..256: how well the row resolves the wind's patches
    uint32_t windU, windV, windDu, windDv;  // wind map at column 0, per cell; 2^32 = the map
    uint32_t mapU, mapV, mapDu, mapDv;      // depth map likewise
    int32_t base;              // place on the ramp, 24.8
    int32_t sunSide, sunSideStep, sunAlong;  // the slope that mirrors the sun; sideways in 24.8
    const uint16_t *deep, *shallow;         // the ramps of the row's haze
  };
  struct Slot {
    const Water *water;
    Row *rows;                        // height
    uint32_t table[WAVES][256];       // a wave's slope along the view << 16 + sideways, by phase
    // Silhouettes by cell, in 1/16 rows: of the land beyond the near shore
    // (which is at row `shore`), of the land beyond the water behind that,
    // and of the trees
    int16_t *hill[2], *tree, *shore;
    uint16_t *hillColor[2], *treeColor;
    uint16_t sunColor;
    int sunGain;           // 0..32
    int32_t rowsPerSlope;  // the rows (1/16) the mirrored ray moves by a slope, 20.12 per 1/16 slope unit
    uint8_t *lit;          // the light on the bottom, 0..255, on a coarse grid of the screen
  };
  struct Knot;

  static void shade(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);
  void updateRows(const Frame &f, Slot &s, int firstRow, int endRow);
  void updateLand(const Frame &f, const World &world, Slot &s, int &firstRow, int &endRow);
  // The depth map as it is sampled: meters under the water level
  float depthAt(float x, float z) const;

  int width_ = 0, height_ = 0, cells_ = 0;
  bool inView_ = false;  // any water in the frame last updated
  Wave waves_[WAVES];
  float phase_[WAVES] = {};          // by time, cycles
  float profile_[256];               // the slope of a wave over its cycle
  uint8_t glint_[256];               // brightness by the squared distance from the sun's slope
  uint8_t fresnel_[RAMP];            // the mirrored share, 0..32
  uint8_t *wind_ = nullptr;          // 64 x 64
  uint8_t *depth_ = nullptr;         // MAP_N x MAP_N: (depth + 0.5 m) x 100
  uint16_t deepColor_ = 0;           // the water's own color, RGB565
  uint16_t *ramps_ = nullptr;        // 3 x HAZES x RAMP: deep, shallow (RGB565), deep (RGB565_SWAPPED)
  Slot slots_[2] = {};
  g3::Shader shader_[2] = {};
  g3::Material mat_[2] = {};
  g3::Vertex *plateVerts_ = nullptr;  // 1 + RINGS x SEG
  uint16_t *plateIdx_ = nullptr;      // SEG x 3 + (RINGS - 1) x SEG x 6
};

}  // namespace grassland3d

#endif
