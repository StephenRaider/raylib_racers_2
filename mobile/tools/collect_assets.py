"""Gathers what the phone game reads into one folder (the APK's asset folder), with manifest.txt: a version line, then every
file's path. python3 mobile/tools/collect_assets.py OUT"""
import hashlib, os, shutil, sys
from fnmatch import fnmatch

root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
out = sys.argv[1]
KEEP = [  # (folder in the repository, folder in the APK, patterns)
    ("assets/cars", "assets/cars", ["f1_2013_??/body.glb", "f1_2013_??/drs_flap.glb", "f1_2013_??/wheel_*.glb", "f1_2013_??/car.json", "f1_2013_??/livery.png", "f1_2013_??/livery_default.png", "driver/driver.glb", "driver/driver_mask.png", "driver/README.md"]),
    ("assets/fonts", "assets/fonts", ["BarlowSemiCondensed-SemiBold.ttf", "BarlowSemiCondensed-MediumItalic.ttf", "BARLOW_OFL.txt"]),
    ("assets/materials", "assets/materials", ["*"]),
    ("assets/branding", "assets/branding", ["*.png"]),
    ("assets/presets", "assets/presets", ["*.json"]),
    ("assets/scenery/species", "assets/scenery/species", ["*"]),
    ("assets/sky", "assets/sky", ["clear_day*", "kloofendal_partly_cloudy*", "overcast_day*", "evening*", "dusk*", "night*"]),
    ("assets/sound", "assets/sound", ["*"]),
    ("assets/venues", "assets/venues", ["ardennes_ring.venue", "kit/*"]),
    ("mobile/assets", "assets", ["*"]),
    ("tracks", "tracks", ["spa.trk"]),
    ("specs", "specs", ["f1_2013.json"]),
]
shutil.rmtree(out, ignore_errors=True)
names, total, digest = [], 0, hashlib.sha256()
for src, dst, pats in KEEP:
    base = os.path.join(root, src)
    for d, _, files in os.walk(base):
        for f in files:
            rel = os.path.relpath(os.path.join(d, f), base).replace(os.sep, "/")
            if not any(fnmatch(rel, p) for p in pats):
                continue
            to = f"{dst}/{rel}"
            os.makedirs(os.path.dirname(os.path.join(out, to)), exist_ok=True)
            shutil.copyfile(os.path.join(d, f), os.path.join(out, to))
            data = open(os.path.join(d, f), "rb").read()
            digest.update(to.encode() + data)
            total += len(data)
            names.append(to)
names.sort()
with open(os.path.join(out, "manifest.txt"), "w", newline="\n") as f:
    f.write(digest.hexdigest()[:16] + "\n" + "\n".join(names) + "\n")
print(f"{len(names)} files, {total / 1e6:.1f} MB")
