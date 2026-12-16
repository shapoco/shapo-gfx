#!/usr/bin/env python3
"""Generate nightmare_city.glb, the model of demo3d's scene "nightmare city",
and the tables its code and shaders read (written to the constants header;
the PNG file next to this script is only for a look):

  python3 assets/3d/nightmare_city/make_assets.py \\
      example/common/demo3d/model/nightmare_city_constants.hpp
  bin/gltf2cpp --vertex-format packed --namespace nightmare_city_model \\
      assets/3d/nightmare_city/nightmare_city.glb \\
      example/common/demo3d/model/nightmare_city.hpp

(`make model` in example/wasm/demo3d/ does both.)

The world is in meters: the camera stands in a passage between dark, low
buildings near the origin and looks along -z to where, far beyond its end,
bright towers rise. x runs to the right, y up.

  Ceiling   the overcast, a plane high up; colors: how much the city lights
            it from below (red); uv: its place, for the noise (1.0 a
            CEILING_UV m)
  Towers    the bright towers far away: boxes turned this way and that, some
            with a setback, from where the passage's end hides them; red: the
            class of the tower's top (32 m) and a seed, green: style * 32 +
            crown lit (16) + shade, blue: the distance (TOWER_DISTANCE m);
            uv: window bays across, floors up counted so that the top is
            floor TOWER_TOP (the shader knows the crown and the height by it);
            each face only from the height where the passage stops hiding it
  Street    the walls along the passage, behind it and across its end: black
  Clutter   what stands out against the sky or the lights as an outline:
            poles, lamp arms, sign bodies, pipes, outdoor units, rooftop
            tanks and machine rooms, bins, hydrants, vending machines; in
            their colors in the haze as seen from FAR_EYE; only what stands
            out against something brighter than the black walls from where
            the camera goes (outlines())
  Wires     lines: the wires between the poles and across the passage,
            railings and antennas on the roofs, in their colors in the haze
            (pruned as the clutter)
  ClutterFar, WiresFar  the same beyond CLUTTER_SPLIT
  Road      the ground of the passage and of its side alleys; the shader
            knows the place from the position
  Windows   added light: the lit windows, shop fronts and the fronts of the
            vending machines (rectangles, u about GLOW_RECT) and the light
            of the vending machines on the ground (a disc, u about 0); the
            colors are the light's

uv of the facades and the towers count bays divided by FACADE_UV_DIV (packed
uv must lie within -32..32; the vertex shader multiplies it back).

The lamps, signs, warning lights and the lit windows on the passage are
tables in the constants header: the code draws their glow, which flickers or
blinks, and the rain in their light. So are the heights of the
walls along the passage and a picture of the far city seen from the ground
(ENV), for the reflections in the water.

Everything is made by formulas from fixed seeds (SEED in the environment
for another layout), so the output is the same on every run.
"""

import math
import os
import sys

import numpy as np
import pygltflib
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "nightmare_city.glb")

# The passage: facades at x = +-STREET_HALF, from Z_NEAR to its end
STREET_HALF = 6.0
Z_NEAR = 8.0
Z_END = -300.0
BLOCK_DEPTH = 16.0                   # of the buildings along it
BACK_X = 26.0                        # the row behind them (its inner face)
END_H, END2_H = 16.0, 29.0           # the buildings across the end
# The facades of the buildings that reach this near (where the camera goes)
# are not in the model but a table: the scene cuts them at the near plane,
# for a triangle with a vertex behind it is dropped whole
NEAR_Z1 = -16.0

# Fog: thick down low, thin high up (the haze of a point at distance d and
# height y is 1 - exp(-d * FOG_DENSITY * exp(-y / FOG_HEIGHT)))
FOG_DENSITY = 1.0 / 160.0
FOG_HEIGHT = 55.0
FOG_RGB = (14, 16, 20)

CEILING_Y = 650.0
CEILING_UV = 400.0                   # meters per repeat of the noise
CLUSTER = (0.0, -900.0)              # x, z: the middle of the towers

FACADE_UV_DIV = 4.0
FAR_EYE = (0.0, 1.6, -3.0)            # whence the distances of what is far are measured
TOWER_FLOOR = 4.0                    # m
TOWER_DISTANCE = 8.0                 # m a step of the distance in blue
TOWER_TOP = 64.0                     # the floor (v) of a tower's top
CROWN_FLOORS = 1.75                  # the crown: the floors below the top

# Tower styles (the shader's table has the same order)
TOWER_GRID, TOWER_GLASS, TOWER_FINS = range(3)

# Sign styles
NEON, PANEL, VENDING = range(3)

# Glow quads: the middle of u tells the shape (the shader's modes)
GLOW_SOFT, GLOW_LAMP, GLOW_RECT, GLOW_FRAME = 0.0, 4.0, 8.0, 12.0
BLOOM = 1.6                          # a rectangle's quad, of the lit part

# Colors of the dark things
WALL = (0, 0, 0)                     # the buildings: black, their lit windows only
DARK = (7, 8, 10)                    # the clutter
DARK_TOP = (13, 14, 18)              # tops of low things, lit by the sky
WIRE = (5, 6, 8)
# Lights
WARM = (255, 178, 110)
COOL = (205, 220, 255)
TUBE = (214, 236, 232)

# The picture of the far city for the reflections: X = across / ahead
# (-ENV_X..ENV_X), Y = tan of the height above the horizon (0..ENV_Y)
ENV_W, ENV_H = 128, 64
ENV_X, ENV_Y = 0.5, 0.5
ENV_FROM = (0.0, 0.0, -30.0)

WALL_STEP = 2.0                      # the wall height tables: one entry so far
WALL_COUNT = 170

NOISE_SIZE = 64


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def tileable_noise(size, cells, seed):
    """Smooth noise 0..1 that repeats, `cells` random values per side."""
    r = np.random.default_rng(seed)
    grid = r.random((cells, cells))
    ys = np.arange(size) * cells / size
    y0 = ys.astype(int)
    fy = ys - y0
    fy = fy * fy * (3 - 2 * fy)
    rows = grid[y0 % cells] * (1 - fy)[:, None] + grid[(y0 + 1) % cells] * fy[:, None]
    return rows[:, y0 % cells] * (1 - fy)[None, :] + rows[:, (y0 + 1) % cells] * fy[None, :]


def haze(d, y):
    return 1.0 - np.exp(-d * FOG_DENSITY * np.exp(-np.maximum(y, 0.0) / FOG_HEIGHT))


def mix(a, b, k):
    return tuple(x * (1 - k) + y * k for x, y in zip(a, b))


def scale(c, k):
    return tuple(v * k for v in c)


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

    def quad(self, p, uv, n, color):
        """p: 4 corners counterclockwise seen from the front; color: one, or
        one a corner."""
        colors = color if isinstance(color, list) else [color] * 4
        i = [self.vertex(p[k], n, uv[k], colors[k]) for k in range(4)]
        self.tri(i[0], i[1], i[2])
        self.tri(i[0], i[2], i[3])

    def line(self, a, b, color, color_b=None):
        i = self.vertex(a, (0, 1, 0), (0, 0), color)
        j = self.vertex(b, (0, 1, 0), (0, 0), color if color_b is None else color_b)
        self.idx += [i, j]

    def count(self):
        return len(self.idx)

    def split(self, z, per=3):
        """Two meshes: the primitives nearer than z (their mean), the rest."""
        near, far = Mesh(), Mesh()
        moved = ({}, {})
        for k in range(0, len(self.idx), per):
            ids = self.idx[k:k + per]
            side = 0 if np.mean([self.pos[i][2] for i in ids]) > z else 1
            out, seen = (near, far)[side], moved[side]
            for i in ids:
                if i not in seen:
                    seen[i] = out.vertex(self.pos[i], self.nrm[i], self.uv[i], self.col[i][:3])
                out.idx.append(seen[i])
        return near, far

    def hazed(self):
        """The colors in the haze, as seen from about where the camera goes."""
        for p, c in zip(self.pos, self.col):
            c[:3] = [int(round(v)) for v in mix(c[:3], FOG_RGB, float(haze(math.dist(p, FAR_EYE), p[1])))]
        return self

    def arrays(self):
        return (np.array(self.pos, np.float32), np.array(self.nrm, np.float32),
                np.array(self.uv, np.float32), np.array(self.col, np.uint8),
                np.array(self.idx, np.uint16))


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
            scenes=[pygltflib.Scene(name="NightmareCity", nodes=list(range(len(self.nodes))))],
            nodes=self.nodes, meshes=self.meshes, materials=self.materials,
            samplers=[], accessors=self.accessors, bufferViews=self.views,
            buffers=[pygltflib.Buffer(byteLength=len(self.blob))])
        gltf.set_binary_blob(bytes(self.blob))
        gltf.save(path)


# ---------------------------------------------------------------------------
# Walls, windows and the clutter

def flat_wall(m, a, b, y0, y1, top, shade):
    """An upright face from a to b (x, z): a is its left end seen from the
    front; from height y0 to y1 (of a building `top` high, in a shade: no
    longer used, the walls being black)."""
    ax, az = a
    bx, bz = b
    width = math.hypot(bx - ax, bz - az)
    n = (-(bz - az) / width, 0.0, (bx - ax) / width)
    m.quad([(ax, y0, az), (bx, y0, bz), (bx, y1, bz), (ax, y1, az)], [(0, 0)] * 4, n, WALL)


def glow_rect(m, c, along, hw, hh, color, mode=GLOW_RECT):
    """A lit rectangle on an upright plane: middle c, `along` the unit
    direction (x, z) of its width, half sizes; the quad is BLOOM times as
    large for the glow around it."""
    ux, uz = along
    n = (-uz, 0.0, ux)
    w, h = hw * BLOOM, hh * BLOOM
    p = [(c[0] - ux * w, c[1] - h, c[2] - uz * w), (c[0] + ux * w, c[1] - h, c[2] + uz * w),
         (c[0] + ux * w, c[1] + h, c[2] + uz * w), (c[0] - ux * w, c[1] + h, c[2] - uz * w)]
    m.quad(p, [(mode - BLOOM, -BLOOM), (mode + BLOOM, -BLOOM), (mode + BLOOM, BLOOM), (mode - BLOOM, BLOOM)], n, color)


def glow_disc(m, c, radius, color):
    """A soft disc of light on the ground."""
    p = [(c[0] - radius, c[1], c[2] + radius), (c[0] + radius, c[1], c[2] + radius),
         (c[0] + radius, c[1], c[2] - radius), (c[0] - radius, c[1], c[2] - radius)]
    m.quad(p, [(-1, -1), (1, -1), (1, 1), (-1, 1)], (0, 1, 0), color)


def add_windows(win, a, b, y_lo, y_hi, column, floor, rng, lit, warm, out=0.2, record=None):
    """The lit windows of a facade (a, b as for flat_wall()): bays `column`
    wide, floors `floor` high from y_lo; `lit` of them lit, `warm` of those
    in a warm light. Returns how many; their middles and colors are added to
    the list `record` if there is one."""
    ax, az = a
    bx, bz = b
    width = math.hypot(bx - ax, bz - az)
    ux, uz = (bx - ax) / width, (bz - az) / width
    nx, nz = -uz, ux
    bays = int(width / column)
    floors = int((y_hi - y_lo) / floor)
    pad = (width - bays * column) / 2
    count = 0
    for f in range(floors):
        for c in range(bays):
            if rng.random() >= lit:
                continue
            d = pad + (c + 0.5) * column
            light = WARM if rng.random() < warm else (COOL if rng.random() < 0.6 else TUBE)
            k = rng.uniform(0.42, 0.78)
            p = (ax + ux * d + nx * out, y_lo + (f + 0.55) * floor, az + uz * d + nz * out)
            glow_rect(win, p, (ux, uz), column * 0.26, floor * 0.24, scale(light, k))
            if record is not None:
                record.append((p, scale(light, k)))
            count += 1
    return count


def box(m, x0, x1, y0, y1, z0, z1, color=DARK, top=False, side=True):
    """What is seen of a box from the passage: its face towards +z, the side
    towards the passage's middle (unless it is thin), and its top if it is
    low."""
    n = (0.0, 0.0, 1.0)
    m.quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], [(0, 0)] * 4, n, color)
    if not side:
        pass
    elif x1 <= 0.0 or x0 < 0.0 < x1:
        m.quad([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], [(0, 0)] * 4, (1, 0, 0), color)
    if side and (x0 >= 0.0 or x0 < 0.0 < x1):
        m.quad([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], [(0, 0)] * 4, (-1, 0, 0), color)
    if top:
        m.quad([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], [(0, 0)] * 4, (0, 1, 0), DARK_TOP)


def wire_color(p):
    """A line's color in the haze, as seen from about where the camera goes."""
    d = math.dist(p, FAR_EYE)
    return mix(WIRE, FOG_RGB, float(haze(d, p[1])))


def thin(m, x, z, y0, y1, r0, r1=None):
    """Something thin and upright (a pole, a pipe, a leg): one quad that
    faces +z, r0 wide at its foot and r1 at its top (half widths)."""
    r1 = r0 if r1 is None else r1
    m.quad([(x - r0, y0, z), (x + r0, y0, z), (x + r1, y1, z), (x - r1, y1, z)], [(0, 0)] * 4, (0, 0, 1), DARK)


def bar(m, x0, x1, y, h, z):
    """Something thin across (an arm): one quad that faces +z."""
    m.quad([(x0, y, z), (x1, y, z), (x1, y + h, z), (x0, y + h, z)], [(0, 0)] * 4, (0, 0, 1), DARK)


def wire(m, a, b, sag, pieces=3):
    """A wire hanging from a to b, `sag` m low in the middle."""
    pts = []
    for i in range(pieces + 1):
        k = i / pieces
        pts.append((a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k - sag * 4 * k * (1 - k),
                    a[2] + (b[2] - a[2]) * k))
    for p, q in zip(pts, pts[1:]):
        m.line(p, q, wire_color(p), wire_color(q))


def make_street(rng):
    """The buildings along both sides of the passage, the row behind them and
    the buildings across its end, with their lit windows. Returns the walls,
    the windows, the alleys (side, z0, z1), the wall heights by z for both
    sides, the boxes that hide the towers, the near facades, the
    buildings (side, z0, z1, height) and the lit windows on the passage."""
    wrng = np.random.default_rng(7)   # (the windows': the buildings stay where they are when they change)
    m = Mesh()
    win = Mesh()
    alleys = []
    near = []    # x, z0 (near end), z1, y0, y1
    lit = []     # the lit windows on the passage: middle, color
    boxes = []   # x0, x1, y0, y1, z0, z1: what hides the towers
    buildings = []
    heights = np.zeros((2, WALL_COUNT), np.float32)
    windows = 0
    for side, sx in enumerate((-1.0, 1.0)):
        fx = sx * STREET_HALF
        z = Z_NEAR
        prev_h = 0.0
        first = True
        while z > Z_END:
            if not first and rng.random() < 0.16 and z < -10:
                gap = rng.uniform(4.0, 7.0)
                alleys.append((side, z, z - gap))
                z -= gap
                prev_h = 0.0
                continue
            first = False
            length = min(rng.uniform(9.0, 24.0), z - Z_END)
            h = rng.choice([rng.uniform(9.0, 16.0), rng.uniform(14.0, 26.0), rng.uniform(24.0, 36.0)],
                           p=[0.35, 0.45, 0.2]) * 2.0 / 3.0
            z1 = z - length
            column = rng.choice([2.4, 3.0, 3.6])
            floor = rng.uniform(3.0, 3.4)
            shade = rng.uniform(0.8, 1.25)
            # The facade on the passage. Near the camera the scene puts it
            # itself, cut at the near plane (NEAR_WALLS)
            a, b = ((fx, z), (fx, z1)) if sx < 0 else ((fx, z1), (fx, z))
            if z > NEAR_Z1:
                near.append((fx, z, z1, 0.0, h))
            else:
                flat_wall(m, a, b, 0.0, h, h, shade)
            # Its lit windows, and a shop lit here and there
            if z > -170:
                windows += add_windows(win, a, b, 3.6, h - 0.8, column, floor, wrng, 0.1, 0.3,
                                       record=lit if z > -130 else None)
                if wrng.random() < 0.16 and length > 6:
                    # A shop: its window in panes
                    panes = int(wrng.integers(2, 5))
                    light = scale(WARM if wrng.random() < 0.4 else COOL, wrng.uniform(0.45, 0.6))
                    mid = (z + z1) / 2 + wrng.uniform(-0.2, 0.2) * length
                    for k in range(panes):
                        pz = mid + (k - (panes - 1) / 2) * 1.5
                        glow_rect(win, (fx - sx * 0.2, 1.4, pz), (0.0, -sx), 0.62, 0.9, light)
                    if z > -130:
                        lit.append(((fx - sx * 0.2, 1.4, mid), light))
                    windows += 1
            # Its end towards the camera, where it stands above what is
            # before it
            if h > prev_h + 0.5:
                inner, outer = fx, fx + sx * BLOCK_DEPTH
                ea, eb = ((outer, z), (inner, z)) if sx < 0 else ((inner, z), (outer, z))
                flat_wall(m, ea, eb, prev_h, h, h, shade * 0.85)
            for i in range(WALL_COUNT):
                zi = Z_NEAR - i * WALL_STEP
                if z1 <= zi <= z:
                    heights[side, i] = h
            boxes.append(sorted((fx, fx + sx * BLOCK_DEPTH)) + [0.0, h, z1, z])
            buildings.append((side, z, z1, h, column))
            prev_h = h
            z = z1
        # The row behind: taller, its inner face over the roofs
        z = Z_NEAR
        prev_h = 0.0
        while z > Z_END - 40:
            length = rng.uniform(14.0, 36.0)
            h = rng.uniform(24.0, 58.0) * 2.0 / 3.0
            z1 = z - length
            bx = sx * BACK_X
            a, b = ((bx, z), (bx, z1)) if sx < 0 else ((bx, z1), (bx, z))
            shade, column = rng.uniform(0.9, 1.3), rng.choice([2.4, 3.0])
            # (only what shows over the row before it)
            low = lowest_seen(a, b, 0.0, h, boxes, 12)
            if low is not None:
                flat_wall(m, a, b, low, h, h, shade)
                if z > -110:
                    windows += add_windows(win, a, b, 3.6, h - 0.8, column, 3.3, wrng, 0.07, 0.25)
            boxes.append(sorted((bx, bx + sx * 20)) + [0.0, h, z1, z])
            if h > prev_h + 0.5:
                inner, outer = bx, bx + sx * 20
                ea, eb = ((outer, z), (inner, z)) if sx < 0 else ((inner, z), (outer, z))
                if face_seen(ea, eb, prev_h, h, boxes):
                    flat_wall(m, ea, eb, prev_h, h, h, shade * 0.85)
            prev_h = h
            z = z1
    # Across the end
    flat_wall(m, (-BACK_X - 20, Z_END), (BACK_X + 20, Z_END), 0.0, END_H, END_H, 1.0)
    windows += add_windows(win, (-BACK_X - 20, Z_END), (BACK_X + 20, Z_END), 3.6, END_H - 0.8, 3.0, 3.2, wrng, 0.06, 0.3)
    flat_wall(m, (-60, Z_END - 30), (60, Z_END - 30), 0.0, END2_H, END2_H, 1.1)
    windows += add_windows(win, (-60, Z_END - 30), (60, Z_END - 30), 3.6, END2_H - 0.8, 3.0, 3.2, rng, 0.04, 0.3)
    boxes.append([-BACK_X - 20, BACK_X + 20, 0.0, END_H, Z_END - 20, Z_END])
    boxes.append([-60.0, 60.0, 0.0, END2_H, Z_END - 50, Z_END - 30])
    print(f"  ({windows} lit windows and shops)")
    return m, win, alleys, heights, np.array(boxes), near, buildings, lit


CLUTTER_SPLIT = -70.0   # (m) the clutter beyond is drawn only when it is little enough


def make_clutter(rng, buildings, lamps, signs, win):
    """The things that make the passage's outline: Clutter (silhouettes) and
    Wires (lines), returned; the vending machines' light goes into the
    windows' mesh `win`."""
    m = Mesh()
    w = Mesh()
    # Poles along the left side, a few on the right, with their wires
    poles = []
    z = 2.0
    while z > -215.0:
        poles.append((-1.0, z))
        z -= rng.uniform(27.0, 35.0)
    for z in (-14.0, -71.0):
        poles.append((1.0, z))
    tops = {}
    for sx, pz in poles:
        px = sx * (STREET_HALF - 0.45)
        # The pole, narrowing upwards, and the arms across it
        thin(m, px, pz, 0.0, 11.0, 0.17, 0.12)
        arm0, arm1 = px - sx * 0.3, px - sx * 1.3
        bar(m, min(arm0, arm1), max(arm0, arm1), 10.1, 0.1, pz + 0.02)
        if pz > CLUTTER_SPLIT:
            bar(m, min(arm0, arm1) + (0.4 if sx < 0 else 0), max(arm0, arm1) - (0 if sx < 0 else 0.4), 9.35, 0.08,
                pz + 0.02)
        # A transformer on some
        if rng.random() < 0.6 and pz > CLUTTER_SPLIT:
            tx = px - sx * 0.42
            thin(m, tx, pz + 0.2, 7.0, 7.85, 0.22)
        tops[(sx, pz)] = [(px - sx * 1.2, 10.25, pz), (px - sx * 0.75, 10.25, pz), (px - sx * 0.35, 10.25, pz),
                          (px - sx * 1.0, 9.48, pz), (px - sx * 0.55, 9.48, pz)]
    left = [p for p in poles if p[0] < 0]
    for p, q in zip(left, left[1:]):
        for a, b in zip(tops[p][:3], tops[q][:3]):
            wire(w, a, b, 0.45 + 0.1 * rng.random(), 2 if p[1] > -70 else 1)
    # Lines across the passage, from the poles to the walls opposite
    for sx, pz in poles:
        a = tops[(sx, pz)][rng.integers(3)]
        for dz in (rng.uniform(-6, -2), rng.uniform(3, 7)) if rng.random() < 0.5 else (rng.uniform(-6, 6),):
            b = (-sx * (STREET_HALF - 0.05), rng.uniform(5.5, 8.0), pz + dz)
            wire(w, a, b, 0.35, 2 if pz > -70 else 1)
    # The lamps' arms and heads
    for x, y, z, kind, flicker, side in lamps:
        if z < -100:
            continue
        sx = -1.0 if x < 0 else 1.0
        wall = sx * STREET_HALF
        bar(m, min(wall, x - sx * 0.1), max(wall, x - sx * 0.1), y + 0.14, 0.06, z)
        box(m, x - 0.2, x + 0.2, y + 0.02, y + 0.14, z - 0.1, z + 0.1, side=False)
    # The signs' bodies and their arms (the code lights their fronts)
    for x, y, z, hw, hh, color, style, flicker in signs:
        sx = -1.0 if x < 0 else 1.0
        if style == VENDING:
            # The body: dark, but for its front, which is lit (below)
            front = x
            box(m, min(front, sx * STREET_HALF), max(front, sx * STREET_HALF), 0.0, 1.85, z - hw - 0.05,
                z + hw + 0.05, side=z > -40)
            glow_rect(win, (front - sx * 0.02, 0.98, z), (0.0, -sx), hw - 0.05, 0.78, scale(COOL, 0.7))
            glow_disc(win, (front - sx * 1.0, 0.08, z), 1.5, scale(COOL, 0.22))
            continue
        box(m, x - hw - 0.04, x + hw + 0.04, y - hh - 0.04, y + hh + 0.04, z - 0.22, z, side=z > -40)
        wall = sx * STREET_HALF
        inner = x + sx * (hw + 0.04)
        for ay in (y + hh * 0.8, y - hh * 0.8) if z > -60 else ():
            bar(m, min(inner, wall), max(inner, wall), ay - 0.04, 0.08, z - 0.1)
    # By the walls: drain pipes where buildings meet, outdoor units, bins,
    # a hydrant now and then
    for side, z0, z1, h, column in buildings:
        sx = -1.0 if side == 0 else 1.0
        wall = sx * STREET_HALF
        if z0 < -170:
            continue
        low = z0 > -80   # (what stands on the ground only near)
        if rng.random() < 0.75 and z0 > -90:
            thin(m, wall - sx * 0.22, z0 - 0.3, 0.0, h + 0.1, 0.06)
        for _ in range(int(rng.integers(0, 3)) if low else 0):
            uz = rng.uniform(z1 + 1.0, z0 - 1.0)
            uy = rng.choice([0.0, rng.uniform(3.8, max(4.0, h - 1.5))])
            ux = wall - sx * 0.35
            box(m, min(wall, ux), max(wall, ux), uy, uy + 0.62, uz - 0.42, uz + 0.42, top=uy < 1.0)
        if low and rng.random() < 0.3:
            bz = rng.uniform(z1 + 0.6, z0 - 0.6)
            bx = wall - sx * 0.45
            box(m, min(bx, wall - sx * 0.05), max(bx, wall - sx * 0.05), 0.0, 0.9, bz - 0.3, bz + 0.3, top=True)
        if low and rng.random() < 0.12:
            hz = rng.uniform(z1 + 0.6, z0 - 0.6)
            hx = wall - sx * 0.5
            box(m, hx - 0.11, hx + 0.11, 0.0, 0.62, hz - 0.11, hz + 0.11, top=True)
            bar(m, hx - 0.2, hx + 0.2, 0.36, 0.08, hz + 0.12)
        # On the roof: a railing, tanks on legs, machine rooms, outdoor
        # units, an antenna, a signboard's frame
        roof = wall + sx * 0.25
        if rng.random() < 0.5 and z0 > -60:
            rz0, rz1 = z0 - 0.2, z1 + 0.2
            rx = roof + sx * 0.05
            w.line((rx, h + 1.1, rz0), (rx, h + 1.1, rz1), wire_color((rx, h + 1.1, rz0)),
                   wire_color((rx, h + 1.1, rz1)))
            for k in np.arange(rz0, rz1, -4.0):
                w.line((rx, h, k), (rx, h + 1.1, k), wire_color((rx, h, k)))
        for _ in range(int(rng.integers(0, 3 if z0 > -50 else 2)) if z0 > -100 else 0):
            kind = rng.random()
            cz = rng.uniform(z1 + 2.0, z0 - 2.0)
            back = rng.uniform(0.6, 3.0)
            cx = roof + sx * back
            if kind < 0.35:
                # A water tank on legs
                legs = rng.uniform(1.2, 2.0)
                r = rng.uniform(0.7, 1.1)
                for lx in (cx - r * 0.8, cx + r * 0.8):
                    thin(m, lx, cz + r, h, h + legs, 0.05)
                box(m, cx - r, cx + r, h + legs, h + legs + r * 1.6, cz - r, cz + r)
            elif kind < 0.6:
                # A machine room
                bw = rng.uniform(1.2, 2.0)
                box(m, cx - bw, cx + bw, h, h + rng.uniform(2.4, 3.4), cz - rng.uniform(1.5, 2.5),
                    cz + rng.uniform(1.5, 2.5))
            elif kind < 0.8:
                # Outdoor units in a row
                n = int(rng.integers(2, 5))
                box(m, cx - 0.35, cx + 0.35, h, h + 0.7, cz - 0.45, cz + n - 0.55)
            elif kind < 0.92:
                # An antenna
                top = h + rng.uniform(3.0, 6.0)
                w.line((cx, h, cz), (cx, top, cz), wire_color((cx, h, cz)), wire_color((cx, top, cz)))
                for k in range(3):
                    y = top - 0.4 - k * 0.5
                    half = 0.6 - k * 0.12
                    w.line((cx, y, cz - half), (cx, y, cz + half), wire_color((cx, y, cz)))
            else:
                # The frame of a signboard
                fy = h + rng.uniform(1.0, 2.0)
                fw = rng.uniform(2.0, 3.5)
                m.quad([(cx - fw, fy, cz), (cx + fw, fy, cz), (cx + fw, fy + 2.4, cz), (cx - fw, fy + 2.4, cz)],
                       [(0, 0)] * 4, (0, 0, 1), DARK)
                for lx in (cx - fw * 0.7, cx + fw * 0.7):
                    w.line((lx, h, cz), (lx, fy, cz), wire_color((lx, h, cz)), wire_color((lx, fy, cz)))
    return m, w


def make_street_lights(rng, alleys, heights):
    """The lamps on the walls, the signboards that stand out from them and
    the vending machines: the tables."""
    lamps = []   # x, y, z, kind (0 sodium, 1 white, 2 fluorescent), flicker (0 steady, 1 failing, 2 dying), side
    signs = []   # x, y, z (middle), half width, half height, color, style, flicker
    z = -4.0
    side = 1
    while z > -170.0:
        sx = -1.0 if side == 0 else 1.0
        kind = int(rng.choice([0, 1, 2], p=[0.2, 0.55, 0.25]))
        lamps.append([sx * (STREET_HALF - 0.55), rng.uniform(4.3, 5.2), z, kind, 0, side])
        z -= rng.uniform(11.0, 22.0)
        side = 1 - side if rng.random() < 0.75 else side
    lamps[2][3:5] = [2, 1]   # a fluorescent tube about to fail
    lamps[5][4] = 2          # a lamp dying
    lamps[3][3] = 0          # (warm lights only here and there)
    # Signboards: upright, standing out of the walls, facing the camera,
    # below the roofs
    sign_z = [-9.0, -17.0, -31.0, -44.0, -58.0, -76.0, -97.0, -125.0, -160.0, -205.0]
    colors = [0, 2, 0, 1, 0, 0, 2, 1, 0, 0]
    for i, sz in enumerate(sign_z):
        sx = -1.0 if i % 2 == 0 else 1.0
        if any(a[1] >= sz >= a[2] and (a[0] == 0) == (sx < 0) for a in alleys):
            sx = -sx
        roof = float(heights[0 if sx < 0 else 1, int((Z_NEAR - sz) / WALL_STEP)])
        hw = rng.uniform(0.38, 0.5)
        hh = rng.uniform(1.0, 2.0)
        y = rng.uniform(3.3, 4.8) + hh
        if y + hh > roof - 0.5:
            y = roof - 0.5 - hh
            if y - hh < 2.8:
                hh = (roof - 0.5 - 2.8) / 2
                y = 2.8 + hh
        x = sx * (STREET_HALF - 0.25 - hw)
        style = NEON if rng.random() < 0.5 else PANEL
        flicker = 1 if i in (3, 7) else 0
        signs.append([x, y, sz, hw, hh, colors[i], style, flicker])
    # Vending machines by the walls (x: their front)
    for vz, side in ((-13.0, 1), (-52.0, 0), (-118.0, 1)):
        sx = -1.0 if side == 0 else 1.0
        signs.append([sx * (STREET_HALF - 0.75), 0.9, vz, 0.48, 0.9, 3, VENDING, 0])
    return lamps, signs


# Where the camera goes (the scene's takes: from, to)
TAKE_EYES = [((0.4, 1.6, 4.0), (0.1, 1.6, -10.0)), ((0.6, 1.45, 0.5), (0.4, 1.5, -1.5)),
             ((-4.5, 1.6, -3.0), (4.5, 1.6, -4.0))]


def eyes():
    out = []
    for a, b in TAKE_EYES:
        for k in np.linspace(0, 1, 4):
            out.append(np.array(a) * (1 - k) + np.array(b) * k)
    return out


def seen(points, obstacles):
    """Whether any of the points is seen from any eye past the obstacles."""
    lo = obstacles[:, [0, 2, 4]]
    hi = obstacles[:, [1, 3, 5]]
    for e in eyes():
        for p in points:
            d = np.array(p) - e
            with np.errstate(divide="ignore", invalid="ignore"):
                inv = 1.0 / np.where(np.abs(d) < 1e-9, 1e-9, d)
                t0 = (lo - e) * inv
                t1 = (hi - e) * inv
            tmin = np.minimum(t0, t1).max(axis=1)
            tmax = np.maximum(t0, t1).min(axis=1)
            if not np.any((tmin < tmax) & (tmax > 0) & (tmin < 1)):
                return True
    return False


def face_seen(a, b, y0, y1, obstacles):
    """Whether any of an upright face (a, b as for flat_wall()) is seen."""
    n = np.array([-(b[1] - a[1]), b[0] - a[0]]) / math.hypot(b[0] - a[0], b[1] - a[1])
    pts = [(a[0] + (b[0] - a[0]) * fu + n[0] * 0.5, y0 + (y1 - y0) * fv, a[1] + (b[1] - a[1]) * fu + n[1] * 0.5)
           for fu in np.linspace(0.02, 0.98, 7) for fv in np.linspace(0.02, 0.98, 6)]
    return seen(pts, np.array(obstacles))


def lowest_seen(a, b, y0, y1, obstacles, steps=24):
    """The height from which an upright face (a, b as for flat_wall()) is
    seen past the obstacles from anywhere the camera goes (a step lower, to
    spare), or None where none of it is."""
    n = np.array([-(b[1] - a[1]), b[0] - a[0]]) / math.hypot(b[0] - a[0], b[1] - a[1])
    step = (y1 - y0) / steps
    obstacles = np.array(obstacles)
    for i in range(steps):
        y = y0 + (i + 0.5) * step
        pts = [(a[0] + (b[0] - a[0]) * fu + n[0] * 0.5, y, a[1] + (b[1] - a[1]) * fu + n[1] * 0.5)
               for fu in np.linspace(0.02, 0.98, 9)]
        if seen(pts, obstacles):
            return max(y0, y0 + (i - 1) * step)
    return None


def stands_out(p, obstacles):
    """Whether point p is seen from anywhere the camera goes against
    something brighter than the black walls: the sky or the towers, or the
    road away from the walls (which darken it)."""
    lo, hi = obstacles[:, [0, 2, 4]], obstacles[:, [1, 3, 5]]
    p = np.array(p, float)
    for e in eyes():
        d = p - e
        with np.errstate(divide="ignore", invalid="ignore"):
            inv = 1.0 / np.where(np.abs(d) < 1e-9, 1e-9, d)
            t0, t1 = (lo - e) * inv, (hi - e) * inv
        tmin, tmax = np.minimum(t0, t1).max(axis=1), np.maximum(t0, t1).min(axis=1)
        hit = tmin < tmax
        if np.any(hit & (tmax > 1e-4) & (tmin < 1.0 - 1e-4)):
            continue  # hidden from this eye
        # What lies behind it: the nearest wall beyond, or the ground
        beyond = hit & (tmax > 1.0 + 1e-4)
        t_wall = np.maximum(tmin[beyond], 1.0).min() if np.any(beyond) else np.inf
        t_ground = -e[1] / d[1] if d[1] < 0 else np.inf
        if t_ground < t_wall:
            q = e + d * t_ground
            if abs(q[0]) < STREET_HALF - 0.75:
                return True
        elif t_wall == np.inf:
            return True
    return False


def outlines(m, obstacles, per):
    """Of the mesh m (quads, per = 6 indices, or lines, per = 2), what stands
    out against the light (stands_out()): an upright quad from the lowest
    height where it does (a step lower, to spare), another quad whole or not
    at all, a line whole or not at all."""
    out = Mesh()
    pos = [np.array(v) for v in m.pos]

    def copy(ids, points=None):
        new = [out.vertex(points[k] if points else m.pos[i], m.nrm[i], m.uv[i], m.col[i][:3])
               for k, i in enumerate(ids)]
        if per == 2:
            out.idx += new
        else:
            out.tri(new[0], new[1], new[2])
            out.tri(new[0], new[2], new[3])

    for k in range(0, len(m.idx), per):
        if per == 2:
            a, b = pos[m.idx[k]], pos[m.idx[k + 1]]
            if any(stands_out(a + (b - a) * f, obstacles) for f in (0.1, 0.3, 0.5, 0.7, 0.9)):
                copy(m.idx[k:k + 2])
            continue
        ids = [m.idx[k], m.idx[k + 1], m.idx[k + 2], m.idx[k + 5]]
        p0, p1, p2, p3 = (pos[i] for i in ids)
        upright = abs(p0[1] - p1[1]) < 1e-6 and abs(p2[1] - p3[1]) < 1e-6 and p2[1] > p0[1] + 1e-3
        if not upright:
            mid = (p0 + p1 + p2 + p3) / 4
            if any(stands_out(mid + (c - mid) * 0.8, obstacles) for c in (mid, p0, p1, p2, p3)):
                copy(ids)
            continue
        steps = int(min(24, max(1, (p2[1] - p0[1]) / 0.5)))
        for i in range(steps):
            f = (i + 0.5) / steps
            left, right = p0 + (p3 - p0) * f, p1 + (p2 - p1) * f
            if any(stands_out(left + (right - left) * g, obstacles) for g in (0.15, 0.5, 0.85)):
                f = max(0.0, (i - 1) / steps)
                copy(ids, [p0 + (p3 - p0) * f, p1 + (p2 - p1) * f, p2, p3])
                break
    return out


def tower_face(m, a, b, y0, y1, top, color, column):
    """A face of a tower (a, b as for flat_wall()): uv counts bays across and
    floors up, the top being floor TOWER_TOP."""
    ax, az = a
    bx, bz = b
    width = math.hypot(bx - ax, bz - az)
    n = (-(bz - az) / width, 0.0, (bx - ax) / width)
    s1 = width / column / FACADE_UV_DIV
    t0 = ((y0 - top) / TOWER_FLOOR + TOWER_TOP) / FACADE_UV_DIV
    t1 = ((y1 - top) / TOWER_FLOOR + TOWER_TOP) / FACADE_UV_DIV
    m.quad([(ax, y0, az), (bx, y0, bz), (bx, y1, bz), (ax, y1, az)], [(0.0, t0), (s1, t0), (s1, t1), (0.0, t1)], n,
           color)


def make_towers(rng, obstacles):
    """The towers: the faces that look towards the passage, from where its
    end hides them. Returns the mesh, the boxes (for the reflection picture)
    and the warning lights."""
    m = Mesh()
    boxes, lights = [], []
    # (x, z, half width, half depth, height, style, angle)
    specs = [(0.0, -760.0, 34.0, 30.0, 455.0, TOWER_GLASS, 0.18)]
    while len(specs) < 40:
        x = float(np.clip(rng.normal(0.0, 150.0), -520, 520))
        z = rng.uniform(-1500.0, -520.0)
        hw = rng.uniform(18.0, 36.0)
        hd = rng.uniform(16.0, 32.0)
        h = rng.uniform(130.0, 330.0) * (1.25 if abs(x) < 150 else 1.0)
        r = max(hw, hd) * 1.42
        if any(abs(x - s[0]) < max(s[2], s[3]) * 1.42 + r + 6 and abs(z - s[1]) < max(s[2], s[3]) * 1.42 + r + 6
               for s in specs):
            continue
        specs.append((x, z, hw, hd, min(h, 420.0), int(rng.choice([TOWER_GRID, TOWER_GLASS, TOWER_FINS])),
                      rng.uniform(0.0, math.pi / 2)))
    eye = np.array([FAR_EYE[0], FAR_EYE[2]])
    for x, z, hw, hd, h, style, angle in specs:
        seed = int(rng.integers(16))
        column = float(rng.choice([2.5, 3.0, 3.75]))
        crown = rng.random() < 0.5
        shade = int(rng.integers(6, 16))
        ca, sa = math.cos(angle), math.sin(angle)
        dist = math.hypot(x - FAR_EYE[0], z - FAR_EYE[2])
        color = ((min(15, int(h / 32.0)) << 4) | seed, style * 32 + (16 if crown else 0) + shade,
                 min(255, round(dist / TOWER_DISTANCE)))
        # The base is hidden behind the passage's end
        hidden = 1.6 + (END_H - 1.6) * abs(z) / abs(Z_END) - 8.0
        tiers = [(hw, hd, 0.0, h)]
        if rng.random() < 0.55 and h > 200:
            k = rng.uniform(0.55, 0.8)
            tiers = [(hw, hd, 0.0, h * k), (hw * rng.uniform(0.6, 0.8), hd * rng.uniform(0.6, 0.8), h * k, h)]

        def at(lx, lz):
            return (x + lx * ca - lz * sa, z + lx * sa + lz * ca)

        for ti, (w, d, y0, y1) in enumerate(tiers):
            y0 = max(y0, hidden)
            corners = [at(-w, d), at(w, d), at(w, -d), at(-w, -d)]
            for i in range(4):
                a, b = corners[i], corners[(i + 1) % 4]
                n = np.array([-(b[1] - a[1]), b[0] - a[0]])
                mid = (np.array(a) + np.array(b)) / 2
                if np.dot(n, eye - mid) <= 0:
                    continue
                # (only what can be seen past the passage: the rest is
                # left out, which saves the renderer the spans of it)
                low = lowest_seen(a, b, y0, y1, obstacles)
                if low is None:
                    continue
                tower_face(m, a, b, low, y1, h, color, column)
            boxes.append((x, z, w, d, angle, y1, style, seed, crown, h))
        # Warning lights on the top: at its corners nearest the passage, one
        # in the middle of a narrow one
        w, d = tiers[-1][0], tiers[-1][1]
        corners = sorted([at(-w, d), at(w, d), at(w, -d), at(-w, -d)], key=lambda c: -c[1])
        tops = corners[:2] if w > 22 else [((corners[0][0] + corners[1][0]) / 2, (corners[0][1] + corners[1][1]) / 2)]
        for cx, cz in tops:
            lights.append((cx, h + 0.8, cz))
    return m, boxes, lights


# ---------------------------------------------------------------------------
# The rest of the model

def make_road(alleys):
    """The ground of the passage (and of the alleys): rows short where the
    camera goes, longer away; the shader knows the place from the position."""
    m = Mesh()
    zs = [Z_NEAR]
    z = Z_NEAR
    while z > Z_END:
        if z > 1.0:
            step = 3.0
        elif z > -4.0:
            step = 1.0
        elif z > -24.0:
            step = 4.0
        elif z > -60.0:
            step = 9.0
        elif z > -140.0:
            step = 26.0
        else:
            step = 40.0
        z = max(Z_END, z - step)
        zs.append(z)
    xs = [-STREET_HALF, STREET_HALF]
    ids = {}
    for r, zv in enumerate(zs):
        for c, xv in enumerate(xs):
            ids[r, c] = m.vertex((xv, 0.0, zv), (0, 1, 0))
    for r in range(len(zs) - 1):
        for c in range(len(xs) - 1):
            a, b = ids[r, c], ids[r, c + 1]
            d, e = ids[r + 1, c], ids[r + 1, c + 1]
            m.tri(a, b, e)
            m.tri(a, e, d)
    for side, z0, z1 in alleys:
        sx = -1.0 if side == 0 else 1.0
        x0, x1 = sx * STREET_HALF, sx * BACK_X
        p = [(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)]
        if sx < 0:
            p = [p[0], p[3], p[2], p[1]]
        m.quad(p, [(0, 0)] * 4, (0, 1, 0), (255, 255, 255))
    return m


def make_ceiling():
    """The overcast, lit from below: most over the towers, some over the
    streets around."""
    m = Mesh()
    zs = [-40.0, -300.0, -1000.0, -3000.0, -8000.0, -20000.0]
    cols = 4
    ids = {}
    for r, z in enumerate(zs):
        half = abs(z) * 1.6 + 600.0
        for c in range(cols + 1):
            x = -half + 2 * half * c / cols
            glow = 0.35 + 0.65 * math.exp(-((x - CLUSTER[0]) / 1100.0) ** 2 - ((z - CLUSTER[1]) / 1500.0) ** 2)
            glow *= 1.0 - 0.45 * smoothstep(3000.0, 15000.0, abs(z))
            ids[r, c] = m.vertex((x, CEILING_Y, z), (0, -1, 0), (x / CEILING_UV / 4, -z / CEILING_UV / 4),
                                 (glow * 255, 0, 0))
    for r in range(len(zs) - 1):
        for c in range(cols):
            a, b = ids[r, c], ids[r, c + 1]
            d, e = ids[r + 1, c], ids[r + 1, c + 1]
            # Seen from below: counterclockwise from beneath
            m.tri(a, e, b)
            m.tri(a, d, e)
    return m


def make_env(boxes):
    """The far city seen from the ground of the passage: 0..15 by how bright
    (the fog dark, the lit clouds middling, the windows bright)."""
    env = np.zeros((ENV_H, ENV_W))
    ox, oy, oz = ENV_FROM
    for j in range(ENV_H):
        e = (j + 0.5) / ENV_H * ENV_Y
        for i in range(ENV_W):
            X = ((i + 0.5) / ENV_W * 2 - 1) * ENV_X
            n = math.hypot(X, 1.0)
            dx, dz = X / n, -1.0 / n
            best, value = 1e9, None
            for cx, cz, hw, hd, angle, top, style, seed, crown, peak in boxes:
                # The ray in the box's frame: its horizontal distance into it
                ca, sa = math.cos(angle), math.sin(angle)
                rx, rz = ox - cx, oz - cz
                lx, lz = rx * ca + rz * sa, -rx * sa + rz * ca
                ldx, ldz = dx * ca + dz * sa, -dx * sa + dz * ca
                ts = []
                for half, o, d in ((hw, lx, ldx), (hd, lz, ldz)):
                    if abs(d) < 1e-9:
                        if not -half <= o <= half:
                            ts = None
                            break
                        ts.append((-1e9, 1e9))
                    else:
                        a, b = (-half - o) / d, (half - o) / d
                        ts.append((min(a, b), max(a, b)))
                if ts is None:
                    continue
                t0 = max(ts[0][0], ts[1][0])
                t1 = min(ts[0][1], ts[1][1])
                if t0 > t1 or t1 < 0:
                    continue
                y = oy + e * t0
                if y > top or t0 >= best:
                    continue
                lit = {TOWER_GRID: 0.5, TOWER_GLASS: 0.62, TOWER_FINS: 0.45}[style]
                band = ((int(y / 16.0) * 7919 + seed * 104729) % 97) / 97.0
                bright = lit * (0.55 + 0.6 * band)
                if crown and peak - y < 7.0:
                    bright = 0.8
                best, value = t0, (bright, y)
            if value is not None:
                b, y = value
                h = haze(best, y)
                env[j, i] = b * (1 - h) * 15.0 + h * 1.0
            else:
                # The clouds, lit from below, and the fog under them
                t = (CEILING_Y - oy) / e
                glow = 0.35 + 0.65 * math.exp(-((ox + dx * t - CLUSTER[0]) / 1100.0) ** 2
                                              - ((oz + dz * t - CLUSTER[1]) / 1500.0) ** 2)
                h = haze(min(t, 20000.0), 60.0)
                env[j, i] = 3.0 + glow * 4.5 - h * 1.5
    # The end of the passage hides the ground of the far city
    for i in range(ENV_W):
        top = END_H / abs(Z_END - oz)
        for j in range(ENV_H):
            e = (j + 0.5) / ENV_H * ENV_Y
            if e < top:
                env[j, i] = 0.5
    # Water is never quite still: blur it, more up and down
    k = np.array([1, 2, 3, 2, 1], np.float64)
    k /= k.sum()
    env = np.apply_along_axis(lambda c: np.convolve(np.pad(c, 2, mode="edge"), k, mode="valid"), 0, env)
    env = np.apply_along_axis(lambda r: np.convolve(np.pad(r, 1, mode="edge"), [0.25, 0.5, 0.25], mode="valid"), 1, env)
    return np.clip(np.round(env), 0, 15).astype(np.uint8)


def make_noise():
    """64 x 64 values 0..15 that repeat: smooth noise of two sizes, spread
    evenly over the 16 values."""
    n = 0.65 * tileable_noise(NOISE_SIZE, 8, 61) + 0.35 * tileable_noise(NOISE_SIZE, 16, 62)
    order = np.argsort(n, axis=None)
    ranks = np.empty(n.size, np.int64)
    ranks[order] = np.arange(n.size)
    return (ranks * 16 // n.size).reshape(n.shape).astype(np.uint8)


def make_grain():
    """64 x 64 values that repeat: the grain of the asphalt, white noise of
    two sizes (a texel and two) in 0..254, and 255 for a stone."""
    r = np.random.default_rng(63)
    fine = r.integers(0, 256, (NOISE_SIZE, NOISE_SIZE))
    coarse = np.repeat(np.repeat(r.integers(0, 256, (NOISE_SIZE // 2, NOISE_SIZE // 2)), 2, 0), 2, 1)
    grain = np.minimum((fine + coarse) // 2, 254)
    grain[fine > 246] = 255
    return grain.astype(np.uint8)


def nibbles(a):
    """Two values to a byte, the left one in the low half, row by row."""
    a = a.astype(np.uint8)
    return bytes((a[:, 0::2] | a[:, 1::2] << 4).flatten())


# ---------------------------------------------------------------------------
# Output

def write_constants(path, noise, grain, env, heights, lamps, signs, lights, near, window_lights):
    lines = [
        "#ifndef DEMO3D_NIGHTMARE_CITY_CONSTANTS_HPP",
        "#define DEMO3D_NIGHTMARE_CITY_CONSTANTS_HPP",
        "",
        "// Generated by assets/3d/nightmare_city/make_assets.py: the measures of the",
        "// model that the scene's code needs (meters; see the script), the lights,",
        "// and the tables its shaders read.",
        "",
        "#include <stdint.h>",
        "",
        "namespace nightmare_city_model {",
        "",
    ]
    consts = {
        "STREET_HALF": STREET_HALF, "Z_NEAR": Z_NEAR, "Z_END": Z_END,
        "FOG_DENSITY": FOG_DENSITY, "FOG_HEIGHT": FOG_HEIGHT,
        "CEILING_Y": CEILING_Y, "CEILING_UV": CEILING_UV, "FACADE_UV_DIV": FACADE_UV_DIV,
        "TOWER_FLOOR": TOWER_FLOOR, "TOWER_DISTANCE": TOWER_DISTANCE, "TOWER_TOP": TOWER_TOP,
        "CROWN_FLOORS": CROWN_FLOORS, "ENV_X": ENV_X, "ENV_Y": ENV_Y, "WALL_STEP": WALL_STEP,
        "GLOW_SOFT": GLOW_SOFT, "GLOW_LAMP": GLOW_LAMP, "GLOW_RECT": GLOW_RECT, "GLOW_FRAME": GLOW_FRAME,
        "BLOOM": BLOOM,
    }
    for k, v in consts.items():
        lines.append(f"constexpr float {k} = {float(v)!r}f;")
    lines += [f"constexpr int ENV_W = {ENV_W}, ENV_H = {ENV_H};", f"constexpr int WALL_COUNT = {WALL_COUNT};",
              f"constexpr uint8_t FOG_RGB[3] = {{{FOG_RGB[0]}, {FOG_RGB[1]}, {FOG_RGB[2]}}};", ""]

    def table(name, ctype, data, per=24, fmt="{}"):
        lines.append(f"alignas(4) constexpr {ctype} {name}[{len(data)}] = {{")
        for i in range(0, len(data), per):
            lines.append("    " + " ".join(fmt.format(b) + "," for b in data[i:i + per]))
        lines.append("};")

    lines += [f"// Noise that repeats: {NOISE_SIZE} x {NOISE_SIZE} values 0..255 (top row first; 16",
              "// levels, spread evenly)",
              f"constexpr int NOISE_SIZE = {NOISE_SIZE};"]
    table("NOISE", "uint8_t", bytes((noise.astype(np.uint32) * 17).astype(np.uint8).flatten()), fmt="0x{:02x}")
    lines += ["", "// The grain of the asphalt: white noise that repeats, the same size"]
    table("GRAIN", "uint8_t", bytes(grain.flatten()), fmt="0x{:02x}")
    lines += ["", "// The far city seen from the ground for the reflections, 0..15 by how bright:",
              "// ENV_W columns across (ENV_X * (2 * i / ENV_W - 1) = across / ahead) by ENV_H",
              "// rows up (ENV_Y * j / ENV_H = tan of the height above the horizon), the",
              "// lowest row first, two to a byte"]
    table("ENV", "uint8_t", nibbles(env), fmt="0x{:02x}")
    lines += ["", "// The heights of the walls along the passage (left, then right; meters, 0 at",
              "// an alley), one every WALL_STEP m from Z_NEAR on"]
    table("WALL_HEIGHT", "uint8_t", [int(round(v)) for v in heights.flatten()])
    lines += ["", "// The lamps on the walls",
              "struct Lamp {", "  float x, y, z;", "  uint8_t kind;     // 0 sodium, 1 white, 2 fluorescent",
              "  uint8_t flicker;  // 0 steady, 1 failing, 2 dying", "};",
              f"constexpr int LAMP_COUNT = {len(lamps)};", "constexpr Lamp LAMPS[LAMP_COUNT] = {"]
    for x, y, z, kind, flicker, side in lamps:
        lines.append(f"    {{{x:.3f}f, {y:.3f}f, {z:.3f}f, {kind}, {flicker}}},")
    lines += ["};", "", "// The signs and vending machines (their bodies are in the model)",
              "struct Sign {", "  float x, y, z;         // the middle of the lit face", "  float halfW, halfH;",
              "  uint8_t color;          // of the scene's sign colors",
              "  uint8_t style;          // 0 neon outline, 1 lit panel, 2 vending machine (lit in the model)",
              "  uint8_t flicker;        // 0 steady, 1 failing", "};",
              f"constexpr int SIGN_COUNT = {len(signs)};", "constexpr Sign SIGNS[SIGN_COUNT] = {"]
    for x, y, z, hw, hh, color, style, flicker in signs:
        lines.append(f"    {{{x:.3f}f, {y:.3f}f, {z:.3f}f, {hw:.3f}f, {hh:.3f}f, {color}, {style}, {flicker}}},")
    lines += ["};", "", "// The warning lights on the towers",
              f"constexpr int WARNING_COUNT = {len(lights)};", "constexpr float WARNING[WARNING_COUNT][3] = {"]
    for x, y, z in lights:
        lines.append(f"    {{{x:.2f}f, {y:.2f}f, {z:.2f}f}},")
    lines += ["};", "", "// The facades along the passage near the camera, which the scene cuts at the",
              "// near plane", "struct NearWall {", "  float x, z0, z1;     // z0 the near end", "  float y0, y1;", "};",
              f"constexpr int NEAR_WALL_COUNT = {len(near)};", "constexpr NearWall NEAR_WALLS[NEAR_WALL_COUNT] = {"]
    for x, z0, z1, y0, y1 in near:
        lines.append(f"    {{{x:.2f}f, {z0:.3f}f, {z1:.3f}f, {y0:.3f}f, {y1:.3f}f}},")
    lines += ["};", "", "// The lit windows and shop windows on the passage (near enough for the rain",
              "// in their light): the middle and the color",
              "struct WindowLight {", "  float x, y, z;", "  uint8_t rgb[3];", "};",
              f"constexpr int WINDOW_LIGHT_COUNT = {len(window_lights)};",
              "constexpr WindowLight WINDOW_LIGHTS[WINDOW_LIGHT_COUNT] = {"]
    for (x, y, z), c in window_lights:
        rgb = ", ".join(str(int(round(v))) for v in c)
        lines.append(f"    {{{x:.2f}f, {y:.2f}f, {z:.2f}f, {{{rgb}}}}},")
    lines += ["};", "", "}  // namespace nightmare_city_model", "", "#endif", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def main():
    rng = np.random.default_rng(int(os.environ.get("SEED", "3")))
    g = Gltf()
    plain = g.material("Plain")
    print(f"{os.path.relpath(OUT)}:")
    street, windows, alleys, heights, obstacles, near, buildings, lit = make_street(rng)
    towers, boxes, lights = make_towers(rng, obstacles)
    lamps, signs = make_street_lights(rng, alleys, heights)
    clutter, wires = make_clutter(rng, buildings, lamps, signs, windows)
    # (against the black walls the clutter does not show: only what stands
    # out against the light is kept)
    clutter = outlines(clutter, obstacles, 6).hazed()
    wires = outlines(wires, obstacles, 2)
    g.node("Ceiling", make_ceiling(), plain)
    g.node("Towers", towers, plain)
    g.node("Street", street, plain)
    for name, mesh, per, mode in (("Clutter", clutter, 3, 4), ("Wires", wires, 2, 1)):
        near_part, far_part = mesh.split(CLUTTER_SPLIT, per)
        g.node(name, near_part, plain, mode=mode)
        g.node(name + "Far", far_part, plain, mode=mode)
    g.node("Road", make_road(alleys), plain)
    g.node("Windows", windows, plain)
    g.save(OUT)
    noise = make_noise()
    grain = make_grain()
    env = make_env(boxes)
    Image.fromarray(np.flipud(env) * 17, "L").resize((ENV_W * 4, ENV_H * 4), Image.NEAREST).save(
        os.path.join(HERE, "env.png"))
    if len(sys.argv) > 1:
        write_constants(sys.argv[1], noise, grain, env, heights, lamps, signs, lights, near, lit)


if __name__ == "__main__":
    main()
