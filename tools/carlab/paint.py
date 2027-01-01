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
        img = ready(img, colour, height)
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
            h, w = img.shape[:2]
            px, py = (u / height * h + w / 2), (-v / height * h + h / 2)
            hit = where & ok & (facing > 0.14) & (px > 0) & (px < w - 1) & (py > 0) & (py < h - 1)
            if limit is not None:
                hit &= limit
            i = np.flatnonzero(hit)
            x0, y0 = px[i].astype(int), py[i].astype(int)
            fx, fy = (px[i] - x0)[:, None], (py[i] - y0)[:, None]
            a = (img[y0, x0] * (1 - fx) + img[y0, x0 + 1] * fx) * (1 - fy) + (img[y0 + 1, x0] * (1 - fx) + img[y0 + 1, x0 + 1] * fx) * fy
            self.c[i] = self.c[i] * (1 - a[:, 3:]) + a[:, :3]

    def field(self, pts, flat="side", round_=0.008):
        """Distance (metres, below 0 inside) to a shape drawn in (z, y), or in (z, |x|) seen from above."""
        from scipy.ndimage import distance_transform_edt, map_coordinates
        from shapely.geometry import Polygon
        q = Polygon(pts).buffer(0)
        q = q.buffer(-round_ * 0.5).buffer(round_).buffer(-round_ * 0.5)
        g, lo = 0.0025, (-2.75, -0.10)
        im = Image.new("1", (2320, 520))
        d = ImageDraw.Draw(im)
        for p in getattr(q, "geoms", [q]):
            d.polygon([((a - lo[0]) / g, (b - lo[1]) / g) for a, b in p.exterior.coords], fill=1)
        m = np.asarray(im)
        sd = (distance_transform_edt(~m) - distance_transform_edt(m)) * g
        return map_coordinates(sd, [((np.abs(self.x) if flat == "top" else self.y) - lo[1]) / g, (self.z - lo[0]) / g], order=1, mode="nearest")

    def shape(self, pts, colour, where, rims=(), flat="side", round_=0.008):
        """A shape with lines round it: rims = [(width, colour), ...] from the inside out."""
        sd = self.field(pts, flat, round_)
        out = np.cumsum([w for w, _ in rims])
        for o, (_, c) in list(zip(out, rims))[::-1]:
            self.put(c, self.edge(sd - o) * where)
        if colour is not None:
            self.put(colour, self.edge(sd) * where)
        return sd


def ready(img, colour, height, per_m=379):
    """Colours times cover, then cover; no finer than the sheet can hold, or thin letters would break up."""
    if img.ndim == 2:
        img = np.dstack([img[..., None] * np.asarray(colour), img])
    k = height * per_m * 2.0 / img.shape[0]
    if k >= 1:
        return img
    size = (max(2, round(img.shape[1] * k)), max(2, round(img.shape[0] * k)))
    return np.dstack([np.asarray(Image.fromarray(img[..., c].astype(np.float32)).resize(size, Image.LANCZOS)) for c in range(4)]).clip(0, 1)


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


# ---- partners, all invented: a sign, a name, sometimes a line below, sometimes on a plate

def _poly(*ps, size=(200, 200)):
    return draw(size, lambda d, k: [d.polygon([(x * k, y * k) for x, y in p], fill=255) for p in ps])


def _orbit(d, k):
    d.ellipse([c * k for c in (62, 62, 138, 138)], fill=255)
    t = np.linspace(0, 2 * np.pi, 80)
    ring = lambda a, b: [((100 + a * np.cos(u) * 0.94 - b * np.sin(u) * 0.34) * k, (100 + a * np.cos(u) * 0.34 * -1 - b * np.sin(u) * 0.94) * k) for u in t]
    d.line(ring(96, 38), fill=255, width=14 * k)


def _globe(d, k):
    d.ellipse([c * k for c in (6, 6, 194, 194)], fill=255)
    for w in (44, 92):
        d.arc([c * k for c in (100 - w, 2, 100 + w, 198)], 0, 360, fill=0, width=9 * k)
    d.rectangle([c * k for c in (0, 94, 200, 106)], fill=0)


def _sun(d, k):
    d.ellipse([c * k for c in (58, 58, 142, 142)], fill=255)
    for a in np.arange(12) * np.pi / 6:
        p = lambda r, o: ((100 + r * np.cos(a + o)) * k, (100 + r * np.sin(a + o)) * k)
        d.polygon([p(54, -0.17), p(97, 0), p(54, 0.17)], fill=255)


def _wave(d, k):
    for j in range(3):
        x = np.linspace(8, 192, 40)
        d.line([(u * k, (52 + 46 * j + 20 * np.sin((u - 8) / 184 * 2 * np.pi)) * k) for u in x], fill=255, width=22 * k)


def _coin(d, k):
    d.ellipse([c * k for c in (6, 6, 194, 194)], fill=255)
    d.ellipse([c * k for c in (22, 22, 178, 178)], outline=0, width=7 * k)
    d.polygon([(x * k, y * k) for x, y in ((100, 42), (142, 152), (118, 152), (100, 100), (82, 152), (58, 152))], fill=0)


SIGNS = {
    "nordwind": lambda: _poly(((6, 190), (66, 10), (106, 10), (46, 190)), ((92, 190), (152, 10), (192, 10), (132, 190))),
    "solaria": lambda: draw((200, 200), _sun), "orbis": lambda: draw((200, 200), _orbit), "meridio": lambda: draw((200, 200), _globe),
    "voltara": lambda: _poly(((118, 4), (30, 112), (86, 112), (62, 196), (100, 150), (128, 92), (80, 92)), ((176, 30), (128, 92), (150, 92), (112, 172), (190, 76), (150, 76))),
    "kestrel": lambda: _poly(((4, 40), (196, 20), (110, 86), (60, 84)), ((40, 98), (150, 84), (92, 134), (70, 134)), ((72, 146), (114, 136), (84, 184))),
    "halcyon": lambda: draw((200, 200), _wave), "aurelia": lambda: draw((200, 200), _coin),
    "tessaro": lambda: _poly(((100, 4), (196, 100), (100, 196), (4, 100), (52, 100), (100, 148), (148, 100), (100, 52), (64, 88), (30, 74))),
}
NAMES = {"nordwind": ("NORDWIND", "Montserrat", dict(weight=800), "AIR CARGO"), "solaria": ("solaria", "Montserrat", dict(weight=700), "solar power"), "orbis": ("ORBIS", "ArchivoBlack-Regular", {}, "BUSINESS TRAVEL"),
         "meridio": ("MERIDIO", "ArchivoBlack-Regular", {}, "TELECOM"), "voltara": ("VOLTARA", "Audiowide-Regular", {}, "ELECTRIC"), "kestrel": ("KESTREL", "SairaCondensed-Black", {}, "POWER TOOLS"),
         "halcyon": ("halcyon", "Montserrat", dict(weight=600), "hotels"), "aurelia": ("Banca Aurelia", "PlayfairDisplay", dict(weight=800), "dal 1871"), "tessaro": ("TESSARO", "SairaCondensed-Black", dict(slant=0.25), "LUBRICANTS")}


def fit(im, h):
    return np.asarray(Image.fromarray((im * 255).astype(np.uint8)).resize((max(1, round(im.shape[1] * h / im.shape[0])), h), Image.LANCZOS), float) / 255


def logo(name, ink, hue=None, sub=False, plate=None, edge=None, sign=True, stack=False, text=True):
    """A partner in full colour: ink for the name, hue for the sign; plate = the colour of a slanted plate behind, edge = its rim."""
    hue = ink if hue is None else hue
    text_, font, how, line = NAMES[name]
    parts = []                                         # (picture, colour, x, y)
    W = fit(word(text_, font, **how), 150)
    if sub:
        S = word(line, "Montserrat", weight=700, space=8)
        S = fit(S, max(30, min(46, round(S.shape[0] * W.shape[1] * 0.96 / S.shape[1]))))
    G = fit(SIGNS[name](), 300 if stack else 190)
    x = y = 0
    if not text:
        parts.append((G, hue, 0, 0))
    elif stack:
        parts += [(G, hue, (W.shape[1] - G.shape[1]) // 2, 0), (W, ink, 0, 322)]
        x, y = 0, 322
    else:
        if sign:
            parts.append((G, hue, 0, 0))
            x = G.shape[1] + 34
        y = (190 - 150) // 2 if not sub else 0
        parts.append((W, ink, x, y))
    if sub and text:
        parts.append((S, ink, x + (W.shape[1] - S.shape[1]) // 2, y + 168))
    m = 46 if plate is not None else 4
    w, h = max(p[2] + p[0].shape[1] for p in parts) + 2 * m, max(p[3] + p[0].shape[0] for p in parts) + 2 * m
    if plate is not None:
        w += int(0.25 * h)
    out = np.zeros((h, w, 4))
    def lay(im, col, x, y):
        a = im[..., None]
        v = out[y:y + im.shape[0], x:x + im.shape[1]]
        v[:] = v * (1 - a) + np.dstack([a * np.asarray(col), a])
    if plate is not None:
        sl = 0.25 * h
        quad = lambda o: [(sl + o, o), (w - 1 - o * 0.6, o), (w - 1 - sl - o, h - 1 - o), (o * 0.6, h - 1 - o)]
        if edge is not None:
            lay(_poly(quad(0), size=(w, h)), edge, 0, 0)
        lay(_poly(quad(0 if edge is None else 13), size=(w, h)), plate, 0, 0)
    for im, col, x, y in parts:
        lay(im, col, x + m + (int(0.125 * h) if plate is not None else 0), y + m)
    return out


def rimmed(im, ink, rim, px=9):
    """Letters or numbers with a line round them."""
    from scipy.ndimage import distance_transform_edt
    im = np.pad(im, px + 3)
    a = np.clip(px + 0.5 - distance_transform_edt(im < 0.5), 0, 1)
    a = np.maximum(a, im)
    out = np.dstack([a[..., None] * np.asarray(rim), a])
    b = im[..., None]
    return out * (1 - b) + np.dstack([b * np.asarray(ink), b])


def car_number(n, font="SairaCondensed-Black", slant=0.0):
    return word(str(n), font, slant=slant)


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


def small_marks(k, at=(-0.34, 0.765)):
    """What every car carries: the extinguisher's E in its ring, on both sides."""
    ring = draw((200, 200), lambda g, s: (g.ellipse((6 * s, 6 * s, 194 * s, 194 * s), outline=255, width=18 * s), g.rectangle((66 * s, 50 * s, 84 * s, 150 * s), fill=255), [g.rectangle((66 * s, y * s, 138 * s, (y + 18) * s), fill=255) for y in (50, 91, 132)]))
    body = k.on("body")
    k.stamp(ring, rgb("#e0262c"), body, "both", at, 0.050)


def behind_exhaust(k, d, colour):
    """The dark panel that takes the heat, from the exhaust to the tail."""
    e = d["exhaust"]
    top = k.line([(-2.45, 0.30), (-1.9, 0.335), (-1.3, e["y"] + 0.085), (-1.0, e["y"] + 0.075), (-0.86, e["y"] + 0.01), (-0.80, 0.10)], k.z)
    k.put(colour, k.edge(k.y - top) * k.on("body") * (k.z < -0.78))

