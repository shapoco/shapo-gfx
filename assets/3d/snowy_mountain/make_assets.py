#!/usr/bin/env python3
"""Generate snowy_mountain.glb, the model of demo3d's scene "snowy mountain",
and the noise its shaders read (written to the constants header; the PNG
files next to this script are only for a look):

  python3 assets/3d/snowy_mountain/make_assets.py \\
      example/common/demo3d/model/snowy_mountain_constants.hpp
  bin/gltf2cpp --vertex-format packed --namespace snowy_mountain_model \\
      assets/3d/snowy_mountain/snowy_mountain.glb \\
      example/common/demo3d/model/snowy_mountain.hpp

(`make model` in example/wasm/demo3d/ does both.)

The world is in kilometers: the camera stands on a glacier near the origin and
looks along -z up its valley, a wide U-shaped trough that winds to the left
and back, beyond which a range of snowy peaks rises. x runs to the right, y
up.

The ground is one field of heights (GRID x GRID cells over X0..X1, Z0..Z1),
made into a mesh of right triangles that are split where the mesh would
differ from the field as seen from the camera (EYES): in its outline, its
light or its snow; where the ground faces the camera, is flat or is hidden,
the triangles stay large. The triangles of the valley and of the range are
two nodes, for their texture coordinates differ:

  Valley    the ground before SPLIT_Z: the glacier, the walls and what is
            around them; uv along the valley and across it, 1.0 a VALLEY_UV
            km (crevasses run across)
  Range     the ground behind it, beyond the far clouds: uv is x and the
            depth below the sky, 1.0 a RANGE_UV km across and 1.25 times
            that down (the noise is drawn out along v, down the slopes)
  Sky       a quad far behind everything (its shader paints the gradient)
  CloudFar, banks of cloud, upright; colors: their light (red) and how dense
  CloudNear (green); uv: their place, for the noise

The colors of the ground are the light of the sun (red: with the shadows,
fixed) and the snow (green): below 0.75 how well the snow lies (flat ground,
hollows; not steep faces or ridges), above it the glacier, 1.0 its middle.

Everything is made by formulas from fixed seeds, so the output is the same on
every run.
"""

import math
import os
import sys

import numpy as np
import pygltflib
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "snowy_mountain.glb")

# Towards the sun: from the left, a little in front
SUN = np.array([-0.80, 0.56, 0.22])
SUN = SUN / np.linalg.norm(SUN)

# ---------------------------------------------------------------------------
# The ground

GRID = 1024                          # cells per side (a power of two)
X0, X1 = -36.0, 36.0                 # left, right
Z0, Z1 = -40.0, 2.0                  # back, front
# Where the camera stands in the scene's takes: the mesh is made for them
EYES = [(0.0, 0.035, 1.0), (0.25, 0.045, 0.95), (-0.25, 0.04, 0.92)]
TRIANGLES = 1600                     # about so many before the hidden ones go
NEAR_CUT = 0.03                      # the ground starts so far before the camera

# The peaks: x, z, height, slope of their faces (at most about 40 degrees
# with what the noise adds), number of faces, their turn (radians)
PEAKS = [
    (-1.5, -23.0, 7.0, 0.72, 4, 0.35),   # the main one
    (-10.0, -21.0, 5.2, 0.68, 3, 0.90),
    (7.0, -21.0, 5.6, 0.70, 4, 0.10),
    (-17.0, -27.0, 5.6, 0.64, 4, 0.50),
    (14.0, -26.0, 5.8, 0.66, 3, 0.70),
    (-6.0, -30.0, 6.2, 0.64, 4, 0.20),
    (4.0, -31.0, 6.0, 0.62, 3, 0.60),
    (-24.0, -22.0, 4.4, 0.62, 4, 0.30),
    (21.0, -21.0, 4.6, 0.62, 4, 0.40),
    (-12.0, -34.0, 5.6, 0.60, 3, 0.80),
    (11.0, -35.0, 5.4, 0.60, 4, 0.15),
    (-29.0, -30.0, 4.8, 0.60, 3, 0.60),
    (28.0, -30.0, 4.8, 0.60, 4, 0.20),
    (2.5, -18.0, 4.2, 0.68, 3, 0.45),
    (-5.0, -17.5, 3.8, 0.68, 4, 0.75),
    (-7.0, -19.5, 4.4, 0.68, 3, 0.25),
    (-13.5, -19.0, 4.0, 0.66, 4, 0.55),
    (-4.5, -26.0, 6.1, 0.64, 3, 0.95),
    (2.0, -27.5, 6.4, 0.64, 4, 0.50),
    (-9.5, -27.5, 5.7, 0.62, 3, 0.10),
]
SLOPE_LIMIT = math.tan(math.radians(40))  # of the range

# The valley: the glacier's half width, and the walls (how far out and how
# high their curve goes); its middle winds by valley_center()
VALLEY_HALF = 1.1
WALL_REACH, WALL_HEIGHT = 1.4, 0.9
VALLEY_UV, RANGE_UV = 0.8, 2.0       # km a unit of uv

SPLIT_Z = -14.0                      # the range behind this, the valley before

# The clouds: z, x range, bottom, middle (densest), top
CLOUD_FAR = (-14.5, (-40.0, 40.0), 0.3, 1.4, 2.8)
CLOUD_NEAR = (-8.5, (-3.0, 6.0), 0.1, 0.5, 1.3)
CLOUD_UV = 0.25                      # noise repeats per km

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


def value_noise(x, y, seed, cell=1.0):
    """Smooth noise 0..1 anywhere (not repeating), cells of `cell`."""
    x = np.asarray(x, np.float64) / cell
    y = np.asarray(y, np.float64) / cell
    x0, y0 = np.floor(x), np.floor(y)
    fx, fy = x - x0, y - y0
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)

    def h(ix, iy):
        v = (ix.astype(np.int64) * 374761393 + iy.astype(np.int64) * 668265263 + seed * 1442695041) & 0xFFFFFFFF
        v = ((v ^ (v >> 13)) * 1274126177) & 0xFFFFFFFF
        return ((v ^ (v >> 16)) & 0xFFFF) / 65535.0

    a, b = h(x0, y0), h(x0 + 1, y0)
    c, d = h(x0, y0 + 1), h(x0 + 1, y0 + 1)
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(x, y, seed, cell, octaves=4, ridged=False):
    s, amp, total = 0.0, 1.0, 0.0
    for k in range(octaves):
        n = value_noise(x, y, seed + k * 17, cell / (2 ** k))
        if ridged:
            n = 1.0 - np.abs(n * 2 - 1)
        s = s + n * amp
        total += amp
        amp *= 0.5
    return s / total


# ---------------------------------------------------------------------------
# The valley's middle line, as x of z: straight ahead at the camera, then
# winding to the left, back and on to the right

def valley_center(z):
    t = 1.0 - np.asarray(z, np.float64)
    return -1.9 * np.sin(0.42 * t) * smoothstep(0.0, 2.5, t)


def valley_floor(z):
    """The glacier's height at z of the middle line: rising gently, then
    steeply into the range."""
    t = 1.0 - np.asarray(z, np.float64)
    return 0.03 * t + 0.5 * smoothstep(9.0, 15.0, t) + 6.0 * smoothstep(14.0, 20.0, t)


def valley_place(x, z):
    """For points x, z: z of the nearest point of the middle line, the
    distance to it (signed: + to the right) and the length of the line from
    the camera's end to there."""
    t = np.array(z, np.float64)
    e = 1e-3
    for _ in range(6):
        xc = valley_center(t)
        d1 = (valley_center(t + e) - valley_center(t - e)) / (2 * e)
        g = -(x - xc) * d1 - (z - t)
        t = t - g / (d1 * d1 + 1)
    xc = valley_center(t)
    d1 = (valley_center(t + e) - valley_center(t - e)) / (2 * e)
    dist = np.hypot(x - xc, z - t)
    side = np.sign((x - xc) - (z - t) * d1)
    # The length along the line, from a table
    ts = np.linspace(Z1, Z0, 4001)
    dx = np.gradient(valley_center(ts), ts)
    length = np.concatenate([[0], np.cumsum(np.sqrt(1 + dx[1:] ** 2) * np.abs(np.diff(ts)))])
    s = np.interp(-t, -ts, length)
    return t, dist * np.where(side == 0, 1, side), s


# ---------------------------------------------------------------------------
# The heights

def ground(X, Z):
    t, d, s = valley_place(X, Z)
    ad = np.abs(d)
    # The high ground around the valley and the range
    hills = 0.62 + 0.3 * fbm(X, Z, 3, 6.0) + 0.2 * fbm(X, Z, 7, 1.5, ridged=True) + 0.8 * smoothstep(-6.0, -16.0, Z)
    peaks = np.zeros_like(X)
    for px, pz, top, slope, faces, turn in PEAKS:
        dx, dz = X - px, Z - pz
        f = np.full(X.shape, -1e9)
        for k in range(faces):
            a = turn + k * 2 * math.pi / faces
            f = np.maximum(f, dx * math.cos(a) + dz * math.sin(a))
        r = np.hypot(dx, dz)
        peaks = np.maximum(peaks, top - slope * (0.7 * f + 0.3 * r))
    high = np.maximum(hills, peaks)
    # Ridges and gullies, more of them higher up: ridged noise (sharp crests),
    # its place warped so that they wind
    wx = X + 1.6 * (fbm(X, Z, 21, 4.0, octaves=2) - 0.5)
    wz = Z + 1.6 * (fbm(X, Z, 22, 4.0, octaves=2) - 0.5)
    ridges = fbm(wx, wz, 5, 3.0, octaves=5, ridged=True) - 0.62
    high = high + ridges * 2.8 * smoothstep(1.0, 4.5, high)
    # The valley: a flat glacier, walls that curve up, cut into the rest
    floor = valley_floor(t)
    e = ad - VALLEY_HALF
    glacier = floor + 0.012 * (1 - np.clip(ad / VALLEY_HALF, 0, 1) ** 2)
    wall = floor + WALL_HEIGHT * (np.maximum(e, 0) / WALL_REACH) ** 2
    wall = wall + 0.12 * (fbm(X * 1.5, Z * 1.5, 9, 0.8, ridged=True) - 0.5) * smoothstep(0.0, 0.5, e)
    trough = np.where(e < 0, glacier, wall)
    return np.minimum(high, trough), t, d, s


def limit_slopes(H, dx, dz, limit, rounds=12):
    """Lower what stands more than `limit` (rise per run, an array) above a
    neighbor."""
    for _ in range(rounds):
        for di, dj in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            n = np.roll(H, (di, dj), axis=(0, 1))
            H = np.minimum(H, n + limit * math.hypot(di * dz, dj * dx))
    return H


def box_blur(a, r):
    out = a.copy()
    for axis in (0, 1):
        acc = np.zeros_like(out)
        for k in range(-r, r + 1):
            acc += np.roll(out, k, axis=axis)
        out = acc / (2 * r + 1)
    return out


def make_ground():
    n = GRID + 1
    xs = np.linspace(X0, X1, n)
    zs = np.linspace(Z0, Z1, n)       # rows: back to front
    X, Z = np.meshgrid(xs, zs)
    dx, dz = xs[1] - xs[0], zs[1] - zs[0]
    H, t, d, s = ground(X, Z)
    H = limit_slopes(H, dx, dz, np.where(Z < -12.0, SLOPE_LIMIT, 3.0))
    print(f"  ground: {n} x {n} heights, {dx * 1000:.0f} x {dz * 1000:.0f} m, top {H.max():.2f} km")
    gz, gx = np.gradient(H, dz, dx)
    N = np.stack([-gx, np.ones_like(H), -gz], axis=-1)
    N /= np.linalg.norm(N, axis=-1, keepdims=True)

    # Shadows: march towards the sun
    lit = np.ones(H.shape, bool)
    sx, sy, sz = SUN
    horiz = math.hypot(sx, sz)
    rows, cols = np.indices(H.shape)
    step = 0.06
    for k in range(1, int(9.0 / step)):
        run = k * step
        c = np.clip(np.rint(cols + sx / horiz * run / dx), 0, n - 1).astype(np.int32)
        r = np.clip(np.rint(rows + sz / horiz * run / dz), 0, n - 1).astype(np.int32)
        lit &= H[r, c] <= H + run * (sy / horiz) + 0.004
    direct = np.clip(N @ SUN, 0.0, 1.0) * lit
    light = np.clip(0.16 + 0.12 * N[..., 1] + 0.95 * direct, 0.0, 1.0)

    # Snow: it lies on flat ground and in hollows, not on steep faces and
    # ridges, which stand out of what is around them
    steep = np.hypot(gx, gz)
    lying = np.clip(1.45 - steep * 1.05, 0.0, 1.0)
    hollow = (box_blur(H, 3) - H) / 0.04 + (box_blur(H, 10) - H) / 0.12
    cover = np.clip(lying + 0.4 * np.clip(hollow, -2.0, 2.0) + 0.2 * (fbm(X, Z, 13, 0.7) - 0.5)
                    + 0.22 * smoothstep(2.0, 5.5, H), 0.0, 1.0)
    # The glacier, its edge blurred into the snow of the walls' foot
    ice = smoothstep(VALLEY_HALF + 0.15, VALLEY_HALF - 0.4, np.abs(d)) * smoothstep(-15.0, -11.0, Z)
    snow = (1 - ice) * 0.74 * cover + ice
    return xs, zs, H, N, light, snow, d, s


# ---------------------------------------------------------------------------
# The mesh

def visibility(xs, zs, H):
    """Where the ground is seen from any of EYES (a little more), and the
    distance to the nearest eye."""
    n = len(xs)
    X, Z = np.meshgrid(xs, zs)
    dx, dz = xs[1] - xs[0], zs[1] - zs[0]
    seen = np.zeros(H.shape, bool)
    dist = np.full(H.shape, 1e9)
    for ex, ey, ez in EYES:
        ey = ey + float(np.interp(ez, zs, H[:, np.searchsorted(xs, ex)]))
        dist = np.minimum(dist, np.sqrt((X - ex) ** 2 + (H - ey) ** 2 + (Z - ez) ** 2))
        ahead = (Z < ez - 0.01) & (np.abs(np.arctan2(X - ex, ez - Z)) < 1.0)
        free = ahead.copy()
        steps = 240
        span = np.sqrt((X - ex) ** 2 + (Z - ez) ** 2)
        for k in range(1, steps):
            f = k / steps
            qx, qz = X + (ex - X) * f, Z + (ez - Z) * f
            qy = H + 0.005 + (ey - H) * f
            c = np.clip(np.rint((qx - X0) / dx), 0, n - 1).astype(np.int32)
            r = np.clip(np.rint((qz - Z0) / dz), 0, n - 1).astype(np.int32)
            # (what only grazes the line, by 0.6 degrees, does not hide)
            free &= H[r, c] <= qy + 0.01 * (1 - f) * span
        seen |= free
    for _ in range(4):  # a margin
        grown = seen.copy()
        for di, dj in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            grown |= np.roll(seen, (di, dj), axis=(0, 1))
        seen = grown
    return seen, dist


def rtin_levels(n):
    """The triangles of each level of the split, as their corners (a, b: the
    long side, c: the right angle), grid indices (x, z); down to those that
    can still be split."""
    a = np.array([[0, 0], [n, n]], np.int32)
    b = np.array([[n, n], [0, 0]], np.int32)
    c = np.array([[n, 0], [0, n]], np.int32)
    levels = []
    while np.abs(a[0] - c[0]).sum() > 1:
        levels.append((a, b, c))
        m = (a + b) // 2
        a, b, c = np.concatenate([c, b]), np.concatenate([a, c]), np.concatenate([m, m])
    return levels


def make_mesh(xs, zs, H, N, light, snow, d, s):
    n = GRID
    X, Z = np.meshgrid(xs, zs)
    seen, dist = visibility(xs, zs, H)
    print(f"  seen: {seen.mean() * 100:.0f} % of the ground")
    ex, ez = EYES[0][0], EYES[0][2]
    to_eye = np.stack([ex - X, EYES[0][1] - H, ez - Z], axis=-1)
    to_eye /= np.linalg.norm(to_eye, axis=-1, keepdims=True)
    graze = 1.0 - np.abs((N * to_eye).sum(-1))  # outlines and ridges seen edge on
    # (the range, small on the screen, wants more than its share)
    weight = np.where(seen, 1.0, 0.03) * np.where(Z < SPLIT_Z, 3.0, 1.0)

    # The error of each split point: the most of its own (where the long side's
    # middle is, against where the mesh puts it) and of those below it
    levels = rtin_levels(n)
    err = np.zeros(H.shape)
    for li in range(len(levels) - 1, -1, -1):
        a, b, c = levels[li]
        m = (a + b) // 2
        A, B, M = (a[:, 1], a[:, 0]), (b[:, 1], b[:, 0]), (m[:, 1], m[:, 0])
        rise = np.abs((H[A] + H[B]) / 2 - H[M]) / dist[M] * (0.4 + 2.5 * graze[M])
        shade = np.abs((light[A] + light[B]) / 2 - light[M])
        white = np.abs((snow[A] + snow[B]) / 2 - snow[M])
        e = weight[M] * (rise + 0.010 * shade + 0.010 * white)
        # No triangle much larger than 45 degrees seen from the camera
        side = np.hypot((xs[a[:, 0]] - xs[b[:, 0]]), (zs[a[:, 1]] - zs[b[:, 1]]))
        e = np.where((side / dist[M] > 0.9) & seen[M], 1e9, e)
        if li < len(levels) - 1:
            l, r = (a + c) // 2, (b + c) // 2
            e = np.maximum(e, np.maximum(err[l[:, 1], l[:, 0]], err[r[:, 1], r[:, 0]]))
        np.maximum.at(err, M, e)

    def extract(limit):
        out = []
        a, b, c = levels[0]
        for li in range(len(levels)):
            m = (a + b) // 2
            split = err[m[:, 1], m[:, 0]] > limit
            out.append(np.stack([a[~split], b[~split], c[~split]], 1))
            a, b, c, m = a[split], b[split], c[split], m[split]
            a, b, c = np.concatenate([c, b]), np.concatenate([a, c]), np.concatenate([m, m])
        out.append(np.stack([a, b, c], 1))
        return np.concatenate(out)

    lo, hi = 1e-6, 1.0
    for _ in range(30):
        mid = math.sqrt(lo * hi)
        if len(extract(mid)) > TRIANGLES:
            lo = mid
        else:
            hi = mid
    tris = extract(hi)
    # Not the hidden ones, nor those that reach behind the camera (a triangle
    # with a corner behind it is not drawn at all)
    vis = seen[tris[:, :, 1], tris[:, :, 0]].any(1)
    cut = min(e[2] for e in EYES) - NEAR_CUT
    front = (zs[tris[:, :, 1]] < cut).any(1)
    tris = tris[vis & front]
    print(f"  {len(tris)} triangles kept (limit {hi:.2e})")

    # The range behind the far clouds, the valley before them
    cz = tris[:, :, 1].mean(1).astype(int)
    in_valley = zs[cz] > SPLIT_Z
    # The light and the snow of a vertex are those around it, as far as its
    # triangles reach (a third of their legs): not what happens to be on the
    # point
    legs = np.abs(tris[:, 0] - tris[:, 2]).max(1)
    reach = {}
    for tri, leg in zip(tris, legs):
        for gx_, gz_ in tri:
            reach[gx_, gz_] = max(reach.get((gx_, gz_), 0), leg)
    radii = [0, 1, 2, 4, 8, 16]
    blurred = [(light, snow)] + [(box_blur(light, r), box_blur(snow, r)) for r in radii[1:]]

    def attributes(key, valley):
        gx_, gz_ = key
        x, z, y = xs[gx_], zs[gz_], H[gz_, gx_]
        if valley:
            uv = (s[gz_, gx_] / VALLEY_UV - 14.0, d[gz_, gx_] / VALLEY_UV)
        else:
            uv = (x / RANGE_UV, -y / RANGE_UV * 0.8)
        level = int(np.searchsorted(radii, reach[key] / 3.0))
        li, sn = blurred[min(level, len(radii) - 1)]
        return (np.array([x, y, z]), N[gz_, gx_], np.array(uv),
                np.array([li[gz_, gx_] * 255, sn[gz_, gx_] * 255, 0]))

    meshes = []
    for part in (in_valley, ~in_valley):
        m = Mesh()
        ids = {}
        valley = part is in_valley

        def vertex(key):
            """A grid point (gx, gz), or a point where an edge (two grid
            points) crosses z = cut"""
            if key not in ids:
                if isinstance(key[0], tuple):
                    p, q = attributes(key[0], valley), attributes(key[1], valley)
                    f = (cut - p[0][2]) / (q[0][2] - p[0][2])
                    a = [pa + (qa - pa) * f for pa, qa in zip(p, q)]
                else:
                    a = attributes(key, valley)
                ids[key] = m.vertex(*a)
            return ids[key]

        for tri in tris[part]:
            keys = [(int(gx_), int(gz_)) for gx_, gz_ in tri]
            inside = [zs[k[1]] < cut for k in keys]
            # Clip at z = cut: the ground begins just before the camera
            poly = []
            for i in range(3):
                k0, k1 = keys[i], keys[(i + 1) % 3]
                if inside[i]:
                    poly.append(k0)
                if inside[i] != inside[(i + 1) % 3]:
                    poly.append(tuple(sorted((k0, k1))))
            v = [vertex(k) for k in poly]
            for i in range(1, len(v) - 1):
                f = [v[0], v[i], v[i + 1]]
                # Counter-clockwise seen from above
                p = [np.array(m.pos[j]) for j in f]
                if np.cross(p[1] - p[0], p[2] - p[0])[1] < 0:
                    f[1], f[2] = f[2], f[1]
                m.tri(*f)
        meshes.append(m)
    return meshes


# ---------------------------------------------------------------------------
# Sky and clouds

def make_sky():
    m = Mesh()
    z, x0, x1, y0, y1 = -60.0, -80.0, 80.0, -8.0, 50.0
    m.quad((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))
    return m


def make_cloud(z, xr, bottom, middle, top, columns=8):
    """An upright bank: rows at the bottom, the middle and the top; red is the
    light (brighter up), green the density (none at the top)."""
    m = Mesh()
    rows = [(bottom, 70, 210), (middle, 170, 255), (top, 255, 0)]
    xs = np.linspace(xr[0], xr[1], columns + 1)
    ids = {}
    for r, (y, light, dense) in enumerate(rows):
        for c, x in enumerate(xs):
            ids[r, c] = m.vertex((x, y, z), (0, 0, 1), (x * CLOUD_UV, -y * CLOUD_UV), (light, dense, 0))
    for r in range(len(rows) - 1):
        for c in range(columns):
            a, b = ids[r, c], ids[r, c + 1]
            d, e = ids[r + 1, c], ids[r + 1, c + 1]
            m.tri(a, b, e)
            m.tri(a, e, d)
    return m


def make_noise():
    """64 x 64 values 0..15 that repeat: smooth noise of two sizes, spread
    evenly over the 16 values."""
    n = 0.65 * tileable_noise(NOISE_SIZE, 8, 51) + 0.35 * tileable_noise(NOISE_SIZE, 16, 52)
    order = np.argsort(n, axis=None)
    ranks = np.empty(n.size, np.int64)
    ranks[order] = np.arange(n.size)
    return (ranks * 16 // n.size).reshape(n.shape).astype(np.uint8)


def nibbles(a):
    """Two values to a byte, the left one in the low half, row by row."""
    a = a.astype(np.uint8)
    return bytes((a[:, 0::2] | a[:, 1::2] << 4).flatten())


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

    def quad(self, a, b, c, d):
        i = [self.vertex(p, (0, 0, 1)) for p in (a, b, c, d)]
        self.tri(i[0], i[1], i[2])
        self.tri(i[0], i[2], i[3])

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

    def material(self, name, double_sided=False, blend=False):
        pbr = pygltflib.PbrMetallicRoughness(baseColorFactor=[1.0, 1.0, 1.0, 1.0])
        mat = pygltflib.Material(name=name, pbrMetallicRoughness=pbr, doubleSided=double_sided)
        if blend:
            mat.alphaMode = "BLEND"
        self.materials.append(mat)
        return len(self.materials) - 1

    def node(self, name, mesh, material):
        pos, nrm, uv, col, idx = mesh.arrays()
        attrs = pygltflib.Attributes(
            POSITION=self.accessor(pos, pygltflib.FLOAT, "VEC3"),
            NORMAL=self.accessor(nrm, pygltflib.FLOAT, "VEC3"),
            TEXCOORD_0=self.accessor(uv, pygltflib.FLOAT, "VEC2"),
            COLOR_0=self.accessor(col, pygltflib.UNSIGNED_BYTE, "VEC4", normalized=True))
        self.meshes.append(pygltflib.Mesh(name=name, primitives=[pygltflib.Primitive(
            attributes=attrs, indices=self.accessor(idx, pygltflib.UNSIGNED_SHORT, "SCALAR"), material=material)]))
        self.nodes.append(pygltflib.Node(name=name, mesh=len(self.meshes) - 1))
        print(f"  {name}: {len(pos)} vertices, {len(idx) // 3} triangles")

    def save(self, path):
        gltf = pygltflib.GLTF2(
            asset=pygltflib.Asset(version="2.0", generator="make_assets.py"),
            scene=0,
            scenes=[pygltflib.Scene(name="SnowyMountain", nodes=list(range(len(self.nodes))))],
            nodes=self.nodes, meshes=self.meshes, materials=self.materials,
            samplers=[], accessors=self.accessors, bufferViews=self.views,
            buffers=[pygltflib.Buffer(byteLength=len(self.blob))])
        gltf.set_binary_blob(bytes(self.blob))
        gltf.save(path)

# ---------------------------------------------------------------------------
# Output

CONSTANTS = {
    "SUN_X": float(SUN[0]), "SUN_Y": float(SUN[1]), "SUN_Z": float(SUN[2]),
    "VALLEY_UV": VALLEY_UV,
    "RANGE_UV": RANGE_UV,
    "CLOUD_UV": CLOUD_UV,
}


def write_constants(path, noise):
    lines = [
        "#ifndef DEMO3D_SNOWY_MOUNTAIN_CONSTANTS_HPP",
        "#define DEMO3D_SNOWY_MOUNTAIN_CONSTANTS_HPP",
        "",
        "// Generated by assets/3d/snowy_mountain/make_assets.py: the measures of the",
        "// model that the scene's code needs (kilometers; see the script), and the",
        "// noise its shaders read.",
        "",
        "#include <stdint.h>",
        "",
        "namespace snowy_mountain_model {",
        "",
    ]
    for k, v in CONSTANTS.items():
        lines.append(f"constexpr float {k} = {v!r}f;")
    lines += ["", f"// Noise that repeats: {NOISE_SIZE} x {NOISE_SIZE} values 0..15 (top row first),",
              "// two to a byte, the left one in the low half",
              f"constexpr int NOISE_SIZE = {NOISE_SIZE};"]
    data = nibbles(noise)
    lines.append(f"alignas(4) constexpr uint8_t NOISE[{len(data)}] = {{")
    for i in range(0, len(data), 24):
        lines.append("    " + " ".join(f"0x{b:02x}," for b in data[i:i + 24]))
    lines.append("};")
    lines += ["", "}  // namespace snowy_mountain_model", "", "#endif", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def save_ground_picture(H, light, snow):
    """A look at the ground from above (not used by the scene)."""
    shade = (light * 200 + 40) * (0.6 + 0.4 * (snow > 0.4))
    img = np.clip(shade, 0, 255).astype(np.uint8)[::2, ::2]
    Image.fromarray(img, "L").save(os.path.join(HERE, "ground.png"))


def main():
    g = Gltf()
    plain = g.material("Plain")
    cloud = g.material("Cloud", double_sided=True, blend=True)
    print(f"{os.path.relpath(OUT)}:")
    xs, zs, H, N, light, snow, d, s = make_ground()
    save_ground_picture(H, light, snow)
    valley, rng = make_mesh(xs, zs, H, N, light, snow, d, s)
    noise = make_noise()
    Image.fromarray(noise * 17, "L").save(os.path.join(HERE, "noise.png"))
    g.node("Sky", make_sky(), plain)
    g.node("Range", rng, plain)
    g.node("Valley", valley, plain)
    g.node("CloudFar", make_cloud(CLOUD_FAR[0], CLOUD_FAR[1], *CLOUD_FAR[2:]), cloud)
    g.node("CloudNear", make_cloud(CLOUD_NEAR[0], CLOUD_NEAR[1], *CLOUD_NEAR[2:]), cloud)
    g.save(OUT)
    if len(sys.argv) > 1:
        write_constants(sys.argv[1], noise)


if __name__ == "__main__":
    main()
