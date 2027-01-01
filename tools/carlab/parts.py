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
    # where the endplate stands, so that every wing ends on it and not beyond
    xe = half - 0.030
    za, zb = z0 - sweep(0.9) + 0.03, z0 - sweep(0.9) - 0.58
    flare = {"curved": 0.045, "flat": 0.0, "split": 0.03}[w["endplate"]]
    lean = lambda z, yy: xe - flare * np.clip((z - zb) / (za - zb), 0, 1) ** 1.5 + 0.012 * np.clip((0.2 - yy) / 0.15, 0, 1)
    def upto(m):
        m.v[:, 0] = np.minimum(m.v[:, 0], lean(m.v[:, 2], m.v[:, 1]) - 0.001)
        return m
    xs = np.array([0, neutral, neutral + 0.08, 0.5, 0.66, 0.80, half - 0.012])
    main = [(x, y + arch(x), z0 - sweep(x), c * (1 if x <= neutral else 1 - 0.10 * (x - neutral) / (half - neutral)), 2 if x <= neutral else 4) for x in xs]
    main[0] = (-0.0, *main[0][1:])
    m = wing(main, "carbon_wing" if w.get("dark_main", True) else "paint_wing", thick=0.10, camber=0.05)
    out += both(upto(m))
    # the flaps, each behind and above the last
    k = w["flaps"]
    step_z, rise = (0.50 - 0.04 * (k < 3)) / (k + 1.6), w["rise"] / k
    for i in range(k):
        x0 = w["inner"] + 0.018 * i + (0.03 if i == k - 1 and w.get("clipped") else 0)
        ang = w["angle"] + 6.0 * i
        fx = np.array([x0, x0 + 0.06, 0.50, 0.66, 0.80, half - 0.012])
        sec = []
        for j, x in enumerate(fx):
            t = (x - x0) / (half - x0)
            chord = (0.135 - 0.008 * i) * (0.55 if j == 0 else 1.0) * (1 + w.get("taper", 0.0) * (0.5 - t))
            tip = w.get("curl", 0.0) * max(0, t - 0.72) ** 2 * 6
            sec.append((x, y + arch(x) + 0.010 + rise * (i + 0.35) + tip, z0 - sweep(x) - c * 0.72 - step_z * i * 0.62, chord, ang * (0.45 if j == 0 else 1)))
        out += both(upto(wing(sec, f"paint_flap{i}", n=7, thick=0.07, camber=0.10)))
    # endplates
    top = w.get("plate_top", 0.282)
    shape = [(za, 0.055), (za - 0.005, 0.15), (za - 0.055, top - 0.035), (za - 0.16, top - 0.012), (zb + 0.03, top), (zb, top - 0.025), (zb + 0.03, 0.17), (zb + 0.01, 0.055)]
    if w["endplate"] == "split":  # in two pieces, the rear one further out, with a gap for the air
        out += both(plate([(za, 0.055), (za - 0.005, 0.16), (za - 0.06, top - 0.03), (za - 0.27, top - 0.01), (za - 0.30, 0.055)], lean, 0.007, "paint_endplate"))
        out += both(plate([(za - 0.24, 0.055), (za - 0.25, top - 0.005), (zb + 0.03, top + 0.008), (zb, top - 0.03), (zb + 0.02, 0.055)], lambda z, yy: xe + 0.004 + 0 * z, 0.007, "paint_endplate"))
    else:
        out += both(plate(shape, lean, 0.008, "paint_endplate"))
    out += both(flat([(half - 0.075, za - 0.03), (half, za - 0.01), (half, zb + 0.01), (half - 0.11, zb + 0.01)], 0.058, 0.006, "carbon_foot"))
    out += both(plate([(za - 0.05, 0.058), (za - 0.09, 0.098), (zb + 0.04, 0.105), (zb + 0.02, 0.058)], lambda z, yy: half - 0.004 + 0 * z, 0.006, "carbon_foot"))
    # a fence inside the plate, and the small wings on top
    out += both(plate([(za - 0.05, 0.10), (za - 0.07, 0.20), (za - 0.20, top - 0.035), (za - 0.34, top - 0.05), (za - 0.34, 0.12)], lambda z, yy: np.minimum(0.775 + 0.10 * np.clip((za - z) / 0.34, 0, 1) ** 2, lean(z, 0.2) - 0.014), 0.005, "paint_endplate2"))
    for i in range(w["cascade"]):
        x0, x1, yy, zz = (0.62, half - 0.02, top - 0.050, z0 - 0.13) if i == 0 else (0.50, 0.60, top - 0.072, z0 - 0.16)  # (up to the plate, not through it)
        out += both(upto(wing([(x0, yy, zz, 0.115, 8), (0.5 * (x0 + x1), yy + 0.003, zz - 0.01, 0.12, 11), (x1, yy, zz - 0.02, 0.125, 14)], "paint_cascade", n=6, thick=0.07, camber=0.12)))
        out += both(upto(wing([(x0 + 0.02, yy + 0.024, zz - 0.095, 0.075, 22), (x1, yy + 0.024, zz - 0.105, 0.08, 25)], "paint_cascade", n=6, thick=0.07, camber=0.12)))
        out += both(plate([(zz + 0.015, yy - 0.045), (zz - 0.01, yy + 0.022), (zz - 0.17, yy + 0.052), (zz - 0.18, yy - 0.05), (zz - 0.06, yy - 0.085)], x0, 0.005, "carbon_vane"))
    # pylons: from the nose down to the plane
    ty = n["tip_y"] - 0.020
    # (broad plates, almost upright, standing flush with the nose's sides)
    pc = w.get("pylon_chord", 0.20)
    t = np.linspace(0, 1, 7)
    zp = min(n["tip_z"] - n["plan"] * 0.9, 2.70)
    ze = min(z0 - 0.045, zp + 0.06)
    front_z = zp + (ze - zp) * t ** 2 - w.get("pylon_waist", 0.02) * np.sin(np.pi * t)
    back_z = front_z - pc * (1.45 - 0.45 * np.minimum(t * 1.6, 1) ** 0.6)
    px = n["tip_w"] / 2 * 0.96 - 0.008
    yy = ty + 0.05 + (y + 0.004 - ty - 0.05) * t
    out += both(plate(list(zip(front_z, yy)) + list(zip(back_z, yy))[::-1], lambda z, h: px + (ty - h) * w.get("pylon_flare", 0.03), 0.016, "paint_pylon"))
    return out


def rear_wing(d):
    """Everything but the flap that DRS opens, and that flap about its hinge."""
    w, r = d["rear_wing"], d["wing_rear"]
    half, top = r["half"], r["top"]
    out = []
    # The year's kind: a thick blunt nose, a deep cup, the trailing edge swept up, then a short steep flap. Level from plate to plate.
    z0, c, sp, cup = -1.80, w["chord"], w["spoon"], w.get("cup", 0.022)
    u = np.array([0.0, 0.015, 0.06, 0.16, 0.30, 0.46, 0.62, 0.78, 0.90, 1.0])
    def section(length, high, cup, thick, power):
        mid = high * u ** power - cup * np.sin(np.pi * u ** 0.75)
        t = thick * np.clip(u / 0.06, 0, 1) ** 0.5 * (1 - 0.94 * u ** 1.3) + 0.002
        return np.concatenate([np.stack([-u * length, mid + t * 0.45], 1), np.stack([-u * length, mid - t * 0.55], 1)[::-1]])
    def span(xs, prof, at, part, grow=0.0):
        g = prof.copy()
        if grow:
            k = len(g) // 2
            g[:k, 1] += grow; g[k:, 1] -= grow; g[[0, -1], 0] += grow; g[[k - 1, k], 0] -= grow
        return outward(grid_mesh(np.array([[(x, at[0] - sp * (1 - (x / half) ** 2) + yy, at[1] + zz) for zz, yy in g] for x in xs]), part, closed=True))
    main, blade = section(c, 0.084, cup, 0.034, 3.0), section(0.066, 0.080, 0.010, 0.014, 1.35)
    low, hinge = (top - 0.160, z0), (top - 0.066, z0 - c + 0.010)
    out += both(span(np.linspace(0, half - 0.004, 3 if not sp else 6), main, low, "paint_rearmain"))
    flap = both(span(np.linspace(0, half - 0.006, 2 if not sp else 5), blade, hinge, "paint_rearflap"))
    pivot = np.array([0.0, hinge[0] + 0.080, hinge[1] - 0.066])
    for m in flap:
        m.v = m.v - pivot
    for x in w.get("bands", [0.115]):      # the separators that keep the slot open
        out += both(span([x - 0.005, x + 0.005], main, low, "carbon_band", 0.005))
        g, k = main.copy(), len(main) // 2
        g[:k, 1] += 0.005; g[k:, 1] -= 0.005
        for xx, sg in ((x - 0.005, -1), (x + 0.005, 1)):       # (its two sides)
            m = grid_mesh(np.array([[(xx, low[0] - sp * (1 - (xx / half) ** 2) + yy, low[1] + zz) for zz, yy in row] for row in (g[:k], g[k:][::-1])]), "carbon_band")
            n = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]])[:, 0]
            m.f = np.where((n * sg < 0)[:, None], m.f[:, ::-1], m.f)
            out += both(m)
    # endplates: square, upright, level on top, with a step down at the back
    zf, zr = -1.800, w.get("plate_end", -2.42)
    ws, lo, hi = w.get("waist", 0.05), w.get("plate_low", 0.20), top + 0.016
    zn, nk = zr + w.get("notch_z", 0.20), w.get("notch", 0.075)
    shape = [(zf, hi), (zn, hi), (zn - 0.004, hi - nk * 0.45), (zn - 0.018, hi - nk * 0.78), (zn - 0.045, hi - nk * 0.96), (zn - 0.08, hi - nk), (zr, hi - nk), (zr, 0.40), (zr + 0.03, lo), (zf - 0.20, lo + 0.03), (zf - 0.15, 0.40),
             (zf - 0.13 - ws * 0.5, 0.50), (zf - 0.10 - ws, 0.59), (zf - 0.05 - ws * 0.35, 0.67), (zf - 0.008, 0.73), (zf, 0.77)]
    from shapely.geometry import Polygon
    p = Polygon(shape)
    for k in range(w.get("comb", 4)):      # the slits at the foot
        zz = zr + 0.055 + 0.038 * k
        p = p.difference(Polygon([(zz, lo - 0.05), (zz + 0.010, lo - 0.05), (zz + 0.022, lo + 0.17 - 0.012 * k), (zz + 0.014, lo + 0.17 - 0.012 * k)]))
    bend = w.get("louvre_bend", 0.0)
    for k in range(w["louvres"]):          # slats, straight or swept down to the front
        yy, e = hi - 0.026 - 0.0225 * k, 0.0105
        lz = [zf - 0.022 - 0.006 * k * (bend > 0), zf - 0.065, zf - 0.110, zf - 0.150 + 0.007 * k]
        ly = [yy - bend * v for v in (1.0, 0.62, 0.25, 0.0)] if bend else [yy, yy + 0.002, yy + 0.004, yy + 0.006]
        p = p.difference(Polygon([(a, v) for a, v in zip(lz, ly)] + [(a, v + e) for a, v in zip(lz[::-1], ly[::-1])]))
    ends = plate_of(p, half, 0.010, "paint_rearend")
    out += both(ends)
    # the pod that opens the flap, on its post
    y0, yp, zp = low[0] - sp, top - w.get("pod_drop", 0.062), z0 - 0.085
    a = np.arange(8) / 8 * 2 * np.pi
    out.append(outward(grid_mesh(np.array([[(0.019 * g * np.cos(v), yp + 0.021 * g * np.sin(v) + dy, zp + dz) for v in a] for dz, g, dy in ((0.062, 0.3, -0.004), (0.050, 0.8, -0.002), (0.015, 1.0, 0), (-0.035, 0.85, 0.002), (-0.085, 0.35, 0.004))]), "carbon_pod", closed=True, caps=True)))
    out.append(plate([(zp + 0.022, y0 - 0.005), (zp + 0.026, yp), (zp - 0.016, yp), (zp - 0.020, y0 - 0.010)], 0.0, 0.011, "carbon_pod"))
    out.append(strut((0, yp + 0.004, zp - 0.08), (0, hinge[0] + 0.030 - sp, hinge[1] - 0.012), 0.007, 0.007, "metal_rod", n=5))
    # beam wing, and the little wing with its bracket over the exhaust's plume
    if w["beam"]:
        out += both(wing([(x, 0.400 - 0.02 * (x < 0.1), -2.02, 0.19, 10) for x in (0, 0.2, half - 0.004)], "carbon_beam", n=7, thick=0.10, camber=0.10))
    kind = w["pylon"]
    if kind == "single":      # a thin post in the middle
        out.append(plate([(-1.96, 0.36), (-1.91, 0.62), (-1.90, low[0] - sp), (-1.99, low[0] - sp - 0.01), (-2.00, 0.62), (-2.07, 0.36)], 0.0, 0.012, "carbon_pylon"))
    seat = w.get("seat", "tall")
    if seat == "tall":       # two thin plates with a small wing across their tops
        sx, yt = 0.050, 0.60
        out += both(plate([(-2.12, 0.37), (-2.13, yt - 0.02), (-2.16, yt), (-2.27, yt + 0.02), (-2.27, yt - 0.05), (-2.20, yt - 0.06), (-2.19, 0.37)], sx, 0.006, "carbon_pylon"))
        out += both(wing([(0, yt - 0.005, -2.15, 0.12, 20), (sx + 0.02, yt - 0.005, -2.15, 0.12, 20)], "carbon_pylon", n=6, steps=1, camber=0.10))
    elif seat == "box":      # a small biplane between end plates
        out += both(plate([(-2.08, 0.37), (-2.10, 0.55), (-2.22, 0.57), (-2.23, 0.42), (-2.18, 0.37)], 0.072, 0.006, "carbon_pylon"))
        for yt, c in ((0.535, 0.105), (0.465, 0.09)):
            out += both(wing([(0, yt, -2.11, c, 18), (0.071, yt, -2.11, c, 18)], "carbon_pylon", n=6, steps=1, camber=0.10))
    else:                    # one blade with a short, wide wing low over the gearbox
        out.append(plate([(-2.04, 0.36), (-2.10, 0.50), (-2.20, 0.515), (-2.17, 0.36)], 0.0, 0.008, "carbon_pylon"))
        out += both(wing([(0, 0.505, -2.08, 0.13, 16), (0.105, 0.520, -2.10, 0.10, 16)], "carbon_pylon", n=6, steps=1, camber=0.10))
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
    edge = [(0.0, 1.34), (0.05, 1.34), (0.12, 1.24), (0.20, 1.00), (0.26, 0.86), (0.27, 0.66), (fw, 0.645), (mw - 0.03, 0.60), (mw, 0.50), (mw, -1.05), (mw - 0.03, -1.24), (0.505, -1.33), (0.50, -1.76), (0.0, -1.76)]
    out += both(flat(edge, 0.078, 0.014, "carbon_floor"))
    out += both(flat([(0, 1.36), (0.05, 1.36), (0.10, 1.28), (0.145, 1.00), (0.145, -1.72), (0, -1.72)], 0.032, 0.026, "plank"))
    # a raised lip along the edge, cut into pieces
    for k in range(f["slots"] + 1):
        a = 0.25 - k * 1.1 / (f["slots"] + 1)
        b = a - 1.1 / (f["slots"] + 1) + 0.05
        out += both(plate([(a, 0.080), (a - 0.05, 0.120), (b, 0.112), (b, 0.080)], mw - 0.004, 0.006, "carbon_floor"))
    # the diffuser: a shallow roof whose ends roll down into skirts, a lip along its rear edge, a keel in the middle and thin fences
    zs, xs = np.array([-1.72, -1.84, -1.96, -2.08, -2.20]), np.array([0.0, 0.14, 0.28, 0.39, 0.43, 0.462, 0.486, 0.500, 0.506])
    h = f.get("roof", 0.155)
    def roof(x, z):
        u = np.clip((-1.72 - z) / 0.48, 0, 1)
        return 0.080 + (h - 0.080) * u ** 1.35 - f.get("skirt", 0.06) * u * np.clip((x - 0.39) / 0.116, 0, 1) ** 2.2
    def sheet(P, part="carbon_diffuser", thick=(0, 0.010, 0)):
        for m, want in ((grid_mesh(P, part), -1), (grid_mesh(P + np.array(thick), part), 1)):
            n = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]]) @ np.array(thick)
            m.f = np.where((n * want < 0)[:, None], m.f[:, ::-1], m.f)
            out.extend(both(m))
    sheet(np.array([[(x, roof(x, z), z) for x in xs] for z in zs]))
    sheet(np.array([[(x, roof(x, -2.20) + e, -2.20 - 0.35 * e) for x in xs] for e in (-0.004, 0.030)]), thick=(0, 0.0, 0.008))
    for k in range(f["strakes"] + 1):      # (close together, either side of the keel)
        x = f.get("fence_x", 0.145) + f.get("fence_gap", 0.052) * k
        zz = np.linspace(-1.84, -2.215, 4)
        out += both(plate([(z, roof(x, z) + 0.004) for z in zz] + [(-2.235, 0.085 + 0.010 * k), (-2.20, 0.058), (-1.95, 0.046), (-1.84, 0.048)], x, 0.005, "carbon_diffuser"))
    keel = []
    for z, hw, lo in ((-1.70, 0.125, 0.034), (-1.90, 0.115, 0.040), (-2.05, 0.095, 0.060), (-2.17, 0.070, 0.095)):
        up = roof(0, z) + 0.006
        keel.append([(-hw, up, z), (-hw * 0.72, lo, z), (hw * 0.72, lo, z), (hw, up, z)])
    out.append(outward(grid_mesh(np.array(keel), "carbon_diffuser", closed=True, caps=True)))
    return out


def barge(d):
    """What guides the air from the front wheels round the sidepods: boards, slats, upright vanes with their feet, small fins."""
    b, s = d["barge"], d["pods"]
    out, h = [], b["h"]
    z = s["inlet_z"]
    n = {"single": 1, "double": 2, "triple": 3}[b["kind"]]
    # the boards, each further out and lower than the last; the outermost wears the team's colours. Their tops step down to the rear.
    for k in range(n):
        za, zb, top = 1.10 - 0.10 * k, 0.70 - 0.05 * k, h - 0.045 * (n - 1 - k) * (n > 1)
        x0, x1, teeth = 0.235 + 0.085 * k, 0.43 + 0.085 * k, b.get("teeth", 3)
        edge = [(za, 0.085), (za - 0.015, top - 0.07), (za - 0.07, top)]
        for q in range(teeth):        # (the steps)
            zq = za - 0.07 - (za - 0.07 - zb) * (q + 1) / teeth
            edge += [(zq + 0.012, top - 0.045 * q - 0.012), (zq, top - 0.045 * (q + 1))]
        edge += [(zb - 0.03, 0.085)]
        out += both(plate(edge, lambda zz, y, za=za, zb=zb, x0=x0, x1=x1: x0 + (x1 - x0) * np.clip((za - zz) / (za - zb), 0, 1) ** 1.6 + 0.10 * np.clip(0.16 - y, 0, 1), 0.007, "paint_barge" if k == n - 1 else "carbon_barge"))
    # slats between the boards and the sidepod, one above the other
    for k in range(b.get("slats", 2)):
        y = 0.135 + 0.052 * k
        out += both(wing([(0.36, y, z + 0.215 - 0.02 * k, 0.085, 5), (0.50, y + 0.004, z + 0.175 - 0.02 * k, 0.085, 7), (s["out"] + 0.02, y + 0.010, z + 0.105 - 0.02 * k, 0.075, 9)], "carbon_barge", n=6, thick=0.06, steps=1))
    # a comb of swept blades on the cockpit's side, ahead of the sidepod (what the camera over the driver sees there)
    for k in range(b.get("comb", 0)):
        zr, y, far = z + 0.70 - 0.105 * k, 0.400 + 0.014 * k, 0.455 + 0.022 * k
        out += both(wing([(0.20, y, zr, 0.085, 4), (0.5 * (0.24 + far), y + 0.006, zr - 0.050, 0.066, 6), (far, y + 0.016, zr - 0.125, 0.034, 8)], "paint_slat", n=6, thick=0.07, steps=1))
    for k in range(b.get("under", 0)):   # turning vanes that hang under the nose
        zz, yu = 1.95 - 0.20 * k, d["nose"]["under"] + 0.03
        out += both(plate([(zz, yu), (zz - 0.02, yu - 0.17), (zz - 0.05, yu - 0.23), (zz - 0.30, yu - 0.20), (zz - 0.26, yu)], lambda z, y, zz=zz: 0.085 + 0.035 * k + 0.16 * np.clip((zz - z) / 0.3, 0, 1) ** 1.6, 0.006, "carbon_barge"))
    if b.get("mouth_split", True):
        ym = 0.5 * (s["mouth"] + s["top"]) + 0.015
        zm = s["inlet_z"] - s["lean"] * (ym - s["top"]) - 0.03
        out += both(wing([(x, ym, zm - s["sweep"] * (x - 0.33), 0.10, 4) for x in (0.325, s["out"] - 0.07)], "carbon_mouth", n=5, thick=0.12, steps=1))
    # the upright vane at the corner of the sidepod, on a foot that runs inwards along the floor
    if b.get("pod_vane", True):
        x1, top, cv = s["out"] + 0.045, s["top"] - 0.012 + b.get("vane_rise", 0.0), b.get("vane_chord", 0.17)
        zv = z - s["sweep"] * (s["out"] - 0.33) + b.get("vane_z", 0.05)
        xc = s["out"] - 0.075     # (the arm that holds it starts inside the sidepod's swept corner)
        zc = z - s["sweep"] * (xc - 0.33) - s["corner"] * (xc - 0.49) ** 2 + 0.030
        lean = lambda zz, y: x1 - 0.22 * np.clip(zz - zv, 0, 1) - 0.016 * np.clip((y - top + 0.10) / 0.10, 0, 1) ** 2 - 0.085 * np.clip((0.19 - y) / 0.11, 0, 1) ** 2
        out += both(plate([(zv + cv * 0.95, 0.088), (zv + cv * 0.80, 0.13), (zv + cv * 0.62, 0.19), (zv + cv * 0.56, top - 0.05), (zv + cv * 0.46, top), (zv - cv * 0.34, top - 0.008), (zv - cv * 0.36, 0.24), (zv - cv * 0.60, 0.15), (zv - cv * 0.75, 0.088)], lean, 0.008, "paint_podvane"))
        out += both(wing([(xc, s["top"] - 0.055, zc, 0.085, 3), (x1 - 0.018, top - 0.045, zv + cv * 0.32, 0.060, 3)], "carbon_vane", n=6, steps=1, thick=0.10))
    # low fins that stand on the sidepod just behind its lip, nearly in line with the car
    for k in range(b.get("fins", 2)):
        x, zf = s["out"] - 0.105 - 0.055 * k, z - 0.060 - 0.015 * k - s["sweep"] * 0.3
        out += both(plate([(zf + 0.050, s["top"] - 0.02), (zf + 0.010, s["top"] + 0.012), (zf - 0.030, s["top"] + 0.022), (zf - 0.046, s["top"] + 0.022), (zf - 0.046, s["top"] - 0.02)], lambda zz, y, x=x, zf=zf: x + 0.14 * (zf - zz), 0.005, "paint_podfin"))
    # little fences on the floor's leading edge
    for k in range(4):
        x = 0.34 + 0.065 * k
        out += both(plate([(0.665, 0.080), (0.640, 0.120), (0.560, 0.128), (0.545, 0.080)], lambda zz, y, x=x: x + 0.30 * (0.66 - zz), 0.005, "carbon_floor"))
    return out


def mirrors(d):
    """Housings with a curved front and a flat back with the glass in it, close to the cockpit on short blades."""
    m, t = d["mirror"], d["tub"]
    x, z, y = m["x"], m["z"], m.get("y", 0.70)
    w, h, deep, sq = m.get("w", 0.072) * 1.10, m.get("h", 0.030) * 1.08, m.get("deep", 0.080), m.get("square", 0.6)
    back = z - 0.030
    u = np.array([-1.0, -0.97, -0.87, -0.68, -0.35, 0.0, 0.35, 0.60, 0.77, 0.89, 0.97, 1.0])
    rows = []
    for q in u:
        # (from above the front runs round to the ends, more so outside; the top and bottom edges stay level)
        dp = deep * (1 - 0.62 * abs(q) ** (3.2 if q < 0 else 2.2)) * (0.80 if abs(q) == 1 else 1)
        hh = h * (1 - 0.30 * abs(q) ** (3 + 7 * (1 - sq))) * (0.86 if abs(q) == 1 else 1)
        rise = m.get("rise", 0.004) * q
        rows.append([(x + w * q, y + rise + hh * b, back + dp * a) for a, b in ((0, -1.0), (0.45, -1.0), (0.82, -0.80), (0.98, -0.35), (1.0, 0.10), (0.94, 0.55), (0.74, 0.88), (0.35, 1.0), (0, 1.0))])
    out = both(outward(grid_mesh(np.array(rows), "paint_mirror", closed=True, caps=True)))
    # the back: a dark frame, and the glass set in it
    from shapely.geometry import box
    for shrink, dz, thick, part in ((1.0, 0.0005, 0.005, "carbon_mirror"), (0.80, -0.0025, 0.004, "glass_mirror")):
        a, b = w * (0.95 if shrink == 1 else 0.86), h * (0.92 if shrink == 1 else 0.72)
        g = plate_of(box(-a + 0.014, -b + 0.014, a - 0.014, b - 0.014).buffer(0.014, 4), 0.0, thick, part)
        out += both(outward(Mesh(np.stack([x + g.v[:, 2], y + g.v[:, 1] + m.get("rise", 0.004) * g.v[:, 2] / w, back + dz - g.v[:, 0]], 1), g.f, part)))
    tub = 0.245
    if m["kind"] == "stalk":      # one broad blade up from the cockpit's side
        out += both(strut((tub, t["rim_y"] - 0.035, z + 0.03), (x - w * 0.35, y - h * 0.8, z + 0.005), 0.060, 0.011, "paint_mirrorstalk", wide2=0.042))
    elif m["kind"] == "pod":      # on the sidepod's shoulder, steadied by a thin arm to the cockpit
        out += both(strut((x + w * 0.45, d["pods"]["top"] - 0.02, z - 0.13), (x + w * 0.35, y - h * 0.8, z), 0.055, 0.010, "carbon_mirror", wide2=0.038))
        out += both(strut((tub, t["rim_y"] - 0.02, z + 0.02), (x - w * 0.75, y - h * 0.3, z), 0.036, 0.009, "carbon_mirror"))
    else:                         # two thin arms, one above the other
        out += both(strut((tub, t["rim_y"] - 0.005, z + 0.015), (x - w * 0.80, y + h * 0.45, z), 0.040, 0.008, "carbon_mirror"))
        out += both(strut((tub, t["rim_y"] - 0.070, z + 0.02), (x - w * 0.30, y - h * 0.85, z), 0.040, 0.008, "carbon_mirror"))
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
        if k == 1:        # fins one above the other on the inside of the front drums
            for i in range(s.get("duct_fins", 4)):
                out += both(wing([(x0 - 0.050, y + 0.150 - 0.058 * i, z - 0.005, 0.085, 10), (x0 + 0.02, y + 0.150 - 0.058 * i, z + 0.01, 0.105, 10)], "carbon_duct", n=5, steps=1))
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


def box_at(c, size):
    v = np.array([(x, y, z) for x in (-0.5, 0.5) for y in (-0.5, 0.5) for z in (-0.5, 0.5)]) * size + np.array(c)
    f = np.array([(0, 1, 3), (0, 3, 2), (4, 6, 7), (4, 7, 5), (0, 4, 5), (0, 5, 1), (2, 3, 7), (2, 7, 6), (0, 2, 6), (0, 6, 4), (1, 5, 7), (1, 7, 3)])
    return v, f


def details(d):
    out = []
    a = d["airbox"]
    # the camera on the roll hoop, and the small ones on the nose
    y = a["y"] + a["h"] / 2
    zc = a["z"] - 0.09
    out += both(wing([(0.0, y + 0.074, zc - 0.005, 0.115, -1), (0.100, y + 0.074, zc - 0.005, 0.108, -1)], "carbon_camera", n=7, thick=0.27, camber=0, steps=1))
    out += both(wing([(0.099, y + 0.074, zc - 0.004, 0.110, -1), (0.116, y + 0.074, zc - 0.008, 0.098, -1)], "camera", n=7, thick=0.29, camber=0, steps=1))
    out.append(plate([(zc - 0.01, y - 0.02), (zc - 0.02, y + 0.07), (zc - 0.10, y + 0.07), (zc - 0.14, y - 0.02)], 0.0, 0.026, "carbon_camera"))
    if a["ears"]:            # little wings either side of the intake
        yy = a["y"] + 0.01
        out += both(wing([(a["w"] / 2 * 0.9, yy, a["z"] - 0.14, 0.085, 2), (a["w"] / 2 + 0.085, yy + 0.004, a["z"] - 0.155, 0.065, 2)], "paint_fin", n=6, thick=0.20, camber=0, steps=1))
    # the rain light in the end of the crash structure, with or without a frame round it
    u = d["tail"]
    lw, lh, dy = u["light"]
    out.append(Mesh(*box_at((0, u["y"] + dy, u["end"] - 0.002), (lw, lh, 0.014)), "lamp"))
    if u["frame"]:
        for c, s in (((0, lh / 2 + 0.004), (lw + 0.016, 0.008)), ((0, -lh / 2 - 0.004), (lw + 0.016, 0.008)), ((lw / 2 + 0.004, 0), (0.008, lh)), ((-lw / 2 - 0.004, 0), (0.008, lh))):
            out.append(Mesh(*box_at((c[0], u["y"] + dy + c[1], u["end"] - 0.006), (s[0], s[1], 0.022)), "carbon_light"))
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
        elif e in ("shoulder_fins", "shoulder_scoops"):
            yy = d["pods"]["top"]
            for k in range(4 if e == "shoulder_fins" else 3):
                zz = 0.20 - 0.062 * k
                if e == "shoulder_fins":
                    out += both(plate([(zz, yy - 0.01), (zz - 0.008, yy + 0.026), (zz - 0.040, yy + 0.036), (zz - 0.050, yy - 0.01)], lambda z, y, zz=zz: 0.345 + 0.9 * (zz - z), 0.005, "paint_fin"))
                else:
                    out += both(wing([(0.325, yy + 0.022, zz, 0.052, -24), (0.385, yy + 0.022, zz - 0.012, 0.052, -24)], "paint_fin", n=5, steps=1, thick=0.08))
                    out += both(plate([(zz - 0.005, yy - 0.01), (zz - 0.008, yy + 0.022), (zz - 0.058, yy - 0.004), (zz - 0.058, yy - 0.01)], 0.387, 0.004, "paint_fin"))
        elif e == "shelf":       # a level blade from the cockpit's side to the sidepod, over its mouth
            s, yy = d["pods"], d["tub"]["rim_y"] - 0.030
            z1 = s["inlet_z"] - s["sweep"] * (s["out"] - 0.13 - 0.33)
            out += both(wing([(0.235, yy, s["inlet_z"] + 0.155, 0.115, 2), (0.34, yy + 0.004, s["inlet_z"] + 0.105, 0.105, 2), (s["out"] - 0.13, s["top"] + 0.012, z1 + 0.055, 0.075, 3)], "paint_fin", n=7, thick=0.07, camber=0.02))
        elif e == "t_tray":
            out += both(wing([(0.16, 0.085, 1.0, 0.10, 0), (0.36, 0.085, 0.93, 0.10, 0)], "carbon_floor", n=5, steps=1))
        elif e == "antennae":
            # the tall one that the driver sees, on its foot, and two short ones behind it
            by, zm, hm = d["tub"]["bulkhead_y"], d["nose"].get("mast_z", 1.50), d["nose"].get("mast_h", 0.135)
            out.append(plate([(zm + 0.040, by - 0.02), (zm + 0.016, by + 0.022), (zm + 0.004, by + hm), (zm - 0.008, by + hm), (zm - 0.014, by + 0.022), (zm - 0.050, by - 0.02)], 0.0, 0.010, "carbon_mast"))
            for z in (1.40, 1.34):
                out.append(strut((0, by - 0.01, z), (0, by + 0.045, z - 0.01), 0.007, 0.007, "metal_pitot", n=4))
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
