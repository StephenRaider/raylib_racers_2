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
import liveries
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
    for _ in range(10):   # (the neighbours have a say, which keeps the borders smooth)
        mean = G @ (score * area[:, None]) / np.maximum(G @ area, 1e-12)[:, None]
        score = 0.5 * score + 0.5 * np.where(np.isfinite(mean), mean, score)
    true = fn @ A.T
    # (nothing seen at a flatter angle than that: a texel there would stretch to a centimetre, and stripes' edges to teeth)
    side = np.where(true > 0.36, score, -9).argmax(1)
    plate = np.char.startswith(part.astype(str), "paint") & (part != "paint_mirror")
    layer = np.zeros(n, int)
    def islands():
        k = (side[i] == side[j]) & (layer[i] == layer[j])
        return connected_components(coo_matrix((np.ones(k.sum()), (i[k], j[k])), (n, n)), directed=False)[1]
    def tidy(limit):   # small islands join what surrounds them, where they are not seen too flat from there (crumbs and a plate's thin edge: nearly always)
        nonlocal side, layer
        comp = islands()
        size = np.bincount(comp, area)
        votes = np.zeros((n, 6 * 4))
        code = side * 4 + np.minimum(layer, 3)
        other = comp[i] != comp[j]
        np.add.at(votes, (comp[i], code[j]), other * np.sqrt(size[comp[j]]))
        np.add.at(votes, (comp[j], code[i]), other * np.sqrt(size[comp[i]]))
        seen = np.stack([np.bincount(comp, (true[:, q] > np.where(plate, -0.25, np.where(size[comp] < 0.0012, 0.03, 0.28))) * area, minlength=n) for q in range(6)], 1)[comp] / size[comp][:, None]
        votes = votes[comp] * np.repeat(seen > 0.85, 4, axis=1)
        want = votes.argmax(1)
        move = (size[comp] < np.where(plate, 0.006, limit)) & (votes.max(1) > 0)
        side, layer = np.where(move, want // 4, side), np.where(move, want % 4, layer)
    for _ in range(4):
        tidy(0.03)
    for turn in range(3):   # what lies behind another part of the same sheet gets a sheet of its own
        comp = islands()
        back = behind(v, f, side, comp, ~plate & (layer == turn))
        layer = np.where(back, turn + 1, layer)
        if not back.any():
            break
        tidy(0.004)
    return side, islands()


def behind(v, f, side, comp, mine, cell=0.005):
    """Faces hidden, seen from their own side, by others of the same island."""
    out = np.zeros(len(f), bool)
    w = np.array([[1, 1, 1], [4, 1, 1], [1, 4, 1], [1, 1, 4.0]])
    w /= w.sum(1, keepdims=True)
    fine = np.array([(a, b, 8 - a - b) for a in range(9) for b in range(9 - a)]) / 8.0
    for s in range(6):
        ids = np.flatnonzero(mine & (side == s))
        if not len(ids):
            continue
        ax, sg = s // 2, 1 - 2 * (s % 2)
        flat = [a for a in range(3) if a != ax]
        def key(p, c):
            g = np.floor(p[..., flat] / cell).astype(np.int64) + 2000
            return (c[:, None] * 4000 + g[..., 0]) * 4000 + g[..., 1]
        pts = np.einsum("kc,fcd->fkd", fine, v[f[ids]])
        K, D = key(pts, comp[ids]).ravel(), (pts[..., ax] * sg).ravel()
        o = np.lexsort((-D, K))
        first = np.r_[True, K[o][1:] != K[o][:-1]]
        keys, front = K[o][first], D[o][first]
        q = np.einsum("kc,fcd->fkd", w, v[f[ids]])
        kk = key(q, comp[ids])
        at = np.minimum(np.searchsorted(keys, kk), len(keys) - 1)
        hid = (keys[at] == kk) & (front[at] > q[..., ax] * sg + 0.03)
        out[ids] = hid.sum(1) >= 2
    return out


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


def painters_sheet(m, size):
    """The livery's own layout (sheet.py)."""
    import sheet
    v, n, f, part = weld(m)
    side, comp = charts(v, f, part)
    uv, islands, scale, small = sheet.lay(v, f, part, side, comp, size)
    corner = np.column_stack([f.ravel(), np.round(uv.reshape(-1, 2) * 64)]).astype(np.int64)
    un, first, inv = np.unique(corner, axis=0, return_index=True, return_inverse=True)
    return {"v": v[un[:, 0]], "n": n[un[:, 0]], "uv": uv.reshape(-1, 2)[first] / size, "f": inv.ravel().reshape(-1, 3), "part": part, "charts": comp.max() + 1, "texels": scale, "islands": islands, "small": small}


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


def fill_gaps(img, have, reach=14):
    """Texels outside every chart take the nearest one's colour, so that mipmaps do not bleed."""
    from scipy.ndimage import distance_transform_edt
    away, i = distance_transform_edt(~have, return_indices=True)
    return np.where((away < reach)[..., None], img[i[0], i[1]], 0.5)


def picture(u, size, colour, scene, strength):
    y, x, t, w = raster(u, size)
    f = u["f"][t]
    at = lambda a: np.einsum("ij,ijk->ik", w, a[f])
    P, N = at(u["v"]), at(u["n"])
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    # (the body's triangles are flat: a stripe drawn over them by height would run in zigzags where the body is nearly level. So each
    # point is first moved to where the curved surface would be: Phong tessellation)
    q = sum(w[:, k:k + 1] * (P - np.einsum("ij,ij->i", P - u["v"][f[:, k]], u["n"][f[:, k]])[:, None] * u["n"][f[:, k]]) for k in range(3))
    move = 0.75 * (q - P) * (u["part"][t] == "body")[:, None]
    P = P + move * np.minimum(1, 0.008 / np.maximum(np.linalg.norm(move, axis=1, keepdims=True), 1e-9))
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


BARE = {"carbon": (0.062, 0.064, 0.070), "plank": (0.20, 0.155, 0.11), "metal": (0.55, 0.56, 0.58), "camera": (0.90, 0.72, 0.10), "glass": (0.34, 0.41, 0.48), "lamp": (0.30, 0.020, 0.018), "wheel_face": (0.06, 0.06, 0.065), "wheel_grip": (0.03, 0.03, 0.032), "wheel_screen": (0.10, 0.28, 0.30)}


def bare(P, N, part):
    c = np.zeros((len(P), 3))
    for k, v in BARE.items():
        c[np.char.startswith(part.astype(str), k)] = v
    cloth = np.char.startswith(part.astype(str), "carbon")
    c[cloth] = paint.weave(P[cloth], N[cloth], c[cloth])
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
            look = {"rim": rim, "nut": paint.rgb(colours["accent"]), "disc": (0.075, 0.075, 0.08)}
            u = unwrap(s, 512)
            im, _ = picture(u, 512, lambda P, N, part: np.array([look[p] for p in part]), m, 0.75)
            v, n, uv, f = u["v"], u["n"], u["uv"], u["f"]
            pic = encoded(im)
        elif name == "Tread":
            a = np.arctan2(v[:, 2], v[:, 1]) / (2 * np.pi)
            vv, nn, aa = v[f].reshape(-1, 3), n[f].reshape(-1, 3), a[f]
            aa = np.where(aa.max(1, keepdims=True) - aa > 0.5, aa + 1, aa).ravel()
            uv = np.stack([aa * 4, vv[:, 0] / W + 0.5], 1)
            rng = np.random.default_rng(3)
            g = 0.085 + 0.016 * rng.standard_normal((256, 1024))
            g = np.repeat(g[:, :, None], 3, 2) * (1, 0.99, 0.98)
            pic = encoded(Image.fromarray((np.clip(g, 0, 1) * 255).astype(np.uint8)), "image/jpeg")
            v, n, uv, f = weld_uv(vv, nn, uv, np.arange(len(vv)).reshape(-1, 3))
        else:
            k = 0.49 / R
            # seen from outside, letters the right way round on both faces
            sg = np.where(v[:, 0] > 0, -1.0, 1.0)
            uv = np.stack([0.5 + v[:, 2] * k * sg, 0.5 - v[:, 1] * k], 1)
            pic = encoded(sidewall(R, d))
        prims.append({"name": name, "rough": 0.45 if name == "Rim" else 0.85, "v": v, "n": n, "uv": uv, "f": f, **pic})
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
    g = np.full((S, S), 0.065) + 0.012 * (np.mod(r, 0.012) < 0.0012)
    img = np.repeat(g[:, :, None], 3, 2)
    yellow = np.array([0.98, 0.84, 0.04])
    a = np.degrees(np.arctan2(x - S / 2, -(y - S / 2)))
    rm = 0.290 if R > 0.37 else 0.276
    for mid, text, h in ((0, "VELOCITA", 0.050), (180, "GOMME", 0.040)):
        w = paint.word(text, "BarlowCondensed-ExtraBoldItalic")
        inked = np.flatnonzero(w.max(1) > 0.5)
        w = w[inked[0]:inked[-1] + 1]
        wide = 1.30                                              # (drawn out, as a tyre's letters are)
        da = (a - mid + 180) % 360 - 180
        px, py = np.radians(da) * rm / h * w.shape[0] / wide + w.shape[1] / 2, (rm + h / 2 - r) / h * w.shape[0]
        ok = (px > 0) & (px < w.shape[1] - 1) & (py > 0) & (py < w.shape[0] - 1)
        k = np.zeros((S, S)); k[ok] = w[py[ok].astype(int), px[ok].astype(int)]
        img = img * (1 - k[..., None]) + yellow * k[..., None]
    for mid in (90, 270):                                        # the compound's colour, a bar on each side between the words
        da = (a - mid + 180) % 360 - 180
        k = (np.abs(da) + (r - rm) * 60 < 40) * np.clip(0.5 - (np.abs(r - rm) - 0.0085) / 0.0007, 0, 1)
        img = img * (1 - k[..., None]) + yellow * k[..., None]
    return Image.fromarray((img * 255).astype(np.uint8))


def build(team, gen, out, quick=False):
    t, d = design(team, gen)
    os.makedirs(out, exist_ok=True)
    fixed = body.body(d, 0.011 if quick else 0.0085, d.get("triangles", 18000))
    for p in (parts.front_wing, parts.floor, parts.barge, parts.mirrors, parts.suspension, parts.details):
        fixed += p(d)
    rear, flap, pivot = parts.rear_wing(d)
    fixed += rear
    shut = [geom.Mesh(m.v + pivot, m.f, m.part) for m in flap]
    everything = geom.join(fixed + shut)
    wheel = geom.join(parts.steering(d))
    # (not the cockpit's lining: it lies on the body, whose corners beneath it would be black and shade whole triangles)
    scene = geom.join([split(everything, everything.part != "carbon_lining"), wheel])
    # the flap shares the body's sheet: unwrapped together, then taken apart
    is_paint = np.char.startswith(everything.part.astype(str), "paint") | (everything.part == "body")
    size = 1024 if quick else 2048
    u = painters_sheet(split(everything, is_paint), size)
    livery = liveries.LIVERIES[(t["name"], gen)]
    def colour(P, N, part):
        k = paint.Canvas(P, N, part, paint.rgb(t["colours"]["primary"]))
        paint.SEEN.clear()
        paint.air_parts(k, t)
        livery(k, t, d)
        paint.may_share(t["name"], int(gen))
        paint.panels(k, d)
        paint.cockpit_marks(k, d)
        return k.c
    im, used = picture(u, size, colour, scene, 0.62)
    painted = encoded(im)
    flap_tri = np.char.startswith(u["part"].astype(str), "paint_rearflap")
    take = lambda u, pick: (lambda ids, inv: {"v": u["v"][ids], "n": u["n"][ids], "uv": u["uv"][ids], "f": inv.reshape(-1, 3)})(*np.unique(u["f"][pick], return_inverse=True))
    b = unwrap(split(everything, ~is_paint), 1024)
    bim, _ = picture(b, 1024, bare, scene, 0.6)
    s = unwrap(wheel, 256)
    sim, _ = picture(s, 256, dashboard(s), scene, 0)
    prims = [{"name": "Carbon", "rough": 0.55, **{k: b[k] for k in ("v", "n", "uv", "f")}, **encoded(bim)}, {"name": "Wheel1Mtl", **{k: s[k] for k in ("v", "n", "uv", "f")}, **encoded(sim)},
             {"name": "Paint", **take(u, ~flap_tri), **painted}]
    glb.write(f"{out}/body.glb", prims)
    fl = take(u, flap_tri)
    fl["v"] = fl["v"] - pivot
    glb.write(f"{out}/drs_flap.glb", [{"name": "Paint", **fl, **painted}], "drs_flap", pivot)
    im.save(f"{out}/livery_default.png", optimize=True)
    if "--template" in sys.argv:
        import sheet
        sheet.template(u, size, t["full_name"], f"{out}/livery_template.png")
    # (--borrowed-wheels writes none: the car then runs on the wheels the game has for 2013)
    wt = [wheel_file(d, True, t["colours"], f"{out}/wheel_front.glb"), wheel_file(d, False, t["colours"], f"{out}/wheel_rear.glb")] if "--borrowed-wheels" not in sys.argv else []
    hubs = {}
    for name, hub, tyre, sg in (("FL", "hub_front", "tyre_front", 1), ("FR", "hub_front", "tyre_front", -1), ("RL", "hub_rear", "tyre_rear", 1), ("RR", "hub_rear", "tyre_rear", -1)):
        x, y, z = d[hub]
        hubs[name] = {"hub": [sg * x, y, z], "radius": d[tyre][0], "width": d[tyre][1], "file": "wheel_front.glb" if name[0] == "F" else "wheel_rear.glb", "mirrored": sg < 0}
    lo, hi = everything.v.min(0), everything.v.max(0)
    car = {"id": f"{team}_{gen}", "source": "tools/carlab (made for this project)", "source_material": "Paint", "livery_of": t["full_name"], "number": d["number"], "finish": {"metalness": 0.1, "roughness": 0.3, "clearcoat": 1.0, **t.get("finish", {})},
           "convention": "metres; +Y up; +Z forward (nose); +X = car's left; origin on the ground at the centre of the wheelbase",
           "dimensions": {"length": round(hi[2] - lo[2], 3), "width": round(hi[0] - lo[0], 3), "height": round(hi[1], 3), "wheelbase": round(d["hub_front"][2] - d["hub_rear"][2], 4)},
           "wheels": hubs, "materials": ["Carbon", "Wheel1Mtl", "Paint"], "rain_light": {"centre": [0, round(d["tail"]["y"] + d["tail"]["light"][2], 4), round(d["tail"]["end"] - 0.0092, 4)], "width": d["tail"]["light"][0], "height": d["tail"]["light"][1], "tilt_deg": 0},
           "drs": {"file": "drs_flap.glb", "node": "drs_flap", "pivot": [round(float(p), 4) for p in pivot], "axis": [-1.0, 0, 0], "max_angle_deg": 34, "chord": 0.108, "materials": ["Paint"]},
           "team_colour": [int(t["colours"]["primary"][i:i + 2], 16) for i in (1, 3, 5)]}
    json.dump(car, open(f"{out}/car.json", "w"), indent=1)
    return {"team": team, "triangles": len(everything.f) + len(wheel.f), "wheels": wt, "sheet used": round(float(used), 2), "charts": int(u["charts"]), "texels a metre": round(u["texels"]), "small parts at": u["small"]}


if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    print(build(a[0], a[1], a[2], "--quick" in sys.argv))
