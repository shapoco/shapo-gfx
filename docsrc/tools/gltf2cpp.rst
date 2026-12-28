gltf2cpp: Converting glTF Models to C++ Code
################################################################################

``bin/gltf2cpp`` converts glTF 2.0 (``.gltf`` / ``.glb``) into a header containing a set of ``static const`` data
that can be drawn with ``Graphics3D::putScene()``. There is no memory allocation or RAM consumption at run time.

.. code-block:: sh

   python3 -m pip install -r bin/requirements.txt      # Pillow, numpy, pygltflib
   bin/gltf2cpp robot.glb robot.hpp                     # namespace robot
   bin/gltf2cpp --namespace assets --texformat argb4444 --dither diffusion model.gltf model.hpp

Characters: Model Them in a 3D Tool
================================================================================

For people, animals and other organic shapes, make the model in a 3D modeling tool such as `Blender <https://www.blender.org/>`__,
export it to glTF and convert it with ``gltf2cpp``. This is recommended over assembling the figure at run time from
:doc:`basic shapes <../gfx3d/shapes>` or from vertices computed in the application's code, and it usually gives a
better-looking result:

- The figure can be one smooth surface with a painted texture. One put together from spheres and cylinders shows its
  joints, and its parts run into each other: by default the renderer does not split triangles that intersect,
  and with ``SHAPOGFX3D_INTERSECT=1`` it does so at some cost ("Intersecting Polygons" in :doc:`../gfx3d/concepts`).
- The shape, the skeleton and the motions can be looked at and corrected in the tool, without building the application.
- Motions made with a skeleton play back through :doc:`../gfx3d/rig`.
- The vertices are ``const`` data in flash. ``putSphereUV()`` and the like compute theirs again on every call.

Drawing calls remain a good fit for simple geometric objects, placeholders, and shapes that are computed or change at
run time, such as terrain and effects.

A coding agent can follow the same workflow by driving Blender with a Python script
(``blender -b --python make_model.py``), rendering still pictures of the model to check it from several sides. Keep the source (the
``.blend`` file or the script), the exported ``.glb`` and the conversion command in the project, so that the model can be
edited and converted again.

Tips for the Model
--------------------------------------------------------------------------------

- Make the body one welded mesh, with the limbs growing out of it, instead of parts pushed into each other.
- Keep the triangle count low and let the texture carry the detail. The cat of the rig3d sample has 284 triangles, 21 bones and a
  256 x 128 texture.
- Use textures whose sides are powers of 2.
- Two bones per vertex are often enough (``--max-influences 2``).
- Make each motion an animation of its own, in place, and let the application move the character.
- Animate with bones. Morph targets (shape keys) are not supported.

The `source of that cat <https://github.com/shapoco/sgfx-examples/tree/main/demo/rig3d/assets/cat>`__ is an example to
start from: the ``.blend`` file, the export script and notes on the mesh, the rig and the motions. For the
export settings, see `Example Workflow`_.

Options
================================================================================

.. csv-table::
   :header: "Option", "Default", "Description"

   "``--namespace``", "Input file name", "Namespace enclosing the generated code"
   "``--vertex-format``", "``float``", "``float``: 36-byte ``g3::Vertex``. ``packed``: 16-byte ``g3::PackedVertex`` (quantized coordinates, uv in 1/1024 units, int8 normals, RGB888 color)"
   "``--texformat``", "``auto``", "Texture format. ``auto`` is ``argb4444`` if the image or material uses α, otherwise ``rgb565_swapped``. Any img2cpp format (``rgb565`` etc.) can also be specified"
   "``--dither``", "``none``", "Texture dithering (``none`` / ``diffusion`` / ``pattern``)"
   "``--key-color``", "None", "Color to make transparent in textures"
   "``--max-texture-size N``", "None", "Downscales textures larger than N"
   "``--no-resize-pot``", "Off", "Does not resize to a power of 2; only warns"
   "``--max-influences N``", "4", "Joints per vertex of a skinned mesh (1 to 4; the heaviest are kept)"
   "``--rotation-tolerance DEG``", "0.25", "Animation keys: degrees a rotation may be off where keys are dropped"
   "``--translation-tolerance U``", "1/1000 of the largest mesh", "Animation keys: units a position may be off"
   "``--scale-tolerance S``", "0.001", "Animation keys: how far a scale may be off"
   "``--anim-rate R``", "Picked from the key times", "Ticks per second of the animations"
   "``--no-optimize``", "Off", "Keeps the vertices and triangles as the file has them (`Vertex Order`_)"
   "``--clusters N``", "Off", "Groups the triangles into clusters of about N (8 to 1024; 32 is a good size) with bounds (`Clusters`_)"

Supported glTF Features
================================================================================

.. csv-table::
   :header: "Item", "Handling"

   "Primitive modes", "All modes supported. POINTS / LINES / LINE_LOOP / LINE_STRIP become the ``PrimitiveType`` values of the same names (no lighting, normals are not generated)"
   "POSITION", "Required"
   "NORMAL", "If absent, generated by accumulating face normals into vertices"
   "TEXCOORD_0", "UV (other UV sets are ignored)"
   "COLOR_0", "Stored in ``Vertex::color``; a copy of the material with ``VERTEX_COLOR`` set (``mat<i>Vc``) is used"
   "TANGENT", "``<prefix>Tangents`` (``g3::PackedTangent``, 4 bytes per vertex) on the ``VertexBuffer``. For a primitive of a normal-mapped material without it but with UV, generated from the UV (per-triangle tangents accumulated into vertices, made orthogonal to the normal)"
   "Indices", "``uint16_t``. More than 65535 vertices or out-of-range indices skip that primitive with a warning. Sequential indices are generated for non-indexed primitives"
   "baseColorFactor", "``diffuse`` and ``ambient``"
   "baseColorTexture", "``Texture`` (shared per image). If not a power of 2, resized to the nearest power of 2 (with a warning)"
   "alphaMode", "BLEND → ``BlendMode::ALPHA``. MASK is represented by texel α of an ARGB4444 texture (opaque with a warning if there is none)"
   "normalTexture", "``Texture`` (shared per image) in ``Material::normalMap``, for custom shaders; the renderer does not read it. A ``scale`` other than 1 is warned about and not applied"
   "doubleSided", "``MaterialFlags::DOUBLE_SIDED``"
   "Node transforms", "TRS (including quaternions) or matrix, composed by the tool into a column-major 4x4"
   "Scenes", "All scenes, plus ``scene`` as an alias for the default scene"
   "JOINTS_0 / WEIGHTS_0 (and _1)", "``<prefix>Weights`` (``g3::SkinVertex``) on the ``VertexBuffer``: at most ``--max-influences`` joints per vertex"
   "Skins", "``skin<i>`` (``g3::Skin``) pointed to by the mesh's node (``Node::skin``)"
   "Animations", "``anim_<name>`` (``rig::Animation``). CUBICSPLINE is resampled into LINEAR keys"
   "Unsupported", "Morph targets (dropped with a warning), cameras, lights, KHR extensions (texture transform etc.)"

Output Structure
================================================================================

The namespace contains ``static const`` objects with the following names.

.. csv-table::
   :header: "Name", "Contents"

   "``tex<i>Data``, ``tex<i>``", "Pixel array and ``Texture`` of image i"
   "``mat<i>``, ``mat<i>Vc``", "Material i (``Vc`` is the copy for primitives with vertex colors). ``matDefault`` for primitives without a material"
   "``mesh<i>Prim<j>Vertices`` / ``...Vb`` / ``...Indices``", "Vertex array, ``VertexBuffer``, and index array of the primitive"
   "``mesh<i>Prim<j>Clusters``", "Bounds of the clusters (``g3::MeshCluster``), with ``--clusters``"
   "``mesh<i>Prims``, ``mesh<i>``", "Primitive array and ``Mesh``"
   "``node_<name>`` or ``node<i>``", "Node. Named if the glTF name is usable as an identifier and not duplicated. Children are defined before their parents"
   "``node_<name>Trs``", "T / R / S before composition (``NodeTRS``). Only for nodes given as TRS (``trs`` is nullptr for matrix nodes)"
   "``nodes[]``", "Table of all nodes (in glTF index order). Pointed to by each ``Scene``'s ``nodes`` / ``nodeCount``"
   "``scene<i>``, ``scene``", "Scenes and a reference to the default scene"
   "``NODE_<NAME>``", "Index of each node in ``nodes[]``, for :doc:`../gfx3d/rig`"
   "``skin<i>``, ``skin<i>InverseBind``", "Skins (``g3::Skin``) and their inverse bind matrices"
   "``anim_<name>``, ``animations[]``, ``ANIMATION_COUNT``, ``ANIM_<NAME>``", "Animations (``rig::Animation``), the table of all of them and the index of each"

The ``static_assert`` at the top requires a ``g3::MODEL_FORMAT_VERSION`` that has the members this header initializes
(compilation stops with an older library): 1, 3 when the model has normal maps or tangents, 4 when it has skins, or 5 with ``--clusters``.
A header with animations also includes ``shapoco/gfx3d/rig.hpp`` and checks ``rig::FORMAT_VERSION``. Members reserved for future features (``Material``'s
``alphaCutoff`` / ``wrap`` / ``shininess``, ``Primitive::flags``, ``Mesh::flags``, ``Node::flags``) are written
as 0 ("Reserved for Future Extensions" in :doc:`../gfx3d/scene`).

.. code-block:: cpp

   #include "windmill.hpp"

   g3d.putScene(windmill::scene);              // whole scene
   g3d.putNode(windmill::node_Blades);         // subtree only
   const g3::Mesh *m = windmill::node_Tower.mesh;

For animating parts by node name, see ``NodeVisitor`` in :doc:`../gfx3d/scene`; for playing the animations of the glTF, see
:doc:`../gfx3d/rig`.

Vertex Order
================================================================================

The renderer keeps the vertices it has computed in a small direct-mapped cache (64 entries by default), so the order of
the triangles and the numbers of the vertices decide how often a shared vertex is computed again. The tool merges
vertices that come out equal, puts triangles that share vertices next to each other and numbers the vertices in the
order of use. It prints the number of vertices computed before and after; for the mountain of demo3d's snowy scene (all
of its meshes) that is 1682 and 657.

The triangles of a primitive that blends (``alphaMode`` BLEND) or has an ARGB4444 texture keep their order, because it
shows in the picture; its vertices are still merged and numbered anew. Where opaque triangles of one mesh lie in exactly the
same plane, which of them is seen may change.

Use ``--no-optimize`` when the application refers to vertices or triangles by their place in the file, or when it
draws an opaque model with a blending material of its own.

.. _gltf2cpp-clusters:

Clusters
================================================================================

``--clusters 32`` puts the triangles of a primitive into groups of about 32 neighbors that face similar ways, and writes a bounding sphere and a cone
of normals for each. The renderer then skips groups that are out of sight without computing their vertices (:ref:`mesh-clusters`).

.. code-block:: sh

   bin/gltf2cpp --clusters 32 --vertex-format packed statue.glb statue.hpp

This is for large meshes that are drawn in bands or that reach far beyond the screen. A small model that is entirely in view gets slightly slower,
because the groups share fewer vertices through the vertex cache ("Building the scene (update) is slow" in :doc:`../performance_tuning` has figures).
A cluster takes 24 bytes, for a large mesh of packed vertices about 5% more.

Primitives that keep the order of their triangles (`Vertex Order`_) and skinned ones get no clusters. The option cannot be combined with ``--no-optimize``.

Skins and Animations
================================================================================

Weights
--------------------------------------------------------------------------------

The ``JOINTS_0`` / ``WEIGHTS_0`` (and ``_1``) of a skinned primitive become one ``SkinVertex`` per vertex: the heaviest
joints, at most ``--max-influences``, with weights out of 255 that add up to 255 (the remainder of the rounding goes to
the largest fractions), the largest first. A model without skins is generated as before, with no ``weights``.

Keys
--------------------------------------------------------------------------------

The rate of an animation is the smallest of 24, 25, 30, 48, 50, 60, 100, 120 and 1000 ticks per second that puts every key
within 1 ms of a tick (or ``--anim-rate``). It is lowered with a warning when the last key would not fit 16 bits.
CUBICSPLINE channels are resampled at every tick into LINEAR keys.

Keys are then dropped where the linear interpolation of the ones kept (nlerp for rotations) stays within the tolerance of
every key dropped. A channel that holds the node's own value all along is left out, and one that holds a single value
keeps one key. Rotations are stored as ``Quat16`` (8 bytes) and translations and scales as ``vec3f`` (12 bytes). The tool
prints how many keys it kept: for the cat of the rig3d sample, 1750 of 4712, about 92 KB in all with its texture.

What Is Dropped
--------------------------------------------------------------------------------

Morph targets and their ``weights`` channels are dropped with a warning, and so is a channel of a node given as a matrix
(such a node is not animated). Blender bakes inverse kinematics and constraints into the keys when "Sampling Animations" is on (the default) in the
glTF exporter.

Size Estimates
================================================================================

One vertex is 36 bytes (position 12, normal 12, UV 8, color 4), and an index is 2 bytes.
The tool writes the vertex count, index count, texture count, and approximate byte count in a comment at the end.

Example Workflow
================================================================================

The model of demo3d's "plant by the window" scene is built as follows (``demo/demo3d/make_models.sh`` of sgfx-examples; the paths are of that directory).

.. code-block:: sh

   # generates plant_by_the_window.glb and its textures (output from Blender etc. works the same)
   python3 assets/plant_by_the_window/make_assets.py
   $SHAPOGFX_PATH/bin/gltf2cpp --vertex-format packed --namespace plant_by_the_window_model \
                assets/plant_by_the_window/plant_by_the_window.glb \
                app/model/plant_by_the_window.hpp

When exporting from Blender, use "glTF Binary (.glb)", embed the textures,
and keep +Y up (the default).

The cat of the rig3d sample, a skinned mesh with seven animations, is built with
``--vertex-format packed --max-influences 2`` (``demo/rig3d/make_models.sh``).
