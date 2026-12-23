#!/usr/bin/env python3
"""Generate test/data/test_rig3d.glb, a small skinned and animated glTF for
gltf2cpp and gfx3d/rig.hpp:

  node 0 "arm"     the root: children 1, 3, 4
  node 1 "base"    a joint at the origin; child 2
  node 2 "tip"     a joint at (0, 1, 0) above it
  node 3 "column"  a strip 0.5 wide from y = 0 to 2 facing +Z, skinned: the
                   bottom row to "base", the middle half and half, the top
                   row to "tip"
  node 4 "flag"    no mesh, animated

  animation "bend": "tip" turns from none to 90 degrees about +Z in 1 s (two
                    LINEAR keys); "flag" moves from (0, 0, 0) to (2, 0, 0) in
                    eleven LINEAR keys on a line (reduced to two); "base"
                    scales to 2 at 0.5 s (STEP)
  animation "lift": "base" rises from y = 0 to 1 in 1 s (CUBICSPLINE with
                    zero tangents: smoothstep)

Regenerate the header with:

  python3 test/tools/make_test_rig3d.py
  bin/gltf2cpp --namespace test_rig3d test/data/test_rig3d.glb test/data/test_rig3d.hpp
"""

import math
import os

import numpy as np
import pygltflib

OUT = os.path.join(os.path.dirname(__file__), "..", "data", "test_rig3d.glb")


def main():
    blob = bytearray()
    views, accessors = [], []

    def add(arr, ctype, atype, target=None):
        while len(blob) % 4:
            blob.append(0)
        off = len(blob)
        data = arr.tobytes()
        blob.extend(data)
        views.append(pygltflib.BufferView(buffer=0, byteOffset=off, byteLength=len(data), target=target))
        acc = pygltflib.Accessor(bufferView=len(views) - 1, componentType=ctype, count=len(arr), type=atype)
        flat = arr.reshape(len(arr), -1)
        if atype == "SCALAR":
            acc.min, acc.max = [float(flat.min())], [float(flat.max())]
        elif atype != "MAT4":
            acc.min = [float(v) for v in flat.min(axis=0)]
            acc.max = [float(v) for v in flat.max(axis=0)]
        accessors.append(acc)
        return len(accessors) - 1

    pos = np.array([[x, y, 0.0] for y in (0.0, 1.0, 2.0) for x in (-0.25, 0.25)], np.float32)
    nrm = np.array([[0, 0, 1]] * 6, np.float32)
    joints = np.array([[0, 0, 0, 0]] * 2 + [[0, 1, 0, 0]] * 2 + [[1, 0, 0, 0]] * 2, np.uint8)
    weights = np.array([[1, 0, 0, 0]] * 2 + [[0.5, 0.5, 0, 0]] * 2 + [[1, 0, 0, 0]] * 2, np.float32)
    idx = np.array([0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4], np.uint16)
    a_pos = add(pos, pygltflib.FLOAT, "VEC3", pygltflib.ARRAY_BUFFER)
    a_nrm = add(nrm, pygltflib.FLOAT, "VEC3", pygltflib.ARRAY_BUFFER)
    a_jnt = add(joints, pygltflib.UNSIGNED_BYTE, "VEC4", pygltflib.ARRAY_BUFFER)
    a_wgt = add(weights, pygltflib.FLOAT, "VEC4", pygltflib.ARRAY_BUFFER)
    a_idx = add(idx, pygltflib.UNSIGNED_SHORT, "SCALAR", pygltflib.ELEMENT_ARRAY_BUFFER)
    # Inverse bind matrices, column-major: identity, and a translation by -1 in y
    ibm = np.array([np.identity(4), np.identity(4)], np.float32)
    ibm[1][1, 3] = -1.0
    a_ibm = add(np.array([m.T.reshape(16) for m in ibm], np.float32), pygltflib.FLOAT, "MAT4")

    # "bend"
    t2 = np.array([0.0, 1.0], np.float32)
    s45 = math.sin(math.pi / 4)
    a_t2 = add(t2, pygltflib.FLOAT, "SCALAR")
    a_rot = add(np.array([[0, 0, 0, 1], [0, 0, s45, s45]], np.float32), pygltflib.FLOAT, "VEC4")
    t11 = np.array([k / 10 for k in range(11)], np.float32)
    a_t11 = add(t11, pygltflib.FLOAT, "SCALAR")
    a_flag = add(np.array([[0.2 * k, 0, 0] for k in range(11)], np.float32), pygltflib.FLOAT, "VEC3")
    a_ts = add(np.array([0.0, 0.5], np.float32), pygltflib.FLOAT, "SCALAR")
    a_scl = add(np.array([[1, 1, 1], [2, 2, 2]], np.float32), pygltflib.FLOAT, "VEC3")
    # "lift": in-tangent, value, out-tangent per key
    a_lift = add(np.array([[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 1, 0], [0, 0, 0]], np.float32),
                 pygltflib.FLOAT, "VEC3")

    S = pygltflib.AnimationSampler
    C = pygltflib.AnimationChannel
    T = pygltflib.AnimationChannelTarget
    bend = pygltflib.Animation(
        name="bend",
        samplers=[S(input=a_t2, output=a_rot, interpolation="LINEAR"),
                  S(input=a_t11, output=a_flag, interpolation="LINEAR"),
                  S(input=a_ts, output=a_scl, interpolation="STEP")],
        channels=[C(sampler=0, target=T(node=2, path="rotation")),
                  C(sampler=1, target=T(node=4, path="translation")),
                  C(sampler=2, target=T(node=1, path="scale"))])
    lift = pygltflib.Animation(
        name="lift",
        samplers=[S(input=a_t2, output=a_lift, interpolation="CUBICSPLINE")],
        channels=[C(sampler=0, target=T(node=1, path="translation"))])

    prim = pygltflib.Primitive(attributes=pygltflib.Attributes(POSITION=a_pos, NORMAL=a_nrm, JOINTS_0=a_jnt,
                                                               WEIGHTS_0=a_wgt), indices=a_idx, material=0)
    gltf = pygltflib.GLTF2(
        asset=pygltflib.Asset(version="2.0", generator="make_test_rig3d.py"),
        scene=0,
        scenes=[pygltflib.Scene(nodes=[0])],
        nodes=[pygltflib.Node(name="arm", children=[1, 3, 4]),
               pygltflib.Node(name="base", children=[2]),
               pygltflib.Node(name="tip", translation=[0.0, 1.0, 0.0]),
               pygltflib.Node(name="column", mesh=0, skin=0),
               pygltflib.Node(name="flag")],
        meshes=[pygltflib.Mesh(primitives=[prim])],
        materials=[pygltflib.Material(doubleSided=True, pbrMetallicRoughness=pygltflib.PbrMetallicRoughness(
            baseColorFactor=[1.0, 0.5, 0.25, 1.0]))],
        skins=[pygltflib.Skin(joints=[1, 2], inverseBindMatrices=a_ibm)],
        animations=[bend, lift],
        accessors=accessors,
        bufferViews=views,
        buffers=[pygltflib.Buffer(byteLength=len(blob))],
    )
    gltf.set_binary_blob(bytes(blob))
    gltf.save_binary(OUT)
    print("wrote", OUT)


if __name__ == "__main__":
    main()
