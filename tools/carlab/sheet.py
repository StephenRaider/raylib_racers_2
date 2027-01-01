"""The livery sheet, laid out for people who paint: each flank whole and upright with its letters the right way round, the top as seen
from above, the underside, then the wings and small parts in labelled groups. Everything at one scale, every team in the same order."""
import numpy as np

AXES = ("left", "right", "top", "under", "front", "back")
# which way the sheet's right and up run on the car, seen from each side
RIGHT = {"left": (2, -1), "right": (2, 1), "top": (2, -1), "under": (2, -1), "front": (0, 1), "back": (0, -1)}
UP = {"left": (1, 1), "right": (1, 1), "top": (0, -1), "under": (0, 1), "front": (1, 1), "back": (1, 1)}
NAMES = {"paint_endplate": "FRONT WING ENDPLATES", "paint_flap": "FRONT WING FLAPS", "paint_wing": "FRONT WING", "paint_cascade": "CASCADES", "paint_pylon": "NOSE PILLARS", "paint_rearend": "REAR WING ENDPLATES",
         "paint_rearmain": "REAR WING", "paint_rearflap": "DRS FLAP", "paint_mirror": "MIRRORS", "paint_podvane": "SIDEPOD VANES", "paint_barge": "BARGEBOARDS", "paint_slat": "SLATS", "paint_podfin": "SIDEPOD FINS", "paint_fin": "FINS", "body": "BODY, HIDDEN PARTS"}


def group(part):
    return next((n for n in NAMES if str(part).startswith(n)), str(part))


def cover(tri, w, h):
    """The texels a set of triangles covers, in an array of h x w."""
    from PIL import Image, ImageDraw
    im = Image.new("1", (w, h))
    d = ImageDraw.Draw(im)
    for t in tri:
        d.polygon([tuple(p) for p in t], fill=1, outline=1)
    return np.asarray(im)


def clear(t, used, gap, pad):
    """Which triangles lie on the sheet and off everything that is already there."""
    from scipy.ndimage import binary_dilation
    taken = binary_dilation(used, gap)
    size = len(used)
    ok = (t.min((1, 2)) >= pad) & (t.max((1, 2)) <= size - pad - 1)
    w = np.array([(a, b, 6 - a - b) for a in range(7) for b in range(7 - a)]) / 6.0
    p = np.clip(np.einsum("kc,fcd->fkd", w, t), 0, size - 1).astype(int)
    return ok & ~taken[p[..., 1], p[..., 0]].any(1)


def joined(v, f):
    """The separate pieces of a set of triangles."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    if not len(f):
        return []
    _, at = np.unique(np.round(v[f.ravel()] * 2e4).astype(np.int64), axis=0, return_inverse=True)
    g = at.ravel().reshape(-1, 3)
    n = g.max() + 1
    c = connected_components(coo_matrix((np.ones(2 * len(g)), (np.r_[g[:, 0], g[:, 1]], np.r_[g[:, 1], g[:, 2]])), (n, n)), directed=False)[1][g[:, 0]]
    return [np.flatnonzero(c == k) for k in np.unique(c)]


def lay(v, f, part, side, comp, size):
    """-> uv of each corner [faces, 3, 2] in texels (origin top left), islands [(label, box)], texels a metre."""
    from scipy.ndimage import binary_dilation
    pad = max(3, size // 400)
    K = size * 0.185                                   # texels a metre, the same for every car
    at_z = 0.175                                       # the place along the car that lies in the sheet's middle
    uv = np.zeros((len(f), 3, 2))
    for s, name in enumerate(AXES):
        k = side == s
        q = v[f[k]]
        (a, sa), (b, sb) = RIGHT[name], UP[name]
        uv[k] = np.stack([q[..., a] * sa, -q[..., b] * sb], -1) * K
    # the wings lie across the sheet, their letters upright
    k = np.isin([group(p) for p in part], ["paint_wing", "paint_flap", "paint_cascade", "paint_rearmain", "paint_rearflap"]) & ((side == 2) | (side == 3))
    q = v[f[k]]
    uv[k] = np.stack([q[..., 0], q[..., 2] * np.where(side[k] == 2, 1, -1)[:, None]], -1) * K
    k = np.char.startswith(part.astype(str), "paint_rearflap") & (side == 2)     # (read from behind)
    uv[k] *= -1
    used = np.zeros((size, size), bool)
    isl, spare = [], []
    area = np.bincount(comp, np.linalg.norm(np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]), axis=1))
    where = {c: np.flatnonzero(comp == c) for c in np.unique(comp)}
    gap = np.ones((2 * pad + 1,) * 2, bool)
    # the big views have fixed places, the same on every car: where the sheet's row is that height 0 (or the middle line) lies on
    for name, row, small in (("left", 1.07, 1.0), ("right", 2.14, 1.0), ("top", 2.90, 1.0), ("under", 4.02, 0.5)):
        s = AXES.index(name)
        mine = [c for c in sorted(where, key=lambda c: -np.prod(np.ptp(uv[where[c]], (0, 1)))) if side[where[c][0]] == s and part[where[c][0]] == "body"]
        sa = RIGHT[name][1]
        o = np.array([size / 2 - at_z * sa * K * small if small == 1 else size * 0.25 - at_z * sa * K * small, row * K])
        for c in mine:
            away = np.sign((uv[where[c]] * small + o)[..., 0].mean() - o[0]) if area[c] > 0.03 else 0
            for shift in (0, 5, 10, 15, 20, 26, 32):    # (a big one may move along a little, to keep clear of its neighbour)
                t = uv[where[c]] * small + o + (away * shift, 0)
                lo_ = np.floor(t.min((0, 1))).astype(int) - pad
                hi_ = np.ceil(t.max((0, 1))).astype(int) + pad + 1
                if area[c] < 0.0015 or (lo_ < 0).any() or (hi_ > size).any():
                    continue
                m = cover(t - lo_, *(hi_ - lo_))
                box = used[lo_[1]:hi_[1], lo_[0]:hi_[0]]
                if not (binary_dilation(m, gap) & box).any():
                    break
            else:
                # most of it can stay where it belongs: what would lie on a neighbour is cut off and laid elsewhere
                keep = clear(uv[where[c]] * small + o, used, gap, pad) if area[c] > 0.03 else None
                if keep is None or keep.mean() < 0.3:
                    spare.append(c)
                    continue
                pieces = [where[c][keep][g] for g in joined(v, f[where[c][keep]])]
                off = [where[c][~keep][g] for g in joined(v, f[where[c][~keep]])]
                pieces.sort(key=lambda p: -len(p))
                where[c] = pieces[0]
                for p in pieces[1:] + off:
                    new = len(area)
                    where[new] = p
                    area = np.append(area, 0.0)        # (no second try at a place among the big views)
                    spare.append(new)
                t = uv[where[c]] * small + o
                lo_ = np.floor(t.min((0, 1))).astype(int) - pad
                hi_ = np.ceil(t.max((0, 1))).astype(int) + pad + 1
                m = cover(t - lo_, *(hi_ - lo_))
                box = used[lo_[1]:hi_[1], lo_[0]:hi_[0]]
            box |= m
            uv[where[c]] = t
        if name == "top" and len(mine):                # (nothing is laid inside the cockpit or between the pods)
            from scipy.spatial import ConvexHull
            big = uv[where[mine[0]]].reshape(-1, 2)
            used |= cover([big[ConvexHull(big).vertices]], size, size)
        y = {"left": (0.0, 1.07), "right": (1.07, 2.14), "top": (2.17, 3.63), "under": (3.67, 4.37)}[name]
        isl.append(({"left": "LEFT FLANK", "right": "RIGHT FLANK", "top": "TOP, SEEN FROM ABOVE", "under": "UNDERSIDE, HALF SIZE"}[name], (pad, int(y[0] * K), int(size * small) - pad, int(y[1] * K))))
    spare += [c for c in where if part[where[c][0]] == "body" and AXES[side[where[c][0]]] in ("front", "back")]
    used[:int(2.16 * K)] = True                        # (nothing else between the flanks)
    rest = [c for c in where if part[where[c][0]] != "body"] + spare
    gaps = used.copy()
    for scale in (1.0, 0.94, 0.88, 0.82, 0.76, 0.7, 0.64, 0.58, 0.52, 0.46, 0.4):
        trial, put, ok = gaps.copy(), {}, True
        def dims(c):
            return np.ptp(uv[where[c]], (0, 1))
        for c in sorted(rest, key=lambda c: (part[where[c][0]] == "body", list(NAMES).index(group(part[where[c][0]])) if part[where[c][0]] != "body" and np.prod(dims(c)) > 2000 else 99, -np.prod(dims(c) + 2 * pad))):
            z = scale * (0.5 if part[where[c][0]] == "body" else 1.0)
            t = uv[where[c]] * z
            t = t - t.min((0, 1))
            w, h = (np.ceil(t.max((0, 1))).astype(int) + 2 * pad + 1)
            at = free(trial, w, h, size)
            if at is None:
                ok = False
                break
            m = cover(t + pad, w, h)
            trial[at[1]:at[1] + h, at[0]:at[0] + w] |= binary_dilation(m, gap)
            put[c] = (t + pad + at, (at[0], at[1], at[0] + w, at[1] + h))
        if ok:
            break
    assert ok, "the sheet is full"
    for c, (t, box) in put.items():
        uv[where[c]] = t
        if part[where[c][0]] != "body":
            isl.append((label(str(part[where[c][0]]), v[f[where[c]]], AXES[side[where[c][0]]]), tuple(int(b) for b in box)))
    return uv, isl, K, scale


def label(part, p, seen):
    """What a small island is, in words: FRONT WING FLAP 2, LEFT, TOP"""
    g = group(part)
    num = part[len(g):]
    x = p[..., 0].mean()
    inner = {"left": x < 0, "right": x > 0}.get(seen)
    return NAMES[g] + (f" {int(num) + 1}" if num.isdigit() else "") + (", left" if x > 0.02 else ", right" if x < -0.02 else "") + {True: ", inside", False: ", outside", None: {"top": ", top", "under": ", below", "front": ", front", "back": ", back"}.get(seen, "")}[inner]


def template(u, size, title, path):
    """A picture to paint over: every island's outline and name, a 10 cm grid, and which way the car points."""
    from PIL import Image, ImageDraw, ImageFont
    import os
    S = 2 * size
    im = Image.new("RGB", (S, S), (38, 40, 44))
    d = ImageDraw.Draw(im)
    tri = u["uv"][u["f"]] * S
    shade = {"body": (214, 217, 222)}
    for p, t in zip(u["part"], tri):
        d.polygon([tuple(q) for q in t], fill=shade.get(str(p), (190, 205, 222)))
    # outlines: edges only one face has
    e = np.sort(np.concatenate([u["f"][:, [0, 1]], u["f"][:, [1, 2]], u["f"][:, [2, 0]]]), 1)
    key = np.round(u["uv"] * size * 8).astype(np.int64)
    _, same = np.unique(key, axis=0, return_inverse=True)
    once, n = np.unique(np.sort(same.ravel()[e], 1), axis=0, return_counts=True)
    spot = np.zeros((same.max() + 1, 2)); spot[same.ravel()] = u["uv"] * S
    for a, b in once[n == 1]:
        d.line([tuple(spot[a]), tuple(spot[b])], fill=(200, 40, 50), width=3)
    fonts = os.environ.get("CARLAB_FONTS", "/tmp/fonts")
    f = lambda px: ImageFont.truetype(f"{fonts}/BarlowCondensed-ExtraBoldItalic.ttf", px)
    for name, (x0, y0, x1, y1) in u["islands"]:
        x0, y0, x1, y1 = (2 * q for q in (x0, y0, x1, y1))
        if name.split()[0] in ("LEFT", "RIGHT", "TOP,", "UNDERSIDE,"):
            d.text((x0 + 16, y0 + 10), name + ("   nose to the left" if name.startswith("LEFT") or name.startswith("TOP") or name.startswith("UNDER") else "   nose to the right"), font=f(52), fill=(255, 255, 255))
            continue
        if y1 - y0 > 1.6 * (x1 - x0):      # tall ones carry their name upright
            px = min(30, (x1 - x0) * 2 // 3)
            while px > 11 and d.textlength(name, font=f(px)) > y1 - y0 - 8:
                px -= 2
            w = int(d.textlength(name, font=f(px)))
            if px > 11:
                tag = Image.new("L", (w + 4, px + 8)); ImageDraw.Draw(tag).text((2, 0), name, font=f(px), fill=255)
                tag = tag.rotate(90, expand=True)
                im.paste((20, 40, 90), ((x0 + x1 - tag.width) // 2, (y0 + y1 - tag.height) // 2), tag)
            continue
        px = 30
        while px > 11 and d.textlength(name, font=f(px)) > x1 - x0 - 8:
            px -= 2
        w = d.textlength(name, font=f(px))
        if w < x1 - x0 + 30:
            d.text(((x0 + x1 - w) / 2, (y0 + y1 - px) / 2), name, font=f(px), fill=(20, 40, 90))
    im.save(path, optimize=True)


def free(used, w, h, size):
    """The first place from the top where a box of w x h touches nothing."""
    s = np.zeros((size + 1, size + 1), np.int32)
    s[1:, 1:] = used.cumsum(0, dtype=np.int32).cumsum(1)
    if w > size or h > size:
        return None
    n = s[h:, w:] - s[:-h, w:] - s[h:, :-w] + s[:-h, :-w]
    i = np.argmax(n[::2, ::2] == 0)
    y, x = np.unravel_index(i, n[::2, ::2].shape)
    return None if n[2 * y, 2 * x] else (2 * x, 2 * y)
