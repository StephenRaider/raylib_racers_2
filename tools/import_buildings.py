#!/usr/bin/env python3
"""Makes the materials of the buildings behind the circuits (assets/materials/wall_brick, wall_plaster, wall_clad,
wall_stone, wall_ribbed, roof_tiles) from Poly Haven textures (CC0), in the layout of tools/import_ground.py: albedo.jpg, normal.jpg (OpenGL)
and orm.jpg (occlusion, roughness, metalness), 1024 px, the slow brightness drifts that show as a repeating pattern
evened out. The renderer divides them by their mean and multiplies by the colour of each building, so the means printed
here belong into `wallMaterial` in apps/trackview/venue.cpp.

Needs numpy and opencv-python. Run from the repo root; the downloads are kept in CACHE:

    python3 tools/import_buildings.py CACHE
"""
import os
import sys

import numpy as np

from import_ground import fetch, flatten, save

# folder: (source, how much of the slow drifts to keep, of the contrast, and of the hue differences: a tile roof that is
# tinted grey must not keep its orange specks)
SOURCES = {
    "wall_brick": ("brick_wall_006", 0.15, 0.62, 0.6),
    "wall_plaster": ("painted_plaster_wall", 0.3, 1.0, 1.0),
    "wall_clad": ("exterior_wall_cladding_03", 0.2, 0.45, 1.0),
    "wall_stone": ("castle_wall_slates", 0.2, 0.55, 0.6),
    "wall_ribbed": ("corrugated_iron_02", 0.3, 1.0, 1.0),
    "roof_tiles": ("clay_roof_tiles_02", 0.3, 0.8, 0.35),
}


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cache = sys.argv[1]
    os.makedirs(cache, exist_ok=True)
    for key, (name, drift, contrast, hue) in SOURCES.items():
        arm = fetch(cache, name, "arm").astype(np.float64)
        arm[..., 0] = 0
        a = flatten(fetch(cache, name, "diff"), drift)
        mean = a.mean((0, 1))
        a = mean + (a - mean) * contrast
        lin = (np.clip(a, 1, 255) / 255) ** 2.2
        mean = lin.mean((0, 1))
        grey = (lin / mean).mean(2, keepdims=True)
        a = np.clip(mean * (grey + (lin / mean - grey) * hue), 0, 1) ** (1 / 2.2) * 255
        save(key, a, fetch(cache, name, "nor_gl").astype(np.float64), arm)
        lin = ((np.clip(a, 0, 255) / 255) ** 2.2).mean((0, 1))[::-1]
        print(key, "<-", name, "tint", ", ".join(f"{1 / v:.2f}f" for v in lin))


if __name__ == "__main__":
    main()
