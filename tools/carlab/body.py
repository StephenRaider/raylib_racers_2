"""The bodywork: nose, tub, airbox, engine cover and sidepods as distance fields that flow into each other, then a light mesh."""
import numpy as np

from geom import Field, Mesh, curve, smax, smin


def superellipse(F, xc, yc, hw, hh, n):
    """About a distance to a section |dx/hw|^n + |dy/hh|^n = 1 whose measures change along the car."""
    q = (np.abs((F.x - xc) / hw) ** n + np.abs((F.y - yc) / hh) ** n) ** (1.0 / n)
    return F.even((q - 1) * np.minimum(hw, hh))


def along(F, stations):
    """A measure along the car, on the grid's shape."""
    return curve(stations)(F.ax[2]).astype(np.float32)[None, None, :]


def body(d, step=0.011, target=13000):
    """d: the team's figures for this generation (see regs.py). Returns the mesh of the whole bodywork."""
    F = Field(step, (-0.80, 0.0, -2.50), (0.80, 1.06, 2.92))
    n, t, a, c, s = d["nose"], d["tub"], d["airbox"], d["cover"], d["pods"]

    # ---- nose and tub: one long section
    tip, drop = n["tip_z"], n["tip_y"]
    top = along(F, {tip: drop + n["tip_h"] / 2, tip - 0.16: n["top_mid"] * 0.45 + 0.55 * (drop + n["tip_h"] / 2), 2.05: n["top_mid"], 1.72: t["bulkhead_y"] - n["step"],
                    1.60: t["bulkhead_y"], 1.05: t["bulkhead_y"] + 0.012, 0.78: t["rim_y"], 0.30: t["rim_y"] + 0.03, 0.0: t["rim_y"] + 0.05, -0.5: t["rim_y"]})
    low = along(F, {tip: drop - n["tip_h"] / 2, tip - 0.22: drop - n["tip_h"] / 2 + 0.03, 2.05: n["under"], 1.60: t["under_front"], 1.0: t["under_front"] - 0.07, 0.55: 0.14, 0.1: 0.06, -0.5: 0.06})
    half = along(F, {tip: n["tip_w"] / 2, tip - 0.10: n["tip_w"] / 2 * 1.06, 2.05: n["mid_w"] / 2, 1.60: t["front_w"] / 2, 1.0: t["front_w"] / 2 + 0.03, 0.55: 0.335, 0.1: 0.345, -0.5: 0.30})
    sharp = along(F, {tip: n["round"], 2.0: n["round"] + 0.3, 1.5: t["square"], 0.5: t["square"] + 0.4, -0.5: 3.0})
    yc, hh = 0.5 * (top + low), 0.5 * (top - low)
    # (a keel: the section narrows towards the bottom by this much)
    vee = 1 - along(F, {tip: 0, 1.9: t["vee"] * 0.6, 1.0: t["vee"], 0.3: 0.0}) * np.clip((yc + 0.3 * hh - F.y) / (1.3 * hh), 0, 1)
    tub = superellipse(F, 0, yc, half * vee, hh, sharp)
    if n["ridge"]:   # two raised edges along the nose's top, as some had over the front suspension
        rz = along(F, {2.5: 0.0, 2.05: 0.6, 1.55: 1.0, 1.0: 0.5, 0.8: 0.0})
        r = np.sqrt((np.abs(F.x) - half * 0.80) ** 2 + (F.y - top + 0.022) ** 2) - (0.030 + n["ridge"]) * np.maximum(rz, 1e-3)
        tub = smin(tub, r, 0.05)
    tub = smax(smax(tub, F.z - tip, n["blunt"]), -0.62 - F.z, 0.10)

    # ---- headrest and roll structure, then the airbox and the engine cover behind it
    g = lambda v: along(F, v)
    yt = g({0.10: a["y"] + a["h"] / 2 - 0.02, -0.15: a["y"] + a["h"] / 2, -0.60: c["y60"], -1.10: c["y110"], -1.60: c["y160"], -2.05: c["y205"], -2.30: c["y205"] - 0.06})
    yb = g({-1.4: 0.10, -2.2: 0.31})
    wb = g({0.10: 0.20, -0.25: 0.27, -0.8: c["w"], -1.4: c["w"] * 0.68, -1.9: c["tail_w"], -2.3: c["tail_w"] * 0.7})
    up = np.clip((F.y - yb) / np.maximum(yt - yb, 0.05), 0, 1.4)
    width = wb * np.clip(1 - up ** c["full"], 0, None) ** 0.55
    spine = F.even(np.where(up < 1, np.abs(F.x) - width, np.abs(F.x) + (up - 1) * 0.5))
    spine = smax(spine, F.z - 0.02, 0.06)
    spine = smax(spine, -2.18 - F.z, 0.05)
    # the intake: an oval that runs back into the cover
    aw, ah = g({0.2: a["w"] / 2, -0.2: a["w"] / 2 * 1.05, -0.9: 0.05}), g({0.2: a["h"] / 2, -0.2: a["h"] / 2 * 1.02, -0.9: 0.05})
    ay = g({0.2: a["y"], -0.2: a["y"] + 0.005, -0.9: c["y60"] - 0.12})
    # (narrower at the bottom for a three-cornered one)
    tri = 1 - a["tri"] * np.clip((ay - F.y) / ah, -0.6, 1)
    pod_in = superellipse(F, 0, ay, aw * tri, ah, a["n"])
    front = F.z - (a["z"] + a["rake"] * (F.y - a["y"]))
    intake = smax(smax(pod_in, front, 0.018), -0.9 - F.z, 0.05)
    # the fairing in front of it, round the driver's head
    rest = superellipse(F, 0, 0.50, g({0.35: 0.27, 0.0: 0.27, -0.45: 0.18}), g({0.42: 0.10, 0.25: 0.17, 0.0: 0.24, -0.45: 0.28}), 2.6)
    rest = smax(smax(rest, F.z - 0.40, 0.06), -0.6 - F.z, 0.05)
    upper = smin(smin(spine, intake, a["blend"]), rest, 0.05)

    # ---- sidepods (drawn on the left, both by |x|)
    X = np.abs(F.x)
    L = type("Left", (), {})()
    L.x, L.y, L.z, L.ax, L.even = X, F.y, F.z, F.ax, F.even
    z0 = s["inlet_z"]
    out = g({z0: s["out"], z0 - 0.45: s["out"] + s["belly"], -0.70: s["out70"], -1.15: s["out115"], -1.65: s["out165"], -2.1: 0.10})
    ptop = g({z0: s["top"], z0 - 0.4: s["top"] + s["hump"], -0.70: s["top70"], -1.15: s["top115"], -1.65: s["top165"], -2.1: 0.28})
    pbot = g({z0: s["bottom"], z0 - 0.5: s["bottom"] * 0.55 + 0.03, -0.70: 0.06, -2.1: 0.06})
    inn = 0.05
    under = np.clip((ptop - F.y) / np.maximum(ptop - pbot, 0.05), 0, 1)
    cut = g({z0: s["undercut"], -0.3: s["undercut"] * 0.9, -0.95: s["undercut"] * 0.35, -1.5: 0.0})
    o = np.maximum(out - cut * under ** s["cut_shape"] - s["slope"] * (1 - under) ** 2, 0.09)
    pod = superellipse(L, 0.5 * (inn + o), 0.5 * (ptop + pbot), 0.5 * (o - inn), 0.5 * (ptop - pbot), g({z0: s["n"], -0.9: 3.2, -1.7: 2.6}))
    mouth = F.z - z0 + s["sweep"] * (X - 0.33) + s["lean"] * (F.y - s["top"])
    shell = pod
    pod = smax(smax(pod, mouth, 0.022), -2.02 - F.z, 0.03)
    # the gearbox and the crash structure behind
    tail = superellipse(F, 0, g({-1.3: 0.25, -1.9: 0.29, -2.45: 0.335}), g({-1.3: 0.16, -1.9: 0.095, -2.3: 0.058, -2.48: 0.050}), g({-1.3: 0.17, -1.9: 0.11, -2.48: 0.072}), 3.5)
    tail = smax(smax(tail, -2.42 - F.z, 0.012), F.z + 1.2, 0.05)

    f = smin(tub, upper, 0.06)
    f = smin(f, pod, s["blend"])
    f = smin(f, tail, 0.05)
    # the exhaust's blister (2013: the gas is turned down to the floor beside the tyre)
    e = d["exhaust"]
    b = ((X - e["x"]) / e["w"]) ** 2 + ((F.y - e["y"]) / e["h"]) ** 2 + ((F.z - e["z"]) / e["l"]) ** 2
    f = smin(f, F.even((np.sqrt(b) - 1) * e["h"]), 0.07)
    # cooling vents in the top of the cover or the pods
    for v in d.get("gills", []):
        for k in range(v["count"]):
            zz = v["z"] - k * v["gap"]
            box = np.maximum(np.maximum(np.abs(X - v["x"]) - v["w"] / 2, np.abs(F.z - zz - 0.6 * (F.y - v["y"])) - 0.011), np.abs(F.y - v["y"]) - 0.06)
            f = smax(f, -np.maximum(box, -(f + 0.018)), 0.006)

    # ---- what is cut away: cockpit, mouths, intake, exhaust
    u = np.clip((F.ax[2] - 0.447) / 0.43, -1, 1)
    half_open = 0.240 * (1 - np.abs(u) ** 2.7) ** 0.5 * (1 - 0.13 * u)
    hole = np.maximum(F.even(X - half_open[None, None, :].astype(np.float32)), np.maximum(F.z - 0.875, 0.02 - F.z))
    hole = np.maximum(hole, 0.22 + 0.10 * np.clip((0.35 - F.z) / 0.3, 0, 1) - F.y)
    hole = np.maximum(hole, F.y - 1.2)
    f = smax(f, -hole, 0.022)
    rim = s["rim"]
    throat = smax(np.maximum(shell + rim, z0 - 0.42 - F.z), 0.352 + 0.25 * np.clip(0.42 - F.z, 0, 1) - X, 0.03)
    f = smax(f, -np.maximum(throat, F.z - z0 - 0.2), 0.010)
    bore = np.maximum(pod_in + a["rim"], np.maximum(a["z"] - 0.28 - F.z, F.z - 0.3))
    f = smax(f, -bore, 0.008)
    if a["split"]:   # a strut in the middle of the intake
        f = np.minimum(f, smax(np.maximum(np.abs(F.x) - 0.007, np.maximum(pod_in, front + 0.03)), a["z"] - 0.25 - F.z, 0.01))
    pipe = np.array([e["x"] + 0.02, e["y"] + 0.012, e["z"] - e["l"] * 0.55])
    r = np.sqrt((X - pipe[0]) ** 2 + (F.y - pipe[1]) ** 2)
    f = smax(f, -np.maximum(r - 0.036, np.abs(F.z - pipe[2] + 0.10) - 0.14), 0.006)
    return to_mesh(F, f, target, d)


def to_mesh(F, f, target, d):
    import fast_simplification
    from scipy.ndimage import map_coordinates
    from skimage.measure import marching_cubes
    # one half, closed at the middle by its mirror image, so that both sides are the same
    nx = len(F.ax[0])
    mid = nx // 2
    half = f[mid - 1:]
    v, t, _, _ = marching_cubes(np.pad(half, ((0, 1), (1, 1), (1, 1)), constant_values=1.0).astype(np.float32), 0.0, spacing=(F.step,) * 3)
    v = v + np.array([F.ax[0][mid - 1], F.lo[1] - F.step, F.lo[2] - F.step])
    keep = (v[t][:, :, 0] >= -F.step * 0.01).all(1)
    t = t[keep]
    used, t = np.unique(t, return_inverse=True)
    v, t = v[used], t.reshape(-1, 3)
    v[v[:, 0] < F.step * 0.6, 0] = 0.0   # (the seam lies on the middle plane)
    # a little smoothing takes the grid's steps out of the surface
    def put(v, times):
        g = [np.gradient(f, F.step, axis=k) for k in range(3)]
        for _ in range(times):
            at = ((v - np.array([F.ax[0][0], F.ax[1][0], F.ax[2][0]])) / F.step).T
            val = map_coordinates(f, at, order=1, mode="nearest")
            n = np.stack([map_coordinates(q, at, order=1, mode="nearest") for q in g], 1)
            k = np.einsum("ij,ij->i", n, n)
            seam = v[:, 0] == 0
            v = v - np.clip(val / np.maximum(k, 0.05), -F.step, F.step)[:, None] * n
            v[seam, 0] = 0
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        return v, n
    v, _ = put(v, 1)
    v2, t2 = fast_simplification.simplify(v.astype(np.float32), t.astype(np.int32), target_count=target // 2, agg=3)
    v2 = v2.astype(float)
    # the open edge belongs on the middle plane, or the two halves would show a slit
    e = np.sort(np.concatenate([t2[:, [0, 1]], t2[:, [1, 2]], t2[:, [2, 0]]]), 1)
    once, count = np.unique(e, axis=0, return_counts=True)
    rim = np.unique(once[count == 1])
    v2[rim[v2[rim, 0] < 0.03], 0] = 0
    v2[v2[:, 0] < 1.5e-3, 0] = 0
    v2, n2 = put(v2, 2)
    n2[v2[:, 0] == 0, 0] = 0
    n2 /= np.maximum(np.linalg.norm(n2, axis=1, keepdims=True), 1e-9)
    # drop what nobody sees: inside pieces that no outside ray reaches are few here; degenerate triangles are not wanted either
    area = np.linalg.norm(np.cross(v2[t2[:, 1]] - v2[t2[:, 0]], v2[t2[:, 2]] - v2[t2[:, 0]]), axis=1)
    t2 = t2[area > 1e-9]
    fn = np.cross(v2[t2[:, 1]] - v2[t2[:, 0]], v2[t2[:, 2]] - v2[t2[:, 0]])
    if (np.einsum("ij,ij->i", fn, n2[t2].mean(1)) > 0).mean() < 0.5:
        t2 = t2[:, ::-1]
        fn = -fn
    # Corner normals: the field's, unless the triangle is an edge the field rounds off in less than a cell
    unit = fn / np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    cn = n2[t2]
    odd = np.einsum("ijk,ik->ij", cn, unit) < 0.55
    cn = np.where(odd[:, :, None], unit[:, None, :], cn)
    m = Mesh(v2[t2].reshape(-1, 3), np.arange(len(t2) * 3).reshape(-1, 3), "body", cn.reshape(-1, 3))
    return [m, m.mirrored()]
