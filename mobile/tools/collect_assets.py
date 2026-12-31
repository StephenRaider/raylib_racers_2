"""Gathers what the phone game reads into one folder (the APK's asset folder), with manifest.txt: a version line, then every
file's path. python3 mobile/tools/collect_assets.py OUT [astc|png|both]
astc (the default) takes the pictures packed for the graphics chip (mobile/textures) in place of the PNGs and JPGs; every arm64
phone of the last ten years reads them. png leaves them out, for chips and emulators that cannot; both suits any, and is larger."""
import hashlib, json, os, shutil, struct, sys
from fnmatch import fnmatch

root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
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
PIXEL = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4//8/AAX+Av4N70a4AAAAAElFTkSuQmCC"


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def bare_model(data):
    """A .glb with a white pixel in place of each of its pictures."""
    size = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + size])
    buf = data[28 + size:]
    gone = {i["bufferView"] for i in j.get("images", []) if "bufferView" in i}
    views, bin_, at = [], b"", {}
    for k, v in enumerate(j["bufferViews"]):
        if k in gone:
            continue
        start = v.get("byteOffset", 0)
        bin_ += b"\0" * (-len(bin_) % 4)
        at[k] = len(views)
        views.append(dict(v, byteOffset=len(bin_)))
        bin_ += buf[start:start + v["byteLength"]]
    bin_ += b"\0" * (-len(bin_) % 4)
    j["images"] = [{"uri": PIXEL, "name": i.get("name", "")} for i in j["images"]]
    for a in j["accessors"]:
        if "bufferView" in a:
            a["bufferView"] = at[a["bufferView"]]
    j["bufferViews"], j["buffers"] = views, [{"byteLength": len(bin_)}]
    text = json.dumps(j, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(bin_)) + struct.pack("<I4s", len(text), b"JSON") + text
            + struct.pack("<I4s", len(bin_), b"BIN\0") + bin_)


def packed():
    """name -> packed file, for every picture whose sources are still what it was made from; and those sources."""
    folder = os.path.join(root, "mobile", "textures")
    if not os.path.exists(os.path.join(folder, "index.json")):
        print("no mobile/textures: the package gets the PNGs")
        return {}, set()
    index = json.load(open(os.path.join(folder, "index.json"), encoding="utf-8"))
    changed = {s for s, was in index["sources"].items() if not os.path.exists(os.path.join(root, s)) or sha(os.path.join(root, s)) != was}
    # (a model goes with all its pictures or none, and so does a paint that a model wears)
    bad = lambda froms: any(s in changed for s in froms)
    models = {p["from"][0] for p in index["pictures"].values() if bad(p["from"])}
    good = {n: p for n, p in index["pictures"].items() if not bad(p["from"]) and p["from"][0] not in models}
    for s in sorted(changed):
        print(f"WARNING: {s} changed since mobile/textures was made: it stays unpacked (run mobile/tools/encode_textures.py)")
    keep = {s for n, p in index["pictures"].items() if n not in good for s in p["from"]}
    return {n: os.path.join(folder, p["file"]) for n, p in good.items()}, {s for p in good.values() for s in p["from"] if s.endswith((".png", ".jpg", ".glb"))} - keep


def main():
    out, mode = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "astc"
    if mode not in ("astc", "png", "both"):
        sys.exit("textures: astc, png or both, not " + mode)
    pictures, replaced = packed() if mode != "png" else ({}, set())
    shutil.rmtree(out, ignore_errors=True)
    names, total, digest = [], 0, hashlib.sha256()

    def put(to, data):
        nonlocal total
        os.makedirs(os.path.dirname(os.path.join(out, to)), exist_ok=True)
        with open(os.path.join(out, to), "wb") as f:
            f.write(data)
        digest.update(to.encode() + data)
        total += len(data)
        names.append(to)

    for src, dst, pats in KEEP:
        base = os.path.join(root, src)
        for d, _, files in os.walk(base):
            for f in files:
                rel = os.path.relpath(os.path.join(d, f), base).replace(os.sep, "/")
                if not any(fnmatch(rel, p) for p in pats):
                    continue
                to = f"{dst}/{rel}"
                data = open(os.path.join(d, f), "rb").read()
                if mode == "astc" and f"{src}/{rel}" in replaced:
                    if not rel.endswith(".glb"):
                        continue
                    data = bare_model(data)
                put(to, data)
    if pictures:
        for file in sorted(set(pictures.values())):
            put("assets/packed/" + os.path.basename(file), open(file, "rb").read())
        put("assets/packed.txt", "".join(f"{n}|assets/packed/{os.path.basename(p)}\n" for n, p in sorted(pictures.items())).encode())
    names.sort()
    with open(os.path.join(out, "manifest.txt"), "w", newline="\n") as f:
        f.write(digest.hexdigest()[:16] + "\n" + "\n".join(names) + "\n")
    print(f"{len(names)} files, {total / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
