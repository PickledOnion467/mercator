"""River pixel colour in the registered EU4 frame: around each projected river cell, the least saturated pixel."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(__file__))
from pngread import read_png, read_bmp
import border_transects as bt
ref, mer = bt.load_landmarks(bt.REVIEW + "/fitted/reference-landmarks.tsv", "baltic-live")
img = read_png(bt.REVIEW + "/eu4-reference/eu4-map-now.png") if len(sys.argv) < 2 else read_bmp(sys.argv[1])
proj = bt.affine(ref) if len(sys.argv) < 2 else bt.affine(mer)
d = open(bt.EU4 + "/map/rivers.bmp", "rb").read()
off = struct.unpack("<I", d[10:14])[0]; W, H = 5632, 2048; stride = (W + 3) & ~3
r = lambda x, y: d[off + (H - 1 - y) * stride + x]
w, h, p = img
def px(x, y): i = (y * w + x) * 3; return p[i], p[i + 1], p[i + 2]
sat = lambda c: max(c) - min(c)
out, ctrl = {}, {}
for y in range(250, 560):
    for x in range(2950, 3450):
        c = r(x, y)
        if c > 11 or c < 3: continue
        sx, sy = [int(round(v)) for v in proj(x + .5, y + .5)]
        if not (5 <= sx < w - 5 and 5 <= sy < h - 5): continue
        best = min(((px(sx + dx, sy + dy)) for dx in range(-3, 4) for dy in range(-3, 4)), key=sat)
        out.setdefault(c, []).append(best)
        ctrl.setdefault(c, []).append(min(((px(sx + dx, sy + 12 + dy)) for dx in range(-3, 4) for dy in range(-3, 4)), key=sat))
def med(v): return [sorted(t[j] for t in v)[len(v) // 2] for j in range(3)]
for c in sorted(out):
    print(c, len(out[c]), "river", med(out[c]), "sat", sorted(sat(t) for t in out[c])[len(out[c]) // 2],
          "| control", med(ctrl[c]), "sat", sorted(sat(t) for t in ctrl[c])[len(ctrl[c]) // 2])
