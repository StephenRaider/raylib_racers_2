"""Build a self-contained PC shadow comparison. Requires numpy, trimesh and Pillow."""
import base64
import io
import json
from pathlib import Path
import subprocess
import sys

import numpy as np
import trimesh
from PIL import Image

root = Path(__file__).resolve().parents[2]
car = root / "mobile/cars/f1_2013_01"
info = json.loads((car / "car.json").read_text())
textures, parts = {}, []
body_vertices, body_faces = [], []
body_vertex_count = 0
triangle_count = 0


def encode(data):
    return base64.b64encode(data).decode("ascii")


def texture(name, image):
    if name not in textures:
        stream = io.BytesIO()
        image.convert("RGB").save(stream, "JPEG", quality=94)
        textures[name] = "data:image/jpeg;base64," + encode(stream.getvalue())


def add(file, offset, mirrored=False):
    global body_vertex_count, triangle_count
    for mesh in trimesh.load(car / file, process=False).geometry.values():
        mat = mesh.visual.material
        texture(mat.name, mat.baseColorTexture)
        scale = [-1, 1, -1] if mirrored else [1, 1, 1]
        vertices = np.column_stack((mesh.vertices * scale + offset,
                                    mesh.vertex_normals * scale, mesh.visual.uv))
        parts.append([mat.name, encode(vertices.astype("<f4").tobytes()),
                      encode(mesh.faces.astype("<u4").tobytes())])
        triangle_count += len(mesh.faces)
        if file == "body.glb":
            body_vertices.extend(vertices[:, :3].tolist())
            body_faces.extend((mesh.faces + body_vertex_count).tolist())
            body_vertex_count += len(vertices)


add("body.glb", [0, 0, 0])
add("drs_flap.glb", info["drs"]["pivot"])
for w in info["wheels"].values():
    add(w["file"], w["hub"], w["mirrored"])
texture("road", Image.open(root / "assets/materials/tarmac/albedo.jpg"))
out = Path(sys.argv[1]).resolve()
out.mkdir(exist_ok=True, parents=True)
template = Path(__file__).with_name("scene.html").read_text(encoding="utf8")


def build_proxy(*options):
    subprocess.run([sys.argv[2], "-b", "--factory-startup", "--python-exit-code", "1", "-P",
                    str(Path(__file__).with_name("proxy.py").resolve()), "--", *options, str(out)], check=True)
    vertices, faces = json.loads((out / "caster.json").read_text())
    # Keep the closed rear flap intact. Its 80 triangles preserve a distinct edge at low sun.
    flap = trimesh.load(car / "drs_flap.glb", process=False)
    for mesh in flap.geometry.values():
        faces.extend((mesh.faces + len(vertices)).tolist())
        vertices.extend((mesh.vertices + info["drs"]["pivot"]).tolist())
    buffer = np.zeros((len(vertices), 8), dtype="<f4")
    buffer[:, :3] = vertices
    suffix = "low" if "--low" in options else "medium"
    caster = trimesh.Trimesh(vertices=vertices, faces=faces, process=False)
    (out / f"thornbury-2013-shadow-{suffix}.glb").write_bytes(
        trimesh.exchange.gltf.export_glb(caster.scene(), include_normals=False))
    print(f"Full car {triangle_count:,} triangles, shadow mesh {len(faces):,}")
    return [encode(buffer.tobytes()), encode(np.array(faces, dtype="<u4").tobytes()), len(faces)]


proxies = []
if len(sys.argv) > 2:
    (out / "caster-input.json").write_text(json.dumps([[body_vertices, body_faces], info["wheels"]]))
    proxies = [build_proxy(), build_proxy("--low")]
    if not 0 < proxies[-1][2] < 1000:
        raise ValueError("Low caster must stay under 1,000 triangles")
name = "shadow-proxy.html" if proxies else "shadow32.html"
(out / name).write_text(template.replace("/*ASSETS*/", json.dumps([textures, parts, proxies, triangle_count])), encoding="utf8")

