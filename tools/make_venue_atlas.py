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


def person(standing, shirt, trousers, skin, hair, cap, arms, gear=None, back=False):
    w, h = 160, (416 if standing else 320)
    im = Image.new("RGBA", (w, h), shirt + (0,))
    d = ImageDraw.Draw(im)
    cx = w // 2 + rng.randint(-8, 8)
    hw = rng.randint(37, 47)  # half the shoulders
    top = 100 + rng.randint(0, 14)
    sh = lambda c, k: tuple(int(max(0, min(255, v * k))) for v in c)
    waist = top + 128
    if standing:
        for sx in (-1, 1):
            d.rounded_rectangle((cx + sx * 20 - 17, waist - 10, cx + sx * 20 + 17, h - 10), 8, fill=sh(trousers, 0.95 if sx < 0 else 0.75))
            d.ellipse((cx + sx * 20 - 20, h - 26, cx + sx * 20 + 20, h - 2), fill=(40, 38, 38))
    else:
        d.rounded_rectangle((cx - hw + 2, waist - 12, cx + hw - 2, h), 16, fill=trousers)
        d.rectangle((cx - 3, waist + 16, cx + 3, h), fill=sh(trousers, 0.6))
    d.rounded_rectangle((cx - hw, top, cx + hw, waist + 6), 20, fill=shirt)
    d.rectangle((cx + hw * 0.45, top + 22, cx + hw - 1, waist), fill=sh(shirt, 0.78))
    # arms
    aw = 11
    if arms == 0:  # down or in the lap
        for sx in (-1, 1):
            x0 = cx + sx * (hw + 3)
            x1 = cx + sx * (hw + rng.randint(-2, 10))
            y1 = top + (120 if standing else 100)
            d.line((x0, top + 18, x1, top + 66), fill=sh(shirt, 0.85), width=aw * 2)
            d.line((x1, top + 60, cx + sx * rng.randint(14, 40), y1), fill=sh(skin, 0.95), width=aw * 2 - 4)
    elif arms == 1:  # raised, cheering
        for sx in (-1, 1):
            ex, ey = cx + sx * (hw + 16), top - 10
            d.line((cx + sx * (hw - 4), top + 20, ex, ey), fill=sh(shirt, 0.9), width=aw * 2)
            d.line((ex, ey, cx + sx * rng.randint(30, 60), 14 + rng.randint(0, 20)), fill=skin, width=aw * 2 - 5)
    else:  # a hand at the brow or holding a phone up
        d.line((cx - hw - 2, top + 18, cx - hw - 4, top + 100), fill=sh(shirt, 0.85), width=aw * 2)
        d.line((cx + hw, top + 20, cx + hw + 14, top + 46), fill=sh(shirt, 0.85), width=aw * 2)
        d.line((cx + hw + 14, top + 46, cx + 22, top - 32), fill=skin, width=aw * 2 - 5)
        d.rectangle((cx + 6, top - 50, cx + 34, top - 34), fill=(20, 20, 24))
    if back and arms != 1:  # the shoulders hide the forearms and the hands
        d.rounded_rectangle((cx - hw, top, cx + hw, waist + 6), 20, fill=sh(shirt, 0.94))
        d.line((cx, top + 24, cx, waist - 4), fill=sh(shirt, 0.8), width=4)
    # neck and head
    d.rectangle((cx - 11, top - 16, cx + 11, top + 10), fill=sh(skin, 0.8))
    hy = top - 44
    d.ellipse((cx - 23, hy - 28, cx + 23, hy + 32), fill=skin)
    d.chord((cx - 26, hy - 34, cx + 26, hy + 26), 170, 370, fill=hair)
    if back:
        d.ellipse((cx - 24, hy - 32, cx + 24, hy + 22), fill=hair)
    if rng.random() < 0.3:  # long hair
        for sx in (-1, 1):
            d.rounded_rectangle((cx + sx * 22 - 7, hy - 12, cx + sx * 22 + 7, hy + 44), 6, fill=hair)
    if cap:
        d.chord((cx - 27, hy - 36, cx + 27, hy + 24), 178, 362, fill=cap)
        if back: d.chord((cx - 27, hy - 36, cx + 27, hy + 22), 170, 370, fill=sh(cap, 0.92))
        else: d.rounded_rectangle((cx - 28, hy - 10, cx + 28, hy - 2), 4, fill=sh(cap, 0.7))
    if rng.random() < 0.45 and not back:
        d.rectangle((cx - 17, hy - 1, cx + 17, hy + 8), fill=(24, 22, 24))
    if gear == "vest":
        d.rectangle((cx - hw + 4, top + 62, cx + hw - 4, top + 74), fill=(226, 226, 210))
        for sx in (-1, 1):
            d.rectangle((cx + sx * 22 - 5, top + 4, cx + sx * 22 + 5, top + 64), fill=(226, 226, 210))
    elif rng.random() < 0.3 or gear == "print":
        c = (232, 230, 226) if sum(shirt) < 380 else (60, 56, 70)
        d.rectangle((cx - 20, top + 38, cx + 18, top + 52), fill=c)
    # a soft shading from above
    a = np.asarray(im).astype(float)
    k = np.interp(np.arange(h), [0, 90, h], [1.08, 1.0, 0.62])[:, None, None]
    a[..., :3] = np.clip(a[..., :3] * k, 0, 255)
    im = Image.fromarray(a.astype(np.uint8))
    # fill transparent texels with the body's mean colour so the edges do not go grey in the mipmaps
    small = im.resize((w // 4, h // 4), Image.BOX)
    s = np.asarray(small).astype(float)
    m = s[..., 3] > 128
    mean = s[m][:, :3].mean(0)
    s[~m, :3] = mean * 0.8
    return Image.fromarray(s.astype(np.uint8), "RGBA")


SKIN = [(214, 168, 138), (196, 146, 114), (226, 184, 156), (150, 102, 76), (104, 70, 52), (206, 156, 128)]
HAIR = [(40, 30, 26), (70, 48, 34), (26, 22, 22), (120, 88, 54), (150, 140, 130)]
REDS = [(176, 24, 30), (196, 34, 36), (150, 20, 28), (188, 40, 34), (206, 48, 40)]
WHITES = [(226, 224, 218), (212, 212, 210), (232, 226, 210), (196, 200, 204)]
OTHERS = [(30, 44, 88), (26, 26, 30), (110, 114, 120), (216, 120, 36), (92, 146, 190), (222, 190, 60), (56, 110, 70),
          (60, 60, 66), (160, 130, 100), (190, 150, 170), (24, 88, 140), (120, 34, 50)]
TROU = [(48, 56, 78), (70, 78, 98), (40, 40, 44), (150, 134, 108), (96, 92, 84), (200, 196, 186)]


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
                rng.choices([0, 1, 2], [0.72, 0.14, 0.14])[0] if gear != "vest" else rng.choice([0, 0, 0, 2]), gear)
        was = rng.getstate()
        im.paste(person(*what), (k * (w + 4), 0))
        rng.setstate(was)
        im.paste(person(*what, back=True), (k * (w + 4), h + 16))
    put(name, im, h)


ORANGES = [(232, 104, 20), (240, 120, 28), (218, 92, 18), (246, 134, 44), (226, 110, 40)]
BLUES = [(26, 40, 92), (34, 66, 142), (88, 146, 196), (22, 30, 58), (40, 96, 164), (24, 118, 126)]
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

# flags: plain fields and stripes
for name, cols, vert in (("flag_iwr", [(24, 120, 66), W_, (190, 34, 40)], True), ("flag_red", [(190, 26, 32)], True),
                         ("flag_yellow", [Y_], True), ("flag_orange", [(236, 108, 20)], True), ("flag_wb", [W_, (40, 80, 160)], False)):
    im = Image.new("RGBA", (96, 64))
    d = ImageDraw.Draw(im)
    n = len(cols)
    for k, c in enumerate(cols):
        d.rectangle((k * 96 // n, 0, (k + 1) * 96 // n, 64) if vert else (0, k * 64 // n, 96, (k + 1) * 64 // n), fill=c)
    a = np.asarray(im).astype(float)
    a[..., :3] *= (0.88 + 0.14 * np.sin(np.arange(96) / 96 * 9.0))[None, :, None]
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
