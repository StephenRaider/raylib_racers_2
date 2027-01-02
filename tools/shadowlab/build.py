"""Build a self-contained PC shadow comparison. Requires numpy, trimesh and Pillow."""
import base64
import io
import json
from pathlib import Path
import sys

import numpy as np
import trimesh
from PIL import Image

root = Path(__file__).resolve().parents[2]
car = root / "mobile/cars/f1_2013_01"
info = json.loads((car / "car.json").read_text())
textures, parts = {}, []


def encode(data):
    return base64.b64encode(data).decode("ascii")


def texture(name, image):
    if name not in textures:
        stream = io.BytesIO()
        image.convert("RGB").save(stream, "JPEG", quality=94)
        textures[name] = "data:image/jpeg;base64," + encode(stream.getvalue())


def add(file, offset, mirrored=False):
    for mesh in trimesh.load(car / file, process=False).geometry.values():
        mat = mesh.visual.material
        texture(mat.name, mat.baseColorTexture)
        scale = [-1, 1, -1] if mirrored else [1, 1, 1]
        vertices = np.column_stack((mesh.vertices * scale + offset,
                                    mesh.vertex_normals * scale, mesh.visual.uv))
        parts.append([mat.name, encode(vertices.astype("<f4").tobytes()),
                      encode(mesh.faces.astype("<u4").tobytes())])


add("body.glb", [0, 0, 0])
add("drs_flap.glb", info["drs"]["pivot"])
for w in info["wheels"].values():
    add(w["file"], w["hub"], w["mirrored"])
texture("road", Image.open(root / "assets/materials/tarmac/albedo.jpg"))
out = Path(sys.argv[1])
out.mkdir(exist_ok=True, parents=True)
template = Path(__file__).with_name("scene.html").read_text(encoding="utf8")
(out / "shadow32.html").write_text(template.replace("/*ASSETS*/", json.dumps([textures, parts])), encoding="utf8")

