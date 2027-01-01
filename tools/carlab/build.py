#!/usr/bin/env python3
"""Builds our own racing cars from a team's design DNA: python3 build.py TEAM GENERATION OUT_DIR  (see README.md)."""
import io
import json
import os
import sys

import numpy as np
from PIL import Image

import body
import geom
import glb
import paint
import parts
import regs

HERE = os.path.dirname(os.path.abspath(__file__))


def design(team, gen):
    t = json.load(open(f"{HERE}/dna/{team}.json"))
    d = regs.merged(regs.GENERATIONS[gen], t["generations"][gen])
    d["number"] = t["number"][0]
    return t, d


def weld(m):
    """Corners with the same place, normal and part become one vertex."""
    key = np.column_stack([np.round(m.v * 2e4), np.round(m.n * 200)]).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    f = inv.ravel()[m.f]
    ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])
    return m.v[first], m.n[first], f[ok], m.part[ok]


def charts(v, f, part):
    """Sheets of the surface that can be laid flat by looking at them from one side: the flank, the top, the underside. Few and
    large, so that letters and stripes seldom cross a seam."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    area = np.linalg.norm(fn, axis=1)
    fn /= np.maximum(area[:, None], 1e-12)
    _, at = np.unique(np.round(v * 2e4).astype(np.int64), axis=0, return_inverse=True)
    g = at.ravel()[f]
    # neighbours across an edge, within one part
    e = np.concatenate([g[:, [0, 1]], g[:, [1, 2]], g[:, [2, 0]]])
    who = np.tile(np.arange(len(f)), 3)
    e.sort(1)
    key = e[:, 0] * (g.max() + 1) + e[:, 1]
    o = np.argsort(key, kind="stable")
    same = np.flatnonzero(key[o][1:] == key[o][:-1])
    i, j = who[o][same], who[o][same + 1]
    ok = part[i] == part[j]
    i, j = i[ok], j[ok]
    A = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1.0]])
    score = fn @ A.T * np.array([1.12, 1.12, 1, 1, 0.80, 0.80])
    n = len(f)
    G = coo_matrix((np.ones(2 * len(i)), (np.r_[i, j], np.r_[j, i])), (n, n)).tocsr()
    for _ in range(4):   # (the neighbours have a say, which keeps the borders smooth)
        mean = G @ (score * area[:, None]) / np.maximum(G @ area, 1e-12)[:, None]
        score = 0.5 * score + 0.5 * np.where(np.isfinite(mean), mean, score)
    true = fn @ A.T
    side = np.where(true > 0.12, score, -9).argmax(1)
    for _ in range(3):   # small islands join what surrounds them, where they can be seen from there
        k = side[i] == side[j]
        _, comp = connected_components(coo_matrix((np.ones(k.sum()), (i[k], j[k])), (n, n)), directed=False)
        size = np.bincount(comp, area)
        votes = np.zeros((n, 6))
        np.add.at(votes, (comp[i], side[j]), (comp[i] != comp[j]) * 1.0)
        np.add.at(votes, (comp[j], side[i]), (comp[i] != comp[j]) * 1.0)
        want = votes.argmax(1)[comp]
        move = (size[comp] < 0.02) & (votes[comp].max(1) > 0) & (true[np.arange(n), want] > 0.10)
        side = np.where(move, want, side)
    k = side[i] == side[j]
    _, comp = connected_components(coo_matrix((np.ones(k.sum()), (i[k], j[k])), (n, n)), directed=False)
    return side, comp


def unwrap(m, size):
    import xatlas
    v, n, f, part = weld(m)
    side, comp = charts(v, f, part)
    # a place for each sheet it is on (whatever the normals there, so that a crease is no seam)
    _, first, at = np.unique(np.round(v * 2e4).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    key = np.stack([at.ravel()[f].ravel(), np.repeat(comp, 3)], 1)
    un, inv = np.unique(key, axis=0, return_inverse=True)
    nf0 = inv.ravel().reshape(-1, 3)
    s = np.zeros(len(un), int)
    s[nf0.ravel()] = np.repeat(side, 3)
    q = v[first[un[:, 0]]]
    row = np.arange(len(q))
    u_axis, v_axis = np.array([2, 2, 0, 0, 0, 0])[s], np.array([1, 1, 2, 2, 1, 1])[s]
    flat = np.stack([q[row, u_axis] * np.array([-1, 1, 1, -1, 1, -1])[s], q[row, v_axis]], 1)
    # (of a few scales, the one whose sheet comes out nearest to a square)
    best = None
    for scale in (2.9, 3.0, 3.1, 3.2, 3.3):
        a = xatlas.Atlas()
        a.add_uv_mesh((flat * 100).astype(np.float32), nf0.astype(np.uint32), comp.astype(np.uint32)[:, None])
        p = xatlas.PackOptions()
        p.resolution, p.texels_per_unit, p.padding, p.bilinear = 0, scale * size / 1024, 3, True
        a.generate(xatlas.ChartOptions(), p)
        side_ = max(a.width, a.height)
        if best is None or scale / side_ > best[0]:
            vmap, nf, uv = a[0]
            best = (scale / side_, nf, uv * np.array([a.width, a.height]) / side_, a.chart_count, scale * size / 1024 * 100 * size / side_)
    _, nf, uv, count, density = best
    both, inv = np.unique(np.stack([f.ravel(), nf.astype(np.int64).ravel()], 1), axis=0, return_inverse=True)
    return {"v": v[both[:, 0]], "n": n[both[:, 0]], "uv": uv[both[:, 1]], "f": inv.ravel().reshape(-1, 3), "part": part, "charts": count, "texels": density}


def raster(u, size):
    """Which triangle covers each texel, and where in it: [texel index, triangle, weights]."""
    tri = u["uv"][u["f"]] * size - 0.5
    ys, xs, ts, ws = ([], []), ([], []), ([], []), ([], [])
    for i, t in enumerate(tri):
        lo, hi = np.floor(t.min(0) - 1).astype(int), np.ceil(t.max(0) + 1).astype(int)
        lo, hi = np.maximum(lo, 0), np.minimum(hi, size - 1)
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
        e1, e2 = t[1] - t[0], t[2] - t[0]
        det = e1[0] * e2[1] - e1[1] * e2[0]
        if abs(det) < 1e-9 or x.size == 0:
            continue
        dx, dy = x - t[0][0], y - t[0][1]
        b = (dx * e2[1] - dy * e2[0]) / det
        c = (dy * e1[0] - dx * e1[1]) / det
        # (a little beyond the edge too, but never over what another triangle really covers)
        cb, cc = np.clip(b, 0, 1), np.clip(c, 0, 1)
        over = np.maximum(cb + cc, 1)
        cb, cc = cb / over, cc / over
        off = np.hypot(t[0][0] + cb * e1[0] + cc * e2[0] - x, t[0][1] + cb * e1[1] + cc * e2[1] - y)
        for ok, k in ((off < 1e-6, 1), ((off >= 1e-6) & (off < 1.2), 0)):
            if ok.any():
                ys[k].append(y[ok]), xs[k].append(x[ok]), ts[k].append(np.full(ok.sum(), i)), ws[k].append(np.stack([1 - cb[ok] - cc[ok], cb[ok], cc[ok]], 1))
    ys, xs, ts, ws = (a[0] + a[1] for a in (ys, xs, ts, ws))
    return np.concatenate(ys), np.concatenate(xs), np.concatenate(ts), np.concatenate(ws)


def occlusion(v, n, scene, rays=80, reach=0.7):
    """How much of the sky each point sees past the car itself."""
    from trimesh.ray.ray_pyembree import RayMeshIntersector
    import trimesh
    hit = RayMeshIntersector(trimesh.Trimesh(scene.v, scene.f, process=False))
    k = np.arange(rays) + 0.5
    r, phi = np.sqrt(k / rays), k * np.pi * (3 - np.sqrt(5))
    L = np.stack([r * np.cos(phi), r * np.sin(phi), np.sqrt(1 - r * r)], 1)
    a = np.where(np.abs(n[:, :1]) < 0.9, [[1.0, 0, 0]], [[0, 1.0, 0]])
    t = np.cross(a, n); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-9)
    b = np.cross(n, t)
    d = L[None, :, 0:1] * t[:, None] + L[None, :, 1:2] * b[:, None] + L[None, :, 2:3] * n[:, None]
    o = np.repeat((v + n * 2e-3)[:, None], rays, 1).reshape(-1, 3)
    d = d.reshape(-1, 3)
    tri, ray, where = hit.intersects_id(o, d, multiple_hits=False, return_locations=True)
    dist = np.linalg.norm(where - o[ray], axis=1)
    shut = np.zeros(len(o))
    shut[ray] = np.clip(1 - dist / reach, 0, 1) ** 0.5
    return 1 - shut.reshape(-1, rays).mean(1)


def fill_gaps(img, have):
    """Texels outside every chart take the nearest one's colour, so that mipmaps do not bleed."""
    from scipy.ndimage import distance_transform_edt
    i = distance_transform_edt(~have, return_distances=False, return_indices=True)
    return img[i[0], i[1]]


def picture(u, size, colour, scene, strength):
    y, x, t, w = raster(u, size)
    f = u["f"][t]
    at = lambda a: np.einsum("ij,ijk->ik", w, a[f])
    P, N = at(u["v"]), at(u["n"])
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    c = colour(P, N, u["part"][t])
    if strength:
        ao = occlusion(u["v"], u["n"], scene)
        c = c * (1 - strength + strength * np.clip(at(ao[:, None]) * 1.15, 0, 1))
    img, have = np.zeros((size, size, 3)), np.zeros((size, size), bool)
    img[y, x], have[y, x] = c, True
    img = fill_gaps(img, have)
    return Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)), have.mean()


def encoded(im, mime="image/png"):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True) if mime == "image/png" else im.save(b, "JPEG", quality=92, subsampling=0)
    return {"picture": b.getvalue(), "mime": mime}


BARE = {"carbon": (0.085, 0.088, 0.095), "plank": (0.20, 0.155, 0.11), "metal": (0.55, 0.56, 0.58), "camera": (0.90, 0.72, 0.10), "wheel_face": (0.06, 0.06, 0.065), "wheel_grip": (0.03, 0.03, 0.032), "wheel_screen": (0.10, 0.28, 0.30)}


def bare(P, N, part):
    c = np.zeros((len(P), 3))
    for k, v in BARE.items():
        c[np.char.startswith(part.astype(str), k)] = v
    return c


def split(m, pick):
    return geom.Mesh(m.v, m.f[pick], m.part[pick], m.n)


def dashboard(u):
    """The steering wheel's picture: buttons and lights in the team's own places."""
    def colour(P, N, part):
        c = bare(P, N, part)
        face = (N[:, 2] < -0.5)
        x, y = P[:, 0], P[:, 1] - 0.515
        for i, (bx, by, col) in enumerate([(-.07, .03, (.8, .1, .1)), (.07, .03, (.1, .6, .2)), (-.07, .0, (.9, .7, .1)), (.07, .0, (.15, .35, .9)), (-.07, -.03, (.85, .85, .85)), (.07, -.03, (.9, .4, .1)), (-.03, -.035, (.9, .7, .1)), (.03, -.035, (.8, .1, .6))]):
            c[face & (np.hypot(x - bx, y - by) < 0.0085)] = col
        row = face & (np.abs(y - 0.047) < 0.004) & (np.abs(x) < 0.042)
        c[row & (np.mod(x + 0.05, 0.009) < 0.006)] = (.9, .15, .1)
        return c
    return colour


def wheel_file(d, front, colours, path):
    """Pictures sized as the viewer expects them: it finds the sidewall (1024 x 1024, yellow letters that it turns into the compound's
    colour) and the tread (1024 x 256) by their size."""
    m = geom.join(parts.wheel(d, front, {k: v for k, v in d["rim"].items() if k != "colour"}))
    R, W = d["tyre_front" if front else "tyre_rear"]
    prims = []
    rim = paint.rgb(d["rim"]["colour"])
    for name, names in (("Rim", ("rim", "nut", "disc")), ("Tread", ("tread",)), ("Sidewall", ("sidewall",))):
        s = split(m, np.isin(m.part, names))
        v, n, f, part = weld(s)
        if name == "Rim":
            vv = v[f].reshape(-1, 3); nn = n[f].reshape(-1, 3)
            uv = np.repeat(np.stack([0.17 + 0.33 * np.select([part == "rim", part == "nut"], [0, 1], 2), np.full(len(part), 0.5)], 1), 3, 0)
            im = np.zeros((16, 48, 3)); im[:, :16] = rim; im[:, 16:32] = paint.rgb(colours["accent"]); im[:, 32:] = (0.13, 0.13, 0.14)
            pic = encoded(Image.fromarray((im * 255).astype(np.uint8)))
            v, n, f = vv, nn, np.arange(len(vv)).reshape(-1, 3)
            v, n, uv, f = weld_uv(v, n, uv, f)
        elif name == "Tread":
            a = np.arctan2(v[:, 2], v[:, 1]) / (2 * np.pi)
            vv, nn, aa = v[f].reshape(-1, 3), n[f].reshape(-1, 3), a[f]
            aa = np.where(aa.max(1, keepdims=True) - aa > 0.5, aa + 1, aa).ravel()
            uv = np.stack([aa * 4, vv[:, 0] / W + 0.5], 1)
            rng = np.random.default_rng(3)
            g = 0.115 + 0.018 * rng.standard_normal((256, 1024))
            g = np.repeat(g[:, :, None], 3, 2) * (1, 0.99, 0.98)
            pic = encoded(Image.fromarray((np.clip(g, 0, 1) * 255).astype(np.uint8)), "image/jpeg")
            v, n, uv, f = weld_uv(vv, nn, uv, np.arange(len(vv)).reshape(-1, 3))
        else:
            k = 0.49 / R
            # seen from outside, letters the right way round on both faces
            sg = np.where(v[:, 0] > 0, -1.0, 1.0)
            uv = np.stack([0.5 + v[:, 2] * k * sg, 0.5 - v[:, 1] * k], 1)
            pic = encoded(sidewall(R, d))
        prims.append({"name": name, "v": v, "n": n, "uv": uv, "f": f, **pic})
    glb.write(path, prims, "wheel_front" if front else "wheel_rear")
    return len(m.f)


def weld_uv(v, n, uv, f):
    key = np.column_stack([np.round(v * 2e4), np.round(n * 200), np.round(uv * 8192)]).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return v[first], n[first], uv[first], inv.ravel()[f]


def sidewall(R, d):
    S = 1024
    y, x = np.mgrid[0:S, 0:S] + 0.5
    r = np.hypot(x - S / 2, y - S / 2) / S / 0.49 * R
    g = np.full((S, S), 0.085) + 0.012 * (np.mod(r, 0.012) < 0.0012)
    img = np.repeat(g[:, :, None], 3, 2)
    yellow = np.array([0.98, 0.84, 0.04])
    a = np.degrees(np.arctan2(x - S / 2, -(y - S / 2)))
    rm, h = 0.285 if R > 0.37 else 0.277, 0.040
    w = paint.partner("ardeo")
    for mid in (0, 180):
        da = (a - mid + 180) % 360 - 180
        px, py = np.radians(da) * rm / h * w.shape[0] + w.shape[1] / 2, (rm + h / 2 - r) / h * w.shape[0]
        ok = (px > 0) & (px < w.shape[1] - 1) & (py > 0) & (py < w.shape[0] - 1)
        k = np.zeros((S, S)); k[ok] = w[py[ok].astype(int), px[ok].astype(int)]
        img = img * (1 - k[..., None]) + yellow * k[..., None]
        side = (np.abs(da) > 42) & (np.abs(da) < 78)
        k = side * np.clip(0.5 - (np.abs(r - rm) - 0.0035) / 0.0007, 0, 1)
        img = img * (1 - k[..., None]) + yellow * k[..., None]
    return Image.fromarray((img * 255).astype(np.uint8))


def build(team, gen, out, quick=False):
    t, d = design(team, gen)
    os.makedirs(out, exist_ok=True)
    fixed = body.body(d, 0.011 if quick else 0.0085, d.get("triangles", 13000))
    for p in (parts.front_wing, parts.floor, parts.barge, parts.mirrors, parts.suspension, parts.details):
        fixed += p(d)
    rear, flap, pivot = parts.rear_wing(d)
    fixed += rear
    shut = [geom.Mesh(m.v + pivot, m.f, m.part) for m in flap]
    everything = geom.join(fixed + shut)
    wheel = geom.join(parts.steering(d))
    scene = geom.join([everything, wheel])
    # the flap shares the body's sheet: unwrapped together, then taken apart
    is_paint = np.char.startswith(everything.part.astype(str), "paint") | (everything.part == "body")
    size = 1024 if quick else 2048
    u = unwrap(split(everything, is_paint), size)
    livery = paint.LIVERIES[(t["name"], gen)]
    def colour(P, N, part):
        k = paint.Canvas(P, N, part, paint.rgb(t["colours"]["primary"]))
        livery(k, t, d)
        # the insides of the mouths, the cockpit and the intake are bare carbon
        x = np.abs(P[:, 0])
        a, s = d["airbox"], d["pods"]
        inside = (part == "body") & (((P[:, 2] < s["inlet_z"] + 0.06) & (P[:, 2] > s["inlet_z"] - 0.5) & (x > 0.33) & (N[:, 0] * np.sign(P[:, 0]) < 0.2) & (x < s["out"] - 0.02) & (P[:, 1] > s["bottom"]) & (P[:, 1] < s["top"]) & inward(P, N, d)))
        cockpit = (part == "body") & (x < 0.245) & (P[:, 2] > 0.0) & (P[:, 2] < 0.90) & ((N[:, 0] * np.sign(P[:, 0]) < -0.35) | ((N[:, 1] > 0.3) & (P[:, 1] < 0.52)))
        bore = (part == "body") & (np.hypot(x / (a["w"] / 2 - 0.006), (P[:, 1] - a["y"]) / (a["h"] / 2 - 0.006)) < 1) & (P[:, 2] > a["z"] - 0.35) & (P[:, 2] < a["z"] + 0.2)
        cockpit |= (part == "body") & (x < 0.20) & (P[:, 2] > -0.02) & (P[:, 2] < 0.32) & (N[:, 2] > 0.25) & (P[:, 1] < 0.765)   # the headrest
        k.c[inside | cockpit | bore] = BARE["carbon"]
        return k.c
    im, used = picture(u, size, colour, scene, 0.62)
    painted = encoded(im)
    flap_tri = np.char.startswith(u["part"].astype(str), "paint_rearflap")
    take = lambda u, pick: (lambda ids, inv: {"v": u["v"][ids], "n": u["n"][ids], "uv": u["uv"][ids], "f": inv.reshape(-1, 3)})(*np.unique(u["f"][pick], return_inverse=True))
    b = unwrap(split(everything, ~is_paint), 1024)
    bim, _ = picture(b, 1024, bare, scene, 0.6)
    s = unwrap(wheel, 256)
    sim, _ = picture(s, 256, dashboard(s), scene, 0)
    prims = [{"name": "Carbon", **{k: b[k] for k in ("v", "n", "uv", "f")}, **encoded(bim)}, {"name": "Wheel1Mtl", **{k: s[k] for k in ("v", "n", "uv", "f")}, **encoded(sim)},
             {"name": "Paint", **take(u, ~flap_tri), **painted}]
    glb.write(f"{out}/body.glb", prims)
    fl = take(u, flap_tri)
    fl["v"] = fl["v"] - pivot
    glb.write(f"{out}/drs_flap.glb", [{"name": "Paint", **fl, **painted}], "drs_flap", pivot)
    im.save(f"{out}/livery_default.png", optimize=True)
    wt = [wheel_file(d, True, t["colours"], f"{out}/wheel_front.glb"), wheel_file(d, False, t["colours"], f"{out}/wheel_rear.glb")]
    hubs = {}
    for name, hub, tyre, sg in (("FL", "hub_front", "tyre_front", 1), ("FR", "hub_front", "tyre_front", -1), ("RL", "hub_rear", "tyre_rear", 1), ("RR", "hub_rear", "tyre_rear", -1)):
        x, y, z = d[hub]
        hubs[name] = {"hub": [sg * x, y, z], "radius": d[tyre][0], "width": d[tyre][1], "file": "wheel_front.glb" if name[0] == "F" else "wheel_rear.glb", "mirrored": sg < 0}
    lo, hi = everything.v.min(0), everything.v.max(0)
    car = {"id": f"{team}_{gen}", "source": "tools/carlab (made for this project)", "source_material": "Paint", "livery_of": t["full_name"],
           "convention": "metres; +Y up; +Z forward (nose); +X = car's left; origin on the ground at the centre of the wheelbase",
           "dimensions": {"length": round(hi[2] - lo[2], 3), "width": round(hi[0] - lo[0], 3), "height": round(hi[1], 3), "wheelbase": round(d["hub_front"][2] - d["hub_rear"][2], 4)},
           "wheels": hubs, "materials": ["Carbon", "Wheel1Mtl", "Paint"], "rain_light": {"centre": [0, 0.335, -2.437], "width": 0.085, "height": 0.095, "tilt_deg": 0},
           "drs": {"file": "drs_flap.glb", "node": "drs_flap", "pivot": [round(float(p), 4) for p in pivot], "axis": [-1.0, 0, 0], "max_angle_deg": 34, "chord": 0.105, "materials": ["Paint"]},
           "team_colour": [int(t["colours"]["primary"][i:i + 2], 16) for i in (1, 3, 5)]}
    json.dump(car, open(f"{out}/car.json", "w"), indent=1)
    return {"team": team, "triangles": len(everything.f) + len(wheel.f), "wheels": wt, "sheet used": round(float(used), 2), "charts": u["charts"], "texels a metre": round(u["texels"])}


def inward(P, N, d):
    """Faces that look into the mouth rather than out of the car."""
    s = d["pods"]
    mid = np.stack([np.sign(P[:, 0]) * (0.35 + s["out"]) / 2, np.full(len(P), (s["top"] + s["bottom"]) / 2), np.full(len(P), s["inlet_z"] + 0.1)], 1)
    return np.einsum("ij,ij->i", mid - P, N) > 0.0


if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    print(build(a[0], a[1], a[2], "--quick" in sys.argv))
