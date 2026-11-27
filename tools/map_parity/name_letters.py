"""Letter blobs of map names: thick dark ink (3x3 eroded) -> components -> centroids, then path shape.

usage: name_letters.py image name x0 y0 x1 y1 [name x0 y0 x1 y1 ...]
Prints per name: letter count, letter height (median), chord length, signed sagitta / chord (bow), heading,
mean gap between letter centres / letter height, and residual of a circle-free quadratic fit.
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from pngread import read_png, read_bmp
path = sys.argv[1]
img = read_png(path) if path.endswith(".png") else read_bmp(path)
W, H, px = img
def lum(x, y): i = (y * W + x) * 3; return .299 * px[i] + .587 * px[i + 1] + .114 * px[i + 2]
args = sys.argv[2:]
for k in range(0, len(args), 5):
    name = args[k]; x0, y0, x1, y1 = map(int, args[k + 1:k + 5])
    w, h = x1 - x0, y1 - y0
    dark = [[lum(x0 + i, y0 + j) < 48 for i in range(w)] for j in range(h)]
    core = [[all(dark[j + b][i + a] for a in (-1, 0, 1) for b in (-1, 0, 1)) if 0 < i < w - 1 and 0 < j < h - 1 else False
             for i in range(w)] for j in range(h)]
    seen = [[False] * w for _ in range(h)]; blobs = []
    for j in range(h):
        for i in range(w):
            if core[j][i] and not seen[j][i]:
                stack = [(i, j)]; seen[j][i] = True; pts = []
                while stack:
                    a, b = stack.pop(); pts.append((a, b))
                    for c, d in ((a+1,b),(a-1,b),(a,b+1),(a,b-1),(a+1,b+1),(a-1,b-1),(a+1,b-1),(a-1,b+1)):
                        if 0 <= c < w and 0 <= d < h and core[d][c] and not seen[d][c]: seen[d][c] = True; stack.append((c, d))
                if len(pts) >= 12: blobs.append(pts)
    letters = []
    for pts in blobs:
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        ext = max(max(xs) - min(xs), max(ys) - min(ys))
        letters.append((sum(xs) / len(xs) + x0, sum(ys) / len(ys) + y0, ext, len(pts)))
    # keep blobs whose size is within a factor of the median (drops border fragments)
    if len(letters) < 3: print(name, "too few blobs", len(letters)); continue
    med = sorted(l[2] for l in letters)[len(letters) // 2]
    letters = [l for l in letters if .45 * med <= l[2] <= 2.2 * med]
    # order along principal axis
    mx = sum(l[0] for l in letters) / len(letters); my = sum(l[1] for l in letters) / len(letters)
    sxx = sum((l[0]-mx)**2 for l in letters); syy = sum((l[1]-my)**2 for l in letters); sxy = sum((l[0]-mx)*(l[1]-my) for l in letters)
    ang = .5 * math.atan2(2 * sxy, sxx - syy); ax = (math.cos(ang), math.sin(ang))
    if ax[0] < 0: ax = (-ax[0], -ax[1])
    letters.sort(key=lambda l: (l[0]-mx)*ax[0] + (l[1]-my)*ax[1])
    a, b = letters[0], letters[-1]
    chord = math.hypot(b[0]-a[0], b[1]-a[1]); ux, uy = (b[0]-a[0])/chord, (b[1]-a[1])/chord
    dev = [(l[0]-a[0])*(-uy) + (l[1]-a[1])*ux for l in letters]   # + = right of travel (down for left->right)
    t = [((l[0]-a[0])*ux + (l[1]-a[1])*uy)/chord for l in letters]
    # quadratic dev = c * t (1 - t) fit -> bow; residual
    num = sum(d * tt * (1 - tt) for d, tt in zip(dev, t)); den = sum((tt*(1-tt))**2 for tt in t) or 1
    c = num / den; res = math.sqrt(sum((d - c*tt*(1-tt))**2 for d, tt in zip(dev, t)) / len(dev))
    gaps = [math.hypot(letters[i+1][0]-letters[i][0], letters[i+1][1]-letters[i][1]) for i in range(len(letters)-1)]
    lh = sorted(l[2] for l in letters)[len(letters)//2]
    print(f"{name:<10} letters={len(letters):<2} letter_px={lh:<3} chord={chord:6.1f} heading={math.degrees(math.atan2(uy,ux)):6.1f} "
          f"sagitta={c/4:6.1f} bow={c/4/chord:+.3f} fit_rms={res:4.1f} gap/letter={sum(gaps)/len(gaps)/lh:.2f} "
          f"gap_cv={ (max(gaps)-min(gaps))/(sum(gaps)/len(gaps)):.2f}")
