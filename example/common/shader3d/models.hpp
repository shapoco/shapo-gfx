#ifndef SHADER3D_MODELS_HPP
#define SHADER3D_MODELS_HPP

// The models: a cube, a sphere and a torus around the origin. Each comes
// twice:
//
// - as a mesh for the renderer. The sphere is a cube whose faces are divided
//   and pushed out to the sphere, so it has no poles where triangles and
//   textures crowd together.
// - as a formula: a class with the members below, which tells a span shader
//   what lies around any point near the surface. A shader that follows a ray
//   through a layer over the surface (grass) needs that, since the mesh only
//   says where the ray enters.
//
//   static vec3f normalAt(p);       outward, unit length
//   static float heightAt(p);       distance over the surface, right at 0 and
//                                   at GRASS_HEIGHT, nearly so in between
//   static vec2f gridAt(p);         coordinates on the surface, about 1 per unit of length
//   static ScaleGrid scalesAt(p);   where p lies in rows of scales
//   static float cutAt(p, across);  where p lies across the marks a tool left in metal

#include "common.hpp"

namespace shader3d {

enum class ModelId : uint8_t { CUBE, SPHERE, TORUS };
constexpr int MODEL_COUNT = 3;

constexpr float CUBE_HALF = 0.72f;
constexpr float SPHERE_R = 1.0f;
constexpr float TORUS_MAJOR = 0.76f, TORUS_MINOR = 0.37f;

// How high the grass stands on them
constexpr float GRASS_HEIGHT = 0.17f;

// atan2 in turns (-0.5..0.5), to about 1/1500 of a turn
inline float turns(float y, float x) {
  const float ax = std::fabs(x), ay = std::fabs(y);
  const float hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
  if (hi < 1e-9f) return 0.0f;
  const float q = lo * inverse(hi);
  float a = q * (0.125f + 0.0434f * (1.0f - q));  // atan(q) / 2 pi
  if (ay > ax) a = 0.25f - a;
  if (x < 0) a = 0.5f - a;
  return y < 0 ? -a : a;
}

// A place in rows of scales, the odd rows shifted by half a scale
struct ScaleGrid {
  float along, around;     // rows from the top; scales along the row, >= 0
  vec3f down, side;        // unit vectors: the way they point and along the row
  float rowSize, width;    // units of length per row and per scale
  int rowCount, inRow;     // after how many they repeat
  int id;                  // of the face, for the variation of the scales
};
constexpr float ROW_PER_WIDTH = 0.72f;  // the shape of the scales

struct Cube {
  // The face under p: its axis, the side of it and how far out p is
  static int faceOf(const vec3f &p, float &m) {
    const float x = std::fabs(p.x), y = std::fabs(p.y), z = std::fabs(p.z);
    if (x >= y && x >= z) return m = x, p.x < 0 ? 1 : 0;
    if (y >= z) return m = y, p.y < 0 ? 3 : 2;
    return m = z, p.z < 0 ? 5 : 4;
  }
  static vec3f normalAt(const vec3f &p) {
    static constexpr vec3f N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    float m;
    return N[faceOf(p, m)];
  }
  static float heightAt(const vec3f &p) {
    float m;
    faceOf(p, m);
    return m - CUBE_HALF;
  }
  static vec2f gridAt(const vec3f &p) {
    float m;
    const int f = faceOf(p, m);
    const float k = CUBE_HALF * inverse(m);
    // (a shift per face, so that the faces do not look alike)
    const float s = f * 0.37f;
    if (f < 2) return {p.z * k + s, p.y * k};
    if (f < 4) return {p.x * k + s, p.z * k};
    return {p.x * k + s, p.y * k};
  }
  // Arcs, as a wide cutter leaves them that comes in from beyond a corner
  static float cutAt(const vec3f &p, vec3f &across) {
    float m;
    const int f = faceOf(p, m);
    const float a = (f < 2 ? p.z : p.x) + 1.5f, b = (f == 2 || f == 3 ? p.z : p.y) + 1.1f;
    const float r = squareRoot(a * a + b * b), k = inverse(larger(r, 1e-4f));
    across = f < 2 ? vec3f{0, b * k, a * k} : (f < 4 ? vec3f{a * k, 0, b * k} : vec3f{a * k, b * k, 0});
    return r + f * 5;
  }
  static ScaleGrid scalesAt(const vec3f &p) {
    constexpr int IN_ROW = 9, ROWS = 12;
    float m;
    const int f = faceOf(p, m);
    const float k = 0.5f * inverse(m);
    const bool level = f == 2 || f == 3;
    const float down = level ? p.z : -p.y, side = f < 2 ? p.z : p.x;
    return {(0.5f + down * k) * ROWS, (0.5f + side * k) * IN_ROW, level ? vec3f{0, 0, 1} : vec3f{0, -1, 0},
            f < 2 ? vec3f{0, 0, 1} : vec3f{1, 0, 0}, 2 * CUBE_HALF / ROWS, 2 * CUBE_HALF / IN_ROW, 64, 64, f};
  }
};

struct Sphere {
  static vec3f normalAt(const vec3f &p) { return unit(p); }
  static float heightAt(const vec3f &p) {
    // From the squares, without a root
    return (dot(p, p) - SPHERE_R * SPHERE_R) * (1 / (2 * SPHERE_R + GRASS_HEIGHT));
  }
  static vec2f gridAt(const vec3f &p) {
    // On the cube around it, with the angle instead of its tangent
    float m;
    const int f = Cube::faceOf(p, m);
    const float k = inverse(m), s = f * 0.37f;
    auto angle = [](float t) { return t * (1.052f - 0.267f * std::fabs(t)); };  // atan(t), roughly
    if (f < 2) return {angle(p.z * k) + s, angle(p.y * k)};
    if (f < 4) return {angle(p.x * k) + s, angle(p.z * k)};
    return {angle(p.x * k) + s, angle(p.y * k)};
  }
  // Circles around the axis, as on a lathe
  static float cutAt(const vec3f &p, vec3f &across) {
    const float level = squareRoot(p.x * p.x + p.z * p.z), k = p.y * inverse(larger(level, 1e-4f));
    across = {p.x * k, -level, p.z * k};
    return turns(level, p.y) * (2 * PI) + 1;
  }
  // The rows get as short as the scales get narrow towards the poles, as on a
  // map by Mercator: all have the same shape, and as many are in each row
  static ScaleGrid scalesAt(const vec3f &p) {
    constexpr int IN_ROW = 28;
    const float level = larger(squareRoot(p.x * p.x + p.z * p.z), 1e-3f), k = inverse(level);
    const float far = logarithm((1 + std::fabs(p.y)) * k), width = level * (2 * PI / IN_ROW);
    return {(p.y < 0 ? far : -far) * (IN_ROW / (2 * PI * ROW_PER_WIDTH)), (turns(p.z, p.x) + 0.5f) * IN_ROW,
            {p.x * p.y * k, -level, p.z * p.y * k}, {-p.z * k, 0, p.x * k},
            width * ROW_PER_WIDTH, width, 1024, IN_ROW, 0};
  }
};

struct Torus {  // around +Y
  static vec3f normalAt(const vec3f &p) {
    const float level = squareRoot(p.x * p.x + p.z * p.z);
    const float k = 1.0f - TORUS_MAJOR * inverse(larger(level, 1e-4f));
    return unit(vec3f{p.x * k, p.y, p.z * k});
  }
  static float heightAt(const vec3f &p) {
    const float q = squareRoot(p.x * p.x + p.z * p.z) - TORUS_MAJOR;
    return (q * q + p.y * p.y - TORUS_MINOR * TORUS_MINOR) * (1 / (2 * TORUS_MINOR + GRASS_HEIGHT));
  }
  static vec2f gridAt(const vec3f &p) {
    const float q = squareRoot(p.x * p.x + p.z * p.z) - TORUS_MAJOR;
    // (whole tiles of 2 and 1 units, so that they meet behind the seams)
    return {turns(p.z, p.x) * 4.0f, turns(p.y, q) * 2.0f};
  }
  static float cutAt(const vec3f &p, vec3f &across) {
    const float level = squareRoot(p.x * p.x + p.z * p.z);
    const float q = level - TORUS_MAJOR, k = inverse(larger(level, 1e-4f));
    const float r = inverse(larger(squareRoot(q * q + p.y * p.y), 1e-4f));
    across = {-p.y * r * p.x * k, q * r, -p.y * r * p.z * k};
    return (turns(p.y, q) + 0.5f) * (2 * PI * TORUS_MINOR) + 1;
  }
  static ScaleGrid scalesAt(const vec3f &p) {
    constexpr int IN_ROW = 13, ROWS = 36;
    const float level = squareRoot(p.x * p.x + p.z * p.z);
    const float q = level - TORUS_MAJOR, k = inverse(larger(level, 1e-4f));
    const float r = inverse(larger(squareRoot(q * q + p.y * p.y), 1e-4f));
    return {(turns(p.z, p.x) + 0.5f) * ROWS, (turns(p.y, q) + 0.5f) * IN_ROW,
            {-p.z * k, 0, p.x * k}, {-p.y * r * p.x * k, q * r, -p.y * r * p.z * k},
            level * (2 * PI / ROWS), 2 * PI * TORUS_MINOR / IN_ROW, ROWS, IN_ROW, 0};
  }
};

// The mesh of one model at a time, made when it is chosen (a millisecond or
// a few)
class Models {
 public:
  // fine: more triangles, for a model of more than about 60 pixels radius
  bool init(Pool &pool, bool fine);
  // Not while a scene that holds the mesh is being drawn
  void select(ModelId id);
  ModelId selected() const { return id_; }
  // Draw it with `mat` (the current matrix places it)
  void put(g3::Graphics3D &r, const g3::Material &mat) const;
  // The same turned inside out: the far side of it is what shows
  void putInsideOut(g3::Graphics3D &r, const g3::Material &mat) const;

 private:
  void makeFaces(int divs, bool sphere);
  void makeTorus(int around, int tube);
  bool fine_ = true;
  ModelId id_ = ModelId::CUBE;
  g3::PackedVertex *vertices_ = nullptr;
  uint16_t *indices_ = nullptr, *flipped_ = nullptr;
  int indexCount_ = 0;
  g3::VertexBuffer buffer_ = {};
};

}  // namespace shader3d

#endif
