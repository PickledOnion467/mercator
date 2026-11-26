"""Registered border transects: EU4 capture vs Mercator fitted capture.

For every horizontal province boundary in the source raster inside a map window, classify it (sea-zone,
internal province, country, coast), project the boundary midpoint into each image with an affine fit to
that image's landmarks, take a vertical 17-pixel luma profile centred there, locate the darkest pixel
within +-4 px, and record depth (flank median minus minimum) and width at half depth. Averages per class.
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
from pngread import read_png, read_bmp

EU4 = "D:/SteamLibrary/steamapps/common/Europa Universalis IV"
REVIEW = "C:/Users/user/GrandStrategyProjects/Project-Alice-Engine/build-engine/ui-review"
DATE = (1444, 11, 11)


def homography(points):
    # Exact plane-to-screen projection from four correspondences (DLT, h33 = 1).
    A, bvec = [], []
    for mx, my, sx, sy in points[:4]:
        A.append([mx, my, 1, 0, 0, 0, -sx * mx, -sx * my]); bvec.append(sx)
        A.append([0, 0, 0, mx, my, 1, -sy * mx, -sy * my]); bvec.append(sy)
    n = 8
    m = [row[:] + [v] for row, v in zip(A, bvec)]
    for c in range(n):
        p = max(range(c, n), key=lambda k: abs(m[k][c]))
        m[c], m[p] = m[p], m[c]
        for k in range(n):
            if k != c:
                f = m[k][c] / m[c][c]
                m[k] = [a - f * b for a, b in zip(m[k], m[c])]
    h = [m[i][n] / m[i][i] for i in range(n)] + [1.0]
    return lambda x, y: ((h[0] * x + h[1] * y + h[2]) / (h[6] * x + h[7] * y + 1), (h[3] * x + h[4] * y + h[5]) / (h[6] * x + h[7] * y + 1))


def affine(points):
    # least squares for screen = A * [mx, my, 1]
    import itertools
    rows = [(mx, my, 1.0) for mx, my, _, _ in points]
    def solve(target):
        # normal equations 3x3
        m = [[sum(r[i] * r[j] for r in rows) for j in range(3)] for i in range(3)]
        v = [sum(r[i] * t for r, t in zip(rows, target)) for i in range(3)]
        # gaussian elimination
        for c in range(3):
            p = max(range(c, 3), key=lambda k: abs(m[k][c]))
            m[c], m[p] = m[p], m[c]; v[c], v[p] = v[p], v[c]
            for k in range(3):
                if k != c:
                    f = m[k][c] / m[c][c]
                    m[k] = [a - f * b for a, b in zip(m[k], m[c])]; v[k] -= f * v[c]
        return [v[i] / m[i][i] for i in range(3)]
    ax = solve([p[2] for p in points]); ay = solve([p[3] for p in points])
    return lambda mx, my: (ax[0] * mx + ax[1] * my + ax[2], ay[0] * mx + ay[1] * my + ay[2])


def history_owners():
    owners = {}
    folder = EU4 + "/history/provinces"
    for name in os.listdir(folder):
        m = re.match(r"(\d+)", name)
        if not m: continue
        text = re.sub(r"#[^\n]*", "", open(os.path.join(folder, name), encoding="latin-1").read())
        owner = None
        top = re.split(r"\n\s*\d+\.\d+\.\d+\s*=\s*\{", text)[0]
        o = re.search(r"\bowner\s*=\s*([A-Z0-9]{3})", top)
        if o: owner = o.group(1)
        for d in re.finditer(r"(\d+)\.(\d+)\.(\d+)\s*=\s*\{([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}", text):
            if (int(d.group(1)), int(d.group(2)), int(d.group(3))) <= DATE:
                o = re.search(r"\bowner\s*=\s*([A-Z0-9]{3})", d.group(4))
                if o: owner = o.group(1)
        owners[int(m.group(1))] = owner
    return owners


def water_ids():
    text = open(EU4 + "/map/default.map", encoding="latin-1").read()
    ids = set()
    for key in ("sea_starts", "lakes"):
        m = re.search(key + r"\s*=\s*\{([^}]*)\}", text)
        ids |= {int(t) for t in re.findall(r"\d+", re.sub(r"#[^\n]*", "", m.group(1)))}
    return ids


def province_ids():
    colors = {}
    for line in open(EU4 + "/map/definition.csv", encoding="latin-1"):
        parts = line.split(";")
        if len(parts) > 3 and parts[0].isdigit():
            colors[(int(parts[1]), int(parts[2]), int(parts[3]))] = int(parts[0])
    return colors


def load_landmarks(path, view):
    pts_ref, pts_mer = [], []
    for line in open(path, encoding="utf-8"):
        f = line.rstrip("\n").split("\t")
        if f[0] == view:
            pts_ref.append((float(f[2]), float(f[3]), float(f[4]), float(f[5])))
            pts_mer.append((float(f[2]), float(f[3]), float(f[6]), float(f[7])))
    return pts_ref, pts_mer


def main():
    view = "baltic-live"
    window = [int(v) for v in sys.argv[1:5]] if len(sys.argv) >= 5 else [3080, 280, 3420, 560]
    ref_pts, mer_pts = load_landmarks(REVIEW + "/fitted/reference-landmarks.tsv", view)
    to_ref, to_mer = affine(ref_pts), affine(mer_pts)
    eu = read_png(REVIEW + "/eu4-reference/eu4-map-now.png")
    me = read_bmp(REVIEW + "/fitted/baltic-live-political.bmp")
    owners, waters, ids = history_owners(), water_ids(), province_ids()
    data = open(EU4 + "/map/provinces.bmp", "rb").read()
    off = struct.unpack("<I", data[10:14])[0]; w, h = 5632, 2048; stride = (w * 3 + 3) & ~3
    def pid(x, y):
        i = off + (h - 1 - y) * stride + x * 3
        return ids.get((data[i + 2], data[i + 1], data[i]), 0)
    def lum(img, x, y):
        W, H, px = img
        x = int(round(x)); y = int(round(y))
        if not (0 <= x < W and 0 <= y < H): return None
        i = (y * W + x) * 3
        return 0.299 * px[i] + 0.587 * px[i + 1] + 0.114 * px[i + 2]
    def profile(img, sx, sy):
        col = [lum(img, sx, sy + d) for d in range(-14, 15)]
        if None in col: return None
        centre = col[6:23]               # +-8 px search for the line
        lo = min(centre); flank = sorted(col[:5] + col[-5:])[5]
        half = flank - (flank - lo) / 2
        return flank - lo, sum(1 for v in centre if v < half)
    stats = {}
    x0, y0, x1, y1 = window
    for y in range(y0, y1):
        for x in range(x0, x1, 2):
            a, b = pid(x, y), pid(x, y + 1)
            if a == b or not a or not b: continue
            # require the same province over a 4-texel run on both sides (clean, unambiguous edge)
            if not all(pid(x, y - k) == a and pid(x, y + 1 + k) == b for k in range(1, 4)): continue
            wa, wb = a in waters, b in waters
            if wa and wb: kind = "sea-zone"
            elif wa != wb: kind = "coast"
            else:
                oa, ob = owners.get(a), owners.get(b)
                if not oa or not ob: continue
                kind = "country" if oa != ob else "province"
            mx, my = x + 0.5, y + 1.0
            # control: the same column 12 texels inside province a, if it is still a there (no boundary nearby)
            if all(pid(x, y - k) == a for k in range(4, 21)):
                for name, img, proj in (("EU4", eu, to_ref), ("Mercator", me, to_mer)):
                    sx, sy = proj(mx, my - 12)
                    r = profile(img, sx, sy)
                    if r: stats.setdefault(("control", name), []).append(r)
            for name, img, proj in (("EU4", eu, to_ref), ("Mercator", me, to_mer)):
                sx, sy = proj(mx, my)
                r = profile(img, sx, sy)
                if r: stats.setdefault((kind, name), []).append(r)
    for kind in ("control", "sea-zone", "province", "country", "coast"):
        line = [kind.ljust(9)]
        for name in ("EU4", "Mercator"):
            vals = stats.get((kind, name), [])
            if vals:
                depth = sorted(v[0] for v in vals)[len(vals) // 2]
                width = sorted(v[1] for v in vals)[len(vals) // 2]
                line.append(f"{name}: n={len(vals)} median depth={depth:.1f} width={width}")
        print("  ".join(line))


if __name__ == "__main__":
    main()
