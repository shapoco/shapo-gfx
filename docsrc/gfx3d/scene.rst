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
     const NodeTRS *trs;            // reserved (for animation). may be nullptr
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

The model structures have reserved members so that skinning, keyframe animation, morph targets and additional material parameters
can be added later. Generated headers use positional initialization, so since ``MODEL_FORMAT_VERSION`` 1
members are **only ever appended at the end**. In headers generated before a member was added, that member is 0, and every added member
means "0 = unused". gltf2cpp output does a ``static_assert`` on the required generation, so using a new generated header with an old library
stops at compile time. The renderer does not read reserved members
(``Material::shader``, added in generation 2, is not reserved; it is used by :doc:`shader`.
``Material::normalMap`` and ``VertexBuffer::tangents``, added in generation 3, are read only by custom shaders).

- In what used to be padding (no cost): ``Material::alphaCutoff`` / ``wrap`` / ``shininess``,
  ``Primitive::flags``, ``Mesh::flags``, ``Node::flags``, ``Scene::nodeCount``.
- ``Node::trs``: T / R / S before the transform is composed. Animation moves one of these components. gltf2cpp outputs it for nodes
  given as TRS; it is nullptr for nodes given as a matrix.
- ``Scene::nodes``: table of all nodes (glTF index order). glTF animation channels and skins refer to nodes by index,
  so this is the groundwork for them.

Skins, morph targets and the animations themselves are expected to be appended as arrays at the end when needed, with run-time state
held by separate objects. The padding in ``VertexBuffer`` and ``FixedVertex`` is in the middle; inserting members there would
break the hand-written ``{count, vertices}`` form, so it is left as is (``VertexBuffer::tangents`` is appended after ``bias``).

``mat4f`` is an aggregate, so it can also be initialized with ``{{16 floats}}`` (column-major). gltf2cpp outputs this form.

Drawing Functions
================================================================================

.. csv-table::
   :header: "Member", "Description"

   "``void putMesh(const Mesh &)``", "Draws all primitives, each with its own material"
   "``void putNode(const Node &, NodeVisitor *visitor = nullptr)``", "``pushState()`` → (visitor) → ``transform(node.transform)`` → mesh → recurse into children → ``popState()``"
   "``void putScene(const Scene &, NodeVisitor *visitor = nullptr)``", "``putNode()`` on all roots"

When the state stack (16 levels) is full, the node and everything below it is skipped and counted in ``Stats::nodesDropped``.
Trees that are too deep or broken data never corrupt the matrix stack.

NodeVisitor
================================================================================

.. code-block:: cpp

   class NodeVisitor {
    public:
     virtual ~NodeVisitor() = default;
     // Called just before node is drawn. local is a copy of the node's local transform; modifying it
     // affects drawing in this frame. Returning false skips the node and its descendants.
     virtual bool onNode(const Node &node, mat4f &local);
   };

Example of finding parts by node name to rotate or hide them:

.. code-block:: cpp

   class Animator : public g3::NodeVisitor {
    public:
     float angle = 0;
     bool showWheels = true;
     bool onNode(const g3::Node &node, g3::mat4f &local) override {
       if (!node.name) return true;
       if (std::strcmp(node.name, "Blades") == 0) {
         local = local * g3::mat4f::rotation(angle, {0, 0, 1});  // rotate about the local axis
       } else if (!showWheels && std::strncmp(node.name, "Wheel", 5) == 0) {
         return false;
       }
       return true;
     }
   };

   Animator anim;
   anim.angle = t * 2.0f;
   g3d.putScene(windmill::scene, &anim);

Generated headers also contain named node constants (such as ``windmill::node_Blades``),
so a subtree alone can be drawn elsewhere (``g3d.putNode(windmill::node_Blades)``).

Memory Safety
================================================================================

Static scene data does not use ownership management such as ``shared_ptr``. Safety is ensured by the following 3 points.

1. Everything referenced is in static storage (never freed).
2. Arrays are always paired with a count, and traversal never goes beyond that range.
3. ``putPrimitive()`` checks indices against the vertex count and discards out-of-range triangles (``Stats::badIndices``).

``gltf2cpp`` also validates index ranges, the vertex count limit (65535) and texture sizes at generation time.
