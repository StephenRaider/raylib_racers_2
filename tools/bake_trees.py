#!/usr/bin/env python3
"""Bakes the viewer's trees from Poly Haven's scanned plants (CC0) and from trees put together out of their leaves.

    python3 tools/bake_trees.py CACHE_DIR [OUT_DIR]        (OUT_DIR: assets/scenery/species)

CACHE_DIR keeps the downloaded .blend files (about 1.4 GB, md5 checked) and the baked pictures. Needs numpy, Pillow and
Blender as a module (`pip install bpy`); no GPU. The species are the calls at the bottom of species().

For every species the high-poly tree is photographed (orthographic, colour x some occlusion, no light) into one atlas:
its side and top (which tell the crown's shape, and make the shadow) and close-ups of its foliage: "sprays", which are strewn
over that shape to make the near mesh, and "lumps" composed of them, which make the far one. Written files:

    atlas.png      RGBA, colour carried on under the clear texels
    trees.json     {"species": [{"name", "file", "height": [lo, hi] m, "radius", "kind", "tris": [near, far, shadow]}]}
    <name>.txt     the meshes, 1 m tall, foot at the origin, y up: "mesh near|far|shadow", then
                   "v x y z nx ny nz u v shade ao tx ty tz how" and "f a b c" lines (see facing_meshes). Normals
                   point away from the crown, so that a tree shades as one round mass.
"""
import hashlib
import json
import math
import os
import random
import sys
import urllib.request

import numpy as np
from PIL import Image, ImageFilter

ATLAS = 2048
PAD = 4
MODELS = ["tree_small_02", "island_tree_02", "jacaranda_tree", "searsia_burchellii", "fir_sapling_medium", "fir_tree_01", "pine_tree_01"]


def fetch(cache, name):
    d = os.path.realpath(os.path.join(cache, name))
    req = lambda u: urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "asset-import/1"}))
    if os.path.exists(os.path.join(d, "done")):
        return
    f = json.load(req("https://api.polyhaven.com/files/" + name))["blend"]["1k"]["blend"]
    want = [(name + ".blend", f)] + [(k, v) for k, v in f.get("include", {}).items() if "_diff" in k or "_alpha" in k]
    for path, x in want:
        out = os.path.realpath(os.path.join(d, path))
        if not out.startswith(d + os.sep):
            raise SystemExit("bad path " + path)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        if not os.path.exists(out) or hashlib.md5(open(out, "rb").read()).hexdigest() != x["md5"]:
            data = req(x["url"]).read()
            if hashlib.md5(data).hexdigest() != x["md5"]:
                raise SystemExit("bad md5: " + path)
            open(out, "wb").write(data)
    open(os.path.join(d, "done"), "w").close()


# ---------------------------------------------------------------- Blender side

class Studio:
    """A fresh Blender scene, z up, with an orthographic camera."""

    def __init__(self, cache, work):
        import bpy
        self.bpy, self.cache, self.work = bpy, cache, work
        bpy.ops.wm.read_factory_settings(use_empty=True)
        s = self.scene = bpy.context.scene
        s.render.engine = "CYCLES"
        c = s.cycles
        c.device, c.samples, c.use_denoising, c.max_bounces, c.transparent_max_bounces, c.use_adaptive_sampling = "CPU", 24, False, 0, 64, False
        s.render.threads_mode, s.render.threads = "FIXED", 2
        s.render.film_transparent = True
        s.view_settings.view_transform = "Standard"
        i = s.render.image_settings
        i.file_format, i.color_mode, i.color_depth = "PNG", "RGBA", "8"
        s.render.use_persistent_data = True
        s.world = bpy.data.worlds.new("w")
        self.cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        self.cam.data.type = "ORTHO"
        s.collection.objects.link(self.cam)
        s.camera = self.cam
        self.shots = 0

    def load(self, model, names, link=True):
        with self.bpy.data.libraries.load(os.path.join(self.cache, model, model + ".blend")) as (_, to):
            to.objects = sorted(set(names))
        obs = list(to.objects)
        obs += [obs[0].copy() for _ in range(len(names) - len(obs))]   # (a name given twice)
        for o in obs:
            o.modifiers.clear()
            o.location = (0, 0, 0)
            o.hide_render = False
            if link:
                self.scene.collection.objects.link(o)
        return obs

    def flat(self, mat, ao, dist, target=None):
        """Turns a material into plain emission of its colour x some occlusion; target is the mean linear colour wanted."""
        nt = mat.node_tree
        N, L = nt.nodes, nt.links
        out = next(n for n in N if n.type == "OUTPUT_MATERIAL" and n.is_active_output)
        im = [n for n in N if n.type == "TEX_IMAGE" and n.image]
        d = next(n for n in im if "_diff" in n.image.filepath)
        al = next((n for n in im if "_alpha" in n.image.filepath), None)
        d.image.alpha_mode = "CHANNEL_PACKED"
        if al:
            al.image.colorspace_settings.name = "Non-Color"
        gain = (1, 1, 1)
        if target:
            p = np.array(d.image.pixels[:]).reshape(-1, 4)[:, :3]
            if not d.image.is_float:   # (16-bit pictures come out linear already)
                p = np.where(p <= 0.04045, p / 12.92, ((p + 0.055) / 1.055) ** 2.4)
            if al:
                p = p[np.array(al.image.pixels[:]).reshape(-1, 4)[:, 0] > 0.6]
            gain = tuple(float(t / max(x, 1e-3)) for t, x in zip(target, p.mean(0)))
        m = self.emission(nt, d.outputs["Color"], ao, dist, gain)
        if al:
            t, mx = N.new("ShaderNodeBsdfTransparent"), N.new("ShaderNodeMixShader")
            L.new(al.outputs["Color"], mx.inputs[0])
            L.new(t.outputs[0], mx.inputs[1])
            L.new(m.outputs[0], mx.inputs[2])
            m = mx
        L.new(m.outputs[0], out.inputs["Surface"])

    def emission(self, nt, colour, ao, dist, gain):
        N, L = nt.nodes, nt.links
        a, r = N.new("ShaderNodeAmbientOcclusion"), N.new("ShaderNodeMapRange")
        a.samples = 6
        a.inputs["Distance"].default_value = dist
        r.inputs["To Min"].default_value = 1 - ao
        L.new(a.outputs["AO"], r.inputs["Value"])
        v, g, e = N.new("ShaderNodeVectorMath"), N.new("ShaderNodeVectorMath"), N.new("ShaderNodeEmission")
        v.operation, g.operation = "SCALE", "MULTIPLY"
        L.new(colour, v.inputs[0])
        L.new(r.outputs[0], v.inputs["Scale"])
        L.new(v.outputs[0], g.inputs[0])
        g.inputs[1].default_value = gain
        L.new(g.outputs[0], e.inputs[0])
        return e

    def plain(self, name, a, b, ao, dist):
        """A made-up material: two colours mixed by noise."""
        mat = self.bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        N, L = nt.nodes, nt.links
        out = next(n for n in N if n.type == "OUTPUT_MATERIAL")
        g, t, m = N.new("ShaderNodeNewGeometry"), N.new("ShaderNodeTexNoise"), N.new("ShaderNodeMix")
        t.inputs["Scale"].default_value = 3.0
        L.new(g.outputs["Position"], t.inputs["Vector"])
        m.data_type = "RGBA"
        L.new(t.outputs[0], m.inputs[0])
        m.inputs[6].default_value, m.inputs[7].default_value = (*a, 1), (*b, 1)
        L.new(self.emission(nt, m.outputs[2], ao, dist, (1, 1, 1)).outputs[0], out.inputs["Surface"])
        return mat

    def mesh(self, name, verts, faces, mat):
        me = self.bpy.data.meshes.new(name)
        me.from_pydata([tuple(v) for v in verts], [], faces)
        me.materials.append(mat)
        o = self.bpy.data.objects.new(name, me)
        self.scene.collection.objects.link(o)
        return o

    def shoot(self, centre, view, up, w, h, px, slab=None):
        """An orthographic picture (RGBA float, straight alpha) of a w x h m window; slab: (nearer, further) m of depth."""
        from mathutils import Matrix, Vector
        v = Vector(view).normalized()
        r = v.cross(Vector(up)).normalized()
        u = r.cross(v)
        M = Matrix((r, u, -v)).transposed().to_4x4()
        M.translation = Vector(centre) - v * 100
        self.cam.matrix_world = M
        c = self.cam.data
        c.clip_start, c.clip_end = (100 - slab[0], 100 + slab[1]) if slab else (0.1, 200)
        c.ortho_scale = max(w, h)
        s = self.scene.render
        s.resolution_x, s.resolution_y, s.resolution_percentage = px[0], px[1], 100
        if w >= h: s.resolution_y = max(1, round(px[0] * h / w))
        else: s.resolution_x = max(1, round(px[1] * w / h))
        self.shots += 1
        s.filepath = os.path.join(self.work, "shot.png")
        self.bpy.ops.render.render(write_still=True)
        im = Image.open(s.filepath).convert("RGBA")
        if im.size != tuple(px):
            im = im.resize(px, Image.LANCZOS)
        return np.asarray(im, np.float32) / 255

    def leaf_points(self, obs):
        """World positions of the foliage (vertices of cut-out materials), at most 60 000."""
        self.bpy.context.view_layer.update()
        out = []
        for o in obs:
            me = o.data
            cut = [m is not None and (any(n.type == "TEX_IMAGE" and n.image and "_alpha" in n.image.filepath for n in m.node_tree.nodes) or "leaf" in m.name) for m in me.materials]
            idx = np.empty(len(me.polygons), np.int32)
            me.polygons.foreach_get("material_index", idx)
            start = np.empty(len(me.polygons), np.int32)
            me.polygons.foreach_get("loop_start", start)
            lv = np.empty(len(me.loops), np.int32)
            me.loops.foreach_get("vertex_index", lv)
            co = np.empty(len(me.vertices) * 3, np.float32)
            me.vertices.foreach_get("co", co)
            p = co.reshape(-1, 3)[lv[start[np.array(cut)[np.minimum(idx, len(cut) - 1)]]]]
            step = max(1, len(p) // (60000 if len(obs) < 9 else 12))
            M = np.array(o.matrix_world)
            out.append(p[::step] @ M[:3, :3].T + M[:3, 3])
        return np.concatenate(out)


# ---------------------------------------------------------------- pictures and meshes

def ragged(h, w, seed, ellipse=(1.0, 1.0), soft=0.5):
    """A mask with a leafy, uneven outline (0 or 1)."""
    rng = np.random.default_rng(seed)
    n = np.asarray(Image.fromarray(rng.random((9, 9)).astype(np.float32)).resize((w, h), Image.BICUBIC))
    n = n + 0.6 * np.asarray(Image.fromarray(rng.random((25, 25)).astype(np.float32)).resize((w, h), Image.BICUBIC))
    y, x = np.mgrid[-1:1:h * 1j, -1:1:w * 1j]
    r = np.sqrt((x / ellipse[0]) ** 2 + (y / ellipse[1]) ** 2)
    return (r + soft * (n - 0.8) < 0.86).astype(np.float32)


def clip_poly(poly, n, c):
    """The part of a convex polygon where n . p <= c."""
    out = []
    for i, a in enumerate(poly):
        b = poly[(i + 1) % len(poly)]
        da, db = n[0] * a[0] + n[1] * a[1] - c, n[0] * b[0] + n[1] * b[1] - c
        if da <= 0: out.append(a)
        if da * db < 0:
            t = da / (da - db)
            out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])))
    return out


def hull_card(alpha, sides=6):
    """A convex polygon of at most `sides` corners round the opaque part, in 0..1 picture coordinates (y up)."""
    ys, xs = np.nonzero(alpha > 0.35)
    h, w = alpha.shape
    # half-planes: four box sides and the two diagonals that cut the most off
    p = np.stack([(xs + 0.5) / w, 1 - (ys + 0.5) / h], 1)
    lo, hi = np.maximum(p.min(0) - 0.01, 0), np.minimum(p.max(0) + 0.01, 1)
    poly = [(lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1])]

    def area(q):
        return 0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(q, q[1:] + q[:1]))

    while len(poly) < sides:
        best = None
        for k in range(48):
            a = 2 * math.pi * k / 48
            n = (math.cos(a), math.sin(a))
            q = clip_poly(poly, n, float((p @ np.array(n)).max()) + 0.008)
            if 3 <= len(q) <= sides and (best is None or area(q) < area(best) - 1e-6):
                best = q
        if best is None or area(best) > area(poly) - 0.004:
            break
        poly = best
    return poly


class Tree:
    def __init__(self, name, kind, height, crown, radius):
        """crown: (centre height, half height, radius) as shares of the tree's height."""
        self.name, self.kind, self.height, self.crown, self.radius = name, kind, height, crown, radius
        self.pics = {}                       # key -> RGBA
        self.mesh = {"near": ([], []), "far": ([], []), "shadow": ([], [])}

    def normal(self, p, face, facing=0.5):
        cy, ry, r = self.crown
        n = np.array([p[0] / r ** 2, (p[1] - cy + 0.3 * ry) / ry ** 2, p[2] / r ** 2])
        n = n / max(np.linalg.norm(n), 1e-6) + facing * np.asarray(face)
        return n / max(np.linalg.norm(n), 1e-6)

    def shade(self, p):
        """(light left on the colour, sky visibility) of a point: less inside the crown and low down in it."""
        cy, ry, r = self.crown
        d = math.sqrt((p[0] / r) ** 2 + (p[2] / r) ** 2 + ((p[1] - cy) / ry) ** 2)
        up = np.clip((p[1] - cy + ry) / (2 * ry), 0, 1)
        out = np.clip(d, 0.25, 1.0)
        return 0.60 + 0.20 * out + 0.16 * up, (0.60 + 0.40 * up) * (0.60 + 0.40 * out)

    def poly(self, mesh, pts, uv, key, two=True, facing=0.5, normals=None):
        """A flat convex polygon; pts counter-clockwise seen from its front."""
        V, F = self.mesh[mesh]
        pts = [np.asarray(p, float) for p in pts]
        face = np.zeros(3)
        for i in range(1, len(pts) - 1):
            face += np.cross(pts[i] - pts[0], pts[i + 1] - pts[0])
        face /= max(np.linalg.norm(face), 1e-9)
        for side in (1, -1)[: 2 if two else 1]:
            b = len(V)
            for k, (p, t) in enumerate(zip(pts, uv)):
                n = self.normal(p, face * side, facing) if normals is None else normals[k]
                V.append((*p, *n, key, *t))
            for i in range(1, len(pts) - 1):
                F.append((b, b + i, b + i + 1) if side == 1 else (b, b + i + 1, b + i))

    def card(self, mesh, c, ax, ay, key, two=True, facing=0.5, rect=(0, 0, 1, 1)):
        c, ax, ay = (np.asarray(v, float) for v in (c, ax, ay))
        u0, v0, u1, v1 = rect
        self.poly(mesh, [c - ax - ay, c + ax - ay, c + ax + ay, c - ax + ay], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], key, two, facing)

    def trunk(self, r0, r1, top, key="bark", sides=6, lean=(0, 0)):
        V, F = self.mesh["near"]


        for i in range(2):
            q = []
            for s, y in ((i, 0.0), (i + 1, 0.0), (i + 1, top), (i, top)):
                a, r = 2 * math.pi * s / sides, r0 if y == 0 else r1
                q.append((np.array([math.cos(a) * r + lean[0] * y, y, -math.sin(a) * r + lean[1] * y]), (s % 2 if s < sides else sides % 2, y / top), np.array([math.cos(a), 0, -math.sin(a)])))
            self.poly("near", [p for p, _, _ in q], [t for _, t, _ in q], key, False, normals=[n for _, _, n in q])


def studio_views(st, t, W, H, base, px_side, px_top):
    """The side and top pictures of a tree standing at the origin, W m wide and H m high; the far and shadow meshes."""
    for k in range(2):
        view, up = ((0, 1, 0), (0, 0, 1)) if k == 0 else ((-1, 0, 0), (0, 0, 1))
        t.pics["side%d" % k] = st.shoot((0, 0, base + H / 2), view, up, W, H, px_side)
    t.pics["top"] = st.shoot((0, 0, base + H / 2), (0, 0, -1), (0, 1, 0), W, W, px_top)
    simple_meshes(t, W / H / 2, True)


def simple_meshes(t, w, near):
    """The far and shadow meshes out of the pictures; w is half their width in shares of the tree's height."""
    t.mesh["far"], t.mesh["shadow"] = ([], []), ([], [])
    # (Blender's x, y, z are the game's x, -z, y: side 0 is seen from +z, side 1 from +x)
    for k in range(2):
        key = "side%d" % k
        place = lambda poly: [((2 * u - 1) * w, v, 0) if k == 0 else (0, v, -(2 * u - 1) * w) for u, v in poly]
        poly, box = hull_card(t.pics[key][..., 3], 5), hull_card(t.pics[key][..., 3], 4)
        t.poly("far", place(poly), poly, key, True, 0.8)
        t.poly("shadow", place(box), box, key, False)
        if near and t.kind != "conifer":
            # their lower part is the near mesh's trunk and limbs (whole, they would show from above as crossed boards)
            low = clip_poly(hull_card(t.pics[key][..., 3], 6), (0, 1), t.crown[0] + 0.1 * t.crown[1])
            t.poly("near", place(low), low, key, True, 0.6)
    y = t.crown[0] + 0.15 * t.crown[1]
    poly = hull_card(t.pics["top"][..., 3], 4)
    for mesh in ("far", "shadow"):
        t.poly(mesh, [((2 * u - 1) * w, y, -(2 * v - 1) * w) for u, v in poly], poly, "top", False, 0.4)


def best_shots(cands, count, st, px, seed, ellipse, soft):
    """Of the candidate windows (shoot() arguments), the fullest ones, with ragged outlines."""
    scored = []
    for a in cands:
        small = st.shoot(*a[:5], (48, max(1, 48 * px[1] // px[0])), a[5])
        scored.append((float((small[..., 3] > 0.5).mean()), len(scored), a))
    scored.sort(reverse=True)
    out = []
    for k in range(count):
        a = scored[k][2]
        im = st.shoot(*a[:5], px, a[5]).copy()
        im[..., 3] *= ragged(px[1], px[0], seed + k, ellipse, soft)
        out.append(im)
    return out


def sprays(st, t, H, size, px, count, R, cz, rz, seed):
    """Close-ups of the crown's outside, size m square."""
    cands = []
    for k in range(10):
        a, e = k * 2.39996 + seed, (-0.15, 0.35, 0.1)[k % 3]
        d = np.array([math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e)])
        c = np.array([0, 0, cz]) + d * np.array([R, R, rz]) * 0.72
        cands.append((tuple(c), tuple(-d), (0, 0, 1), size, size, (0.45 * R, 0.4 * size)))
    for k, im in enumerate(best_shots(cands, count, st, px, seed, (1, 1), 0.45)):
        t.pics["spray%d" % k] = im


def strew(t, pts, n, size, count, rng, H, inner=0.3, up=0.35, tilt=0.5):
    """Spray cards over the crown: spread evenly over the real foliage, facing outwards on the whole."""
    P = np.stack([pts[:, 0], pts[:, 2], -pts[:, 1]], 1) / H   # game axes, 1 m tall
    cy, ry, r = t.crown
    rel = (P - [0, cy, 0]) / [r, ry, r]
    d = np.linalg.norm(rel, axis=1)
    P = P[d > inner]
    P = P[rng.permutation(len(P))[:6000]]
    i = int(np.argmax(P[:, 1]))
    chosen, dist = [i], np.linalg.norm(P - P[i], axis=1)
    while len(chosen) < n:
        i = int(np.argmax(dist))
        chosen.append(i)
        dist = np.minimum(dist, np.linalg.norm(P - P[i], axis=1))
    for k, i in enumerate(chosen):
        # (the middle of the foliage round there, a little inside its outermost leaf)
        q = P[np.linalg.norm(P - P[i], axis=1) < 0.5 * size / H].mean(0)
        o = (q - [0, cy, 0]) / [r, ry, r]
        o = o / max(np.linalg.norm(o), 1e-6) + rng.normal(0, tilt, 3) + [0, up, 0]
        if r < 0.15: o[1] = np.clip(o[1], -0.2, 0.3)   # (a column's cards stand up, or its tip comes apart into plates)
        o /= np.linalg.norm(o)
        ax = np.cross([0, 1, 0], o)
        ax /= max(np.linalg.norm(ax), 1e-6)
        ay = np.cross(o, ax)
        a, s = rng.uniform(-0.5, 0.5), 0.5 * size / H * rng.uniform(0.85, 1.2)
        bx, by = ax * math.cos(a) + ay * math.sin(a), ay * math.cos(a) - ax * math.sin(a)
        flip = (1, 0, 0, 1) if rng.random() < 0.5 else (0, 0, 1, 1)
        if flip[0]:  # mirrored picture
            t.poly("near", [q - bx * s - by * s, q + bx * s - by * s, q + bx * s + by * s, q - bx * s + by * s], [(1, 0), (0, 0), (0, 1), (1, 1)], "spray%d" % (k % count), True, 0.45)
        else:
            t.card("near", q, bx * s, by * s, "spray%d" % (k % count), True, 0.45)


def boughs(st, t, H, prof, levels, around, px, count, z0, z1, thick, rng, droop, seed):
    """A conifer's branches: pictures of thin slices of the tree from the trunk outwards, hung round it level by level.
    prof(share of height) is the crown's radius in shares of the height."""
    asp = px[1] / px[0]
    cands = []
    for k in range(18):
        a = k * 2.39996
        z = z0 + (z1 - z0) * ((k * 0.618) % 1.0) * 0.8
        R = prof(z) * H * 1.08
        r = np.array([math.cos(a), math.sin(a), 0])
        cands.append((tuple(r * R / 2 + [0, 0, z * H]), (-math.sin(a) * -1, math.cos(a) * -1 * -1, 0), (0, 0, 1), R, R * asp, (thick, thick)))
    for k, im in enumerate(best_shots(cands, count, st, px, seed, (1.25, 1.0), 0.35)):
        t.pics["bough%d" % k] = im
    n = 0
    for l in range(levels):
        f = (l + 0.5) / levels
        z = z0 + (z1 - z0) * f
        m = max(3, round(around * (1 - 0.45 * f)))
        for j in range(m):
            a = 2 * math.pi * (j + 0.5 * (l % 2) + rng.uniform(-0.22, 0.22)) / m
            y = z + rng.uniform(-0.5, 0.5) * (z1 - z0) / levels
            R = max(prof(min(y, z1)), 0.02) * rng.uniform(0.85, 1.12)
            dr = droop * rng.uniform(0.6, 1.4) * (1.1 - 0.9 * f)
            out = np.array([math.cos(a) * math.cos(dr), -math.sin(dr), -math.sin(a) * math.cos(dr)])
            side = np.array([math.sin(a), 0, math.cos(a)])
            # rolled about the branch, so that it shows from above as well as from the side
            roll = (rng.uniform(0.3, 0.7) if n % 3 == 0 else rng.uniform(0.9, 1.3)) * (1 if (j + l) % 2 else -1)
            v = np.cross(side, out)
            if v[1] < 0: v = -v
            v = v * math.cos(roll) + side * math.sin(roll)
            t.card("near", np.array([0, y, 0]) + out * R / 2, out * R / 2, v * R * asp * 0.5 * 1.25, "bough%d" % (n % count), True, 0.45)
            n += 1


# ---------------------------------------------------------------- the trees

def lobed(st, leaves, H, trunk_h, R, n_lobes, lobe, leaf_scale, per_lobe, seed, bark, shape, girth):
    """A broadleaved tree: limbs out to rounded masses of foliage, each a shell of scanned leaf sprigs.
    shape(share of the crown's height) is the crown's radius in shares of R."""
    from mathutils import Matrix, Vector
    rng = np.random.default_rng(seed)
    objs, centres = [], []
    for k in range(n_lobes):
        f = ((k + 0.5) / n_lobes) ** 0.85
        a = k * 2.39996 + rng.uniform(-0.4, 0.4)
        r = shape(f) * R
        size = min(lobe, 0.8 * r) * rng.uniform(0.8, 1.2)   # (small ones where the crown is narrow: the top)
        q = max(r - size * rng.uniform(0.75, 1.1), 0) * (1 if k % 4 else 0.35)
        centres.append((np.array([math.cos(a) * q, math.sin(a) * q, trunk_h + lobe * 0.6 + f * (H - trunk_h - lobe * 0.6 - 0.8 * size)]), size))
    def limb(a, b, r0, r1, bend):
        ax = np.linspace(0, 1, 6)
        path = [a + (b - a) * s + np.array([0, 0, bend]) * math.sin(math.pi * s) for s in ax]
        V, F = [], []
        d = Vector(b - a).normalized()
        u = d.orthogonal().normalized()
        w = d.cross(u)
        for s, p in zip(ax, path):
            for i in range(7):
                g = 2 * math.pi * i / 7
                V.append(Vector(p) + (u * math.cos(g) + w * math.sin(g)) * (r0 + (r1 - r0) * s))
        for s in range(5):
            for i in range(7):
                F.append((s * 7 + i, s * 7 + (i + 1) % 7, s * 7 + 7 + (i + 1) % 7, s * 7 + 7 + i))
        st.mesh("limb", V, F, bark)
    r0 = girth * H
    limb(np.zeros(3), np.array([0, 0, H * 0.72]), r0, r0 * 0.25, 0)
    for c, s in centres:
        zf = np.clip(c[2] - 0.55 * math.hypot(c[0], c[1]) - 0.1 * H, trunk_h * 0.9, H * 0.65)
        limb(np.array([0, 0, zf]), c, r0 * 0.42, r0 * 0.1, -0.02 * H)
        for _ in range(max(12, round(per_lobe * (s / lobe) ** 2))):
            d = rng.normal(size=3)
            d /= np.linalg.norm(d)
            p = c + d * s * np.array([1, 1, 0.78]) * rng.uniform(0.55, 1.0) ** 0.6
            if p[2] < trunk_h * 0.8: continue
            o = st.bpy.data.objects.new("leaf", leaves[int(rng.integers(len(leaves)))].data)
            nrm = Vector(d * 0.8 + rng.normal(0, 0.45, 3) + np.array([0, 0, 0.5]))
            M = nrm.to_track_quat("Z", "Y").to_matrix().to_4x4() @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(leaf_scale * rng.uniform(0.75, 1.3), 4)
            M.translation = Vector(p)
            o.matrix_world = M
            st.scene.collection.objects.link(o)
            objs.append(o)
    return objs


def palm(st, H, seed):
    """A tall feather palm, made up from scratch. Returns the drawing of one frond, stretched flat along x."""
    rng = np.random.default_rng(seed)
    green = st.plain("palm_leaf", (0.055, 0.095, 0.022), (0.10, 0.13, 0.035), 0.55, 0.5)
    dry = st.plain("palm_leaf_dry", (0.12, 0.092, 0.046), (0.17, 0.13, 0.065), 0.5, 0.5)
    bark = st.plain("palm_trunk", (0.13, 0.115, 0.095), (0.27, 0.235, 0.19), 0.4, 0.4)
    LEN = 4.1

    def frond(place, mat):
        V, F = [], []
        def add(q):
            b = len(V)
            V.extend(place(*p) for p in q)
            F.append(tuple(range(b, b + len(q))))
        for s in range(14):
            a, b = s / 14, (s + 1) / 14
            for u, v in ((-1, 0), (0, 1)): add([(a * LEN, 0.035 * u * (1 - a), 0.02), (b * LEN, 0.035 * u * (1 - b), 0.02), (b * LEN, 0.035 * v * (1 - b), 0.02), (a * LEN, 0.035 * v * (1 - a), 0.02)])
        for s in range(52):
            x = LEN * (0.13 + 0.86 * s / 51)
            l = 0.75 * math.sin(math.pi * min(1, 0.22 + 0.80 * s / 51)) ** 0.7 + 0.05
            for sd in (-1, 1):
                l2, sw = l * rng.uniform(0.85, 1.1), 0.55 + 0.5 * s / 51
                dx, dy = math.sin(sw), math.cos(sw)
                w = 0.034
                pts = [(x - w, 0, 0), (x + w, 0, 0), (x + dx * l2 * 0.6 + w * 0.8, sd * dy * l2 * 0.6, -0.12 * l2), (x + dx * l2, sd * dy * l2, -0.38 * l2), (x + dx * l2 * 0.6 - w * 0.8, sd * dy * l2 * 0.6, -0.12 * l2)]
                add(pts if sd > 0 else pts[::-1])
        return st.mesh("frond", V, F, mat)
    one = frond(lambda x, y, z: (x, y, z), green)
    flat = st.shoot((LEN / 2, 0, 0), (0, 0, -1), (0, 1, 0), LEN, LEN / 2.5, (512, 200))
    st.bpy.data.objects.remove(one)
    V, F = [], []
    for s in range(60):   # ringed, slightly swelling at the foot
        z = (H - 2.4) * s / 59
        r = 0.2 + 0.12 * math.exp(-z * 1.4) + 0.018 * (s % 2)
        for i in range(10): V.append((math.cos(i * 0.628) * r, math.sin(i * 0.628) * r, z))
        if s: F += [((s - 1) * 10 + i, (s - 1) * 10 + (i + 1) % 10, s * 10 + (i + 1) % 10, s * 10 + i) for i in range(10)]
    st.mesh("trunk", V, F, bark)
    curves = []
    for k in range(26):
        a, e = k * 2.39996, 1.25 - 1.75 * ((k + 0.5) / 26) + rng.uniform(-0.1, 0.1)   # from upright to hanging
        curves.append((a, e, k >= 24))
        def place(x, y, z, a=a, e=e):
            # bends down along its length
            n, px, pz, g = 8, 0.0, 0.0, e
            for i in range(n):
                d = x / n
                px += math.cos(g) * d
                pz += math.sin(g) * d
                g -= 1.15 / n * (x / LEN) * 1.3
            nx, nz = -math.sin(g), math.cos(g)
            fold = z - 0.25 * abs(y)
            px, pz = px + nx * fold, pz + nz * fold
            return (math.cos(a) * px - math.sin(a) * y, math.sin(a) * px + math.cos(a) * y, H - 2.4 + pz)
        curves[-1] += (place,)
        frond(place, dry if k >= 24 else green)
    return flat, curves, LEN


def species(cache, work):
    """Bakes every species; yields Tree objects."""
    fresh = lambda: Studio(cache, work)
    LEAF = ["tree_small_02_leaves_%s_LOD0" % c for c in "abcd"]

    def flat_all(st, obs, target, ao, dist):
        for m in {m.name: m for o in obs for m in o.data.materials if m}.values():
            cut = any(n.type == "TEX_IMAGE" and n.image and "_alpha" in n.image.filepath for n in m.node_tree.nodes)
            st.flat(m, ao, dist, target if cut else None)

    def broad(name, H, trunk_h, R, lobes, lobe, leaf, per, colour, height, shape, seed, cards, spray, side=(320, 320), kind="tree", girth=0.018):
        st = fresh()
        rng = np.random.default_rng(seed)
        leaves = st.load("tree_small_02", LEAF, link=False)
        flat_all(st, leaves, colour, 0.72, 0.09 * H)
        bark = st.plain("bark", (0.055, 0.045, 0.034), (0.10, 0.084, 0.064), 0.5, 0.05 * H)
        obs = lobed(st, leaves, H, trunk_h, R, lobes, lobe, leaf, per, seed, bark, shape, girth)
        P = st.leaf_points(obs)
        lo, hi = np.percentile(P[:, 2], 0.5), P[:, 2].max() * 1.005
        W = 2.04 * np.abs(P[:, :2]).max()
        t = Tree(name, kind, height, ((lo + hi) / 2 / hi, (hi - lo) / 2 / hi, np.percentile(np.hypot(P[:, 0], P[:, 1]), 97) / hi), W / 2 / hi)
        studio_views(st, t, W, hi, 0, side, (128, 128))
        sprays(st, t, hi, spray, (256, 256), 2, t.crown[2] * hi, (lo + hi) / 2, (hi - lo) / 2, seed)
        if trunk_h > 0.05 * H:
            t.pics["bark"] = st.shoot((0, 0, trunk_h * 0.55), (0, 1, 0), (0, 0, 1), 1.3 * girth * H, trunk_h * 0.9, (32, 128))
            t.pics["bark"][..., 3] = 1
            t.trunk(1.1 * girth, 0.7 * girth, trunk_h / hi * 1.15)
        strew(t, P, cards, spray, 2, rng, hi)
        return t

    def scan(name, model, objs, H, colour, height, seed, cards, spray, side, kind="tree", turn=0.0, squash=1.0):
        """A scanned tree as it is; its objects are laid over each other, the later ones turned."""
        st = fresh()
        rng = np.random.default_rng(seed)
        obs = st.load(model, objs)
        flat_all(st, obs, colour, 0.65, 0.05 * H)
        for k, o in enumerate(obs):
            o.rotation_euler[2] = turn * k
            o.scale = (1, 1, 1 - 0.13 * k)   # (one leader, not two)
        P = st.leaf_points(obs)
        lo, hi = np.percentile(P[:, 2], [0.5, 99.95])
        c = (np.percentile(P[:, :2], 1, axis=0) + np.percentile(P[:, :2], 99, axis=0)) / 2 if kind != "conifer" else np.zeros(2)
        for o in obs: o.location = (-c[0], -c[1], 0)
        P[:, :2] -= c
        W = 2.04 * np.percentile(np.abs(P[:, :2]), 99.9)
        t = Tree(name, kind, height, ((lo + hi) / 2 / hi, (hi - lo) / 2 / hi, np.percentile(np.hypot(P[:, 0], P[:, 1]), 97) / hi), W / 2 / hi)
        st.bpy.context.view_layer.update()
        studio_views(st, t, W, hi, 0, side, (128, 128))
        if kind != "conifer":
            sprays(st, t, hi, spray, (256, 256), 2, t.crown[2] * hi, (lo + hi) / 2, (hi - lo) / 2, seed)
            strew(t, P, cards, spray, 2, rng, hi, inner=0.35)
            return t
        # the crown's outline: radius by height
        z = P[:, 2] / hi
        r = np.hypot(P[:, 0], P[:, 1]) / hi
        zs = np.linspace(z.min(), 1, 13)
        rad = [np.percentile(r[(z >= a) & (z <= b)], 93) if ((z >= a) & (z <= b)).sum() > 20 else 0.02 for a, b in zip(zs[:-1], zs[1:])]
        prof = lambda y: float(np.interp(y, (zs[:-1] + zs[1:]) / 2, rad))
        levels, around, thick, droop = cards
        boughs(st, t, hi, prof, levels, around, (256, 128), 3, lo / hi + 0.02, 0.965, thick, rng, droop, seed)
        t.pics["bark"] = st.shoot((0, 0, 0.08 * hi), (0, 1, 0), (0, 0, 1), 0.007 * hi, 0.09 * hi, (32, 128))
        t.pics["bark"][..., 3] = 1
        t.trunk(0.0115, 0.004, 0.8, sides=5)
        return t

    ball = lambda f: math.sin(math.pi * min(1, 0.22 + 0.72 * f)) ** 0.6
    egg = lambda f: math.sin(math.pi * min(1, 0.30 + 0.66 * f)) ** 0.75
    column = lambda f: math.sin(math.pi * min(1, 0.25 + 0.72 * f)) ** 0.8
    flame = lambda f: (1 - f) ** 0.55 * min(1, 0.55 + 2.2 * f)
    make = {
        "oak": lambda: broad("oak", 17, 3.4, 8.6, 34, 2.7, 2.7, 210, (0.080, 0.104, 0.024), (13, 20), ball, 3, 112, 3.9, (384, 352)),
        "lime": lambda: broad("lime", 21, 3.6, 6.6, 34, 2.4, 2.5, 200, (0.098, 0.130, 0.028), (15, 24), egg, 8, 108, 3.6, (256, 384), girth=0.015),
        "poplar": lambda: broad("poplar", 25, 1.6, 2.5, 26, 1.75, 2.0, 170, (0.082, 0.118, 0.036), (18, 28), column, 12, 84, 2.8, (128, 512), girth=0.010),
        "cypress": lambda: broad("cypress", 15, 0.7, 1.25, 30, 0.85, 0.95, 210, (0.034, 0.050, 0.020), (9, 16), flame, 17, 72, 1.7, (96, 480), girth=0.007),
        "spruce": lambda: scan("spruce", "fir_sapling_medium", ["fir_sapling_medium_a_LOD0", "fir_sapling_medium_a_LOD0"], 8.8, (0.052, 0.072, 0.022), (8, 14), 21,
                               (16, 9, 0.45, 0.25), 0, (256, 480), "conifer", 1.9),
        "fir": lambda: scan("fir", "fir_tree_01", ["fir_tree_01_a_LOD1"], 18.9, (0.056, 0.074, 0.022), (16, 25), 22, (17, 9, 0.7, 0.2), 0, (192, 480), "conifer"),
        "pine": lambda: scan("pine", "pine_tree_01", ["pine_tree_01_a_LOD0"], 20.4, (0.064, 0.082, 0.028), (15, 24), 23, (14, 9, 0.8, -0.1), 0, (224, 480), "conifer"),
        "raintree": lambda: scan("raintree", "jacaranda_tree", ["jacaranda_tree_LOD1"], 19.5, (0.076, 0.118, 0.028), (12, 19), 24, 112, 4.6, (448, 352)),
        "holmoak": lambda: scan("holmoak", "island_tree_02", ["island_tree_02_LOD1"], 3.4, (0.064, 0.078, 0.034), (6, 10), 25, 64, 1.05, (352, 288)),
        "laurel": lambda: broad("laurel", 2.4, 0.05, 1.5, 11, 0.62, 0.85, 120, (0.070, 0.098, 0.026), (1.0, 2.6), ball, 26, 34, 1.15, (224, 176), "bush"),
        "scrub": lambda: scan("scrub", "searsia_burchellii", ["searsia_burchellii_large_LOD0", "searsia_burchellii_medium_LOD0"], 3.2, (0.090, 0.092, 0.044), (1.3, 3.0), 27, 34, 1.3, (256, 176), "bush", 1.3),
    }
    for name, f in make.items():
        yield name, f
    yield "palm", lambda: make_palm(fresh())
    yield "hedge", lambda: make_hedge(fresh(), flat_all, LEAF)


def make_palm(st):
    H = 11.0
    flat, curves, LEN = palm(st, H, 31)
    t = Tree("palm", "tree", (9, 16), ((H - 2.2) / H, 2.6 / H, 3.6 / H), 0.35)
    studio_views(st, t, 8.4, H + 1.0, 0, (256, 384), (160, 160))
    # (the two crossed pictures would show through the feathered crown up close)
    t.mesh["near"] = ([], [])
    T = H + 1.0
    t.crown = ((H - 2.6) / T, 2.8 / T, 3.6 / T)
    t.pics["frond"] = flat
    t.pics["bark"] = st.shoot((0, 0, 3.0), (0, 1, 0), (0, 0, 1), 0.36, 4.0, (32, 256))
    t.pics["bark"][..., 3] = 1
    t.trunk(0.024, 0.0175, (H - 2.2) / T, sides=7)
    half = LEN / 2.5 / 2
    for a, e, dry, place in curves:
        for s in range(4):
            for sd in (-1, 1):
                q = []
                for x, y in ((s, 0), (s + 1, 0), (s + 1, 1), (s, 1)):
                    p = place(x / 4 * LEN, sd * y * half, 0)
                    q.append((np.array([p[0], p[2], -p[1]]) / T, (x / 4, 0.5 + 0.5 * sd * y)))
                if sd < 0: q = q[::-1]
                t.poly("near", [p for p, _ in q], [u for _, u in q], "frond", True, 0.8)
    return t


def make_hedge(st, flat_all, LEAF):
    """A clipped hedge, 4 m of it, 2 m high: a box of leaves whose sides are pictures."""
    from mathutils import Matrix, Vector
    rng = np.random.default_rng(33)
    leaves = st.load("tree_small_02", LEAF, link=False)
    flat_all(st, leaves, (0.066, 0.094, 0.024), 0.7, 0.3)
    st.mesh("core", [(x, y, z) for x in (-2.3, 2.3) for y in (-0.42, 0.42) for z in (0, 1.8)], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (1, 5, 7, 3)], st.plain("core", (0.006, 0.009, 0.003), (0.012, 0.017, 0.006), 0, 1))
    for _ in range(5200):
        p = np.array([rng.uniform(-2.5, 2.5), rng.uniform(-0.55, 0.55), rng.uniform(0, 1.92)])
        side = int(rng.integers(3))
        d = np.zeros(3)
        if side < 2: p[1] = (0.5 + rng.uniform(-0.1, 0.03)) * (1 if side else -1); d[1] = math.copysign(1, p[1])
        else: p[2] = 1.9 + rng.uniform(-0.08, 0.05); d[2] = 1
        o = st.bpy.data.objects.new("leaf", leaves[int(rng.integers(4))].data)
        M = Vector(d + rng.normal(0, 0.45, 3)).to_track_quat("Z", "Y").to_matrix().to_4x4() @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(rng.uniform(0.6, 0.95), 4)
        M.translation = Vector(p)
        o.matrix_world = M
        st.scene.collection.objects.link(o)
    t = Tree("hedge", "hedge", (1.6, 2.1), (0.45, 0.6, 1.2), 1.0)
    t.pics["side0"] = st.shoot((0, 0, 1.0), (0, 1, 0), (0, 0, 1), 4.0, 2.0, (256, 128))
    t.pics["top"] = st.shoot((0, 0, 1.0), (0, 0, -1), (0, 1, 0), 4.0, 1.1, (256, 72))
    w, d = 1.0, 0.27
    for mesh in ("near", "far", "shadow"):
        for dd, y in ((d, 0), (-d, 0)) + (((d * 0.8, 0.02),) if mesh == "near" else ()):
            q = [(-w, y, dd), (w, y, dd), (w, 1 + y, dd), (-w, 1 + y, dd)]
            uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
            if dd < 0: q, uv = [q[1], q[0], q[3], q[2]], uv
            t.poly(mesh, q, uv, "side0", False, 0, normals=[np.array([0, 0.35, math.copysign(0.94, dd)])] * 4)
        for sx in (-w * 0.98, w * 0.98):
            q = [(sx, 0, d), (sx, 0, -d), (sx, 1, -d), (sx, 1, d)]
            if sx < 0: q = [q[1], q[0], q[3], q[2]]
            t.poly(mesh, q, [(0, 0), (0.27, 0), (0.27, 1), (0, 1)], "side0", False, 0, normals=[np.array([math.copysign(0.94, sx), 0.35, 0])] * 4)
        t.poly(mesh, [(-w, 0.955, d), (w, 0.955, d), (w, 0.955, -d), (-w, 0.955, -d)], [(0, 0), (1, 0), (1, 1), (0, 1)], "top", False, 0, normals=[np.array([0, 1, 0])] * 4)
    # sunk 5 cm so that nothing floats on a slope
    return t


# ---------------------------------------------------------------- cards that turn to the camera

# Seen from any side a crown is a heap of soft lumps, never a plate on edge: every card but the trunk's is turned
# to the camera by the viewer's vertex shader (kPbrInstVS), told by four extra numbers per vertex, "tx ty tz how":
#   2  a lump: x, y, z is its middle, (tx, ty) the corner's offset across and up the screen
#   3  upright: x, y, z is a spot on the trunk's axis, tx the offset across; it leans back a little seen from above
#   4  a branch: x, y, z lies on its axis, (tx, ty, tz) is the axis times half its width, on the + side; 5: the - side
#   0  as it stands
def composite(stamps, px):
    """Pictures laid over each other, the later on top: (RGBA, centre x, y in 0..1, size, turn, brightness, mirrored)."""
    out = np.zeros((px, px, 4), np.float32)
    for im, cx, cy, size, turn, light, mirrored in stamps:
        a = bleed(im).copy()
        if mirrored: a = a[:, ::-1]
        a[..., :3] *= light
        w = max(4, round(size * px))
        h = max(4, round(w * a.shape[0] / a.shape[1]))
        s = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8), "RGBA").resize((w, h), Image.LANCZOS).rotate(math.degrees(turn), Image.BICUBIC, expand=True)
        s = np.asarray(s, np.float32) / 255
        x, y = round(cx * px - s.shape[1] / 2), round((1 - cy) * px - s.shape[0] / 2)
        x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + s.shape[1], px), min(y + s.shape[0], px)
        if x1 <= x0 or y1 <= y0: continue
        q = s[y0 - y:y1 - y, x0 - x:x1 - x]
        al = q[..., 3:]
        t = out[y0:y1, x0:x1]
        t[..., :3] = q[..., :3] * al + t[..., :3] * (1 - al)
        t[..., 3:] = al + t[..., 3:] * (1 - al)
    out[..., :3] /= np.maximum(out[..., 3:], 1e-4)
    return out


def lump(t, seed, px):
    """A rounded mass of the tree's foliage: many small sprays, the deep and low ones in shade, the top ones lit."""
    rng = np.random.default_rng(seed)
    stamps = []
    if t.kind == "conifer":
        # branches that fan out and down from the stem, tier over tier, the upper ones on top
        for l in range(6):
            y = 0.36 + 0.48 * l / 5
            for j in range(7):
                a = math.radians(-168 + 156 * (j + rng.uniform(0.1, 0.9)) / 7)
                size = rng.uniform(0.32, 0.44) * (1.0 - 0.35 * l / 5)
                im = t.pics["bough%d" % rng.integers(3)]
                left = math.cos(a) < 0
                turn = a + math.pi if left else a
                c = np.array([0.5 + math.cos(a) * size * 0.42, y + math.sin(a) * size * 0.22])
                stamps.append((im, c[0], c[1], size, turn * 0.6 if not left else (turn if turn < math.pi else turn - 2 * math.pi) * 0.6, 0.62 + 0.40 * l / 5 + 0.22 * abs(math.sin(a)) * rng.uniform(0, 1), left))
        return composite(stamps, px)
    n = 46
    for k in range(n):
        layer = k / n                              # 0 deep inside .. 1 nearest
        r, a = (0.33 - 0.10 * layer) * math.sqrt(rng.random()) ** (0.5 + 0.8 * layer), rng.uniform(0, 2 * math.pi)
        x, y = 0.5 + r * math.cos(a), 0.5 + 0.92 * r * math.sin(a) + 0.03 * layer
        light = (0.58 + 0.34 * layer) * (1.0 + 0.60 * (y - 0.5)) * rng.uniform(0.86, 1.14)
        stamps.append((t.pics["spray%d" % (k % 2)], x, y, rng.uniform(0.20, 0.31), rng.uniform(0, 6.28), light * 1.12, k % 3 == 0))
    # a loose fringe behind them, so that a lump has no smooth edge
    for k in range(30):
        a = 2 * math.pi * (k + rng.uniform(-0.4, 0.4)) / 30
        r = rng.uniform(0.30, 0.42)
        y = 0.5 + r * math.sin(a)
        stamps.insert(0, (t.pics["spray%d" % (k % 2)], 0.5 + r * math.cos(a), y, rng.uniform(0.10, 0.19), rng.uniform(0, 6.28), (0.80 + 0.45 * (y - 0.5)) * rng.uniform(0.85, 1.15), k % 3 == 0))
    return composite(stamps, px)


def hull_points(t, n, seed, inset, inner, low=0.0):
    """n points spread evenly through the crown as its side and top pictures outline it, `inset` inside the outline."""
    rng = np.random.default_rng(seed)
    w, (cy, ry, r) = t.radius, t.crown
    def solid(im, cut):  # the crown's outline without its small holes
        a = Image.fromarray((im[..., 3] * 255).astype(np.uint8)).resize((64, 64), Image.BOX).filter(ImageFilter.GaussianBlur(1.6))
        return np.asarray(a) > cut
    s0, s1, top = solid(t.side0, 90), solid(t.side1, 90), solid(t.top, 80)
    P = np.stack([rng.uniform(-w, w, 90000), rng.uniform(0, 1, 90000), rng.uniform(-w, w, 90000)], 1)
    ok = P[:, 1] > cy - ry + low * 2 * ry
    k = 1 + inset
    for im, u, v in ((s0, P[:, 0] / w, P[:, 1]), (s1, -P[:, 2] / w, P[:, 1]), (top, P[:, 0] / w, 0.5 - P[:, 2] / w / 2)):
        for grow in (1.0, k):
            uu = np.clip((u * grow * 0.5 + 0.5) * 64, 0, 63).astype(int)
            vv = v if im is not top else (v - 0.5) * grow + 0.5
            vv = vv if im is top else np.clip((vv - cy) * grow + cy, 0, 1)
            ok &= im[np.clip((1 - vv) * 64, 0, 63).astype(int), uu]
    P = P[ok]
    d = np.linalg.norm((P - [0, cy, 0]) / [r, ry, r], axis=1)
    if (d > inner).sum() > 5 * n: P = P[d > inner]
    P = P[rng.permutation(len(P))[:5000]]
    chosen, dist = [], np.full(len(P), 1e9)
    i = 0
    for _ in range(n):
        chosen.append(P[i])
        dist = np.minimum(dist, np.linalg.norm(P - P[i], axis=1))
        i = int(np.argmax(dist))
    return np.array(chosen)


def facing_meshes(t, seed):
    """Remakes the meshes with cards that face the camera, from the tree's pictures and its first near mesh."""
    rng = np.random.default_rng(seed)
    cy, ry, r = t.crown
    w = t.radius
    t.side0, t.side1, t.top = t.pics["side0"], t.pics["side1"], t.pics["top"]
    V0, F0 = t.mesh["near"]
    old = [V0[i:i + 4] for i in range(0, len(V0), 4)] if t.kind != "conifer" and t.name != "palm" else None
    t.mesh = {"near": ([], []), "far": ([], []), "shadow": ([], [])}

    def quad(mesh, pts, uv, key, ext, normal, light):
        V, F = t.mesh[mesh]
        b = len(V)
        for p, q, e in zip(pts, uv, ext): V.append((*p, *normal, key, *q, *e, light))
        for i in range(1, len(pts) - 1): F.append((b, b + i, b + i + 1))

    def out(p):
        n = np.array([p[0] / r ** 2, (p[1] - cy + 0.35 * ry) / ry ** 2, p[2] / r ** 2])
        return n / max(np.linalg.norm(n), 1e-6)

    def puff(mesh, c, half, key, roll, tall=1.0):
        q, uv = [], [(0, 0), (1, 0), (1, 1), (0, 1)]
        if rng.random() < 0.5: uv = [(1, 0), (0, 0), (0, 1), (1, 1)]
        for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            q.append(((x * math.cos(roll) - y * math.sin(roll)) * half, (x * math.sin(roll) + y * math.cos(roll)) * half * tall, 0, 2))
        quad(mesh, [c] * 4, uv, key, q, out(c), rng.uniform(0.88, 1.12))

    def upright(mesh, poly, key, light):
        quad(mesh, [(0, v, 0) for _, v in poly], poly, key, [((2 * u - 1) * w, 0, 0, 3) for u, v in poly], (0, 1, 0), light)

    def bark():
        n, m = t.mesh["near"]
        for i in range(0, len(V0), 4):
            q = V0[i:i + 4]
            if q[0][6] != "bark": continue
            quad("near", [v[:3] for v in q], [v[7:9] for v in q], "bark", [(0, 0, 0, 0)] * 4, q[0][3:6], 1.0)
            for k in range(4): n[-4 + k] = (*q[k][:9], 0, 0, 0, 0, 1.0)

    box = lambda im, lo, hi: [(max(np.nonzero(im[..., 3].max(0) > 0.35)[0][0] / im.shape[1] - 0.01, 0), lo), (min(np.nonzero(im[..., 3].max(0) > 0.35)[0][-1] / im.shape[1] + 0.01, 1), lo),
                              (min(np.nonzero(im[..., 3].max(0) > 0.35)[0][-1] / im.shape[1] + 0.01, 1), hi), (max(np.nonzero(im[..., 3].max(0) > 0.35)[0][0] / im.shape[1] - 0.01, 0), hi)]
    def stack():
        # lumps that go round the stem, as wide as the crown is there: for conifers and columns
        rows = (t.side0[..., 3] > 0.4).sum(1)[::-1] / t.side0.shape[1] * w
        for k in range(6):
            y = cy - ry + 2 * ry * (0.06, 0.20, 0.34, 0.48, 0.61, 0.73)[k]
            rad = float(np.interp(y, np.linspace(0, 1, len(rows)), rows))
            a = k * 2.39996
            puff("far", np.array([math.cos(a) * rad * 0.32, y, math.sin(a) * rad * 0.32]), max(rad, 0.02) * (0.88 if t.kind == "conifer" else 1.1), "lump0", rng.uniform(-0.12, 0.12), 1.15 if t.kind == "conifer" else 1.5)

    if t.name == "palm":
        for i in range(0, len(V0), 4):   # the fronds as they are, but one face each (the viewer shows both sides)
            q = V0[i:i + 4]
            if q[0][6] == "frond" and (i // 4) % 2 == 0 and (i // 64) % 3 != 1:   # 16 quads a frond; two fronds in three
                quad("near", [v[:3] for v in q], [v[7:9] for v in q], "frond", [(0, 0, 0, 0)] * 4, q[0][3:6], 1.0)
                for k in range(4): t.mesh["near"][0][-4 + k] = (*q[k][:9], 0, 0, 0, 0, 1.0)
        bark_faces = [V0[i:i + 4] for i in range(0, len(V0), 4) if V0[i][6] == "bark"]
        for q in bark_faces:
            quad("near", [v[:3] for v in q], [v[7:9] for v in q], "bark", [(0, 0, 0, 0)] * 4, q[0][3:6], 1.0)
            for k in range(4): t.mesh["near"][0][-4 + k] = (*q[k][:9], 0, 0, 0, 0, 1.0)
        upright("far", box(t.side0, 0, 1), "side0", 1.0)
        y0 = cy + 0.15 * ry
        for k in range(6):
            a = k * math.pi / 3 + 0.3
            d, s = np.array([math.cos(a), 0, math.sin(a)]), np.array([math.sin(a), 0, -math.cos(a)]) * 0.075
            foot, tip = np.array([0, y0 + 0.02, 0]), d * 0.31 + [0, y0 - (0.02, 0.09)[k % 2], 0]
            quad("far", [foot - s, tip - s, tip + s, foot + s], [(0, 0), (1, 0), (1, 1), (0, 1)], "frond", [(0, 0, 0, 0)] * 4, (0.25 * d[0], 0.95, 0.25 * d[2]), 1.0)
    elif t.kind == "conifer":
        t.pics["lump0"] = lump(t, seed, 224)
        bark_n = 0
        for i in range(0, len(V0), 4):
            q = V0[i:i + 4]
            if q[0][6] == "bark":
                quad("near", [v[:3] for v in q], [v[7:9] for v in q], "bark", [(0, 0, 0, 0)] * 4, q[0][3:6], 1.0)
                for k in range(4): t.mesh["near"][0][-4 + k] = (*q[k][:9], 0, 0, 0, 0, 1.0)
                bark_n += 1
            elif ((i // 4) - bark_n) % 2 == 0:   # (the front face of each branch)
                p = [np.array(v[:3]) for v in q]
                a, b = (p[0] + p[3]) / 2, (p[1] + p[2]) / 2
                ax = (b - a) / np.linalg.norm(b - a) * np.linalg.norm(p[3] - p[0]) / 2
                n = out((a + 2 * b) / 3)
                quad("near", [a, b, b, a], [v[7:9] for v in q], q[0][6], [(*ax, 5), (*ax, 5), (*ax, 4), (*ax, 4)], n, rng.uniform(0.86, 1.12))
        upright("far", box(t.side0, 0, 1), "side0", 0.9)
        stack()
    else:
        for k in range(2): t.pics["lump%d" % k] = lump(t, seed + 7 * k, 224)
        cards = [q for q in old if q[0][6].startswith("spray")]
        size = float(np.median([np.linalg.norm(np.array(q[1][:3]) - q[0][:3]) for q in cards])) if cards else 0.25
        bark()
        if t.kind != "bush": upright("near", clip_poly(box(t.side0, 0, 1), (0, 1), cy + 0.2 * ry), "side0", 0.8)
        n = len(cards) // 2
        n = min(150, round(n * 1.35)) if t.kind != "bush" else n
        for k, c in enumerate(hull_points(t, n, seed, 0.16, 0.42)):
            if k % 5 < 2: puff("near", c * [0.94, 1, 0.94], 0.5 * size * rng.uniform(0.95, 1.3), "lump%d" % (k % 2), rng.uniform(-0.5, 0.5))
            else: puff("near", c, 0.5 * size * 0.86 * rng.uniform(0.75, 1.2), "spray%d" % (k % 2), rng.uniform(-3.1, 3.1))
        upright("far", box(t.side0, 0, 1), "side0", 0.86)
        half = 0.64 * min(r, ry)
        if ry > 1.8 * r: stack()
        else:
            for k, c in enumerate(hull_points(t, 6, seed + 1, 0.45, 0.35)):
                puff("far", c, half * rng.uniform(0.86, 1.14), "lump%d" % (k % 2), rng.uniform(-0.4, 0.4))
    # the shadow: two crossed pictures and a lid
    for k in range(2):
        b = box(t.side0, 0, 1)
        quad("shadow", [((2 * u - 1) * w, v, 0) if k == 0 else (0, v, -(2 * u - 1) * w) for u, v in b], b, "side0", [(0, 0, 0, 0)] * 4, (0, 1, 0), 1.0)
    y, key = cy + 0.15 * ry, "top"
    q = [(-1, 1), (1, 1), (1, -1), (-1, -1)]
    quad("shadow", [(a * w, y, b * w) for a, b in q], [(0, 0), (1, 0), (1, 1), (0, 1)], key, [(0, 0, 0, 0)] * 4, (0, 1, 0), 1.0)
    t.pics["top"] = np.stack([np.asarray(Image.fromarray(t.top[..., c]).resize((72, 72), Image.BOX)) for c in range(4)], 2)
    for k in ("side1",): t.pics.pop(k)


# ---------------------------------------------------------------- the atlas

def bleed(im):
    """Carries the colour on under the clear texels, or mip levels and edges pick up black."""
    rgb, a = im[..., :3], np.clip(im[..., 3:], 0, 1)
    # (keep only colours the camera really saw; the PNG's straight-alpha colour of a nearly clear texel is noise)
    w = np.where(a > 0.25, a, 0)
    acc, wt = rgb * w, w
    out, have = acc / np.maximum(wt, 1e-6), wt > 0
    A, B = acc, wt
    for _ in range(9):
        h, wd = A.shape[:2]
        if min(h, wd) < 2: break
        A = np.pad(A, ((0, h % 2), (0, wd % 2), (0, 0)))
        B = np.pad(B, ((0, h % 2), (0, wd % 2), (0, 0)))
        A = A[0::2, 0::2] + A[1::2, 0::2] + A[0::2, 1::2] + A[1::2, 1::2]
        B = B[0::2, 0::2] + B[1::2, 0::2] + B[0::2, 1::2] + B[1::2, 1::2]
        c = np.concatenate([A / np.maximum(B, 1e-6), (B > 0).astype(np.float32)], 2)
        k = im.shape[0] // c.shape[0] + 1, im.shape[1] // c.shape[1] + 1
        up = np.repeat(np.repeat(c, k[0], 0), k[1], 1)
        yy = np.minimum(np.arange(im.shape[0]) * c.shape[0] // im.shape[0], c.shape[0] - 1)
        xx = np.minimum(np.arange(im.shape[1]) * c.shape[1] // im.shape[1], c.shape[1] - 1)
        up = c[yy][:, xx]
        fill = ~have & (up[..., 3:] > 0)
        out = np.where(fill, up[..., :3], out)
        have = have | fill
    return np.concatenate([out, a], 2)


def pack(pics, size):
    """Skyline packing; returns {key: (x, y)} or None."""
    sky = [(0, 0, size)]
    where = {}
    for key, (w, h) in sorted(pics.items(), key=lambda kv: (-kv[1][1], -kv[1][0])):
        w, h = w + 2 * PAD, h + 2 * PAD
        best = None
        for i, (x, _, _) in enumerate(sky):
            if x + w > size: break
            y, j, left = 0, i, w
            while left > 0:
                y = max(y, sky[j][1])
                left -= sky[j][2]
                j += 1
            if y + h <= size and (best is None or y + h < best[0]): best = (y + h, x, y)
        if best is None: return None
        _, x, y = best
        where[key] = (x + PAD, y + PAD)
        new = []
        for a, b, c in sky:
            if a + c <= x or a >= x + w: new.append((a, b, c))
            else:
                if a < x: new.append((a, b, x - a))
                if a + c > x + w: new.append((x + w, b, a + c - x - w))
        new.append((x, y + h, w))
        sky = sorted(new)
    return where


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cache = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join("assets", "scenery", "species")
    work = os.path.join(cache, "baked")
    os.makedirs(work, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    only = os.environ.get("TREES", "").split(",") if os.environ.get("TREES") else None   # bake just these again
    for m in MODELS:
        fetch(cache, m)
    import pickle
    trees = []
    for name, make in species(cache, work):
        p = os.path.join(work, name + ".pickle")   # (written by this tool only)
        if os.path.exists(p) and not (only and name in only):
            trees.append(pickle.load(open(p, "rb")))
        else:
            t = make()
            pickle.dump(t, open(p, "wb"))
            trees.append(t)
        print(name, {k: len(v[1]) for k, v in trees[-1].mesh.items()}, flush=True)
    for i, t in enumerate(trees):
        if t.kind != "hedge": facing_meshes(t, 100 + i)
        print(t.name, {k: len(v[1]) for k, v in t.mesh.items()}, flush=True)
    scale = 1.0
    while True:
        dims = {(t.name, k): (max(4, round(im.shape[1] * scale)), max(4, round(im.shape[0] * scale))) for t in trees for k, im in t.pics.items()}
        where = pack(dims, ATLAS)
        if where: break
        scale -= 0.02
    print("atlas scale %.2f, %.0f%% used" % (scale, 100 * sum(w * h for w, h in dims.values()) / ATLAS ** 2))
    atlas = np.zeros((ATLAS, ATLAS, 4), np.float32)
    for t in trees:
        for k, im in t.pics.items():
            w, h = dims[t.name, k]
            x, y = where[t.name, k]
            im = bleed(im)
            if scale < 1: im = np.stack([np.asarray(Image.fromarray(im[..., c].astype(np.float32)).resize((w, h), Image.LANCZOS)) for c in range(4)], 2)
            im = np.pad(im, ((PAD, PAD), (PAD, PAD), (0, 0)), "edge")
            if k != "bark": im[:PAD, :, 3] = im[-PAD:, :, 3] = 0; im[:, :PAD, 3] = im[:, -PAD:, 3] = 0
            atlas[y - PAD:y + h + PAD, x - PAD:x + w + PAD] = im
    Image.fromarray((np.clip(atlas, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(out, "atlas.png"), optimize=True)
    info = []
    for t in trees:
        with open(os.path.join(out, t.name + ".txt"), "w") as f:
            f.write("# generated by tools/bake_trees.py\n")
            for mesh, (V, F) in t.mesh.items():
                f.write("mesh %s\n" % mesh)
                for q in V:
                    x, y, z, nx, ny, nz, key, u, v = q[:9]
                    tx, ty, tz, how, light = q[9:14] if len(q) > 11 else (0, 0, 0, 0, 1.0)
                    sh, ao = t.shade((x, y, z))
                    sh = min(sh * light, 1.0)
                    w, h = dims[t.name, key]
                    px, py = where[t.name, key]
                    f.write("v %.4f %.4f %.4f %.3f %.3f %.3f %.5f %.5f %.3f %.3f %.4f %.4f %.4f %d\n" % (x, y, z, nx, ny, nz, (px + u * w) / ATLAS, (py + (1 - v) * h) / ATLAS, sh, ao, tx, ty, tz, how))
                for a in F: f.write("f %d %d %d\n" % a)
        info.append({"name": t.name, "file": t.name + ".txt", "kind": t.kind, "height": list(t.height), "radius": round(float(t.radius), 3), "tris": [len(t.mesh[m][1]) for m in ("near", "far", "shadow")]})
    with open(os.path.join(out, "trees.json"), "w") as f:
        json.dump({"species": info}, f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    main()
