#!/usr/bin/env python3
"""Makes assets/cars/driver/{driver.glb, driver_mask.png} from "Race Car Driver - Low Poly" by tomkart (CC BY 4.0,
https://sketchfab.com/3d-models/race-car-driver-low-poly-0fedfae53537473ba2ee3d9b722e0c66).

    python3 -I tools/make_driver.py race-car-driver-low-poly.glb assets/cars/driver

Needs numpy and Pillow. Only what shows above a cockpit is kept, seated: helmet, visor, neck restraint, shoulders and
arms. Every brand mark is painted over, and the pictures become one mask of colour weights that the viewer mixes for each
team: R the first colour, G the second, B the accent, A white. Black is where all four are zero.
"""
import io
import json
import struct
import sys

import numpy as np
from PIL import Image

SCALE = 1 / 2.311464786529541          # the model's own units per metre
HEAD = np.array([0, 1.775, 0.285])     # the middle of the helmet in the model
SIZE = 1024                            # the mask's side
TYPES = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}


def load(path):
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + n])
    base = 28 + n

    def accessor(i):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        c = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
        t = np.dtype(TYPES[a['componentType']])
        size, count = t.itemsize * c, a['count']
        step = v.get('byteStride') or size
        s = base + v.get('byteOffset', 0) + a.get('byteOffset', 0)
        return np.array([np.frombuffer(b, t, c, s + k * step) for k in range(count)])

    pictures = []
    for im in j['images']:
        v = j['bufferViews'][im['bufferView']]
        s = base + v.get('byteOffset', 0)
        pictures.append(Image.open(io.BytesIO(b[s:s + v['byteLength']])).convert('RGB'))
    meshes = {}

    def walk(i, m):
        node = j['nodes'][i]
        if 'matrix' in node:
            m = m @ np.array(node['matrix']).reshape(4, 4).T
        if 'mesh' in node:
            p = j['meshes'][node['mesh']]['primitives'][0]
            at = p['attributes']
            nrm = accessor(at['NORMAL']) @ m[:3, :3].T
            meshes[node['mesh']] = [accessor(at['POSITION']) @ m[:3, :3].T + m[:3, 3], unit(nrm),
                                    accessor(at['TEXCOORD_0']).astype(float), accessor(p['indices']).reshape(-1, 3).astype(int)]
        for c in node.get('children', []):
            walk(c, m)

    for r in j['scenes'][0]['nodes']:
        walk(r, np.eye(4))
    return meshes, pictures


def unit(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)


def rounded(mesh, n):
    """Curved point-normal triangles, each cut into n * n; edges along a crease stay straight, so nothing opens."""
    p, nrm, uv, tri = mesh
    at = {}
    for i, q in enumerate(p):
        at.setdefault(tuple(np.round(q, 4)), []).append(i)
    smooth, crease = nrm.copy(), np.zeros(len(p), bool)
    for ids in at.values():
        mean = unit(nrm[ids].sum(0))
        smooth[ids] = mean
        crease[ids] = (nrm[ids] @ mean).min() < 0.8
    nrm = np.where(crease[:, None], nrm, smooth)                 # (the two halves are modelled apart: no seam between them)
    P, N, U, T, seen = [], [], [], [], {}
    for t in tri:
        a, m = p[t], smooth[t]

        def edge(i, j):
            if crease[t[i]] or crease[t[j]]:
                return (2 * a[i] + a[j]) / 3
            return (2 * a[i] + a[j] - (a[j] - a[i]) @ m[i] * m[i]) / 3

        e = {(i, j): edge(i, j) for i in range(3) for j in range(3) if i != j}
        mid = sum(e.values()) / 6
        mid = mid + (mid - a.mean(0)) / 2
        ids = {}
        for i in range(n + 1):
            for j in range(n + 1 - i):
                w = np.array([n - i - j, i, j]) / n
                q = sum(w[k] ** 3 * a[k] for k in range(3)) + 6 * w[0] * w[1] * w[2] * mid
                q = q + sum(3 * w[i2] ** 2 * w[j2] * c for (i2, j2), c in e.items())
                nn, u = unit(w @ nrm[t]), w @ uv[t]
                key = tuple(np.round(np.concatenate([q, nn, u]), 5))
                if key not in seen:
                    seen[key] = len(P)
                    P.append(q), N.append(nn), U.append(u)
                ids[i, j] = seen[key]
        for i in range(n):
            for j in range(n - i):
                T.append((ids[i, j], ids[i + 1, j], ids[i, j + 1]))
                if i + j < n - 1:
                    T.append((ids[i + 1, j], ids[i + 1, j + 1], ids[i, j + 1]))
    return [np.array(P), np.array(N), np.array(U), np.array(T)]


def frame(d):
    """Across, up, along: the axes the viewer gives a forearm."""
    d = unit(d)
    side = unit(np.cross([0, 1, 0], d))
    return np.array([side, np.cross(d, side), d])


def patch(a, x0, y0, x1, y1):
    """Paints a box over with a blend of what lies above and below it."""
    t = np.linspace(0, 1, y1 - y0)[:, None, None]
    a[y0:y1, x0:x1] = a[y0 - 6:y0, x0:x1].mean(0) * (1 - t) + a[y1:y1 + 6, x0:x1].mean(0) * t


def ramp(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def paint(pictures):
    mask = np.zeros((SIZE, SIZE, 4))
    # the helmet: its dark ground becomes the first colour, its greys the second, its red the accent
    h = np.array(pictures[1]).astype(float)                      # 1024 x 256
    h[21:45, 624:688] = h[48:52, 642:668].mean((0, 1))           # the maker's name on the chin
    for x in (453, 806):                                         # a round emblem on each cheek
        h[70:103, x:x + 52] = 36
    h = np.array(Image.fromarray(h.clip(0, 255).astype(np.uint8)).resize((1024, 512), Image.LANCZOS)).astype(float)
    low, red = h.min(2), (h[..., 0] - h[..., 1:].max(2)) / 255
    y, x = np.mgrid[0:512, 0:1024]
    grey = ramp(low, 55, 150) * (0.72 + 0.28 * low / 255)
    hole = ((x - 658) / 158) ** 2 + ((y - 298) / 90) ** 2 < 1        # inside the visor's opening: black, with steel screws
    loose = x < 292                                              # vents and screws beside the shell
    ground = ramp(low, 17, 31) * (1 - ramp(low, 45, 120)) * ~hole * ~loose
    screws = hole | (loose & (y > 350))
    m = mask[:512]
    m[..., 0] = ground * (1 - ramp(red, 0.05, 0.4))
    m[..., 1] = grey * ~screws
    m[..., 2] = ramp(red, 0.1, 0.8)
    m[..., 3] = screws * low / 255 * 0.8

    # the overalls: only the part with the trunk and the sleeves (0..688, 280..1024 of the sheet)
    s = np.array(pictures[4]).astype(float)
    patch(s, 226, 334, 436, 371)                                 # the wordmark on the chest
    s[430:468, 170:224] = s[430:478, 464:503] = 238              # a star on each shoulder
    s = np.array(Image.fromarray(s.clip(0, 255).astype(np.uint8)).crop((0, 280, 688, 1024)).resize((512, 512), Image.LANCZOS)).astype(float)
    top, low = s.max(2), s.min(2)
    colour = (top - low) / (top + 1)
    tone = 0.30 + 0.70 * np.sqrt(top / 255)
    m = mask[512:, :512]
    m[..., 0], m[..., 1] = ramp(colour, 0.2, 0.7) * tone, (1 - ramp(colour, 0.2, 0.7)) * np.sqrt(top / 255) * 0.95
    # the neck restraint, as it was
    mask[512:768, 512:768, 3] = np.array(pictures[5]).astype(float)[..., 0] / 255 * 0.75
    mask[576:640, 768:, 1] = 1                                   # the visor's strip; the visor above it stays black
    return Image.fromarray((mask.clip(0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA')


def build(meshes):
    def spot(m, u, v):
        m[2] = np.tile([u, v], (len(m[0]), 1))
        return m

    def helmet(m):
        m[2] = m[2] * [1, 0.5]
        return m

    def suit(m):
        m[2] = (m[2] * 1024 - [0, 280]) / [688, 744] * 0.5 + [0, 0.5]
        return m

    head = [rounded(helmet(meshes[2]), 4), rounded(helmet(meshes[1]), 2), rounded(spot(meshes[3], 0.875, 0.53), 4),
            rounded(spot(meshes[4], 0.875, 0.595), 4), spot(meshes[0], 0.875, 0.9375)]   # (the face: a balaclava's neck)
    for m in head:
        m[0] = (m[0] - HEAD) * SCALE * 0.97
    # the trunk leans back in the seat, about the neck
    neck, lean = np.array([0, 1.50, 0.17]), np.radians(14)
    c, s = np.cos(lean), np.sin(lean)
    turn = np.array([[1, 0, 0], [0, c, s], [0, -s, c]])
    trunk = [rounded(suit(meshes[11]), 2), meshes[12]]
    trunk[1][2] = trunk[1][2] * 0.25 + 0.5
    trunk[1] = rounded(trunk[1], 2)
    arms, fore = [], []
    for k, (upper, lower) in enumerate(((7, 6), (10, 9))):
        side = np.array([1 - 2 * k, 1, 1])
        a, b = np.array([0.41, 1.25, 0.16]) * side, np.array([0.76, 0.53, 0.165]) * side
        to_a, to_b = np.array([0.172, -0.205, -0.015]) * side, np.array([0.215, -0.30, 0.17]) * side
        f, g = frame(b - a), frame(to_b - to_a)
        m = rounded(suit(meshes[upper]), 2)
        q = (m[0] - a) @ f.T * SCALE * 0.90
        q[:, 2] *= np.linalg.norm(to_b - to_a) / (np.linalg.norm(b - a) * SCALE * 0.90)
        m[0], m[1] = q @ g + to_a, m[1] @ f.T @ g
        arms.append(m)
        # a forearm of unit length along z from the elbow, for the viewer to lay between elbow and hand
        a, b = np.array([0.735, 0.555, 0.135]) * side, np.array([0.872, 0.294, 0.208]) * side
        f = frame(b - a)
        m = rounded(suit(meshes[lower]), 2)
        q = (m[0] - a) @ f.T
        z = q[:, 2] / np.linalg.norm(b - a)
        q = q * SCALE * 0.85
        q[:, 2] = z
        m[0], m[1] = q, m[1] @ f.T
        fore.append(m)
    for m in trunk:
        m[0] = (m[0] - neck) @ turn.T * SCALE * 0.92 + (neck - HEAD) * SCALE + [0, -0.045, -0.01]
        m[1] = m[1] @ turn.T
    return {'driver': merged(head + trunk + arms), 'forearm_left': fore[0], 'forearm_right': fore[1]}


def merged(parts):
    at, tri = 0, []
    for m in parts:
        tri.append(m[3] + at)
        at += len(m[0])
    return [np.concatenate([m[k] for m in parts]) for k in range(3)] + [np.concatenate(tri)]


def save(path, meshes):
    blob, views, accessors, out = b'', [], [], []
    for name, (p, n, uv, tri) in meshes.items():
        ids = []
        for data, kind, comp, target in ((p.astype('<f4'), 'VEC3', 5126, 34962), (unit(n).astype('<f4'), 'VEC3', 5126, 34962),
                                         (uv.astype('<f4'), 'VEC2', 5126, 34962), (tri.astype('<u2').reshape(-1), 'SCALAR', 5123, 34963)):
            raw = data.tobytes()
            views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(raw), 'target': target})
            a = {'bufferView': len(views) - 1, 'componentType': comp, 'count': len(data), 'type': kind}
            if not ids:
                a['min'], a['max'] = data.min(0).tolist(), data.max(0).tolist()
            ids.append(len(accessors))
            accessors.append(a)
            blob += raw + b'\0' * (-len(raw) % 4)
        out.append({'name': name, 'primitives': [{'attributes': {'POSITION': ids[0], 'NORMAL': ids[1], 'TEXCOORD_0': ids[2]}, 'indices': ids[3]}]})
        print(name, len(p), 'vertices', len(tri), 'triangles')
    j = {'asset': {'version': '2.0', 'generator': 'tools/make_driver.py',
                   'copyright': '"Race Car Driver - Low Poly" by tomkart, CC BY 4.0, modified'},
         'scene': 0, 'scenes': [{'nodes': list(range(len(out)))}], 'nodes': [{'mesh': i, 'name': m['name']} for i, m in enumerate(out)],
         'meshes': out, 'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    text = json.dumps(j, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(text) + len(blob)))
        f.write(struct.pack('<II', len(text), 0x4E4F534A) + text + struct.pack('<II', len(blob), 0x004E4942) + blob)


if __name__ == '__main__':
    source, to = sys.argv[1:3]
    model, sheets = load(source)
    paint(sheets).save(to + '/driver_mask.png', optimize=True)
    save(to + '/driver.glb', build(model))
