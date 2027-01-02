3D Skeletal Animation
################################################################################

Header: ``shapoco/gfx3d/rig.hpp`` (not included by ``gfx3d.hpp``; skinning itself: ``shapoco/gfx3d/gfx3d.hpp``)

A static scene can move: its nodes are posed from glTF animations and its meshes are bent by their skeletons.
There are two parts, and each can be used without the other.

.. csv-table::
   :header: "Part", "Option", "What it does"

   "Skinning", "``SHAPOGFX3D_SKIN`` (off by default)", "``Graphics3D`` moves the vertices of a buffer with ``VertexBuffer::weights`` by the joint matrices given with ``setSkin()``"
   "Keyframe animation", "``SHAPOGFX3D_RIG`` (on by default)", "``rig::Instance`` poses the nodes of a ``Scene`` from ``rig::Animation`` data, computes the joint matrices of its skins and draws it"

The data (skins, weights, animations) is static, in flash, and generated from glTF by ``bin/gltf2cpp``
(:doc:`../tools/gltf2cpp`). Neither part allocates memory: the pose lives in memory the application provides,
as with the 2D ``rig::Instance`` (:doc:`../gfx2d/rig`).

Make the character and its motions in a 3D modeling tool such as Blender; "Characters: Model Them in a 3D Tool" in
:doc:`../tools/gltf2cpp` has advice on the model.

The `rig3d <https://shapoco.github.io/sgfx-examples/rig3d/>`_ demo of sgfx-examples walks a skinned cat
around obstacles with seven animations mixed and its body bent by code.

Example
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx3d/rig.hpp"
   #include "model/cat.hpp"   // bin/gltf2cpp cat.glb cat.hpp --namespace cat_model

   namespace rig = shapoco::gfx3d::rig;

   static uint8_t catMemory[4096];   // at least rig::Instance::bytes(cat_model::scene)
   static rig::Instance cat;

   void setup() {
     cat.init(cat_model::scene, catMemory, sizeof(catMemory));
   }

   void buildScene(g3::Graphics3D &g3d, float t, float run) {
     cat.pose(cat_model::anim_walk, t);           // the walk at t seconds, looped
     cat.blend(cat_model::anim_run, t, run);      // crossfade into the run by `run` (0 to 1)
     cat.rotate(cat_model::NODE_NECK, 0.2f, {0, 0, 1});  // a turn of our own
     cat.update();                                // world transforms and joint matrices

     g3d.pushState();
     g3d.translate(x, 0, z);                      // where the scene is placed
     cat.put(g3d);                                // meshes, skinned ones by setSkin()
     g3d.popState();
   }

With ``SHAPOGFX3D_SKIN`` off the program still compiles and runs: the nodes still move, but a skinned mesh is drawn in
its bind pose.

Data Structures
================================================================================

In ``gfx3d.hpp`` (``MODEL_FORMAT_VERSION`` 4 appended ``VertexBuffer::weights`` and ``Node::skin``):

.. code-block:: cpp

   struct SkinVertex {           // 8 bytes per vertex
     uint8_t joints[4];          // indices into the matrices of setSkin()
     uint8_t weights[4];         // out of 255, adding up to 255, the largest first; unused ones 0, last
   };

   struct Skin {                 // glTF's skin
     const uint16_t *joints;     // per joint: its node (index into Scene::nodes)
     const mat4f *inverseBind;   // per joint: the inverse of its world transform in the bind pose; nullptr: identity
     uint16_t jointCount;
     uint16_t flags;             // reserved. 0 for now
   };

   // VertexBuffer::weights: one SkinVertex per vertex, or nullptr
   // Node::skin: the skeleton of the node's mesh, or nullptr

In ``gfx3d/rig.hpp``:

.. code-block:: cpp

   namespace rig {
   constexpr uint16_t FORMAT_VERSION = 1;   // members are only appended
   enum class Path : uint8_t { TRANSLATION, ROTATION, SCALE, WEIGHTS };  // WEIGHTS: reserved, ignored
   enum class Interpolation : uint8_t { LINEAR, STEP };

   struct Quat16 { int16_t x, y, z, w; };  // unit quaternion, 1.0 = 32767
   constexpr float QUAT16_SCALE = 1.0f / 32767.0f;

   struct Channel {              // the keys of one component of one node
     const uint16_t *times;      // ticks, ascending
     const void *values;         // per key: vec3f (TRANSLATION, SCALE) or Quat16 (ROTATION)
     uint16_t keyCount;
     uint16_t node;              // index into Scene::nodes
     Path path;
     Interpolation interpolation;
     uint16_t flags;             // reserved. 0 for now
   };

   struct Animation {
     const char *name;
     const Channel *channels;
     uint16_t channelCount;
     uint16_t rate;              // ticks per second
     uint16_t duration;          // in ticks: where a loop wraps
     uint16_t flags;             // reserved. 0 for now
     uint32_t signature;         // sceneSignature() of its scene; 0: any
   };

   uint32_t sceneSignature(const Scene &scene);
   float durationOf(const Animation &anim);   // seconds
   }

Skinning
================================================================================

``Graphics3D::setSkin(joints, count)`` gives the joint matrices that skinned vertex buffers are moved by. Matrix j takes
a vertex from the bind pose of the mesh to the space of the current matrix. ``rig::Instance::put()`` sets them for each
skinned mesh, so an application using ``rig`` does not call ``setSkin()`` itself. For the details of the vertex stage
(the joint limit, the fixed-point build, what ``pushState()`` and ``beginScene()`` do with the matrices), see "Skinning"
in :doc:`graphics3d`.

Keyframe Animation
================================================================================

Time
--------------------------------------------------------------------------------

An animation counts in ticks, ``rate`` per second. gltf2cpp picks the smallest of 24, 25, 30, 48, 50, 60, 100, 120 or 1000
that puts every key within 1 ms of a tick. ``pose(anim, seconds, loop)`` takes ``seconds * rate`` ticks, wrapped into
``[0, duration)`` with ``loop`` and otherwise clamped to ``[0, duration]``. Before a channel's first key its first value
holds, and after the last key its last.

Interpolation
--------------------------------------------------------------------------------

LINEAR mixes positions and scales linearly and rotations along the shorter way (normalized linear interpolation of the
quaternions). STEP holds a key until the next. glTF's CUBICSPLINE is resampled into LINEAR keys by gltf2cpp. A key is
found by a binary search in ``times``.

Scenes
--------------------------------------------------------------------------------

An animation refers to nodes by their index in ``Scene::nodes``, so it only makes sense on the scene it was made for.
``signature`` ties the two: it is the FNV-1a 32 hash of the names of ``Scene::nodes`` in order, each followed by a zero
byte. ``pose()`` and ``blend()`` of an animation whose signature is not 0 and differs from the scene's return false and
change nothing. A channel of a node given as a matrix (``Node::trs`` is nullptr) is ignored, and such a node keeps its
matrix. ``WEIGHTS`` channels (morph targets) are ignored too.

rig::Instance
================================================================================

``rig::Instance`` is a small handle on memory the application provides. The memory holds, per node, its local transform
(``NodeTRS``), its world transform and its parent; per joint of each skin, its matrix; and the order of the nodes
reachable from the roots, parents first. ``bytes(scene)`` tells how much is needed: per node 104 bytes plus 5, per joint
64, and some alignment. The cat of the rig3d sample (23 nodes, 21 joints) takes 3.9 KB. Copies of an ``Instance`` share
the memory.

.. csv-table::
   :header: "Member", "Description"

   "``static size_t bytes(const Scene &)``", "The memory ``init()`` needs for the scene"
   "``bool init(const Scene &, void *memory, size_t size)``", "Starts in the bind pose (``update()`` done). False when the memory is too small, the scene has no ``nodes`` table or the library is built with ``SHAPOGFX3D_RIG=0``"
   "``void deinit()`` / ``bool isInitialized() const``", ""
   "``const Scene *scene() const`` / ``int nodeCount() const``", ""
   "``int nodeIndex(const char *name) const``", "The index of the node with this name, -1 if none (gltf2cpp also writes ``NODE_<NAME>`` constants)"
   "``void poseBind()``", "Every node to its own transform (``Node::trs``)"
   "``bool pose(const Animation &, float seconds, bool loop = true)``", "The bind pose, then the channels of the animation at ``seconds``"
   "``bool blend(const Animation &, float seconds, float weight, bool loop = true)``", "Mixes the animation at ``seconds`` into the pose by ``weight`` (0: the pose stays, 1: as ``pose()``)"
   "``NodeTRS *local(int node)``", "The local transform of a node, to read or change between posing and ``update()``. nullptr out of range or for a node given as a matrix"
   "``void rotate(int node, float angle, const vec3f &axis)``", "Turns a node about ``axis`` in its own space (after its rotation)"
   "``void update()``", "World transforms from the local ones, then the joint matrices of every skin"
   "``mat4f world(int node) const``", "A node's transform to the space of the scene (the identity out of range)"
   "``const mat4f *joints(const Skin &) const``", "The joint matrices of one of the scene's skins, nullptr if the scene has no such skin"
   "``void put(Graphics3D &) const``", "Draws the meshes of the scene in the pose, with the current matrix as the placement of the scene"

Mixing Animations
--------------------------------------------------------------------------------

``blend()`` mixes translations and scales linearly and rotations by normalized linear interpolation. The nodes the
animation has no channel for are mixed towards their bind pose, so a crossfade from ``pose(a)`` to ``blend(b, w)`` is
exact at both ends. Several animations are mixed by weights that add up to 1: pose the first, then blend each of the
others in by its share of what has been mixed so far (the second by ``w2 / (w1 + w2)``, the third by
``w3 / (w1 + w2 + w3)``, and so on).

Bending a Pose by Code
--------------------------------------------------------------------------------

Between posing and ``update()`` the local transforms can be changed. ``rotate()`` turns a node in its own space, so
what the node carries turns with it: a head looking at something, or a body bent along a curve. The rig3d sample bends
its cat's spine, neck and tail about the world's vertical axis while it turns, reading that axis in each bone's space
from row 1 of the bone's world matrix in the bind pose.

Drawing
--------------------------------------------------------------------------------

``put()`` draws each mesh under its node's world transform, times the current matrix of ``g``. A skinned mesh
(``Node::skin``) is drawn by ``setSkin(joints(skin), jointCount)`` and ``putMesh()`` under the current matrix itself: as
in glTF, the node's own transform does not apply to a skinned mesh, because its joints place it. ``put()`` clears the
skin after each skinned mesh. To draw the meshes some other way, read ``world()`` and ``joints()`` and call
``setSkin()`` yourself.

``put()``, ``world()`` and ``joints()`` only read the instance, so one pose may be drawn by several ``Graphics3D``
contexts. Posing and ``update()`` must not run while another thread reads the same instance.

Cost
================================================================================

In the rig3d sample (284 triangles, 154 vertices with at most 2 joints each, 21 joints, three animations mixed and 9
bones turned by code each frame), a frame's ``update()``, which poses the cat, builds the scene and sets up its 390 or so
triangles, took 3.6 ms on the ESP32-P4, 4.7 ms on the RP2350 and 7 ms on the ESP32-S3 and the ESP32.

Not Supported
================================================================================

- Inverse kinematics and constraints: bake them into the animations in the exporter (Blender does). Bones can still be
  turned by code (``rotate()``, ``local()``).
- Morph targets: gltf2cpp drops them with a warning. ``Path::WEIGHTS`` and the reserved members are the room for them.
- Root motion: animations are played in place, and the application moves the scene.
- More than 4 joints per vertex (gltf2cpp keeps the 4 largest weights) and more than 256 joints per skin.
