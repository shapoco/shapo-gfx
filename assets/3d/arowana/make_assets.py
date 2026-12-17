#!/usr/bin/env python3
"""Generate arowana.glb, a low-poly Asian arowana for demo3d's aquarium scene,
and its normal map (also written as arowana_normal.png next to it, for a look),
and arowana_color.png, the skin's colors in the same layout (the scales'
rims, the fins' rays, the eye), which the glTF does not use but demo3d's
shader does (assets/3d/arowana_tank/make_assets.py):

  python3 assets/3d/arowana/make_assets.py
  bin/gltf2cpp --vertex-format packed --namespace arowana_model \\
      assets/3d/arowana/arowana.glb example/common/demo3d/model/arowana.hpp

The fish is in meters, stretched out straight along the x axis: the snout is
at +x and the tail at -x, y is up, z is across the body (+z is the fish's
side you see with the head on the right). The origin is the
middle of its length, on the level of the eyes.

One mesh, one primitive, one material:
  POSITION, NORMAL, TANGENT (xyz + handedness w), TEXCOORD_0, COLOR_0 (RGBA8)
  material.normalTexture -> arowana_normal.png (tangent space, +Y up, as glTF
  wants it); there is no base color texture: the color is COLOR_0 alone.

The two sides share the texture mirrored, so TANGENT.w is +1 on the +z side
and -1 on the -z side (bitangent = cross(normal, tangent.xyz) * w). The fins
are two triangles back to back, so nothing has to be double sided.

Everything is made by formulas, so the output is the same on every run.
"""

import io
import os

import numpy as np
import pygltflib
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "arowana.glb")
OUT_NORMAL = os.path.join(HERE, "arowana_normal.png")
OUT_COLOR = os.path.join(HERE, "arowana_color.png")

LENGTH = 0.60            # meters, snout to the end of the tail fin
MAX_TRIANGLES = 255      # "less than 256"

# The normal map
TEX_W, TEX_H = 256, 128
SUPERSAMPLE = 4
NORMAL_STRENGTH = 1.0

# ---------------------------------------------------------------------------
# The shape, in units of the length. t runs from the snout (0) to the tip of
# the tail fin (1); x = 0.5 - t.

# t, top line, bottom line, half width
STATIONS = np.array([
    (0.000, 0.047, 0.008, 0.016),    # the lips: the mouth opens upwards
    (0.040, 0.056, -0.030, 0.034),
    (0.100, 0.060, -0.072, 0.048),   # the eye
    (0.200, 0.068, -0.106, 0.058),   # the end of the gill cover
    (0.320, 0.072, -0.125, 0.061),
    (0.450, 0.072, -0.130, 0.057),
    (0.580, 0.070, -0.120, 0.049),   # the anal fin begins
    (0.700, 0.064, -0.096, 0.039),   # the dorsal fin begins
    (0.800, 0.052, -0.062, 0.027),
    (0.860, 0.039, -0.037, 0.016),
    (0.895, 0.030, -0.028, 0.007),   # the tail fin begins
])
T_END = STATIONS[-1, 0]

# A cross-section from the back to the belly: how far down (0 top .. 1 bottom)
# and how far out (0 .. 1 of the half width). A broad back and a keel below.
SECTION = [(0.00, 0.00), (0.10, 0.72), (0.45, 1.00), (0.82, 0.50), (1.00, 0.00)]

EYE_T, EYE_Y, EYE_R = 0.088, 0.016, 0.0135
GILL_T, GILL_Y, GILL_R = 0.125, -0.022, 0.082     # the gill cover is a circle's back half
PECTORAL_T = 0.215

# Colors: a red arowana. Along a cross-section, back to belly
BODY_COLORS = [(74, 52, 42), (158, 78, 46), (226, 98, 46), (242, 136, 62), (246, 204, 156)]
HEAD_TINT = (232, 160, 84)          # the head is more golden
FIN_BASE = (150, 34, 26)
FIN_EDGE = (236, 78, 40)
FIN_PALE = (240, 120, 60)
EYE_PUPIL = (8, 8, 10)
EYE_IRIS = (236, 176, 60)
BARBEL = (200, 110, 70)


def top_line(t):
    return np.interp(t, STATIONS[:, 0], STATIONS[:, 1])


def bottom_line(t):
    return np.interp(t, STATIONS[:, 0], STATIONS[:, 2])


def half_width(t):
    return np.interp(t, STATIONS[:, 0], STATIONS[:, 3])


def section_points(t):
    """(y, z, f) of the cross-section at t on the +z side; f is how far along
    the outline the point is, 0 at the back and 1 at the belly."""
    yt, yb, w = top_line(t), bottom_line(t), half_width(t)
    pts = np.array([(yt + (yb - yt) * d, w * o) for d, o in SECTION])
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    f = np.concatenate([[0.0], np.cumsum(seg)]) / seg.sum()
    return pts[:, 0], pts[:, 1], f


def skin_y(t, f):
    """The texture is the fish seen from the side with the skin unrolled:
    a point f of the way around the outline is drawn at this height."""
    return top_line(t) + (bottom_line(t) - top_line(t)) * f


def surface(t, y_tex):
    """Point of the +z side's skin that the texture shows at (t, y_tex)."""
    y, z, f = section_points(t)
    ff = (top_line(t) - y_tex) / (top_line(t) - bottom_line(t))
    return np.array([0.5 - t, np.interp(ff, f, y), np.interp(ff, f, z)])


# ---------------------------------------------------------------------------
# The texture's layout. The upper part is the side view (head on the right);
# below it are the pieces that would overlap it.

SIDE_ROWS = 88
SIDE_Y0, SIDE_Y1 = 0.112, -0.150     # y_tex at the top and bottom of the side view
SIDE_MARGIN = 3                      # pixels left and right

# pixel rectangles (x0, y0, x1, y1)
ISLAND_PECTORAL = (4, 92, 104, 124)
ISLAND_PELVIC = (110, 92, 154, 124)
ISLAND_EYE = (162, 92, 194, 124)
ISLAND_FLAT = (202, 92, 250, 124)


def side_uv(x, y_tex):
    u = (SIDE_MARGIN + (x + 0.5) * (TEX_W - 2 * SIDE_MARGIN)) / TEX_W
    v = (SIDE_Y0 - y_tex) / (SIDE_Y0 - SIDE_Y1) * SIDE_ROWS / TEX_H
    return (u, v)


def island_uv(rect, a, b):
    """a, b in 0..1 across the rectangle (a to the right, b down)."""
    x0, y0, x1, y1 = rect
    return ((x0 + (x1 - x0) * a) / TEX_W, (y0 + (y1 - y0) * b) / TEX_H)


# ---------------------------------------------------------------------------
# Normal map

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def scales_height(x, y):
    """Big overlapping scales, the free edge towards the tail (-x)."""
    px, py = 0.047, 0.036            # pitch along and across
    a, b = px * 0.98, py * 0.80      # half axes of one scale
    row0 = np.floor(y / py)
    best_cx = np.full(x.shape, -1e9)
    height = np.zeros(x.shape)
    for dr in (-1, 0, 1):
        row = row0 + dr
        cy = (row + 0.5) * py
        shift = np.where(np.mod(row, 2) == 0, 0.0, 0.5) * px
        col0 = np.floor((x - shift) / px)
        for dc in (0, 1, 2):
            cx = (col0 + dc + 0.5) * px + shift
            d = np.sqrt(((x - cx) / a) ** 2 + ((y - cy) / b) ** 2)
            # the scale nearer the head lies on top
            on_top = (d < 1.0) & (cx > best_cx)
            h = (0.35 + 0.65 * np.clip((cx - x) / a, 0.0, 1.0)) * (1.0 - smoothstep(0.80, 1.0, d) * 0.6)
            height = np.where(on_top, h, height)
            best_cx = np.where(on_top, cx, best_cx)
    return height * 0.0052


def rays(s, pitch):
    """Fin rays: ridges across the coordinate s."""
    return (0.5 + 0.5 * np.cos(2.0 * np.pi * s / pitch)) ** 0.7


def scales_rim(x, y):
    """How near (0..1) the point is to the free edge of the scale on top, and
    how far along that scale from its free edge (0) to where it is covered (1)."""
    px, py = 0.047, 0.036
    a, b = px * 0.98, py * 0.80
    row0 = np.floor(y / py)
    best_cx = np.full(x.shape, -1e9)
    rim = np.zeros(x.shape)
    along = np.zeros(x.shape)
    for dr in (-1, 0, 1):
        row = row0 + dr
        cy = (row + 0.5) * py
        shift = np.where(np.mod(row, 2) == 0, 0.0, 0.5) * px
        col0 = np.floor((x - shift) / px)
        for dc in (0, 1, 2):
            cx = (col0 + dc + 0.5) * px + shift
            d = np.sqrt(((x - cx) / a) ** 2 + ((y - cy) / b) ** 2)
            on_top = (d < 1.0) & (cx > best_cx)
            rim = np.where(on_top, smoothstep(0.62, 0.97, d) * (x < cx), rim)
            along = np.where(on_top, np.clip((cx - x) / a, 0.0, 1.0), along)
            best_cx = np.where(on_top, cx, best_cx)
    return rim, along


def side_height(x, y):
    """Height of the skin (in units of the length) over the side view."""
    t = 0.5 - x
    top, bottom = top_line(t), bottom_line(t)
    gx, gy = 0.5 - GILL_T, GILL_Y
    gill_d = np.hypot(x - gx, (y - gy) * 0.86)
    head = (x > gx) | (gill_d < GILL_R)
    tail = t > T_END - 0.004
    above, below = (y > top) & ~tail, (y < bottom) & ~tail

    h = np.where(head, 0.0, scales_height(x, y))

    # The head: the gill cover stands above what is behind it, with a groove
    # for the cheek in front of it, the line of the mouth and the eye's socket
    h += np.where(x <= gx, 0.0075 * (1.0 - smoothstep(GILL_R - 0.012, GILL_R, gill_d)), 0.0)
    h += np.where(x > gx, 0.0075, 0.0)
    cheek = np.hypot(x - (0.5 - 0.105), y - GILL_Y)
    h -= 0.0030 * np.exp(-((cheek - 0.050) / 0.006) ** 2) * (x < 0.5 - 0.105)
    # the mouth: from the lips obliquely down and back
    m0, m1 = np.array([0.5 - 0.002, 0.030]), np.array([0.5 - 0.072, -0.040])
    mv = m1 - m0
    ms = np.clip(((x - m0[0]) * mv[0] + (y - m0[1]) * mv[1]) / (mv @ mv), 0.0, 1.0)
    md = np.hypot(x - (m0[0] + ms * mv[0]), y - (m0[1] + ms * mv[1]))
    h -= 0.0036 * np.exp(-(md / 0.0045) ** 2)
    eye = np.hypot(x - (0.5 - EYE_T), y - EYE_Y)
    h -= 0.0030 * np.exp(-((eye - EYE_R * 1.25) / 0.005) ** 2)

    # The fins on the back and below lean back; the tail's rays fan out
    dorsal = rays(x * 0.62 + y * 0.78, 0.017) * 0.0030
    anal = rays(x * 0.55 - y * 0.83, 0.017) * 0.0030
    angle = np.arctan2(y - 0.001, -(x - (0.5 - 0.840)))
    caudal = rays(angle, 0.135) * 0.0034
    h = np.where(above, dorsal, h)
    h = np.where(below, anal, h)
    h = np.where(tail, caudal, h)
    return h


def lerp_colors(stops, k):
    """Colors (h, w, 3) along the stops for k in 0..1 (h, w)."""
    stops = np.array(stops, np.float64)
    at = np.clip(k, 0.0, 1.0) * (len(stops) - 1)
    i = np.minimum(at.astype(int), len(stops) - 2)
    f = (at - i)[..., None]
    return stops[i] * (1.0 - f) + stops[i + 1] * f


def make_color_map():
    """The skin's colors in the layout of the normal map: a red arowana, its
    scales red with a paler, golden rim and a dark line where the next one
    covers them, the head golden, the fins dark red to orange along rays."""
    ss = 2
    w, h = TEX_W * ss, TEX_H * ss
    PX, PY = np.meshgrid((np.arange(w) + 0.5) / ss, (np.arange(h) + 0.5) / ss)
    X = (PX - SIDE_MARGIN) / (TEX_W - 2 * SIDE_MARGIN) - 0.5
    Y = SIDE_Y0 - PY / SIDE_ROWS * (SIDE_Y0 - SIDE_Y1)
    t = 0.5 - X
    top, bottom = top_line(t), bottom_line(t)
    f = np.clip((top - Y) / (top - bottom), 0.0, 1.0)
    body = lerp_colors(BODY_COLORS, f)

    # The scales: the rim paler and golden, the part under the next scale's
    # edge darker
    rim, along = scales_rim(X, Y)
    pale = np.array([250.0, 196.0, 120.0])
    body = body * (1.0 - 0.35 * rim[..., None]) + pale * (0.35 * rim[..., None])
    body *= (0.88 + 0.12 * smoothstep(0.0, 0.25, along))[..., None]
    # The back darker and the belly pale stay as the stops make them; the head
    gx, gy = 0.5 - GILL_T, GILL_Y
    gill_d = np.hypot(X - gx, (Y - gy) * 0.86)
    head = (X > gx) | (gill_d < GILL_R)
    head_col = lerp_colors([(150, 96, 48), (226, 150, 74), (240, 178, 96), (246, 206, 150), (248, 226, 196)], f)
    # the edge of the gill cover, the mouth's line
    head_col *= (1.0 - 0.45 * np.exp(-((gill_d - GILL_R) / 0.004) ** 2) * (X <= gx + 0.02))[..., None]
    m0, m1 = np.array([0.5 - 0.002, 0.030]), np.array([0.5 - 0.072, -0.040])
    mv = m1 - m0
    ms = np.clip(((X - m0[0]) * mv[0] + (Y - m0[1]) * mv[1]) / (mv @ mv), 0.0, 1.0)
    md = np.hypot(X - (m0[0] + ms * mv[0]), Y - (m0[1] + ms * mv[1]))
    head_col *= (1.0 - 0.5 * np.exp(-(md / 0.003) ** 2))[..., None]
    color = np.where(head[..., None], head_col, body)

    # The fins along the back, the belly and the tail: dark at the root, to
    # orange at the edge, the rays darker
    tail = t > T_END - 0.004
    above, below = (Y > top) & ~tail, (Y < bottom) & ~tail
    out = np.where(above, (Y - top) / 0.06, np.where(below, (bottom - Y) / 0.06, 0.0))
    out = np.where(tail, (t - (T_END - 0.004)) / (1.0 - T_END), out)
    ray = np.where(above, rays(X * 0.62 + Y * 0.78, 0.017), rays(X * 0.55 - Y * 0.83, 0.017))
    angle = np.arctan2(Y - 0.001, -(X - (0.5 - 0.840)))
    ray = np.where(tail, rays(angle, 0.135), ray)
    fin = lerp_colors([FIN_BASE, (196, 52, 32), FIN_EDGE, (250, 120, 60)], out) * (0.88 + 0.12 * ray)[..., None]
    color = np.where((above | below | tail)[..., None], fin, color)

    side = PY < SIDE_ROWS + 1
    color = np.where(side[..., None], color, np.array([120.0, 40.0, 30.0]))

    def island(rect, pad=3):
        x0, y0, x1, y1 = rect
        inside = (PX >= x0 - pad) & (PX < x1 + pad) & (PY >= y0 - pad) & (PY < y1 + pad)
        return inside, (PX - x0) / (x1 - x0), (PY - y0) / (y1 - y0)

    # The paired fins, the root at the right
    for rect, n in ((ISLAND_PECTORAL, 9), (ISLAND_PELVIC, 6)):
        inside, a, b = island(rect)
        spread = (b - 0.5) / (1.6 - a)
        c = lerp_colors([(250, 120, 60), FIN_EDGE, (196, 52, 32), FIN_BASE], a) * (0.88 + 0.12 * rays(spread, 1.6 / n))[..., None]
        color = np.where(inside[..., None], c, color)
    # The eye: a golden iris with a dark rim around the black pupil
    inside, a, b = island(ISLAND_EYE)
    r = np.hypot(a - 0.5, b - 0.5) * 2.0
    eye = lerp_colors([EYE_PUPIL, EYE_PUPIL, (60, 40, 20), EYE_IRIS, (250, 214, 110), (120, 70, 40)],
                      np.clip((r - 0.2) / 0.8, 0.0, 1.0))
    color = np.where(inside[..., None], eye, color)
    inside, a, b = island(ISLAND_FLAT)
    color = np.where(inside[..., None], np.array(BARBEL, np.float64), color)

    color = color.reshape(TEX_H, ss, TEX_W, ss, 3).mean(axis=(1, 3))
    return Image.fromarray(np.clip(np.rint(color), 0, 255).astype(np.uint8), "RGB")


def make_normal_map():
    ss = SUPERSAMPLE
    w, h = TEX_W * ss, TEX_H * ss
    px = (np.arange(w) + 0.5) / ss           # pixel coordinates
    py = (np.arange(h) + 0.5) / ss
    PX, PY = np.meshgrid(px, py)
    height = np.zeros((h, w))
    # meters of model per pixel, to turn the height into slopes
    dx = np.full((h, w), 1.0 / (TEX_W - 2 * SIDE_MARGIN))
    dy = np.full((h, w), (SIDE_Y0 - SIDE_Y1) / SIDE_ROWS)

    side = PY < SIDE_ROWS + 1
    X = (PX - SIDE_MARGIN) / (TEX_W - 2 * SIDE_MARGIN) - 0.5
    Y = SIDE_Y0 - PY / SIDE_ROWS * (SIDE_Y0 - SIDE_Y1)
    height = np.where(side, side_height(X, Y), height)

    def island(rect, pad=3):
        x0, y0, x1, y1 = rect
        inside = (PX >= x0 - pad) & (PX < x1 + pad) & (PY >= y0 - pad) & (PY < y1 + pad)
        return inside, (PX - x0) / (x1 - x0), (PY - y0) / (y1 - y0)

    # The paired fins: rays fanning out from the root at the right-hand end
    for rect, n in ((ISLAND_PECTORAL, 9), (ISLAND_PELVIC, 6)):
        inside, a, b = island(rect)
        spread = (b - 0.5) / (1.6 - a)
        height = np.where(inside, rays(spread, 1.6 / n) * 0.0030, height)
        dx = np.where(inside, 0.16 / (rect[2] - rect[0]), dx)
        dy = np.where(inside, 0.05 / (rect[3] - rect[1]), dy)
    # The eye: a dome
    inside, a, b = island(ISLAND_EYE)
    r = np.hypot(a - 0.5, b - 0.5) * 2.0
    height = np.where(inside, 0.010 * np.sqrt(np.clip(1.0 - r * r, 0.0, 1.0)), height)
    dx = np.where(inside, 2.4 * EYE_R / (ISLAND_EYE[2] - ISLAND_EYE[0]), dx)
    dy = np.where(inside, 2.4 * EYE_R / (ISLAND_EYE[3] - ISLAND_EYE[1]), dy)

    # Slopes: +x of the picture is the tangent, up is the bitangent
    gy, gx = np.gradient(height)
    sx = gx * ss / dx * NORMAL_STRENGTH
    sy = -gy * ss / dy * NORMAL_STRENGTH
    n = np.dstack([-sx, -sy, np.ones_like(sx)])
    n = n.reshape(TEX_H, ss, TEX_W, ss, 3).mean(axis=(1, 3))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    rgb = np.clip(np.rint((n * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8)
    return Image.fromarray(rgb, "RGB")


# ---------------------------------------------------------------------------
# Mesh

def mix(a, b, k):
    return tuple(a[i] + (b[i] - a[i]) * k for i in range(3))


class Mesh:
    def __init__(self):
        self.pos, self.nrm, self.uv, self.col, self.idx = [], [], [], [], []
        self.smooth = []         # vertices whose normal comes from the faces

    def vertex(self, p, uv, color, normal=None):
        self.pos.append([float(v) for v in p])
        self.uv.append([float(v) for v in uv])
        self.col.append([int(round(min(255.0, max(0.0, v)))) for v in color] + [255])
        self.nrm.append([0.0, 0.0, 0.0] if normal is None else [float(v) for v in normal])
        self.smooth.append(normal is None)
        return len(self.pos) - 1

    def tri(self, a, b, c):
        self.idx += [a, b, c]

    def finish(self):
        """Smooth normals (shared by the vertices at one place) and tangents."""
        pos = np.array(self.pos, np.float64)
        nrm = np.array(self.nrm, np.float64)
        uv = np.array(self.uv, np.float64)
        tris = np.array(self.idx).reshape(-1, 3)
        place = {}
        for i, p in enumerate(pos):
            if self.smooth[i]:
                place.setdefault(tuple(np.round(p, 6)), []).append(i)
        acc = np.zeros_like(pos)
        for a, b, c in tris:
            fn = np.cross(pos[b] - pos[a], pos[c] - pos[a])
            for i in (a, b, c):
                acc[i] += fn
        for group in place.values():
            n = acc[group].sum(axis=0)
            nrm[group] = n / (np.linalg.norm(n) or 1.0)
        # Tangents: the direction of +u, and where "up in the picture" (-v) is
        tan, bit = np.zeros_like(pos), np.zeros_like(pos)
        for a, b, c in tris:
            e1, e2 = pos[b] - pos[a], pos[c] - pos[a]
            (u1, v1), (u2, v2) = uv[b] - uv[a], uv[c] - uv[a]
            v1, v2 = -v1, -v2
            det = u1 * v2 - u2 * v1
            if abs(det) < 1e-12:
                continue
            t = (e1 * v2 - e2 * v1) / det
            s = (e2 * u1 - e1 * u2) / det
            t, s = t / (np.linalg.norm(t) or 1.0), s / (np.linalg.norm(s) or 1.0)
            for i in (a, b, c):
                tan[i] += t
                bit[i] += s
        tangent = np.zeros((len(pos), 4))
        for i in range(len(pos)):
            n = nrm[i]
            t = tan[i] - n * (n @ tan[i])
            if np.linalg.norm(t) < 1e-9:
                t = np.cross(n, [0.0, 1.0, 0.0])
                t = t if np.linalg.norm(t) > 1e-9 else np.array([1.0, 0.0, 0.0])
            t /= np.linalg.norm(t)
            tangent[i, :3] = t
            tangent[i, 3] = -1.0 if np.cross(n, t) @ bit[i] < 0.0 else 1.0
        return (pos.astype(np.float32), nrm.astype(np.float32), tangent.astype(np.float32),
                uv.astype(np.float32), np.array(self.col, np.uint8), np.array(self.idx, np.uint16))


def make_body(m):
    rings = len(STATIONS)
    n = len(SECTION)

    def color(i, j):
        c = BODY_COLORS[j]
        t = STATIONS[i, 0]
        if t <= 0.2 and 0 < j < n - 1:
            c = mix(c, HEAD_TINT, 0.55)
        if t >= 0.8:
            c = mix(c, FIN_BASE, 0.35)
        return c

    def outward(a, b, c):
        """Add the triangle so that it faces away from the body's axis."""
        p = [np.array(m.pos[i]) for i in (a, b, c)]
        mid = (p[0] + p[1] + p[2]) / 3.0
        ax = float(np.clip(mid[0], 0.5 - T_END + 0.01, 0.5 - 0.01))
        axis = np.array([ax, (top_line(0.5 - ax) + bottom_line(0.5 - ax)) * 0.5, 0.0])
        if np.cross(p[1] - p[0], p[2] - p[0]) @ (mid - axis) < 0.0:
            b, c = c, b
        m.tri(a, b, c)

    for side in (1.0, -1.0):
        grid = []
        for i in range(rings):
            t = STATIONS[i, 0]
            y, z, f = section_points(t)
            grid.append([m.vertex((0.5 - t, y[j], side * z[j]), side_uv(0.5 - t, skin_y(t, f[j])), color(i, j))
                         for j in range(n)])
        for i in range(rings - 1):
            for j in range(n - 1):
                a, b, c, d = grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]
                outward(a, b, c)
                outward(a, c, d)
        # Close the two ends: the lips bulge a little
        for i, bulge in ((0, 0.007), (rings - 1, -0.002)):
            t = STATIONS[i, 0]
            y_mid = (top_line(t) + bottom_line(t)) * 0.5 + (0.004 if i == 0 else 0.0)
            center = m.vertex((0.5 - t + bulge, y_mid, 0.0), side_uv(0.5 - t, y_mid), color(i, 2))
            for j in range(n - 1):
                outward(center, grid[i][j], grid[i][j + 1])


def flat(m, points, uvs, colors, tris):
    """A thin piece seen from both sides: every triangle twice, back to back,
    so that each side has its own normal and tangent."""
    p = [np.array(q, np.float64) for q in points]
    normal = np.zeros(3)
    for a, b, c in tris:
        fn = np.cross(p[b] - p[a], p[c] - p[a])
        normal += fn if fn @ np.cross(p[tris[0][1]] - p[tris[0][0]], p[tris[0][2]] - p[tris[0][0]]) >= 0 else -fn
    normal /= np.linalg.norm(normal)
    for sign in (1.0, -1.0):
        ids = [m.vertex(q, t, c, normal * sign) for q, t, c in zip(p, uvs, colors)]
        for a, b, c in tris:
            if (np.cross(p[b] - p[a], p[c] - p[a]) @ normal) * sign < 0.0:
                b, c = c, b
            m.tri(ids[a], ids[b], ids[c])


def make_median_fins(m):
    def strip(base_t, line, outer, base_color=FIN_BASE):
        """A fin along the back or the belly: its root on the stations base_t
        and its edge through the points outer (t, distance from the root's line)."""
        sign = 1.0 if line is top_line else -1.0
        pts, cols = [], []
        for t in base_t:
            pts.append((0.5 - t, line(t), 0.0))
            cols.append(base_color)
        for t, d in outer:
            pts.append((0.5 - t, line(min(t, T_END)) + sign * d, 0.0))
            cols.append(FIN_EDGE)
        nb = len(base_t)
        tris = [(0, nb, 1)]
        for k in range(1, nb - 1):
            tris += [(k, nb + k - 1, nb + k), (k, nb + k, k + 1)]
        flat(m, pts, [side_uv(p[0], p[1]) for p in pts], cols, tris)

    # The fin on the back sits far back; the one below is longer
    strip([0.700, 0.800, 0.860, T_END], top_line, [(0.775, 0.034), (0.850, 0.056), (0.915, 0.046)])
    strip([0.580, 0.700, 0.800, 0.860, T_END], bottom_line,
          [(0.660, 0.036), (0.770, 0.056), (0.850, 0.060), (0.918, 0.044)])

    # The tail: a rounded fan
    pts = [(0.5 - 0.870, 0.001, 0.0), (0.5 - T_END, top_line(T_END), 0.0),
           (0.5 - 0.945, 0.064, 0.0), (0.5 - 0.986, 0.042, 0.0), (0.5 - 1.000, 0.000, 0.0),
           (0.5 - 0.986, -0.043, 0.0), (0.5 - 0.945, -0.062, 0.0), (0.5 - T_END, bottom_line(T_END), 0.0)]
    cols = [FIN_BASE, FIN_BASE] + [FIN_EDGE] * 5 + [FIN_BASE]
    flat(m, pts, [side_uv(p[0], p[1]) for p in pts], cols, [(0, k, k + 1) for k in range(1, 7)])


def make_paired_fins(m):
    for side in (1.0, -1.0):
        s = np.array([1.0, 1.0, side])
        # Pectoral fin: long and pointed, swept back, down and out
        a = surface(PECTORAL_T, -0.086) * s
        b = surface(PECTORAL_T + 0.034, -0.078) * s
        a[2] -= side * 0.004      # the root is a little inside the body
        b[2] -= side * 0.004
        e = a + np.array([-0.070, -0.050, 0.034 * side])     # leading edge
        d = a + np.array([-0.158, -0.064, 0.066 * side])     # tip
        c = b + np.array([-0.066, -0.012, 0.030 * side])     # trailing edge
        uvs = [island_uv(ISLAND_PECTORAL, *q) for q in ((1.0, 0.72), (0.56, 0.98), (0.0, 0.62), (0.42, 0.10), (0.84, 0.16))]
        flat(m, [a, e, d, c, b], uvs, [FIN_BASE, FIN_PALE, FIN_EDGE, FIN_PALE, FIN_BASE], [(0, 1, 2), (0, 2, 3), (0, 3, 4)])

        # Pelvic fin: small, under the belly
        a = surface(0.455, -0.118) * s
        b = surface(0.500, -0.116) * s
        d = a + np.array([-0.082, -0.036, 0.014 * side])
        uvs = [island_uv(ISLAND_PELVIC, *q) for q in ((1.0, 0.85), (0.0, 0.5), (0.72, 0.12))]
        flat(m, [a, d, b], uvs, [FIN_BASE, FIN_EDGE, FIN_BASE], [(0, 1, 2)])

        # A barbel on the lower lip
        a = np.array([0.5 - 0.004, 0.016, 0.009 * side])
        b = np.array([0.5 - 0.012, 0.008, 0.011 * side])
        d = np.array([0.5 + 0.040, 0.002, 0.024 * side])
        uvs = [island_uv(ISLAND_FLAT, *q) for q in ((0.2, 0.3), (0.8, 0.5), (0.2, 0.7))]
        flat(m, [a, d, b], uvs, [BARBEL, FIN_EDGE, BARBEL], [(0, 1, 2)])


def make_eyes(m):
    for side in (1.0, -1.0):
        s = np.array([1.0, 1.0, side])
        center = surface(EYE_T, EYE_Y)
        du = surface(EYE_T - 0.01, EYE_Y) - surface(EYE_T + 0.01, EYE_Y)
        dv = surface(EYE_T, EYE_Y + 0.01) - surface(EYE_T, EYE_Y - 0.01)
        du, dv = du / np.linalg.norm(du), dv / np.linalg.norm(dv)
        n = np.cross(du, dv)
        n /= np.linalg.norm(n)
        dv = np.cross(n, du)
        ids = [m.vertex((center + n * 0.0065) * s, island_uv(ISLAND_EYE, 0.5, 0.5), EYE_PUPIL, n * s)]
        for k in range(6):
            ang = np.pi / 3.0 * k
            r = du * np.cos(ang) + dv * np.sin(ang)
            rn = n + r * 1.1
            ids.append(m.vertex((center + r * EYE_R + n * 0.0012) * s,
                                island_uv(ISLAND_EYE, 0.5 + 0.42 * np.cos(ang), 0.5 - 0.42 * np.sin(ang)),
                                EYE_IRIS, rn / np.linalg.norm(rn) * s))
        for k in range(6):
            a, b = ids[1 + k], ids[1 + (k + 1) % 6]
            if side > 0:
                m.tri(ids[0], a, b)
            else:
                m.tri(ids[0], b, a)


def make_mesh():
    m = Mesh()
    make_body(m)
    make_eyes(m)
    make_median_fins(m)
    make_paired_fins(m)
    pos, nrm, tan, uv, col, idx = m.finish()
    return pos * LENGTH, nrm, tan, uv, col, idx


# ---------------------------------------------------------------------------
# glTF

def save(path, mesh, normal_map):
    pos, nrm, tan, uv, col, idx = mesh
    blob = bytearray()
    views, accessors = [], []

    def view(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        views.append(pygltflib.BufferView(buffer=0, byteOffset=len(blob), byteLength=len(data), target=target))
        blob.extend(data)
        return len(views) - 1

    def accessor(arr, ctype, atype, normalized=False, bounds=False, target=pygltflib.ARRAY_BUFFER):
        acc = pygltflib.Accessor(bufferView=view(arr.tobytes(), target), componentType=ctype, count=len(arr), type=atype)
        if normalized:
            acc.normalized = True
        if bounds:
            acc.min, acc.max = arr.min(axis=0).tolist(), arr.max(axis=0).tolist()
        accessors.append(acc)
        return len(accessors) - 1

    attrs = pygltflib.Attributes(
        POSITION=accessor(pos, pygltflib.FLOAT, "VEC3", bounds=True),
        NORMAL=accessor(nrm, pygltflib.FLOAT, "VEC3"),
        TANGENT=accessor(tan, pygltflib.FLOAT, "VEC4"),
        TEXCOORD_0=accessor(uv, pygltflib.FLOAT, "VEC2"),
        COLOR_0=accessor(col, pygltflib.UNSIGNED_BYTE, "VEC4", normalized=True))
    indices = accessor(idx, pygltflib.UNSIGNED_SHORT, "SCALAR", target=pygltflib.ELEMENT_ARRAY_BUFFER)
    png = io.BytesIO()
    normal_map.save(png, "PNG")
    image_view = view(png.getvalue())
    while len(blob) % 4:
        blob.append(0)

    material = pygltflib.Material(
        name="Arowana",
        pbrMetallicRoughness=pygltflib.PbrMetallicRoughness(
            baseColorFactor=[1.0, 1.0, 1.0, 1.0], metallicFactor=0.0, roughnessFactor=0.45),
        normalTexture=pygltflib.NormalMaterialTexture(index=0, scale=1.0),
        doubleSided=False)
    gltf = pygltflib.GLTF2(
        asset=pygltflib.Asset(version="2.0", generator="make_assets.py"),
        scene=0,
        scenes=[pygltflib.Scene(name="Arowana", nodes=[0])],
        nodes=[pygltflib.Node(name="Arowana", mesh=0)],
        meshes=[pygltflib.Mesh(name="Arowana", primitives=[pygltflib.Primitive(attributes=attrs, indices=indices, material=0)])],
        materials=[material],
        textures=[pygltflib.Texture(name="ArowanaNormal", source=0, sampler=0)],
        samplers=[pygltflib.Sampler(magFilter=pygltflib.LINEAR, minFilter=pygltflib.LINEAR,
                                    wrapS=pygltflib.CLAMP_TO_EDGE, wrapT=pygltflib.CLAMP_TO_EDGE)],
        images=[pygltflib.Image(name="arowana_normal", bufferView=image_view, mimeType="image/png")],
        accessors=accessors, bufferViews=views,
        buffers=[pygltflib.Buffer(byteLength=len(blob))])
    gltf.set_binary_blob(bytes(blob))
    gltf.save_binary(path)


def main():
    normal_map = make_normal_map()
    normal_map.save(OUT_NORMAL)
    make_color_map().save(OUT_COLOR)
    mesh = make_mesh()
    triangles = len(mesh[5]) // 3
    if triangles > MAX_TRIANGLES:
        raise SystemExit(f"{triangles} triangles: more than {MAX_TRIANGLES}")
    save(OUT, mesh, normal_map)
    print(f"{OUT}: {len(mesh[0])} vertices, {triangles} triangles, normal map {TEX_W}x{TEX_H}")


if __name__ == "__main__":
    main()
