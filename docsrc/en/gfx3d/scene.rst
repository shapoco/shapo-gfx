Static Scenes (Mesh / Node / Scene)
################################################################################

Overview
================================================================================

A mechanism that represents a model as a set of "vertex arrays, materials, textures and a node tree", **all as const data**,
and draws it with ``putScene()``. The main use is generating it from glTF with ``bin/gltf2cpp`` (:doc:`../tools/gltf2cpp`),
but it can also be written by hand.

- No heap is used. All references point to objects with static storage duration, so there are no lifetime or ownership issues.
- Per-node transforms are embedded in the tree, but ``NodeVisitor`` can replace them at draw time or skip subtrees.

Structures
================================================================================

.. code-block:: cpp

   struct Mesh {
     const Primitive *primitives;   // each primitive has its own material
     uint16_t primitiveCount;
     uint16_t flags;                // reserved. 0 for now
   };

   // transform before composition (glTF translation / rotation / scale; transform = T * R * S)
   struct NodeTRS {
     vec3f translation;
     float rotation[4];             // unit quaternion x, y, z, w
     vec3f scale;
   };

   struct Node {
     const char *name;              // may be nullptr
     mat4f transform;               // local transform from the parent
     const Mesh *mesh;              // may be nullptr
     const Node *const *children;   // may be nullptr if childCount == 0
     uint16_t childCount;
     uint16_t flags;                // reserved. 0 for now
     const NodeTRS *trs;            // what an animation starts from (gfx3d/rig.hpp). may be nullptr
     const Skin *skin = nullptr;    // the skeleton of the node's mesh (gfx3d/rig.hpp), or nullptr
   };

   // glTF's skin: the joints of SkinVertex::joints as indices into Scene::nodes
   struct Skin {
     const uint16_t *joints;
     const mat4f *inverseBind;      // per joint; nullptr: identity
     uint16_t jointCount;
     uint16_t flags;                // reserved. 0 for now
   };

   struct Scene {
     const Node *const *roots;
     uint16_t rootCount;
     uint16_t nodeCount;            // reserved: table of all nodes (glTF index order). may be nullptr / 0
     const Node *const *nodes;
   };

.. code-block:: cpp

   // hand-written example: a root with 2 children
   static const g3::Node wheelL = {"WheelL", g3::mat4f::translation(-1, 0, 0), &wheelMesh, nullptr, 0};
   static const g3::Node wheelR = {"WheelR", g3::mat4f::translation(1, 0, 0), &wheelMesh, nullptr, 0};
   static const g3::Node *const carChildren[] = {&wheelL, &wheelR};
   static const g3::Node car = {"Car", g3::mat4f::identity(), &bodyMesh, carChildren, 2};
   static const g3::Node *const roots[] = {&car};
   static const g3::Scene scene = {roots, 1};   // trailing reserved members can be omitted and become 0 / nullptr

Reserved for Future Extensions
--------------------------------------------------------------------------------

The model structures have reserved members so that morph targets and additional material parameters
can be added later. Generated headers use positional initialization, so since ``MODEL_FORMAT_VERSION`` 1
members are **only ever appended at the end**. In headers generated before a member was added, that member is 0, and every added member
means "0 = unused". gltf2cpp output does a ``static_assert`` on the required generation, so using a new generated header with an old library
stops at compile time. The renderer does not read reserved members
(``Material::shader``, added in generation 2, is not reserved; it is used by :doc:`shader`.
``Material::normalMap`` and ``VertexBuffer::tangents``, added in generation 3, are read only by custom shaders.
``VertexBuffer::weights`` and ``Node::skin``, added in generation 4, are read by skinning and by :doc:`rig`.
``Primitive::clusters`` and ``clusterCount``, added in generation 5, are read by ``putPrimitive()``, :ref:`mesh-clusters`).

- In what used to be padding (no cost): ``Material::alphaCutoff`` / ``wrap`` / ``shininess``,
  ``Primitive::flags``, ``Mesh::flags``, ``Node::flags``, ``Scene::nodeCount``.
- ``Node::trs``: T / R / S before the transform is composed. An animation of :doc:`rig` moves these components. gltf2cpp outputs it for nodes
  given as TRS; it is nullptr for nodes given as a matrix, which are not animated.
- ``Scene::nodes``: table of all nodes (glTF index order). glTF animation channels and skins refer to nodes by index through it.

Morph targets are expected to be appended as arrays at the end when needed (``rig::Path::WEIGHTS`` is reserved for their channels).
The padding in ``VertexBuffer`` and ``FixedVertex`` is in the middle; inserting members there would
break the hand-written ``{count, vertices}`` form, so it is left as is (``VertexBuffer::tangents`` and ``weights`` are appended after ``bias``).
