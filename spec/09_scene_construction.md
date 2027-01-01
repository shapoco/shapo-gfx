# Scene construction

## Sequence

1. `beginScene()` resets the triangle buffer, the layers, the matrix stack and the
   current matrix.
2. Set up the camera and lights with the matrix functions, then add primitives.
3. `endScene()`.

## Layers

A scene is a sequence of layers, and **every layer is drawn in front of the layers
opened before it**; the application guarantees this by adding its geometry back to
front. Inside a layer the usual depth resolution applies. A scene that never calls
`beginLayer()` is a single layer and behaves exactly as one that predates them.

- `beginLayer(flags)` closes the current layer and opens a new one. The layer is
  created when its first primitive arrives, so an empty one costs nothing. When
  `SHAPOGFX3D_LAYER_MAX` layers are already in use the call is ignored and counted
  in `Stats::layersDropped`; the primitives stay in the current layer.
- `endLayer()` closes the current layer. What follows goes into a new layer with
  the default flags, still in front of everything before it (once
  `SHAPOGFX3D_LAYER_MAX` layers exist, it stays in the last layer, with that layer's
  flags).
- `LayerFlags::NO_DEPTH`: the layer carries no depth at all. Its primitives are
  drawn in the order they were added (the later one wins), its records hold no
  depth plane (12 bytes less each, 8 with `SHAPOGFX3D_DEPTH_BITS=16`) and it is not sorted. Use it for geometry that
  is already ordered back to front; `setDepthBias()` has no effect in it.

Layer order is resolved where spans meet (see [`render()`](12_rendering_pipeline.md#render)), before any depth is compared, so it
also settles the order of primitives for which the depth comparison gives the wrong one,
such as a polygon that spans a large depth range and what stands on it. Surfaces of one
layer that really pass through each other are the subject of
[Intersecting surfaces](12_rendering_pipeline.md#intersecting-surfaces-shapogfx3d_intersect).

## Primitive processing

`putPrimitive()` decomposes the primitive into triangles and performs per-vertex
lighting (Gouraud shading), transformation and projection immediately. The results
are stored in the triangle buffer and rasterized later by `render()`, which may be
called several times for different regions and targets.

Vertices shared by several triangles of one primitive are transformed once thanks to
a direct-mapped vertex cache (64 entries) invalidated at the start of each primitive.
An entry also keeps the vertex's fixed-point position and the sides of the screen it
lies beyond, computed when the first triangle that passes back-face culling needs them.

Triangles are discarded at this stage when they cross or lie in front of the near
plane (no clipping), when back-face culling applies, when they lie wholly beside,
above or below the screen (or the rows of [`setBuildRows()`](#building-in-bands)) or cover no scanline of it, when
the triangle buffer has no room left for their record (`Stats::triDropped`), or when
one of their indices is outside the vertex buffer (`Stats::badIndices`). The index check makes it safe to draw
data of unverified origin.

### Clusters

`Primitive::clusters` divides the indices of a `TRIANGLES` primitive into consecutive
runs, each with a sphere around its triangles and a cone around the normals of their
windings (`MeshCluster`, 24 bytes). `putPrimitive()` skips a run without reading its
indices and vertices when the sphere lies wholly beyond a side of the screen, the rows
of `setBuildRows()` or the near plane, or when all of its triangles face away: with `v`
from the viewer to the center, `v . axis >= |v| sin(half angle) + radius` (for an
orthographic projection `v` is the view direction and the radius does not count). The
planes and the viewer are brought into the space of the vertices once per primitive, so
any affine matrix is handled, one that mirrors included. The tests err on the side of
drawing: the records, and so the picture, are those without clusters.

Indices beyond the last cluster are processed as usual. The cone is not used for
`DOUBLE_SIDED` materials, and no cluster is skipped where the bounds do not tell: with a
vertex shader, on a skinned buffer while `setSkin()` is in effect, and while a depth map
is open, which also takes what the camera does not see. The bounds are trusted: wrong
ones make triangles disappear. The tests are done in `float` in every build.
`gltf2cpp --clusters` generates them (see [Tools](14_tools.md#gltf2cpp)).

### Building in bands

`setBuildRows(y, rows)` restricts what is stored to the primitives that reach the rows
`[y, y + rows)` of the screen (clipped to it). It is kept until the next call, over
`beginScene()` too; `init()` sets the whole screen. A frame whose triangles do not fit in the arena
is then drawn in bands: for each, `setBuildRows()`, the same calls from `beginScene()`
to `endScene()`, `beginRender()`, `render()` for the rows of the band only, and
`endRender()`. The records are those of the whole scene (they are not clipped to the
band), so the bands together are the picture of the whole, byte for byte.
Rows outside the band lack triangles and must not be rendered. Exceptions and costs:

- All vertices are computed once per band, except those of clusters outside it.
- A depth map is cleared and drawn again in every band.
- `putMetaballs()` picks its cell size by the memory left, which differs from band to
  band; where that is short the bands may not fit together.
- `getStats()` tells about the band last built.

Nothing is carried over from one band to the next, so an application may also build a
different scene in each, such as the moment that belongs to those rows (a slit scan). The
bands are then not the picture of one scene, and it is up to the application how they fit
together.

## Shapes

The shape functions generate geometry on the fly and feed it to `putPrimitive()`:
parametric surfaces (plane, sphere, cylinder, cone, torus) are emitted as
`TRIANGLE_STRIP`s one band at a time in chunks of 16 segments from a stack buffer of
34 vertices; disks and caps are `TRIANGLE_FAN`s; the icosphere emits one strip per row
of each subdivided icosahedron face. Sines and cosines are tabulated once per call, so
regenerating a shape every frame costs little more than drawing a stored mesh (the
vertices shared between chunks are shaded twice). Segment counts are clamped to
3..64 (`segmentsV` of `putSphereUV()` to 2..64), subdivisions to 1..64 and the icosphere level to 0..4. `putCube()` emits one
`TRIANGLES` primitive per quad.

Conventions: shapes are centered at `center` with their axis along +Y, normals point
outward and front faces are counter-clockwise, so single-sided materials show the
outside. UVs: sphere u = longitude around +Y starting at +X towards +Z, v = 0 at the
north pole; the icosphere uses the same equirectangular mapping with the seam and the
poles handled per face; cylinder/cone side u = around the axis, v = 0 at the top; plane
u along +X, v along +Z; disk u/v = bounding square; torus u = around the ring, v =
around the tube. All shape vertices are white (`VERTEX_WHITE`).

## Metaballs

```c++
struct Metaball {
  vec3f center;         // in the space of the current matrix
  float radius;         // <= 0: not in use, skipped
  float strength = 1;   // negative: dents the others
};
struct MetaballParams {
  float cellSize = 0;   // 0: a third of the largest radius
  float reach = 2;      // of the field, in radii (1.1 .. 4)
  bool flat = false;    // a normal per facet
};
```

`putMetaballs()` puts the common surface of the balls of an array as triangles of the
current material. The array may have gaps: elements with a radius of 0 or less, a
strength of 0 or numbers that are not finite are skipped. With R = `radius` x `reach`, the field of a ball at the
distance d is `strength` x ((1 - d²/R²) / (1 - 1/`reach`²))², 0 beyond R; the surface runs
where the sum is 1, so a ball alone with the strength 1 is the sphere of its radius.

The field is sampled at the corners of cubic cells, on a lattice that is fixed in the
space of the current matrix, and meshed by surface nets: a vertex in each cell that the surface
passes through, and a quad across each lattice edge whose ends lie on different sides.
Each vertex is moved onto the surface by one step of Newton's method (half a cell at
most) and gets the slope of the field as its normal; with `flat` every quad gets
the normal of its own diagonals. Texture coordinates are 0 and colors white. Triangles
go through `putPrimitive()`, so shaders, lights, depth maps and culling apply. The
calculation is in `float` in every build.

Two slices of samples and the vertices of two layers of cells are held at a time, in
the free part of the triangle buffer (see [Triangle buffer](11_memory_management.md#triangle-buffer)).
The function estimates what the working memory and the triangles take and
enlarges the cells by 2^(1/4) (19%) at a time until that fits. If the estimate turns out too small,
everything put so far is taken back and larger cells are tried, so the surface may be
coarse but has no holes. It should be called early in the scene, while most of the buffer is
free. The return value is the cell size used, or 0 when nothing was put: without a
usable ball of positive strength, or without room for the largest cells, which counts one
`Stats::triDropped`.

## Points and lines

`POINTS`, `LINES`, `LINE_STRIP` and `LINE_LOOP` are processed without lighting,
texturing or culling: the vertex color is `diffuse` (times `Vertex::color` with
`VERTEX_COLOR`, pre-multiplied by the opacity for `ADD`). Lines are clipped against the
near plane in view space (a segment with one end behind the plane is shortened; the
color is interpolated at the cut); points behind it are dropped. Both are stored in the
triangle buffer (one record each, counted in `Stats::triCount`; never textured, so
they use one of the smaller layouts) and turned into spans by `render()`:

- A line covers, on each pixel row it crosses, either the single pixel at the row center
  (steep lines) or the run of columns whose centers map into that row (shallow lines), so
  the coverage is that of a Bresenham line with both end points drawn. Depth and color are
  interpolated along the run.
- A point is an axis-aligned square of `pointSize()` pixels centered on the projected
  position.

Their spans go through the same opaque / translucent lists as triangle spans, so lines are
hidden by nearer surfaces (hidden-line removal) and blended with `ALPHA` / `ADD` like any
other primitive. Line width is fixed at one pixel.

## Depth bias

`setDepthBias(bias)` adds `bias` to the NDC depth (range -1..1) of every primitive emitted
afterwards; negative values bring them nearer. A layer with `LayerFlags::NO_DEPTH`
stores no depth, so the bias does nothing there. Its purpose is drawing wireframes or
markers on top of coplanar polygons without z-fighting (e.g. `-0.002`). It applies to
triangles as well.

## Vertex colors

With `MaterialFlags::VERTEX_COLOR` the lit color (ambient + diffuse terms, or the plain
diffuse color without lights) is multiplied by `Vertex::color` (RGB, 0..255). The alpha
of the vertex color is ignored; translucency is per material.

## Static scenes

`Mesh`, `Node` and `Scene` describe a model as plain aggregates so that a whole model
(vertices, indices, textures, materials, nodes) can be `static const` data in flash,
typically generated by `bin/gltf2cpp`. `putMesh()` draws every primitive with its own
material. `putNode()` pushes the state, multiplies the current matrix by the node's
transform, draws its mesh, recurses into the children and pops; `putScene()` does this
for every root. The optional `NodeVisitor` is called before each node with a copy of
its local transform: it may modify the transform (animation) or return `false` to skip
the node and its subtree. When the state stack (16 levels) is full the subtree is
skipped and counted in `Stats::nodesDropped`, so deep or malformed trees cannot corrupt
the matrix stack.

Memory safety of scene data rests on three points: all references are to static
storage (nothing is owned or freed), every array is paired with its count and the
traversal never reads past it, and the index check in `putPrimitive()` bounds every
vertex access.

**Room for later features** (skinning, keyframe animation, morph targets, more
material parameters): as in `rig`, generated headers initialize the model structures
by position, so from `MODEL_FORMAT_VERSION` 1 on members are only appended, a header
generated before a member leaves it zero, and zero means "not used" for every
appended member; a generated header `static_assert`s on the version it needs. The
renderer reads none of the reserved members. (Version 2 appended `Material::shader`,
which it does read; version 3 `Material::normalMap` and `VertexBuffer::tangents`,
which only custom shaders read; version 4 `VertexBuffer::weights`, which the
renderer reads with `SHAPOGFX3D_SKIN`, and `Node::skin`, which `gfx3d/rig.hpp`
reads; version 5 `Primitive::clusters` and `clusterCount`, which the renderer reads.) Where padding was, it holds them for
free: `Material::alphaCutoff` / `wrap` / `shininess` (alpha test threshold, texture
wrap modes, specular exponent), `Primitive::flags` (per-primitive options; `type` and
`indexCount` moved next to it, so a `Primitive` is 24 bytes with its clusters), `Mesh::flags`,
`Node::flags` and `Scene::nodeCount`. Appended: `Node::trs`, the translation /
rotation / scale the transform was composed from (what an animation changes one
component of; gltf2cpp emits it for nodes given as TRS, nullptr for a matrix), and
`Scene::nodes`, every node in the order of the source file, which is what glTF
animation channels and skins refer to. Skins and animations are now such
appended data with a run-time state object of their own (`rig::Instance`, see
[3D skeletal animation](13_3d_skeletal_animation.md)); morph targets would be the
same.
`VertexBuffer` and `FixedVertex` keep their padding: it lies after `vertexCount` /
before `color`, where a member would break the hand-written `{count, vertices}`
idiom. `VertexBuffer::tangents` is appended after `bias` instead.

## Lighting

```
color = ambient * environmentLight                 (if the environment light is enabled)
      + diffuse * parallelLight * max(0, n . -L)   (if the parallel light is enabled)
```

Without lights the vertex color is `diffuse`. For `BlendMode::ADD` the color is
pre-multiplied by the opacity. Vertex colors are interpolated linearly across each
span and modulate the texel when a texture is present.

Without `SHAPOGFX3D_GOURAUD` the lit color of the first vertex of each triangle
(the first end point of each line) is used for all of it, so the interpolation above does not happen.

Vertex normals must be unit length. When the upper 3x3 of the current matrix is a
rotation times a uniform scale (the usual case), the light direction is transformed
into model space once per primitive and `n . -L` is a single dot product per vertex;
otherwise (non-uniform scale, shear, or environment mapping) the normal is transformed
to view space and normalized per vertex.

## Environment mapping

A material with `TEXTURE | ENV_MAP` is a mirror of its surroundings: the texture holds
the environment in every direction of the world, and the texture coordinates come from
the reflection of the view vector at the vertex (`Vertex::uv` is ignored). `I` is the
unit vector from the eye to the view-space vertex position, `n` the unit view-space
normal, `R = I - 2 (n . I) n`, then turned into the world's axes. The reflection
depends on the vertex position, so a flat face whose vertices share a normal still
gets a gradient across it under perspective.

**The map.** With `R` in the world (+Y up),

```
(u, v) = (0.5 + atan2(R.z, R.x) / (2 pi), acos(R.y) / pi)
```

which is the equirectangular projection (longitude and latitude): straight up is the
whole top edge of the texture, the horizon its middle row, straight down the whole
bottom edge. `+X` is at the center, `+Z` at `u = 0.75`, `-Z` at `u = 0.25`, and `-X` at the
left and right edges, which meet. This is the orientation three.js and Blender use for
such pictures. Width and height are any powers of two; a `W x H` texel is `2 pi / W` by
`pi / H` radians at the horizon (square at 2:1) and narrower by the cosine of the
elevation elsewhere. `envMapUV()` and `envMapDir()` (`math3d.hpp`) convert between
directions and coordinates; a map is filled by evaluating the environment at
`envMapDir((i + 0.5) / W, (j + 0.5) / H)`. The environment is infinitely far away: the
map does not depend on where the surface is. The renderer replaces the `atan2()` and
the `acos()` by polynomials (one division and one square root per vertex) that are good
to 0.04 degrees.

**The world's axes.** The current matrix is the camera times the object's pose, so the
renderer has to be told which part is the camera: `setEnvironmentMapAxes()` takes the
axes of the current matrix for the world's, and is called where a light in world
space would be set. `lookAt()` calls it by itself while the stack is empty. The axes
stay set until the next call, over `beginScene()` too; until the first call they are
those of the view, so the reflections turn with the camera.

**Accuracy.** The coordinates are interpolated linearly across each triangle (with the
perspective correction of any texture), while the true course of the reflections in the
map is curved; a large flat mirror close to the camera needs subdividing. Three places
of the map need care, all handled when the triangle is added:

- The seam: the vertices of a triangle are moved by whole turns so that the
  interpolation takes the shorter way around. The texture repeats horizontally.
- The poles: the azimuth jumps at the zenith and at the nadir. When a triangle contains
  one (its azimuths add up to a whole turn), or one vertex is more than four times
  nearer to a pole than the other two, that vertex takes the azimuth in the middle of
  the others. These keep theirs, so the edge between them agrees with the neighboring
  triangle; details right at a pole are smeared within the triangle.
- The top and bottom edges: `v` is kept half a texel inside, since the rows repeat too.

A triangle whose reflections span no more than an eighth of a turn, away from the seam,
is passed on after a comparison of the three `u`. No memory is used.

**The former projection (deprecated).** Up to version 1.31 the map was a disc inscribed
in a square texture, with straight down at the center and straight up on the rim:
`(u, v) = 0.5 + (R.x, R.z) / (2 sqrt(R.x^2 + R.z^2 + (1 - R.y)^2))`.
`SHAPOGFX3D_ENV_MAP_DISC=1` brings it back, for the renderer and for `envMapUV()` and
`envMapDir()`, with the correction of triangles over the zenith it had. It is deprecated
and will be removed; compiling the library with it prints a message. Nothing detects a
map of the wrong projection, it just looks wrong. `bin/envmap2equirect` converts the
pictures (see [Tools](14_tools.md#envmap2equirect)).

## Textures

Any enabled format. Texels are fetched through a format-specific sampler and
converted to 5/6/5 before modulation: GRAY1 becomes white or black, RGB444 and
ARGB4444 are expanded, RGB565_SWAPPED is byte-swapped, RGB565 is taken as it is. An
ARGB4444 texture supplies a
per-texel alpha `a4` (0..15); the triangle becomes translucent, and a material with
`BlendMode::NONE` is rasterized as `ALPHA` with `opacity = a4 / 15`, while `ALPHA`
and `ADD` multiply their opacity by `a4 / 15`. Texel alpha 0 skips the pixel.

An opaque flat span (`BlendMode::NONE`, equal vertex colors) whose color is white
and whose texture has the target's own format (RGB565_SWAPPED into an RGB565_SWAPPED
buffer, RGB565 into RGB565) is the texels themselves: the rasterizer copies them
(`SoftTex::fetchRawNext()`) without the unpacking and the color multiply of the
general loop, which costs about twice the time per pixel on an ESP32-P4 (so a ground
that needs a few shades is better drawn from pre-shaded copies of its texture, all
with white vertices, than with a tinted material). It is not taken at
perspective correction level 2, whose texture coordinates are evaluated per
sub-span.

## Fog (`SHAPOGFX3D_FOG`)

`enableFog(color, start, end)` and `enableFogExp(color, density, squared)` blend the
primitives towards `color` by their distance `d` along the view axis (view-space `-z`,
OpenGL's eye-plane distance), with the factor

| Mode | Factor `f` (0: none, 1: the fog color alone) |
|---|---|
| `LINEAR` | `(d - start) / (end - start)`, limited to 0..1 |
| `EXP` | `1 - exp(-density d)` |
| `EXP2` | `1 - exp(-(density d)^2)` |

`disableFog()` turns it off (`fogMode()` is then `NONE`). The settings are read by
`beginRender()` together with the projection, so a change applies from the next
frame; perspective and orthographic projections both work. Primitives of a layer
with `LayerFlags::NO_DEPTH` and the background are not fogged: a scene sets its clear
color (or the sky it draws under the 3D picture) to the fog color. How each kind of
span takes the fog:

- an opaque span: `c + (fog - c) f`;
- a translucent (`ALPHA`) span: the same, weighted by its opacity, so the pixels
  behind it are fogged by their own spans; an ARGB4444 texel's alpha weighs the fog too;
- an additive (`ADD`) span fades instead: `c (1 - f)`, the fog adding nothing;
- a span of a custom shader: the shader draws, then the fog is blended over its
  pixels, unless the shader has `ShaderFlags::NO_FOG` or the span is additive (see
  [Custom shaders](10_custom_shaders.md#fog-and-depth-maps)).

How the renderer computes it: [Fog in `render()`](12_rendering_pipeline.md#fog-in-render).

## Depth maps (`SHAPOGFX3D_DEPTH_MAP`)

A depth map is a depth buffer of the application's (`DepthMap::pixels`, `width` x
`height`, 16 bits per texel) that the renderer draws while the scene is built, from
another point of view: with a projection along a light, a shadow map, which span
shaders read ([Custom shaders](10_custom_shaders.md#fog-and-depth-maps)). The scene
renderer itself has no depth buffer; this one is drawn triangle by triangle as they
are added.

- `beginDepthMap(map)`, after `beginScene()` where the current matrix holds the
  camera, clears the map to 0xFFFF and opens it: `map.matrix` maps the coordinates of
  that current matrix (the world's) to the map's clip space, typically the projection
  times the view of the light. Each texel holds the depth of the nearest triangle as
  the map's NDC z from -1..1 mapped to 0..65535 (smaller is nearer).
- Every triangle added from then on, up to `endDepthMap()` or `endScene()`, is drawn
  into the map as well, by its vertices in view space (any transform, shape, mesh or
  vertex shader), covering the texels whose centers it covers. Points and lines are
  not drawn. Triangles with a vertex behind the map's viewer (`w <= 0`) are left out.
- `setDepthMapFlags(flags)` applies to the triangles that follow and may change at any
  time (`DepthMapFlags::WRITE` at `beginDepthMap()`):

  | Flag | |
  |---|---|
  | `WRITE` | draw them into the map |
  | `INCLUDE_ADD` | also those of materials with `BlendMode::ADD` (left out otherwise) |
  | `MAP_ONLY` | into the map only, not into the scene: stand-ins that cast shadows |
  | `CULL_FRONT`, `CULL_BACK` | leave out the triangles whose projection into the map is counter-clockwise (facing the map's viewer) or clockwise |

  The texture's alpha is ignored: a triangle covers what it covers. `CULL_FRONT`
  keeps the faces turned away from the light, the "second depth" that lets a lit face
  never shadow itself.
- `beginRender()` fills in `map.screenToMap`: the projective map from screen
  coordinates (x, y in pixels, the NDC depth of the screen, 1) to the map's homogeneous
  coordinates (x, y in texels, depth 0..65535, w), column-major. With `map.tiles` set
  (`tileBytes()` of memory) it also writes the nearest and the farthest depth of each
  square of `DepthMap::TILE` x `TILE` texels, pairs row by row, from what the renderer
  drew (a tile it drew nothing into holds 0xFFFF twice).
- `Stats::depthMapTriangles` counts the triangles given to the map, culled ones too.

The map and its tiles must stay valid until `endRender()`. The map is drawn on the
core that builds the scene; it costs a vertex transform per vertex and the texels of
each triangle.
