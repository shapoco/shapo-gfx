#ifndef GRASSLAND3D_CROWN_HPP
#define GRASSLAND3D_CROWN_HPP

// The crowns of the near trees and the shrubs. A crown is a heap of balls of
// leaves: a ray through it meets shells around each ball, the outer ones
// with a few leaves, the innermost closed. Tracing that for every pixel of
// every frame costs too much, so the crowns are traced into pictures that
// are shown for a while:
//
// - Each near tree has two pictures: one is shown while the other is traced
//   anew, some rows per frame, once the view of the tree has changed enough.
//   A still camera traces nothing.
// - A picture stands in the scene where it was traced, facing the eye it was
//   traced for, so it stays right while the camera moves on a little.
// - Its middle, where the leaves close, is drawn as a solid piece, so that
//   nothing is drawn behind it.
// - It holds brightness, not color: haze and cloud shadow go into a table of
//   colors per tree and frame.

#include "common.hpp"

namespace grassland3d {

class Crowns {
 public:
  static constexpr int KINDS = 2;
  bool init(Pool &pool);
  // Before the first put() of a frame that will be drawn from slot `slot`
  // (0 or 1); the frame of the other slot may be drawn meanwhile
  void begin(const Frame &f, int slot);
  // Put the crown of tree `id` around the point c (a shrub: the upper half,
  // standing on it), turned by yaw; its color is multiplied by tint, then
  // haze is added. False when there is no picture left for it. The first
  // picture of a tree is a coarse one unless `fine`.
  bool put(g3::Graphics3D &r, int id, int kind, bool shrub, const vec3f &c, float scale, float yaw,
           const colorf &tint, const colorf &haze, bool fine = false);
  // After the last put(): trace what is due of the next pictures
  void refresh();
  // All pictures become free: nothing that was put is drawn any more
  void reset();

 private:
  static constexpr int BALLS = 42, SHELLS = 4;
  static constexpr int LEAVES_N = 128;          // the map of leaves
  static constexpr int LOG2_MAX = 8, N_MAX = 1 << LOG2_MAX;  // the largest picture
  static constexpr int SLOTS = 10;
  static constexpr int LEVELS = 128;            // of brightness; 0 is transparent

  struct Ball {
    vec3f c;
    float r;
  };
  // What a picture is traced from, in units of a tree of scale 1
  struct View {
    int kind, log2n, rows;
    vec3f toEye, right, up;     // unit, world
    float front, half;          // the plane's distance before the center, half its side
    vec3f eye, o, du, dv, sun;  // turned into the crown's frame: pixel (x, y) looks along o + du x + dv y
    int count;
    uint8_t order[BALLS];       // the balls to be seen, the nearest first
    // Filled by the tracing: the texels, and the holes among them, by the
    // edge of the octagon they face and their distance from its middle, in
    // sixteenths of its size
    uint16_t texels[8][16], holes[8][16];
    float middle, tall;         // that octagon's: its center over the picture's, its height to its width
  };
  struct Picture {
    uint8_t *pixels;
    View view;
  };
  struct Slot {
    int tree;
    uint32_t used;              // the last frame it was put in
    uint32_t freeFrom;          // the first frame in which the hidden picture is not drawn any more
    Picture picture[2];
    int shown;                  // which of them, -1: none yet
    int row;                    // the next to trace of the hidden one, -1: idle
    // As put last
    int kind, log2n;
    bool shrub;
    float yaw, need;            // need: how far the picture is from right, in pixels
    vec3f rel;                  // from the center to the eye, in units of scale 1
  };
  // What the span shader reads of a frame
  struct Show {
    const uint8_t *pixels;
    int log2n;
    uint16_t ramp[LEVELS];      // RGB565_SWAPPED
  };

  void drawLeaves(uint16_t *work);
  void aim(View &v, const Slot &s) const;
  void traceRow(View &v, int y, uint8_t *out) const;
  static float closedPart(const View &v, int edge);
  template <bool SOLID>
  static void shade(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);

  Ball balls_[KINDS][BALLS];
  uint8_t *leaves_ = nullptr;   // height (5 bits) << 3 | tint
  Slot slots_[SLOTS] = {};
  Show show_[2][SLOTS] = {};
  uint32_t frame_ = 2;
  int slot_ = 0;
  const Frame *f_ = nullptr;
  // By transparent (0) and solid (1). The textures stand for the pictures:
  // they give the texture coordinates their size.
  g3::Texture texture_[2][LOG2_MAX + 1] = {};
  g3::Shader shader_[2][2] = {};  // [slot][solid]
  g3::Material mat_[2][2][LOG2_MAX + 1] = {};
};

}  // namespace grassland3d

#endif
