#!/usr/bin/env python3
"""Generate plant_by_the_window.glb, the model of demo3d's scene "plant by the
window", and its textures (also written as PNG files next to it, for a look):

  python3 assets/3d/plant_by_the_window/make_assets.py
  bin/gltf2cpp --vertex-format packed --namespace plant_by_the_window_model \\
      assets/3d/plant_by_the_window/plant_by_the_window.glb \\
      example/common/demo3d/model/plant_by_the_window.hpp

(`make model` in example/wasm/demo3d/ does both.)

The room is in meters: the window is in the plane z = 0 and the room on the +z
side of it, x runs to the right as seen from the room, y up, and the top of
the sill is y = 0. The nodes are the pieces the scene puts with materials and
shaders of its own (example/common/demo3d/plant_by_the_window.cpp); the
numbers shared with it are written to the header as constants (see
`CONSTANTS` at the end), and so is the lace, which the scene's shader reads
at 4 bits a texel instead of a texture (lace.png is only for a look).

Everything is made by formulas from a fixed seed, so the output is the same
on every run.
"""

import io
import math
import os

import numpy as np
import pygltflib
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "plant_by_the_window.glb")

# ---------------------------------------------------------------------------
# The room

WINDOW_LEFT, WINDOW_RIGHT = -0.66, 0.96   # the opening in the wall
WINDOW_TOP = 1.30
RECESS = 0.30                             # from the window to the room's wall
NOSING = 0.03                             # the sill beyond the wall
SILL_THICKNESS = 0.04
BAR = 0.055                               # width of the frame's bars
BAR_FRONT, BAR_BACK = 0.03, -0.035        # their faces
RAIL_HEIGHT = 0.07                        # the bottom rail
MULLION_X = -0.20                         # the upright bar in the window
TRANSOM_Y = 0.84                          # the level one
WALL_LEFT, WALL_RIGHT = -1.75, 1.55
WALL_BOTTOM, WALL_TOP = -0.95, 1.65
WALLPAPER_TILE = 0.26                     # meters per repeat

# The garden: a picture on a plane behind the window
GARDEN_Z = -4.0
GARDEN_X0, GARDEN_X1 = -9.0, 8.0
GARDEN_Y0, GARDEN_Y1 = -3.0, 3.2

# The curtains hang in front of the wall
CURTAIN_Z = RECESS + 0.07
CURTAIN_TOP, CURTAIN_BOTTOM = 1.50, -0.80
CURTAIN_TILE = 0.20                       # meters of cloth per repeat of the lace
CURTAIN_GATHER = 1.5                      # cloth per width as it hangs
CURTAIN_NEAR = (0.50, 1.14)               # x range: the two halves, parted
CURTAIN_FAR = (-0.82, -0.15)
CURTAIN_COLS, CURTAIN_ROWS = 3, 4

# The pot (its foot is the origin of the nodes Pot, Soil and Trunk)
POT_SEGMENTS = 14
POT_HEIGHT = 0.135
POT_RIM_RADIUS = 0.079
SOIL_Y, SOIL_RADIUS = 0.118, 0.066
SAUCER_RADIUS, SAUCER_HEIGHT = 0.088, 0.016

# Sill: texture coordinates per meter (they carry the position to its shader)
SILL_UV_PER_METER = 8.0

rng = np.random.default_rng(20261216)


# ---------------------------------------------------------------------------
# Meshes

class Mesh:
    def __init__(self):
        self.pos, self.nrm, self.uv, self.col, self.idx = [], [], [], [], []

    def vertex(self, p, n=(0, 1, 0), uv=(0, 0), color=(255, 255, 255)):
        self.pos.append([float(v) for v in p])
        self.nrm.append([float(v) for v in n])
        self.uv.append([float(v) for v in uv])
        self.col.append([int(round(v)) for v in color] + [255])
        return len(self.pos) - 1

    def tri(self, a, b, c):
        self.idx += [a, b, c]

    def quad(self, a, b, c, d, color=(255, 255, 255), uvs=None, colors=None):
        """Counter-clockwise quad a-b-c-d with a flat normal."""
        pa, pb, pd = (np.array(v, np.float64) for v in (a, b, d))
        n = np.cross(pb - pa, pd - pa)
        n = n / (np.linalg.norm(n) or 1.0)
        uvs = uvs or [(0, 0)] * 4
        colors = colors or [color] * 4
        i = [self.vertex(p, n, t, c) for p, t, c in zip((a, b, c, d), uvs, colors)]
        self.tri(i[0], i[1], i[2])
        self.tri(i[0], i[2], i[3])

    def arrays(self):
        return (np.array(self.pos, np.float32), np.array(self.nrm, np.float32),
                np.array(self.uv, np.float32), np.array(self.col, np.uint8),
                np.array(self.idx, np.uint16))


def shade(color, k):
    return tuple(min(255.0, c * k) for c in color)


# Painted wood, by the way a face looks: towards the room (in the shade, with
# the bright window behind), sideways (the sky lights it), up (the sun) and
# down
WOOD_FRONT = (214, 217, 226)
WOOD_SIDE = (238, 240, 244)
WOOD_TOP = (255, 252, 243)
WOOD_DOWN = (176, 181, 196)


def box(m, x0, x1, y0, y1, z0, z1, faces="xXyYZ"):
    """The faces of a box that show from the room: x / X towards -x / +x and
    so on (no back face unless asked for)."""
    if "Z" in faces:
        m.quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), WOOD_FRONT)
    if "X" in faces:
        m.quad((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), WOOD_SIDE)
    if "x" in faces:
        m.quad((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), WOOD_SIDE)
    if "Y" in faces:
        m.quad((x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0), WOOD_TOP)
    if "y" in faces:
        m.quad((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), WOOD_DOWN)


def make_frame():
    """The window's frame, the sides of the recess and the edge of the sill."""
    m = Mesh()
    zf, zb = BAR_FRONT, BAR_BACK
    # The sides of the recess, lighter towards the window
    near, far = (236, 238, 243), (196, 199, 208)
    m.quad((WINDOW_LEFT, 0, RECESS), (WINDOW_LEFT, 0, 0), (WINDOW_LEFT, WINDOW_TOP, 0),
           (WINDOW_LEFT, WINDOW_TOP, RECESS), colors=[far, near, near, far])
    m.quad((WINDOW_RIGHT, 0, 0), (WINDOW_RIGHT, 0, RECESS), (WINDOW_RIGHT, WINDOW_TOP, RECESS),
           (WINDOW_RIGHT, WINDOW_TOP, 0), colors=[near, far, far, near])
    top_near, top_far = shade(near, 0.9), shade(far, 0.9)
    m.quad((WINDOW_LEFT, WINDOW_TOP, 0), (WINDOW_RIGHT, WINDOW_TOP, 0), (WINDOW_RIGHT, WINDOW_TOP, RECESS),
           (WINDOW_LEFT, WINDOW_TOP, RECESS), colors=[top_near, top_near, top_far, top_far])
    # Bars
    box(m, WINDOW_LEFT, WINDOW_RIGHT, 0, RAIL_HEIGHT, zb, zf, "YZ")                     # bottom rail
    box(m, WINDOW_LEFT, WINDOW_RIGHT, WINDOW_TOP - BAR, WINDOW_TOP, zb, zf, "yZ")       # top rail
    box(m, WINDOW_LEFT, WINDOW_LEFT + BAR, RAIL_HEIGHT, WINDOW_TOP - BAR, zb, zf, "XZ")  # jambs
    box(m, WINDOW_RIGHT - BAR, WINDOW_RIGHT, RAIL_HEIGHT, WINDOW_TOP - BAR, zb, zf, "xZ")
    box(m, MULLION_X - BAR / 2, MULLION_X + BAR / 2, RAIL_HEIGHT, WINDOW_TOP - BAR, zb, zf, "xXZ")
    for x0, x1 in ((WINDOW_LEFT + BAR, MULLION_X - BAR / 2), (MULLION_X + BAR / 2, WINDOW_RIGHT - BAR)):
        box(m, x0, x1, TRANSOM_Y - BAR / 2, TRANSOM_Y + BAR / 2, zb, zf, "yYZ")
    # The edge of the sill
    z = RECESS + NOSING
    box(m, WINDOW_LEFT - 0.03, WINDOW_RIGHT + 0.03, -SILL_THICKNESS, 0, RECESS, z, "xXZ")
    return m


def make_sill():
    """The top of the sill, in strips; uv = (x, z) for its shader."""
    m = Mesh()
    z0, z1 = BAR_FRONT, RECESS + NOSING
    xs = np.linspace(WINDOW_LEFT, WINDOW_RIGHT, 9)
    k = SILL_UV_PER_METER
    for x0, x1 in zip(xs[:-1], xs[1:]):
        m.quad((x0, 0, z1), (x1, 0, z1), (x1, 0, z0), (x0, 0, z0),
               uvs=[(x0 * k, z1 * k), (x1 * k, z1 * k), (x1 * k, z0 * k), (x0 * k, z0 * k)])
    # (the ends of the sill's edge, beside the recess)
    for x0, x1 in ((WINDOW_LEFT - 0.03, WINDOW_LEFT), (WINDOW_RIGHT, WINDOW_RIGHT + 0.03)):
        m.quad((x0, 0, z1), (x1, 0, z1), (x1, 0, RECESS), (x0, 0, RECESS),
               uvs=[(x0 * k, z1 * k), (x1 * k, z1 * k), (x1 * k, RECESS * k), (x0 * k, RECESS * k)])
    return m


def make_wall():
    """The wall around the window, papered; in strips, so that no triangle is
    large on the screen."""
    m = Mesh()
    t = 1.0 / WALLPAPER_TILE

    def strip(x0, x1, y0, y1, step=0.26):
        n = max(1, int(math.ceil((x1 - x0) / step)))
        xs = np.linspace(x0, x1, n + 1)
        for a, b in zip(xs[:-1], xs[1:]):
            m.quad((a, y0, RECESS), (b, y0, RECESS), (b, y1, RECESS), (a, y1, RECESS),
                   uvs=[(a * t, -y0 * t), (b * t, -y0 * t), (b * t, -y1 * t), (a * t, -y1 * t)])

    strip(WALL_LEFT, WALL_RIGHT, WALL_BOTTOM, -SILL_THICKNESS)        # below the sill
    strip(WALL_LEFT, WINDOW_LEFT, -SILL_THICKNESS, WALL_TOP)          # left of the window
    strip(WINDOW_RIGHT, WALL_RIGHT, -SILL_THICKNESS, WALL_TOP)        # right of it
    strip(WINDOW_LEFT, WINDOW_RIGHT, WINDOW_TOP, WALL_TOP)            # above it
    return m


GARDEN_STRIPS = [GARDEN_X0, -4.0, 1.5, GARDEN_X1]


def make_garden():
    """Three strips: a triangle that reaches behind the viewer is not drawn,
    and these do not, whichever way the scene's cameras look along the
    window. (No more of them: the picture has nothing that would show how
    the texture runs along a span.)"""
    m = Mesh()
    for x0, x1 in zip(GARDEN_STRIPS[:-1], GARDEN_STRIPS[1:]):
        u0 = (x0 - GARDEN_X0) / (GARDEN_X1 - GARDEN_X0)
        u1 = (x1 - GARDEN_X0) / (GARDEN_X1 - GARDEN_X0)
        m.quad((x0, GARDEN_Y0, GARDEN_Z), (x1, GARDEN_Y0, GARDEN_Z), (x1, GARDEN_Y1, GARDEN_Z),
               (x0, GARDEN_Y1, GARDEN_Z), uvs=[(u0, 1), (u1, 1), (u1, 0), (u0, 0)])
    return m


def make_hexagon():
    """A spot of light out of focus: radius 1 in the xy plane, white in the
    middle and dim at the outline, for additive blending."""
    m = Mesh()
    c = m.vertex((0, 0, 0), (0, 0, 1), (0, 0), (255, 255, 255))
    i = [m.vertex((math.cos(a), math.sin(a), 0), (0, 0, 1), (0, 0), (56, 56, 56))
         for a in (math.pi / 6 + k * math.pi / 3 for k in range(6))]
    for k in range(6):
        m.tri(c, i[k], i[(k + 1) % 6])
    return m


def lathe(m, profile, segments, color_of, u_repeat=2.0):
    """Turn the profile [(radius, y, v)] around +Y. Normals are smooth around
    the axis and follow the profile's own slope."""
    rings = []
    for j, (r, y, v) in enumerate(profile):
        # The slope of the profile at this point (one-sided at the ends)
        a = profile[max(j - 1, 0)]
        b = profile[min(j + 1, len(profile) - 1)]
        dr, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dr, dy) or 1.0
        nr, ny = dy / length, -dr / length
        ring = []
        for i in range(segments + 1):
            ang = 2 * math.pi * i / segments
            c, s = math.cos(ang), math.sin(ang)
            ring.append(m.vertex((r * c, y, r * s), (nr * c, ny, nr * s),
                                 (u_repeat * i / segments, v), color_of(j)))
        rings.append(ring)
    for lo, hi in zip(rings[:-1], rings[1:]):
        for i in range(segments):
            # (counter-clockwise from outside when the profile runs upwards)
            m.tri(lo[i], hi[i], hi[i + 1])
            m.tri(lo[i], hi[i + 1], lo[i + 1])


def make_pot():
    """A terracotta pot on its saucer. uv = (around, twice; down the picture
    of the clay); the vertex colors are the shade under the rim and at the
    foot."""
    m = Mesh()
    white, dim, dark = (255, 255, 255), (200, 190, 186), (140, 128, 124)
    # The body, the rim and the inside down to the soil: separate pieces so
    # that their edges stay sharp
    lathe(m, [(0.052, 0.012, 1.0), (0.066, 0.106, 0.14)], POT_SEGMENTS, lambda j: (dim, dark)[j])
    lathe(m, [(0.0755, 0.103, 0.30), (POT_RIM_RADIUS, POT_HEIGHT, 0.02)], POT_SEGMENTS, lambda j: white)
    lathe(m, [(POT_RIM_RADIUS, POT_HEIGHT, 0.02), (0.069, POT_HEIGHT, 0.10)], POT_SEGMENTS, lambda j: white)
    lathe(m, [(0.069, POT_HEIGHT, 0.10), (SOIL_RADIUS, SOIL_Y, 0.26)], POT_SEGMENTS, lambda j: (dim, dark)[j])
    # The saucer: its rim and the slope inside it
    lathe(m, [(0.078, 0.0, 0.9), (SAUCER_RADIUS, SAUCER_HEIGHT, 0.7)], POT_SEGMENTS, lambda j: (dim, white)[j])
    # (on to below the pot's foot, so that nothing of the sill shows between them)
    lathe(m, [(SAUCER_RADIUS, SAUCER_HEIGHT, 0.7), (0.048, 0.006, 0.42)], POT_SEGMENTS, lambda j: (dim, dark)[j])
    # Its floor, under the pot: seen through the gap below the pot's foot when
    # the eye is low
    c = m.vertex((0, 0.006, 0), (0, 1, 0), (0.5, 0.40), dark)
    ring = [m.vertex((0.048 * math.cos(a), 0.006, 0.048 * math.sin(a)), (0, 1, 0), (2.0 * i / POT_SEGMENTS, 0.42), dark)
            for i, a in enumerate(2 * math.pi * i / POT_SEGMENTS for i in range(POT_SEGMENTS))]
    for i in range(POT_SEGMENTS):
        m.tri(c, ring[(i + 1) % POT_SEGMENTS], ring[i])
    return m


def make_soil():
    m = Mesh()
    c = m.vertex((0, SOIL_Y + 0.004, 0), (0, 1, 0), (0.5, 0.5))
    ring = []
    for i in range(POT_SEGMENTS):
        ang = 2 * math.pi * i / POT_SEGMENTS
        ring.append(m.vertex((SOIL_RADIUS * math.cos(ang), SOIL_Y, SOIL_RADIUS * math.sin(ang)), (0, 1, 0),
                             (0.5 + 0.5 * math.cos(ang), 0.5 + 0.5 * math.sin(ang))))
    for i in range(POT_SEGMENTS):
        m.tri(c, ring[(i + 1) % POT_SEGMENTS], ring[i])
    return m


def tube(m, points, radii, sides, colors):
    """A bent prism along the points."""
    rings = []
    for j, p in enumerate(points):
        p = np.array(p, np.float64)
        a = np.array(points[max(j - 1, 0)], np.float64)
        b = np.array(points[min(j + 1, len(points) - 1)], np.float64)
        axis = (b - a) / np.linalg.norm(b - a)
        side = np.cross(axis, (0.3, 0.1, 1.0))
        side /= np.linalg.norm(side)
        up = np.cross(side, axis)
        ring = []
        for i in range(sides):
            ang = 2 * math.pi * i / sides
            n = side * math.cos(ang) + up * math.sin(ang)
            ring.append(m.vertex(p + n * radii[j], n, (0, 0), colors[j]))
        rings.append(ring)
    for lo, hi in zip(rings[:-1], rings[1:]):
        for i in range(sides):
            k = (i + 1) % sides
            m.tri(lo[i], lo[k], hi[k])
            m.tri(lo[i], hi[k], hi[i])


# The two stems, from the soil up (the scene hangs the leaves on their points)
TRUNK_A = [(0.004, SOIL_Y, -0.004), (0.012, 0.190, 0.004), (-0.002, 0.265, -0.002), (0.006, 0.335, -0.006)]
TRUNK_B = [(0.030, SOIL_Y, 0.016), (0.050, 0.175, 0.030), (0.060, 0.240, 0.040)]


def make_trunk():
    m = Mesh()
    bark, green = (150, 128, 88), (112, 148, 62)
    tube(m, TRUNK_A, [0.0062, 0.0054, 0.0044, 0.0034], 4, [bark, bark, green, green])
    tube(m, TRUNK_B, [0.0050, 0.0042, 0.0032], 4, [bark, green, green])
    return m


def make_petiole():
    """A leaf stalk: from the origin 1 up along +Y, radius 1 (the scene scales
    it)."""
    m = Mesh()
    tube(m, [(0, 0, 0), (0, 1, 0)], [1.0, 0.8], 3, [(104, 150, 56), (124, 172, 64)])
    return m


# The outline of a leaflet: (along, half width), from the stalk to the tip
LEAFLET_STATIONS = [(0.0, 0.0), (0.27, 0.185), (0.70, 0.190), (1.0, 0.0)]
LEAFLET_FOLD = 0.24   # how steeply the halves rise from the midrib
LEAFLET_SAG = 0.11    # how far the tip hangs


def make_leaflet():
    """One leaflet, 1 long along +Z from its stalk at the origin, its upper
    side towards +Y. One strip of triangles from edge to edge, so that a row
    of the screen crosses it in one piece: its halves rise from the midrib,
    which only the normals of the edges tell (the light changes across it).
    uv = (across 0..1, along 0..1)."""
    m = Mesh()

    def at(along, across):  # across: -1, 0 or 1 in half widths
        half = np.interp(along, [s[0] for s in LEAFLET_STATIONS], [s[1] for s in LEAFLET_STATIONS])
        x = across * half
        y = -LEAFLET_SAG * along * along
        n = np.array((-LEAFLET_FOLD * 1.6 * across, 1.0, 2 * LEAFLET_SAG * along))
        n /= np.linalg.norm(n)
        return m.vertex((x, y, along), n, (0.5 + 0.5 * across, along))

    rows = []
    for along, half in LEAFLET_STATIONS:
        rows.append([at(along, 0)] if half == 0 else [at(along, -1), at(along, 1)])
    for lo, hi in zip(rows[:-1], rows[1:]):
        if len(lo) == 1:
            m.tri(lo[0], hi[1], hi[0])
        elif len(hi) == 1:
            m.tri(lo[0], lo[1], hi[0])
        else:
            m.tri(lo[0], lo[1], hi[1])
            m.tri(lo[0], hi[1], hi[0])
    return m


def make_curtain(x0, x1):
    """A sheet hanging in the plane z = CURTAIN_Z; the scene's vertex shader
    blows it. uv = lace repeats; the red and green of the vertex color are the
    place in the sheet, across and down."""
    m = Mesh()
    cloth = (x1 - x0) * CURTAIN_GATHER / CURTAIN_TILE
    drop = (CURTAIN_TOP - CURTAIN_BOTTOM) / CURTAIN_TILE
    grid = []
    for j in range(CURTAIN_ROWS + 1):
        # (more rows towards the hem, which moves the most)
        v = (j / CURTAIN_ROWS) ** 0.8
        row = []
        for i in range(CURTAIN_COLS + 1):
            u = i / CURTAIN_COLS
            row.append(m.vertex((x0 + (x1 - x0) * u, CURTAIN_TOP + (CURTAIN_BOTTOM - CURTAIN_TOP) * v, CURTAIN_Z),
                                (0, 0, 1), (u * cloth, v * drop), (u * 255, v * 255, 0)))
        grid.append(row)
    for lo, hi in zip(grid[:-1], grid[1:]):
        for i in range(CURTAIN_COLS):
            m.tri(lo[i], hi[i], hi[i + 1])
            m.tri(lo[i], hi[i + 1], lo[i + 1])
    return m


def make_star():
    """A glint: four rays in the xy plane, white in the middle and black at the
    outline, for additive blending."""
    m = Mesh()
    c = m.vertex((0, 0, 0), (0, 0, 1), (0, 0), (255, 255, 255))
    ring = []
    for k in range(8):
        ang = k * math.pi / 4
        r = 1.0 if k % 2 == 0 else 0.13
        ring.append(m.vertex((r * math.cos(ang), r * math.sin(ang), 0), (0, 0, 1), (0, 0), (0, 0, 0)))
    for k in range(8):
        m.tri(c, ring[k], ring[(k + 1) % 8])
    return m


# ---------------------------------------------------------------------------
# Textures

def tileable_noise(size, cells, seed):
    """Smooth noise 0..1 that repeats, `cells` random values per side."""
    r = np.random.default_rng(seed)
    grid = r.random((cells, cells))
    ys = np.arange(size) * cells / size
    y0 = ys.astype(int)
    fy = ys - y0
    fy = fy * fy * (3 - 2 * fy)
    rows = grid[y0 % cells] * (1 - fy)[:, None] + grid[(y0 + 1) % cells] * fy[:, None]
    cols = rows[:, y0 % cells] * (1 - fy)[None, :] + rows[:, (y0 + 1) % cells] * fy[None, :]
    return cols


def to_image(rgb):
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def make_wallpaper():
    """Pale stripes with a small sprig, as the wall shows it in the shade."""
    n = 64
    scale = 4
    img = Image.new("RGB", (n * scale, n * scale), (206, 198, 180))
    d = ImageDraw.Draw(img)
    s = scale
    for x in (0, 32):
        d.rectangle([(x + 13) * s, 0, (x + 19) * s - 1, n * s], fill=(214, 206, 189))
        d.line([(x + 12.5) * s, 0, (x + 12.5) * s, n * s], fill=(190, 181, 160), width=s // 2)
        d.line([(x + 19.5) * s, 0, (x + 19.5) * s, n * s], fill=(190, 181, 160), width=s // 2)
    leaf, bud = (164, 178, 146), (212, 166, 150)
    for cx, cy in ((0, 16), (32, 48), (64, 16)):
        cx, cy = cx * s, cy * s
        d.line([cx, cy + 7 * s, cx, cy - 3 * s], fill=leaf, width=s)
        for dx in (-1, 1):
            d.ellipse([cx + dx * 4 * s - 3 * s, cy + s, cx + dx * 4 * s + 3 * s, cy + 4 * s], fill=leaf)
            d.ellipse([cx + dx * 3 * s - 2 * s, cy - 3 * s, cx + dx * 3 * s + 2 * s, cy - s], fill=leaf)
        d.ellipse([cx - 2.5 * s, cy - 7.5 * s, cx + 2.5 * s, cy - 2.5 * s], fill=bud)
    img = img.resize((n, n), Image.LANCZOS)
    a = np.asarray(img, np.float64)
    a += (tileable_noise(n, 16, 1)[:, :, None] - 0.5) * 9   # the paper's fibers
    a += (tileable_noise(n, 4, 2)[:, :, None] - 0.5) * 6
    return to_image(a)


def make_terracotta():
    """Fired clay around the pot: 64 around (the mesh repeats it twice) by 32
    down."""
    w, h = 64, 32
    r = np.random.default_rng(3)
    a = np.empty((h, w, 3))
    a[:] = (226, 128, 82)
    blotch = np.array(Image.fromarray((tileable_noise(64, 5, 4) * 255).astype(np.uint8)).resize((w, h)), np.float64) / 255
    fine = np.array(Image.fromarray((tileable_noise(64, 24, 5) * 255).astype(np.uint8)).resize((w, h)), np.float64) / 255
    a *= (0.90 + 0.16 * blotch + 0.08 * fine)[:, :, None]
    # The marks of the wheel
    rings = 0.985 + 0.03 * np.sin(np.arange(h) * 2.1 + 1.0) * np.sin(np.arange(h) * 0.7)
    a *= rings[:, None, None]
    # Lime that the water left, mostly low on the pot
    bloom = np.clip((tileable_noise(64, 7, 6)[:h] - 0.52) * 3.2, 0, 1) * np.linspace(0.15, 1.0, h)[:, None]
    a += (np.array((244, 226, 208)) - a) * (bloom * 0.55)[:, :, None]
    # Damp at the foot
    damp = np.clip((np.arange(h) - 22) / 9.0, 0, 1)
    a *= (1 - 0.30 * damp)[:, None, None]
    # Grit
    a += (r.random((h, w, 1)) - 0.5) * 16
    return to_image(a)


def make_soil_texture():
    n = 32
    r = np.random.default_rng(7)
    a = np.empty((n, n, 3))
    a[:] = (58, 42, 31)
    a *= (0.55 + 0.9 * tileable_noise(n, 9, 8))[:, :, None]
    a += (r.random((n, n, 1)) - 0.5) * 26
    for _ in range(22):  # bits of bark and perlite
        x, y = r.integers(0, n, 2)
        a[y, x] = (176, 160, 136) if r.random() < 0.35 else (104, 74, 50)
    return to_image(a)


def make_garden_texture():
    """The garden out of focus: 64 x 32 texels that the scene's shader
    enlarges smoothly. From the top: the sky, trees with light between them,
    a hedge, flower beds, and the lawn with a path and more flowers."""
    n = 256
    r = np.random.default_rng(9)
    y = np.linspace(0, 1, n)[:, None]
    x = np.linspace(0, 1, n)[None, :]
    a = np.empty((n, n, 3))
    sky_top, sky_low = np.array((226, 240, 255.0)), np.array((255, 255, 246.0))
    a[:] = sky_top + (sky_low - sky_top) * np.clip(y / 0.25, 0, 1)[:, :, None]

    def blobs(count, y0, y1, r0, r1, colors, alpha=1.0):
        layer = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
        d = ImageDraw.Draw(layer, "RGBA")
        for _ in range(count):
            cx, cy = r.random() * n, (y0 + (y1 - y0) * r.random()) * n
            rad = (r0 + (r1 - r0) * r.random()) * n
            c = colors[r.integers(0, len(colors))]
            d.ellipse([cx - rad, cy - rad * 0.8, cx + rad, cy + rad * 0.8], fill=tuple(c) + (int(255 * alpha),))
        return np.asarray(layer.convert("RGB"), np.float64)

    # Far trees against the sky, light and hazy
    a = blobs(26, 0.00, 0.30, 0.05, 0.11, [(170, 204, 150), (150, 192, 132), (196, 220, 164)], 0.85)
    # Nearer trees, darker, with gaps
    a = blobs(34, 0.10, 0.42, 0.04, 0.10, [(84, 140, 70), (104, 160, 78), (66, 120, 66), (140, 186, 92)], 0.9)
    # Sunlit leaves
    a = blobs(26, 0.04, 0.40, 0.015, 0.04, [(206, 232, 130), (226, 240, 160), (184, 220, 110)], 0.9)
    # The hedge
    a = blobs(40, 0.38, 0.52, 0.04, 0.07, [(52, 104, 58), (66, 120, 60), (44, 92, 56)], 1.0)
    # The lawn in the sun
    lawn = np.array((150, 200, 96.0)) + (np.array((120, 178, 80.0)) - np.array((150, 200, 96.0))) * np.clip((y - 0.52) / 0.48, 0, 1)[:, :, None]
    mask = np.clip((y - 0.52) / 0.04, 0, 1)[:, :, None] * np.ones((1, n, 1))
    a = a * (1 - mask) + lawn * mask
    # Flowers along the hedge
    a = blobs(30, 0.48, 0.60, 0.008, 0.02, [(250, 176, 196), (255, 240, 248), (252, 224, 120), (236, 150, 190)], 0.95)
    # Shadows of the trees on the lawn, a path of pale stones across it, and
    # beds of flowers
    a = blobs(14, 0.60, 1.0, 0.05, 0.10, [(86, 150, 76)], 0.55)
    path = np.abs(y - (0.76 + 0.05 * np.sin(x * 9.0))) < 0.022
    a = np.where(path[:, :, None], np.array((226, 216, 190.0)), a)
    a = blobs(46, 0.58, 0.98, 0.008, 0.022, [(250, 170, 190), (255, 244, 250), (252, 226, 110), (240, 140, 180),
                                             (200, 170, 240)], 0.95)
    a = blobs(18, 0.58, 0.98, 0.02, 0.045, [(170, 214, 100), (190, 226, 120)], 0.6)
    # The sun comes from the upper left: everything bleaches towards it
    glare = np.clip(1.25 - np.hypot((x - 0.12) * 1.2, (y - 0.02) * 1.6) * 1.9, 0, 1) ** 2
    a += (255 - a) * (glare * 0.75)[:, :, None]
    img = to_image(a).filter(ImageFilter.GaussianBlur(9))
    return img.resize((64, 32), Image.BOX)


LACE_SIZE = 128


def make_lace():
    """The lace: how much of each texel is thread, 0..255. A sheer cloth with
    flowers, leaves and dots worked on it, in two staggered rows; returned
    with its copies of half and a quarter the size, which the scene's shader
    takes where the cloth is far away."""
    n = LACE_SIZE
    s = 4
    sheer, edge, fill, dot = 132, 255, 200, 240
    img = Image.new("L", (n * s, n * s), sheer)
    d = ImageDraw.Draw(img)

    def disc(cx, cy, r, value):
        d.ellipse([(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s], fill=value)

    def flower(cx, cy, petals, r_petal, r_ring, turn=0.0):
        # Petals worked densely along their outline, lighter inside
        for value, grow in ((edge, 0.0), (fill, -1.6)):
            for k in range(petals):
                ang = turn + 2 * math.pi * k / petals
                disc(cx + r_ring * math.cos(ang), cy + r_ring * math.sin(ang), r_petal + grow, value)
        disc(cx, cy, r_ring * 0.62, edge)
        disc(cx, cy, r_ring * 0.62 - 1.6, 24)   # an open eye

    def leaf(cx, cy, ang, length, width):
        ax, ay = math.cos(ang), math.sin(ang)
        for value, w0 in ((edge, width), (fill, width - 1.5)):
            pts = []
            for t in np.linspace(0, 1, 13):
                w = w0 * math.sin(math.pi * t) ** 0.8
                pts.append(((cx + ax * length * t - ay * w) * s, (cy + ay * length * t + ax * w) * s))
            for t in np.linspace(1, 0, 13):
                w = w0 * math.sin(math.pi * t) ** 0.8
                pts.append(((cx + ax * length * t + ay * w) * s, (cy + ay * length * t - ax * w) * s))
            d.polygon(pts, fill=value)
        d.line([(cx * s, cy * s), ((cx + ax * length) * s, (cy + ay * length) * s)], fill=edge, width=s)

    for ox, oy in ((-n, -n), (0, -n), (n, -n), (-n, 0), (0, 0), (n, 0), (-n, n), (0, n), (n, n)):
        # Dots between the flowers
        for j in range(8):
            for i in range(8):
                x, y = ox + i * 16 + (8 if j % 2 else 0), oy + j * 16 + 8
                disc(x, y, 1.5, dot)
        for cx, cy, turn in ((32, 32, 0.0), (96, 96, 0.52)):
            x, y = cx + ox, cy + oy
            disc(x, y, 27, sheer)  # (no dots under the flower)
            for k in range(4):
                ang = math.pi / 4 + k * math.pi / 2 + turn
                leaf(x + 15 * math.cos(ang), y + 15 * math.sin(ang), ang, 13.0, 4.2)
            flower(x, y, 6, 6.6, 10.5, turn)
        for cx, cy in ((96, 32), (32, 96)):  # small ones between
            disc(cx + ox, cy + oy, 11, sheer)
            flower(cx + ox, cy + oy, 5, 3.6, 5.2, 0.3)
    return [img.resize((n, n), Image.LANCZOS), img.resize((n // 2, n // 2), Image.BOX),
            img.resize((n // 4, n // 4), Image.BOX)]


def lace_nibbles(levels):
    """The lace's levels as 4 bits a texel, two to a byte (the left one in the
    low half), row by row and one level after the other: what the scene's
    shader reads instead of a texture."""
    out = bytearray()
    for img in levels:
        a = (np.asarray(img, np.int32) * 15 + 127) // 255
        out += bytes((a[:, 0::2] | a[:, 1::2] << 4).astype(np.uint8).flatten())
    return out


def save_lace_picture(levels):
    """For a look: the levels side by side, as gray."""
    n = LACE_SIZE
    atlas = Image.new("L", (n + n // 2, n), 0)
    atlas.paste(levels[0], (0, 0))
    atlas.paste(levels[1], (n, 0))
    atlas.paste(levels[2], (n, n // 2))
    atlas.save(os.path.join(HERE, "lace.png"))


# ---------------------------------------------------------------------------
# glTF

class Gltf:
    def __init__(self):
        self.blob = bytearray()
        self.views, self.accessors, self.meshes, self.nodes = [], [], [], []
        self.images, self.textures, self.materials = [], [], []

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

    def material(self, name, image=None, double_sided=False, blend=False):
        pbr = pygltflib.PbrMetallicRoughness(baseColorFactor=[1.0, 1.0, 1.0, 1.0])
        if image is not None:
            buf = io.BytesIO()
            image.save(buf, "PNG")
            image.save(os.path.join(HERE, name.lower() + ".png"))
            self.images.append(pygltflib.Image(bufferView=self.view(buf.getvalue()), mimeType="image/png",
                                               name=name))
            self.textures.append(pygltflib.Texture(source=len(self.images) - 1))
            pbr.baseColorTexture = pygltflib.TextureInfo(index=len(self.textures) - 1)
        mat = pygltflib.Material(name=name, pbrMetallicRoughness=pbr, doubleSided=double_sided)
        if blend:
            mat.alphaMode = "BLEND"
        self.materials.append(mat)
        return len(self.materials) - 1

    def node(self, name, mesh, material, colors=True):
        pos, nrm, uv, col, idx = mesh.arrays()
        attrs = pygltflib.Attributes(
            POSITION=self.accessor(pos, pygltflib.FLOAT, "VEC3"),
            NORMAL=self.accessor(nrm, pygltflib.FLOAT, "VEC3"),
            TEXCOORD_0=self.accessor(uv, pygltflib.FLOAT, "VEC2"))
        if colors:
            attrs.COLOR_0 = self.accessor(col, pygltflib.UNSIGNED_BYTE, "VEC4", normalized=True)
        self.meshes.append(pygltflib.Mesh(name=name, primitives=[pygltflib.Primitive(
            attributes=attrs, indices=self.accessor(idx, pygltflib.UNSIGNED_SHORT, "SCALAR"), material=material)]))
        self.nodes.append(pygltflib.Node(name=name, mesh=len(self.meshes) - 1))
        print(f"  {name}: {len(pos)} vertices, {len(idx) // 3} triangles")

    def save(self, path):
        gltf = pygltflib.GLTF2(
            asset=pygltflib.Asset(version="2.0", generator="make_assets.py"),
            scene=0,
            scenes=[pygltflib.Scene(name="PlantByTheWindow", nodes=list(range(len(self.nodes))))],
            nodes=self.nodes, meshes=self.meshes, materials=self.materials,
            images=self.images, textures=self.textures,
            samplers=[], accessors=self.accessors, bufferViews=self.views,
            buffers=[pygltflib.Buffer(byteLength=len(self.blob))])
        gltf.set_binary_blob(bytes(self.blob))
        gltf.save(path)


# What the scene's code has to know of the numbers above (written by
# `make model` behind the generated header)
CONSTANTS = {
    "WINDOW_LEFT": WINDOW_LEFT, "WINDOW_RIGHT": WINDOW_RIGHT, "WINDOW_TOP": WINDOW_TOP,
    "RECESS": RECESS, "NOSING": NOSING, "BAR": BAR, "BAR_FRONT": BAR_FRONT,
    "RAIL_HEIGHT": RAIL_HEIGHT, "MULLION_X": MULLION_X,
    "GARDEN_Z": GARDEN_Z, "GARDEN_X0": GARDEN_X0, "GARDEN_X1": GARDEN_X1,
    "GARDEN_Y0": GARDEN_Y0, "GARDEN_Y1": GARDEN_Y1,
    "CURTAIN_Z": CURTAIN_Z, "CURTAIN_TOP": CURTAIN_TOP, "CURTAIN_BOTTOM": CURTAIN_BOTTOM,
    "POT_HEIGHT": POT_HEIGHT, "POT_RIM_RADIUS": POT_RIM_RADIUS, "SOIL_Y": SOIL_Y,
    "SAUCER_RADIUS": SAUCER_RADIUS, "SILL_UV_PER_METER": SILL_UV_PER_METER,
    "LEAFLET_SAG": LEAFLET_SAG,
}


def write_constants(path, lace):
    lines = [
        "#ifndef DEMO3D_PLANT_BY_THE_WINDOW_CONSTANTS_HPP",
        "#define DEMO3D_PLANT_BY_THE_WINDOW_CONSTANTS_HPP",
        "",
        "// Generated by assets/3d/plant_by_the_window/make_assets.py: the measures of",
        "// the model that the scene's code needs (meters; see the script), and the",
        "// lace for its shader.",
        "",
        "#include <stdint.h>",
        "",
        "namespace plant_by_the_window_model {",
        "",
    ]
    for k, v in CONSTANTS.items():
        lines.append(f"constexpr float {k} = {v!r}f;")
    for name, pts in (("TRUNK_A", TRUNK_A), ("TRUNK_B", TRUNK_B)):
        lines.append(f"constexpr float {name}[][3] = {{" +
                     ", ".join("{" + ", ".join(f"{c!r}f" for c in p) + "}" for p in pts) + "};")
    lines.append("// (along, half width) of a leaflet 1 long, from its stalk to the tip")
    lines.append("constexpr float LEAFLET_STATIONS[][2] = {" +
                 ", ".join(f"{{{a!r}f, {w!r}f}}" for a, w in LEAFLET_STATIONS) + "};")
    lines += [
        "",
        f"// The lace: {LACE_SIZE} x {LACE_SIZE} texels, then its copies of half and a quarter",
        "// the size; 4 bits a texel (how much of it is thread), two to a byte, the",
        "// left one in the low half, row by row",
        f"constexpr int LACE_SIZE = {LACE_SIZE};",
        f"alignas(4) constexpr uint8_t LACE[{len(lace)}] = {{",
    ]
    for i in range(0, len(lace), 24):
        lines.append("    " + " ".join(f"0x{b:02x}," for b in lace[i:i + 24]))
    lines.append("};")
    lines += ["", "}  // namespace plant_by_the_window_model", "", "#endif", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def main():
    import sys
    g = Gltf()
    plain = g.material("Plain")
    two_sided = g.material("TwoSided", double_sided=True)
    garden = g.material("Garden", make_garden_texture(), double_sided=True)
    wallpaper = g.material("Wallpaper", make_wallpaper())
    terracotta = g.material("Terracotta", make_terracotta())
    soil = g.material("Soil", make_soil_texture())
    # (the lace is no texture of the model: the scene's shader reads it
    # from the header, at 4 bits a texel)
    lace_levels = make_lace()
    save_lace_picture(lace_levels)
    lace = g.material("Lace", double_sided=True, blend=True)
    print(f"{os.path.relpath(OUT)}:")
    g.node("Garden", make_garden(), garden, colors=False)
    g.node("Hexagon", make_hexagon(), two_sided)
    g.node("Wall", make_wall(), wallpaper, colors=False)
    g.node("Frame", make_frame(), plain)
    g.node("Sill", make_sill(), plain, colors=False)
    g.node("Pot", make_pot(), terracotta)
    g.node("Soil", make_soil(), soil, colors=False)
    g.node("Trunk", make_trunk(), plain)
    g.node("Petiole", make_petiole(), plain)
    g.node("Leaflet", make_leaflet(), two_sided, colors=False)
    g.node("CurtainNear", make_curtain(*CURTAIN_NEAR), lace)
    g.node("CurtainFar", make_curtain(*CURTAIN_FAR), lace)
    g.node("Star", make_star(), two_sided)
    g.save(OUT)
    if len(sys.argv) > 1:
        write_constants(sys.argv[1], lace_nibbles(lace_levels))


if __name__ == "__main__":
    main()
