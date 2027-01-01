"""Packs the phone game's pictures into ASTC blocks with their mip levels (mobile/textures). Only for whoever changes a picture:
the packed files are in the repository, and building the game needs nothing of this.

    python3 mobile/tools/encode_textures.py ASTCENC GAME [RAWDIR]

ASTCENC is Arm's encoder (https://github.com/ARM-software/astc-encoder, Apache 2.0; made with 5.3.0), GAME the desktop build of
mobile/. The game itself hands out the pictures as it would give them to the graphics chip (RR_DUMP_TEXTURES=dir: with the
leaves' own mip levels and the tyres' lettering), so it needs a display (xvfb-run). RAWDIR keeps them;
if it has some already, they are used. Needs numpy and Pillow. A picture that changed later without running this again is seen by
collect_assets.py, which then puts the PNG or JPG into the package instead.

Not packed, on purpose: the boards and spectators (assets/venues/kit; their small mip levels have a person in a few texels, and
the crowd's bright clothes went grey), the sky (light beyond white), and what the game draws itself (noise, ground cover, skyline)."""
import glob, hashlib, json, os, struct, subprocess, sys, tempfile, zlib

import numpy as np
from PIL import Image

root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
from collect_assets import sha  # noqa: E402

out = os.path.join(root, "mobile", "textures")
GROUND = ("tarmac", "turf", "earth", "gravel_trap")
SMOOTH = ("asphalt_worn", "metal")  # 5x5 is as good to the eye


def recipe(name):
    """The block, and what the picture is: colour, unused, normal (x and y as they are) or slope (x/z and y/z)."""
    part = name.split("/")
    if "/materials/" in name:
        kind, what = part[2], part[3].split(".")[0]
        # The ground's shader takes roughness from sums, never from these pictures, and nothing wears the rubber: one texel each.
        if kind == "rubber" or (kind in GROUND and what == "orm"):
            return "4x4", "unused"
        if what == "normal":
            # The ground's shader reads x and y alone. Everything else normalises, so the slopes say it all.
            return ("4x4", "normal") if kind in GROUND else ("5x5", "slope")
        return ("5x5" if what == "orm" or kind in SMOOTH else "4x4"), "colour"
    return "4x4", "colour"


def sources(name):
    """The repository's files that the picture is made from."""
    path = name.split("#")[0]
    if os.path.exists(os.path.join(root, path.replace("assets/", "mobile/", 1))):  # (our own cars)
        path = path.replace("assets/", "mobile/", 1)
    livery = os.path.dirname(path) + "/livery_default.png"
    return [path, livery] if path.endswith(".glb") and os.path.exists(os.path.join(root, livery)) else [path]


def levels(file):
    d = np.fromfile(file, np.uint8)
    w, h, n = (int(x) for x in d[:12].view(np.int32))
    at, got = 12, []
    for l in range(n):
        lw, lh = max(1, w >> l), max(1, h >> l)
        got.append(d[at:at + lw * lh * 4].reshape(lh, lw, 4).astype(np.float32))
        at += lw * lh * 4
    while n == 1 and max(got[-1].shape[:2]) > 1:  # each texel the mean of those it stands for, as the chip makes them
        lh, lw = got[-1].shape[:2]
        size = (max(1, lw // 2), max(1, lh // 2))
        got.append(np.dstack([np.asarray(Image.fromarray(got[-1][..., c]).resize(size, Image.BOX)) for c in range(4)]))
    return got


def encode(encoder, tmp, pics, block, kind):
    blocks, worst = b"", None
    for l, a in enumerate(pics):
        extra = []
        if kind in ("normal", "slope"):
            x, y = a[..., 0], a[..., 1]
            if kind == "slope":
                z = np.maximum(a[..., 2] / 127.5 - 1, 0.05)
                x, y = (((v / 127.5 - 1) / z).clip(-1, 1) * 127.5 + 127.5 for v in (x, y))
            a = np.dstack([x, x, x, y])
            extra = ["-cw", "0.33", "0.33", "0.33", "1"]
        elif a[..., 3].min() < 250:
            # (the outlines count double. The colours under what is cut away must stay right as well, as filtering mixes them in)
            extra = ["-cw", "1", "1", "1", "2"]
        a = (a + 0.5).clip(0, 255).astype(np.uint8)
        Image.fromarray(a).save(tmp + "/in.png", compress_level=1)
        subprocess.run([encoder, "-cl", tmp + "/in.png", tmp + "/o.astc", block, "-thorough", "-silent", "-j", "2"] + extra, check=True)
        blocks += open(tmp + "/o.astc", "rb").read()[16:]
        if l == 0:
            subprocess.run([encoder, "-dl", tmp + "/o.astc", tmp + "/o.png", "-silent"], check=True)
            b = np.asarray(Image.open(tmp + "/o.png").convert("RGBA")).astype(float)
            seen = a[..., 3] > 8
            worst = [10 * np.log10(65025 / max(1e-6, float((e ** 2).mean()))) for e in ((b - a)[..., :3][seen], (b - a)[..., 3])]
    return blocks, worst


def main():
    encoder, game = sys.argv[1:3]
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else tmp + "/raw"
        os.makedirs(raw, exist_ok=True)
        if not os.listdir(raw):
            subprocess.run([sys.executable, os.path.join(root, "mobile/tools/collect_assets.py"), tmp + "/data", "png"], check=True)
            for car in range(11):
                subprocess.run([os.path.abspath(game), "--drive", "--car", str(car), "--quality", "0", "--frames", "1", "--size", "320x144", "--shot", tmp + "/s.png"],
                               env=dict(os.environ, RR_DATA=tmp + "/data", RR_DUMP_TEXTURES=raw), check=True, stdout=subprocess.DEVNULL)
        os.makedirs(out, exist_ok=True)
        pictures, used = {}, {}
        done = {os.path.basename(f)[:-4] for f in glob.glob(out + "/*.rrt")}  # (named after what is in them: these need no second run)
        for f in sorted(os.listdir(raw)):
            name = f[:-4].replace("@", "/")
            block, kind = recipe(name)
            key = hashlib.sha256(open(os.path.join(raw, f), "rb").read() + (block + kind).encode()).hexdigest()[:12]
            if key not in done:
                pics = levels(os.path.join(raw, f))
                mean = ((pics[0].reshape(-1, 4)[::7, :3] / 255) ** 2).mean(0)  # (as perMean in track_scene.cpp counts it)
                if kind == "unused":
                    pics = [pics[0].mean((0, 1), keepdims=True)]
                blocks, psnr = encode(encoder, tmp, pics, block, kind)
                h, w = pics[0].shape[:2]
                deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
                # (gfx.cpp, loadPacked, reads this)
                data = struct.pack("<4s7i3f", b"RRT1", *map(int, block.split("x")), w, h, len(pics), int(kind in ("normal", "slope")), len(blocks), *mean)
                data += deflate.compress(blocks) + deflate.flush()
                open(f"{out}/{key}.rrt", "wb").write(data)
                done.add(key)
                print(f"{name}: {w}x{h} {block} {kind}, {psnr[0]:.1f} dB, alpha {psnr[1]:.1f} dB, {len(blocks) / 1e6:.2f} MB, packed {len(data) / 1e6:.2f} MB", flush=True)
            pictures[name] = {"file": key + ".rrt", "from": sources(name)}
            for s in pictures[name]["from"]:
                used[s] = sha(os.path.join(root, s))
        for f in glob.glob(out + "/*.rrt"):
            if os.path.basename(f) not in {p["file"] for p in pictures.values()}:
                os.remove(f)
        with open(out + "/index.json", "w", newline="\n") as f:
            json.dump({"sources": used, "pictures": pictures}, f, indent=1, sort_keys=True)
            f.write("\n")


if __name__ == "__main__":
    main()
