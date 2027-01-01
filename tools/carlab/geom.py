"""Small geometry kit of the car generator: meshes as arrays, lofts, plates, wings, tubes and distance fields.

Metres; +Y up; +Z forward (nose); +X the car's left; origin on the ground in the middle of the wheelbase.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator


class Mesh:
    """Triangles with a part name each (the livery asks which part a texel is on) and optional normals."""

    def __init__(self, v, f, part, n=None):
        self.v, self.f = np.asarray(v, float).reshape(-1, 3), np.asarray(f, int).reshape(-1, 3)
        self.part = np.full(len(self.f), part) if isinstance(part, str) else np.asarray(part)
        self.n = None if n is None else np.asarray(n, float)

    def mirrored(self):
        s = np.array([-1.0, 1, 1])
        return Mesh(self.v * s, self.f[:, ::-1], self.part, None if self.n is None else self.n * s)

    def normals(self, crease=38.0):
        """Corner normals: smooth, except across edges sharper than `crease` degrees."""
        if self.n is not None:
            return self.n[self.f]
        fn = np.cross(self.v[self.f[:, 1]] - self.v[self.f[:, 0]], self.v[self.f[:, 2]] - self.v[self.f[:, 0]])
        unit = fn / np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
        # (corners at the same place belong together, whatever their index)
        _, at = np.unique(np.round(self.v / 2e-5).astype(np.int64), axis=0, return_inverse=True)
        at = at.ravel()[self.f]
        out = np.repeat(unit[:, None], 3, 1)
        flat, face = at.ravel(), np.repeat(np.arange(len(self.f)), 3)
        order = np.argsort(flat, kind="stable")
        cuts = np.flatnonzero(np.diff(flat[order])) + 1
        c = np.cos(np.radians(crease))
        for group in np.split(order, cuts):
            fs = face[group]
            near = unit[fs] @ unit[fs].T > c
            s = near @ fn[fs]
            out[fs, group % 3] = s / np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-12)
        return out


def join(meshes):
    v, f, p, n, at = [], [], [], [], 0
    for m in meshes:
        # (every corner its own vertex: the exporter welds them again)
        cn = m.normals()
        k = len(m.f) * 3
        v.append(m.v[m.f].reshape(-1, 3)), n.append(cn.reshape(-1, 3)), p.append(m.part)
        f.append(np.arange(k).reshape(-1, 3) + at)
        at += k
    return Mesh(np.concatenate(v), np.concatenate(f), np.concatenate(p), np.concatenate(n))


def both(m):
    return [m, m.mirrored()]


def curve(stations):
    """{z: value} or [(z, value), ...] -> a smooth function that never overshoots its stations."""
    s = sorted(stations.items() if isinstance(stations, dict) else stations)
    x, y = np.array([a for a, _ in s], float), np.array([b for _, b in s], float)
    if len(x) == 1:
        return lambda z: np.full_like(np.asarray(z, float), y[0])
    p = PchipInterpolator(x, y)
    return lambda z: p(np.clip(z, x[0], x[-1]))


def grid_mesh(P, part, closed=False, caps=False, flip=False):
    """P[rows, columns, 3] -> mesh; `closed`: the columns go round."""
    r, c = P.shape[:2]
    f = []
    for j in range(c if closed else c - 1):
        k = (j + 1) % c
        i = np.arange(r - 1)
        a, b, d, e = i * c + j, i * c + k, (i + 1) * c + j, (i + 1) * c + k
        f += [np.stack([a, b, d], 1), np.stack([b, e, d], 1)]
    f = np.concatenate(f)
    v = P.reshape(-1, 3)
    if caps:
        for row, turn in ((0, False), (r - 1, True)):
            ring = np.arange(c) + row * c
            mid = len(v)
            v = np.vstack([v, v[ring].mean(0)])
            t = np.stack([np.roll(ring, -1), ring, np.full(c, mid)], 1)
            f = np.vstack([f, t[:, ::-1] if turn else t])
    m = Mesh(v, f[:, ::-1] if flip else f, part)
    return m


def outward(m):
    """Turns a closed mesh the right way round."""
    a, b, c = (m.v[m.f[:, k]] - m.v.mean(0) for k in range(3))
    if np.einsum("ij,ij->i", a, np.cross(b, c)).sum() < 0:
        m.f = m.f[:, ::-1]
    return m


def aerofoil(n=9, thick=0.12, camber=0.08):
    """Closed section, chord 1 along -z, leading edge at 0; cambered downwards (a racing car's wing)."""
    t = 0.5 * (1 - np.cos(np.linspace(0, np.pi, n)))
    y = 5 * thick * (0.2969 * np.sqrt(t) - 0.126 * t - 0.3516 * t**2 + 0.2843 * t**3 - 0.1036 * t**4)
    mid = -camber * 4 * t * (1 - t)
    top, low = np.stack([-t, mid + y], 1), np.stack([-t, mid - y], 1)
    return np.vstack([top, low[-2:0:-1]])


def wing(sections, part, n=9, thick=0.12, camber=0.08, steps=2):
    """Sections [(x, y, z of the leading edge, chord, degrees nose-down...)] across the car, smoothly joined.
    Positive angle: the trailing edge up."""
    s = np.array(sections, float)
    t = np.linspace(0, 1, len(s))
    fine = np.linspace(0, 1, (len(s) - 1) * steps + 1)
    q = np.stack([PchipInterpolator(t, s[:, k])(fine) if len(s) > 2 else np.interp(fine, t, s[:, k]) for k in range(5)], 1)
    a = aerofoil(n, thick, camber)
    rows = []
    for x, y, z, c, deg in q:
        r = np.radians(deg)
        zz, yy = a[:, 0] * c, a[:, 1] * c
        rows.append(np.stack([np.full(len(a), x), y + yy * np.cos(r) - zz * np.sin(r), z + zz * np.cos(r) + yy * np.sin(r)], 1))
    return outward(grid_mesh(np.array(rows), part, closed=True, caps=True))


def plate(outline, x, thick, part, lean=None, n=None):
    """A thin plate standing along the car: outline [(z, y)], at x (or x(z, y)); `thick` across."""
    from shapely.geometry import Polygon
    import shapely
    p = Polygon(outline).buffer(0)
    p = p.segmentize(0.06)
    tri = [g for g in shapely.constrained_delaunay_triangles(p).geoms]
    pts = {}
    f = [[pts.setdefault(tuple(np.round(c, 6)), len(pts)) for c in list(t.exterior.coords)[:3]] for t in tri]
    q = np.array(list(pts))
    X = x(q[:, 0], q[:, 1]) if callable(x) else np.full(len(q), x)
    k = len(q)
    a = np.stack([X + thick / 2, q[:, 1], q[:, 0]], 1)
    b = np.stack([X - thick / 2, q[:, 1], q[:, 0]], 1)
    f = np.array(f)
    e1, e2 = a[f[:, 1]] - a[f[:, 0]], a[f[:, 2]] - a[f[:, 0]]
    bad = np.cross(e1, e2)[:, 0] < 0
    f[bad] = f[bad][:, ::-1]
    ring = [pts[tuple(np.round(c, 6))] for c in list(p.exterior.coords)[:-1]]
    holes = [[pts[tuple(np.round(c, 6))] for c in list(h.coords)[:-1]] for h in p.interiors]
    side = []
    for r in [ring] + holes:
        for i, j in zip(r, r[1:] + r[:1]):
            side += [[i, j, i + k], [j, j + k, i + k]]
    side = np.array(side)
    v = np.vstack([a, b])
    # (each side triangle must face away from the plate's own triangles: try it against the outline's turn)
    area = 0.5 * np.sum([q[i][0] * q[j][1] - q[j][0] * q[i][1] for i, j in zip(ring, ring[1:] + ring[:1])])
    if area > 0:
        side = side[:, ::-1]
    return Mesh(v, np.vstack([f, f[:, ::-1] + k, side[:, ::-1]]), part)


def flat(outline, y, thick, part):
    """A thin plate lying down: outline [(x, z)]."""
    f = (lambda a, b: -y(b, a)) if callable(y) else -y
    m = plate([(z, x) for x, z in outline], f, thick, part)
    v = m.v.copy()
    return outward_by(Mesh(np.stack([v[:, 1], -v[:, 0], v[:, 2]], 1), m.f, part))


def outward_by(m):
    a, b, c = (m.v[m.f[:, k]] - m.v.mean(0) for k in range(3))
    if np.einsum("ij,ij->i", a, np.cross(b, c)).sum() < 0:
        m.f = m.f[:, ::-1]
    return m


def strut(a, b, wide, thin, part, n=8, wide2=None):
    """A streamlined arm from a to b: `wide` along the car, `thin` high."""
    a, b = np.array(a, float), np.array(b, float)
    d = (b - a) / np.linalg.norm(b - a)
    fwd = np.array([0, 0, 1.0]) - d * d[2]
    fwd /= np.linalg.norm(fwd)
    up = np.cross(d, fwd)
    t = np.arange(n) / n * 2 * np.pi
    rows = [p + np.outer(np.cos(t) * w / 2, fwd) + np.outer(np.sin(t) * thin / 2, up) for p, w in ((a, wide), (b, wide2 or wide))]
    return outward(grid_mesh(np.array(rows), part, closed=True, caps=True))


def turned(profile, n, part, centre=(0, 0, 0)):
    """A profile [(x, radius)] turned about the axle (x)."""
    p = np.array(profile, float)
    t = np.arange(n) / n * 2 * np.pi
    P = np.stack([np.repeat(p[:, :1], n, 1), np.outer(p[:, 1], np.cos(t)), np.outer(p[:, 1], np.sin(t))], 2) + np.array(centre)
    return grid_mesh(P, part, closed=True)


# ---- distance fields, for the bodywork whose shapes flow into each other

class Field:
    def __init__(self, step, lo, hi):
        self.step, self.lo = step, np.array(lo, float)
        ax = [np.arange(a, b + step, step, dtype=np.float32) for a, b in zip(lo, hi)]
        self.x, self.y, self.z = np.meshgrid(*ax, indexing="ij")
        self.ax = ax

    def even(self, f):
        """Any smooth function that is 0 on the surface -> about a distance."""
        g = np.gradient(f, self.step)
        return f / np.maximum(np.sqrt(g[0] ** 2 + g[1] ** 2 + g[2] ** 2), 0.15)


def smin(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0) / k
    return np.minimum(a, b) - h * h * k * 0.25


def smax(a, b, k):
    return -smin(-a, -b, k)
