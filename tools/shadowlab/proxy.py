"""Run in background Blender to make a shadow-only mesh in carlab coordinates."""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy

folder = Path(sys.argv[-1])
low_detail = "--low" in sys.argv[sys.argv.index("--") + 1:]
source, wheels = json.loads((folder / "caster-input.json").read_text())
body = bpy.data.meshes.new("Body and wings")
body.from_pydata(source[0], [], source[1])
bm = bmesh.new()
bm.from_mesh(body)
bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.0001)
if low_detail:
    remaining = set(bm.verts)
    removed = []
    while remaining:
        component = [remaining.pop()]
        for v in component:
            for edge in v.link_edges:
                neighbour = edge.other_vert(v)
                if neighbour in remaining:
                    remaining.remove(neighbour)
                    component.append(neighbour)
        island_faces = {face for v in component for face in v.link_faces}
        if sum(face.calc_area() for face in island_faces) < 0.02:
            removed.extend(component)
    bmesh.ops.delete(bm, geom=removed, context="VERTS")
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(10), use_dissolve_boundaries=False,
                             verts=list(bm.verts), edges=list(bm.edges))
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
bm.to_mesh(body)
bm.free()
obj = bpy.data.objects.new("Shadow caster", body)
bpy.context.collection.objects.link(obj)
modifier = obj.modifiers.new("Silhouette", "DECIMATE")
modifier.ratio = (380 if low_detail else 1800) / len(body.polygons)
modifier.use_collapse_triangulate = True
result = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
result.calc_loop_triangles()
verts = [list(v.co) for v in result.vertices]
faces = [list(t.vertices) for t in result.loop_triangles]

# Beveled shoulders match the rounded tyre silhouette and keep the tread in contact.
n = 12 if low_detail else 20
profile = [(-0.5, 0.89), (0, 1), (0.5, 0.89)] if low_detail else [
    (-0.5, 0.89), (-0.35, 1), (0.35, 1), (0.5, 0.89)]
for wheel in wheels.values():
    x, y, z = wheel["hub"]
    r = wheel["radius"]
    start = len(verts)
    for across, radius in profile:
        for i in range(n):
            a = math.tau * i / n
            verts.append([x + across * wheel["width"], y + radius*r*math.cos(a), z + radius*r*math.sin(a)])
    for ring in range(len(profile) - 1):
        for i in range(n):
            a, b = start + ring*n + i, start + ring*n + (i + 1) % n
            faces.extend([[a, b, b+n], [a, b+n, a+n]])
    for i in range(1, n-1):
        far = start + (len(profile) - 1)*n
        faces.extend([[start, start+i+1, start+i], [far, far+i, far+i+1]])
print("Shadow triangles", len(faces))
(folder / "caster.json").write_text(json.dumps([verts, faces]))
