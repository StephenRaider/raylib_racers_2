"""The paint: a picture for the whole car, worked out texel by texel from where each texel sits on the car, so that stripes and
letters run on across panels and seams."""
import json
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
        self.code = None

    def on(self, *names):
        if self.code is None:      # (sorting a million names takes a second: once is enough)
            self.names, self.code = np.unique(self.part, return_inverse=True)
        return np.array([any(str(n).startswith(k) for k in names) for n in self.names])[self.code]

    def put(self, colour, a):
        a = np.clip(a, 0, 1)[:, None]
        self.c = self.c * (1 - a) + np.asarray(colour) * a

    def edge(self, d, soft=0.0042):
        """Coverage where the distance d (metres) is below 0. (Faded over a texel and a half: less, and slanting edges are stairs.)"""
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
        from scipy.ndimage import distance_transform_edt, gaussian_filter, map_coordinates
        from shapely.geometry import Polygon
        q = Polygon(pts).buffer(0)
        q = q.buffer(-round_ * 0.5).buffer(round_).buffer(-round_ * 0.5)
        g, lo = 0.0025, (-2.75, -0.10)
        im = Image.new("1", (2320, 520))
        d = ImageDraw.Draw(im)
        for p in getattr(q, "geoms", [q]):
            d.polygon([((a - lo[0]) / g, (b - lo[1]) / g) for a, b in p.exterior.coords], fill=1)
        m = np.asarray(im)
        sd = gaussian_filter((distance_transform_edt(~m) - distance_transform_edt(m)) * g, 1.2)      # (the drawing's own steps taken out)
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


def _shapes(size, polys, holes=()):
    return draw(size, lambda d, k: [d.polygon([(x * k, y * k) for x, y in q], fill=f) for f, qs in ((255, polys), (0, holes)) for q in qs])


def badge(team):
    """The teams' signs: ours to draw, one simple idea each."""
    if team in ("Thornbury", "Valdoro", "Nightjar"):
        return {"Thornbury": badge_thornbury, "Valdoro": badge_valdoro, "Nightjar": badge_nightjar}[team]()
    if team == "Silberwald":     # three firs
        fir = lambda x, y, s: [[(x, y), (x + 46 * s, y + 90 * s), (x - 46 * s, y + 90 * s)], [(x, y + 50 * s), (x + 62 * s, y + 160 * s), (x - 62 * s, y + 160 * s)], [(x - 9 * s, y + 158 * s), (x + 9 * s, y + 158 * s), (x + 9 * s, y + 195 * s), (x - 9 * s, y + 195 * s)]]
        return _shapes((340, 260), fir(170, 8, 1.25) + fir(66, 72, 0.9) + fir(274, 72, 0.9))
    if team == "Kingsmere":      # a crown over water
        return _shapes((320, 260), [[(20, 50), (92, 120), (160, 16), (228, 120), (300, 50), (270, 180), (50, 180)], [(50, 200), (270, 200), (262, 224), (58, 224)]])
    if team == "Aldermoor":      # an A like a gable
        return _shapes((300, 280), [[(150, 8), (292, 272), (216, 272), (150, 140), (84, 272), (8, 272)], [(150, 176), (190, 256), (110, 256)]])
    if team == "Vayura":         # wind: three curls, one over another
        def f(d, k):
            for i, (y, w) in enumerate(((60, 250), (120, 300), (180, 200))):
                d.line([(10 * k, y * k), (w * k, y * k)], fill=255, width=22 * k)
                d.arc([(w - 42) * k, (y - 73) * k, (w + 42) * k, (y + 11) * k] if i < 2 else [(w - 42) * k, (y - 11) * k, (w + 42) * k, (y + 73) * k], *((-120, 90) if i < 2 else (-90, 120)), fill=255, width=22 * k)
        return draw((360, 270), f)
    if team == "Edelmatt":       # a peak with its snow line
        return _shapes((340, 240), [[(170, 8), (332, 232), (8, 232)]], [[(96, 130), (138, 158), (168, 124), (204, 162), (244, 130), (250, 142), (206, 184), (168, 146), (138, 180), (88, 142)]])
    if team == "Falconara":      # a falcon's head in four cuts
        return _shapes((320, 280), [[(20, 120), (120, 20), (250, 30), (306, 110), (236, 104), (200, 150), (120, 130)], [(30, 140), (112, 148), (190, 168), (150, 200), (40, 176)], [(60, 196), (150, 214), (120, 262), (80, 236)]], [[(190, 62), (222, 72), (196, 84)]])
    if team == "Harimau":        # a claw's four marks
        return _shapes((300, 280), [[(20 + 66 * i, 20 + 10 * abs(i - 1.5)), (62 + 66 * i, 12 + 10 * abs(i - 1.5)), (52 + 62 * i, 170), (30 + 58 * i, 270 - 14 * abs(i - 1.5))] for i in range(4)])
    # Zarya: the sun half up
    a = np.linspace(np.pi, 2 * np.pi, 8)
    rays = [[(170 + r * np.cos(u + o), 200 + r * np.sin(u + o)) for r, o in ((84, -0.13), (165, 0), (84, 0.13))] for u in a]
    half = [(170 + 66 * np.cos(u), 200 + 66 * np.sin(u)) for u in np.linspace(np.pi, 2 * np.pi, 30)]
    return _shapes((340, 230), rays + [half, [(6, 210), (334, 210), (334, 224), (6, 224)]])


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


def _gear(d, k):
    for a in np.arange(10) * np.pi / 5:
        q = lambda r, o: ((100 + r * np.cos(a + o)) * k, (100 + r * np.sin(a + o)) * k)
        d.polygon([q(70, -0.2), q(97, -0.12), q(97, 0.12), q(70, 0.2)], fill=255)
    d.ellipse([c * k for c in (26, 26, 174, 174)], fill=255)
    d.ellipse([c * k for c in (66, 66, 134, 134)], fill=0)


def _disc(d, k):
    d.ellipse([c * k for c in (4, 4, 196, 196)], fill=255)
    d.ellipse([c * k for c in (62, 62, 138, 138)], fill=0)
    for a in np.arange(9) * np.pi / 4.5:
        x, y = 100 + 67 * np.cos(a), 100 + 67 * np.sin(a)
        d.ellipse([c * k for c in (x - 9, y - 9, x + 9, y + 9)], fill=0)


def _dial(d, k):
    d.ellipse([c * k for c in (6, 6, 194, 194)], outline=255, width=20 * k)
    d.line([(100 * k, 44 * k), (100 * k, 104 * k), (144 * k, 128 * k)], fill=255, width=17 * k)


def _bean(d, k):
    d.ellipse([c * k for c in (34, 4, 166, 196)], fill=255)
    y = np.linspace(0, 200, 40)
    d.line([((100 + 22 * np.sin(v / 200 * 2 * np.pi)) * k, v * k) for v in y], fill=0, width=15 * k)


def _chip(d, k):
    a = np.arange(6) * np.pi / 3 + np.pi / 6
    for r, f in ((98, 255), (70, 0), (46, 255)):
        d.polygon([((100 + r * np.cos(u)) * k, (100 + r * np.sin(u)) * k) for u in a], fill=f)


def _bridge(d, k):
    d.rectangle([c * k for c in (4, 52, 196, 84)], fill=255)
    d.rectangle([c * k for c in (4, 84, 196, 156)], fill=255)
    for x in (22, 110):
        d.pieslice([c * k for c in (x, 96, x + 68, 216)], 180, 360, fill=0)


def _drop(d, k):
    t = np.linspace(0, 2 * np.pi, 80)
    d.polygon([((100 + 68 * np.sin(u) * np.sin(u / 2) ** 1.4) * k, (104 - 96 * np.cos(u)) * k) for u in t], fill=255)
    d.polygon([(x * k, y * k) for x, y in ((56, 150), (150, 84), (154, 112), (76, 176))], fill=0)


def _tails(d, k):
    for i in range(3):
        d.polygon([(x * k, y * k) for x, y in ((8 + 62 * i, 190), (60 + 50 * i, 10 + 22 * i), (104 + 46 * i, 10 + 22 * i), (62 + 62 * i, 190))], fill=255)


def _bars(d, k):
    for i, h in enumerate((60, 120, 186, 104, 150, 50)):
        d.rounded_rectangle([c * k for c in (6 + 33 * i, 100 - h / 2, 28 + 33 * i, 100 + h / 2)], 10 * k, fill=255)


SIGNS = {
    "skornvik": lambda: _poly(((6, 190), (66, 10), (106, 10), (46, 190)), ((92, 190), (152, 10), (192, 10), (132, 190))),
    "solvenna": lambda: draw((200, 200), _sun), "orvellan": lambda: draw((200, 200), _orbit), "meridio": lambda: draw((200, 200), _globe),
    "zevanto": lambda: _poly(((118, 4), (30, 112), (86, 112), (62, 196), (100, 150), (128, 92), (80, 92)), ((176, 30), (128, 92), (150, 92), (112, 172), (190, 76), (150, 76))),
    "hexwerk": lambda: _poly(((4, 40), (196, 20), (110, 86), (60, 84)), ((40, 98), (150, 84), (92, 134), (70, 134)), ((72, 146), (114, 136), (84, 184))),
    "halcyra": lambda: draw((200, 200), _wave), "aurenza": lambda: draw((200, 200), _coin),
    "tessaro": lambda: _poly(((100, 4), (196, 100), (100, 196), (4, 100), (52, 100), (100, 148), (148, 100), (100, 52), (64, 88), (30, 74))),
    "petravane": lambda: draw((200, 200), _drop), "vermello": lambda: _poly(((6, 104), (46, 74), (82, 118), (168, 14), (196, 40), (84, 184))), "brackmere": lambda: draw((200, 200), _bridge),
    "indrava": lambda: draw((200, 200), _tails), "kelvanta": lambda: draw((200, 200), _chip), "fenwold": lambda: draw((200, 200), _gear), "mirevox": lambda: draw((200, 200), _bars),
    "rovante": lambda: _poly(((100, 6), (192, 92), (148, 92), (100, 48), (52, 92), (8, 92)), ((100, 84), (192, 170), (148, 170), (100, 126), (52, 170), (8, 170))),
    "glidanol": lambda: _poly(((100, 4), (196, 60), (196, 140), (100, 196), (100, 150), (154, 118), (154, 82), (100, 50)), ((84, 60), (84, 140), (14, 100))),
    "quillix": lambda: _poly(((180, 6), (60, 60), (18, 192), (40, 192), (62, 130), (120, 118), (100, 104), (150, 84), (132, 74))), "frenoro": lambda: draw((200, 200), _disc),
    "tidoro": lambda: draw((200, 200), _dial), "brunaldi": lambda: draw((200, 200), _bean), "lindqvar": lambda: _poly(((100, 6), (196, 190), (132, 190), (100, 120), (68, 190), (4, 190))),
}
LETTERS = {"skornvik": ("Montserrat", dict(weight=800)), "solvenna": ("Montserrat", dict(weight=700)), "orvellan": ("ArchivoBlack-Regular", {}), "meridio": ("ArchivoBlack-Regular", {}), "zevanto": ("Audiowide-Regular", {}),
           "hexwerk": ("SairaCondensed-Black", {}), "halcyra": ("Montserrat", dict(weight=600)), "aurenza": ("PlayfairDisplay", dict(weight=800)), "tessaro": ("SairaCondensed-Black", dict(slant=0.25)),
           "petravane": ("Montserrat", dict(weight=900)), "vermello": ("RacingSansOne-Regular", {}), "brackmere": ("Cinzel", dict(weight=900)), "indrava": ("Montserrat", dict(weight=900, slant=0.2)), "kelvanta": ("Audiowide-Regular", {}),
           "rovante": ("SairaCondensed-Black", dict(slant=0.2)), "fenwold": ("SairaCondensed-Black", {}), "mirevox": ("ArchivoBlack-Regular", {}), "glidanol": ("SairaCondensed-Bold", {}), "quillix": ("Audiowide-Regular", {}),
           "frenoro": ("ArchivoBlack-Regular", dict(slant=0.15)), "tidoro": ("Cinzel", dict(weight=700)), "brunaldi": ("PlayfairDisplay", dict(weight=900)), "lindqvar": ("Montserrat", dict(weight=700))}
BRANDS = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "brands.json")))["brands"]
SEEN = set()      # the brands on the car that is being painted


def may_share(team, year=2013):
    """The brand book's rules, for everything that was painted: complains by name."""
    on = {n: BRANDS[n] for n in SEEN}
    bad = [f"{n} is {b['title_of']}'s title partner" for n, b in on.items() if b["title_of"] not in (None, team)]
    bad += [f"{n} was founded in {b['founded']}" for n, b in on.items() if b["founded"] > year]
    for a, x in on.items():
        for b, y in on.items():
            if a < b and (x["domain"] == y["domain"] or x["domain"] in y["rivals"] or y["domain"] in x["rivals"]):
                bad.append(f"{a} ({x['domain']}) beside {b} ({y['domain']})")
    assert not bad, f"{team}: " + "; ".join(bad)
    assert any(b["title_of"] == team for b in on.values()), f"{team} has no title partner"


def fit(im, h):
    return np.asarray(Image.fromarray((im * 255).astype(np.uint8)).resize((max(1, round(im.shape[1] * h / im.shape[0])), h), Image.LANCZOS), float) / 255


def logo(name, ink, hue=None, sub=False, plate=None, edge=None, sign=True, stack=False, text=True):
    """A partner in full colour: ink for the name, hue for the sign; plate = the colour of a slanted plate behind, edge = its rim."""
    hue = ink if hue is None else hue
    SEEN.add(name)
    (font, how), text_, line = LETTERS[name], BRANDS[name]["name"], BRANDS[name]["line"]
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


def air_parts(k, t):
    """The small aero parts as the real cars wear them: bare carbon, or the colour of the body they stand on. A team's "aero" says which."""
    C = {n: rgb(h) for n, h in t["colours"].items()}
    C["carbon"] = (0.062, 0.064, 0.070)
    wear = {"paint_barge": "carbon", "paint_slat": "primary", "paint_podfin": "primary", **t.get("aero", {})}
    for part, colour in wear.items():
        k.put(C[colour], k.on(part))


def cockpit_marks(k, d):
    """What sits round a cockpit: a hatch with its screws, covers on the sidepods, and the signs the rules ask for."""
    body, ax, top = k.on("body"), np.abs(k.x), k.N[:, 1] > 0.55
    dark = np.array([0.02, 0.02, 0.025])
    ring = lambda dist, a=0.55: k.put(dark, a * np.clip(1.25 - np.abs(dist) / 0.0018, 0, 1) * (body & top))
    def screw(x, z):
        r = np.hypot(ax - x, k.z - z)
        k.put(dark, 0.75 * np.clip((0.0062 - r) / 0.0014, 0, 1) * (body & top))
        k.put(np.array([0.62, 0.63, 0.65]), 0.9 * np.clip((0.0038 - r) / 0.0014, 0, 1) * (body & top))
    def cover(x0, x1, z0, z1, r=0.022):
        u, v = np.abs(ax - (x0 + x1) / 2) - (x1 - x0) / 2 + r, np.abs(k.z - (z0 + z1) / 2) - (z1 - z0) / 2 + r
        ring(np.hypot(np.maximum(u, 0), np.maximum(v, 0)) + np.minimum(np.maximum(u, v), 0) - r)
        for x in (x0 + 0.013, x1 - 0.013):
            for z in (z0 + 0.013, 0.5 * (z0 + z1), z1 - 0.013):
                screw(x, z)
    s = d["pods"]
    out = s["out"] - 0.11
    cover(0.345, out, s["inlet_z"] - 0.47, s["inlet_z"] - 0.225)
    for z in (1.02, 1.55, 1.65):
        screw(0.045, z), screw(0.115, z)
    for x in (0.37, 0.45, 0.53):
        screw(x, s["inlet_z"] - 0.185)
    # the warning triangle, and the N of the neutral button in its ring (signs every car carries)
    bolt = draw((200, 200), lambda g, q: (g.polygon([(100 * q, 8 * q), (196 * q, 178 * q), (4 * q, 178 * q)], fill=255), g.line([(112 * q, 62 * q), (86 * q, 112 * q), (114 * q, 112 * q), (88 * q, 162 * q)], fill=0, width=11 * q)))
    n = draw((200, 200), lambda g, q: (g.ellipse((6 * q, 6 * q, 194 * q, 194 * q), outline=255, width=18 * q), g.line([(70 * q, 146 * q), (70 * q, 56 * q), (130 * q, 146 * q), (130 * q, 56 * q)], fill=255, width=16 * q)))
    at = 1.065
    disc = draw((200, 200), lambda g, q: g.ellipse((2 * q, 2 * q, 198 * q, 198 * q), fill=255))
    k.stamp(disc, rgb("#f4f4f2"), body, "top", (-0.095, at), 0.043)
    k.stamp(bolt, rgb("#f4c81c"), body, "top", (0.095, at), 0.046)
    k.stamp(n, rgb("#e0262c"), body, "top", (-0.095, at), 0.042)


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

