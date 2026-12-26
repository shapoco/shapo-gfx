Basic Shapes
################################################################################

``Graphics3D`` has functions that draw basic shapes directly. All are drawn with the current material,
generating vertices on the spot each time and passing them to ``putPrimitive()``.

They suit simple geometric objects. For people, animals and other organic shapes, a model made in a tool such as Blender and
converted from glTF is recommended instead ("Characters: Model Them in a 3D Tool" in :doc:`../tools/gltf2cpp`).

Common Conventions
================================================================================

- Shapes are centered at ``center`` with the axis along **+Y**. Use ``rotate()`` to change the orientation.
- Normals point outward and front faces are counterclockwise. With a single-sided material, the outside is visible.
- Segment counts are clamped to 3 to 64 (``segmentsV`` of ``putSphereUV()`` to 2 to 64), subdivision counts to 1 to 64 and icosphere levels to 0 to 4.
- Vertex colors are white (``VERTEX_WHITE``).

Function List
================================================================================

.. csv-table::
   :header: "Function", "Description", "UV"

   "``putCube(center, size, divs = 1)``", "Box. ``divs`` is the number of divisions per edge of each face", "(0,0) to (1,1) per face"
   "``putPlane(center, sizeX, sizeZ, divsX = 1, divsZ = 1)``", "Rectangle in the XZ plane (facing +Y, single-sided)", "u along +X, v along +Z"
   "``putDisk(center, radius, segments = 16)``", "Disk in the XZ plane (facing +Y, single-sided)", "Mapped to the bounding square"
   "``putSphereUV(center, radius, segmentsU = 16, segmentsV = 8)``", "Latitude-longitude sphere", "u = longitude (from +X toward +Z), v = 0 at the north pole (+Y), 1 at the south pole"
   "``putIcosphere(center, radius, level = 2)``", "Sphere made by subdividing an icosahedron (20 x 4^level triangles)", "Same equirectangular projection as putSphereUV. The seam and poles are corrected per face"
   "``putCylinder(center, radius, height, segments = 16, heightDivs = 1, caps = true)``", "Cylinder", "Side: u = circumferential, v = 0 at the top, 1 at the bottom. Caps are the same as the disk"
   "``putCone(center, radiusBottom, radiusTop, height, segments = 16, heightDivs = 1, caps = true)``", "Truncated cone. ``radiusTop = 0`` gives a cone; equal radii give a cylinder", "Same as putCylinder"
   "``putTorus(center, majorRadius, minorRadius, majorSegments = 24, minorSegments = 12)``", "Torus", "u = along the major circle, v = around the tube"
   "``putMetaballs(balls, count, params = {})``", "Balls that flow together, as one surface (see `Metaballs`_)", "None (0, 0)"
   "``putLine(a, b)``", "Line segment (no lighting, 1 px)", "None"
   "``putWireCube(center, size)``", "12 edges of a box (lines)", "None"

.. code-block:: cpp

   g3d.setMaterial(matChrome);
   g3d.pushState();
   g3d.translate(0, 0.5f, 0);
   g3d.rotate(t, 0, 1, 0);
   g3d.putTorus({0, 0, 0}, 1.0f, 0.35f, 24, 12);
   g3d.popState();

   g3d.setMaterial(matWood);
   g3d.putCylinder({2, 0, 0}, 0.3f, 2.0f, 12);       // pillar
   g3d.putCone({2, 1.3f, 0}, 0.6f, 0.0f, 0.8f, 12);  // roof

Metaballs
================================================================================

``putMetaballs()`` draws balls that flow together where they come close, like drops of a liquid. It takes an array of ``Metaball``
and makes one surface around all of them, as triangles of the current material, anew in every call. The balls can therefore
move, grow and shrink from frame to frame.

.. code-block:: cpp

   gfx3d::Metaball balls[8];
   for (int i = 0; i < 8; i++) balls[i] = {position(i, t), 0.3f};
   balls[7].strength = -1;  // dents the others

   gfx3d::MetaballParams params;
   params.cellSize = 0.12f;

   g3d.beginScene();
   g3d.setMaterial(matLiquid);
   g3d.putMetaballs(balls, 8, params);  // first: it uses the free part of the triangle buffer
   // ... the rest of the scene

The Balls
--------------------------------------------------------------------------------

.. csv-table::
   :header: "``Metaball``", "Meaning"

   "``vec3f center``", "Center, in the space of the current matrix"
   "``float radius``", "Radius of the ball when no other is near. **0 or less: the element is not in use and is skipped**"
   "``float strength = 1``", "Factor of the ball's field. Larger: the ball bulges and joins others from further away. Negative: it dents them, and cannot be seen alone"

The array may have gaps: a program that keeps its drops in a fixed array sets the radius of a free element to 0.
Elements that are skipped cost nothing and do not end the list.

Each ball has a field that falls from its center to 0 at ``radius`` x ``reach``. The surface runs where the sum of the fields is 1.
A ball alone with a strength of 1 is a sphere of its ``radius``, whatever the other parameters are. A ball with a strength well below 1
disappears unless others are near.

The Parameters
--------------------------------------------------------------------------------

.. csv-table::
   :header: "``MetaballParams``", "Meaning"

   "``float cellSize = 0``", "Edge length of the cubic cells the surface is sampled in, in the units of the current matrix's space. 0: a third of the largest radius"
   "``float reach = 2``", "How far the field of a ball goes, in radii (1.1 to 4). Larger: balls join from further away, with a smoother transition"
   "``bool flat = false``", "``false``: smooth normals, taken from the field. ``true``: one normal per facet, for a cut or low-polygon look"

Halving ``cellSize`` makes about 4 times as many triangles and 8 times as many samples of the field. Balls much smaller than a cell
can fall between the samples and disappear.

Memory: Put Them Early in the Scene
--------------------------------------------------------------------------------

The function needs working memory for two slices of samples and the vertices between them. It borrows the part of the
**triangle buffer** that is still free and gives it back when it returns, so it needs no memory of its own and no compile-time option.
Its triangles go to the same buffer.

**Call it early in the scene, before the buffer fills up.** The order in which opaque primitives are put does not
matter for hiding (translucent ones are blended in the order of :doc:`concepts`), but it decides how much room the metaballs find.

Where the free part is too small for ``cellSize``, the cells are made larger in steps of 19% until the surface fits: it gets
coarser, but has no holes. The function returns the cell size it used, so a program can tell. It returns 0 when it put nothing:
no element in use has a positive strength, or there is no room even for the coarsest surface. The latter also counts in ``Stats::triDropped``.

The estimate of the room is a careful one: when the cells are made larger, about half of the free part stays unused by the triangles.
Primitives put afterwards can use it.

Materials
--------------------------------------------------------------------------------

Lights, fog, blending, ``ENV_MAP`` materials (liquid metal) and custom shaders work as on any other primitive. The texture coordinates are all 0
and the mesh is a new one in every frame, so an ordinary texture cannot be laid on it. A pattern that belongs to the
balls can be made by a vertex shader from the position of the vertex relative to the balls around it: the materials of
the `metaball3d demo <https://github.com/shapoco/sgfx-examples/tree/main/demo/metaball3d>`__ do that.

Cost
--------------------------------------------------------------------------------

The work is done in the update (scene building), on one core, and grows with the number of samples (1 / ``cellSize``\ ³) and triangles (1 / ``cellSize``\ ²).
As an example, the metaball3d demo (8 balls of radius 0.2 to 0.36, ``cellSize`` 0.12, about 700 triangles facing the viewer, water shader) spends in its
whole update about 9 ms on the CoreP4X, 11 ms on the RP2350, 17 ms on the CoreS3 and 18 ms on the CYD.

The function calculates in ``float`` in every build, also with ``SHAPOGFX3D_FIXED_POINT=1``: it works on a core without an FPU
(RP2040), but slowly.

Implementation and Cost
================================================================================

Parametric surfaces (plane, sphere, cylinder, cone, torus) are submitted per latitude band as ``TRIANGLE_STRIP``,
split into chunks of up to 16 segments. Vertices are generated only into a stack buffer for 34 vertices (about 1.1 KB), and
no memory proportional to the shape's size is used. Trigonometric functions are evaluated by building a table of just the segment count
per call before computing the vertices, so regenerating shapes every frame is not much different from drawing prebuilt meshes
(at most, vertices on chunk boundaries are shaded twice).

The icosphere subdivides each face of an icosahedron and submits each face as row-by-row strips.
UVs use the equirectangular projection; when a face straddles the longitude-0 seam, u is made continuous (texture coordinates wrap automatically),
and pole vertices are given the u of the face center.

Triangle count estimates:

.. csv-table::
   :header: "Shape", "Triangles"

   "putCube(divs)", "12 x divs²"
   "putSphereUV(u, v)", "2 x u x v (degenerate at the poles)"
   "putIcosphere(level)", "20 x 4^level (320 at level 2)"
   "putCylinder / putCone(segments, heightDivs, caps)", "2 x segments x heightDivs + caps 2 x segments"
   "putTorus(major, minor)", "2 x major x minor"
   "putMetaballs(cellSize)", "About 3 x surface area / cellSize², half of them facing away"

Choose segment counts so as not to exceed the triangle buffer (``Stats::triBytes`` / ``triBytesTotal``).
