#!/usr/bin/env python3
"""Makes the ground materials of the track scene (assets/materials/tarmac, turf, earth, gravel_trap).

    tarmac       Poly Haven "Gravel Floor 03": compacted fine stone, used as asphalt aggregate
    gravel_trap  Poly Haven "Gravel Floor 02": round pea gravel, as in the run-off traps
    earth        Poly Haven "Grass Ground": dry, trodden ground with thin grass
    turf         drawn here, blade by blade (no outside source): a mown lawn, 2 m a tile

Each folder gets albedo.jpg, normal.jpg (OpenGL) and orm.jpg (occlusion, roughness, metalness), 1024 px.
The renderer divides a ground texture by its mean and multiplies by the colour it wants (track_scene.cpp),
so the sources' overall colour does not matter; slow brightness drifts, which would show as a repeating
pattern from the air, are filtered out here.

Needs numpy, Pillow and opencv-python. Run from the repo root; the downloads (CC0) are kept in CACHE:

    python3 tools/import_ground.py CACHE
"""
import os
import sys
import urllib.request

import cv2
import numpy as np

URL = "https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/{0}/{0}_{1}_1k.jpg"
SOURCES = {"tarmac": "gravel_floor_03", "gravel_trap": "gravel_floor_02", "earth": "grass_ground"}
OUT = os.path.join("assets", "materials")
SIZE = 1024


def fetch(cache, name, kind):
    path = os.path.join(cache, f"{name}_{kind}.jpg")
    if not os.path.exists(path):
        req = urllib.request.Request(URL.format(name, kind), headers={"User-Agent": "asset-import"})
        with urllib.request.urlopen(req) as r, open(path, "wb") as f:
            f.write(r.read())
    return cv2.imread(path, cv2.IMREAD_COLOR)


def wrapped_blur(a, sigma):
    """Gaussian blur of a tiling image."""
    fy = np.fft.fftfreq(a.shape[0])[:, None]
    fx = np.fft.rfftfreq(a.shape[1])[None, :]
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    out = np.empty_like(a)
    for c in range(a.shape[2]):
        out[..., c] = np.fft.irfft2(np.fft.rfft2(a[..., c]) * g, s=a.shape[:2])
    return out


def flatten(bgr, keep):
    """Linear colour with the features wider than ~1/8 of the tile evened out (keep: how much of them stays)."""
    lin = (bgr.astype(np.float64) / 255.0) ** 2.2
    slow = wrapped_blur(lin, SIZE / 16)
    mean = lin.mean((0, 1))
    lin = lin * (mean / np.maximum(slow, 1e-4)) ** (1 - keep)
    return np.clip(lin, 0, 1) ** (1 / 2.2) * 255


def save(folder, albedo, normal, orm_bgr):
    d = os.path.join(OUT, folder)
    os.makedirs(d, exist_ok=True)
    q = [cv2.IMWRITE_JPEG_QUALITY, 88]
    for name, im in (("albedo", albedo), ("normal", normal), ("orm", orm_bgr)):
        cv2.imwrite(os.path.join(d, name + ".jpg"), np.clip(im + 0.5, 0, 255).astype(np.uint8), q)


def turf(seed=7):
    """A mown lawn from above: 2 m a tile, drawn at twice the size with every blade a tapered stroke."""
    rng = np.random.default_rng(seed)
    n = SIZE * 2                      # ~1 mm a pixel
    col = np.zeros((n, n, 3), np.float32)
    col[:] = (0.030, 0.055, 0.045)    # BGR, linear: thatch and soil in the gaps
    h = np.zeros((n, n), np.float32)
    count = 150000
    # clumps: blades lean and tint together
    g = 24
    lean = rng.uniform(0, 2 * np.pi, (g, g))
    tone = rng.normal(1.0, 0.10, (g, g))
    for k in range(count):
        level = k / count             # later strokes lie higher
        x, y = rng.uniform(0, n, 2)
        cx, cy = int(x * g / n), int(y * g / n)
        a = lean[cy, cx] + rng.normal(0, 1.1)
        ln = rng.uniform(22, 62)
        x1, y1 = x + np.cos(a) * ln, y + np.sin(a) * ln
        light = (0.45 + 0.75 * level) * tone[cy, cx] * rng.uniform(0.75, 1.25)
        r = rng.random()
        if r < 0.05:
            c = (0.13, 0.27, 0.31)    # straw
        elif r < 0.25:
            c = (0.050, 0.190, 0.130)  # yellower
        else:
            c = (0.045, 0.150, 0.075)
        c = tuple(v * light for v in c)
        th = 2 if rng.random() < 0.6 else 3
        for ox in ((0, -n) if max(x, x1) > n else (0, n) if min(x, x1) < 0 else (0,)):
            for oy in ((0, -n) if max(y, y1) > n else (0, n) if min(y, y1) < 0 else (0,)):
                p0 = (int((x + ox) * 8), int((y + oy) * 8))
                p1 = (int((x1 + ox) * 8), int((y1 + oy) * 8))
                pm = ((p0[0] + p1[0]) // 2, (p0[1] + p1[1]) // 2)
                cv2.line(col, p0, pm, tuple(v * 0.7 for v in c), th, cv2.LINE_AA, 3)
                cv2.line(col, pm, p1, c, th, cv2.LINE_AA, 3)
                cv2.line(h, p0, p1, 0.3 + 0.7 * level, th, cv2.LINE_AA, 3)
    col = cv2.resize(col, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    h = cv2.resize(h, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    h = wrapped_blur(h[..., None].astype(np.float64), 0.8)[..., 0]
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 1.6
    gy = (np.roll(h, 1, 0) - np.roll(h, -1, 0)) * 1.6
    inv = 1 / np.sqrt(gx * gx + gy * gy + 1)
    nrm = np.stack([inv, -gy * inv, -gx * inv], -1) * 127.5 + 127.5  # BGR = z, y, x
    ao = np.clip(0.55 + 0.6 * (h - h.mean()) / h.std() * 0.25 + 0.3, 0.35, 1.0)
    orm = np.stack([np.zeros_like(ao), np.full_like(ao, 0.92), ao], -1) * 255
    save("turf", flatten(np.clip(col, 0, 1) ** (1 / 2.2) * 255, 0.35), nrm, orm)


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cache = sys.argv[1]
    os.makedirs(cache, exist_ok=True)
    for key, name in SOURCES.items():
        arm = fetch(cache, name, "arm").astype(np.float64)
        arm[..., 0] = 0               # none of the ground is metal
        save(key, flatten(fetch(cache, name, "diff"), 0.25), fetch(cache, name, "nor_gl").astype(np.float64), arm)
        print(key, "<-", name)
    turf()
    print("turf drawn")


if __name__ == "__main__":
    main()
