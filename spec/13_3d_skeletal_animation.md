# 3D skeletal animation

Two parts that work together and can be used apart. Skinning is part of the 3D
renderer (`SHAPOGFX3D_SKIN`, off by default): a vertex buffer may carry the joints
and weights of each vertex, and `putPrimitive()` moves its vertices by joint
matrices the application gives with `Graphics3D::setSkin()`. Keyframe animation is
`shapoco::gfx3d::rig` (`gfx3d/rig.hpp`, not included by `gfx3d.hpp`;
`SHAPOGFX3D_RIG`, on by default): `rig::Instance` poses the nodes of a static
`Scene` from glTF animations, in memory the application provides, computes the
joint matrices of its skins and draws it. The data (skins, weights, animations) is
static, in flash, and generated from glTF by `bin/gltf2cpp`
(see [Tools](14_tools.md#gltf2cpp)). Neither part allocates memory.

## Data structures

In `gfx3d.hpp` (`MODEL_FORMAT_VERSION` 4 appended `VertexBuffer::weights` and
`Node::skin`):

```c++
struct SkinVertex {        // 8 bytes per vertex
  uint8_t joints[4];      // indices into the matrices of setSkin()
  uint8_t weights[4];     // out of 255, adding up to 255, the largest first; unused ones 0, last
};
struct VertexBuffer { ...;
  const SkinVertex *weights = nullptr; };  // one per vertex or nullptr: skinned or not
struct Skin {             // glTF's skin
  const uint16_t *joints;      // per joint: its node (index into Scene::nodes)
  const mat4f *inverseBind;    // per joint: the inverse of its world transform in the bind pose; nullptr: identity
  uint16_t jointCount;
  uint16_t flags;              // reserved; 0
};
struct Node { ...;
  const Skin *skin = nullptr; };  // the skeleton of the node's mesh, or nullptr

void Graphics3D::setSkin(const mat4f *joints, int count);
```

In `gfx3d/rig.hpp`:

```c++
namespace rig {
constexpr uint16_t FORMAT_VERSION = 1;  // members are only appended
enum class Path : uint8_t { TRANSLATION, ROTATION, SCALE, WEIGHTS };  // WEIGHTS: reserved, ignored
enum class Interpolation : uint8_t { LINEAR, STEP };
struct Quat16 { int16_t x, y, z, w; };  // unit quaternion, 1.0 = 32767
constexpr float QUAT16_SCALE = 1.0f / 32767.0f;
struct Channel {
  const uint16_t *times;   // ticks, ascending
  const void *values;      // per key: vec3f (TRANSLATION, SCALE) or Quat16 (ROTATION)
  uint16_t keyCount;
  uint16_t node;           // index into Scene::nodes
  Path path; Interpolation interpolation;
  uint16_t flags;          // reserved; 0
};
struct Animation {
  const char *name;
  const Channel *channels; uint16_t channelCount;
  uint16_t rate;           // ticks per second
  uint16_t duration;       // ticks; where a loop wraps
  uint16_t flags;          // reserved; 0
  uint32_t signature;      // sceneSignature() of its scene; 0: any
};
uint32_t sceneSignature(const Scene &scene);
float durationOf(const Animation &anim);  // seconds
class Instance;
}
```

## Skinning (`SHAPOGFX3D_SKIN`)

`setSkin(joints, count)` gives the joint matrices that skinned vertex buffers are
moved by: matrix j takes a vertex from the bind pose of the mesh to the space of the
current matrix (with `rig`, the space of the scene: the joint's world transform
times its inverse bind matrix). At most `SHAPOGFX3D_SKIN_JOINTS` (64, 1..256) are
used. The array is read by `putPrimitive()` only (the fixed-point build converts it
into the arena at the first skinned primitive after `setSkin()`), so it needs to
stay valid until the primitives are put, not until `render()`. It is not part of
`pushState()`; `beginScene()` clears it, and without matrices (nullptr or 0) a
skinned buffer is drawn as stored.

A vertex of a buffer with `weights` is moved when it is fetched, before the vertex
stage, so the vertex cache keeps the result and everything after it (lighting,
vertex shaders, depth maps) sees the moved vertex: its position and normal are
transformed by the weighted sum of its joints' matrices (their upper 3 x 4), and the
normal is made unit length again. A vertex with one joint takes that matrix as it
is. A weight on a joint at or beyond `count` is dropped and the others are scaled up
to make up for it; a vertex with no weight left stays as stored. The fixed-point
vertex stage does the same with Q18 matrices and 16.16 positions (the pictures of
the two builds differ by a pixel here and there on edges).

The cost is per vertex fetched, not per pixel: in the float build about 12
multiply-adds per joint for the blend and 18 for the transform, plus a
normalization. With the option off, `weights` and `setSkin()` are ignored and a
skinned mesh is drawn in its bind pose; the arena does not change.

## Keyframe animation

**Time.** An animation counts in ticks, `rate` per second (gltf2cpp picks the
smallest of 24, 25, 30, 48, 50, 60, 100, 120 or 1000 that puts every key within 1 ms
of a tick, lower when the last key would not fit 16 bits).
`pose(anim, seconds, loop)` takes `seconds * rate` ticks, wrapped into
`[0, duration)` with `loop`, else clamped to `[0, duration]`. Before a channel's
first key its first value holds, after the last its last.

**Interpolation.** LINEAR mixes positions and scales linearly and rotations along
the shorter way (normalized linear interpolation of the quaternions); STEP holds a
key until the next. glTF's CUBICSPLINE is resampled into LINEAR keys by gltf2cpp.
A key is found by binary search in `times`.

**Scenes.** An animation refers to nodes by their index in `Scene::nodes`. It is
tied to its scene by `signature`, the FNV-1a 32 hash of the names of
`Scene::nodes` in order, each followed by a zero byte (a node without a name counts
as an empty one): `pose()` and `blend()` of an animation whose signature is not 0
and differs from the scene's return false and change nothing. A channel of a node
given as a matrix (`Node::trs` nullptr) is ignored: such a node keeps its matrix.
`WEIGHTS` channels (morph targets) are ignored.

## `rig::Instance`

A small handle on memory the application provides: per node its local transform
(`NodeTRS`), its world transform and its parent, per joint of each skin its matrix,
and the order of the nodes reachable from the roots, parents first. `bytes(scene)`
tells how much (per node 104 bytes plus 5, per joint 64, and some alignment; the cat
of the rig3d sample, 23 nodes and 21 joints, takes 3.9 KB). Copies of an `Instance`
share the memory.

- `init(scene, memory, size)` starts in the bind pose (each node's own transform,
  `update()` done). It returns false when the memory is too small, the scene has no
  `nodes` table or the library is built with `SHAPOGFX3D_RIG=0`.
- `poseBind()` sets every local transform to the node's `trs`. `pose(anim, s, loop)`
  does that, then applies the channels of `anim` at `s`.
- `blend(anim, s, weight, loop)` mixes `anim` at `s` into the pose by `weight` (0:
  the pose stays, 1: as `pose()`): translations and scales linearly, rotations by
  normalized linear interpolation. The nodes the animation has no channel for are
  mixed towards their bind pose, so a crossfade from `pose(a)` to `blend(b, w)` is
  exact at both ends. Several animations are mixed by weights that add up to 1 by
  blending each in by its share of what is mixed so far.
- `local(node)` returns the local transform to read or change between posing and
  `update()` (nullptr out of range or for a node given as a matrix).
  `rotate(node, angle, axis)` turns a node about `axis` in its own space (after its
  rotation): what the node carries turns with it. For bending a pose by code: a head
  looking at something, a body in a curve.
- `update()` computes the world transforms (to the space of the scene) from the
  local ones, then the joint matrices of every skin. `world(node)` and
  `joints(skin)` return them (the identity / nullptr when out of range).
- `put(g)` draws the meshes of the scene in the pose with the current matrix of `g`
  as the placement of the scene: each mesh under its node's world transform, a
  skinned one (`Node::skin`) by `setSkin(joints(skin), jointCount)` and `putMesh()`
  under the current matrix itself (as in glTF, the node's own transform does not
  apply to a skinned mesh: its joints place it). Without `SHAPOGFX3D_SKIN` a skinned
  mesh is drawn in its bind pose. `put()` clears the skin after each skinned mesh.

`put()`, `world()` and `joints()` only read the instance, so one pose may be drawn by
several `Graphics3D` contexts; posing and `update()` must not run while another
thread reads the same instance.

## Cost

In the rig3d sample (284 triangles, 154 vertices with at most 2 joints each, 21
joints, three animations mixed and 9 bones turned by code each frame) a frame's
`update()`, which poses the cat, builds the scene and sets up its 390 or so triangles,
takes 3.6 ms on the ESP32-P4, 4.7 ms on the RP2350 and 7 ms on the ESP32-S3 and the
ESP32.

## Not supported

- Inverse kinematics and constraints: they are baked into the animations by the
  exporter (Blender does). An application can still turn bones by code
  (`rotate()`, `local()`).
- Morph targets: gltf2cpp drops them with a warning; `Path::WEIGHTS` and the
  reserved members are the room for them.
- Root motion: animations are played in place; the application moves the scene.
- More than 4 joints per vertex (gltf2cpp keeps the 4 largest weights, or fewer with
  `--max-influences`) and more than 256 joints per skin.
