"""The liveries: one for each team and generation. Each is built the way a real one is: one base colour, one big shape along the car, a
title partner on the sidepod, a second large mark on the engine cover, wings in a colour of their own, then the small partners.
Colour schemes follow what the grid wore in those years; shapes, names and signs are our own.

Places: z runs forward (nose tip about 2.85, front axle 1.7, inlet 0.54, rear axle -1.5), y up, |x| out."""
import numpy as np

from paint import badge, badge_nightjar, badge_thornbury, badge_valdoro, behind_exhaust, car_number, logo, rgb, rimmed, small_marks, word

BODY, PLATE, REAR, PYLON, VANE, MIRROR = ("body",), ("paint_endplate",), ("paint_rearend",), ("paint_pylon",), ("paint_podvane",), ("paint_mirror",)
HEAT = np.array([0.055, 0.056, 0.062])


def deck(k, rows):
    """(picture, parts, side, centre, height[, tilt[, colour]])"""
    for what, parts, side, at, h, *more in rows:
        h *= 1.22 if side == "both" and h < 0.08 and parts in (BODY, REAR, PLATE) else 1.0      # (to be read from a moving camera)
        k.stamp(what, more[1] if len(more) > 1 else None, k.on(*parts), side, at, h, tilt=more[0] if more else 0)


def wing_words(k, what, h, z=2.405, x=0.60):
    """One name across the outer flaps of each side, read from the front."""
    for s in (-1, 1):
        k.stamp(what, None, k.on("paint_flap", "paint_cascade"), "top", (s * x, z), h)


def nose_top(k, d, at=0.0):
    """The upper half of the nose, ended by a level line."""
    n = d["nose"]
    return k.on("body") * k.edge(k.line([(1.0, 0.560), (1.7, 0.545), (2.3, 0.505), (n["tip_z"] - 0.1, n["tip_y"] + at - 0.03)], k.z) - k.y) * (k.N[:, 1] > -0.5)


def ribbon(top, width):
    """A band that follows a line: top = [(z, y)], width = [(z, metres)]."""
    t = np.array(sorted(top), float)
    w = np.array(sorted(width), float)
    from scipy.interpolate import PchipInterpolator
    z = np.linspace(t[0, 0], t[-1, 0], 60)
    y = PchipInterpolator(t[:, 0], t[:, 1])(z)
    d = np.interp(z, w[:, 0], w[:, 1])
    return list(zip(z, y)) + list(zip(z[::-1], (y - d)[::-1]))


def thornbury_2013(k, t, d):
    """Black, gold and a shot of red: a gold spear from the nose to the tail."""
    C = {n: rgb(h) for n, h in t["colours"].items()}
    black, gold, red, white = C["primary"], C["second"], C["accent"], C["ink"]
    body, ax, up = k.on("body"), np.abs(k.x), k.N[:, 1]
    # the spear along the flank, a fine line under it
    spine = [(2.80, 0.480), (2.2, 0.535), (1.5, 0.585), (0.95, 0.602), (0.62, 0.628), (0.30, 0.668), (0.0, 0.680), (-0.5, 0.650), (-1.2, 0.545), (-1.95, 0.405)]
    k.shape(ribbon(spine, [(-1.95, 0.0), (-0.8, 0.030), (0.3, 0.030), (0.9, 0.036), (1.5, 0.034), (2.8, 0.004)]), gold, body)
    k.shape(ribbon([(z, y - 0.046) for z, y in spine if z > 0.55], [(0.62, 0.0), (1.0, 0.009), (1.5, 0.008), (2.8, 0.002)]), gold, body & (k.z < 2.3))
    # the red block for the title partner, slanted, with its gold frame, and slashes that trail off behind it
    sl = 0.45
    block = lambda a, b, lo, hi: [(a + sl * (lo - 0.3), lo), (a + sl * (hi - 0.3), hi), (b + sl * (hi - 0.3), hi), (b + sl * (lo - 0.3), lo)]
    k.shape(block(0.36, -0.66, 0.150, 0.497), red, body & (up < 0.9), rims=[(0.007, black), (0.011, gold)], round_=0.03)
    for i, (w, lo, hi) in enumerate(((0.060, 0.175, 0.470), (0.036, 0.205, 0.440), (0.020, 0.235, 0.410))):
        a = -0.735 - 0.098 * i + 0.012 * i * i
        k.shape(block(a, a - w, lo, hi), gold if i != 1 else red, body & (up < 0.9), round_=0.008)
    # the roll hoop in red, a gold line, and the spine's gold stripe
    cap = k.line([(-1.2, 1.2), (-0.62, 0.935), (-0.30, 0.845), (0.02, 0.80), (0.3, 0.80)], k.z)
    k.put(gold, k.edge(cap - 0.016 - k.y) * body * (k.z < 0.16))
    k.put(red, k.edge(cap - k.y) * body * (k.z < 0.16))
    k.put(gold, k.edge(ax - 0.016) * body * (k.z < -0.62) * (up > 0.0))
    # the nose from above: a gold arrowhead round a black middle
    k.shape([(2.95, 0.0), (2.95, 0.19), (2.52, 0.175), (1.95, 0.0)], gold, nose_top(k, d), flat="top", round_=0.0)
    k.shape([(2.66, 0.0), (2.62, 0.085), (2.50, 0.105), (2.08, 0.0), (2.08, -0.05), (2.66, -0.05)], black, nose_top(k, d), rims=[(0.006, red)], flat="top", round_=0.0)
    # the cockpit's edge
    k.put(gold, k.edge(np.abs(k.field([(0.98, 0.0), (0.92, 0.205), (0.45, 0.235), (0.10, 0.225), (0.02, 0.0), (0.02, -0.08), (0.98, -0.08)], "top")) - 0.006) * body * (up > 0.3) * (k.y < 0.79))
    k.put(red, body * k.edge(k.y - 0.118) * (k.z < 0.5) * (k.z > -0.95))
    behind_exhaust(k, d, HEAT)
    # wings
    k.put(black, k.on("paint_wing", "paint_pylon", "paint_rearmain", "paint_podvane", "paint_fin", "paint_mirror"))
    k.put(gold, k.on("paint_wing") * k.edge(np.abs(ax - 0.30) - 0.012))
    k.put(red, k.on("paint_flap", "paint_cascade", "paint_rearflap"))
    k.put(gold, k.on("paint_cascade"))
    plate = k.on("paint_endplate")
    k.put(red, plate)
    k.put(gold, plate * k.edge(0.262 - k.y))
    k.put(gold, k.on("paint_podvane") * k.edge(0.50 - k.y))
    k.put(gold, k.on("paint_mirror") * k.edge(np.abs(k.y - 0.70) - 0.006))
    rear = k.on("paint_rearend")
    cut = k.y - 0.665 - 0.35 * (k.z + 2.1)
    k.put(red, rear)
    k.put(black, rear * k.edge(cut)), k.put(gold, rear * k.edge(np.abs(cut - 0.010) - 0.010))
    # words
    k.stamp(rimmed(word("THORNBURY", "Cinzel", weight=800, space=8), gold, black, 5), None, body, "both", (-0.94, 0.715), 0.094, tilt=14)
    k.stamp(logo("orvellan", white, sub=True), None, body, "both", (-0.150, 0.325), 0.180, limit=(k.y > 0.15) & (k.y < 0.495))
    small_marks(k)
    n = rimmed(car_number(d["number"]), gold, black, 4)
    B = badge_thornbury()
    deck(k, [
        (logo("skornvik", gold), BODY, "both", (1.30, 0.490), 0.066), (logo("hexwerk", white, red), BODY, "both", (1.90, 0.462), 0.050), (logo("solvenna", white, gold), BODY, "both", (0.98, 0.385), 0.050),
        (logo("tidoro", gold), BODY, "both", (0.70, 0.300), 0.036), (logo("tessaro", white, red), BODY, "both", (0.98, 0.300), 0.036),
        (logo("quillix", gold), BODY, "top", (0.47, 0.16), 0.050), (logo("quillix", gold), BODY, "top", (-0.47, 0.16), 0.050), (logo("aurenza", gold), BODY, "both", (-1.50, 0.500), 0.040, 10),
        (B, BODY, "both", (0.66, 0.487), 0.096, 0, gold), (logo("frenoro", white), BODY, "both", (-1.10, 0.265), 0.034), (logo("skornvik", gold), BODY, "both", (2.38, 0.452), 0.034),
        (n, BODY, "top", (0, 1.72), 0.165), (B, BODY, "top", (0, 2.72), 0.100, 0, black), (logo("orvellan", white, red), BODY, "top", (0, 2.44), 0.030), (logo("hexwerk", gold), BODY, "top", (0, 2.36), 0.030),
        (logo("skornvik", gold), BODY, "top", (0, 1.44), 0.034), (logo("solvenna", white, gold), BODY, "top", (0, 1.34), 0.034),
        (logo("orvellan", white, sub=True), REAR, "both", (-2.15, 0.560), 0.088), (logo("quillix", white), REAR, "both", (-2.16, 0.43), 0.036), (logo("hexwerk", white), REAR, "both", (-2.18, 0.375), 0.032),
        (B, REAR, "both", (-2.02, 0.815), 0.110, 0, gold), (logo("skornvik", gold), REAR, "both", (-2.22, 0.755), 0.032), (logo("solvenna", white, gold), REAR, "both", (-2.24, 0.825), 0.036),
        (logo("hexwerk", white, sub=True), PLATE, "both", (2.44, 0.185), 0.066), (logo("skornvik", red), PLATE, "both", (2.42, 0.283), 0.026),
        (logo("skornvik", gold), PYLON, "both", (2.60, 0.27), 0.044, 90), (logo("orvellan", white, red), VANE, "both", (0.585, 0.31), 0.036, 90)])
    k.stamp(word("THORNBURY", "Cinzel", weight=900, space=10), gold, k.on("paint_rearmain"), "top", (0, -1.895), 0.072)
    k.stamp(logo("orvellan", white), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for s in (-1, 1):
        k.stamp(logo("tessaro", gold), None, k.on("paint_mirror"), "front", (s * d["mirror"]["x"], 0.712), 0.018)
        k.stamp(logo("solvenna", black), None, k.on("paint_cascade"), "top", (s * 0.66, 2.47), 0.030)
    wing_words(k, logo("orvellan", white), 0.064)


def valdoro_2013(k, t, d):
    """Racing red, white sails on the engine cover, a black keel, and the thinnest green, white and red line."""
    C = {n: rgb(h) for n, h in t["colours"].items()}
    red, white, yellow, black, wine, green = C["primary"], C["second"], C["accent"], C["dark"], C["deep"], rgb("#0b8a45")
    body, ax, up = k.on("body"), np.abs(k.x), k.N[:, 1]
    # darker blades in the red, so that the big faces are not empty
    for i, (z, w, lo, hi) in enumerate(((0.44, 0.13, 0.24, 0.56), (0.25, 0.08, 0.24, 0.57), (-0.78, 0.20, 0.20, 0.52), (-1.04, 0.11, 0.20, 0.48), (-1.20, 0.05, 0.20, 0.44))):
        k.shape([(z, lo), (z - 0.16, hi), (z - 0.16 - w, hi), (z - w, lo)], wine, body & (up < 0.95), round_=0.0)
    for z, w in ((1.98, 0.13), (1.80, 0.07), (1.68, 0.03)):
        k.shape([(z, 0.34), (z - 0.12, 0.66), (z - 0.12 - w, 0.66), (z - w, 0.34)], wine, body & (up < 0.95), round_=0.0)
    # the keel: black, with a white band for the small partners and the three-coloured line on top
    low = k.line([(-2.4, 0.56), (-1.9, 0.43), (-1.35, 0.300), (-0.7, 0.205), (0.0, 0.185), (0.5, 0.20), (0.9, 0.285), (1.7, 0.440), (2.1, 0.435), (2.75, 0.395)], k.z)
    band = k.line([(-2.4, 0.0), (-1.5, 0.006), (-0.9, 0.050), (0.45, 0.056), (0.60, 0.030), (1.0, 0.014), (2.7, 0.008)], k.z)
    k.put(green, k.edge(k.y - low - band - 0.021) * body * (k.z > -1.5) * (k.z < 0.56))
    k.put(white, k.edge(k.y - low - band - 0.014) * body)
    k.put(red, k.edge(k.y - low - band - 0.007) * body * (k.z > -1.5) * (k.z < 0.56))
    k.put(white, k.edge(k.y - low - band) * body)
    k.put(black, k.edge(k.y - low) * body)
    # two sails on the engine cover
    k.shape([(0.06, 0.700), (-0.20, 0.860), (-0.42, 0.955), (-0.62, 0.965), (-1.00, 0.62), (-1.10, 0.575), (-0.55, 0.640)], white, body, rims=[(0.006, black), (0.006, yellow)], round_=0.012)
    k.shape([(-0.76, 0.90), (-0.90, 0.90), (-1.62, 0.46), (-1.72, 0.425), (-1.22, 0.545)], white, body, rims=[(0.006, black), (0.006, yellow)], round_=0.01)
    # the nose: white blades from the tip, the line down the middle
    k.shape([(3.0, 0.03), (3.0, 0.30), (2.60, 0.30), (2.42, 0.135), (1.55, 0.108), (1.95, 0.085), (2.50, 0.050)], white, nose_top(k, d, -0.01), rims=[(0.005, black)], flat="top", round_=0.0)
    for lo, hi, c in ((0.0, 0.0065, white), (0.0065, 0.0195, None)):
        for sgn, col in ((1, green), (-1, yellow)):
            k.put(c if c is not None else col, body * k.edge(np.maximum(lo - ax, ax - hi)) * (up > 0.3) * (k.z > 1.05) * (k.z < 1.58) * ((k.x * sgn) >= 0))
    k.put(white, body * k.edge(np.abs(k.field([(0.98, 0.0), (0.92, 0.205), (0.45, 0.235), (0.10, 0.225), (0.02, 0.0), (0.02, -0.08), (0.98, -0.08)], "top")) - 0.005) * (up > 0.3) * (k.y < 0.79))
    k.put(black, body * (k.z < 0.16) * k.edge(0.80 - k.y) * k.edge(-0.02 - k.z))
    behind_exhaust(k, d, HEAT)
    # wings
    k.put(white, k.on("paint_flap", "paint_rearflap"))
    k.put(red, k.on("paint_flap0", "paint_cascade", "paint_mirror", "paint_podvane"))
    k.put(black, k.on("paint_wing", "paint_rearmain"))
    k.put(red, k.on("paint_wing") * k.edge(0.34 - ax)), k.put(white, k.on("paint_wing") * k.edge(np.abs(ax - 0.345) - 0.006))
    k.put(white, k.on("paint_mirror") * k.edge(k.y - 0.712))
    vane = k.on("paint_podvane")
    k.put(white, vane * k.edge(0.505 - k.y)), k.put(green, vane * k.edge(np.abs(k.y - 0.490) - 0.006)), k.put(black, vane * k.edge(k.y - 0.19))
    plate = k.on("paint_endplate")
    k.put(red, plate)
    k.put(white, plate * k.edge(np.abs(k.y - 0.205 - 0.15 * (k.z - 2.4)) - 0.036)), k.put(black, plate * k.edge(k.y - 0.150 - 0.15 * (k.z - 2.4)))
    fin = k.on("paint_fin")
    k.put(red, fin), k.put(white, fin * k.edge(-(k.z + 1.16) - 0.55 * (k.y - 0.8)) * k.edge((k.z + 1.44) * -1 - 0.55 * (k.y - 0.8) + 0.0) * 0)
    rear = k.on("paint_rearend")
    s = k.y - 0.30 * (k.z + 2.15)
    k.put(red, rear), k.put(white, rear * k.edge(np.abs(s - 0.685) - 0.078)), k.put(black, rear * k.edge(s - 0.475))
    for o, c in ((0.0, green), (0.008, white), (0.016, red)):
        k.put(c, rear * k.edge(np.abs(s - 0.480 - o) - 0.004))
    # words
    k.stamp(logo("meridio", white, yellow), None, body, "both", (-0.20, 0.400), 0.155, limit=k.y > 0.28)
    k.stamp(word("VALDORO", "PlayfairDisplay", weight=900, space=6), red, body, "both", (-0.56, 0.770), 0.066, tilt=10)
    k.stamp(badge_valdoro(), red, body, "both", (-0.385, 0.880), 0.085)
    k.stamp(rimmed(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), white, black, 7), None, fin, "both", (-1.14, 0.795), 0.105)
    small_marks(k, (0.37, 0.545))
    num = rimmed(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), white, black, 8)
    V = badge_valdoro()
    deck(k, [
        (logo("aurenza", white, yellow, sub=True), BODY, "both", (1.28, 0.515), 0.094), (logo("hexwerk", white), BODY, "both", (1.88, 0.520), 0.046), (V, BODY, "both", (0.72, 0.475), 0.118, 0, yellow),
        (logo("skornvik", white), BODY, "both", (0.98, 0.405), 0.038), (logo("halcyra", white), BODY, "both", (0.10, 0.655), 0.040, 2), (logo("tessaro", white, yellow), BODY, "both", (2.36, 0.480), 0.042),
        (logo("solvenna", black, red), BODY, "both", (0.22, 0.215), 0.036), (logo("frenoro", black), BODY, "both", (-0.09, 0.213), 0.034), (logo("hexwerk", black, red), BODY, "both", (-0.38, 0.221), 0.034), (logo("quillix", black), BODY, "both", (-0.68, 0.231), 0.032),
        (logo("tessaro", black, red), BODY, "both", (-1.18, 0.655), 0.040, 30), (logo("solvenna", white, yellow), BODY, "both", (-0.98, 0.495), 0.040, 12),
        (num, BODY, "top", (0, 2.14), 0.150), (V, BODY, "top", (0, 2.72), 0.085, 0, yellow), (logo("meridio", white), BODY, "top", (0, 1.88), 0.032), (logo("hexwerk", white), BODY, "top", (0, 1.81), 0.032), (logo("aurenza", white), BODY, "top", (0, 1.74), 0.034),
        (logo("tessaro", white, yellow), BODY, "top", (0, 1.66), 0.032),
        (logo("tessaro", red, black, sub=True), REAR, "both", (-2.15, 0.690), 0.108, 16.7), (logo("aurenza", white, yellow), REAR, "both", (-2.17, 0.870), 0.046), (V, REAR, "both", (-2.15, 0.565), 0.060, 0, yellow),
        (logo("meridio", white), REAR, "both", (-2.17, 0.415), 0.038), (logo("halcyra", white), REAR, "both", (-2.19, 0.355), 0.032),
        (logo("aurenza", red, black), PLATE, "both", (2.44, 0.211), 0.040, 8.5), (logo("solvenna", white, yellow), PLATE, "both", (2.44, 0.122), 0.030, 8.5), (logo("hexwerk", white), PLATE, "both", (2.40, 0.282), 0.026, 8.5),
        (logo("meridio", white), PYLON, "both", (2.64, 0.27), 0.042, 90), (logo("skornvik", white), VANE, "both", (0.55, 0.33), 0.034, 90)])
    k.stamp(logo("meridio", white, yellow), None, k.on("paint_rearmain"), "top", (0, -1.895), 0.074)
    k.stamp(logo("meridio", red), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for sgn in (-1, 1):
        k.stamp(logo("halcyra", white), None, k.on("paint_mirror"), "front", (sgn * d["mirror"]["x"], 0.728), 0.015)
        k.stamp(logo("solvenna", white, yellow), None, k.on("paint_cascade"), "top", (sgn * 0.66, 2.47), 0.030)
    wing_words(k, logo("tessaro", red, black), 0.064)


def nightjar_2013(k, t, d):
    """Deep navy that turns violet below, a yellow roll hoop, and red wings with yellow edges that open along the engine cover."""
    C = {n: rgb(h) for n, h in t["colours"].items()}
    navy, red, yellow, white, violet, silver = C["primary"], C["second"], C["accent"], C["ink"], C["deep"], rgb("#c9d2e6")
    body, ax, up = k.on("body"), np.abs(k.x), k.N[:, 1]
    k.put(violet, body * np.clip((0.52 - k.y) / 0.34, 0, 1) ** 1.2 * np.clip((0.9 - k.z) / 0.5, 0, 1) * np.clip((k.z + 1.3) / 0.5, 0, 1))
    k.put(C["dark"], body * k.edge(k.y - 0.125, 0.02))
    # the roll hoop, yellow, torn into feathers at its back edge
    hoop = [(0.25, 0.70), (0.25, 1.05), (-0.46, 1.05), (-0.34, 0.905), (-0.44, 0.895), (-0.28, 0.845), (-0.36, 0.828), (-0.20, 0.785), (-0.26, 0.765), (-0.06, 0.715), (0.0, 0.70)]
    # the wing: long feathers, each with a yellow edge, the lowest the longest
    F = [((-0.30, 0.800), (-1.72, 0.500), 0.078, 0.02), ((-0.34, 0.846), (-1.62, 0.590), 0.070, 0.025), ((-0.40, 0.886), (-1.46, 0.680), 0.062, 0.02), ((-0.48, 0.926), (-1.28, 0.765), 0.052, 0.01)]
    for (z0, y0), (z1, y1), w, bow in F:
        s = np.linspace(0, 1, 24)
        mid = lambda u: (z0 + (z1 - z0) * u, y0 + (y1 - y0) * u + bow * np.sin(np.pi * u))
        up_, lo_ = [], []
        for u in s:
            z, y = mid(u)
            half = w * 0.5 * (np.sin(np.pi * min(1, u / 0.9 + 0.12)) ** 0.7 if u < 0.9 else max(0, (1 - u) / 0.1) * 0.36)
            up_.append((z, y + half)), lo_.append((z, y - half))
        k.shape(up_ + lo_[::-1], red, body, rims=[(0.009, yellow), (0.006, navy)], round_=0.0)
    k.shape(hoop, yellow, body & (k.z < 0.16), rims=[(0.007, red), (0.006, navy)], round_=0.0)
    # a red ribbon with a yellow line: along the nose, under the mirror, over the pod's shoulder
    way = [(2.45, 0.465), (1.9, 0.520), (1.3, 0.520), (0.85, 0.515), (0.52, 0.532), (0.1, 0.528), (-0.5, 0.482), (-1.0, 0.410), (-1.35, 0.350)]
    k.shape(ribbon([(z, y - 0.054) for z, y in way], [(-1.35, 0.0), (-0.5, 0.010), (1.0, 0.012), (2.45, 0.0)]), silver, body)
    k.shape(ribbon(way, [(-1.35, 0.0), (-0.5, 0.026), (0.5, 0.030), (1.3, 0.036), (2.45, 0.0)]), red, body, rims=[(0.009, yellow)], round_=0.0)
    # the nose: a yellow tip that ends in feathers, red behind
    tip = lambda o: [(3.0, 0.0), (3.0, 0.30), (2.50 - o, 0.30), (2.62 - o, 0.135), (2.44 - o, 0.120), (2.56 - o, 0.085), (2.34 - o, 0.060), (2.48 - o, 0.034), (2.20 - o, 0.0), (2.2 - o, -0.05), (3.0, -0.05)]
    k.shape(tip(0.085), red, nose_top(k, d, -0.01), flat="top", round_=0.0)
    k.shape(tip(0.0), yellow, nose_top(k, d, -0.01), rims=[(0.006, navy)], flat="top", round_=0.0)
    k.put(navy, body * (up < -0.3) * (k.z > 0.6))
    behind_exhaust(k, d, HEAT)
    # wings
    k.put(navy, k.on("paint_wing", "paint_rearmain", "paint_podvane", "paint_pylon", "paint_fin"))
    k.put(red, k.on("paint_flap", "paint_rearflap", "paint_mirror"))
    k.put(navy, k.on("paint_flap0")), k.put(yellow, k.on("paint_flap2", "paint_cascade"))
    k.put(yellow, k.on("paint_wing") * k.edge(np.abs(ax - 0.31) - 0.010))
    k.put(yellow, k.on("paint_mirror") * k.edge(k.y - d["mirror"]["y"] + 0.012))
    plate = k.on("paint_endplate")
    k.put(navy, plate)
    for o, c in ((0.030, yellow), (0.014, red)):
        k.put(c, plate * k.edge(k.y - 0.125 - o - 0.42 * (k.z - 2.36)))
    vane = k.on("paint_podvane")
    k.put(red, vane * k.edge(0.485 - k.y)), k.put(yellow, vane * k.edge(np.abs(k.y - 0.480) - 0.006))
    rear = k.on("paint_rearend")
    k.put(navy, rear)
    for i, (c, o) in enumerate(((yellow, 0.016), (red, 0.0))):
        zig = np.interp(k.z, [-2.52, -2.36, -2.33, -2.20, -2.17, -2.04, -2.01, -1.75], [0.70, 0.60, 0.68, 0.59, 0.67, 0.58, 0.66, 0.56])
        k.put(c, rear * k.edge(k.y - zig - o))
    # words
    k.stamp(logo("zevanto", white, yellow, sub=True), None, body, "both", (-0.22, 0.330), 0.172, limit=(k.y > 0.14))
    small_marks(k, (-0.46, 0.690))
    N = badge_nightjar()
    num = rimmed(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), yellow, red, 8)
    deck(k, [
        (word("NIGHTJAR", "RacingSansOne-Regular"), BODY, "both", (1.12, 0.405), 0.078, 0, white), (logo("hexwerk", white), BODY, "both", (1.82, 0.435), 0.044), (logo("solvenna", white, yellow), BODY, "both", (0.98, 0.325), 0.040),
        (logo("skornvik", white), BODY, "both", (0.20, 0.650), 0.046, 2), (logo("tessaro", white, red, sub=True), BODY, "both", (-0.80, 0.630), 0.070, 12), (logo("halcyra", silver), BODY, "both", (-0.84, 0.270), 0.038), (logo("frenoro", silver), BODY, "both", (-0.84, 0.215), 0.032),
        (logo("tidoro", white), BODY, "both", (-1.50, 0.445), 0.036, 12), (N, BODY, "both", (0.70, 0.415), 0.070, 0, yellow), (logo("aurenza", silver), BODY, "both", (1.34, 0.325), 0.032),
        (N, BODY, "both", (-0.155, 0.865), 0.062, 0, navy), (logo("zevanto", white), BODY, "both", (2.24, 0.440), 0.032),
        (num, BODY, "top", (0, 1.36), 0.150), (N, BODY, "top", (0, 2.72), 0.085, 0, navy), (logo("tessaro", white, red), BODY, "top", (0, 1.98), 0.034), (logo("skornvik", white), BODY, "top", (0, 1.90), 0.032), (logo("hexwerk", white), BODY, "top", (0, 1.82), 0.032),
        (logo("solvenna", white, yellow), BODY, "top", (0, 1.74), 0.032), (logo("halcyra", silver), BODY, "top", (0, 1.66), 0.032),
        (logo("zevanto", white, silver), REAR, "both", (-2.16, 0.855), 0.054), (logo("hexwerk", white, yellow), REAR, "both", (-2.16, 0.765), 0.040), (logo("tessaro", white, sub=True), REAR, "both", (-2.15, 0.515), 0.108), (logo("skornvik", white), REAR, "both", (-2.18, 0.405), 0.036),
        (logo("tessaro", white), PLATE, "both", (2.48, 0.135), 0.046), (logo("zevanto", white), PLATE, "both", (2.38, 0.250), 0.034),
        (logo("tessaro", white, red), PYLON, "both", (2.62, 0.26), 0.044, 90), (logo("solvenna", white, yellow), VANE, "both", (0.52, 0.33), 0.036, 90)])
    k.stamp(logo("zevanto", white, silver), None, k.on("paint_rearmain"), "top", (0, -1.895), 0.072)
    k.stamp(logo("tessaro", white), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for s in (-1, 1):
        k.stamp(logo("tidoro", white), None, k.on("paint_mirror"), "front", (s * d["mirror"]["x"], d["mirror"]["y"] + 0.010), 0.018)
        k.stamp(logo("hexwerk", navy), None, k.on("paint_cascade"), "top", (s * 0.66, 2.47), 0.030)
    wing_words(k, logo("zevanto", white), 0.056)


# ---- the other eight: each draws its own shapes, then finish() lays the words, in an ink that reads on what is under them

def under(k, parts, side, at, h, w):
    """The colour a word would lie on."""
    a, b = (k.z, k.y) if side == "both" else (k.x, k.y) if side in ("front", "back") else (k.x, k.z)
    m = k.on(*parts) & (np.abs(a - at[0]) < w / 2) & (np.abs(b - at[1]) < h / 2)
    if side == "both":
        m &= k.x > 0
    return np.median(k.c[m], 0) if m.any() else np.zeros(3)


def inks(ground, hues):
    """The name white or near black, whichever reads; the sign in the first hue that stands off the ground."""
    light = ground @ (0.30, 0.59, 0.11)
    ink = np.array([0.07, 0.075, 0.09]) if light > 0.46 else np.ones(3)
    return ink, next((h for h in hues if np.abs(h - ground).sum() > 0.75), ink)


def put_logo(k, name, hues, parts, side, at, h, tilt=0, limit=None, widest=9.0, **how):
    shape = logo(name, np.ones(3), **how).shape
    h = min(h, widest * shape[0] / shape[1])
    ground = under(k, parts, side, at, h * 0.8, h * shape[1] / shape[0] * 0.8 if tilt < 60 else h)
    ink, hue = inks(ground, hues)
    k.stamp(logo(name, ink, hue, **how), None, k.on(*parts), side, at, h, tilt=tilt, limit=limit)


def finish(k, t, d, hues, title=(-0.20, 0.35), title_h=0.16, team_word=None, team_at=(-0.92, 0.72), team_h=0.085, team_tilt=13, number=1.62, skip=(), ring=(-0.34, 0.765), flank=None, tip=True):
    """Title partner, team name, numbers, badge and the small partners, in the places the real ones use."""
    P = d["partners"]
    m, top, tz = d["mirror"], d["rear_wing"], d["nose"]["tip_z"]
    put_logo(k, P[0], hues, BODY, "both", title, title_h, limit=k.y > 0.15, sub=True)
    if team_word is not None:
        ink, _ = inks(under(k, BODY, "both", team_at, team_h, 0.4), hues)
        k.stamp(team_word, ink, k.on("body"), "both", team_at, team_h, tilt=team_tilt)
    small_marks(k, ring)
    B = badge(t["name"])
    _, hb = inks(under(k, BODY, "both", (0.69, 0.475), 0.06, 0.06), hues)
    k.stamp(B, hb, k.on("body"), "both", (0.69, 0.475), 0.095)
    n = car_number(d["number"], "BarlowCondensed-ExtraBoldItalic")
    ink, _ = inks(under(k, BODY, "top", (0, number), 0.12, 0.10), hues)
    k.stamp(n, ink, k.on("body"), "top", (0, number), 0.150)
    if tip:
        _, hb = inks(under(k, BODY, "top", (0, tz - 0.16), 0.06, 0.06), hues)
        k.stamp(B, hb, k.on("body"), "top", (0, tz - 0.16), 0.080)
    rows = [(P[1], BODY, "both", (1.28, 0.495), 0.072), (P[2], BODY, "both", (1.90, 0.475), 0.054), (P[3], BODY, "both", (0.98, 0.395), 0.050), (P[4], BODY, "both", (0.98, 0.315), 0.040), (P[5], BODY, "both", (2.34, 0.465), 0.040),
            (P[6], BODY, "both", (-1.42, 0.515), 0.044, 9), (P[7], BODY, "both", (-0.90, 0.285), 0.036), (P[3], BODY, "both", (0.12, 0.655), 0.040, 2),
            (P[1], BODY, "top", (0, number + 0.25), 0.034), (P[4], BODY, "top", (0, number + 0.32), 0.032), (P[2], BODY, "top", (0, number - 0.20), 0.034), (P[6], BODY, "top", (0, number - 0.27), 0.032),
            (P[1], REAR, "both", (-2.16, 0.790), 0.054), (P[2], REAR, "both", (-2.16, 0.700), 0.048), (P[4], REAR, "both", (-2.17, 0.440), 0.042), (P[5], REAR, "both", (-2.18, 0.375), 0.038),
            (P[2], PLATE, "both", (2.44, 0.185), 0.058), (P[5], PLATE, "both", (2.42, 0.110), 0.034), (P[3], PYLON, "both", (tz - 0.24, 0.265), 0.044, 90), (P[4], VANE, "both", (d["pods"]["inlet_z"] + 0.0, 0.32), 0.036, 90)]
    for j, (name, parts, side, at, h, *tilt) in enumerate(rows):
        if j not in skip:
            put_logo(k, name, hues, parts, side, at, h, *tilt, widest=0.44 if parts in (REAR, PLATE) else 9.0)
    put_logo(k, P[0], hues, REAR, "both", (-2.15, 0.575), 0.110, widest=0.47, sub=True)
    put_logo(k, P[0], hues, ("paint_rearmain",), "top", (0, -1.895), 0.072)
    put_logo(k, P[1], hues, ("paint_rearflap",), "back", (0, 0.968), 0.054)
    for sgn in (-1, 1):
        put_logo(k, P[3], hues, MIRROR, "front", (sgn * m["x"], m["y"] + 0.004), 0.020)
        put_logo(k, P[0], hues, ("paint_flap", "paint_cascade"), "top", (sgn * 0.60, 2.405), 0.060)


def coat(k, colours):
    """Plain colours for whole parts: {part: colour}."""
    for name, c in colours.items():
        k.put(c, k.on(name))


def setup(k, t):
    C = {n: rgb(h) for n, h in t["colours"].items()}
    return C, k.on("body"), np.abs(k.x), k.N[:, 1]


def silberwald_2013(k, t, d):
    """Silver, with one teal current from the nose to the tail."""
    C, body, ax, up = setup(k, t)
    silver, teal, pale, dark, mid = C["primary"], C["second"], C["accent"], C["dark"], C["deep"]
    wave = [(2.85, 0.440), (2.2, 0.470), (1.5, 0.450), (1.0, 0.390), (0.62, 0.375), (0.3, 0.455), (-0.1, 0.500), (-0.6, 0.440), (-1.1, 0.300), (-1.5, 0.215)]
    deep = [(2.85, 0.006), (1.5, 0.05), (0.8, 0.10), (0.3, 0.27), (-0.1, 0.345), (-0.6, 0.27), (-1.1, 0.10), (-1.5, 0.0)]
    for o, c, w in ((0.052, mid, 0.008), (0.034, teal, 0.012)):
        k.shape(ribbon([(z, y + o) for z, y in wave if z < 2.3], [(-1.5, 0.0), (-0.6, w), (1.0, w), (2.3, 0.0)]), c, body & (up < 0.9), round_=0.0)
    k.shape(ribbon(wave, deep), teal, body & (up < 0.95), rims=[(0.008, pale)], round_=0.0)
    k.shape(ribbon([(z, y - 0.045) for z, y in wave if z < 0.5], [(-1.4, 0.0), (-0.6, 0.012), (0.0, 0.016), (0.5, 0.0)]), rgb("#067a74"), body & (up < 0.95), round_=0.0)
    # graphite spine over the hood, teal line beside it
    w = k.line([(-2.2, 0.03), (-1.2, 0.045), (-0.5, 0.060), (0.1, 0.10)], k.z)
    k.put(teal, k.edge(ax - w - 0.012) * body * (k.y > 0.5) * (k.z < 0.0) * (up > -0.2)), k.put(dark, k.edge(ax - w) * body * (k.y > 0.5) * (k.z < 0.0) * (up > -0.2))
    k.shape([(3.0, 0.0), (3.0, 0.045), (2.2, 0.060), (1.15, 0.13), (1.02, 0.13), (1.5, 0.075), (2.2, 0.030), (2.5, 0.0)], teal, nose_top(k, d), flat="top", round_=0.0)
    k.put(dark, body * k.edge(k.y - 0.125))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": silver, "paint_flap": teal, "paint_flap0": silver, "paint_cascade": dark, "paint_rearflap": teal, "paint_rearmain": dark, "paint_mirror": teal, "paint_podvane": silver, "paint_pylon": silver})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(teal, plate), k.put(silver, plate * k.edge(0.235 - k.y))
    f = k.y - 0.66 + 0.10 * np.sin((k.z + 2.45) * 7)
    k.put(silver, rear), k.put(pale, rear * k.edge(f - 0.010)), k.put(teal, rear * k.edge(f)), k.put(dark, rear * k.edge(f + 0.19))
    k.put(teal, k.on("paint_podvane") * k.edge(k.y - 0.40))
    finish(k, t, d, [teal, C["ink"]], title=(-0.20, 0.330), title_h=0.150, team_word=word("SILBERWALD", "Montserrat", weight=800, space=6), team_at=(-0.86, 0.715), team_h=0.062)


def kingsmere_2013(k, t, d):
    """Bright silver, red blades that start as a line on the nose and open along the sidepod."""
    C, body, ax, up = setup(k, t)
    silver, red, black, grey = C["primary"], C["second"], C["accent"], C["deep"]
    low = k.line([(-2.3, 0.30), (-1.3, 0.20), (-0.5, 0.155), (0.5, 0.165), (0.9, 0.30), (1.7, 0.43), (2.9, 0.40)], k.z)
    k.put(black, k.edge(k.y - low) * body)
    for j, (a, b, c) in enumerate(((0.50, 0.415, red), (0.395, 0.375, black), (0.36, 0.325, red))):       # (three blades, longest on top)
        e = -1.50 + 0.34 * j
        if j:
            k.shape([(0.62, a - 0.01), (0.30, a + 0.005), (-0.35, a - 0.02), (e, b - 0.07), (-0.40, b - 0.02), (0.20, b)], c, body & (up < 0.92), round_=0.0)
    k.shape([(0.56, 0.175), (0.50, 0.500), (-0.10, 0.525), (-0.75, 0.465), (-1.62, 0.330), (-0.85, 0.345), (-0.42, 0.250), (-0.30, 0.175)], red, body & (up < 0.95), rims=[(0.008, C["ink"]), (0.007, black)], round_=0.02)
    k.shape([(0.10, 0.160), (-0.456, 0.160), (-0.616, 0.235), (-1.25, 0.317), (-1.25, 0.314), (-0.646, 0.227), (-0.496, 0.160)], red, body & (up < 0.95), round_=0.0)
    flash = [(2.80, 0.465), (2.2, 0.505), (1.5, 0.568), (0.95, 0.595), (0.58, 0.560)]
    k.shape(ribbon(flash, [(0.58, 0.060), (1.5, 0.030), (2.8, 0.003)]), red, body, round_=0.0), k.shape(ribbon([(z, y - 0.066) for z, y in flash], [(0.58, 0.012), (1.5, 0.007), (2.5, 0.0), (2.8, 0.0)]), black, body, round_=0.0)
    # the hood: red from the intake, cut off on the slant, two stripes behind
    sl = k.z + 0.9 * (k.y - 0.85)
    for a, b, c in ((1.0, -0.26, red), (-0.285, -0.315, black), (-0.345, -0.395, red), (-0.425, -0.445, red)):
        k.put(c, k.edge(np.maximum(sl - a, b - sl)) * body * k.edge(0.745 - k.y) * (k.z < 0.16))
    k.shape([(3.0, 0.075), (3.0, 0.30), (2.55, 0.30), (2.40, 0.13), (1.70, 0.10), (2.35, 0.085)], red, nose_top(k, d, 0.035), rims=[(0.006, black)], flat="top", round_=0.0)
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": silver, "paint_flap": red, "paint_flap0": silver, "paint_flap3": black, "paint_cascade": silver, "paint_rearflap": red, "paint_rearmain": black, "paint_mirror": red, "paint_podvane": silver, "paint_pylon": silver})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(silver, plate), k.put(red, plate * k.edge(k.y - 0.235 - 0.35 * (k.z - 2.42)))
    s = k.z + 0.55 * (k.y - 0.65)
    k.put(silver, rear), k.put(red, rear * k.edge(k.y - 0.655)), k.put(black, rear * k.edge(k.y - 0.490)), k.put(C["ink"], rear * k.edge(np.abs(k.y - 0.660) - 0.005)), k.put(red, rear * k.edge(s + 2.36) * k.edge(0.665 - k.y))
    k.put(red, k.on("paint_podvane") * k.edge(0.46 - k.y))
    finish(k, t, d, [red, C["ink"]], title=(-0.05, 0.365), title_h=0.165, team_word=word("KINGSMERE", "ArchivoBlack-Regular", space=4), team_at=(-0.98, 0.680), team_h=0.058, team_tilt=14)


def aldermoor_2013(k, t, d):
    """Navy below, white above, and one long line between them."""
    C, body, ax, up = setup(k, t)
    navy, white, red, sky = C["primary"], C["second"], C["accent"], C["deep"]
    line = [(2.95, 0.455), (2.3, 0.545), (1.6, 0.600), (1.0, 0.570), (0.62, 0.480), (0.25, 0.360), (-0.15, 0.265), (-0.6, 0.235), (-1.1, 0.290), (-1.6, 0.420), (-2.1, 0.620)]
    y = k.line(line, k.z)
    k.put(white, k.edge(y - k.y) * body)
    for o, w, c in ((0.0, 0.007, red), (-0.022, 0.006, sky), (-0.040, 0.003, white)):
        k.put(c, k.edge(np.abs(k.y - y - o) - w) * body)
    # the nose from above: navy with a white keel stripe; the hood navy again, parted by a slanted line
    w = k.line([(1.0, 0.10), (1.7, 0.075), (2.4, 0.055), (2.9, 0.045)], k.z)
    roof = nose_top(k, d) * (k.z > 0.96)
    k.put(navy, roof * k.edge(w - ax) * (up > 0.25)), k.put(red, roof * k.edge(np.abs(ax - w) - 0.005) * (up > 0.25)), k.put(sky, roof * k.edge(np.abs(ax - w - 0.016) - 0.004) * (up > 0.25))
    s = k.z + 0.75 * (k.y - 0.85)
    hood = body * (k.z < 0.16) * k.edge(0.735 - k.y)
    k.put(sky, hood * k.edge(-0.335 - s)), k.put(white, hood * k.edge(-0.318 - s)), k.put(red, hood * k.edge(-0.300 - s)), k.put(navy, hood * k.edge(-0.280 - s))
    k.put(C["dark"], body * k.edge(k.y - 0.125))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": navy, "paint_flap": white, "paint_flap0": navy, "paint_cascade": navy, "paint_rearflap": white, "paint_rearmain": navy, "paint_mirror": white, "paint_podvane": navy, "paint_pylon": navy, "paint_fin": navy})
    k.put(red, k.on("paint_flap") * k.edge(np.abs(ax - 0.37) - 0.008)), k.put(red, k.on("paint_fin") * k.edge(np.abs(k.z + 1.18 + 0.75 * (k.y - 0.8)) - 0.012)), k.put(white, k.on("paint_fin") * k.edge(k.z + 1.20 + 0.75 * (k.y - 0.8)))
    k.put(red, k.on("paint_podvane") * k.edge(np.abs(k.y - 0.545) - 0.006)), k.put(white, k.on("paint_podvane") * k.edge(0.552 - k.y))
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(navy, plate), k.put(white, plate * k.edge(k.y - 0.150)), k.put(red, plate * k.edge(np.abs(k.y - 0.152) - 0.005))
    f = k.y - 0.645 + 0.55 * (k.z + 2.15)
    k.put(navy, rear), k.put(white, rear * k.edge(f)), k.put(red, rear * k.edge(np.abs(f - 0.006) - 0.007)), k.put(sky, rear * k.edge(np.abs(f - 0.028) - 0.006)), k.put(navy, rear * k.edge(k.y - 0.475))
    finish(k, t, d, [red, sky, white], title=(-0.24, 0.405), title_h=0.150, team_word=word("ALDERMOOR", "Montserrat", weight=800, space=8), team_at=(-0.96, 0.655), team_h=0.056, team_tilt=14)


def vayura_2013(k, t, d):
    """White, saffron above, green wind along the side."""
    C, body, ax, up = setup(k, t)
    white, saffron, green, dark, grey = C["primary"], C["second"], C["accent"], C["dark"], C["deep"]
    # the hood and the nose in saffron, with feathered edges
    edge = k.line([(-1.9, 0.60), (-1.3, 0.685), (-0.8, 0.715), (-0.3, 0.725), (0.05, 0.765), (0.3, 0.80)], k.z)
    k.put(dark, k.edge(edge - 0.010 - k.y) * body * (k.z < 0.16)), k.put(saffron, k.edge(edge - k.y) * body * (k.z < 0.16))
    k.shape([(3.0, -0.05), (3.0, 0.32), (2.05, 0.32), (1.42, 0.165), (1.75, 0.120), (1.30, 0.075), (1.62, 0.040), (1.20, 0.0), (1.2, -0.05)], saffron, nose_top(k, d, 0.0), rims=[(0.007, dark)], flat="top", round_=0.0)
    # wind: three green curls that rise from the floor behind the inlet
    for x, top, w, c in ((0.0, 0.0, 1.0, green), (-0.30, -0.035, 0.72, saffron), (-0.56, -0.060, 0.5, green)):
        path = [(0.50 + x, 0.155), (0.34 + x, 0.185), (0.10 + x, 0.285 + top), (-0.16 + x, 0.245 + top), (-0.50 + x, 0.190), (-0.92 + x, 0.180)]
        k.shape(ribbon([(z, min(y, 0.30)) for z, y in path], [(-0.92 + x, 0.0), (-0.5 + x, 0.045 * w), (-0.1 + x, 0.085 * w), (0.2 + x, 0.095 * w), (0.50 + x, 0.03)]), c, body & (up < 0.95), rims=[(0.006, dark if c is saffron else white)], round_=0.0)
    keel = [(2.75, 0.455), (2.1, 0.460), (1.5, 0.425), (1.0, 0.340), (0.62, 0.270)]
    k.shape(ribbon(keel, [(0.62, 0.07), (1.2, 0.055), (2.0, 0.03), (2.75, 0.0)]), green, body, rims=[(0.006, dark)], round_=0.0)
    k.shape(ribbon([(z, y + 0.030) for z, y in keel], [(0.62, 0.012), (2.0, 0.008), (2.75, 0.0)]), saffron, body, round_=0.0)
    k.put(dark, body * k.edge(k.y - 0.130))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": white, "paint_flap": saffron, "paint_flap0": white, "paint_flap2": green, "paint_cascade": white, "paint_rearflap": saffron, "paint_rearmain": white, "paint_mirror": saffron, "paint_podvane": white, "paint_pylon": white, "paint_fin": saffron})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    f = k.y - 0.205 - 0.06 * np.sin((k.z - 2.2) * 12)
    k.put(white, plate), k.put(green, plate * k.edge(f)), k.put(dark, plate * k.edge(np.abs(f) - 0.004))
    f = k.y - 0.655 - 0.045 * np.sin((k.z + 2.5) * 9)
    k.put(saffron, rear), k.put(dark, rear * k.edge(f - 0.007)), k.put(white, rear * k.edge(f)), k.put(green, rear * k.edge(f + 0.150))
    k.put(green, k.on("paint_podvane") * k.edge(k.y - 0.24)), k.put(saffron, k.on("paint_podvane") * k.edge(0.53 - k.y))
    finish(k, t, d, [saffron, green], title=(-0.20, 0.425), title_h=0.150, team_word=word("VAYURA", "RacingSansOne-Regular"), team_at=(-0.80, 0.800), team_h=0.085)


def edelmatt_2013(k, t, d):
    """Graphite, a mountain line in white, one red edge."""
    C, body, ax, up = setup(k, t)
    dark, white, red, grey = C["primary"], C["second"], C["accent"], C["deep"]
    flank = body & (up < 0.95)
    # the ridge from the sidepod to the tail: a grey range behind, a white one in front with red under its slopes
    back = [(0.50, 0.15), (0.38, 0.34), (0.22, 0.28), (-0.06, 0.48), (-0.26, 0.38), (-0.52, 0.50), (-0.86, 0.36), (-1.06, 0.42), (-1.45, 0.30), (-1.6, 0.15)]
    k.shape(back, grey, flank, round_=0.0)
    ridge = [(0.52, 0.15), (0.40, 0.26), (0.28, 0.215), (0.02, 0.365), (-0.20, 0.275), (-0.42, 0.335), (-0.68, 0.245), (-0.90, 0.300), (-1.35, 0.15)]
    k.shape([(z, y + 0.016 if y > 0.16 else y) for z, y in ridge], red, flank, round_=0.0)
    k.shape(ridge, white, flank, round_=0.0)
    for z, y, w in ((0.02, 0.365, 0.11), (-0.42, 0.335, 0.08), (0.40, 0.26, 0.05)):      # (the shaded side of each peak)
        k.shape([(z, y), (z - w * 0.1, y - w * 0.9), (z - w * 0.9, 0.15), (z - w * 1.9, 0.15), (z - w * 1.1, y - w * 0.62)], rgb("#c3c8ce"), flank & (k.y > 0.15), round_=0.0)
    # a white blade from the nose along the cockpit, red beneath it
    blade = [(2.80, 0.445), (2.2, 0.518), (1.5, 0.580), (0.95, 0.606), (0.60, 0.600)]
    k.shape(ribbon(blade, [(0.60, 0.0), (1.1, 0.050), (1.8, 0.032), (2.8, 0.004)]), white, body, round_=0.0), k.shape(ribbon([(z, y - 0.056) for z, y in blade], [(0.60, 0.0), (1.1, 0.012), (1.8, 0.010), (2.8, 0.0)]), red, body, round_=0.0)
    # the hood: a white facet with a grey one behind it
    k.shape([(0.10, 0.80), (-0.12, 1.02), (-0.50, 1.02), (-0.34, 0.86), (-0.52, 0.80)], white, body & (k.z < 0.16), rims=[(0.010, red)], round_=0.0)
    k.shape([(-0.56, 1.02), (-0.40, 0.86), (-0.60, 0.79), (-0.95, 0.77), (-0.72, 0.94)], grey, body, round_=0.0)
    k.shape([(3.0, 0.0), (3.0, 0.03), (2.3, 0.075), (2.05, 0.0)], white, nose_top(k, d), flat="top", round_=0.0), k.shape([(2.02, 0.0), (2.27, 0.083), (2.22, 0.083), (1.94, 0.0)], red, nose_top(k, d), flat="top", round_=0.0)
    k.put(C["dark"], body * k.edge(k.y - 0.120))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": dark, "paint_flap": white, "paint_flap0": dark, "paint_flap2": red, "paint_cascade": dark, "paint_rearflap": white, "paint_rearmain": dark, "paint_mirror": red, "paint_podvane": dark, "paint_pylon": dark})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    zig = lambda a, b, base, h: np.interp(k.z, np.linspace(a, b, 6), base + h * np.array([0, .7, .35, 1, .3, .1]))
    f = k.y - zig(2.15, 2.75, 0.135, 0.11)
    k.put(dark, plate), k.put(red, plate * k.edge(f - 0.010)), k.put(white, plate * k.edge(f))
    f = k.y - zig(-2.5, -1.8, 0.56, 0.20)
    k.put(dark, rear), k.put(red, rear * k.edge(f - 0.014)), k.put(white, rear * k.edge(f)), k.put(dark, rear * k.edge(k.y - 0.470))
    k.put(white, k.on("paint_podvane") * k.edge(0.535 - k.y)), k.put(red, k.on("paint_podvane") * k.edge(np.abs(k.y - 0.530) - 0.006))
    finish(k, t, d, [red, white], title=(-0.18, 0.440), title_h=0.125, team_word=word("EDELMATT", "Montserrat", weight=800, space=14), team_at=(-1.02, 0.655), team_h=0.056, team_tilt=14, skip=(6,))


def falconara_2013(k, t, d):
    """Night blue, a red hood like a falcon's, gold edges, and bars like its breast."""
    C, body, ax, up = setup(k, t)
    navy, red, gold, blue, white = C["primary"], C["second"], C["accent"], C["deep"], C["ink"]
    flank = body & (up < 0.95)
    # the hood: one big red shape that comes down to the pod and points to the tail
    k.shape([(0.20, 0.70), (0.20, 1.06), (-0.60, 1.06), (-1.30, 0.80), (-1.95, 0.50), (-1.30, 0.625), (-0.90, 0.640), (-0.50, 0.720), (-0.15, 0.715)], red, body & (k.z < 0.16), rims=[(0.012, gold), (0.006, navy)], round_=0.03)
    k.shape([(-0.72, 0.880), (-1.25, 0.735), (-1.72, 0.560), (-1.25, 0.690), (-0.80, 0.780)], rgb("#a11322"), body, round_=0.0)
    # bars on the sidepod's front, thinner and thinner
    for i in range(6):
        z, w = 0.470 - 0.060 * i - 0.004 * i * i, 0.036 - 0.0052 * i
        k.shape([(z, 0.150), (z - 0.055, 0.34), (z - 0.03, 0.545), (z - 0.03 - w, 0.545), (z - 0.055 - w, 0.34), (z - w, 0.150)], gold if i % 2 == 0 else red, flank, round_=0.0)
    # blue light along the lower side, and a gold line to the tail
    k.put(blue, body * np.clip((0.30 - k.y) / 0.16, 0, 1) * np.clip((0.05 - k.z) / 0.25, 0, 1) * np.clip((k.z + 1.25) / 0.4, 0, 1) * 0.8)
    k.shape(ribbon([(0.02, 0.212), (-0.5, 0.205), (-1.0, 0.235), (-1.5, 0.310)], [(-1.5, 0.0), (-0.6, 0.014), (0.02, 0.006)]), gold, flank, round_=0.0)
    beak = [(2.95, 0.515), (2.3, 0.550), (1.6, 0.590), (1.05, 0.585), (0.72, 0.560)]
    k.shape(ribbon(beak, [(0.72, 0.0), (1.2, 0.050), (1.9, 0.058), (2.95, 0.02)]), red, body, rims=[(0.007, gold)], round_=0.0)
    k.shape([(3.0, -0.05), (3.0, 0.32), (2.62, 0.32), (2.56, 0.10), (2.30, 0.0), (2.3, -0.05)], gold, nose_top(k, d, -0.02), rims=[(0.010, red)], flat="top", round_=0.0)
    k.put(C["dark"], body * k.edge(k.y - 0.120))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": navy, "paint_flap": gold, "paint_flap0": navy, "paint_flap2": red, "paint_cascade": red, "paint_rearflap": gold, "paint_rearmain": red, "paint_mirror": gold, "paint_podvane": navy, "paint_pylon": navy})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(navy, plate), k.put(red, plate * k.edge(0.225 - k.y)), k.put(gold, plate * k.edge(np.abs(k.y - 0.225) - 0.005))
    f = k.y - 0.625 - 0.9 * (np.abs(k.z + 2.12) - 0.12) * 0.5
    k.put(red, rear), k.put(gold, rear * k.edge(f - 0.012)), k.put(navy, rear * k.edge(f))
    k.put(red, k.on("paint_podvane") * k.edge(0.50 - k.y)), k.put(gold, k.on("paint_podvane") * k.edge(np.abs(k.y - 0.495) - 0.006))
    finish(k, t, d, [gold, red, white], title=(-0.40, 0.385), title_h=0.175, team_word=word("FALCONARA", "SairaCondensed-Black", space=6, slant=0.2), team_at=(-0.84, 0.800), team_h=0.075, team_tilt=16, ring=(0.02, 0.665), skip=(7,))


def harimau_2013(k, t, d):
    """Jungle green, tiger stripes, a yellow tail."""
    C, body, ax, up = setup(k, t)
    green, yellow, deep, light, white = C["primary"], C["second"], C["accent"], C["deep"], C["ink"]
    flank = body & (up < 0.97)
    # the tail in yellow, its front edge torn by stripes
    s = k.z + 0.35 * (k.y - 0.5)
    k.put(yellow, body * k.edge(s + 1.02))
    for i, (z, top, lo, w) in enumerate(((-0.72, 0.93, 0.56, 0.085), (-0.90, 0.86, 0.46, 0.085), (-1.08, 0.80, 0.34, 0.080), (-1.26, 0.74, 0.34, 0.072), (-1.44, 0.70, 0.36, 0.062), (-1.62, 0.64, 0.36, 0.052), (-1.79, 0.58, 0.36, 0.042))):
        tiger = [(z + 0.05, top), (z - 0.01, top * 0.6 + lo * 0.4), (z + 0.025, lo), (z - w * 0.55, top * 0.45 + lo * 0.55), (z - w, top * 0.96)]
        k.shape(tiger, yellow if z > -1.0 else deep, body, round_=0.0)
    # dark stripes low on the pod, from the floor up, and one long white-edged line above them
    for i in range(7):
        z = 0.44 - 0.165 * i
        k.shape([(z, 0.12), (z - 0.055, 0.215), (z - 0.03, 0.300 - 0.008 * i), (z - 0.095, 0.225), (z - 0.085, 0.12)], deep, flank, round_=0.0)
    flow = [(2.80, 0.480), (2.2, 0.515), (1.5, 0.530), (0.9, 0.500), (0.52, 0.522), (0.1, 0.535), (-0.45, 0.500), (-0.98, 0.440)]
    k.shape(ribbon(flow, [(-0.98, 0.030), (-0.4, 0.022), (0.6, 0.016), (1.5, 0.026), (2.8, 0.0)]), yellow, body & (up < 0.9), round_=0.0), k.shape(ribbon([(z, y - 0.036) for z, y in flow], [(-0.98, 0.010), (0.6, 0.006), (1.5, 0.009), (2.5, 0.0), (2.8, 0.0)]), white, body & (up < 0.9), round_=0.0)
    for i in range(5):                                # the nose from above: claws of yellow from both sides
        z = 2.62 - 0.125 * i
        k.shape([(z, 0.34), (z - 0.03, 0.10), (z - 0.005, 0.045 + 0.006 * i), (z - 0.065, 0.10), (z - 0.075, 0.34)], yellow, nose_top(k, d), flat="top", round_=0.0)
    k.put(yellow, body * k.edge(d["nose"]["tip_z"] - 0.075 - k.z) * nose_top(k, d))
    k.put(C["dark"], body * k.edge(k.y - 0.120))
    k.put(light, body * (k.z < 0.16) * k.edge(0.805 - k.y) * k.edge(-0.20 - k.z)), k.put(yellow, body * (k.z < 0.16) * k.edge(0.80 - k.y) * k.edge(np.abs(k.z + 0.215) - 0.010))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": green, "paint_flap": yellow, "paint_cascade": green, "paint_rearflap": yellow, "paint_rearmain": green, "paint_mirror": yellow, "paint_podvane": green, "paint_pylon": green})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(yellow, plate), k.put(green, rear)
    for i in range(4):
        k.put(deep, plate * k.edge(np.abs(k.z - 2.72 + 0.045 * i + 0.25 * (k.y - 0.2)) - 0.009 * np.clip((k.y - 0.06) / 0.1, 0, 1)))
    k.put(yellow, rear * k.edge(0.685 - k.y))
    for i in range(6):
        z = -1.86 - 0.112 * i
        k.put(deep, rear * k.edge(np.abs(k.z - z + 0.30 * (k.y - 0.9)) - 0.026 * np.clip((k.y - 0.835) / 0.16, 0, 1)) * (k.y > 0.835))
    k.put(yellow, k.on("paint_podvane") * k.edge(0.49 - k.y))
    finish(k, t, d, [yellow, white, deep], title=(-0.26, 0.390), title_h=0.165, team_word=word("HARIMAU", "ArchivoBlack-Regular", slant=0.1), team_at=(-0.48, 0.690), team_h=0.056, team_tilt=6, skip=(6, 7), ring=(-0.10, 0.700))


def zarya_2013(k, t, d):
    """Black, and a dawn in red that spreads from the front of the car."""
    C, body, ax, up = setup(k, t)
    black, red, white, orange = C["primary"], C["second"], C["accent"], C["deep"]
    flank = body & (up < 0.97)
    # above: red from nose to tail. Its lower edge: long rays
    y = k.line([(3.0, 0.400), (2.3, 0.460), (1.6, 0.490), (1.0, 0.470), (0.55, 0.475), (0.0, 0.500), (-0.6, 0.520), (-1.2, 0.560), (-1.8, 0.60), (-2.3, 0.62)], k.z)
    k.put(red, k.edge(y - k.y) * body)
    c0 = (0.95, 0.300)
    for i, (a0, a1, far, c) in enumerate(((11.0, 6.4, 1.95, red), (5.2, 3.6, 1.80, white), (1.6, -1.2, 1.75, red), (-2.6, -3.5, 1.5, orange), (-5.0, -7.0, 1.25, red))):
        p = lambda r, a: (c0[0] - r * np.cos(np.radians(a)), c0[1] + r * np.sin(np.radians(a)))
        if i not in (1, 2):                           # (those two would lie under the title partner)
            k.shape([p(0.40, (a0 + a1) / 2), p(far * 0.7, a0), p(far, (a0 + a1) / 2), p(far * 0.7, a1)], c, flank & (k.z < 0.57), round_=0.0)
    k.shape(ribbon([(2.75, 0.440), (2.0, 0.458), (1.3, 0.445), (0.62, 0.430)], [(0.62, 0.016), (1.5, 0.012), (2.75, 0.0)]), white, body, round_=0.0)
    # the hood: black again with a white line, so that the red reads as a band of light
    e = k.line([(-1.9, 0.68), (-1.3, 0.715), (-0.8, 0.765), (-0.3, 0.800), (0.1, 0.80)], k.z)
    k.put(white, k.edge(e - 0.010 - k.y) * body * (k.z < 0.16)), k.put(black, k.edge(e - k.y) * body * (k.z < 0.16))
    k.shape([(3.0, 0.0), (3.0, 0.16), (2.5, 0.115), (1.9, 0.04), (1.35, 0.0)], black, nose_top(k, d), rims=[(0.008, white)], flat="top", round_=0.0)
    k.put(C["dark"], body * k.edge(k.y - 0.120))
    behind_exhaust(k, d, HEAT)
    coat(k, {"paint_wing": black, "paint_flap": red, "paint_cascade": white, "paint_rearflap": red, "paint_rearmain": black, "paint_mirror": white, "paint_podvane": black, "paint_pylon": black, "paint_fin": red})
    plate, rear = k.on("paint_endplate"), k.on("paint_rearend")
    k.put(black, plate), k.put(red, plate * k.edge(0.235 - k.y)), k.put(white, plate * k.edge(np.abs(k.y - 0.235) - 0.004))
    ang = np.degrees(np.arctan2(k.y - 0.47, k.z + 2.62))
    k.put(black, rear)
    k.put(red, rear * (ang % 24 < 12) * (k.y > 0.645)), k.put(white, rear * k.edge(np.abs(k.y - 0.645) - 0.005))
    k.put(red, k.on("paint_podvane") * k.edge(0.49 - k.y)), k.put(white, k.on("paint_podvane") * k.edge(np.abs(k.y - 0.485) - 0.005))
    finish(k, t, d, [red, orange, white], title=(-0.18, 0.345), title_h=0.150, team_word=word("ZARYA", "ArchivoBlack-Regular", space=16), team_at=(-0.72, 0.840), team_h=0.060, team_tilt=12, ring=(-0.14, 0.72), skip=(12, 13))


LIVERIES = {(f.__name__.split("_")[0].capitalize(), "2013"): f for f in (thornbury_2013, valdoro_2013, nightjar_2013, silberwald_2013, kingsmere_2013, aldermoor_2013, vayura_2013, edelmatt_2013, falconara_2013, harimau_2013, zarya_2013)}
