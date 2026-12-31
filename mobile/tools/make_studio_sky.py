"""The dark studio the menus' car stands in: a black room with long soft lights overhead, in the renderer's
sky format (see tools/import_assets.py). Made up here, so there is nothing to credit.
Run from the repository's root: python3 mobile/tools/make_studio_sky.py"""
import json, math, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, "tools")
from import_assets import directions, rgbe, sh9, specular_atlas

H, W = 512, 1024
d = directions(H, W)
rgb = np.full((H, W, 3), 0.010, np.float64) * np.array([0.9, 1.0, 1.15])

def panel(yaw, pitch, half_w, half_h, power, colour, soft=0.05):
    """A soft light in the direction (yaw, pitch), degrees; half sizes in tangent units."""
    y, p = math.radians(yaw), math.radians(pitch)
    f = np.array([math.sin(y) * math.cos(p), math.sin(p), -math.cos(y) * math.cos(p)])
    r = np.array([math.cos(y), 0, math.sin(y)])
    u = np.cross(r, f)
    z = np.maximum(d @ f, 1e-3)
    a, b = np.abs(d @ r) / z, np.abs(d @ u) / z
    m = np.clip((half_w - a) / soft + 0.5, 0, 1) * np.clip((half_h - b) / soft + 0.5, 0, 1) * (d @ f > 0.05)
    global rgb
    rgb = rgb + (m * power)[..., None] * np.array(colour)

panel(0, 78, 0.16, 1.5, 9.0, [1.0, 1.0, 1.0])       # the long strip over the car
panel(-90, 38, 1.3, 0.10, 6.0, [0.92, 0.97, 1.05])  # one along each side
panel(90, 38, 1.3, 0.10, 6.0, [0.92, 0.97, 1.05])
panel(150, 22, 0.35, 0.22, 3.0, [1.0, 0.95, 0.9])   # a warmer one behind
panel(-30, 14, 0.25, 0.10, 2.0, [1.0, 1.0, 1.0])
theta = (np.arange(H) + 0.5) / H * math.pi
domega = (2 * math.pi / W) * (math.pi / H) * np.sin(theta)[:, None]
out = {"source": "mobile/tools/make_studio_sky.py", "sh9": [[round(float(c), 5) for c in r] for r in sh9(rgb, domega)]}
base = "mobile/assets/sky/studio"
os.makedirs(os.path.dirname(base), exist_ok=True)
Image.fromarray(rgbe(rgb.astype(np.float32)), "RGBA").save(base + ".png", optimize=True)
Image.fromarray(rgbe(specular_atlas(rgb)), "RGBA").save(base + "_spec.png", optimize=True)
json.dump(out, open(base + ".json", "w"), indent=2)
