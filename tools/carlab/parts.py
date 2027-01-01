"""What is bolted to the bodywork: wings, floor, bargeboards, suspension, mirrors, steering wheel, tyres and rims.
Part names: paint_* wears the livery, carbon_* is bare carbon, metal_* bare metal; the rest says what it is."""
import numpy as np

from geom import Mesh, both, curve, flat, grid_mesh, outward, plate, strut, turned, wing


def front_wing(d):
    w, r, n = d["front_wing"], d["wing_front"], d["nose"]
    out, half, neutral, y = [], r["half"], r["neutral"], r["y"]
    z0, c = w.get("z", 2.77), w["chord"]
    # the plane every car has in the middle, as the rules draw it, going over into the team's own outside
    arch = lambda x: w["arch"] * np.sin(np.pi * np.clip((x - neutral) / (half - neutral), 0, 1)) + 0.02 * np.clip((x - 0.75) / 0.15, 0, 1) ** 2
    sweep = lambda x: w.get("sweep", 0.05) * np.clip((x - 0.1) / 0.8, 0, 1) ** 1.3
    xs = np.array([0, neutral, neutral + 0.08, 0.5, 0.66, 0.80, half - 0.012])
    main = [(x, y + arch(x), z0 - sweep(x), c * (1 if x <= neutral else 1 - 0.10 * (x - neutral) / (half - neutral)), 2 if x <= neutral else 4) for x in xs]
    main[0] = (-0.0, *main[0][1:])
    m = wing(main, "carbon_wing" if w.get("dark_main", True) else "paint_wing", thick=0.10, camber=0.05)
    out += both(m)
    # the flaps, each behind and above the last
    k = w["flaps"]
    step_z, rise = (0.50 - 0.04 * (k < 3)) / (k + 1.6), w["rise"] / k
    for i in range(k):
        x0 = w["inner"] + 0.018 * i + (0.03 if i == k - 1 and w.get("clipped") else 0)
        ang = w["angle"] + 8.5 * i
        fx = np.array([x0, x0 + 0.06, 0.50, 0.66, 0.80, half - 0.012])
        sec = []
        for j, x in enumerate(fx):
            t = (x - x0) / (half - x0)
            chord = (0.135 - 0.008 * i) * (0.55 if j == 0 else 1.0) * (1 + w.get("taper", 0.0) * (0.5 - t))
            tip = w.get("curl", 0.0) * max(0, t - 0.72) ** 2 * 6
            sec.append((x, y + arch(x) + 0.014 + rise * (i + 0.55) + tip, z0 - sweep(x) - c * 0.72 - step_z * i * 0.62, chord, ang * (0.45 if j == 0 else 1)))
        out += both(wing(sec, f"paint_flap{i}", n=7, thick=0.07, camber=0.10))
    # endplates
    xe = half - 0.008
    za, zb = z0 - sweep(0.9) + 0.03, z0 - sweep(0.9) - 0.58
    flare = {"curved": 0.045, "flat": 0.0, "split": 0.03}[w["endplate"]]
    lean = lambda z, yy: xe - flare * np.clip((z - zb) / (za - zb), 0, 1) ** 1.5 + 0.012 * np.clip((0.2 - yy) / 0.15, 0, 1)
    top = y + w["rise"] + 0.095
    shape = [(za, 0.055), (za - 0.01, y + 0.045), (za - 0.16, y + 0.10), (za - 0.27, top), (zb + 0.03, top + 0.012), (zb, top - 0.03), (zb + 0.02, 0.055)]
    if w["endplate"] == "split":  # in two pieces, the rear one further out, with a gap for the air
        out += both(plate([(za, 0.055), (za - 0.01, y + 0.05), (za - 0.15, y + 0.12), (za - 0.27, top - 0.02), (za - 0.30, 0.055)], lean, 0.007, "paint_endplate"))
        out += both(plate([(za - 0.24, 0.055), (za - 0.27, top), (zb + 0.03, top + 0.02), (zb, top - 0.04), (zb + 0.02, 0.055)], lambda z, yy: xe + 0.004 + 0 * z, 0.007, "paint_endplate"))
    else:
        out += both(plate(shape, lean, 0.008, "paint_endplate"))
    out += both(flat([(half - 0.075, za - 0.03), (half, za - 0.01), (half, zb + 0.01), (half - 0.11, zb + 0.01)], 0.058, 0.006, "carbon_foot"))
    # the small wings on top
    for i in range(w["cascade"]):
        x0, x1, yy, zz = (0.60, half - 0.02, top - 0.035, z0 - 0.20) if i == 0 else (0.50, 0.58, top - 0.055, z0 - 0.14)
        out += both(wing([(x0, yy, zz, 0.105, 14), (0.5 * (x0 + x1), yy + 0.004, zz - 0.01, 0.11, 18), (x1, yy, zz - 0.02, 0.115, 22)], "paint_cascade", n=6, thick=0.07, camber=0.12))
        out += both(wing([(x0 + 0.02, yy + 0.042, zz - 0.075, 0.075, 34), (x1, yy + 0.042, zz - 0.085, 0.08, 38)], "paint_cascade", n=6, thick=0.07, camber=0.12))
        out += both(plate([(zz + 0.01, yy - 0.03), (zz - 0.02, yy + 0.03), (zz - 0.16, yy + 0.085), (zz - 0.16, yy - 0.05), (zz - 0.05, yy - 0.075)], x0, 0.005, "carbon_vane"))
    # pylons: from the nose down to the plane
    ty = n["tip_y"] - n["tip_h"] / 2 + 0.035
    zp, pc = n["tip_z"] - 0.05, w.get("pylon_chord", 0.18)
    t = np.linspace(0, 1, 7)
    zp -= n["plan"] * 0.95
    front_z = zp + (z0 - 0.05 - zp) * t ** 1.5
    back_z = front_z - pc * (1.9 - 0.9 * np.sin(np.pi * np.minimum(t * 1.25, 1) / 2))
    px = n["tip_w"] / 2 * 1.04 - 0.008
    yy = ty + 0.05 + (y + 0.004 - ty - 0.05) * t
    out += both(plate(list(zip(front_z, yy)) + list(zip(back_z, yy))[::-1], lambda z, h: px + (ty - h) * w.get("pylon_flare", 0.03), 0.016, "paint_pylon"))
    return out


def rear_wing(d):
    """Everything but the flap that DRS opens, and that flap about its hinge."""
    w, r = d["rear_wing"], d["wing_rear"]
    half, top = r["half"], r["top"]
    out = []
    z0, c, sp = -2.055, w["chord"], w["spoon"]
    low = lambda x: top - 0.082 - sp * (1 - (x / half) ** 2)
    xs = np.linspace(0, half - 0.004, 5)
    out += both(wing([(x, low(x), z0, c, w["angle"]) for x in xs], "paint_rearmain", n=9, thick=0.09, camber=0.11))
    # the flap: above and behind, turning about its rear end
    ang = np.radians(w["angle"])
    fz, fy, fc = z0 - c * np.cos(ang) + 0.020, top - 0.062, 0.105
    deg = 36
    flap = both(wing([(x, fy, fz, fc, deg) for x in np.linspace(0, half - 0.006, 3)], "paint_rearflap", n=7, thick=0.07, camber=0.08))
    pivot = np.array([0.0, fy + fc * np.sin(np.radians(deg)), fz - fc * np.cos(np.radians(deg))])
    for m in flap:
        m.v = m.v - pivot
    # endplates with their slots
    zr, zf = -2.42, -1.985
    lo = w.get("plate_low", 0.33)
    shape = [(zf, top - 0.02), (zf + 0.0, top), (zr, top), (zr, lo + 0.11), (zr + 0.09, lo), (zf - w.get("waist", 0.05), lo + 0.02), (zf - w.get("waist", 0.05) - 0.01, 0.62), (zf, 0.72)]
    from shapely.geometry import Polygon
    p = Polygon(shape)
    for k in range(w["louvres"]):
        yy = top - 0.045 - 0.030 * k
        p = p.difference(Polygon([(zf - 0.03, yy), (zf - 0.17 + 0.012 * k, yy + 0.014), (zf - 0.17 + 0.012 * k, yy + 0.021), (zf - 0.03, yy + 0.007)]))
    ends = plate_of(p, half, 0.010, "paint_rearend")
    out += both(ends)
    # beam wing and the supports
    if w["beam"]:
        out += both(wing([(x, 0.385 - 0.01 * (x < 0.1), -2.13, 0.16, 12) for x in (0, 0.2, half - 0.004)], "carbon_beam", n=7, thick=0.10, camber=0.09))
    if w["pylon"] == "single":
        out.append(plate([(-2.05, 0.36), (-2.06, top - 0.10 - sp), (-2.16, top - 0.085 - sp), (-2.22, 0.36)], 0.0, 0.014, "carbon_pylon"))
    elif w["pylon"] == "twin":
        out += both(plate([(-2.02, 0.37), (-2.06, top - 0.10 - sp * 0.9), (-2.15, top - 0.085 - sp * 0.9), (-2.15, 0.37)], lambda z, yy: 0.055 + 0.10 * (yy - 0.37), 0.010, "carbon_pylon"))
    return out, flap, pivot


def plate_of(polygon, x, thick, part):
    """plate() for an outline with holes."""
    import shapely
    p = polygon.segmentize(0.08)
    pts, f = {}, []
    for t in shapely.constrained_delaunay_triangles(p).geoms:
        f.append([pts.setdefault(tuple(np.round(c, 6)), len(pts)) for c in list(t.exterior.coords)[:3]])
    q, f = np.array(list(pts)), np.array(f)
    k = len(q)
    a = np.stack([np.full(k, x + thick / 2), q[:, 1], q[:, 0]], 1)
    b = np.stack([np.full(k, x - thick / 2), q[:, 1], q[:, 0]], 1)
    n = np.cross(a[f[:, 1]] - a[f[:, 0]], a[f[:, 2]] - a[f[:, 0]])[:, 0]
    f[n < 0] = f[n < 0][:, ::-1]
    # every edge used once is a rim; its wall follows the triangle's own turn
    edges = {}
    for t in f:
        for i, j in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            edges[(i, j)] = 1
    side = []
    for (i, j) in edges:
        if (j, i) not in edges:
            side += [[j, i, i + k], [j, i + k, j + k]]
    return Mesh(np.vstack([a, b]), np.vstack([f, f[:, ::-1] + k, np.array(side)]), part)


def floor(d):
    f, r = d["floor"], d["hub_rear"]
    out = []
    fw, mw = f["front_w"], f["mid_w"]
    edge = [(0.0, 0.92), (0.15, 0.92), (0.18, 0.62), (fw - 0.10, 0.56), (fw, 0.50), (mw, 0.30), (mw, -0.9), (mw - 0.03, -1.22), (0.505, -1.33), (0.50, -1.76), (0.0, -1.76)]
    out += both(flat(edge, 0.052, 0.014, "carbon_floor"))
    out += both(flat([(0, 0.90), (0.145, 0.90), (0.145, -1.72), (0, -1.72)], 0.032, 0.026, "plank"))
    # a raised lip along the edge, cut into pieces
    for k in range(f["slots"] + 1):
        a = 0.25 - k * 1.1 / (f["slots"] + 1)
        b = a - 1.1 / (f["slots"] + 1) + 0.05
        out += both(plate([(a, 0.055), (a - 0.03, 0.088), (b, 0.088), (b, 0.055)], mw - 0.004, 0.006, "carbon_floor"))
    # the diffuser rises behind the axle
    zs = np.array([-1.72, -1.85, -2.0, -2.14])
    ys = np.array([0.058, 0.090, 0.140, 0.185])
    P = np.array([[(x, yy, z) for x in (0.0, 0.17, 0.34, 0.50)] for z, yy in zip(zs, ys)])
    under = grid_mesh(P, "carbon_diffuser")
    P2 = P.copy(); P2[..., 1] += 0.010
    over = grid_mesh(P2, "carbon_diffuser", flip=True)
    for m, want in ((under, -1), (over, 1)):
        n = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]])[:, 1].sum()
        if n * want < 0:
            m.f = m.f[:, ::-1]
        out += both(m)
    for x in [0.50] + [0.16 + 0.12 * k for k in range(f["strakes"])]:
        out += both(plate([(-1.72, 0.045), (-1.72, 0.062), (-2.14, 0.198), (-2.16, 0.19), (-2.14, 0.075), (-1.95, 0.045)], x, 0.007, "carbon_diffuser"))
    out += both(wing([(0.0, 0.212, -2.10, 0.05, 30), (0.49, 0.212, -2.10, 0.05, 30)], "carbon_diffuser", n=5, steps=1))
    return out


def barge(d):
    b, s = d["barge"], d["pods"]
    out, h = [], b["h"]
    z = s["inlet_z"]
    if b["kind"] in ("single", "double"):
        out += both(plate([(1.02, 0.07), (0.98, h - 0.05), (0.90, h), (0.66, h * 0.72), (0.58, 0.07)], lambda zz, y: 0.27 + 0.30 * np.clip((1.02 - zz) / 0.45, 0, 1) ** 1.4, 0.006, "carbon_barge"))
    if b["kind"] in ("double", "triple"):
        for k in range(2 if b["kind"] == "double" else 3):
            dz, dh = 0.11 * k, 0.05 * k
            out += both(plate([(1.16 - dz, 0.10), (1.14 - dz, h - 0.02 - dh), (1.05 - dz, h + 0.01 - dh), (0.90 - dz, h * 0.6 - dh), (0.88 - dz, 0.10)], lambda zz, y, k=k: 0.20 + 0.07 * k + 0.18 * np.clip((1.16 - 0.11 * k - zz) / 0.3, 0, 1) ** 1.5, 0.006, "carbon_barge"))
    for k in range(b.get("under", 0)):   # turning vanes that hang under the nose
        zz, yu = 1.95 - 0.20 * k, d["nose"]["under"] + 0.03
        out += both(plate([(zz, yu), (zz - 0.02, yu - 0.17), (zz - 0.05, yu - 0.23), (zz - 0.30, yu - 0.20), (zz - 0.26, yu)], lambda z, y, zz=zz: 0.085 + 0.035 * k + 0.16 * np.clip((zz - z) / 0.3, 0, 1) ** 1.6, 0.006, "carbon_barge"))
    # the upright vane at the corner of the sidepod
    x1 = s["out"] + 0.055
    if b.get("mouth_split", True):
        ym = 0.5 * (s["mouth"] + s["top"]) + 0.015
        zm = s["inlet_z"] - s["lean"] * (ym - s["top"]) - 0.03
        out += both(wing([(x, ym, zm - s["sweep"] * (x - 0.33), 0.10, 4) for x in (0.345, s["out"] - 0.03)], "carbon_mouth", n=5, thick=0.12, steps=1))
    if b.get("pod_vane", True):
        top = s["top"] + b.get("vane_rise", 0.0)
        out += both(plate([(z + 0.03, 0.06), (z + 0.055, 0.22), (z + 0.075, top - 0.06), (z + 0.05, top), (z - 0.02, top), (z - 0.005, top - 0.10), (z - 0.03, 0.22), (z - 0.075, 0.06)], lambda zz, y: x1 - 0.25 * np.clip(zz - z, 0, 1), 0.008, "paint_podvane"))
        out += both(wing([(s["out"] - 0.03, top - 0.006, z + 0.04, 0.085, 2), (x1, top - 0.006, z + 0.045, 0.085, 2)], "paint_podvane", n=5, steps=1))
    return out


def mirrors(d):
    m, t = d["mirror"], d["tub"]
    x, z, y = m["x"], m["z"], m.get("y", 0.70)
    n = 12
    a = np.arange(n) / n * 2 * np.pi
    sq = lambda c, k: np.sign(c) * np.abs(c) ** k
    rows = []
    for dz, k in ((0.05, 0.25), (0.045, 0.62), (0.02, 0.92), (-0.02, 1.0), (-0.045, 0.97)):
        rows.append(np.stack([x + 0.072 * k * sq(np.cos(a), 0.6), y + 0.030 * k * sq(np.sin(a), 0.6), np.full(n, z + dz)], 1))
    out = both(outward(grid_mesh(np.array(rows), "paint_mirror", closed=True, caps=True)))
    if m["kind"] == "stalk":
        out += both(strut((0.24, t["rim_y"] - 0.03, z + 0.02), (x - 0.03, y - 0.02, z), 0.045, 0.010, "carbon_mirror", wide2=0.03))
    elif m["kind"] == "pod":    # standing on the sidepod
        out += both(strut((x + 0.02, d["pods"]["top"] - 0.02, z - 0.16), (x + 0.01, y - 0.02, z), 0.05, 0.010, "carbon_mirror", wide2=0.03))
        out += both(strut((0.25, t["rim_y"] - 0.01, z + 0.02), (x - 0.05, y, z), 0.03, 0.008, "carbon_mirror"))
    else:                       # a hoop over and under
        out += both(strut((0.24, t["rim_y"] + 0.0, z + 0.02), (x - 0.06, y + 0.012, z), 0.04, 0.008, "carbon_mirror"))
        out += both(strut((0.25, t["rim_y"] - 0.07, z + 0.02), (x - 0.03, y - 0.022, z), 0.04, 0.008, "carbon_mirror"))
    return out


def suspension(d):
    s, t = d["suspension"], d["tub"]
    out = []
    fx, fy, fz = d["hub_front"]
    rx, ry, rz = d["hub_rear"]
    ix, yu, an = t["front_w"] / 2 - 0.02, s["upper_front_y"], s["anhedral"]
    hub = fx - 0.155
    c = "carbon_arm"
    arms = [((ix, yu + an, fz + 0.22), (hub, fy + 0.125, fz + 0.01)), ((ix + 0.01, yu + an - 0.01, fz - 0.26), (hub, fy + 0.125, fz - 0.01)),
            ((ix - 0.04, t["under_front"] + 0.02, fz + 0.20), (hub, fy - 0.135, fz + 0.01)), ((ix - 0.02, t["under_front"] - 0.005, fz - 0.33), (hub, fy - 0.135, fz - 0.01))]
    out += [m for a, b in arms for m in both(strut(a, b, 0.055, 0.015, c))]
    rod = ((ix + 0.0, t["bulkhead_y"] - 0.04, fz + 0.02), (hub, fy - 0.105, fz + 0.02)) if s["front_rod"] == "push" else ((ix - 0.03, t["under_front"] + 0.03, fz + 0.03), (hub, fy + 0.11, fz + 0.03))
    out += both(strut(*rod, 0.035, 0.015, c)) + both(strut((ix, yu + an - 0.03, fz + 0.10), (hub, fy + 0.10, fz + 0.10), 0.035, 0.012, c))
    hub = rx - 0.185
    for a, b in [((0.11, 0.37, rz + 0.30), (hub, ry + 0.135, rz + 0.02)), ((0.09, 0.37, rz - 0.20), (hub, ry + 0.135, rz - 0.02)),
                 ((0.13, 0.20, rz + 0.34), (hub, ry - 0.145, rz + 0.02)), ((0.09, 0.21, rz - 0.16), (hub, ry - 0.145, rz - 0.02))]:
        out += both(strut(a, b, 0.055, 0.016, c))
    rod = ((0.13, 0.17, rz + 0.12), (hub, ry + 0.12, rz + 0.06)) if s["rear_rod"] == "pull" else ((0.12, 0.46, rz + 0.12), (hub, ry - 0.12, rz + 0.06))
    out += both(strut(*rod, 0.032, 0.015, c)) + both(strut((0.08, 0.30, rz), (hub, ry, rz), 0.11, 0.022, c))
    # brake ducts: a drum and a scoop
    for (x, y, z), rad, k in ((d["hub_front"], 0.155, 1), (d["hub_rear"], 0.150, 2)):
        x0 = x - (0.175 if k == 1 else 0.215)
        drum = turned([(x0 + 0.01, 0.0), (x0, rad * 0.85), (x0 + 0.02, rad), (x0 + 0.13, rad)], 20, "carbon_duct", (0, y, z))
        out += both(face_from(drum, (x0 + 0.1, y, z)))
        sc = s.get("scoop", 1.0)
        out += both(plate([(z + rad + 0.055 * sc, y - 0.07), (z + rad + 0.04 * sc, y + 0.10 * sc), (z + 0.05, y + 0.15), (z + 0.05, y - 0.12)], x0 + 0.012, 0.055, "carbon_duct"))
        if k == 2:
            for i in range(3):
                out += both(wing([(x0 - 0.045, y + 0.14 - 0.10 * i, z - 0.02, 0.10, 18), (x0 + 0.02, y + 0.14 - 0.10 * i, z - 0.02, 0.11, 18)], "carbon_duct", n=5, steps=1))
    return out


def face_from(m, p):
    """Turns each triangle away from the point (good enough for a drum)."""
    c, n = m.v[m.f].mean(1) - np.array(p), np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]])
    bad = np.einsum("ij,ij->i", c, n) < 0
    m.f[bad] = m.f[bad][:, ::-1]
    return m


def details(d):
    out = []
    a = d["airbox"]
    # the camera on the roll hoop, and the small ones on the nose
    y = a["y"] + a["h"] / 2
    zc = a["z"] - 0.09
    out += both(wing([(0.0, y + 0.072, zc, 0.13, -2), (0.05, y + 0.074, zc - 0.005, 0.12, -2), (0.105, y + 0.080, zc - 0.02, 0.09, -2)], "carbon_camera", n=7, thick=0.26, camber=0, steps=1))
    out += both(wing([(0.104, y + 0.080, zc - 0.018, 0.093, -2), (0.116, y + 0.081, zc - 0.022, 0.085, -2)], "camera", n=7, thick=0.34, camber=0, steps=1))
    out.append(plate([(zc - 0.01, y - 0.02), (zc - 0.02, y + 0.07), (zc - 0.10, y + 0.07), (zc - 0.14, y - 0.02)], 0.0, 0.026, "carbon_camera"))
    n = d["nose"]
    out += both(wing([(n["tip_w"] / 2 - 0.01, n["tip_y"] + 0.035, n["tip_z"] - 0.32, 0.09, 0), (n["tip_w"] / 2 + 0.065, n["tip_y"] + 0.04, n["tip_z"] - 0.32, 0.09, 0)], "camera", n=6, thick=0.30, camber=0, steps=1))
    # the windscreen's lip, the pitot tube, aerials
    out.append(strut((0, d["tub"]["bulkhead_y"] - 0.01, 1.22), (0, d["tub"]["bulkhead_y"] + 0.085, 1.24), 0.012, 0.006, "metal_pitot", n=5))
    out.append(plate([(1.21, d["tub"]["bulkhead_y"] + 0.078), (1.33, d["tub"]["bulkhead_y"] + 0.080), (1.33, d["tub"]["bulkhead_y"] + 0.085), (1.21, d["tub"]["bulkhead_y"] + 0.087)], 0, 0.006, "metal_pitot"))
    c = d["cover"]
    if c["fin"]:
        ys = curve({-0.60: c["y60"], -1.10: c["y110"], -1.60: c["y160"], -2.05: c["y205"]})
        zz = np.linspace(-0.45, -2.0, 12)
        out.append(plate([(z, float(ys(z)) - 0.03) for z in zz[::-1]] + [(z, float(ys(z)) + c["fin"] * np.sin(np.pi * 0.5 * min(1, (-0.45 - z) / 0.9)) ** 1.5) for z in zz[1:]], 0.0, 0.008, "paint_fin"))
    for e in d["extras"]:
        if e == "nose_fins":
            out += both(plate([(2.25, 0.50), (2.05, 0.585), (1.80, 0.63), (1.80, 0.50)], d["nose"]["mid_w"] / 2 * 0.86, 0.008, "paint_fin"))
        elif e == "pod_winglets":
            s = d["pods"]
            out += both(wing([(0.40, s["top"] + 0.055, s["inlet_z"] - 0.10, 0.10, 8), (s["out"] - 0.02, s["top"] + 0.055, s["inlet_z"] - 0.13, 0.12, 8)], "paint_cascade", n=6, thick=0.09))
            out += both(plate([(s["inlet_z"] - 0.10, s["top"] - 0.05), (s["inlet_z"] - 0.11, s["top"] + 0.05), (s["inlet_z"] - 0.22, s["top"] + 0.07), (s["inlet_z"] - 0.24, s["top"] - 0.05)], s["out"] - 0.03, 0.007, "paint_cascade"))
        elif e == "t_tray":
            out += both(wing([(0.16, 0.085, 1.0, 0.10, 0), (0.36, 0.085, 0.93, 0.10, 0)], "carbon_floor", n=5, steps=1))
        elif e == "antennae":
            for z in (1.45, 1.38):
                out.append(strut((0, d["tub"]["bulkhead_y"] - 0.01, z), (0, d["tub"]["bulkhead_y"] + 0.06, z - 0.01), 0.006, 0.006, "metal_pitot", n=4))
    return out


def steering(d):
    """The steering wheel. Its box places the driver: see buildDriver in apps/viewer2/car_render.cpp."""
    from shapely.geometry import Polygon, box
    from shapely.ops import unary_union
    y, z = d.get("wheel_y", 0.515), 0.64
    hull = box(-0.085, -0.055, 0.085, 0.055).buffer(0.018)
    grips = unary_union([box(s * 0.118 - 0.020, -0.062, s * 0.118 + 0.020, 0.058).buffer(0.012) for s in (-1, 1)])
    bar = box(-0.13, 0.022, 0.13, 0.050).buffer(0.008)
    out = []
    for shape, thick, dz, part in ((hull, 0.030, 0.0, "wheel_face"), (unary_union([grips, bar]), 0.040, 0.0, "wheel_grip"), (box(-0.045, 0.004, 0.045, 0.045), 0.034, 0.0, "wheel_screen")):
        m = plate_of(shape.simplify(0.002), 0.0, thick, part)
        # the plate stands along x -> face the driver: (x, y, z) := (plate's z, plate's y, plate's x)
        v = np.stack([m.v[:, 2], m.v[:, 1] + y, -m.v[:, 0] + z + dz], 1)
        tilt = np.radians(18)
        vy, vz = v[:, 1] - y, v[:, 2] - z
        v[:, 1], v[:, 2] = y + vy * np.cos(tilt) - vz * np.sin(tilt), z + vz * np.cos(tilt) + vy * np.sin(tilt)
        out.append(outward(Mesh(v, m.f, part)))
    out.append(strut((0, y, z + 0.015), (0, y - 0.06, z + 0.20), 0.05, 0.05, "wheel_grip", n=8))
    return out


def wheel(d, front, rim):
    """Tyre and rim about the hub; the outside is +x. rim: {"spokes", "twin", "dish", "twist", "lobes"}
    The measures are the year's: 13 inch rims, a side wall that bulges past the tread, the spokes deep inside the barrel."""
    R, W = d["tyre_front" if front else "tyre_rear"]
    h, b = W / 2, 0.036 * W / 0.27
    r0 = 0.199 if front else 0.209                      # the rim's edge
    N = 48
    tread = [(-h, R - 0.034), (-h * 0.965, R - 0.022), (-h * 0.89, R - 0.0135), (-h * 0.70, R - 0.0065), (-h * 0.35, R - 0.0015), (0, R), (h * 0.35, R - 0.0015), (h * 0.70, R - 0.0065), (h * 0.89, R - 0.0135), (h * 0.965, R - 0.022), (h, R - 0.034)]
    t = lambda q: r0 + 0.002 + (R - 0.034 - r0 - 0.002) * q
    wall = [(h, t(1)), (h + b * 0.36, t(0.90)), (h + b * 0.74, t(0.74)), (h + b * 0.97, t(0.50)), (h + b, t(0.27)), (h + b * 0.86, t(0.10)), (h + b * 0.62, t(0.0)), (h + b * 0.40, t(-0.02))]
    out = [face_from(turned(p, N, name), (0, 0, 0)) for p, name in ((tread, "tread"), (wall, "sidewall"), ([(-x, r) for x, r in wall], "sidewall"))]
    lip = h + b * 0.60
    deep = h - 0.040 - rim["dish"] * 0.4                 # where the spokes meet the barrel
    def inside(profile, part, n=40):
        m = turned(profile, n, part)
        c = m.v[m.f].mean(1)
        nn = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]])
        if np.einsum("ij,ij->i", nn, -c * np.array([0, 1, 1]) + np.array([0.1, 0, 0])).sum() < 0:
            m.f = m.f[:, ::-1]
        return m
    out.append(inside([(lip - 0.006, r0 + 0.001), (lip, r0 - 0.003), (lip + 0.001, r0 - 0.013), (lip - 0.004, r0 - 0.020), (lip - 0.026, r0 - 0.025), (deep + 0.030, r0 - 0.029), (deep + 0.006, r0 - 0.041), (deep - 0.030, r0 - 0.043), (-h - 0.01, r0 - 0.030)], "rim", N))
    back = face_from(turned([(-lip + 0.004, r0 + 0.001), (-lip, r0 - 0.004), (-lip, r0 - 0.022), (-lip + 0.03, r0 - 0.028)], 32, "rim"), (0, 0, 0))
    out.append(back)
    rs = r0 - 0.040
    hubx, k = deep - 0.012 - rim["dish"] * 0.25, rim["spokes"]
    for i in range(k):
        for side in ((-1, 1) if rim["twin"] else (0,)):
            a0 = 2 * np.pi * i / k + side * rim["twin"] * 0.62
            a1 = a0 + rim["twist"] + side * rim["twin"] * 0.38
            rows = []
            for u, w, th in ((0.0, 0.0175, 0.012), (0.22, 0.0115, 0.012), (0.55, 0.0084, 0.0105), (0.86, 0.0082, 0.009), (1.0, 0.0145, 0.008)):
                a, r = a0 + (a1 - a0) * u, 0.058 + (rs + 0.002 - 0.058) * u
                p = np.array([hubx + (deep - hubx) * u ** 1.5 - 0.010 * np.sin(np.pi * u), r * np.cos(a), r * np.sin(a)])
                sd = np.array([0, -np.sin(a), np.cos(a)])
                up = np.array([1.0, 0, 0])
                rows.append(np.array([p + sd * w, p + sd * w * 0.45 + up * th * 0.8, p - sd * w * 0.45 + up * th * 0.8, p - sd * w, p - sd * w * 0.8 - up * th * 1.3, p + sd * w * 0.8 - up * th * 1.3]))
            out.append(outward(grid_mesh(np.array(rows), "rim", closed=True)))
    # the centre: a lobed ring, a dark well and the nut
    n = rim.get("lobes", 10)
    a = np.arange(40) / 40 * 2 * np.pi
    ring = lambda x, r, wob: np.stack([np.full(40, x), (r + wob * np.cos(n * a)) * np.cos(a), (r + wob * np.cos(n * a)) * np.sin(a)], 1)
    hub = grid_mesh(np.array([ring(hubx - 0.03, 0.071, 0.0), ring(hubx + 0.004, 0.071, 0.0025), ring(hubx + 0.013, 0.062, 0.0025), ring(hubx + 0.016, 0.050, 0.0), ring(hubx + 0.012, 0.045, 0.0)]), "rim", closed=True)
    out.append(face_from(hub, (hubx - 0.03, 0, 0)))
    out.append(inside([(hubx + 0.012, 0.045), (hubx - 0.018, 0.040), (hubx - 0.020, 0.020)], "disc", 20))
    out.append(face_from(turned([(hubx - 0.02, 0.026), (hubx + 0.018, 0.025), (hubx + 0.030, 0.021), (hubx + 0.037, 0.012), (hubx + 0.039, 0.0)], 12, "nut"), (hubx - 0.02, 0, 0)))
    # the brake inside, which closes the view through the spokes
    x0 = min(hubx - 0.045, 0.0)
    out.append(face_from(turned([(x0 - 0.07, 0.148), (x0, 0.148), (x0, 0.085), (x0 - 0.02, 0.075), (x0 - 0.02, 0.0)], 28, "disc"), (x0 - 0.05, 0, 0)))
    return out
