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


def panel(points):
    """Add a convex, two-sided surface to the standalone silhouette pass."""
    start = len(verts)
    verts.extend(points)
    faces.extend([start, start + i, start + i + 1] for i in range(1, len(points) - 1))


def hull(sections):
    """Join matching outlines along the car and cap both ends."""
    panel(sections[0])
    for a, b in zip(sections, sections[1:]):
        for i in range(len(a)):
            j = (i + 1) % len(a)
            panel([a[i], a[j], b[j], b[i]])
    panel(sections[-1])


if low_detail:
    # The two gaps in the side-lit view trace back to the nose/tub and the
    # tapered engine cover. Keep these fills within the full car's body.
    hull([[(-w, bottom, z), (w, bottom, z), (0, top, z)] for z, w, bottom, top in [
        (0.56, 0.29, 0.30, 0.60),
        (1.10, 0.23, 0.285, 0.53),
        (1.73, 0.17, 0.33, 0.47),
    ]])
    # Across the sidepod shoulders, which form the edge of the forward gap.
    panel([(-0.66, 0.43, 0.12), (0.66, 0.43, 0.12),
           (0.29, 0.42, 0.94), (-0.29, 0.42, 0.94)])
    hull([[(-w, bottom, z), (w, bottom, z), (t, top, z), (-t, top, z)]
          for z, w, bottom, t, top in [
              (-0.33, 0.48, 0.24, 0.13, 0.87),
              (-0.83, 0.41, 0.235, 0.10, 0.79),
              (-1.66, 0.24, 0.22, 0.07, 0.48),
          ]])
    # Broad surfaces from Thornbury's carlab geometry. Preserve the opening
    # under the rear wing by placing the upper and lower planes separately.
    panel([(-0.37, 0.845, -1.80), (0.37, 0.845, -1.80),
           (0.37, 0.949, -2.065), (-0.37, 0.949, -2.065)])
    panel([(-0.37, 0.395, -1.93), (0.37, 0.395, -1.93),
           (0.37, 0.422, -2.11), (-0.37, 0.422, -2.11)])
    for x in (-0.375, 0.375):
        panel([(x, 0.75, -1.81), (x, 1.02, -1.81), (x, 1.02, -2.15),
               (x, 0.95, -2.375), (x, 0.23, -2.375), (x, 0.23, -2.05)])
    panel([(-0.70, 0.078, 0.58), (0.70, 0.078, 0.58),
           (0.73, 0.078, -1.07), (0.50, 0.078, -1.75),
           (-0.50, 0.078, -1.75), (-0.73, 0.078, -1.07)])
    panel([(-0.50, 0.08, -1.73), (0.50, 0.08, -1.73),
           (0.49, 0.132, -2.19), (-0.49, 0.132, -2.19)])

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
