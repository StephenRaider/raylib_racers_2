"""The bodywork: nose, tub, airbox, engine cover and sidepods as distance fields that flow into each other, then a light mesh."""
import numpy as np

from geom import Field, Mesh, both, curve, grid_mesh, smax, smin


def superellipse(F, xc, yc, hw, hh, n):
    """About a distance to a section |dx/hw|^n + |dy/hh|^n = 1 whose measures change along the car."""
    q = (np.abs((F.x - xc) / hw) ** n + np.abs((F.y - yc) / hh) ** n) ** (1.0 / n)
    return F.even((q - 1) * np.minimum(hw, hh))


def along(F, stations):
    """A measure along the car, on the grid's shape."""
    return curve(stations)(F.ax[2]).astype(np.float32)[None, None, :]


def body(d, step=0.011, target=13000):
    """d: the team's figures for this generation (see regs.py). Returns the mesh of the whole bodywork."""
    F = Field(step, (-0.80, 0.0, -2.50), (0.80, 1.06, 2.97))
    n, t, a, c, s = d["nose"], d["tub"], d["airbox"], d["cover"], d["pods"]

    # ---- nose and tub: one long section
    tip, drop = n["tip_z"], n["tip_y"]
    lip = drop - 0.020          # the flat underside of the tip; the top rises from a thin lip, as a wedge
    rise = n["tip_h"] / 0.10
    top = along(F, {tip: lip + 0.014, tip - 0.03: lip + 0.045 * rise, tip - 0.08: lip + 0.062 * rise, tip - 0.15: lip + 0.080 * rise, tip - 0.25: lip + 0.100 * rise, 2.05: n["top_mid"], 1.74: max(n["top_mid"], t["bulkhead_y"] - n["step"]),
                    1.60: t["bulkhead_y"], 1.05: t["bulkhead_y"] + 0.014, 0.92: t["rim_y"] + 0.034, 0.80: t["rim_y"] + 0.008, 0.50: t["rim_y"], 0.30: t["rim_y"] + 0.012, 0.0: t["rim_y"] + 0.075, -0.5: t["rim_y"] + 0.03})
    low = along(F, {tip: lip, tip - 0.25: lip - 0.003, 2.05: n["under"], 1.60: t["under_front"], 1.18: t["under_front"] - 0.05, 0.98: 0.13, 0.80: 0.05, 0.1: 0.05, -0.5: 0.06})
    half = along(F, {tip: n["tip_w"] / 2 * 0.93, tip - 0.12: n["tip_w"] / 2, tip - 0.28: n["tip_w"] / 2 * 1.04, 2.05: n["mid_w"] / 2, 1.60: t["front_w"] / 2, 1.0: t["front_w"] / 2 + 0.055, 0.72: 0.25, 0.40: 0.310, 0.1: 0.325, -0.5: 0.30})
    sharp = along(F, {tip: n["round"] * 0.50, 2.1: n["round"] * 0.95, 1.5: t["square"] * 1.3, 0.9: t["square"] * 1.3, 0.5: t["square"] * 1.2, -0.5: 3.0})
    half = half * (1 - 0.94 * np.clip((F.z - (tip - n["plan"])) / n["plan"], 0, 1) ** n["plan_n"]) ** 0.5     # (the tip's shape from above)
    yc, hh = 0.5 * (top + low), 0.5 * (top - low)
    # (a keel: the section narrows towards the bottom by this much)
    vee = 1 - along(F, {tip: 0, 1.9: t["vee"] * 0.6, 1.12: max(t["vee"], 0.35), 0.92: 0.08, 0.2: 0.0}) * np.clip((yc + 0.3 * hh - F.y) / (1.3 * hh), 0, 1)
    # (widest low down: a flat belly with crisp lower edges under a rounded back; further aft the two halves are alike)
    yw = low + (top - low) * along(F, {tip: 0.30, tip - 0.3: 0.28, 2.0: 0.34, 1.5: 0.5})
    belly = along(F, {tip: 4.0, tip - 0.2: 6.0, 1.5: t["square"], 0.5: t["square"] + 0.4, -0.5: 3.0})
    tub = superellipse(F, 0, yw, half * vee, np.where(F.y > yw, top - yw, yw - low), np.where(F.y > yw, sharp, belly))
    if n["ridge"]:   # two raised edges along the nose's top, as some had over the front suspension
        rz = along(F, {2.5: 0.0, 2.05: 0.6, 1.55: 1.0, 1.0: 0.5, 0.8: 0.0})
        r = np.sqrt((np.abs(F.x) - half * 0.80) ** 2 + (F.y - top + 0.022) ** 2) - (0.030 + n["ridge"]) * np.maximum(rz, 1e-3)
        tub = smin(tub, r, 0.05)
    tub = smax(smax(tub, F.z - tip, n["blunt"]), -0.62 - F.z, 0.10)

    # ---- headrest and roll structure, then the airbox and the engine cover behind it
    g = lambda v: along(F, v)
    yt = g({0.10: a["y"] + a["h"] / 2 - 0.02, -0.15: a["y"] + a["h"] / 2, -0.60: c["y60"], -1.10: c["y110"], -1.60: c["y160"], -2.05: c["y205"], -2.30: c["y205"] - 0.06})
    # (an upright blade that flares into the shoulders: half its width by the depth below the ridge, as that year's cars measure)
    deep = yt - F.y
    blade = curve({0.0: 0.0, 0.012: 0.030, 0.04: 0.055, 0.09: 0.076, 0.18: 0.090, 0.28: 0.125, 0.38: 0.215, 0.48: 0.31, 0.62: 0.38, 1.1: 0.40})
    width = np.minimum(blade(np.clip(deep, 0, 1.1)).astype(np.float32) * g({0.1: c["full"], -0.6: c["full"], -1.4: c["full"] * 0.88, -2.0: c["full"] * 0.72, -2.3: c["full"] * 0.6}), g({0.10: 0.30, -0.5: c["w"] + 0.10, -1.1: c["w"], -1.6: c["w"] * 0.72, -2.1: c["w"] * 0.5}))
    spine = F.even(np.where(deep > 0, np.abs(F.x) - width, np.abs(F.x) - deep))
    spine = smax(spine, g({-1.3: 0.08, -1.7: 0.20, -2.0: 0.29}) - F.y, 0.04)
    spine = smax(spine, F.z + a["gap"] + 0.35 * (F.y - 0.75), 0.03)
    spine = smax(spine, -2.18 - F.z, 0.05)
    # the intake: an oval that runs back into the cover
    aw, ah = g({0.2: a["w"] / 2, -0.2: a["w"] / 2 * 1.05, -0.9: 0.05}), g({0.2: a["h"] / 2, -0.2: a["h"] / 2 * 1.02, -0.9: 0.05})
    ay = g({0.2: a["y"], -0.2: a["y"] + 0.005, -0.9: c["y60"] - 0.12})
    # (narrower at the bottom for a three-cornered one)
    tri = 1 - a["tri"] * np.clip((ay - F.y) / ah, -0.6, 1)
    pod_in = superellipse(F, 0, ay, aw * tri, ah, a["n"])
    front = F.z - (a["z"] + a["rake"] * (F.y - a["y"]))
    intake = smax(smax(pod_in, front, 0.018), -0.9 - F.z, 0.05)
    # the shoulders behind the driver's head, low enough to leave a gap
    rest = superellipse(F, 0, 0.50, g({0.35: 0.27, 0.0: 0.27, -0.45: 0.20}), g({0.42: 0.10, 0.20: 0.17, 0.0: a["y"] - a["h"] / 2 - 0.50 - 0.075, -0.45: 0.24}), 3.0)
    rest = smax(smax(rest, F.z - 0.40, 0.06), -0.6 - F.z, 0.05)
    lean = a["z"] - 0.055 + 0.35 * (F.y - a["y"])
    leg = np.maximum(np.maximum(np.abs(np.abs(F.x) - a["w"] * 0.34 - a["splay"] * np.clip(0.80 - F.y, 0, 1)) - 0.011, np.abs(F.z - lean) - a["leg"]), np.maximum(F.y - a["y"], 0.55 - F.y))
    upper = smin(smin(spine, intake, a["blend"]), smin(rest, leg, 0.025), a["neck"])

    # ---- sidepods (drawn on the left, both by |x|)
    X = np.abs(F.x)
    L = type("Left", (), {})()
    L.x, L.y, L.z, L.ax, L.even = X, F.y, F.z, F.ax, F.even
    z0 = s["inlet_z"]
    out = g({z0: s["out"], z0 - 0.45: s["out"] + s["belly"], -0.70: s["out70"], -1.15: s["out115"], -1.65: s["out165"], -2.1: 0.10})
    ptop = g({z0: s["top"], z0 - 0.4: s["top"] + s["hump"], -0.70: s["top70"], -1.15: s["top115"], -1.65: s["top165"], -2.1: 0.28})
    pbot = g({z0: -0.02, -2.1: 0.0})      # (below the floor: the foot stands on it at full width, it is not rounded in)
    inn = 0.05
    # below the knee the pod is tucked in, most at the inlet: the air for the tail runs round it there
    depth = g({z0: s["undercut"] * 1.18, 0.30: s["undercut"] * 0.84, 0.15: s["undercut"] * 0.46, 0.0: s["undercut"] * 0.30, -0.45: s["undercut"] * 0.20, -0.75: s["undercut"] * 0.30, -1.5: 0.0})
    knee = g({z0: s["knee"], 0.0: s["knee"] - 0.06, -0.7: s["knee"] - 0.13, -2.1: 0.2})
    k = np.clip((knee - F.y) / 0.19, 0, 1)
    foot = np.clip((0.15 - F.y) / 0.09, 0, 1) ** 2 * g({z0: 0.05, 0.15: 0.04, -0.3: 0.0, -2.1: 0.0})
    under = np.clip((ptop - F.y) / np.maximum(ptop - 0.07, 0.05), 0, 1)
    o = np.maximum(out - depth * k * k * (3 - 2 * k) + foot - g({z0: s["slope"], -0.35: s["slope"], -1.1: s["slope_rear"], -1.7: 0.08}) * (1 - under) ** 1.6, 0.09)
    pod = superellipse(L, 0.5 * (inn + o), 0.5 * (ptop + pbot), 0.5 * (o - inn), 0.5 * (ptop - pbot), g({z0: s["n"] * 0.8, 0.2: 4.2, -0.3: 3.3, -0.8: 2.9, -1.3: 2.6, -1.7: 2.5}))
    mouth = F.z - z0 + s["chin"] * np.clip(s["mouth"] - F.y, 0, 1) + s["sweep"] * (X - 0.33) + s["lean"] * (F.y - s["top"]) + s["corner"] * np.clip(X - 0.49, 0, 1) ** 2      # (the outer corner swept well back)
    pod = np.maximum(pod, 0.070 - F.y)      # (it ends inside the floor)
    shell = pod
    pod = smax(smax(pod, mouth, 0.022), -2.02 - F.z, 0.03)
    # the gearbox and the crash structure behind
    u = d["tail"]
    arch = np.where(F.y > u["y"], u["n_top"], u["n"]).astype(np.float32)      # (round on top, squarer below)
    grow = np.clip((-1.95 - F.z) / 0.25, 0, 1)
    tail = superellipse(F, 0, g({-1.3: 0.25, -1.9: 0.29, -2.15: u["y"] - 0.006, u["end"]: u["y"]}), g({-1.3: 0.16, -1.9: 0.085, -2.15: u["w"] * 1.06, u["end"]: u["w"]}), g({-1.3: 0.17, -1.9: 0.090, -2.15: u["h"] * 0.94, u["end"]: u["h"]}), 3.6 + (arch - 3.6) * grow)
    tail = smax(smax(tail, u["end"] - F.z, 0.006), F.z + 1.2, 0.05)

    f = smin(tub, upper, 0.06)
    # the raised sides that hold the pads
    # (a low rim beside the arms, a hard step, then level beside the helmet)
    zs, hp = t.get("step_z", 0.36), t["rim_y"] + t.get("pads", 0.078)
    edge = np.interp(F.ax[2], [-0.50, -0.20, zs - 0.13, zs - 0.065, zs + 0.055, zs + 0.085], [hp - 0.05, hp + 0.004, hp, hp - 0.012, t["rim_y"] + 0.004, t["rim_y"] - 0.03]).astype(np.float32)[None, None, :]
    pads = np.maximum(np.maximum(np.abs(np.abs(F.x) - 0.196) - 0.060 - 0.13 * np.clip(edge - F.y, 0, 0.2), F.y - edge), np.maximum(F.z - zs - 0.10, -0.45 - F.z))
    f = smin(f, np.maximum(pads, 0.45 - F.y), 0.012)
    f = smin(f, pod, s["blend"])
    f = smin(f, tail, 0.05)
    # the exhaust's blister (2013: the gas is turned down to the floor beside the tyre)
    e = d["exhaust"]
    b = ((X - e["x"]) / e["w"]) ** 2 + ((F.y - e["y"]) / e["h"]) ** 2 + ((F.z - e["z"]) / e["l"]) ** 2
    f = smin(f, F.even((np.sqrt(b) - 1) * e["h"]), 0.07)
    whole = smooth = f      # (what the cuts below open up is the inside: bare carbon)
    # cooling vents in the top of the cover or the pods
    for v in d.get("gills", []):
        for k in range(v["count"]):
            zz = v["z"] - k * v["gap"]
            box = np.maximum(np.maximum(np.abs(X - v["x"]) - v["w"] / 2, np.abs(F.z - zz - 0.6 * (F.y - v["y"])) - 0.011), np.abs(F.y - v["y"]) - 0.06)
            f = smax(f, -np.maximum(box, -(f + 0.018)), 0.006)

    # ---- what is cut away: cockpit, mouths, intake, exhaust
    # (a narrow opening with a lining; below the lining's ledge the tub is hollowed out to its walls)
    edge_at = curve({0.0: 0.0, 0.022: 0.115, 0.032: 0.136, 0.09: 0.140, 0.20: 0.146, 0.45: 0.155, 0.66: 0.172, 0.78: 0.170, 0.825: 0.153, 0.850: 0.122, 0.863: 0.085, 0.870: 0.0})
    opening = edge_at(F.ax[2])
    cavity = curve({0.0: 0.0, 0.05: 0.15, 0.14: 0.200, 0.45: 0.214, 0.72: 0.208, 0.84: 0.165, 0.875: 0.0})(F.ax[2])
    hole = F.even(X - opening[None, None, :].astype(np.float32))
    hole = np.minimum(hole, np.maximum(F.even(X - cavity[None, None, :].astype(np.float32)), F.y - (t["rim_y"] - 0.050)))
    hole = np.maximum(hole, np.maximum(F.z - 0.875, 0.02 - F.z))
    hole = np.maximum(hole, 0.22 + 0.10 * np.clip((0.35 - F.z) / 0.3, 0, 1) - F.y)
    hole = np.maximum(hole, F.y - 1.2)
    f = smax(f, -hole, 0.002)      # (crisp: the lining lies over the edge)
    # the cushion behind the helmet
    # (an arched block standing upright: a flat face that leans back a little, a crisp edge round it)
    top = t["rim_y"] + 0.168
    arch = ((np.abs(F.x) / 0.158) ** 2.6 + (np.clip(F.y - 0.50, 0, 1) / (top - 0.50)) ** 2.6) ** (1 / 2.6)
    roll = smax((arch - 1) * 0.14, F.z - 0.062 + 0.16 * (F.y - 0.55), 0.010)
    roll = np.maximum(roll, np.maximum(-0.20 - F.z, 0.48 - F.y))
    f = smin(f, roll, 0.008)
    cuts = hole
    rim = s["rim"]
    throat = smax(np.maximum(shell + rim + 0.10 * np.clip(X - s["out"] + 0.16, 0, 0.16), z0 - 0.42 - F.z), 0.318 + 0.25 * np.clip(0.45 - F.z, 0, 1) - X, 0.03)
    throat = smax(throat, s["mouth"] - F.y, 0.04)      # (closed below: the air that goes under the pod)
    throat = np.maximum(throat, F.z - z0 - 0.2)
    f = smax(f, -throat, 0.010)
    bore = np.maximum(pod_in + a["rim"], np.maximum(a["z"] - 0.28 - F.z, F.z - 0.3))
    f = smax(f, -bore, 0.008)
    cuts = np.minimum(np.minimum(cuts, throat), bore)
    if a["split"]:   # a strut in the middle of the intake
        f = np.minimum(f, smax(np.maximum(np.abs(F.x) - 0.007, np.maximum(pod_in, front + 0.03)), a["z"] - 0.25 - F.z, 0.01))
    # the exhaust looks out of the blister's end into a hollow that runs down to the floor
    q = F.z - (e["z"] - 0.30 * e["l"])
    hollow = np.sqrt(((X - e["x"] - 0.030 + 0.10 * q) / (e["w"] * 0.62)) ** 2 + ((F.y - e["y"] - 0.012 - 0.22 * q) / (e["h"] * 0.72)) ** 2)
    hollow = np.maximum(F.even((hollow - 1) * e["h"] * 0.6), np.maximum(q, -q - 0.42))
    f = smax(f, -hollow, 0.012)
    whole = whole + np.maximum(np.minimum(cuts, hollow), -0.002)      # (below 0 on what a cut made, above it on the outside)
    return to_mesh(F, f, target, whole, smooth) + lining(F, f, edge_at)


def lining(F, f, opening):
    """The rubber edge round the cockpit: a thin tube that lies on the body along the opening."""
    from scipy.ndimage import gaussian_filter1d, map_coordinates
    z = np.concatenate([np.linspace(0.12, 0.80, 60), np.linspace(0.80, 0.870, 80)[1:]])
    p = np.stack([opening(z), z], 1)
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    at = np.linspace(0, s[-1], 44)
    p = np.stack([np.interp(at, s, p[:, k]) for k in (0, 1)], 1)
    t = np.gradient(p, axis=0)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    q = p + np.stack([t[:, 1], -t[:, 0]], 1) * 0.009      # (beside the edge, on the body)
    q[-1, 0] = 0
    ys = np.arange(1.0, 0.45, -0.002)
    g = lambda x, y, z: map_coordinates(f, [(x - F.ax[0][0]) / F.step, (y - F.ax[1][0]) / F.step, (z - F.ax[2][0]) / F.step], order=1)
    y = np.array([ys[np.argmax(g(np.full(len(ys), a), ys, np.full(len(ys), b)) < 0)] for a, b in q])
    y = gaussian_filter1d(y, 1.0, mode="nearest")
    c = np.stack([p[:, 0], y, p[:, 1]], 1)
    c[-1, 0] = 0
    d = np.gradient(c, axis=0)
    d[-1] = (-1, 0, 0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    side = np.cross(d, (0, 1.0, 0))
    side /= np.linalg.norm(side, axis=1, keepdims=True)
    up = np.cross(side, d)
    a = np.arange(7) / 7 * 2 * np.pi
    rows = c[:, None] + 0.0085 * np.cos(a)[None, :, None] * side[:, None] + 0.0075 * np.sin(a)[None, :, None] * up[:, None]
    return both(tube_out(grid_mesh(rows, "carbon_lining", closed=True), c))


def tube_out(m, c):
    """Turns a tube's triangles away from its middle line."""
    mid = m.v[m.f].mean(1)
    near = c[np.argmin(((mid[:, None] - c[None]) ** 2).sum(2), 1)]
    n = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]])
    bad = np.einsum("ij,ij->i", n, mid - near) < 0
    m.f[bad] = m.f[bad][:, ::-1]
    return m


def to_mesh(F, f, target, whole, smooth):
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
    # beside the cockpit's opening the light follows the body as it was before the cut, or its rounded edge looks dented
    at = ((v2 - np.array([F.ax[0][0], F.ax[1][0], F.ax[2][0]])) / F.step).T
    g = np.stack([map_coordinates(q, at, order=1, mode="nearest") for q in np.gradient(smooth, F.step)], 1)
    g[v2[:, 0] == 0, 0] = 0
    g /= np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9)
    by = (np.abs(v2[:, 0]) < 0.26) & (v2[:, 2] > 0.10) & (v2[:, 2] < 1.05) & (v2[:, 1] > 0.5)
    lid = (by[t2]).all(1) & (unit[:, 1] > 0.25) & (np.einsum("ijk,ik->ij", g[t2], unit) > 0.25).all(1)
    cn = np.where(lid[:, None, None], g[t2], np.where(odd[:, :, None], unit[:, None, :], cn))
    # what the cuts opened up is carbon; the border is cut clean through the triangles, so that it does not show their zigzag
    at = ((v2 - np.array([F.ax[0][0], F.ax[1][0], F.ax[2][0]])) / F.step).T
    s = map_coordinates(whole, at, order=1, mode="nearest") + 0.001
    s[np.abs(s) < 4e-4] = 4e-4
    V, N, inside = cut(v2[t2], cn, s[t2])
    m = Mesh(V.reshape(-1, 3), np.arange(len(V) * 3).reshape(-1, 3), np.where(inside, "carbon_inside", "body"), N.reshape(-1, 3))
    return [m, m.mirrored()]


def cut(V, N, s):
    """Triangles (corners V, normals N) cut where s changes sign -> the pieces and whether each is on the negative side."""
    neg = s < 0
    k = neg.sum(1)
    out = [(V[k == 0], N[k == 0], np.zeros((k == 0).sum(), bool)), (V[k == 3], N[k == 3], np.ones((k == 3).sum(), bool))]
    for lone, mask in ((True, k == 1), (False, k == 2)):
        v, n, q = V[mask], N[mask], s[mask]
        first = (neg[mask] == lone).argmax(1)      # the corner that is alone on its side comes first
        o = (first[:, None] + np.arange(3)) % 3
        r = np.arange(len(v))[:, None]
        v, n, q = v[r, o], n[r, o], q[r, o]
        t1, t2 = (q[:, 0] / (q[:, 0] - q[:, 1]))[:, None], (q[:, 0] / (q[:, 0] - q[:, 2]))[:, None]
        mix = lambda a: (a[:, 0], a[:, 1], a[:, 2], a[:, 0] + (a[:, 1] - a[:, 0]) * t1, a[:, 0] + (a[:, 2] - a[:, 0]) * t2)
        (a, b, c, p, w), (na, nb, nc, np_, nw) = mix(v), mix(n)
        for x, y, side in (((a, p, w), (na, np_, nw), lone), ((p, b, c), (np_, nb, nc), not lone), ((p, c, w), (np_, nc, nw), not lone)):
            out.append((np.stack(x, 1), np.stack(y, 1), np.full(len(v), side)))
    V, N, inside = (np.concatenate([o[i] for o in out]) for i in range(3))
    return V, N / np.maximum(np.linalg.norm(N, axis=2, keepdims=True), 1e-9), inside
