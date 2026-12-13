#include "scene.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/noise.hpp"

// Windmill model generated from model/windmill.glb with bin/gltf2cpp
#include "model/windmill.hpp"

namespace demo3d {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::colorf;
using g3::vec2f;
using g3::vec3f;

static constexpr float PI = 3.14159265358979f;

// Profiling hook: a build that defines DEMO3D_PROFILE=1 provides
// demo3dProfileMark(), called after each part of sceneBuild() with its name
// (the RP2350 build times the parts with it). Nothing otherwise.
#if DEMO3D_PROFILE
void demo3dProfileMark(const char *part);
#define DEMO3D_MARK(part) demo3dProfileMark(part)
#else
#define DEMO3D_MARK(part)
#endif

// ---------------------------------------------------------------------------
// Textures (on a real target these would be const data in flash;
// here they are generated at startup). RGB565_SWAPPED: byte-swapped in memory.

static uint16_t checkerPixels[64 * 64];
static constexpr int ENV_N = 64;
static uint16_t envPixels[ENV_N * ENV_N];

static const g3::Texture texChecker = {g3::PixelFormat::RGB565_SWAPPED, 64, 64,
                                       128, checkerPixels};
static const g3::Texture texEnv = {g3::PixelFormat::RGB565_SWAPPED, ENV_N, ENV_N,
                                   ENV_N * 2, envPixels};

// Where the reflections are seen from: the middle of the chrome torus
static constexpr vec3f ENV_EYE = {0, 0.5f, 0};
static constexpr float FLOOR_Y = -1.2f, FLOOR_SIZE = 7.0f;

// What the environment holds in the direction d of the world
static colorf environment(const vec3f &d) {
  if (d.y >= 0) {
    // Sky: darker at the horizon, brighter towards the zenith, with clouds on
    // a plane overhead
    const float h = std::sqrt(d.y);
    const colorf sky = g3::lerp(colorf{0.15f, 0.2f, 0.35f, 1},
                                colorf{0.5f, 0.65f, 0.85f, 1}, h);
    const float k = 2.0f / (d.y + 0.25f);
    const float n = g2::fbm(d.x * k + 5.0f, d.z * k + 5.0f, 2);
    const float cloud = g3::smoothstep(0.0f, 0.6f, n) * 0.7f;
    return g3::lerp(sky, colorf{1, 1, 0.95f, 1}, cloud);
  }
  // The floor in its checkerboard (4 x 4 fields), and the dark around it
  const float t = (FLOOR_Y - ENV_EYE.y) / d.y;
  const float u = (ENV_EYE.x + d.x * t) / FLOOR_SIZE + 0.5f;
  const float v = (ENV_EYE.z + d.z * t) / FLOOR_SIZE + 0.5f;
  if (u < 0 || u >= 1 || v < 0 || v >= 1) {
    return g3::lerp(colorf{0.15f, 0.2f, 0.35f, 1}, colorf{0.05f, 0.05f, 0.1f, 1},
                    std::sqrt(-d.y));
  }
  return (((int)(u * 4) ^ (int)(v * 4)) & 1) ? colorf{0.85f, 0.85f, 0.9f, 1}
                                             : colorf{0.35f, 0.4f, 0.5f, 1};
}

static void generateTextures() {
  // Checkerboard
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 64; x++) {
      bool c = ((x >> 4) ^ (y >> 4)) & 1;
      checkerPixels[y * 64 + x] = c ? g2::packRgb565Swapped(0.85f, 0.85f, 0.9f)
                                    : g2::packRgb565Swapped(0.35f, 0.4f, 0.5f);
    }
  }
  // Environment map: every direction around the torus (g3::envMapDir), the
  // mean of 3 x 3 samples per texel as the map is small
  for (int y = 0; y < ENV_N; y++) {
    for (int x = 0; x < ENV_N; x++) {
      colorf sum = {0, 0, 0, 0};
      for (int k = 0; k < 9; k++) {
        const float u = (x + (k % 3 + 0.5f) / 3) / ENV_N;
        const float v = (y + (k / 3 + 0.5f) / 3) / ENV_N;
        const colorf c = environment(g3::envMapDir(u, v));
        sum.r += c.r;
        sum.g += c.g;
        sum.b += c.b;
      }
      envPixels[y * ENV_N + x] =
          g2::packRgb565Swapped(sum.r / 9, sum.g / 9, sum.b / 9);
    }
  }
}

// ---------------------------------------------------------------------------
// Materials

static const g3::Material matFloor = {
    {0.9f, 0.9f, 0.9f, 1.0f}, {0.9f, 0.9f, 0.9f, 1.0f},   &texChecker,
    g3::BlendMode::NONE,       0, 0, 0, g3::MaterialFlags::TEXTURE,
};
static const g3::Material matChrome = {
    {0.9f, 0.95f, 1.0f, 1.0f},
    {0.9f, 0.95f, 1.0f, 1.0f},
    &texEnv,
    g3::BlendMode::NONE,
     0, 0, 0, g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP,
};
static const g3::Material matRed = {
    {0.9f, 0.15f, 0.1f, 1.0f},
    {0.9f, 0.15f, 0.1f, 1.0f},
    nullptr,
    g3::BlendMode::NONE,
     0, 0, 0, 0,
};
static const g3::Material matGlass = {
    {0.4f, 0.7f, 1.0f, 0.45f}, {0.4f, 0.7f, 1.0f, 1.0f},        nullptr,
    g3::BlendMode::ALPHA,       0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED,
};
static const g3::Material matWire = {
    {0.9f, 0.95f, 1.0f, 1.0f},
    {0.9f, 0.95f, 1.0f, 1.0f},
    nullptr,
    g3::BlendMode::NONE,
     0, 0, 0, 0,
};
static const g3::Material matGlow = {
    {1.0f, 0.7f, 0.2f, 0.8f}, {1.0f, 0.7f, 0.2f, 1.0f},        nullptr,
    g3::BlendMode::ADD,        0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED,
};

// ---------------------------------------------------------------------------
// Windmill (static scene from gltf2cpp); the "Blades" node is spun by a visitor

class BladeSpinner : public g3::NodeVisitor {
 public:
  float angle = 0.0f;
  bool onNode(const g3::Node &node, g3::mat4f &local) override {
    if (node.name && std::strcmp(node.name, "Blades") == 0) {
      local = local * g3::mat4f::rotation(angle, {0, 0, 1});
    }
    return true;
  }
};

// ---------------------------------------------------------------------------
// API

void sceneInit() { generateTextures(); }

void sceneBuild(g3::Graphics3D &r, float t, float yaw, float pitch, float dist,
                float aspect) {
  r.setPerspectiveProjection(60.0f * PI / 180.0f, aspect, 0.3f, 100.0f);

  r.beginScene();

  // Camera
  r.loadIdentity();
  r.translate(0, 0, -dist);
  r.rotate(pitch, 1, 0, 0);
  r.rotate(yaw, 0, 1, 0);
  r.translate(0, -0.2f, 0);

  // The environment map and the lights are given in world space: this is where
  // the current matrix holds just the camera
  r.setEnvironmentMapAxes();
  r.enableParallelLight({-0.5f, -1.0f, -0.6f}, {1.0f, 0.98f, 0.9f, 1.0f});
  r.enableEnvironmentLight({0.25f, 0.28f, 0.38f, 1.0f});
  DEMO3D_MARK("setup");

  // Floor: one large quad per face. With the default vertical perspective
  // correction (SHAPOGFX3D_CORRECT_PERSPECTIVE=1) the texture stays straight
  // without subdividing; with level 0 you would want divs=4 or so.
  r.setMaterial(matFloor);
  r.putCube({0, -1.35f, 0}, {7.0f, 0.3f, 7.0f});
  DEMO3D_MARK("floor");

  // Chrome torus
  r.pushState();
  r.translate(0, 0.5f, 0);
  r.rotate(t * 0.6f, 0, 1, 0);
  r.rotate(0.9f + 0.3f * std::sin(t * 0.4f), 1, 0, 0.2f);
  r.setMaterial(matChrome);
  r.putTorus({0, 0, 0}, 1.0f, 0.35f, 24, 12);
  r.popState();
  DEMO3D_MARK("torus");

  // Red cube
  r.pushState();
  r.translate(-2.2f, -0.55f, 1.0f);
  r.rotate(t * 0.9f, 0.3f, 1, 0);
  r.setMaterial(matRed);
  r.putCube({0, 0, 0}, {1.0f, 1.0f, 1.0f});
  r.popState();
  DEMO3D_MARK("red cube");

  // Translucent cube (orbiting)
  r.pushState();
  r.rotate(t * 0.5f, 0, 1, 0);
  r.translate(2.4f, -0.3f, 0);
  r.rotate(t * 1.2f, 1, 0.5f, 0);
  r.setMaterial(matGlass);
  r.putCube({0, 0, 0}, {1.2f, 1.2f, 1.2f});
  // Wireframe edges on the translucent cube (LINES with a small depth bias)
  r.setMaterial(matWire);
  r.setDepthBias(-0.002f);
  r.putWireCube({0, 0, 0}, {1.2f, 1.2f, 1.2f});
  r.setDepthBias(0.0f);
  r.popState();
  DEMO3D_MARK("glass cube");

  // Windmill: a glTF model drawn with putScene(); the blades rotate through the
  // visitor
  BladeSpinner spinner;
  spinner.angle = t * 1.5f;
  r.pushState();
  r.translate(-2.4f, -1.2f, -2.2f);
  r.rotate(0.6f, 0, 1, 0);
  r.scale(0.75f, 0.75f, 0.75f);
  r.putScene(windmill::scene, &spinner);
  r.popState();
  DEMO3D_MARK("windmill");

  // Additive glowing cube (orbiting the other way)
  r.pushState();
  r.rotate(-t * 0.8f, 0, 1, 0);
  r.translate(1.7f, 0.4f + 0.4f * std::sin(t * 1.7f), 1.7f);
  r.rotate(t * 2.0f, 1, 1, 0);
  r.setMaterial(matGlow);
  r.putCube({0, 0, 0}, {0.5f, 0.5f, 0.5f});
  r.popState();
  DEMO3D_MARK("glow cube");

  r.endScene();
  DEMO3D_MARK("endScene");
}

void drawBackdrop(g2::Graphics2D &g, int width, int height, float t) {
  constexpr int BANDS = 20;
  const g2::Color top = g2::makeColor(4, 6, 24),
                  horizon = g2::makeColor(40, 30, 70);
  for (int i = 0; i < BANDS; i++) {
    int y0 = i * height / BANDS, y1 = (i + 1) * height / BANDS;
    g.fillRect(0, y0, width, y1 - y0,
               g2::lerpColor(top, horizon, i * 256 / (BANDS - 1)));
  }
  for (int i = 0; i < 60; i++) {
    uint32_t h = (uint32_t)i * 2654435761u;
    int x = (int)(h % width), y = (int)((h >> 9) % (height * 2 / 3));
    int tw = 140 + (int)(100.0f * std::sin(t * 2.0f + i));
    g.setPixel(x, y, g2::makeColor(255, 255, 230, tw));
  }
  g.setFont(&g2::ShapoSansP_s12c09a01w02);
  g.setTextColor(g2::makeColor(0, 0, 0, 160));
  g.drawString(9, 9, "ShapoGFX demo3d");
  g.setTextColor(g2::makeColor(220, 230, 255));
  g.drawString(8, 8, "ShapoGFX demo3d");
  g.setFont(&g2::ShapoSansP_s08c07);
  g.setTextColor(g2::makeColor(160, 170, 200));
  g.drawString(8, 30, "3D scene rendered over a 2D backdrop (clear disabled)");
}

}  // namespace demo3d
