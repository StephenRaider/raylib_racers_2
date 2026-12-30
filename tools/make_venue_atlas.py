#!/usr/bin/env python3
"""Draws the viewer's trackside atlas: assets/venues/kit/atlas.png and atlas.txt ("name x y w h" in pixels).

Advertising boards (invented brands), the crowd's people, marshals, windows, garage interiors, signs. All of it is
drawn here; nothing is copied from photographs. The typefaces are SIL Open Font Licence families from Google Fonts,
only rendered into the picture, not shipped.   usage: make_venue_atlas.py FONT_DIR OUT_DIR"""
import random, sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import numpy as np

FONTS, OUT = sys.argv[1], sys.argv[2]
S = 2048
rng = random.Random(7)
atlas = Image.new("RGBA", (S, S), (128, 128, 128, 0))
layout = []
PAD = 8
pictures = []


def put(name, im, h=None):
    """h: the height to write down, if only the upper part of im is what the name stands for."""
    pictures.append((name, im.convert("RGBA"), h or im.height))


def pack():
    """Skyline packing, the tallest first, with an 8 px gutter that repeats the edge pixels (so mipmaps do not bleed)."""
    sky = np.zeros(S, int)
    for name, im, tall in sorted(pictures, key=lambda p: (-p[1].height, -p[1].width)):
        w, h = im.width + 2 * PAD, im.height + 2 * PAD
        best = min((int(sky[x:x + w].max()), x) for x in range(0, S - w + 1, 4))
        y, x = best
        assert y + h <= S, f"atlas full at {name}"
        sky[x:x + w] = y + h
        a = np.pad(np.asarray(im), ((PAD, PAD), (PAD, PAD), (0, 0)), mode="edge")
        atlas.paste(Image.fromarray(a), (x, y))
        layout.append(f"{name} {x + PAD} {y + PAD} {im.width} {tall}")
    return int(sky.max())


def font(name, size, wght=None):
    f = ImageFont.truetype(os.path.join(FONTS, name), size)
    if wght:
        f.set_variation_by_axes([wght])
    return f


SAIRA, SAIRAB, ARCHIVO = "SairaCondensed-Black.ttf", "SairaCondensed-Bold.ttf", "ArchivoBlack-Regular.ttf"
RACING, BARLOW, MONT = "RacingSansOne-Regular.ttf", "BarlowCondensed-ExtraBoldItalic.ttf", "Montserrat%5Bwght%5D.ttf"
PLAY, RIGHT, AUDIO, LOB = "PlayfairDisplay%5Bwght%5D.ttf", "Righteous-Regular.ttf", "Audiowide-Regular.ttf", "Lobster-Regular.ttf"


def word(text, fname, colour, w, h, wght=None, track=0, stretch=None):
    """The word filling at most w x h."""
    f = font(fname, 200, wght)
    pad = 40
    width = int(sum(f.getlength(c) + track for c in text)) + 2 * pad if track else int(f.getlength(text)) + 2 * pad
    im = Image.new("L", (width, 340), 0)
    d = ImageDraw.Draw(im)
    if track:
        x = pad
        for c in text:
            d.text((x, 40), c, font=f, fill=255)
            x += f.getlength(c) + track
    else:
        d.text((pad, 40), text, font=f, fill=255)
    im = im.crop(im.getbbox())
    k = min(w / im.width, h / im.height)
    sx = k if not stretch else min(w / im.width, k * stretch)
    im = im.resize((max(1, int(im.width * sx)), max(1, int(im.height * k))), Image.LANCZOS)
    out = Image.new("RGBA", im.size, colour + (0,))
    out.putalpha(im)
    return out


def weather(im, amount=2.5):
    """Vinyl is never perfectly even: a faint vertical falloff, sheet joints and some noise."""
    a = np.asarray(im.convert("RGB")).astype(float)
    h, w = a.shape[:2]
    n = np.random.default_rng(w * h + int(a[0, 0].sum())).normal(0, 1, (h // 8 + 1, w // 8 + 1))
    n = np.asarray(Image.fromarray(n.astype(np.float32)).resize((w, h), Image.BICUBIC))
    a += n[..., None] * amount * 0.7
    a *= np.linspace(1.02, 0.94, h)[:, None, None]
    a[-3:] *= 0.8
    a[:2] *= 1.04
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert("RGBA")


BW, BH = 640, 128


def board(name, bg, items, marks=None):
    im = Image.new("RGBA", (BW * 2, BH * 2), bg + (255,))
    if marks:
        marks(ImageDraw.Draw(im))
    for (wd, cx, cy) in items:
        im.alpha_composite(wd, (int(cx * 2 - wd.width / 2), int(cy * 2 - wd.height / 2)))
    put(name, weather(im.resize((BW, BH), Image.LANCZOS)))


W_, K_ = (232, 232, 228), (22, 22, 24)
Y_, G_, R_, B_, N_ = (232, 188, 28), (18, 104, 62), (184, 28, 34), (28, 72, 150), (20, 32, 66)
T_, O_, V_, SK = (22, 128, 128), (212, 92, 26), (92, 40, 118), (92, 156, 206)

# --- advertising boards, 5 m x 1 m each
# VELOCE tyres: yellow and black, the reverse, and a red word on yellow
board("ad_veloce_y", Y_, [(word("VELOCE", BARLOW, R_, 900, 190, stretch=1.35), 320, 64)])
board("ad_veloce_k", K_, [(word("VELOCE", BARLOW, Y_, 760, 170, stretch=1.25), 250, 64), (word("GOMME", SAIRAB, W_, 300, 74), 540, 64)])


def nordmark(d):
    for k, c in enumerate([(210, 236, 226), (150, 210, 188), (88, 176, 140)]):
        d.polygon([(70 + k * 46, 206), (120 + k * 46, 50), (152 + k * 46, 50), (102 + k * 46, 206)], fill=c)


board("ad_nordwind_g", G_, [(word("NORDWIND", MONT, W_, 830, 130, 800), 395, 64)], nordmark)
board("ad_nordwind_w", W_, [(word("NORDWIND", MONT, G_, 830, 130, 800), 395, 64)],
      lambda d: [d.polygon([(70 + k * 46, 206), (120 + k * 46, 50), (152 + k * 46, 50), (102 + k * 46, 206)], fill=G_) for k in range(3)])


def apexmark(c):
    def f(d):
        d.polygon([(110, 212), (200, 40), (290, 212), (236, 212), (200, 136), (164, 212)], fill=c)
    return f


board("ad_apex_b", B_, [(word("APEX", AUDIO, W_, 560, 150), 320, 64), (word("ENERGY", MONT, (196, 214, 240), 270, 56, 600), 540, 68)], apexmark(W_))
board("ad_apex_w", W_, [(word("APEX", AUDIO, B_, 560, 150), 320, 64), (word("ENERGY", MONT, B_, 270, 56, 600), 540, 68)], apexmark(R_))
board("ad_rr2_r", R_, [(word("RR2", RACING, W_, 420, 200), 150, 64), (word("GRAND PRIX SERIES", SAIRAB, W_, 640, 86), 440, 64)])
board("ad_rr2_k", K_, [(word("RR2", RACING, W_, 420, 200), 150, 64), (word("GRAND PRIX SERIES", SAIRAB, W_, 640, 86), 440, 64)],
      lambda d: d.rectangle((0, 236, 1280, 256), fill=R_))
board("ad_solaria_w", W_, [(word("solaria", MONT, K_, 640, 150, 700), 290, 60), (word("TELECOM", MONT, (110, 110, 112), 250, 40, 600), 530, 74)],
      lambda d: d.ellipse((60, 68, 180, 188), fill=O_))
board("ad_banca_n", N_, [(word("Banca Aurelia", PLAY, (222, 196, 140), 1080, 170, 700), 320, 62)])
board("ad_kestrel_t", T_, [(word("KESTREL", SAIRA, W_, 700, 170), 230, 64), (word("AIRWAYS", SAIRAB, (200, 232, 230), 380, 88), 510, 64)])
board("ad_orbis_o", O_, [(word("ORBIS LOGISTICA", ARCHIVO, W_, 1130, 130), 320, 64)])
board("ad_fontana_g", (58, 122, 48), [(word("Fontana", LOB, W_, 640, 190), 200, 62), (word("ACQUA MINERALE", SAIRAB, W_, 440, 64), 500, 68)])
board("ad_voltara_v", V_, [(word("VOLTARA", AUDIO, W_, 640, 140), 210, 64), (word("CLOUD", MONT, (216, 190, 230), 400, 96, 500), 500, 64)])
board("ad_meridio_w", W_, [(word("MERIDIO", ARCHIVO, R_, 760, 140), 250, 64), (word("OROLOGI", MONT, K_, 320, 60, 600), 540, 66)])

# --- people


YY, XX = np.mgrid[0:416, 0:160].astype(float)
grain = np.random.default_rng(5)
LIGHT = np.array([-0.34, -0.80, 0.50])  # from above, a little from the left and the front (x right, y down, z to the reader)


def smooth_noise(h, w, cell):
    n = grain.normal(0, 1, (h // cell + 3, w // cell + 3)).astype(np.float32)
    return np.asarray(Image.fromarray(n).resize((w, h), Image.BICUBIC))


class Figure:
    """Painted from the back to the front out of rounded parts. Every part is lit by its own roundness and darkens what
    lies right behind it, which is what tells an arm from the chest at 40 pixels."""

    def __init__(self, h):
        self.h, self.rgb, self.a = h, np.zeros((h, 160, 3)), np.zeros((h, 160))
        self.x, self.y = XX[:h], YY[:h]

    def add(self, mask, nx, ny, colour, rough=0.0, contact=0.42):
        """mask 0..1; nx, ny: how far the surface leans over to the right and downwards, -1..1"""
        if contact:
            near = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(6)).transform(
                (160, self.h), Image.AFFINE, (1, 0, -2, 0, 1, -5))) / 255.0
            self.rgb *= (1 - contact * np.clip(near * 1.5, 0, 1))[..., None]
        nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0.03, 1))
        lit = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
        shade = 0.44 + 0.30 * (0.5 - 0.5 * ny) + 0.62 * lit
        if rough:
            shade = shade * (1 + rough * smooth_noise(self.h, 160, 12) + 0.5 * rough * smooth_noise(self.h, 160, 5))
        c = np.asarray(colour, float) * shade[..., None] if np.ndim(colour) == 1 else colour * shade[..., None]
        self.rgb += (c - self.rgb) * mask[..., None]
        self.a = np.maximum(self.a, mask)

    def limb(self, p, q, r0, r1, colour, rough=0.10, contact=0.42):
        dx, dy = q[0] - p[0], q[1] - p[1]
        l2 = dx * dx + dy * dy + 1e-6
        t = np.clip(((self.x - p[0]) * dx + (self.y - p[1]) * dy) / l2, 0, 1)
        r = r0 + (r1 - r0) * t
        ex, ey = self.x - p[0] - t * dx, self.y - p[1] - t * dy
        self.add(np.clip(r - np.hypot(ex, ey) + 0.5, 0, 1), np.clip(ex / r, -1, 1), np.clip(ey / r, -1, 1), colour, rough, contact)

    def oval(self, cx, cy, rx, ry, colour, y0=-1e9, y1=1e9, rough=0.0, contact=0.0, power=2.0, x0=-1e9, x1=1e9):
        ex, ey = (self.x - cx) / rx, (self.y - cy) / ry
        d = (np.abs(ex) ** power + np.abs(ey) ** power) ** (1 / power)
        m = np.clip((1 - d) * min(rx, ry) + 0.5, 0, 1) * (self.y >= y0) * (self.y <= y1) * (self.x >= x0) * (self.x <= x1)
        self.add(m, np.clip(ex, -1, 1) * 0.95, np.clip(ey, -1, 1) * 0.95, colour, rough, contact)

    def torso(self, cx, top, bottom, hw, waist, colour, folds):
        """sloping shoulders, arms' roots, a waist; `folds` how loose the cloth hangs"""
        t = np.clip((self.y - top) / (bottom - top), 0, 1)
        half = hw * (0.42 + 0.58 * np.clip(t / 0.17, 0, 1) ** 0.5) + (waist - hw) * np.clip((t - 0.25) / 0.75, 0, 1)
        ex = (self.x - cx) / half
        m = np.clip((1 - np.abs(ex)) * half + 0.5, 0, 1) * np.clip(self.y - top + 0.5, 0, 1) * np.clip(bottom - self.y + 0.5, 0, 1)
        nx = np.clip(np.sign(ex) * np.abs(ex) ** 1.7, -1, 1) * 0.92
        ny = -0.55 * np.clip(1 - t / 0.28, 0, 1) + 0.28 * np.clip((t - 0.35) / 0.65, 0, 1)
        # creases: slanting down from the armpits, sagging round the middle
        ph = grain.uniform(0, 6.28)
        slant = np.sin((self.y + 0.55 * np.abs(self.x - cx) * np.sign(grain.uniform(-1, 1)) + 7 * smooth_noise(self.h, 160, 24)) / 6.6 + ph)
        ny = np.clip(ny + folds * slant * np.clip(t * 1.6, 0, 1), -0.95, 0.95)
        self.add(m, nx, ny, colour, 0.07)
        return m


def person(standing, shirt, trousers, skin, hair, cap, arms, gear=None, back=False):
    """arms: 0 down or in the lap, 1 both up, 2 a phone before the face, 3 clapping, 4 leaning forward, 5 one arm up, 6 folded"""
    h = 416 if standing else 320
    f = Figure(h)
    sh = lambda c, k: tuple(float(max(0, min(255, v * k))) for v in c)
    cx = 80 + rng.randint(-7, 7)
    hw = rng.randint(35, 44)  # half the shoulders
    top = 102 + rng.randint(0, 14)
    lean = 0
    if arms == 4 and not standing:
        top += 24
        lean = rng.randint(-7, 7)
    waist = top + 122
    wear = rng.choice(["tee", "tee", "tee", "jacket", "long", "hoops", "sides", "hood"]) if gear is None else "tee"
    second = rng.choice([(206, 204, 198), (44, 46, 54), sh(shirt, 0.55), (120, 122, 126)])
    sleeve = second if wear == "sides" else shirt
    if standing:
        short = rng.random() < 0.3 and gear is None
        bend = rng.randint(-5, 5)
        for sx in (1, -1):
            kx, foot = cx + sx * 19 + bend, cx + sx * (18 + rng.randint(0, 6))
            f.limb((cx + sx * 16, waist), (kx, waist + 76), 19, 14, trousers, 0.12, 0.3)
            f.limb((kx, waist + 76), (foot, h - 22), 14 if not short else 10, 11 if not short else 8, skin if short else trousers, 0.12, 0.1)
            f.oval(foot + sx * 3, h - 13, 15, 10, rng.choice([(52, 50, 50), (150, 148, 144), (70, 60, 52)]) if sx > 0 else (72, 70, 70))
    else:
        # the thighs come towards the reader: knees low and wide, shins below them in the shade
        for sx in (1, -1):
            kx = cx + sx * (24 + rng.randint(-3, 7))
            f.limb((kx, waist + 48), (kx - sx * 3, h + 8), 14, 12, sh(trousers, 0.62), 0.1)
            f.limb((cx + sx * 15, waist + 4), (kx, waist + 40), 21, 19, trousers, 0.12)
    # the body
    if wear in ("hoops",):
        stripe = (np.sin(f.y / 5.2) > 0.1)[..., None]
        cloth = np.where(stripe, np.asarray(shirt, float), np.asarray(second, float))
    elif wear == "jacket" and not back:
        w = 5 + 9 * np.clip((f.y - top) / 122, 0, 1)
        cloth = np.where((np.abs(f.x - cx - lean) < w)[..., None], np.asarray(second, float), np.asarray(shirt, float))
    else:
        cloth = np.tile(np.asarray(shirt, float), (h, 160, 1))
    if gear == "vest":
        bands = (np.abs(f.y - top - 68) < 7) | ((np.abs(np.abs(f.x - cx) - 21) < 5) & (f.y < top + 62))
        cloth = np.where(bands[..., None], np.array([214.0, 214, 200]), cloth)
    elif not back and wear in ("tee", "long", "hood") and (gear == "print" or rng.random() < 0.28):
        # a small badge on the chest, or a line of print too small to read
        c = np.array([206.0, 204, 200]) if sum(shirt) < 380 else np.array([84.0, 80, 90])
        if rng.random() < 0.6:
            m = np.hypot(f.x - cx - 15, f.y - top - 34) < 6
        else:
            m = (np.abs(f.x - cx) < 14) & (np.abs(f.y - top - 42) < 4) & (np.sin(f.x * 1.1) > -0.5)
        cloth = np.where(m[..., None], c * 0.8 + 0.2 * cloth, cloth)
    elif back and rng.random() < 0.3:
        m = (np.abs(f.x - cx) < 15) & (np.abs(f.y - top - 38) < 5)
        cloth = np.where(m[..., None], np.asarray(second, float), cloth)
    upper, fore = 13, 9
    bare = sleeve if wear in ("jacket", "long", "hood") else skin
    if back:  # the forearms are before the body: seen past it only when they are up
        pass
    f.limb((cx + lean, top - 14), (cx, top + 12), 11, 13, sh(skin, 0.74), 0, 0)
    f.torso(cx + lean * 0.5, top, waist + (8 if standing else 14), hw, hw * (0.86 if standing else 0.94), cloth, 0.26)
    if wear == "hood":
        f.oval(cx + lean, top + 6, 24, 11, sh(shirt, 0.86), contact=0.3)
    elif not back:
        f.oval(cx + lean, top + 2, 13, 9, sh(skin, 0.86))

    def arm(sx, elbow, hand, first=False):
        s0 = (cx + lean * 0.7 + sx * (hw - 5), top + 17)
        f.limb(s0, elbow, upper, upper - 2, sleeve, 0.12)
        if wear not in ("jacket", "long", "hood"):  # a short sleeve ends above the elbow
            mid = (s0[0] + (elbow[0] - s0[0]) * 0.72, s0[1] + (elbow[1] - s0[1]) * 0.72)
            f.limb(mid, elbow, upper - 3, fore, skin, 0.03, 0)
        f.limb(elbow, hand, fore + (1 if bare is not skin else 0), fore - 2, bare, 0.05)
        f.oval(hand[0], hand[1], 8.5, 9.5, skin)

    def head():
        hx, hy = cx + lean * 1.5 + rng.randint(-3, 3), top - 42 + (10 if arms == 4 else 0)
        turn = rng.randint(-6, 6)
        long = rng.random() < 0.3
        if long:
            if back:
                f.oval(hx, hy + 12, 25, 40, sh(hair, 0.85), rough=0.15, contact=0.35)
            else:  # down either side, the neck between
                for sx in (-1, 1):
                    f.limb((hx + sx * 18, hy - 8), (hx + sx * 21, hy + 42), 8, 6, sh(hair, 0.9), 0.15, 0.3)
        f.oval(hx, hy, 21, 29, skin, contact=0.5, power=2.2)
        for sx in (-1, 1):
            f.oval(hx + sx * 21 - turn * 0.4, hy + 2, 4, 7, sh(skin, 0.86))
        shades, beard = rng.random() < 0.28, rng.random() < 0.22 and not long
        if back:
            f.oval(hx, hy - 3, 23, 29, hair, rough=0.16)
        else:
            u = hx + turn
            if beard:
                f.oval(u * 0.5 + hx * 0.5, hy + 17, 16, 13, sh(hair, 1.15), rough=0.1)
            if shades:
                f.oval(u, hy + 1, 17, 5.5, (34, 32, 36), power=4)
            else:
                for sx in (-1, 1):
                    f.oval(u + sx * 8, hy - 1, 6, 4.5, sh(skin, 0.56))
            f.oval(u + 1, hy + 8, 3.5, 7, sh(skin, 1.1))
            f.oval(u, hy + 13, 5, 2, sh(skin, 0.7))
            f.oval(u, hy + 19, 7, 2.6, sh(skin, 0.55) if arms not in (1, 5) else (96, 40, 38))
            if not cap:  # the hair over the brow and down the temples
                f.oval(hx - turn * 0.5, hy - 14, 24, 19, hair, y1=hy - 11 + rng.randint(-5, 3), rough=0.18)
                for sx in (-1, 1):
                    f.oval(hx + sx * 20, hy - 7, 4, 11, sh(hair, 0.9))
        if cap:
            if rng.random() < 0.75 or back:
                f.oval(hx, hy - 10, 24, 22, cap, y1=hy - 6 if not back else hy + 1, rough=0.05)
            else:  # a sun hat
                f.oval(hx, hy - 14, 22, 19, cap, y1=hy - 8, rough=0.05)
                f.oval(hx, hy - 8, 34, 6, sh(cap, 0.9), contact=0.4)
            if not back:
                f.oval(hx + turn, hy - 7, 22, 5.5, sh(cap, 0.72), contact=0.55)

    side = rng.choice([-1, 1])
    reach = lambda sx, a, b: cx + sx * rng.randint(a, b)
    if back:
        if arms == 1 or arms == 5:
            for sx in (1, -1):
                if arms == 1 or sx == side:
                    e = (cx + sx * (hw + 12), top - 14)
                    arm(sx, e, (reach(sx, 34, 54), 18 + rng.randint(0, 20)))
                else:
                    arm(sx, (cx + sx * (hw + 3), top + 66), (cx + sx * (hw - 4), top + 104))
        else:
            for sx in (1, -1):
                f.limb((cx + sx * (hw - 5), top + 17), (cx + sx * (hw + 5), top + 74), upper, upper - 2, sleeve, 0.12)
        head()
    elif arms == 1:
        head()
        for sx in (1, -1):
            arm(sx, (cx + sx * (hw + 12), top - 10 + rng.randint(-8, 8)), (reach(sx, 28, 56), 16 + rng.randint(0, 26)))
    elif arms == 2:
        head()
        arm(-side, (cx - side * (hw + 4), top + 68), (cx - side * 14, top + 90 if rng.random() < 0.5 else top - 2))
        arm(side, (cx + side * (hw + 8), top + 48), (cx + side * 15, top - 18))
        f.oval(cx + side * 9, top - 28, 12, 8, (30, 30, 36), power=5)
    elif arms == 3:
        head()
        y = top + 34 + rng.randint(-12, 12)
        for sx in (1, -1):
            arm(sx, (cx + sx * (hw + 8), top + 72), (cx + sx * 7, y))
    elif arms == 4:
        for sx in (1, -1):
            arm(sx, (cx + sx * (hw + 1), waist - 28), (cx + sx * 8, waist + (4 if standing else 22)))
        head()
    elif arms == 5:
        head()
        arm(-side, (cx - side * (hw + 5), top + 66), (cx - side * 20, top + 104))
        arm(side, (cx + side * (hw + 13), top - 8), (reach(side, 30, 58), 16 + rng.randint(0, 24)))
    elif arms == 6:
        head()
        for sx in (1, -1):
            arm(sx, (cx + sx * (hw + 5), top + 62), (cx - sx * 22, top + 56 + sx * 5))
    else:
        head()
        for sx in (1, -1):
            e = (cx + sx * (hw + rng.randint(2, 9)), top + 64)
            hand = (cx + sx * (hw + rng.randint(-4, 4)), top + 126) if standing else (cx + sx * rng.randint(10, 26), top + 112 + rng.randint(-6, 8))
            arm(sx, e, hand)
    # the lower part stands in the shade of the row in front; and nothing is one flat colour
    k = np.interp(np.arange(h), [0, 100, 200, h], [1.10, 1.02, 0.90, 0.62])[:, None]
    k = k * (1 + 0.045 * smooth_noise(h, 160, 5))
    rgb = f.rgb * k[..., None] * 0.95
    grey = rgb.mean(-1, keepdims=True)
    rgb = np.clip(grey + (rgb - grey) * (0.86 if gear is None else 0.95), 0, 255)
    w = 160
    im = Image.fromarray(np.dstack([rgb * f.a[..., None], f.a * 255]).astype(np.uint8), "RGBA")
    s = np.asarray(im.resize((w // 4, h // 4), Image.BOX)).astype(float)
    m = s[..., 3] > 110
    s[..., :3] /= np.maximum(s[..., 3:] / 255.0, 0.2)
    # fill transparent texels with the body's mean colour so the edges do not go grey in the mipmaps
    s[s[..., 3] < 40, :3] = s[m][:, :3].mean(0) * 0.8
    return Image.fromarray(np.clip(s, 0, 255).astype(np.uint8), "RGBA")


SKIN = [(214, 168, 138), (196, 146, 114), (226, 184, 156), (150, 102, 76), (104, 70, 52), (206, 156, 128)]
HAIR = [(40, 30, 26), (70, 48, 34), (26, 22, 22), (120, 88, 54), (150, 140, 130)]
REDS = [(158, 36, 38), (176, 50, 46), (128, 30, 36), (150, 58, 52), (186, 70, 60), (138, 26, 30)]
WHITES = [(206, 203, 196), (188, 189, 188), (208, 198, 178), (170, 176, 182), (196, 206, 212), (182, 172, 156)]
OTHERS = [(42, 52, 82), (38, 38, 42), (112, 115, 120), (176, 112, 58), (106, 142, 168), (186, 164, 92), (74, 104, 80),
          (70, 70, 76), (146, 124, 100), (164, 134, 148), (50, 88, 122), (104, 48, 58), (128, 138, 112), (88, 76, 104)]
TROU = [(56, 64, 86), (78, 88, 108), (46, 46, 50), (142, 128, 106), (98, 94, 86), (172, 166, 152), (64, 60, 54)]


def strip(name, count, standing, pick, gear=None, trousers=None):
    """People side by side, and 16 px below them the same people from behind (the viewer shows whichever side is seen)."""
    w, h = 40, (104 if standing else 80)
    im = Image.new("RGBA", (w * count + 4 * (count - 1), 2 * h + 16), (120, 90, 80, 0))
    for k in range(count):
        shirt = pick(k)
        capc = rng.choice(REDS + WHITES + OTHERS) if rng.random() < 0.45 else None
        if gear == "vest":
            capc = rng.choice([(210, 90, 24), W_, (200, 40, 36)])
        what = (standing, shirt, trousers or rng.choice(TROU), rng.choice(SKIN), rng.choice(HAIR), capc,
                rng.choices(range(7), [0.27, 0.08, 0.12, 0.17, 0.0 if standing else 0.20, 0.06, 0.18])[0] if gear is None else rng.choice([0, 0, 6, 2]), gear)
        was = rng.getstate()
        im.paste(person(*what), (k * (w + 4), 0))
        rng.setstate(was)
        im.paste(person(*what, back=True), (k * (w + 4), h + 16))
    put(name, im, h)


ORANGES = [(208, 104, 42), (222, 122, 54), (188, 88, 38), (226, 142, 78), (200, 112, 62), (176, 92, 50), (214, 96, 30)]
BLUES = [(38, 50, 88), (52, 78, 132), (98, 138, 172), (34, 40, 60), (58, 98, 144), (48, 108, 116)]
# the colours of a crowd: kCrowd in venue.cpp
for name, shirts in (("red", REDS), ("white", WHITES), ("mix", OTHERS), ("orange", ORANGES), ("blue", BLUES)):
    few = WHITES[:1] if name in ("red", "orange", "blue") else shirts
    strip("sit_" + name, 14, False, lambda k: shirts[k % len(shirts)] if k % 7 else rng.choice(few))
    strip("stand_" + name, 11 if name == "mix" else 7, True, lambda k: shirts[(k * 5 + 2) % len(shirts)] if k % 5 else rng.choice(few))
strip("marshal", 12, True, lambda k: (218, 84, 22), "vest", (206, 80, 24))
strip("staff", 12, True, lambda k: [(28, 34, 60), (180, 30, 34), (30, 110, 104), (226, 224, 218)][k % 4], "print", (40, 40, 46))

# --- signs


def sign(name, text, bg, fg, w=128, h=128, fname=SAIRA, border=None):
    im = Image.new("RGBA", (w * 2, h * 2), bg + (255,))
    if border:
        ImageDraw.Draw(im).rectangle((0, 0, w * 2 - 1, h * 2 - 1), outline=border, width=12)
    wd = word(text, fname, fg, int(w * 1.6), int(h * 1.45))
    im.alpha_composite(wd, (w - wd.width // 2, h - wd.height // 2))
    put(name, im.resize((w, h), Image.LANCZOS))


for n in (50, 100, 150):
    sign(f"dist_{n}", str(n), W_, K_, 112, 88)
for n in range(1, 11):
    sign(f"box_{n}", str(n), [N_, R_, T_, K_, O_, B_, G_, V_, (120, 20, 30), (70, 74, 80)][n - 1], W_, 72, 72)

# start lights: five columns of two red lamps under a dark hood
im = Image.new("RGBA", (400, 128), (18, 18, 20, 255))
d = ImageDraw.Draw(im)
for c in range(5):
    x = 40 + c * 80
    d.rounded_rectangle((x - 32, 8, x + 32, 120), 10, fill=(34, 34, 38), outline=(60, 60, 64), width=2)
    for r in range(2):
        d.ellipse((x - 21, 18 + r * 50, x + 21, 60 + r * 50), fill=(120, 18, 16))
        d.ellipse((x - 13, 24 + r * 50, x + 9, 46 + r * 50), fill=(168, 40, 32))
put("lights", im)

# a garage's inside, seen through the open door
im = Image.new("RGBA", (512, 256), (44, 46, 52, 255))
d = ImageDraw.Draw(im)
d.rectangle((0, 196, 512, 256), fill=(92, 94, 98))
d.rectangle((0, 30, 512, 40), fill=(226, 230, 232))
for x in range(8, 512, 84):
    d.rectangle((x, 60, x + 74, 190), fill=(62, 66, 74))
    d.rectangle((x + 8, 70, x + 66, 104), fill=rng.choice([(40, 70, 110), (90, 30, 34), (30, 90, 90)]))
    d.rectangle((x + 8, 120, x + 66, 186), fill=(50, 52, 58))
d.polygon([(150, 214), (176, 190), (230, 182), (252, 164), (276, 164), (300, 184), (356, 196), (372, 214)], fill=(150, 28, 34))
for x in (180, 342):
    d.ellipse((x - 24, 184, x + 24, 232), fill=(16, 16, 18))
put("garage", im.filter(ImageFilter.GaussianBlur(0.8)))

# an office front: glass between mullions, a room or a blind behind some panes
im = Image.new("RGBA", (512, 128), (176, 180, 184, 255))
d = ImageDraw.Draw(im)
for c in range(8):
    x = c * 64 + 3
    base = rng.choice([(52, 68, 82), (44, 58, 72), (62, 80, 94), (74, 92, 104)])
    for y in range(6, 122):
        k = 1.35 - 0.6 * (y - 6) / 116
        d.line((x, y, x + 57, y), fill=tuple(int(v * k) for v in base))
    if rng.random() < 0.35:
        d.rectangle((x, 6, x + 57, 6 + rng.randint(20, 70)), fill=(150, 152, 148))
put("office", im)

# the big screen's picture: a road between green verges and two cars, with a timing column
im = Image.new("RGBA", (512, 288), (96, 132, 74, 255))
d = ImageDraw.Draw(im)
d.rectangle((0, 0, 512, 70), fill=(150, 178, 206))
d.rectangle((0, 60, 512, 104), fill=(52, 76, 44))
d.polygon([(250, 104), (300, 104), (500, 288), (90, 288)], fill=(96, 96, 100))
d.polygon([(244, 104), (250, 104), (90, 288), (60, 288)], fill=(214, 206, 200))
for (x, y, k, c) in ((290, 212, 1.0, (190, 30, 34)), (272, 142, 0.5, (30, 70, 160))):
    d.rectangle((x - 50 * k, y - 8 * k, x + 50 * k, y + 8 * k), fill=(24, 24, 26))
    d.polygon([(x - 18 * k, y - 26 * k), (x + 18 * k, y - 26 * k), (x + 26 * k, y + 18 * k), (x - 26 * k, y + 18 * k)], fill=c)
    d.rectangle((x - 44 * k, y + 16 * k, x + 44 * k, y + 24 * k), fill=c)
d.rectangle((14, 14, 120, 250), fill=(20, 22, 28))
f = font(SAIRAB, 17)
for r in range(10):
    d.rectangle((18, 36 + r * 21, 22, 52 + r * 21), fill=rng.choice([R_, B_, O_, T_, G_, Y_]))
    d.text((28, 32 + r * 21), f"{r + 1}  " + "".join(rng.choice("ABDEKLMNORSTV") for _ in range(3)), font=f, fill=(230, 230, 230))
d.text((28, 12), "RR2 LIVE", font=f, fill=(230, 60, 50))
put("screen", im)

# timing tower: a column of car numbers
im = Image.new("RGBA", (128, 512), (16, 17, 20, 255))
d = ImageDraw.Draw(im)
f = font(SAIRA, 46)
for r in range(10):
    d.text((12, 4 + r * 50), str(r + 1), font=f, fill=(150, 152, 158))
    d.text((66, 4 + r * 50), str(rng.randint(2, 88)), font=f, fill=(238, 190, 60))
put("tower", im)

# corrugated sheet, planks of a container, a tyre from above, a truck's roller shutter
x = np.arange(256)
a = (0.86 + 0.14 * np.sin(x / 256 * 2 * np.pi * 16))[None, :, None] * np.full((128, 256, 3), 215.0)
put("corrugated", Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)))
im = Image.new("RGBA", (384, 384), (30, 30, 32, 255))
d = ImageDraw.Draw(im)
for (r, c) in ((186, (46, 46, 48)), (176, (34, 34, 36)), (126, (52, 52, 54)), (112, (12, 12, 12))):
    d.ellipse((192 - r, 192 - r, 192 + r, 192 + r), fill=c)
put("tyretop", im.resize((96, 96), Image.LANCZOS))

# flags: bands and emblems, sewn edges; the waves are in their geometry (Kit::flag), the finer creases here
for name, cols, vert in (("flag_iwr", [(38, 112, 70), (214, 212, 206), (172, 46, 48)], True), ("flag_red", [(168, 38, 40), (206, 200, 192), (168, 38, 40)], False),
                         ("flag_yellow", [(214, 176, 48)], True), ("flag_orange", [(214, 106, 34)], True), ("flag_wb", [(212, 212, 208), (54, 86, 146)], False)):
    im = Image.new("RGBA", (384, 256))
    d = ImageDraw.Draw(im)
    n = len(cols)
    for k, c in enumerate(cols):
        d.rectangle((k * 384 // n, 0, (k + 1) * 384 // n, 256) if vert else (0, k * 256 // n, 384, (k + 1) * 256 // n), fill=c)
    if name == "flag_yellow":  # a black saltire
        d.line((0, 0, 384, 256), fill=(40, 38, 40), width=46)
        d.line((0, 256, 384, 0), fill=(40, 38, 40), width=46)
    if name in ("flag_orange", "flag_wb"):
        wd = word("RR2", RACING, (238, 232, 222) if name == "flag_orange" else (44, 52, 78), 230, 120)
        im.alpha_composite(wd, (192 - wd.width // 2, (128 if name == "flag_orange" else 66) - wd.height // 2))
    if name == "flag_orange":
        d.rectangle((0, 0, 384, 34), fill=(52, 66, 110))
        d.rectangle((0, 222, 384, 256), fill=(52, 66, 110))
    d.rectangle((0, 0, 12, 256), fill=(200, 198, 192))
    im = im.resize((96, 64), Image.LANCZOS)
    yy, xx = np.mgrid[0:64, 0:96].astype(float)
    a = np.asarray(im).astype(float)
    a[..., :3] *= (0.93 + 0.08 * np.sin(xx / 5.5 + yy / 13.0) + 0.05 * np.sin(xx / 2.9 - yy / 9.0))[..., None]
    a[60:, :, :3] *= 0.8
    # the free end is frayed, the corners rounded by the wind
    end = 94 - 0.0022 * (yy - 32) ** 2
    a[..., 3] = np.where(xx < end, 255, 0)
    put(name, Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)))
put("white", Image.new("RGBA", (32, 32), (255, 255, 255, 255)))

print("used height", pack())
os.makedirs(OUT, exist_ok=True)
atlas.save(os.path.join(OUT, "atlas.png"), optimize=True)
open(os.path.join(OUT, "atlas.txt"), "w").write("# written by tools/make_venue_atlas.py: name x y w h (pixels)\n" + "\n".join(layout) + "\n")

# the catch fence's wire mesh: 1 m x 1 m, a 50 mm weave with a cable along the bottom edge
n = 512
yy, xx = np.mgrid[0:n, 0:n].astype(float)
p = n / 14.0
d1 = np.abs(((xx + yy) / p) % 1.0 - 0.5)
d2 = np.abs(((xx - yy) / p) % 1.0 - 0.5)
wire = np.clip((0.060 - np.minimum(d1, d2)) / 0.03, 0, 1)
cable = np.clip((7 - np.abs(yy - n / 2)) / 2, 0, 1)
al = np.maximum(wire * 0.9, cable)
im = np.zeros((n, n, 4), np.uint8)
im[..., :3] = 176
im[..., 3] = (al * 255).astype(np.uint8)
print("fence cover", al.mean())
Image.fromarray(im).save(os.path.join(OUT, "fence.png"), optimize=True)

# leaf clusters for the park trees: a 2 x 2 sheet, painted from the dark inside out to the sunlit leaves
C = 512
sheet = Image.new("RGBA", (2 * C, 2 * C), (58, 72, 34, 0))
gen = np.random.default_rng(11)
for k in range(4):
    im = Image.new("RGBA", (C, C), (58, 72, 34, 0))
    d = ImageDraw.Draw(im)
    lobes = [(gen.uniform(0.2, 0.8) * C, gen.uniform(0.2, 0.8) * C, gen.uniform(0.08, 0.19) * C) for _ in range(13)]
    for layer in range(5):
        for _ in range(1100):
            lx, ly, lr = lobes[gen.integers(13)]
            a, q = gen.uniform(0, 2 * np.pi), np.sqrt(gen.uniform()) * (1.25 - 0.08 * layer)
            x, y = lx + np.cos(a) * lr * q, ly + np.sin(a) * lr * q
            # leaves on a lobe's upper side catch the light
            light = (0.34 + 0.17 * layer) * (1.0 - 0.28 * (y - ly) / lr) * gen.uniform(0.75, 1.25)
            hue = gen.uniform(-1, 1)
            c = tuple(int(max(0, min(255, v * light))) for v in (100 + 16 * hue, 116 + 6 * hue, 60 - 8 * hue))
            s, t = gen.uniform(3.5, 7.5), gen.uniform(0, np.pi)
            dx, dy = np.cos(t) * s, np.sin(t) * s
            d.polygon([(x - dx, y - dy), (x + dy * 0.5, y - dx * 0.5), (x + dx, y + dy), (x - dy * 0.5, y + dx * 0.5)], fill=c + (255,))
    sheet.paste(im, ((k % 2) * C, (k // 2) * C))
sheet.save(os.path.join(OUT, "leaves.png"), optimize=True)
