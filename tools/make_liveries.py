#!/usr/bin/env python3
"""Draws the art of the team cars (assets/cars/f1_2013_02), all of it invented: no real brand is in it.

    livery_design_00.png .. 09.png   one paint scheme per team, on the livery sheet of tools/unwrap_livery.py. The colours
                            are filled in by the game: red = how much of the texel is the team's second colour, green =
                            sponsors and marks in ink (white or black, whichever shows on the team colour), blue = bare
                            carbon, alpha = 255 - always white. What none of them covers is the team colour.
    livery_number.png       where the race numbers go: red, green = the place on the number's plate (0..1 across and
                            down), blue = 255 inside a plate
    livery_digits.png       the figures 0-9 in a row: red the figure, green the figure with its outline
    wheel_front.glb, wheel_rear.glb   (--wheels) the pictures in them get the invented tyre brand and plain rims

Every texel's place on the car is worked out first and the schemes are functions of that place, so a stripe or a word
runs on across the seams between the sheet's views. The brands are those of the trackside boards
(tools/make_venue_atlas.py). Needs numpy, Pillow and the fonts of that tool (OFL; only rendered, not shipped).

    python3 tools/make_liveries.py FONT_DIR [--wheels] [--check OUT_DIR]
"""
import argparse
import io
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

CAR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "cars", "f1_2013_02")
SAIRA, SAIRAB, ARCHIVO = "SairaCondensed-Black.ttf", "SairaCondensed-Bold.ttf", "ArchivoBlack-Regular.ttf"
BARLOW, MONT, PLAY = "BarlowCondensed-ExtraBoldItalic.ttf", "Montserrat%5Bwght%5D.ttf", "PlayfairDisplay%5Bwght%5D.ttf"
AUDIO, LOB, RACING = "Audiowide-Regular.ttf", "Lobster-Regular.ttf", "RacingSansOne-Regular.ttf"
CX = -0.028        # the car's middle, m to its left


def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    return json.loads(b[20:20 + n]), b[28 + n:]


def accessor(j, b, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    kind = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
    n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    assert v.get("byteStride", 0) in (0, np.dtype(kind).itemsize * n)
    return np.frombuffer(b, kind, a["count"] * n, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, n)


def places(size=2048):
    """Every texel's place and normal on the car (NaN where there is none) and whether it is one of the black parts."""
    meta = json.load(open(os.path.join(CAR, "car.json"), encoding="utf-8-sig"))
    views = json.load(open(os.path.join(CAR, "livery_views.json")))
    jb, bb = read_glb(os.path.join(CAR, "body.glb"))
    jf, bf = read_glb(os.path.join(CAR, meta["drs"]["file"]))
    pos, nrm, uv = [], [], []
    for (j, b), off in (((jb, bb), np.zeros(3)), ((jf, bf), np.array(meta["drs"]["pivot"]))):
        p = next(p for p in j["meshes"][0]["primitives"] if j["materials"][p["material"]]["name"] == meta["source_material"])
        at = p["attributes"]
        i = accessor(j, b, p["indices"]).astype(int).reshape(-1, 3)
        pos.append(accessor(j, b, at["POSITION"]).astype(float)[i] + off)
        nrm.append(accessor(j, b, at["NORMAL"]).astype(float)[i])
        uv.append(accessor(j, b, at["TEXCOORD_0"]).astype(float)[i])
    pos, nrm, uv = map(np.concatenate, (pos, nrm, uv))
    # which view each triangle lies in, from where it is on the sheet, and the nearest surfaces first
    s = views["texels_per_metre"]
    mid = uv.mean(1) * size
    out = np.zeros((len(pos), 3))
    for v in views["views"].values():
        w, h = v["size_m"][::-1] if v["turned"] else v["size_m"]
        x0, y0 = v["origin_texels"]
        m = (mid[:, 0] >= x0) & (mid[:, 0] <= x0 + w * s) & (mid[:, 1] >= y0) & (mid[:, 1] <= y0 + h * s)
        out[m] = v["outward"]
    order = np.argsort(-np.einsum("ij,ij->i", pos.mean(1), out), kind="stable")
    P = np.full((size, size, 3), np.nan)
    N = np.zeros((size, size, 3))
    hit = np.zeros((size, size), bool)
    dark = np.zeros((size, size), bool)
    for t in order:
        q = uv[t] * size
        x0, x1 = int(max(0, q[:, 0].min() - 1)), int(min(size - 1, q[:, 0].max() + 1))
        y0, y1 = int(max(0, q[:, 1].min() - 1)), int(min(size - 1, q[:, 1].max() + 1))
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        a, b, c = q
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-9 or gx.size == 0:
            continue
        l0 = ((b[1] - c[1]) * (gx - c[0]) + (c[0] - b[0]) * (gy - c[1])) / den
        l1 = ((c[1] - a[1]) * (gx - c[0]) + (a[0] - c[0]) * (gy - c[1])) / den
        l2 = 1 - l0 - l1
        m = (l0 >= -0.02) & (l1 >= -0.02) & (l2 >= -0.02)
        ys, xs = gy[m].astype(int), gx[m].astype(int)
        w = np.stack([l0[m], l1[m], l2[m]], -1)
        f = ~hit[ys, xs]
        P[ys[f], xs[f]] = w[f] @ pos[t]
        N[ys[f], xs[f]] = w[f] @ nrm[t]
        hit[ys[f], xs[f]] = True
        dark[ys[f], xs[f]] = not out[t].any()
    # bleed over the edges, so that filtering finds the same place there
    for _ in range(12):
        for ax, d in ((0, 1), (0, -1), (1, 1), (1, -1)):
            new = np.roll(hit, d, ax) & ~hit
            P[new], N[new] = np.roll(P, d, ax)[new], np.roll(N, d, ax)[new]
            dark[new] = np.roll(dark, d, ax)[new]
            hit |= new
    N /= np.maximum(np.linalg.norm(N, axis=2, keepdims=True), 1e-9)
    return P, N, hit, dark


def font(path, size, weight=None):
    f = ImageFont.truetype(os.path.join(FONTS, path), size)
    if weight and "wght" in path:
        f.set_variation_by_axes([weight])
    return f


def word(text, path, weight=None, stretch=1.0):
    """The word as a mask, cut to its ink, 220 px high."""
    f = font(path, 300, weight)
    im = Image.new("L", (int(f.getlength(text)) + 300, 620), 0)
    ImageDraw.Draw(im).text((150, 120), text, font=f, fill=255)
    im = im.crop(im.getbbox())
    return im.resize((max(1, int(im.width * 220 / im.height * stretch)), 220), Image.LANCZOS)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Car:
    def __init__(self):
        self.P, self.N, self.hit, self.dark = places()
        Q = np.nan_to_num(self.P, nan=-9.0)
        self.x, self.y, self.z = Q[..., 0] - CX, Q[..., 1], Q[..., 2]
        self.ax = np.abs(self.x)
        self.zero = np.zeros(self.hit.shape)

    def inside(self, d):
        """1 where d (m) is positive, with an edge about a texel wide."""
        return np.clip(0.5 + d / 0.0035, 0, 1)

    def plate(self, centre, right, up, facing, w, h, reach=1.0, need=0.25):
        """(u, v, on): the place on a flat plate of w by h metres held against the car, 0..1 across and down."""
        d = np.stack([self.x - centre[0], self.y - centre[1], self.z - centre[2]], -1)
        u, v = d @ np.array(right, float) / w + 0.5, 0.5 - d @ np.array(up, float) / h
        on = (u > 0) & (u < 1) & (v > 0) & (v < 1) & (self.N @ np.array(facing, float) > need) & self.hit & ~self.dark
        return u, v, on & (np.abs(d @ np.array(facing, float)) < reach)

    def stick(self, onto, mask, centre, right, up, facing, h, wmax, reach=1.0, need=0.25):
        """Lays a word on the car, h metres high unless that makes it wider than wmax."""
        w = h * mask.width / mask.height
        if w > wmax:
            w, h = wmax, h * wmax / w
        u, v, on = self.plate(centre, right, up, facing, w * 1.02, h * 1.04, reach, need)
        # as many pixels as the sheet has texels there, twice over
        tw = max(8, int(w * 640))
        a = np.asarray(mask.resize((tw, max(8, int(tw * h / w))), Image.LANCZOS)).astype(float) / 255
        a = np.pad(a, 1)
        px = np.clip(u[on] * a.shape[1] - 0.5, 0, a.shape[1] - 1.001)
        py = np.clip(v[on] * a.shape[0] - 0.5, 0, a.shape[0] - 1.001)
        i, k = px.astype(int), py.astype(int)
        fx, fy = px - i, py - k
        onto[on] = np.maximum(onto[on], (a[k, i] * (1 - fx) + a[k, i + 1] * fx) * (1 - fy) + (a[k + 1, i] * (1 - fx) + a[k + 1, i + 1] * fx) * fy)


SIDES = ((1, (0, 0, -1), (1, 0, 0)), (-1, (0, 0, 1), (-1, 0, 0)))      # sign of x, reading direction, facing

BRANDS = {
    "veloce": ("VELOCE", BARLOW, None, 1.3), "nordwind": ("NORDWIND", MONT, 800, 1), "apex": ("APEX", AUDIO, None, 1),
    "solaria": ("solaria", MONT, 700, 1), "banca": ("Banca Aurelia", PLAY, 800, 1), "kestrel": ("KESTREL", SAIRA, None, 1.15),
    "orbis": ("ORBIS", ARCHIVO, None, 1), "fontana": ("Fontana", LOB, None, 1), "voltara": ("VOLTARA", AUDIO, None, 1),
    "meridio": ("MERIDIO", ARCHIVO, None, 1), "rr2": ("RR2", RACING, None, 1),
}
# scheme, then the brands: sidepod, wings, chassis and nose, engine cover's tail
TEAMS = [
    (0, "voltara", "voltara", "banca", "orbis"), (1, "kestrel", "kestrel", "apex", "solaria"),
    (2, "orbis", "orbis", "meridio", "kestrel"), (3, "nordwind", "nordwind", "fontana", "voltara"),
    (4, "solaria", "solaria", "kestrel", "meridio"), (2, "banca", "meridio", "nordwind", "apex"),
    (3, "apex", "apex", "voltara", "fontana"), (0, "meridio", "meridio", "orbis", "nordwind"),
    (1, "banca", "banca", "solaria", "orbis"), (4, "fontana", "fontana", "apex", "banca"),
]


def carbon(c):
    """The low parts, bare on every car: floor, undercut, keel, wing main planes, the foot of the rear wing."""
    x, ax, y, z = c.x, c.ax, c.y, c.z
    k = c.zero.copy()
    k[c.dark] = 1
    body = (z < 0.95) & (z > -1.75)
    k = np.maximum(k, body * c.inside(0.215 + 0.10 * smooth(-0.2, -1.0, z) - y))
    k = np.maximum(k, (z >= 0.5) * (z < 1.75) * (ax < 0.35) * c.inside(0.33 + 0.10 * smooth(1.2, 1.7, z) - y))
    k = np.maximum(k, (ax > 0.30) * (z > 0.45) * (z < 0.95) * c.inside(0.36 - y))               # bargeboards
    k = np.maximum(k, (z > 1.75) * (y < 0.35) * c.inside(0.125 - y))                             # front wing's main plane
    k = np.maximum(k, (z < -1.7) * c.inside(0.56 - y))                                           # rear wing's foot
    k = np.maximum(k, (z < -1.7) * (ax < 0.36) * (y > 0.6) * c.inside(0.885 - y))                # its main plane
    k = np.maximum(k, (z > -1.75) * (z < -0.8) * (ax > 0.25) * (y < 0.5) * c.inside(-0.86 - z))  # the tail of the sidepods
    return np.maximum(k, (z > -1.75) * (z < -1.2) * (y < 0.55) * c.inside(0.40 + 0.35 * (-1.2 - z) - y))


def scheme(c, n):
    """The second colour."""
    x, ax, y, z = c.x, c.ax, c.y, c.z
    s = c.zero.copy()
    nose = z > 0.95
    fwing = (z > 1.75) & (y < 0.36) & (ax > 0.16)
    rwing = z < -1.72
    mid = ~nose & ~rwing
    if n == 0:      # a cut across the tail, a dipped nose
        cut = z + 0.95 - 0.55 * (y - 0.6)
        s = np.maximum(s, mid * np.maximum(c.inside(-cut), c.inside(0.012 - np.abs(cut - 0.045))))
        d = z - 2.38 - 0.9 * ax
        s = np.maximum(s, nose * ~fwing * np.maximum(c.inside(d), c.inside(0.010 - np.abs(d + 0.04))))
    elif n == 1:    # a spine from the nose to the tail, and a sill
        s = np.maximum(s, (nose | (z > -0.15)) * ~fwing * (y > 0.36) * np.maximum(c.inside(0.045 - ax), c.inside(0.006 - np.abs(ax - 0.063))))
        s = np.maximum(s, mid * (z < -0.1) * (y > 0.6) * c.inside(0.040 - ax))
        s = np.maximum(s, mid * c.inside(0.265 + 0.10 * smooth(-0.2, -1.0, z) - y))
    elif n == 2:    # flanks: a blade along the nose that opens into the sidepod
        half = 0.065 * smooth(2.45, 1.1, z)
        line = 0.375 + 0.10 * smooth(1.0, 2.3, z)
        s = np.maximum(s, (z > 0.45) * (ax < 0.36) * ~fwing * (half > 0) * np.maximum(c.inside(half - np.abs(y - line)), c.inside(0.006 - np.abs(y - line - half - 0.02))))
        s = np.maximum(s, (z <= 0.55) * mid * np.maximum(c.inside(0.27 + 0.42 * smooth(-0.35, -1.55, z) - y), 0))
    elif n == 3:    # bars, wide to narrow, over the tail and on the nose
        d = -(z + 0.92) + 0.55 * (y - 0.6)
        for at, w in ((0.04, 0.045), (0.15, 0.034), (0.245, 0.024), (0.325, 0.016)):
            s = np.maximum(s, mid * c.inside(w - np.abs(d - at)))
        d = z - 2.28 - 0.8 * ax
        for at, w in ((0.0, 0.024), (0.075, 0.016), (0.13, 0.010)):
            s = np.maximum(s, nose * ~fwing * (y > 0.3) * c.inside(w - np.abs(d - at)))
    else:           # two-tone: the lower half, under a wave
        wave = 0.475 - 0.20 * np.exp(-((z + 0.05) / 0.55) ** 2) + 0.30 * smooth(-0.6, -1.6, z) - 0.03 * smooth(1.2, 2.2, z)
        lower = c.inside(wave - y)
        s = np.maximum(s, (mid | nose) * ~fwing * np.maximum(lower, c.inside(0.007 - np.abs(y - wave - 0.022))))
    # on all of them: mirrors, the wings' endplates, the lip of the air intake
    s = np.maximum(s, (ax > 0.30) * (y > 0.60) * (z > 0.42) * (z < 0.75))
    s = np.maximum(s, fwing * (ax > 0.62) * (np.abs(c.N[..., 0]) > 0.7))
    s = np.maximum(s, rwing * (ax > 0.30) * c.inside(0.72 + 0.25 * (z + 1.95) - y))
    return s * c.hit


def design(c, team, words):
    n, title, wing, side, tail = TEAMS[team]
    k, s = carbon(c), scheme(c, n)
    ink, white = c.zero.copy(), c.zero.copy()
    up, y1, z1 = (0, 1, 0), (0, 1, 0), (0, 0, 1)
    for sgn, right, face in SIDES:
        c.stick(ink, words[title], (0, 0.435, -0.10), right, up, face, 0.135, 0.78)
        c.stick(ink, words[side], (0, 0.515 if n != 2 else 0.54, 1.18), right, up, face, 0.062, 0.55)
        c.stick(ink, words["veloce"], (0, 0.60, -1.18), right, up, face, 0.05, 0.30)
        c.stick(ink, words[wing], (0, 0.88, -2.0), right, up, face, 0.07, 0.38, reach=2)
        c.stick(ink, words[tail], (0.47 * sgn, 0.6, -0.08), (-1, 0, 0), z1, y1, 0.055, 0.25, need=0.75)   # sidepod tops, for the T-cam
    c.stick(ink, words[title], (0, 0.6, 1.30), (-1, 0, 0), z1, y1, 0.07, 0.25)                          # before the cockpit, for the T-cam
    c.stick(ink, words[wing], (0, 0.970, -2.08), (1, 0, 0), up, (0, 0.3, 0.95), 0.045, 0.52, reach=0.07, need=0.5)   # rear wing, from the front
    c.stick(ink, words[wing], (0, 0.945, -2.1), (-1, 0, 0), up, (0, -0.35, -0.94), 0.075, 0.60, need=0.5)                # and from behind
    bare = np.clip(k, 0, 1)
    white = np.maximum(white, ink * (bare > 0.5))
    ink = ink * (bare <= 0.5)
    ink2 = ink * (s <= 0.5)                      # on the second colour a word shows in the team colour
    s = s * (1 - ink) * (1 - bare)
    b = bare * (1 - white)
    px = np.stack([s, ink2, b, 1 - white], -1)
    return Image.fromarray((np.clip(px, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")


def numbers(c):
    m = np.zeros(c.hit.shape + (3,))
    plates = [((0, 0.765, -0.60), r, (0, 1, 0), f, 0.36, 0.24) for _, r, f in SIDES]
    plates.append(((0, 0.5, 1.93), (1, 0, 0), (0, 0, -1), (0, 1, 0), 0.27, 0.18))
    for p in plates:
        u, v, on = c.plate(*p)
        m[on] = np.stack([u[on], v[on], np.ones(on.sum())], -1)
    return Image.fromarray((m * 255 + 0.5).astype(np.uint8), "RGB")


def digits():
    """Ten figures, each in a cell of 96 x 160."""
    out = Image.new("RGB", (960, 160))
    f = font(ARCHIVO, 172)
    for d in range(10):
        im = Image.new("L", (400, 400), 0)
        ImageDraw.Draw(im).text((100, 80), str(d), font=f, fill=255)
        im = im.crop(im.getbbox())
        im = im.resize((min(78, int(1.15 * im.width * 132 / im.height)), 132), Image.LANCZOS)
        cell = Image.new("L", (96, 160), 0)
        cell.paste(im, ((96 - im.width) // 2, 14))
        fat = cell.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(0.8))
        out.paste(Image.merge("RGB", (cell, fat, Image.new("L", cell.size))), (96 * d, 0))
    return out


def ring_text(im, text, path, r0, r1, middle, weight=None, stretch=1.0):
    """A word along a circle about the picture's middle, its feet towards it, centred at an angle (rad, 0 at the top)."""
    w = np.pad(np.asarray(word(text, path, weight, stretch)).astype(float) / 255, 1)
    H = im.shape[0]
    yy, xx = np.mgrid[0:H, 0:H] + 0.5 - H / 2
    r = np.hypot(xx, yy)
    a = (np.arctan2(xx, -yy) - middle + math.pi) % (2 * math.pi) - math.pi
    px = a * (r0 + r1) / 2 * w.shape[0] / (r1 - r0) + w.shape[1] / 2
    py = (r1 - r) / (r1 - r0) * w.shape[0]
    on = (px > 0) & (px < w.shape[1] - 1) & (py > 0) & (py < w.shape[0] - 1)
    return np.where(on, w[np.clip(py, 0, w.shape[0] - 1).astype(int), np.clip(px, 0, w.shape[1] - 1).astype(int)], 0)


def sidewall(old):
    """The tyre's flank: rubber, the compound's colour (yellow; the game recolours it) in two arcs and the maker's name."""
    big = 2048
    yy, xx = np.mgrid[0:big, 0:big] + 0.5 - big / 2
    r = np.hypot(xx, yy) / 2
    a = np.abs(np.arctan2(xx, -yy))
    rubber = np.median(np.asarray(old.convert("RGB")).reshape(-1, 3), axis=0)
    noise = np.random.default_rng(5).normal(0, 1.6, (big, big, 1))
    im = rubber + noise + 3.0 * (np.abs(r[..., None] - 455) < 2) + 3.0 * (np.abs(r[..., None] - 330) < 2)
    k = ((r > 411) & (r < 441) & (a > 0.80) & (a < 2.36)).astype(float)
    k = np.maximum(k, ring_text(im, "VELOCE", BARLOW, 2 * 350, 2 * 436, 0.0, stretch=1.35))
    k = np.maximum(k, ring_text(im, "GOMME", BARLOW, 2 * 362, 2 * 430, math.pi, stretch=1.35))
    im = im * (1 - k[..., None]) + np.array((255, 218, 0.0)) * k[..., None]
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8)).resize(old.size, Image.LANCZOS).convert("RGBA")


def plain_rim(old):
    """The rim without its maker's stickers: what lies an eighth of a turn away goes in their place."""
    rgb = np.asarray(old.convert("RGB")).astype(int)
    turned = np.asarray(old.convert("RGB").rotate(45, Image.BICUBIC))
    h, w = rgb.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot(xx - w / 2, yy - h / 2) / h
    blue = (rgb[..., 2] > rgb[..., 0] + 45) & (r > 0.36) & (r < 0.47)
    blue = np.asarray(Image.fromarray((blue * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(25)).filter(ImageFilter.MinFilter(17))) > 0
    out = rgb.copy()
    out[blue] = turned[blue]
    return Image.fromarray(out.astype(np.uint8)).convert("RGBA")


def wheels(check):
    for name in ("wheel_front.glb", "wheel_rear.glb"):
        path = os.path.join(CAR, name)
        j, b = read_glb(path)
        new = {}
        for im in j["images"]:
            v = j["bufferViews"][im["bufferView"]]
            old = Image.open(io.BytesIO(b[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]))
            im2 = sidewall(old) if old.size == (1024, 1024) else plain_rim(old) if old.size == (512, 512) else None
            if im2:
                f = io.BytesIO()
                im2.convert("RGB").save(f, "PNG", optimize=True)
                new[im["bufferView"]] = f.getvalue()
                if check:
                    im2.save(os.path.join(check, f"{name[:-4]}_{old.width}.png"))
        out = b""
        for i, v in enumerate(j["bufferViews"]):
            data = new.get(i, b[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]])
            v["byteOffset"], v["byteLength"] = len(out), len(data)
            out += data + b"\0" * (-len(data) % 4)
        j["buffers"][0]["byteLength"] = len(out)
        text = json.dumps(j, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(out)) + struct.pack("<I4s", len(text), b"JSON") + text +
                    struct.pack("<I4s", len(out), b"BIN\0") + out)


def colour(px, first, second):
    """The sheet as the game fills it in (see CarRender::paintSet)."""
    a = np.asarray(px).astype(float) / 255
    ink = np.array((245, 245, 245) if np.dot(first, (0.3, 0.59, 0.11)) < 140 else (16, 16, 18), float)
    w = 1 - a[..., 3]
    t = np.clip(1 - a[..., 0] - a[..., 1] - a[..., 2] - w, 0, 1)
    im = t[..., None] * first + a[..., 0:1] * np.array(second, float) + a[..., 1:2] * ink + a[..., 2:3] * np.array((20, 20, 22.0)) + w[..., None] * 245.0
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8))


def main():
    global FONTS
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("fonts")
    ap.add_argument("--wheels", action="store_true", help="only repaint the pictures in the wheels")
    ap.add_argument("--check", help="also write the sheets in example colours to this folder")
    a = ap.parse_args()
    FONTS = a.fonts
    if a.wheels:
        return wheels(a.check)
    words = {k: word(t, f, w, st) for k, (t, f, w, st) in BRANDS.items()}
    c = Car()
    digits().save(os.path.join(CAR, "livery_digits.png"), optimize=True)
    numbers(c).save(os.path.join(CAR, "livery_number.png"), optimize=True)
    for t in range(len(TEAMS)):
        d = design(c, t, words)
        d.save(os.path.join(CAR, f"livery_design_{t:02d}.png"), optimize=True)
        if a.check:
            col = [((200, 25, 30), (240, 240, 240)), ((25, 70, 190), (240, 240, 240)), ((240, 120, 15), (18, 30, 70)), ((25, 140, 60), (240, 205, 60)),
                   ((245, 205, 20), (22, 22, 24)), ((110, 45, 160), (235, 235, 240)), ((0, 150, 140), (20, 24, 30)), ((240, 240, 240), (190, 25, 35)),
                   ((15, 25, 70), (205, 165, 75)), ((22, 22, 24), (190, 195, 200))][t]
            colour(d, *col).save(os.path.join(a.check, f"sheet_{t}.png"))


if __name__ == "__main__":
    main()
