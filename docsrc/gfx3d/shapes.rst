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

Choose segment counts so as not to exceed the triangle buffer (``Stats::triBytes`` / ``triBytesTotal``).
