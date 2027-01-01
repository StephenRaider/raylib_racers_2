"""The liveries: one for each team and generation. Each is built the way a real one is: one base colour, one big shape along the car, a
title partner on the sidepod, a second large mark on the engine cover, wings in a colour of their own, then the small partners.
Colour schemes follow what the grid wore in those years; shapes, names and signs are our own.

Places: z runs forward (nose tip about 2.85, front axle 1.7, inlet 0.54, rear axle -1.5), y up, |x| out."""
import numpy as np

from paint import badge_nightjar, badge_thornbury, badge_valdoro, behind_exhaust, car_number, logo, rgb, rimmed, small_marks, word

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
    return k.on("body") * k.edge(k.line([(1.0, 0.560), (1.7, 0.545), (2.3, 0.505), (n["tip_z"] - 0.1, n["tip_y"] + at)], k.z) - k.y) * (k.N[:, 1] > -0.5)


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
    k.stamp(logo("orbis", white, sub=True), None, body, "both", (-0.150, 0.325), 0.205, limit=(k.y > 0.15) & (k.y < 0.495))
    small_marks(k)
    n = rimmed(car_number(d["number"]), gold, black, 4)
    B = badge_thornbury()
    deck(k, [
        (logo("nordwind", gold), BODY, "both", (1.30, 0.490), 0.066), (logo("kestrel", white, red), BODY, "both", (1.90, 0.462), 0.050), (logo("solaria", white, gold), BODY, "both", (0.98, 0.385), 0.050),
        (logo("halcyon", gold), BODY, "both", (0.70, 0.300), 0.036), (logo("tessaro", white, red), BODY, "both", (0.98, 0.300), 0.036),
        (logo("voltara", gold), BODY, "top", (0.47, 0.16), 0.050), (logo("voltara", gold), BODY, "top", (-0.47, 0.16), 0.050), (logo("aurelia", gold), BODY, "both", (-1.50, 0.500), 0.040, 10),
        (B, BODY, "both", (0.66, 0.487), 0.096, 0, gold), (logo("meridio", white), BODY, "both", (-1.10, 0.265), 0.034), (logo("nordwind", gold), BODY, "both", (2.38, 0.452), 0.034),
        (n, BODY, "top", (0, 1.72), 0.165), (B, BODY, "top", (0, 2.72), 0.100, 0, black), (logo("orbis", white, red), BODY, "top", (0, 2.44), 0.030), (logo("kestrel", gold), BODY, "top", (0, 2.36), 0.030),
        (logo("nordwind", gold), BODY, "top", (0, 1.44), 0.034), (logo("solaria", white, gold), BODY, "top", (0, 1.34), 0.034),
        (logo("orbis", white, sub=True), REAR, "both", (-2.15, 0.555), 0.112), (logo("voltara", white), REAR, "both", (-2.16, 0.43), 0.036), (logo("kestrel", white), REAR, "both", (-2.18, 0.375), 0.032),
        (B, REAR, "both", (-2.02, 0.815), 0.110, 0, gold), (logo("nordwind", gold), REAR, "both", (-2.22, 0.755), 0.032), (logo("solaria", white, gold), REAR, "both", (-2.24, 0.825), 0.036),
        (logo("kestrel", white, sub=True), PLATE, "both", (2.44, 0.185), 0.066), (logo("nordwind", red), PLATE, "both", (2.42, 0.283), 0.026),
        (logo("nordwind", gold), PYLON, "both", (2.60, 0.27), 0.044, 90), (logo("orbis", white, red), VANE, "both", (0.585, 0.31), 0.036, 90)])
    k.stamp(word("THORNBURY", "Cinzel", weight=900, space=10), gold, k.on("paint_rearmain"), "top", (0, -1.895), 0.072)
    k.stamp(logo("orbis", white), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for s in (-1, 1):
        k.stamp(logo("tessaro", gold), None, k.on("paint_mirror"), "front", (s * d["mirror"]["x"], 0.712), 0.018)
        k.stamp(logo("solaria", black), None, k.on("paint_cascade"), "top", (s * 0.66, 2.47), 0.030)
    wing_words(k, logo("orbis", white), 0.064)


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
        (logo("aurelia", white, yellow, sub=True), BODY, "both", (1.28, 0.515), 0.094), (logo("kestrel", white), BODY, "both", (1.88, 0.520), 0.046), (V, BODY, "both", (0.72, 0.475), 0.118, 0, yellow),
        (logo("nordwind", white), BODY, "both", (0.98, 0.405), 0.038), (logo("halcyon", white), BODY, "both", (0.10, 0.655), 0.040, 2), (logo("tessaro", white, yellow), BODY, "both", (2.36, 0.480), 0.042),
        (logo("solaria", black, red), BODY, "both", (0.22, 0.215), 0.036), (logo("orbis", black), BODY, "both", (-0.09, 0.213), 0.034), (logo("kestrel", black, red), BODY, "both", (-0.38, 0.221), 0.034), (logo("voltara", black), BODY, "both", (-0.68, 0.231), 0.032),
        (logo("tessaro", black, red), BODY, "both", (-1.18, 0.655), 0.040, 30), (logo("solaria", white, yellow), BODY, "both", (-0.98, 0.495), 0.040, 12),
        (num, BODY, "top", (0, 2.14), 0.150), (V, BODY, "top", (0, 2.72), 0.085, 0, yellow), (logo("meridio", white), BODY, "top", (0, 1.88), 0.032), (logo("kestrel", white), BODY, "top", (0, 1.81), 0.032), (logo("aurelia", white), BODY, "top", (0, 1.74), 0.034),
        (logo("tessaro", white, yellow), BODY, "top", (0, 1.66), 0.032),
        (logo("tessaro", red, black, sub=True), REAR, "both", (-2.15, 0.690), 0.108, -17), (logo("aurelia", white, yellow), REAR, "both", (-2.17, 0.870), 0.046), (V, REAR, "both", (-2.15, 0.565), 0.060, 0, yellow),
        (logo("meridio", white), REAR, "both", (-2.17, 0.415), 0.038), (logo("halcyon", white), REAR, "both", (-2.19, 0.355), 0.032),
        (logo("aurelia", red, black), PLATE, "both", (2.44, 0.211), 0.040, -8), (logo("solaria", white, yellow), PLATE, "both", (2.44, 0.122), 0.030, -8), (logo("kestrel", white), PLATE, "both", (2.40, 0.282), 0.026, -8),
        (logo("meridio", white), PYLON, "both", (2.64, 0.27), 0.042, 90), (logo("nordwind", white), VANE, "both", (0.55, 0.33), 0.034, 90)])
    k.stamp(logo("meridio", white, yellow), None, k.on("paint_rearmain"), "top", (0, -1.895), 0.074)
    k.stamp(logo("meridio", red), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for sgn in (-1, 1):
        k.stamp(logo("halcyon", white), None, k.on("paint_mirror"), "front", (sgn * d["mirror"]["x"], 0.728), 0.015)
        k.stamp(logo("solaria", white, yellow), None, k.on("paint_cascade"), "top", (sgn * 0.66, 2.47), 0.030)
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
    k.stamp(logo("voltara", white, yellow, sub=True), None, body, "both", (-0.22, 0.330), 0.172, limit=(k.y > 0.14))
    small_marks(k, (-0.46, 0.690))
    N = badge_nightjar()
    num = rimmed(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), yellow, red, 8)
    deck(k, [
        (word("NIGHTJAR", "RacingSansOne-Regular"), BODY, "both", (1.12, 0.405), 0.078, 0, white), (logo("kestrel", white), BODY, "both", (1.82, 0.435), 0.044), (logo("solaria", white, yellow), BODY, "both", (0.98, 0.325), 0.040),
        (logo("nordwind", white), BODY, "both", (0.20, 0.650), 0.046, 2), (logo("tessaro", white, red, sub=True), BODY, "both", (-0.80, 0.630), 0.070, 12), (logo("halcyon", silver), BODY, "both", (-0.84, 0.270), 0.038), (logo("meridio", silver), BODY, "both", (-0.84, 0.215), 0.032),
        (logo("orbis", white), BODY, "both", (-1.50, 0.445), 0.036, 12), (N, BODY, "both", (0.70, 0.415), 0.070, 0, yellow), (logo("aurelia", silver), BODY, "both", (1.34, 0.325), 0.032),
        (N, BODY, "both", (-0.155, 0.865), 0.062, 0, navy), (logo("voltara", white), BODY, "both", (2.24, 0.440), 0.032),
        (num, BODY, "top", (0, 1.36), 0.150), (N, BODY, "top", (0, 2.72), 0.085, 0, navy), (logo("tessaro", white, red), BODY, "top", (0, 1.98), 0.034), (logo("nordwind", white), BODY, "top", (0, 1.90), 0.032), (logo("kestrel", white), BODY, "top", (0, 1.82), 0.032),
        (logo("solaria", white, yellow), BODY, "top", (0, 1.74), 0.032), (logo("halcyon", silver), BODY, "top", (0, 1.66), 0.032),
        (logo("voltara", white, silver), REAR, "both", (-2.16, 0.855), 0.054), (logo("kestrel", white, yellow), REAR, "both", (-2.16, 0.765), 0.040), (logo("tessaro", white, sub=True), REAR, "both", (-2.15, 0.515), 0.108), (logo("nordwind", white), REAR, "both", (-2.18, 0.405), 0.036),
        (logo("tessaro", white), PLATE, "both", (2.48, 0.135), 0.046), (logo("voltara", white), PLATE, "both", (2.38, 0.250), 0.034),
        (logo("tessaro", white, red), PYLON, "both", (2.62, 0.26), 0.044, 90), (logo("solaria", white, yellow), VANE, "both", (0.52, 0.33), 0.036, 90)])
    k.stamp(logo("voltara", white, silver), None, k.on("paint_rearmain"), "top", (0, -1.895), 0.072)
    k.stamp(logo("tessaro", white), None, k.on("paint_rearflap"), "back", (0, 0.968), 0.054)
    for s in (-1, 1):
        k.stamp(logo("orbis", white), None, k.on("paint_mirror"), "front", (s * d["mirror"]["x"], d["mirror"]["y"] + 0.010), 0.018)
        k.stamp(logo("kestrel", navy), None, k.on("paint_cascade"), "top", (s * 0.66, 2.47), 0.030)
    wing_words(k, logo("voltara", white), 0.056)


LIVERIES = {("Thornbury", "2013"): thornbury_2013, ("Valdoro", "2013"): valdoro_2013, ("Nightjar", "2013"): nightjar_2013}
