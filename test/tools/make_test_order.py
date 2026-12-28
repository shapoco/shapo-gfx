#!/usr/bin/env python3
"""Generate test/data/test_order.glb for the vertex order of gltf2cpp: two
wavy grids of 12 x 12 quads whose triangles are shuffled and have vertices of
their own (three each, equal ones not shared), the first opaque, the second
with a material that blends. Regenerate the headers with:

  python3 test/tools/make_test_order.py
  bin/gltf2cpp --namespace test_order test/data/test_order.glb test/data/test_order.hpp
  bin/gltf2cpp --no-optimize --namespace test_order_raw \\
      test/data/test_order.glb test/data/test_order_raw.hpp
  bin/gltf2cpp --clusters 32 --vertex-format packed --namespace test_order_clusters \\
      test/data/test_order.glb test/data/test_order_clusters.hpp
"""

import math
import os
import random

import numpy as np
import pygltflib

OUT = os.path.join(os.path.dirname(__file__), "..", "data", "test_order.glb")
N = 12


def grid(z):
    def vertex(i, j):
        x, y = 2 * i / N - 1, 2 * j / N - 1
        return (x, y, z + 0.2 * math.sin(3 * x) * math.cos(2 * y)), (i / N, j / N)

    tris = []
    for j in range(N):
        for i in range(N):
            a, b, c, d = (i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)
            tris += [(a, b, c), (a, c, d)]
    random.Random(1).shuffle(tris)
    v = [vertex(*k) for t in tris for k in t]
    pos = np.array([p for p, _ in v], np.float32)
    # (colors that tell the triangles' places apart)
    col = np.array([(int(255 * u), int(255 * w), 128, 255) for _, (u, w) in v], np.uint8)
    nrm = np.tile(np.array([[0, 0, 1]], np.float32), (len(v), 1))
    return pos, nrm, col


def main():
    blob, views, accessors, meshes = bytearray(), [], [], []

    def add(arr, ctype, atype, normalized=False):
        views.append(pygltflib.BufferView(buffer=0, byteOffset=len(blob), byteLength=arr.nbytes))
        blob.extend(arr.tobytes())
        accessors.append(pygltflib.Accessor(
            bufferView=len(views) - 1, componentType=ctype, count=len(arr), type=atype, normalized=normalized,
            min=[float(v) for v in arr.min(axis=0)], max=[float(v) for v in arr.max(axis=0)]))
        return len(accessors) - 1

    for m, z in enumerate((0.0, 0.6)):
        pos, nrm, col = grid(z)
        attributes = pygltflib.Attributes(
            POSITION=add(pos, 5126, "VEC3"), NORMAL=add(nrm, 5126, "VEC3"), COLOR_0=add(col, 5121, "VEC4", True))
        meshes.append(pygltflib.Mesh(primitives=[pygltflib.Primitive(attributes=attributes, material=m, mode=4)]))
    materials = [
        pygltflib.Material(alphaMode="OPAQUE", alphaCutoff=None),
        pygltflib.Material(alphaMode="BLEND", alphaCutoff=None, pbrMetallicRoughness=pygltflib.PbrMetallicRoughness(
            baseColorFactor=[1, 1, 1, 0.5]))]
    gltf = pygltflib.GLTF2(
        asset=pygltflib.Asset(version="2.0"), scene=0, scenes=[pygltflib.Scene(nodes=[0, 1])],
        nodes=[pygltflib.Node(name="Opaque", mesh=0), pygltflib.Node(name="Blend", mesh=1)],
        meshes=meshes, materials=materials, accessors=accessors, bufferViews=views,
        buffers=[pygltflib.Buffer(byteLength=len(blob))])
    gltf.set_binary_blob(bytes(blob))
    gltf.save_binary(OUT)


if __name__ == "__main__":
    main()
