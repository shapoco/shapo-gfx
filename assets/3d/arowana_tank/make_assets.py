#!/usr/bin/env python3
"""Generate arowana_tank.glb, the aquarium of demo3d's "arowana tank" scene,
and the tables its shaders read:

  python3 assets/3d/arowana/make_assets.py      # the fish, its normal map and colors
  python3 assets/3d/arowana_tank/make_assets.py example/common/demo3d/model/arowana_tank_constants.hpp
  bin/gltf2cpp --vertex-format packed --namespace arowana_tank_model \\
      assets/3d/arowana_tank/arowana_tank.glb example/common/demo3d/model/arowana_tank.hpp

A square pillar, dark, stands in a dark room; its middle is a tank with glass
all round, lit by the whole of its ceiling. Meters; y up, the tank's floor at
y = 0, its middle at x = z = 0, the front glass at z = +TANK_Z, which is
where the cameras are (none goes behind the pillar, so what faces only
backwards is left out). Inside: sand that rises to the back, three rocks with
moss, plants, and an arowana that swims round (the fish is assets/3d/arowana/).

The materials that the scene paints with shaders carry what the shaders need
in their vertices, so that they need no vertex shader:

  Sand, Rocks   uv = (x, z), where the caustics fall (the sand's edges seen
                through the glass: (x, y), without caustics); the color is
                (light, kind, caustics): the light from above, how much rock
                (128) or moss (255) instead of sand (0), and how much of the
                caustics reaches the face
  Walls         the water before the dark room, seen through the back and
                the sides: uv = (along the wall, y), red = how bright
  Surface       the water's surface from below: uv = (x, z)

The plants carry what their vertex shader needs in uv: how far above their
root (m), and their own phase of the swaying.

The constants header has the measures, the cameras (the triangles that face
away from all of them are dropped here), the lights of the room, the
caustics, the slopes of the surface's waves and the sand's grain as tiles
that repeat, and the fish's skin: its colors (as indices into a palette of
64) and its normal map in 16 bits a texel, at its full size and at half.
"""

import math
import os
import sys

import numpy as np
import pygltflib
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "arowana_tank.glb")
AROWANA = os.path.join(HERE, "..", "arowana")

# The tank: half its width (x) and depth (z), the glass's height, the water
TANK_X, TANK_Z = 0.70, 0.38
GLASS_TOP = 0.92
# The glass's thickness: the water, the sand and the ceiling light end this
# far inside the outer faces
GLASS = 0.016
IN_X, IN_Z = TANK_X - GLASS, TANK_Z - GLASS
WATER_Y = 0.84
PILLAR_TOP, PILLAR_BOTTOM = 3.4, -1.6

# The fish's way round: a stadium of two half circles about (+-PATH_CX, 0)
# of radius PATH_R, at PATH_Y +- PATH_DY; its speed (m/s)
PATH_CX, PATH_R = 0.30, 0.22
PATH_Y, PATH_DY = 0.50, 0.035
SWIM_SPEED = 0.085

# The air stone the bubbles rise from
STONE = (-0.60, -0.27)

# The camera moves (eye from, eye to, looking at, vertical fov from, to); the
# low one is also seen mirrored, the orbit is given as azimuths
TAKE_FRONT = ((0.0, 0.47, 2.85), (0.0, 0.44, 2.45), (0.0, 0.44, 0.0), 0.56, 0.56)
TAKE_LOW = ((-1.50, -0.42, 2.25), (-1.50, -0.42, 2.25), (-0.04, 0.40, 0.0), 0.64, 0.40)
ORBIT_RADIUS, ORBIT_Y, ORBIT_AZIMUTH, ORBIT_AT_Y, ORBIT_FOV = 2.60, 0.52, 0.95, 0.42, 0.54

# Lights in the room behind the cameras, mirrored in the front glass: rows of
# panels in the ceiling, in a grid. Middle (x, y, z), half width and half
# height (as seen from the glass)
ROOM_LIGHT_XS = (-1.35, -0.45, 0.45, 1.35)
ROOM_LIGHT_ZS = (4.3, 5.5, 6.7)
ROOM_LIGHT_Y = 1.35
ROOM_LIGHTS = [(x, ROOM_LIGHT_Y, z, 0.20, 0.026) for z in ROOM_LIGHT_ZS for x in ROOM_LIGHT_XS]

TILE = 64             # the caustics', the ripples' and the grain's tiles
CAUSTIC_SPAN = 0.25   # meters a repeat of the caustics
GRAIN_SPAN = 0.25

SAND_KIND, ROCK_KIND, MOSS_KIND = 0, 128, 255


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, k):
    return [a[i] + (b[i] - a[i]) * k for i in range(len(a))]


# ---------------------------------------------------------------------------
# Where the cameras are

def eyes():
    out = []
    for k in np.linspace(0.0, 1.0, 5):
        out.append(np.array(mix(TAKE_FRONT[0], TAKE_FRONT[1], k)))
    for sx in (1.0, -1.0):
        out.append(np.array(TAKE_LOW[0]) * np.array([sx, 1.0, 1.0]))
    for a in np.linspace(-ORBIT_AZIMUTH, ORBIT_AZIMUTH, 9):
        out.append(np.array([ORBIT_RADIUS * math.sin(a), ORBIT_Y, ORBIT_RADIUS * math.cos(a)]))
    return out


EYES = eyes()


def faces_an_eye(p, n, margin=0.02):
    return any(np.dot(e - p, n) > margin * np.linalg.norm(e - p) for e in EYES)


# ---------------------------------------------------------------------------
# Meshes and glTF

class Mesh:
    def __init__(self):
        self.pos, self.nrm, self.uv, self.col, self.idx = [], [], [], [], []

    def vertex(self, p, n=(0, 1, 0), uv=(0, 0), color=(255, 255, 255)):
        self.pos.append([float(v) for v in p])
        self.nrm.append([float(v) for v in n])
        self.uv.append([float(v) for v in uv])
        self.col.append([int(round(min(255, max(0, v)))) for v in color] + [255])
        return len(self.pos) - 1

    def tri(self, a, b, c):
        self.idx += [int(a), int(b), int(c)]

    def line(self, a, b, color, color_b=None):
        i = self.vertex(a, (0, 1, 0), (0, 0), color)
        j = self.vertex(b, (0, 1, 0), (0, 0), color if color_b is None else color_b)
        self.idx += [i, j]

    def grid(self, rows, cols, at, cull=True):
        """A sheet of (rows + 1) x (cols + 1) vertices: at(i, j) gives
        (position, normal, uv, color) for i along the rows. Quads that face
        away from every camera are left out."""
        ids = [[self.vertex(*at(i, j)) for j in range(cols + 1)] for i in range(rows + 1)]
        for i in range(rows):
            for j in range(cols):
                a, b, c, d = ids[i][j], ids[i][j + 1], ids[i + 1][j + 1], ids[i + 1][j]
                for t in ((a, b, c), (a, c, d)):
                    p = [np.array(self.pos[k]) for k in t]
                    n = np.cross(p[1] - p[0], p[2] - p[0])
                    if np.linalg.norm(n) < 1e-12:
                        continue
                    if not cull or faces_an_eye((p[0] + p[1] + p[2]) / 3.0, n / np.linalg.norm(n)):
                        self.tri(*t)

    def merge(self, other):
        base = len(self.pos)
        self.pos += other.pos
        self.nrm += other.nrm
        self.uv += other.uv
        self.col += other.col
        self.idx += [base + i for i in other.idx]

    def count(self):
        return len(self.idx)

    def arrays(self):
        # Only the vertices some primitive uses
        used = sorted(set(self.idx))
        remap = {v: k for k, v in enumerate(used)}
        return (np.array([self.pos[i] for i in used], np.float32), np.array([self.nrm[i] for i in used], np.float32),
                np.array([self.uv[i] for i in used], np.float32), np.array([self.col[i] for i in used], np.uint8),
                np.array([remap[i] for i in self.idx], np.uint16))


class Gltf:
    def __init__(self):
        self.blob = bytearray()
        self.views, self.accessors, self.meshes, self.nodes, self.materials = [], [], [], [], []

    def view(self, data):
        while len(self.blob) % 4:
            self.blob.append(0)
        off = len(self.blob)
        self.blob.extend(data)
        self.views.append(pygltflib.BufferView(buffer=0, byteOffset=off, byteLength=len(data)))
        return len(self.views) - 1

    def accessor(self, arr, ctype, atype, normalized=False):
        acc = pygltflib.Accessor(bufferView=self.view(arr.tobytes()), componentType=ctype, count=len(arr), type=atype)
        if normalized:
            acc.normalized = True
        if atype == "SCALAR":
            acc.min, acc.max = [int(arr.min())], [int(arr.max())]
        else:
            acc.min, acc.max = [float(v) for v in arr.min(axis=0)], [float(v) for v in arr.max(axis=0)]
        self.accessors.append(acc)
        return len(self.accessors) - 1

    def material(self, name, double_sided=False):
        pbr = pygltflib.PbrMetallicRoughness(baseColorFactor=[1.0, 1.0, 1.0, 1.0])
        mat = pygltflib.Material(name=name, pbrMetallicRoughness=pbr, doubleSided=double_sided)
        self.materials.append(mat)
        return len(self.materials) - 1

    def node(self, name, mesh, material, mode=4):
        pos, nrm, uv, col, idx = mesh.arrays()
        assert np.abs(uv).max() < 32, f"{name}: uv out of the packed range"
        attrs = pygltflib.Attributes(
            POSITION=self.accessor(pos, pygltflib.FLOAT, "VEC3"),
            NORMAL=self.accessor(nrm, pygltflib.FLOAT, "VEC3"),
            TEXCOORD_0=self.accessor(uv, pygltflib.FLOAT, "VEC2"),
            COLOR_0=self.accessor(col, pygltflib.UNSIGNED_BYTE, "VEC4", normalized=True))
        self.meshes.append(pygltflib.Mesh(name=name, primitives=[pygltflib.Primitive(
            attributes=attrs, indices=self.accessor(idx, pygltflib.UNSIGNED_SHORT, "SCALAR"), material=material,
            mode=mode)]))
        self.nodes.append(pygltflib.Node(name=name, mesh=len(self.meshes) - 1))
        kind = "triangles" if mode == 4 else "lines"
        print(f"  {name}: {len(pos)} vertices, {len(idx) // (3 if mode == 4 else 2)} {kind}")

    def save(self, path):
        gltf = pygltflib.GLTF2(
            asset=pygltflib.Asset(version="2.0", generator="make_assets.py"),
            scene=0,
            scenes=[pygltflib.Scene(name="ArowanaTank", nodes=list(range(len(self.nodes))))],
            nodes=self.nodes, meshes=self.meshes, materials=self.materials,
            samplers=[], accessors=self.accessors, bufferViews=self.views,
            buffers=[pygltflib.Buffer(byteLength=len(self.blob))])
        gltf.set_binary_blob(bytes(self.blob))
        gltf.save(path)


# ---------------------------------------------------------------------------
# The ground

def sand_height(x, z):
    """The sand: higher at the back, a few gentle waves, and heaped a little
    against the rocks."""
    h = 0.055 + 0.045 * (TANK_Z - z) / (2 * TANK_Z)
    h += 0.004 * math.sin(x * 9.0 + z * 4.0) + 0.003 * math.sin(x * 4.0 - z * 13.0 + 1.0)
    for r in ROCKS:
        d = math.hypot((x - r["x"]) / (r["rx"] * 1.5), (z - r["z"]) / (r["rz"] * 1.5))
        h += 0.012 * max(0.0, 1.0 - d) ** 2
    return h


# The rocks: middle, half sizes at the foot, height, how pointed, seed
ROCKS = [
    {"x": -0.45, "z": -0.13, "rx": 0.21, "rz": 0.14, "h": 0.27, "point": 0.70, "seed": 3},
    {"x": 0.06, "z": 0.18, "rx": 0.16, "rz": 0.10, "h": 0.085, "point": 0.15, "seed": 11},
    {"x": 0.47, "z": -0.14, "rx": 0.16, "rz": 0.12, "h": 0.20, "point": 0.50, "seed": 7},
]


def haze(z, y):
    """How much of the light comes through the water from a point to the
    front glass: the back is darker and bluer."""
    return 1.0 - 0.22 * (TANK_Z - z) / (2 * TANK_Z)


def rock_shadow(x, z):
    """How much the rocks shade the sand next to them, 0..1."""
    s = 0.0
    for r in ROCKS:
        d = math.hypot((x - r["x"]) / (r["rx"] * 1.25), (z - r["z"]) / (r["rz"] * 1.25))
        s = max(s, (1.0 - min(1.0, d)) * min(1.0, r["h"] / 0.12))
    return s


def make_sand():
    """The top (a grid, more rows in front), and where the glass cuts it"""
    top, edges = Mesh(), Mesh()
    cols, rows = 8, 4
    xs = np.linspace(-IN_X, IN_X, cols + 1)
    zs = np.linspace(-IN_Z, IN_Z, rows + 1)

    def at(i, j):
        x, z = xs[j], zs[rows - i]
        y = sand_height(x, z)
        e = 0.01
        n = np.array([-(sand_height(x + e, z) - sand_height(x - e, z)) / (2 * e), 1.0,
                      -(sand_height(x, z + e) - sand_height(x, z - e)) / (2 * e)])
        n /= np.linalg.norm(n)
        shade = rock_shadow(x, z)
        light = 255 * (0.55 + 0.45 * n[1]) * haze(z, y) * (1.0 - 0.45 * shade)
        return (x, y, z), n, (x, z), (light, SAND_KIND, 255 * (1.0 - 0.8 * shade))

    top.grid(rows, cols, at)

    # The cut faces, seen through the front and the side glass: uv = (along, y)
    def face(points, n, along):
        k = len(points) - 1

        def at2(i, j):
            x, z = points[j]
            y = 0.0 if i == 0 else sand_height(x, z)
            light = 150 * haze(z, y) * (0.75 + 0.25 * y / 0.06)
            return (x, y, z), n, (along(x, z), y + 0.5), (light, SAND_KIND, 0)

        edges.grid(1, k, at2)

    face([(x, IN_Z) for x in xs], (0, 0, 1), lambda x, z: x)
    face([(-IN_X, z) for z in zs], (-1, 0, 0), lambda x, z: z)
    face([(IN_X, z) for z in zs[::-1]], (1, 0, 0), lambda x, z: z)
    return top, edges


def make_rocks():
    m = Mesh()
    rng_all = []
    for r in ROCKS:
        rng = np.random.default_rng(r["seed"])
        around, rings = 9, 4
        # A rounded pyramid: rings from the foot up, each a little turned
        pts = []
        for k in range(rings + 1):
            f = k / rings
            if k == rings:
                pts.append([np.array([r["x"] + rng.uniform(-0.01, 0.01), r["h"], r["z"] + rng.uniform(-0.01, 0.01)])])
                break
            # the width falls off faster for a pointed rock
            w = (1.0 - f ** (1.0 + 2.0 * (1.0 - r["point"]))) ** (0.5 + r["point"])
            w = max(w, 0.08)
            ring = []
            for j in range(around):
                a = (j + 0.5 * k + rng.uniform(-0.2, 0.2)) * 2 * math.pi / around
                k2 = w * rng.uniform(0.82, 1.12)
                ring.append(np.array([r["x"] + math.cos(a) * r["rx"] * k2,
                                      r["h"] * f * rng.uniform(0.9, 1.05) - (0.02 if k == 0 else 0.0),
                                      r["z"] + math.sin(a) * r["rz"] * k2]))
            pts.append(ring)
        tris = []
        for k in range(rings):
            lo, hi = pts[k], pts[k + 1]
            for j in range(around):
                a, b = lo[j], lo[(j + 1) % around]
                if len(hi) == 1:
                    tris.append((a, hi[0], b))
                else:
                    c, d = hi[j], hi[(j + 1) % around]
                    tris.append((a, c, b))
                    tris.append((b, c, d))
        for a, b, c in tris:
            n = np.cross(b - a, c - a)
            ln = np.linalg.norm(n)
            if ln < 1e-12:
                continue
            n /= ln
            # outward: away from the rock's axis
            mid = (a + b + c) / 3.0
            if np.dot(n, mid - np.array([r["x"], -0.02, r["z"]])) < 0:
                b, c, n = c, b, -n
            if not faces_an_eye(mid, n):
                continue
            if max(a[1], b[1], c[1]) < sand_height(mid[0], mid[2]) - 0.002:
                continue
            # Flat: the face's own light; moss where it faces up, in patches
            up = max(0.0, n[1])
            light = 255 * (0.30 + 0.70 * (0.35 + 0.65 * up)) * haze(mid[2], mid[1])
            light *= 0.88 + 0.12 * rng.uniform()
            moss = smoothstep(0.55, 0.85, up) * (0.4 + 0.6 * rng.uniform())
            kind = ROCK_KIND + (MOSS_KIND - ROCK_KIND) * moss
            ids = [m.vertex(p, n, (p[0], p[2]), (light, kind, 255 * up ** 1.5)) for p in (a, b, c)]
            m.tri(*ids)
        rng_all.append(rng)
    return m


# ---------------------------------------------------------------------------
# The tank and the pillar

def make_walls():
    """The water before the dark room, seen through the back and the sides,
    from the floor to the ceiling: uv = (along the wall, y); red: how bright"""
    m = Mesh()
    ys = [0.0, 0.30, 0.60, WATER_Y, GLASS_TOP]

    def wall(p0, p1, n, along, bright):
        def at(i, j):
            x, z = (p0, p1)[j]
            return (x, ys[i], z), n, (along(x, z), ys[i]), (bright, 0, 0)
        m.grid(len(ys) - 1, 1, at, cull=False)

    wall((-IN_X, -IN_Z), (IN_X, -IN_Z), (0, 0, 1), lambda x, z: x, 255)
    wall((-IN_X, IN_Z), (-IN_X, -IN_Z), (1, 0, 0), lambda x, z: -z, 230)
    wall((IN_X, -IN_Z), (IN_X, IN_Z), (-1, 0, 0), lambda x, z: z, 230)
    return m


def make_surface():
    """The water's surface from below, and the lit ceiling over it"""
    surface, ceiling = Mesh(), Mesh()
    for mesh, y, color in ((surface, WATER_Y, (255, 0, 0)), (ceiling, GLASS_TOP, (250, 252, 255))):
        xs = np.linspace(-IN_X, IN_X, 5)
        zs = np.linspace(-IN_Z, IN_Z, 3)  # (back to front: facing down)

        def at(i, j, y=y, color=color):
            x, z = xs[j], zs[i]
            # the ceiling is a light panel, a little darker at the back
            c = color if mesh is surface else [v * (1.0 - 0.10 * (TANK_Z - z) / (2 * TANK_Z)) for v in color]
            return (x, y, z), (0, -1, 0), (x, z), c

        mesh.grid(len(zs) - 1, len(xs) - 1, at, cull=False)
    return surface, ceiling


def make_pillar():
    """The pillar above and below the tank: its front and its sides, dark
    grey (flat: a gradient over such large faces shows its steps)"""
    m = Mesh()
    dark = (56, 57, 62)
    lit = dark

    def part(ys, glow):
        for p0, p1, n, shade in (((-TANK_X, TANK_Z), (TANK_X, TANK_Z), (0, 0, 1), 1.0),
                                 ((-TANK_X, -TANK_Z), (-TANK_X, TANK_Z), (-1, 0, 0), 0.78),
                                 ((TANK_X, TANK_Z), (TANK_X, -TANK_Z), (1, 0, 0), 0.78)):
            def at(i, j, p0=p0, p1=p1, n=n, shade=shade):
                x, z = (p0, p1)[j]
                return (x, ys[i], z), n, (0, 0), [v * shade for v in mix(dark, lit, glow[i])]
            m.grid(len(ys) - 1, 1, at)

    part([GLASS_TOP, PILLAR_TOP], [0.0, 0.0])
    part([PILLAR_BOTTOM, 0.0], [0.0, 0.0])

    # Where the glass stands: bands as wide as the glass is thick between the
    # pillar's faces and the ceiling light above, the sand below
    outer = [(-TANK_X, TANK_Z), (TANK_X, TANK_Z), (TANK_X, -TANK_Z), (-TANK_X, -TANK_Z)]
    inner = [(-IN_X, IN_Z), (IN_X, IN_Z), (IN_X, -IN_Z), (-IN_X, -IN_Z)]
    for y, n, shade in ((GLASS_TOP, (0, -1, 0), 0.70), (0.0, (0, 1, 0), 0.90)):
        for k in range(4):
            a, b = outer[k], outer[(k + 1) % 4]
            c, d = inner[(k + 1) % 4], inner[k]
            quad(m, [(a[0], y, a[1]), (b[0], y, b[1]), (c[0], y, c[1]), (d[0], y, d[1])], n,
                 [v * shade for v in dark])
    return m


def quad(m, corners, n, color):
    """A flat quad facing n, unless it faces away from every camera"""
    p = [np.array(c, float) for c in corners]
    if np.dot(np.cross(p[1] - p[0], p[2] - p[0]), n) < 0:
        p = p[::-1]
    middle = sum(p) / 4.0
    if not faces_an_eye(middle, np.array(n, float)):
        return
    ids = [m.vertex(q, n, (0, 0), color) for q in p]
    m.tri(ids[0], ids[1], ids[2])
    m.tri(ids[0], ids[2], ids[3])


def make_glass():
    """The glass's upright edges, at the outer and the inner corner of each
    corner of the tank: dark light blue, the color of glass seen end on; those
    at the back, seen through the water, darker"""
    m = Mesh()
    front, back = (66, 118, 128), (34, 62, 72)
    for sx in (-1, 1):
        for sz in (-1, 1):
            c = front if sz > 0 else back
            for x, z in ((TANK_X, TANK_Z), (IN_X, IN_Z)):
                m.line((sx * x, 0.0, sz * z), (sx * x, GLASS_TOP, sz * z), c)
    return m


def make_glass_ends():
    """The ends of the panes between the two lines of a corner: the front
    and the back pane's ends face sideways, the side panes' ends face the
    front and the back (seen through the front pane)"""
    m = Mesh()
    color = (24, 46, 52)
    for sx in (-1, 1):
        for sz in (-1, 1):
            x0, x1, z0, z1 = sx * IN_X, sx * TANK_X, sz * IN_Z, sz * TANK_Z
            quad(m, [(x1, 0.0, z0), (x1, 0.0, z1), (x1, GLASS_TOP, z1), (x1, GLASS_TOP, z0)], (sx, 0, 0), color)
            quad(m, [(x0, 0.0, z0), (x1, 0.0, z0), (x1, GLASS_TOP, z0), (x0, GLASS_TOP, z0)], (0, 0, sz), color)
    return m


# ---------------------------------------------------------------------------
# Plants

# Stems with pairs of round leaves: root (x, z), height, lean (x, z), nodes
STEMS = [
    ((-0.60, -0.30), 0.40, (0.04, 0.02), 9), ((-0.52, -0.33), 0.33, (0.06, -0.01), 8),
    ((-0.66, -0.20), 0.27, (-0.02, 0.03), 7), ((0.58, -0.30), 0.36, (-0.05, 0.02), 8),
    ((0.64, -0.17), 0.28, (-0.03, 0.04), 7),
]
# Rosettes of long, pointed leaves that arch out from the root (like sword
# plants): root (x, z), leaf length, leaves, widest (as a part of the
# length), colors (base, tip), seed
ROSETTES = [
    ((-0.15, -0.31), 0.36, 7, 0.18, ((26, 84, 40), (96, 168, 72)), 1),
    ((0.23, -0.32), 0.32, 6, 0.19, ((28, 88, 42), (104, 176, 76)), 2),
    ((0.06, -0.35), 0.22, 5, 0.19, ((30, 90, 44), (110, 180, 80)), 3),
    ((-0.33, 0.04), 0.13, 4, 0.24, ((52, 74, 34), (128, 140, 66)), 4),
]


def make_plants():
    m, stems = Mesh(), Mesh()
    rng = np.random.default_rng(5)
    leaf_dark, leaf_light = (34, 104, 44), (104, 186, 70)

    def point(root, height, lean, f):
        x, z = root
        y0 = sand_height(x, z) - 0.01
        return np.array([x + lean[0] * f * f, y0 + height * f, z + lean[1] * f * f]), y0

    for root, height, lean, nodes in STEMS:
        phase = rng.uniform(0, 2 * math.pi)
        prev = None
        for k in range(nodes + 1):
            f = k / nodes
            p, y0 = point(root, height, lean, f)
            uv = (p[1] - y0, phase)
            if prev is not None:
                stems.line(prev[0], p, (52, 110, 48))
                stems.uv[-2] = list(prev[1])
                stems.uv[-1] = list(uv)
            prev = (p, uv)
            if k == 0:
                continue
            # A pair of leaves, crossed with the pair below; smaller at the top
            turn = (k % 2) * math.pi / 2 + rng.uniform(-0.3, 0.3)
            size = 0.030 * (1.0 - 0.45 * f) + 0.006
            for side in (1.0, -1.0):
                a = turn + (0 if side > 0 else math.pi)
                d = np.array([math.cos(a), 0.0, math.sin(a)])
                out = d * size * 1.9 + np.array([0, size * 0.55, 0])
                across = np.cross(d, [0, 1, 0]) * size * 0.75
                base = p + d * 0.004
                tip = base + out
                mid = base + out * 0.5
                n = np.cross(across, out)
                n /= np.linalg.norm(n)
                tone = mix(leaf_dark, leaf_light, min(1.0, 0.25 + 0.75 * f + rng.uniform(-0.15, 0.15)))
                q = [base, mid - across, tip, mid + across]
                ids = [m.vertex(v, n, (v[1] - y0, phase), tone) for v in q]
                m.tri(ids[0], ids[1], ids[2])
                m.tri(ids[0], ids[2], ids[3])
    for root, length, leaves, wide, (base_color, tip_color), seed in ROSETTES:
        r = np.random.default_rng(100 + seed)
        phase = rng.uniform(0, 2 * math.pi)
        x, z = root
        y0 = sand_height(x, z) - 0.01
        turn0 = r.uniform(0, 2 * math.pi)
        for k in range(leaves):
            # The young leaves in the middle stand up; the old ones lean out
            # further, and droop at their tips
            age = k / max(1, leaves - 1)
            a = turn0 + k * 2.4 + r.uniform(-0.25, 0.25)  # (the golden angle, about)
            rise = math.radians(82 - 42 * age + r.uniform(-6, 6))
            droop = math.radians(35 + 55 * age + r.uniform(-10, 10))
            size = length * (0.75 + 0.35 * (1 - abs(age - 0.55) * 1.6)) * r.uniform(0.85, 1.1)
            twist = r.uniform(-0.5, 0.5)
            out = np.array([math.cos(a), 0.0, math.sin(a)])
            side0 = np.array([-math.sin(a), 0.0, math.cos(a)])
            # Along the leaf: the place, the direction, the half width
            ts = [0.0, 0.30, 0.60, 0.85, 1.0]
            p = np.array([x, y0, z])
            pts = []
            for i, t in enumerate(ts):
                el = rise - droop * t * t
                d = out * math.cos(el) + np.array([0, 1, 0]) * math.sin(el)
                if i > 0:
                    p = p + d * size * (t - ts[i - 1])
                # narrow at the foot (the stalk), widest at `wide` of the
                # blade, pointed
                u = max(0.0, (t - 0.12) / 0.88)
                half = 0.004 + size * wide * 0.5 * (math.sin(math.pi * u ** 0.8) ** 0.9 if u > 0 else 0)
                if t == 1.0:
                    half = 0.0
                tw = twist * t
                across = side0 * math.cos(tw) + np.cross(d, side0) * math.sin(tw)
                pts.append((p.copy(), d, across, half, t))
            ids = []
            for q, d, across, half, t in pts:
                n = np.cross(across, d)
                n /= np.linalg.norm(n)
                tone = mix(base_color, tip_color, min(1.0, 0.15 + 0.85 * t ** 0.7 + 0.15 * (1 - age)))
                tone = [v * r.uniform(0.95, 1.05) for v in tone]
                # the edges' normals turned out a little: the leaf is folded
                # along its midrib
                row = []
                for sgn in (-1.0, 1.0):
                    v = q + across * half * sgn
                    nn = n + across * sgn * 0.35
                    nn /= np.linalg.norm(nn)
                    row.append(m.vertex(v, nn, (v[1] - y0, phase), tone))
                ids.append(row)
            for i in range(len(ids) - 1):
                a0, b0 = ids[i]
                a1, b1 = ids[i + 1]
                if i == len(ids) - 2:
                    m.tri(a0, b0, a1)  # the tip
                else:
                    m.tri(a0, b0, b1)
                    m.tri(a0, b1, a1)
    return m, stems


# ---------------------------------------------------------------------------
# Tables

def tileable_field(size, waves, seed):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size] / size
    h = np.zeros((size, size))
    for _ in range(waves):
        kx, ky = rng.integers(-4, 5, 2)
        if kx == 0 and ky == 0:
            kx = 1
        amp = 1.0 / math.hypot(kx, ky)
        h += amp * np.sin(2 * math.pi * (kx * x + ky * y) + rng.uniform(0, 2 * math.pi))
    return h


def make_caustics():
    """Light through a wavy surface, gathered on the floor below: each point
    of the surface sends its light to where its slope bends it; the bright
    lines are where the light of a band gathers. Tileable, 0..255."""
    ss = 8
    n = TILE * ss
    h = tileable_field(n, 9, 4)
    gy, gx = np.gradient(h, 1.0 / n)
    k = 0.028
    px = (np.mgrid[0:n, 0:n][1] / n + gx * k) % 1.0
    py = (np.mgrid[0:n, 0:n][0] / n + gy * k) % 1.0
    acc = np.zeros((TILE, TILE))
    ix = np.floor(px * TILE).astype(int) % TILE
    iy = np.floor(py * TILE).astype(int) % TILE
    np.add.at(acc, (iy, ix), 1.0)
    # a little blur, then the light sharpened
    acc = (acc + np.roll(acc, 1, 0) + np.roll(acc, -1, 0) + np.roll(acc, 1, 1) + np.roll(acc, -1, 1)) / 5.0
    acc /= acc.mean()
    v = np.clip((acc - 0.7) / 2.2, 0.0, 1.0) ** 1.3
    return np.rint(v * 255).astype(np.uint8)


def make_ripples():
    """The water's surface: the slope of waves that repeat over the tile, as
    pairs of int8 (along x, along z; 127 the steepest)"""
    h = tileable_field(TILE, 12, 21)
    gz = np.gradient(np.concatenate([h[-1:], h, h[:1]], 0), axis=0)[1:-1]
    gx = np.gradient(np.concatenate([h[:, -1:], h, h[:, :1]], 1), axis=1)[:, 1:-1]
    k = 127.0 / max(np.abs(gx).max(), np.abs(gz).max())
    out = np.empty((TILE, TILE, 2), np.int8)
    out[..., 0] = np.rint(gx * k)
    out[..., 1] = np.rint(gz * k)
    return out


def make_grain():
    """The sand: grains of a few shades, as offsets around 128"""
    rng = np.random.default_rng(9)
    g = rng.normal(0.0, 1.0, (TILE, TILE))
    g = 0.7 * g + 0.3 * (np.roll(g, 1, 0) + np.roll(g, 1, 1)) * 0.5
    dark = rng.uniform(size=(TILE, TILE)) < 0.05
    v = 128 + 22 * g - 40 * dark
    return np.clip(np.rint(v), 0, 255).astype(np.uint8)


NORMAL_LEVELS = 32


def normal_code(v):
    """A slope -1..1 to 5 bits, finer near 0: the square root of its size"""
    s = np.sign(v) * np.sqrt(np.abs(v))
    return np.clip(np.rint(s * 15.5 + 15.5), 0, 31).astype(np.uint16)


def normal_decode():
    c = (np.arange(NORMAL_LEVELS) - 15.5) / 15.5
    return np.sign(c) * c * c


def make_skin():
    """The fish's skin: the colors as indices into a palette of 64, and the
    x and y of the normal map, in 16 bits: x << 11 | index << 5 | y; and a
    copy of half the size for where the fish is small (the scales would
    flicker), with the same palette"""
    color = Image.open(os.path.join(AROWANA, "arowana_color.png")).convert("RGB")
    normal = np.asarray(Image.open(os.path.join(AROWANA, "arowana_normal.png")).convert("RGB"), np.float64)
    q = color.quantize(64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    palette = np.array(q.getpalette()[:64 * 3], np.uint8).reshape(64, 3)
    n = normal / 255.0 * 2.0 - 1.0
    h, w = n.shape[:2]
    half_color = color.resize((w // 2, h // 2), Image.BOX).quantize(palette=q, dither=Image.Dither.NONE)
    half_n = n.reshape(h // 2, 2, w // 2, 2, 3).mean(axis=(1, 3))
    half_n /= np.linalg.norm(half_n, axis=2, keepdims=True)
    levels = []
    for idx, nn in ((q, n), (half_color, half_n)):
        index = np.asarray(idx, np.uint16)
        levels.append((normal_code(nn[..., 0]) << 11 | (index & 63) << 5 | normal_code(nn[..., 1])).astype(np.uint16))
    return levels, palette, w, h


def write_constants(path, caustics, ripples, grain, skins, palette, skin_w, skin_h):
    lines = [
        "#ifndef DEMO3D_AROWANA_TANK_CONSTANTS_HPP",
        "#define DEMO3D_AROWANA_TANK_CONSTANTS_HPP",
        "",
        "// Generated by assets/3d/arowana_tank/make_assets.py: the measures of the",
        "// tank (meters; see the script), the cameras, the lights of the room, and",
        "// the tables the scene's shaders read.",
        "",
        "#include <stdint.h>",
        "",
        "namespace arowana_tank_model {",
        "",
    ]
    consts = {
        "TANK_X": TANK_X, "TANK_Z": TANK_Z, "IN_X": IN_X, "IN_Z": IN_Z, "GLASS_TOP": GLASS_TOP, "WATER_Y": WATER_Y,
        "PATH_CX": PATH_CX, "PATH_R": PATH_R, "PATH_Y": PATH_Y, "PATH_DY": PATH_DY, "SWIM_SPEED": SWIM_SPEED,
        "STONE_X": STONE[0], "STONE_Z": STONE[1], "STONE_Y": sand_height(*STONE),
        "CAUSTIC_SPAN": CAUSTIC_SPAN, "GRAIN_SPAN": GRAIN_SPAN,
        "ORBIT_RADIUS": ORBIT_RADIUS, "ORBIT_Y": ORBIT_Y, "ORBIT_AZIMUTH": ORBIT_AZIMUTH,
        "ORBIT_AT_Y": ORBIT_AT_Y, "ORBIT_FOV": ORBIT_FOV,
    }
    for k, v in consts.items():
        lines.append(f"constexpr float {k} = {float(v)!r}f;")

    def take(name, t):
        e0, e1, at, f0, f1 = t
        lines.append(f"constexpr float {name}[11] = {{" + ", ".join(f"{float(v)!r}f" for v in (*e0, *e1, *at, f0, f1))
                     + "};  // eye from, eye to, looking at, fov from, to")

    take("TAKE_FRONT", TAKE_FRONT)
    take("TAKE_LOW", TAKE_LOW)
    lines += ["", "// Lights of the room behind the cameras, mirrored in the front glass:",
              "// middle x, y, z, half width, half height",
              f"constexpr int ROOM_LIGHT_COUNT = {len(ROOM_LIGHTS)};",
              f"constexpr float ROOM_LIGHTS[{len(ROOM_LIGHTS)}][5] = {{"]
    for li in ROOM_LIGHTS:
        lines.append("    {" + ", ".join(f"{float(v)!r}f" for v in li) + "},")
    lines += ["};", ""]

    def table(name, ctype, data, per=24, fmt="{}"):
        lines.append(f"alignas(4) constexpr {ctype} {name}[{len(data)}] = {{")
        for i in range(0, len(data), per):
            lines.append("    " + " ".join(fmt.format(int(b)) + "," for b in data[i:i + per]))
        lines.append("};")

    lines += [f"// The caustics: {TILE} x {TILE} levels of light 0..255 that repeat every",
              "// CAUSTIC_SPAN meters, top row first",
              f"constexpr int TILE = {TILE};"]
    table("CAUSTICS", "uint8_t", caustics.flatten(), fmt="0x{:02x}")
    lines += ["", "// The water's surface: the slopes of its waves, x and z in pairs of int8,",
              "// top row first"]
    table("RIPPLES", "int8_t", ripples.flatten())
    lines += ["", "// The sand's grain: shades around 128, repeating every GRAIN_SPAN meters"]
    table("GRAIN", "uint8_t", grain.flatten(), fmt="0x{:02x}")
    lines += ["", "// The fish's skin, as its uv lay it out: x << 11 | color << 5 | y, x and y",
              "// the normal map's in 5 bits (NORMAL_SLOPE), color an index into",
              "// SKIN_PALETTE",
              f"constexpr int SKIN_W = {skin_w}, SKIN_H = {skin_h};"]
    lines.append("constexpr float NORMAL_SLOPE[32] = {" + ", ".join(f"{v:.5f}f" for v in normal_decode()) + "};")
    lines.append("constexpr uint8_t SKIN_PALETTE[64][3] = {")
    for i in range(0, 64, 4):
        lines.append("    " + " ".join("{%d, %d, %d}," % tuple(int(c) for c in palette[k]) for k in range(i, i + 4)))
    lines.append("};")
    table("SKIN", "uint16_t", skins[0].flatten(), per=16, fmt="0x{:04x}")
    lines += ["", "// The same at half the size"]
    table("SKIN_HALF", "uint16_t", skins[1].flatten(), per=16, fmt="0x{:04x}")
    lines += ["", "}  // namespace arowana_tank_model", "", "#endif", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def main():
    gl = Gltf()
    opaque = gl.material("Opaque")
    sand, edges = make_sand()
    surface, ceiling = make_surface()
    plants, stems = make_plants()
    pillar = make_pillar()
    pillar.merge(make_glass_ends())
    gl.node("Pillar", pillar, opaque)
    gl.node("Ceiling", ceiling, opaque)
    gl.node("Surface", surface, opaque)
    gl.node("Walls", make_walls(), opaque)
    gl.node("Sand", sand, opaque)
    gl.node("SandEdges", edges, opaque)
    gl.node("Rocks", make_rocks(), opaque)
    gl.node("Plants", plants, gl.material("Leaves", double_sided=True))
    gl.node("Stems", stems, opaque, mode=1)
    gl.node("Glass", make_glass(), opaque, mode=1)
    gl.save(OUT)
    print(f"{OUT}")
    if len(sys.argv) > 1:
        skin, palette, w, h = make_skin()
        write_constants(sys.argv[1], make_caustics(), make_ripples(), make_grain(), skin, palette, w, h)
        print(sys.argv[1])


if __name__ == "__main__":
    main()
