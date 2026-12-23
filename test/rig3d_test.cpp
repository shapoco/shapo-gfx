// gfx3d: skinning (SHAPOGFX3D_SKIN), keyframe animation (gfx3d/rig.hpp,
// SHAPOGFX3D_RIG) and what gltf2cpp makes of a skinned, animated glTF
// (test/data/test_rig3d.hpp, see test/tools/make_test_rig3d.py)

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "check.hpp"
#include "data/test_rig3d.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"
#include "shapoco/gfx3d/rig.hpp"

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
namespace rig = shapoco::gfx3d::rig;

namespace {

constexpr int W = 64, H = 48;
alignas(8) uint8_t arena[96 * 1024];

using Pf = g3::PixelFormat;
constexpr Pf TARGET = SHAPOGFX_FORMAT_RGB565_SWAPPED ? Pf::RGB565_SWAPPED
                      : SHAPOGFX_FORMAT_RGB565       ? Pf::RGB565
                                                     : Pf::RGB444;

bool nearf(float a, float b, float tol = 1e-3f) { return std::fabs(a - b) <= tol; }
bool nearv(const g3::vec3f &a, const g3::vec3f &b, float tol = 1e-3f) {
  return nearf(a.x, b.x, tol) && nearf(a.y, b.y, tol) && nearf(a.z, b.z, tol);
}
// q and -q are the same rotation
bool nearq(const float *q, float x, float y, float z, float w, float tol = 2e-3f) {
  const float s = q[0] * x + q[1] * y + q[2] * z + q[3] * w < 0 ? -1.0f : 1.0f;
  return nearf(q[0] * s, x, tol) && nearf(q[1] * s, y, tol) &&
         nearf(q[2] * s, z, tol) && nearf(q[3] * s, w, tol);
}
g3::vec3f translationOf(const g3::mat4f &m) { return {m.m[12], m.m[13], m.m[14]}; }

// The scene seen from the front: the column (y 0..2) fills the middle
void beginScene(g3::Graphics3D &r) {
  r.init(W, H, arena, sizeof(arena));
  r.setPerspectiveProjection(1.2f, (float)W / H, 0.5f, 100.0f);
  r.setClearColor({0, 0, 0, 1});
  r.beginScene();
  r.lookAt({0, 1, 2.5f}, {0, 1, 0});
}

void finish(g3::Graphics3D &r, g2::OwnedSurface &out) {
  r.endScene();
  r.beginRender();
  r.render(0, 0, W, H, out.surface());
  r.endRender();
}

int differing(const g2::OwnedSurface &a, const g2::OwnedSurface &b) {
  g2::Graphics2D ga(a.surface()), gb(b.surface());
  int n = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) n += ga.getPixel(x, y) != gb.getPixel(x, y);
  }
  return n;
}

int covered(const g2::OwnedSurface &a) {
  g2::Graphics2D g(a.surface());
  int n = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) n += (g.getPixel(x, y) & 0xFFFFFF) != 0;
  }
  return n;
}

// The column's vertices moved as the renderer does in a float build
void skinByHand(const g3::mat4f *joints, int count, g3::Vertex out[6]) {
  const g3::VertexBuffer &vb = *test_rig3d::mesh0.primitives[0].vertexBuffer;
  for (int i = 0; i < 6; i++) {
    const g3::SkinVertex &s = vb.weights[i];
    g3::vec3f p = {0, 0, 0};
    int total = 0;
    for (int k = 0; k < 4 && s.weights[k]; k++) {
      if (s.joints[k] < count) total += s.weights[k];
    }
    for (int k = 0; k < 4 && s.weights[k]; k++) {
      if (s.joints[k] >= count) continue;
      p = p + joints[s.joints[k]].transformPoint(vb.vertices[i].position) *
                  ((float)s.weights[k] / (float)total);
    }
    out[i] = vb.vertices[i];
    if (total) out[i].position = p;
  }
}

// The column drawn from vertices of our own, unskinned
void putColumn(g3::Graphics3D &r, const g3::Vertex v[6]) {
  static g3::Vertex copy[6];
  for (int i = 0; i < 6; i++) copy[i] = v[i];
  static const g3::VertexBuffer vb = {6, copy};
  const g3::Primitive &p0 = test_rig3d::mesh0.primitives[0];
  const g3::Primitive prim = {p0.type, 0, p0.indexCount, &vb, p0.indices,
                              p0.material};
  r.putPrimitive(prim);
}

void testData() {
  using namespace test_rig3d;
  CHECK(g3::MODEL_FORMAT_VERSION >= 4);
  CHECK_EQ(NODE_TIP, 2);
  CHECK_EQ(ANIMATION_COUNT, 2);
  CHECK(animations[ANIM_BEND] == &anim_bend);
  CHECK_EQ(anim_bend.rate, 30);
  CHECK_EQ(anim_bend.duration, 30);
  CHECK_EQ(anim_bend.signature, rig::sceneSignature(scene));
  CHECK(nearf(rig::durationOf(anim_bend), 1.0f));
  // Channels sorted by node: base scale (STEP), tip rotation, flag
  // translation, whose eleven keys on a line are reduced to their ends
  CHECK_EQ(anim_bend.channelCount, 3);
  CHECK(anim_bend.channels[0].path == rig::Path::SCALE);
  CHECK(anim_bend.channels[0].interpolation == rig::Interpolation::STEP);
  CHECK(anim_bend.channels[2].node == NODE_FLAG);
  CHECK_EQ(anim_bend.channels[2].keyCount, 2);
  // Half and half: weights out of 255, the largest first
  const g3::SkinVertex &mid = mesh0.primitives[0].vertexBuffer->weights[2];
  CHECK_EQ(mid.weights[0] + mid.weights[1], 255);
  CHECK(mid.weights[0] >= mid.weights[1]);
  CHECK_EQ(mid.weights[2], 0);
  CHECK(node_column.skin == &skin0);
  CHECK_EQ(skin0.jointCount, 2);
}

void testPose() {
  using namespace test_rig3d;
  std::vector<uint8_t> mem(rig::Instance::bytes(scene));
  rig::Instance inst;
  CHECK(!inst.init(scene, mem.data(), 64));
  const bool ok = inst.init(scene, mem.data(), mem.size());
#if !SHAPOGFX3D_RIG
  CHECK(!ok);
  inst.poseBind();  // does nothing
  CHECK(inst.local(0) == nullptr);
  return;
#endif
  CHECK(ok);
  if (!ok) return;
  CHECK_EQ(inst.nodeCount(), 5);
  CHECK_EQ(inst.nodeIndex("tip"), NODE_TIP);
  CHECK_EQ(inst.nodeIndex("nothing"), -1);
  CHECK(inst.local(5) == nullptr);
  CHECK(inst.local(-1) == nullptr);

  // Bind pose: the tip one up, the joint matrices the identity
  CHECK(nearv(translationOf(inst.world(NODE_TIP)), {0, 1, 0}));
  const g3::mat4f *j = inst.joints(skin0);
  CHECK(j != nullptr);
  if (j) {
    for (int k = 0; k < 16; k++) CHECK(nearf(j[1].m[k], k % 5 == 0 ? 1.0f : 0.0f));
  }

  // Half way through "bend": the tip turned by 45 degrees, the flag at 1,
  // the base scaled by its STEP key at 0.5 s
  const float c8 = std::cos(3.14159265f / 8), s8 = std::sin(3.14159265f / 8);
  CHECK(inst.pose(anim_bend, 0.5f));
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, s8, c8));
  CHECK(nearv(inst.local(NODE_FLAG)->translation, {1, 0, 0}));
  CHECK(nearv(inst.local(NODE_BASE)->scale, {2, 2, 2}));
  inst.pose(anim_bend, 0.49f);
  CHECK(nearv(inst.local(NODE_BASE)->scale, {1, 1, 1}));
  // Wrapped, and clamped
  inst.pose(anim_bend, 1.5f);
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, s8, c8));
  inst.pose(anim_bend, 7.0f, false);
  CHECK(nearv(inst.local(NODE_FLAG)->translation, {2, 0, 0}));

  // At the end: the top of the column (0.25, 2, 0) is turned about the tip
  // by 90 degrees and scaled by 2 with the base: (-2, 2.5, 0)
  inst.pose(anim_bend, 1.0f, false);
  inst.update();
  j = inst.joints(skin0);
  if (j) CHECK(nearv(j[1].transformPoint({0.25f, 2, 0}), {-2, 2.5f, 0}));
  CHECK(nearv(translationOf(inst.world(NODE_TIP)), {0, 2, 0}));

  // CUBICSPLINE, resampled: smoothstep of 0.25 is 0.15625
  inst.pose(anim_lift, 0.25f);
  CHECK(nearf(inst.local(NODE_BASE)->translation.y, 0.15625f, 3e-3f));

  // Crossfades: nothing at 0, all at 1 (what "lift" leaves alone returns to
  // its bind pose), half of the tip's turn at 0.5
  inst.pose(anim_bend, 0.5f);
  inst.blend(anim_lift, 0.5f, 0.0f);
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, s8, c8));
  inst.blend(anim_lift, 0.5f, 1.0f);
  CHECK(nearf(inst.local(NODE_BASE)->translation.y, 0.5f, 3e-3f));
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, 0, 1));
  CHECK(nearv(inst.local(NODE_FLAG)->translation, {0, 0, 0}));
  CHECK(nearv(inst.local(NODE_BASE)->scale, {1, 1, 1}));
  inst.pose(anim_bend, 0.5f);
  inst.blend(anim_lift, 0.5f, 0.5f);
  const float s16 = std::sin(3.14159265f / 16), c16 = std::cos(3.14159265f / 16);
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, s16, c16, 5e-3f));

  // An animation of another scene is refused
  rig::Animation other = anim_bend;
  other.signature ^= 1;
  CHECK(!inst.pose(other, 0.5f));
  CHECK(!inst.blend(other, 0.5f, 1.0f));

  // A turn of our own, in the node's space
  inst.poseBind();
  inst.rotate(NODE_TIP, 3.14159265f / 2, {0, 0, 2});
  const float h = std::sqrt(0.5f);
  CHECK(nearq(inst.local(NODE_TIP)->rotation, 0, 0, h, h));
  inst.update();
  CHECK(nearv(inst.world(NODE_TIP).transformPoint({1, 0, 0}), {0, 2, 0}));
}

void testRender() {
#if SHAPOGFX3D_RIG
  using namespace test_rig3d;
  std::vector<uint8_t> mem(rig::Instance::bytes(scene));
  rig::Instance inst;
  if (!inst.init(scene, mem.data(), mem.size())) return;
  g3::Graphics3D r;

  // The bind pose as put() draws it is the scene as stored
  g2::OwnedSurface stored(TARGET, W, H), bind(TARGET, W, H);
  beginScene(r);
  r.putScene(scene);
  finish(r, stored);
  beginScene(r);
  inst.put(r);
  finish(r, bind);
  CHECK(covered(stored) > 100);
  CHECK_EQ(differing(stored, bind), 0);

  // Bent: as the vertices moved by hand (the fixed-point stage rounds
  // differently along the edges)
  inst.pose(anim_bend, 1.0f, false);
  inst.update();
  g2::OwnedSurface bent(TARGET, W, H), byHand(TARGET, W, H);
  beginScene(r);
  inst.put(r);
  finish(r, bent);
  g3::Vertex v[6];
  // (as many joints as the build uses)
  skinByHand(inst.joints(skin0), SHAPOGFX3D_SKIN_JOINTS < 2 ? SHAPOGFX3D_SKIN_JOINTS : 2, v);
  beginScene(r);
  putColumn(r, v);
  finish(r, byHand);
#if SHAPOGFX3D_SKIN
  CHECK(differing(bent, byHand) <= (SHAPOGFX3D_FIXED_POINT ? 12 : 2));
  CHECK(differing(bent, bind) > 100);
#else
  // Without skinning a skinned mesh is drawn as stored
  CHECK_EQ(differing(bent, bind), 0);
#endif

  // A joint beyond the matrices given is dropped: the top row (only on
  // joint 1) stays, the middle row (half on joint 1) moves with joint 0 alone
  const g3::mat4f shift = g3::mat4f::translation(0.5f, 0, 0);
  g2::OwnedSurface one(TARGET, W, H), oneByHand(TARGET, W, H);
  beginScene(r);
  r.setSkin(&shift, 1);
  r.putMesh(mesh0);
  finish(r, one);
  skinByHand(&shift, 1, v);
  CHECK(nearf(v[2].position.x, 0.25f) && nearf(v[4].position.x, -0.25f));
  beginScene(r);
  putColumn(r, v);
  finish(r, oneByHand);
#if SHAPOGFX3D_SKIN
  CHECK(differing(one, oneByHand) <= (SHAPOGFX3D_FIXED_POINT ? 12 : 2));
#endif
  // beginScene() clears the skin
  g2::OwnedSurface again(TARGET, W, H);
  beginScene(r);
  r.putMesh(mesh0);
  finish(r, again);
  CHECK_EQ(differing(again, stored), 0);
#endif
}

void testScreenToRay() {
  const g3::mat4f proj = g3::mat4f::perspective(1.0f, 4.0f / 3.0f, 0.1f, 50.0f);
  const g3::mat4f view = g3::mat4f::lookAt({3, 4, 5}, {0, 0, 0}, {0, 1, 0});
  const g3::mat4f vp = proj * view;
  const g3::vec3f p = {0.7f, -0.2f, 1.1f};
  g3::vec2f s = {0, 0};
  CHECK(g3::projectToScreen(vp, p, 320, 240, s));
  g3::vec3f o = {0, 0, 0}, d = {0, 0, 0};
  CHECK(g3::screenToRay(vp, s.x, s.y, 320, 240, o, d));
  CHECK(nearf(g3::length(d), 1.0f));
  // p lies on the ray: what is left of p - o after its part along d
  const g3::vec3f op = p - o;
  CHECK(g3::length(op - d * g3::dot(op, d)) < 1e-3f);
  CHECK(g3::dot(op, d) > 0.0f);
  CHECK(!g3::screenToRay(vp, 1, 1, 0, 240, o, d));
}

}  // namespace

void testRig3D() {
  testData();
  testPose();
  testRender();
  testScreenToRay();
}
