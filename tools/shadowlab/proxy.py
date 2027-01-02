"""Run in background Blender to make a shadow-only mesh in carlab coordinates."""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy

folder = Path(sys.argv[-1])
source, wheels = json.loads((folder / "caster-input.json").read_text())
body = bpy.data.meshes.new("Body and wings")
body.from_pydata(source[0], [], source[1])
bm = bmesh.new()
bm.from_mesh(body)
bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.0001)
bm.to_mesh(body)
bm.free()
obj = bpy.data.objects.new("Shadow caster", body)
bpy.context.collection.objects.link(obj)
modifier = obj.modifiers.new("Silhouette", "DECIMATE")
modifier.ratio = 1800 / len(body.polygons)
modifier.use_collapse_triangulate = True
result = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
result.calc_loop_triangles()
verts = [list(v.co) for v in result.vertices]
faces = [list(t.vertices) for t in result.loop_triangles]

# Beveled shoulders match the rounded tyre silhouette and keep the tread in contact.
n = 20
for wheel in wheels.values():
    x, y, z = wheel["hub"]
    r = wheel["radius"]
    start = len(verts)
    for across, radius in [(-0.5, 0.89), (-0.35, 1), (0.35, 1), (0.5, 0.89)]:
        for i in range(n):
            a = math.tau * i / n
            verts.append([x + across * wheel["width"], y + radius*r*math.cos(a), z + radius*r*math.sin(a)])
    for ring in range(3):
        for i in range(n):
            a, b = start + ring*n + i, start + ring*n + (i + 1) % n
            faces.extend([[a, b, b+n], [a, b+n, a+n]])
    for i in range(1, n-1):
        far = start + 3*n
        faces.extend([[start, start+i+1, start+i], [far, far+i, far+i+1]])
print("Shadow triangles", len(faces))
(folder / "caster.json").write_text(json.dumps([verts, faces]))
