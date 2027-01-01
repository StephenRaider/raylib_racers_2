"""The paint: a picture for the whole car, worked out texel by texel from where each texel sits on the car, so that stripes and
letters run on across panels and seams."""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONTS = os.environ.get("CARLAB_FONTS", "/tmp/fonts")   # Google Fonts files, all under the OFL (see README.md)


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], float) / 255


class Canvas:
    """Every texel's place P, normal N and part. Colours are mixed in as they look on a screen (sRGB)."""

    def __init__(self, P, N, part, base):
        self.P, self.N, self.part = P, N, part
        self.c = np.tile(base, (len(P), 1))
        self.x, self.y, self.z = P.T

    def on(self, *names):
        return np.isin(self.part, [n for n in np.unique(self.part) if any(str(n).startswith(k) for k in names)])

    def put(self, colour, a):
        a = np.clip(a, 0, 1)[:, None]
        self.c = self.c * (1 - a) + np.asarray(colour) * a

    def edge(self, d, soft=0.0022):
        """Coverage where the distance d (metres) is below 0."""
        return np.clip(0.5 - d / soft, 0, 1)

    def line(self, pts, at):
        p = np.array(sorted(pts), float)
        from scipy.interpolate import PchipInterpolator
        return PchipInterpolator(p[:, 0], p[:, 1])(np.clip(at, p[0, 0], p[-1, 0]))

    def stamp(self, img, colour, where, side, centre, height, tilt=0.0, limit=None):
        """A one-colour picture (L) laid on from a side ("left", "right", "both", "top", "front", "back"); height of the picture in metres."""
        for s in (("left", "right") if side == "both" else (side,)):
            if s in ("left", "right"):
                sg = 1 if s == "left" else -1
                u, v, ok = -(self.z - centre[0]) * sg, self.y - centre[1], self.x * sg > 0.0
                facing = self.N[:, 0] * sg
            elif s == "top":       # read from the front
                u, v, ok, facing = self.x - centre[0], -(self.z - centre[1]), True, self.N[:, 1]
            elif s == "back":
                u, v, ok, facing = -(self.x - centre[0]), self.y - centre[1], True, -self.N[:, 2]
            else:
                u, v, ok, facing = self.x - centre[0], self.y - centre[1], True, self.N[:, 2]
            if tilt:
                t = np.radians(tilt) * (1 if s != "right" else -1) * (-1 if s in ("left", "right") else 1)
                u, v = u * np.cos(t) + v * np.sin(t), v * np.cos(t) - u * np.sin(t)
            h, w = img.shape
            px, py = (u / height * h + w / 2), (-v / height * h + h / 2)
            hit = where & ok & (facing > 0.18) & (px > 0) & (px < w - 1) & (py > 0) & (py < h - 1)
            if limit is not None:
                hit &= limit
            i = np.flatnonzero(hit)
            x0, y0 = px[i].astype(int), py[i].astype(int)
            fx, fy = px[i] - x0, py[i] - y0
            g = lambda yy, xx: img[yy, xx]
            a = (g(y0, x0) * (1 - fx) + g(y0, x0 + 1) * fx) * (1 - fy) + (g(y0 + 1, x0) * (1 - fx) + g(y0 + 1, x0 + 1) * fx) * fy
            k = a[:, None]
            self.c[i] = self.c[i] * (1 - k) + np.asarray(colour) * k


def word(text, font, px=200, space=0, weight=None, slant=0.0):
    f = ImageFont.truetype(f"{FONTS}/{font}.ttf", px)
    if weight:
        f.set_variation_by_axes([weight])
    w = int(sum(f.getlength(c) + space for c in text)) + px
    im = Image.new("L", (w, px * 2), 0)
    d, x = ImageDraw.Draw(im), px // 2
    if space:
        for c in text:
            d.text((x, px // 3), c, 255, font=f)
            x += f.getlength(c) + space
    else:
        d.text((x, px // 3), text, 255, font=f)
    if slant:
        im = im.transform(im.size, Image.AFFINE, (1, slant, -slant * px, 0, 1, 0), Image.BICUBIC)
    b = im.getbbox()
    im = im.crop((b[0] - 4, b[1] - 4, b[2] + 4, b[3] + 4))
    return np.asarray(im, float) / 255


def draw(size, fn):
    k = 3
    im = Image.new("L", (size[0] * k, size[1] * k), 0)
    fn(ImageDraw.Draw(im), k)
    return np.asarray(im.resize(size, Image.LANCZOS), float) / 255


def beside(*imgs, gap=40):
    """Pictures set in a row at one height."""
    h = max(i.shape[0] for i in imgs)
    out = []
    for i in imgs:
        a = np.asarray(Image.fromarray((i * 255).astype(np.uint8)).resize((max(1, round(i.shape[1] * h / i.shape[0])), h), Image.LANCZOS), float) / 255
        out += [a, np.zeros((h, gap))]
    return np.pad(np.concatenate(out[:-1], 1), 4)


# ---- the teams' own badges, drawn here

def badge_thornbury():
    """A shield with a thorn: a tall leaf split by its rib."""
    def f(d, k):
        s = lambda p: [(x * k, y * k) for x, y in p]
        t = np.linspace(0, np.pi, 30)
        right = [(150 + 120 * np.sin(a) ** 1.1 * (1 - 0.25 * a / np.pi), 20 + 330 * a / np.pi) for a in t]
        left = [(300 - x, y) for x, y in right[::-1]]
        d.polygon(s(right + left), fill=255)
        d.polygon(s([(143, 90), (157, 90), (153, 345), (147, 345)]), fill=0)
        for y, r in ((140, 62), (200, 66), (260, 50)):
            d.polygon(s([(150, y + 46), (150, y + 30), (150 + r, y - 12), (150 + r + 3, y)]), fill=0)
            d.polygon(s([(150, y + 46), (150, y + 30), (150 - r, y - 12), (150 - r - 3, y)]), fill=0)
    return draw((300, 370), f)


def badge_valdoro():
    """A V of two sails under a small sun."""
    def f(d, k):
        s = lambda p: [(x * k, y * k) for x, y in p]
        d.polygon(s([(20, 70), (120, 70), (190, 300), (168, 340)]), fill=255)
        d.polygon(s([(340, 70), (262, 70), (196, 300), (196, 340)]), fill=255)
        d.ellipse([c * k for c in (158, 40, 222, 104)], fill=255)
    return draw((360, 360), f)


def badge_nightjar():
    """A bird with swept wings, made of blades."""
    def f(d, k):
        s = lambda p: [(x * k, y * k) for x, y in p]
        for i in range(5):
            x, y = 250 + 8 * i, 120 + 24 * i
            d.polygon(s([(x, y), (x - 235 + 42 * i, y - 95 + 14 * i), (x - 150 + 30 * i, y - 30 + 8 * i), (x - 4, y + 22)]), fill=255)
            d.polygon(s([(2 * 285 - x, y), (2 * 285 - x + 235 - 42 * i, y - 95 + 14 * i), (2 * 285 - x + 150 - 30 * i, y - 30 + 8 * i), (2 * 285 - x + 4, y + 22)]), fill=255)
        d.polygon(s([(285, 62), (308, 112), (285, 300), (262, 112)]), fill=255)
    return draw((570, 310), f)


# ---- partners, all invented
def partner(name):
    return {
        "nordwind": lambda: beside(draw((130, 160), lambda d, k: [d.polygon([(x * k, y * k) for x, y in ((8 + 42 * i, 155), (38 + 42 * i, 5), (62 + 42 * i, 5), (32 + 42 * i, 155))], fill=255) for i in range(2)]), word("NORDWIND", "Montserrat", weight=800), gap=30),
        "solaria": lambda: beside(draw((160, 160), lambda d, k: d.ellipse((8 * k, 8 * k, 152 * k, 152 * k), fill=255)), word("solaria", "Montserrat", weight=700), gap=34),
        "meridio": lambda: word("MERIDIO", "ArchivoBlack-Regular"),
        "aurelia": lambda: word("Banca Aurelia", "PlayfairDisplay", weight=800),
        "voltara": lambda: word("VOLTARA", "Audiowide-Regular"),
        "kestrel": lambda: word("KESTREL", "SairaCondensed-Black"),
        "orbis": lambda: word("ORBIS", "ArchivoBlack-Regular"),
        "halcyon": lambda: word("halcyon", "Montserrat", weight=600),
        "tessaro": lambda: word("TESSARO", "SairaCondensed-Black", slant=0.25),
        "ardeo": lambda: word("ARDEO", "ArchivoBlack-Regular", slant=0.2),
    }[name]()


def car_number(n, font="SairaCondensed-Black", slant=0.0):
    return word(str(n), font, slant=slant)


# ---- liveries: one for each team and generation

def thornbury_2013(k, t, d):
    C = {n: rgb(h) for n, h in t["colours"].items()}
    body, skin = k.on("body"), k.on("body", "paint_fin", "paint_pylon")
    ax, up = np.abs(k.x), k.N[:, 1]
    # the arrow down the spine: narrow on the nose, round the cockpit, over the airbox to the tail
    w = k.line([(-2.4, 0.02), (-1.9, 0.05), (-0.9, 0.085), (-0.1, 0.12), (0.12, 0.23), (0.9, 0.17), (1.25, 0.115), (2.0, 0.065), (2.45, 0.02), (2.6, 0.0)], k.z)
    d1 = ax - w
    top = body & ((k.y > 0.42) | (k.z > 1.6)) & (up > -0.2)
    k.put(C["second"], k.edge(d1) * top)
    k.put(C["accent"], k.edge(np.abs(d1 - 0.020) - 0.005) * top)
    # a cream coachline along the flank and dark lower bodywork
    low = k.line([(-2.4, 0.33), (-1.6, 0.20), (-0.6, 0.155), (0.4, 0.17), (0.7, 0.25), (1.7, 0.375), (2.6, 0.30)], k.z)
    k.put(C["dark"], k.edge(k.y - low) * body)
    k.put(C["accent"], k.edge(np.abs(k.y - low - 0.016) - 0.0045) * body * (np.abs(up) < 0.93))
    behind_exhaust(k, d, np.array([0.055, 0.056, 0.062]))
    small_marks(k, d, C["ink"], [("solaria", (-1.22, 0.64), 0.036), ("kestrel", (0.62, 0.575), 0.030), ("tessaro", (0.98, 0.43), 0.034), ("orbis", (-1.62, 0.52), 0.034)])
    plates = k.on("paint_endplate", "paint_rearend")
    k.put(C["primary"], plates * 1.0)
    k.put(C["second"], plates * k.edge(0.845 - k.y))
    k.put(C["accent"], plates * k.edge(np.abs(k.y - 0.838) - 0.004))
    k.put(C["second"], k.on("paint_wing") * 1.0)
    k.put(C["primary"], k.on("paint_wing") * k.edge(0.27 - ax))
    k.put(C["accent"], k.on("paint_flap1", "paint_cascade"))
    k.put(C["second"], k.on("paint_rearflap"))
    k.put(C["second"], k.on("paint_mirror"))
    w_ = C["ink"]
    k.stamp(word("THORNBURY", "Cinzel", weight=800, space=10), w_, body, "both", (-0.30, 0.425), 0.105, limit=k.y > 0.3)
    k.stamp(partner("nordwind"), C["second"], body, "both", (-0.66, 0.845), 0.082, tilt=6)
    k.stamp(partner("halcyon"), w_, body, "both", (1.28, 0.505), 0.058)
    k.stamp(badge_thornbury(), C["second"], k.on("paint_rearend"), "both", (-2.15, 0.69), 0.17)
    k.stamp(partner("nordwind"), C["primary"], k.on("paint_rearflap"), "back", (0, 0.952), 0.055)
    k.stamp(partner("nordwind"), w_, k.on("paint_rearmain"), "top", (0, -1.945), 0.07)
    k.stamp(car_number(d["number"]), C["primary"], body, "top", (0, 1.62), 0.17)
    k.stamp(badge_thornbury(), C["primary"], body, "top", (0, 2.22), 0.13)
    dark = C["primary"]
    wing_words(k, "halcyon", C["second"], 0.070)
    b, e, r = ("body",), ("paint_endplate",), ("paint_rearend",)
    deck(k, [("solaria", e, "both", (2.44, 0.205), 0.048, w_), ("orbis", e, "both", (2.43, 0.135), 0.036, C["accent"]),
             ("nordwind", r, "both", (-2.15, 0.905), 0.050, dark), ("solaria", r, "both", (-2.15, 0.525), 0.050, w_), ("kestrel", r, "both", (-2.17, 0.445), 0.040, C["accent"]),
             ("kestrel", ("paint_pylon",), "both", (2.60, 0.26), 0.040, w_, 90), ("orbis", ("paint_podvane",), "both", (0.60, 0.36), 0.040, C["accent"], 90),
             ("nordwind", b, "both", (1.75, 0.50), 0.048, w_), ("meridio", b, "both", (0.98, 0.335), 0.046, C["second"]), ("voltara", b, "both", (-0.30, 0.315), 0.034, C["accent"]),
             ("solaria", b, "both", (2.35, 0.475), 0.040, w_), ("orbis", ("paint_mirror",), "front", (0.47, 0.715), 0.022, dark), ("orbis", ("paint_mirror",), "front", (-0.47, 0.715), 0.022, dark),
             ("halcyon", b, "top", (0, 1.90), 0.050, dark), ("solaria", b, "top", (0, 2.50), 0.036, dark)])


def valdoro_2013(k, t, d):
    C = {n: rgb(h) for n, h in t["colours"].items()}
    body, ax, up = k.on("body"), np.abs(k.x), k.N[:, 1]
    # the black belly sweeps up to the tail
    low = k.line([(-2.4, 0.60), (-1.9, 0.45), (-1.35, 0.30), (-0.6, 0.235), (0.3, 0.26), (0.9, 0.30), (1.7, 0.44), (2.1, 0.43), (2.7, 0.385)], k.z)
    k.put(C["dark"], k.edge(k.y - low) * body)
    k.put(C["second"], k.edge(np.abs(k.y - low - 0.012) - 0.006) * body * (k.z < 0.42))
    # the flash: a white blade from the headrest back along the cover
    f0 = k.line([(-1.7, 0.50), (-1.1, 0.64), (-0.5, 0.74), (0.05, 0.70), (0.3, 0.66)], k.z)
    f1 = k.line([(-1.7, 0.505), (-1.1, 0.73), (-0.5, 0.885), (0.05, 0.80), (0.3, 0.70)], k.z)
    k.put(C["second"], k.edge(np.maximum(f0 - k.y, k.y - f1)) * body * (k.z < 0.25) * (k.z > -1.7))
    k.put(C["second"], k.on("paint_fin"))
    k.put(C["primary"], k.on("paint_fin") * k.edge(-(k.z + 1.0) * 1.0 - (k.y - 0.72) * 1.2))
    # white blade on the nose
    n0 = k.line([(1.0, 0.0), (1.35, 0.045), (2.1, 0.06), (2.66, 0.105)], k.z)
    k.put(C["second"], k.edge(ax - n0) * body * (up > 0.2) * (k.z > 1.0))
    k.put(C["second"], k.edge(2.64 - k.z) * body)
    behind_exhaust(k, d, np.array([0.055, 0.056, 0.062]))
    small_marks(k, d, C["ink"], [("halcyon", (-1.45, 0.50), 0.036), ("solaria", (0.66, 0.60), 0.030), ("voltara", (1.02, 0.475), 0.030)])
    k.put(C["dark"], k.on("paint_endplate"))
    k.put(C["second"], k.on("paint_podvane") * k.edge(0.47 - k.y))
    k.put(C["second"], k.on("paint_flap3"))
    k.put(C["primary"], k.on("paint_flap0", "paint_flap1", "paint_flap2"))
    k.put(C["second"], k.on("paint_cascade"))
    rear = k.on("paint_rearend")
    k.put(C["primary"], rear)
    k.put(C["dark"], rear * k.edge(k.y - 0.60 + 0.5 * (k.z + 2.2)))
    k.put(C["second"], rear * k.edge(np.abs(k.y - 0.60 + 0.5 * (k.z + 2.2) - 0.012) - 0.006))
    k.put(C["dark"], k.on("paint_rearmain"))
    k.put(C["primary"], k.on("paint_mirror", "paint_rearflap"))
    w_ = C["ink"]
    k.stamp(partner("meridio"), w_, body, "both", (-0.28, 0.430), 0.112, tilt=0, limit=k.y > 0.28)
    k.stamp(word("VALDORO", "PlayfairDisplay", weight=900, space=6), C["primary"], body, "both", (-0.66, 0.805), 0.075, tilt=6)
    k.stamp(partner("aurelia"), w_, body, "both", (1.36, 0.535), 0.052)
    k.stamp(badge_valdoro(), C["accent"], body, "both", (0.72, 0.50), 0.10)
    k.stamp(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), C["primary"], k.on("paint_fin"), "both", (-1.18, 0.80), 0.10)
    k.stamp(car_number(d["number"], "BarlowCondensed-ExtraBoldItalic"), C["primary"], body, "top", (0, 2.02), 0.13)
    k.stamp(badge_valdoro(), C["primary"], body, "top", (0, 2.40), 0.11)
    k.stamp(partner("meridio"), w_, k.on("paint_rearflap"), "back", (0, 0.952), 0.055)
    k.stamp(partner("meridio"), w_, k.on("paint_rearmain"), "top", (0, -1.945), 0.075)
    k.stamp(partner("tessaro"), w_, rear, "both", (-2.15, 0.80), 0.062)
    wing_words(k, "tessaro", C["primary"], 0.066)
    b, e, r, g = ("body",), ("paint_endplate",), ("paint_rearend",), C["accent"]
    deck(k, [("tessaro", e, "both", (2.50, 0.20), 0.048, w_), ("aurelia", e, "both", (2.30, 0.17), 0.030, w_),
             ("aurelia", r, "both", (-2.15, 0.895), 0.046, w_), ("meridio", r, "both", (-2.15, 0.50), 0.046, w_), ("orbis", r, "both", (-2.17, 0.42), 0.038, g), (badge_valdoro(), r, "both", (-2.15, 0.70), 0.085, g),
             ("solaria", ("paint_pylon",), "both", (2.64, 0.26), 0.042, w_, 90), ("halcyon", ("paint_podvane",), "both", (0.55, 0.36), 0.036, w_, 90),
             ("meridio", b, "both", (1.80, 0.515), 0.046, w_), ("kestrel", b, "both", (1.10, 0.385), 0.050, w_), ("nordwind", b, "both", (-0.28, 0.315), 0.034, w_),
             ("tessaro", b, "both", (2.38, 0.475), 0.040, w_), ("halcyon", ("paint_mirror",), "front", (0.485, 0.72), 0.022, w_), ("halcyon", ("paint_mirror",), "front", (-0.485, 0.72), 0.022, w_),
             ("aurelia", b, "top", (0, 2.70), 0.040, C["primary"]), ("solaria", b, "top", (0, 1.24), 0.044, w_)])


def nightjar_2013(k, t, d):
    C = {n: rgb(h) for n, h in t["colours"].items()}
    body, ax, up = k.on("body"), np.abs(k.x), k.N[:, 1]
    # darker below and behind
    k.put(C["dark"], body * np.clip((0.34 - k.y) / 0.16, 0, 1) * 0.9)
    # feathers: slanted blades along the flank, shorter and further apart to the rear
    s = k.z + 0.55 * (k.y - 0.45)
    z0 = 0.33
    edge = z0
    for i in range(11):
        w, gap = 0.235 * 0.80 ** i, 0.018 + 0.011 * i
        a, b = edge, edge - w
        edge = b - gap
        col = C["second"] if i % 4 != 2 else C["accent"]
        root, tip = 0.235 + 0.014 * i, 0.60 + 0.020 * i - 0.0045 * i * i
        u = np.clip((a - s) / w, 0, 1)
        k.put(col, k.edge(np.maximum.reduce([s - a, b - s, root + 0.10 * u ** 2 - k.y, k.y - tip + 0.05 * u])) * body * (k.z < 0.34) * (np.abs(up) < 0.985))
    # the nose: coral tip with feathers pointing back
    for i in range(6):
        a = 2.72 - 0.20 * i
        k.put(C["second"] if i != 3 else C["accent"], k.edge(np.maximum.reduce([k.z - a + 0.5 * ax, a - (0.16 - 0.022 * i) - k.z - 0.5 * ax - 0.0])) * body * (k.z > 1.35))
    k.put(C["dark"], body * (up < -0.3) * (k.z > 0.6))
    k.put(C["second"], body * k.edge(-(k.z + 0.10)) * (k.y > 0.80))
    k.put(C["accent"], body * k.edge(np.abs(k.z + 0.112) - 0.007) * (k.y > 0.79))
    behind_exhaust(k, d, np.array([0.055, 0.056, 0.062]))
    small_marks(k, d, C["ink"], [("nordwind", (-1.15, 0.60), 0.040), ("tessaro", (-1.55, 0.47), 0.032), ("kestrel", (1.02, 0.44), 0.034), ("halcyon", (0.72, 0.56), 0.030)])
    k.put(C["second"], k.on("paint_endplate") * k.edge(k.y - 0.10 - 0.55 * (k.z - 2.30)))
    k.put(C["accent"], k.on("paint_flap2", "paint_cascade"))
    k.put(C["second"], k.on("paint_flap1", "paint_mirror"))
    rear = k.on("paint_rearend")
    for i in range(4):
        a = -1.99 - 0.115 * i
        ss = k.z - 0.35 * (k.y - 0.6)
        k.put(C["second"] if i != 2 else C["accent"], rear * k.edge(np.maximum.reduce([ss - a, a - 0.088 + 0.014 * i - ss, k.y - 0.90 + 0.04 * i, 0.52 + 0.05 * i - k.y])))
    k.put(C["second"], k.on("paint_rearflap"))
    w_ = C["ink"]
    k.stamp(partner("voltara"), w_, body, "both", (-0.20, 0.415), 0.104, limit=k.y > 0.25)
    k.stamp(badge_nightjar(), w_, body, "both", (-0.58, 0.80), 0.125, tilt=6)
    k.stamp(word("NIGHTJAR", "RacingSansOne-Regular"), w_, body, "both", (1.20, 0.505), 0.075)
    k.stamp(car_number(d["number"], "RacingSansOne-Regular"), w_, body, "top", (0, 1.16), 0.15)
    k.stamp(badge_nightjar(), w_, body, "top", (0, 2.02), 0.11)
    k.stamp(partner("voltara"), C["primary"], k.on("paint_rearflap"), "back", (0, 0.952), 0.050)
    k.stamp(partner("orbis"), w_, k.on("paint_rearmain"), "top", (0, -1.945), 0.065)
    wing_words(k, "orbis", C["primary"], 0.060)
    b, e, r, a = ("body",), ("paint_endplate",), ("paint_rearend",), C["accent"]
    deck(k, [("orbis", e, "both", (2.36, 0.15), 0.046, w_), ("kestrel", e, "both", (2.50, 0.215), 0.040, w_),
             ("voltara", r, "both", (-2.15, 0.925), 0.044, w_), ("nordwind", r, "both", (-2.15, 0.46), 0.042, w_), ("halcyon", r, "both", (-2.17, 0.39), 0.040, a),
             ("tessaro", ("paint_pylon",), "both", (2.62, 0.25), 0.040, w_, 90), ("kestrel", ("paint_podvane",), "both", (0.52, 0.36), 0.040, a, 90),
             ("solaria", b, "both", (1.72, 0.49), 0.046, w_), ("meridio", b, "both", (1.00, 0.345), 0.044, a), ("tessaro", b, "both", (-0.30, 0.30), 0.036, w_),
             ("voltara", b, "both", (2.36, 0.45), 0.034, w_), ("solaria", ("paint_mirror",), "front", (0.47, 0.715), 0.022, C["primary"]), ("solaria", ("paint_mirror",), "front", (-0.47, 0.715), 0.022, C["primary"]),
             ("halcyon", b, "top", (0, 1.45), 0.046, w_), ("orbis", b, "top", (0, 2.76), 0.036, w_)])


def panels(k, d):
    """Where the bodywork comes apart: thin dark lines with their screws."""
    body, ax, up = k.on("body"), np.abs(k.x), np.abs(k.N[:, 1])
    dark = np.array([0.02, 0.02, 0.025])
    line = lambda dist, where, a=0.55: k.put(dark, a * np.clip(1.25 - np.abs(dist) / 0.0018, 0, 1) * where)
    def screws(along, dist, where, gap=0.11):
        r = np.hypot((along + gap / 2) % gap - gap / 2, dist - 0.012)
        k.put(dark, 0.5 * np.clip((0.0045 - r) / 0.0015, 0, 1) * where)
    line(k.z - 1.60, body)                                                     # the nose comes off here
    screws(k.y, k.z - 1.60, body & (up < 0.6), 0.07)
    s, z0 = d["pods"], d["pods"]["inlet_z"]
    seam = k.line([(-2.1, 0.36), (-1.5, 0.43), (-0.9, 0.55), (-0.3, 0.655), (0.05, 0.69)], k.z)
    hind = body & (k.z < 0.02) & (k.z > -2.0)
    line(k.y - seam, hind & (up < 0.9)), screws(k.z, k.y - seam, hind & (up < 0.9), 0.16)   # the engine cover
    line(k.z + 0.34, body & (k.y > seam))
    line(k.z - z0 + 0.20, body & (ax > 0.36) & (k.y > 0.14))                      # the sidepod's front
    line(k.z + 0.95, body & (k.y < seam) & (k.y > 0.12))
    line(k.z - 0.98, body & (k.y > 0.55))                                       # the cockpit's own panel
    for name, at in (("paint_rearend", 0.60), ("paint_endplate", None)):
        w = k.on(name)
        if at:
            line(k.y - at, w, 0.4)


def weave(P, N, base):
    """Carbon cloth: a twill of small light and dark squares, as far as the sheet can show it."""
    u = np.where(np.abs(N[:, 1]) > 0.6, P[:, 0], P[:, 1]) / 0.007
    v = P[:, 2] / 0.007
    return base * (1 + 0.12 * np.where((np.floor(u) + np.floor(v)) % 4 < 2, 1, -1))[:, None]


def small_marks(k, d, ink, extra):
    """What every car carries: the extinguisher's E in its ring, arrows, and a row of small partners."""
    ring = draw((200, 200), lambda g, s: (g.ellipse((6 * s, 6 * s, 194 * s, 194 * s), outline=255, width=18 * s), g.rectangle((66 * s, 50 * s, 84 * s, 150 * s), fill=255), [g.rectangle((66 * s, y * s, 138 * s, (y + 18) * s), fill=255) for y in (50, 91, 132)]))
    body = k.on("body")
    k.stamp(ring, rgb("#e0262c"), body, "both", (-0.34, 0.765), 0.050)
    for name, at, h in extra:
        k.stamp(partner(name), ink, body, "both", at, h)


def deck(k, rows):
    """A whole car's worth of partners: (picture or name, parts, side, centre, height, colour[, tilt])."""
    for what, parts, side, at, h, colour, *tilt in rows:
        k.stamp(partner(what) if isinstance(what, str) else what, colour, k.on(*parts), side, at, h, tilt=tilt[0] if tilt else 0)


def wing_words(k, name, colour, h=0.062, z=2.405, x=0.60):
    """One name across the outer flaps of each side, read from the front."""
    for s in (-1, 1):
        k.stamp(partner(name), colour, k.on("paint_flap", "paint_cascade"), "top", (s * x, z), h)


def behind_exhaust(k, d, colour):
    """The dark panel that takes the heat, from the exhaust to the tail."""
    e = d["exhaust"]
    top = k.line([(-2.45, 0.30), (-1.9, 0.335), (-1.3, e["y"] + 0.085), (-1.0, e["y"] + 0.075), (-0.86, e["y"] + 0.01), (-0.80, 0.10)], k.z)
    k.put(colour, k.edge(k.y - top) * k.on("body") * (k.z < -0.78))


LIVERIES = {("Thornbury", "2013"): thornbury_2013, ("Valdoro", "2013"): valdoro_2013, ("Nightjar", "2013"): nightjar_2013}
