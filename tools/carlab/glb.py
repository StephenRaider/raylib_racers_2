"""Writes a small binary glTF: meshes with one picture each."""
import json
import struct

import numpy as np


def write(path, prims, node="body", translation=None):
    """prims: [{"name", "v", "n", "uv", "f", "picture": PNG or JPEG bytes, "mime"}]; the same bytes are stored once."""
    blob, views, acc, mats, texs, imgs, out, seen = bytearray(), [], [], [], [], [], [], {}

    def view(b, target=None):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(b), **({"target": target} if target else {})})
        blob.extend(b)
        return len(views) - 1

    def add(a, kind, comp, target):
        a = np.ascontiguousarray(a)
        d = {"bufferView": view(a.tobytes(), target), "componentType": comp, "count": len(a), "type": kind}
        if kind == "VEC3" and target == 34962:
            d["min"], d["max"] = a.min(0).tolist(), a.max(0).tolist()
        acc.append(d)
        return len(acc) - 1

    for p in prims:
        key = hash(p["picture"])
        if key not in seen:
            imgs.append({"bufferView": view(p["picture"]), "mimeType": p["mime"]})
            texs.append({"source": len(imgs) - 1, "sampler": 0})
            seen[key] = len(texs) - 1
        mats.append({"name": p["name"], "pbrMetallicRoughness": {"baseColorTexture": {"index": seen[key]}, "metallicFactor": 0.0 if "rough" in p else 0.1, "roughnessFactor": p.get("rough", 0.35)}})
        assert len(p["v"]) < 65536, p["name"]
        out.append({"attributes": {"POSITION": add(p["v"].astype("<f4"), "VEC3", 5126, 34962), "NORMAL": add(p["n"].astype("<f4"), "VEC3", 5126, 34962),
                                   "TEXCOORD_0": add(p["uv"].astype("<f4"), "VEC2", 5126, 34962)},
                    "indices": add(p["f"].astype("<u2").ravel()[:, None], "SCALAR", 5123, 34963), "material": len(mats) - 1})
    while len(blob) % 4:
        blob.append(0)
    n = {"name": node, "mesh": 0}
    if translation is not None:
        n["translation"] = [float(t) for t in translation]
    g = {"asset": {"version": "2.0", "generator": "Raylib Racers carlab"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [n], "meshes": [{"name": node, "primitives": out}],
         "materials": mats, "textures": texs, "images": imgs, "samplers": [{"magFilter": 9729, "minFilter": 9987}], "accessors": acc, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    j = json.dumps(g, separators=(",", ":")).encode()
    j += b" " * (-len(j) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(blob)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
