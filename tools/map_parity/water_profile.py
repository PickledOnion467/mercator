"""Water colour by distance to the nearest land texel, EU4 capture vs Mercator fitted capture."""
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
from pngread import read_png, read_bmp
import border_transects as bt  # reuse helpers (affine, ids, waters, landmarks)

window = [int(v) for v in sys.argv[1:5]] if len(sys.argv) >= 5 else [2900, 250, 3500, 800]
ref_pts, mer_pts = bt.load_landmarks(bt.REVIEW + "/fitted/reference-landmarks.tsv", "baltic-live")
to_ref, to_mer = bt.affine(ref_pts), bt.affine(mer_pts)
eu = read_png(bt.REVIEW + "/eu4-reference/eu4-map-now.png")
me = read_bmp(bt.REVIEW + "/fitted/baltic-live-political.bmp")
waters, ids = bt.water_ids(), bt.province_ids()
data = open(bt.EU4 + "/map/provinces.bmp", "rb").read()
off = struct.unpack("<I", data[10:14])[0]; W, H = 5632, 2048; stride = (W * 3 + 3) & ~3
x0, y0, x1, y1 = window
pad = 20
gw, gh = x1 - x0 + 2 * pad, y1 - y0 + 2 * pad
water = bytearray(gw * gh)
for gy in range(gh):
    y = y0 - pad + gy
    base = off + (H - 1 - y) * stride
    for gx in range(gw):
        x = x0 - pad + gx; i = base + x * 3
        water[gy * gw + gx] = ids.get((data[i + 2], data[i + 1], data[i]), 0) in waters
# BFS distance from land
dist = [99] * (gw * gh)
queue = collections.deque()
for i, wv in enumerate(water):
    if not wv: dist[i] = 0; queue.append(i)
while queue:
    i = queue.popleft(); x, y = i % gw, i // gw
    for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
        if 0 <= nx < gw and 0 <= ny < gh:
            j = ny * gw + nx
            if dist[j] > dist[i] + 1: dist[j] = dist[i] + 1; queue.append(j)
def colour(img, sx, sy):
    w, h, px = img; x, y = int(round(sx)), int(round(sy))
    if not (0 <= x < w and 0 <= y < h): return None
    i = (y * w + x) * 3; return px[i], px[i + 1], px[i + 2]
bins = {}
for gy in range(pad, gh - pad, 2):
    for gx in range(pad, gw - pad, 2):
        d = dist[gy * gw + gx]
        if d == 0: continue
        band = min(d, 16)
        mx, my = x0 - pad + gx + .5, y0 - pad + gy + .5
        for name, img, proj in (("EU4", eu, to_ref), ("Mercator", me, to_mer)):
            c = colour(img, *proj(mx, my))
            if c: bins.setdefault((band, name), []).append(c)
print("dist  EU4 rgb (n)              Mercator rgb (n)")
for band in (1, 2, 3, 4, 6, 8, 12, 16):
    row = [f"{band:>4}"]
    for name in ("EU4", "Mercator"):
        vals = bins.get((band, name), [])
        if vals:
            mean = [round(sum(v[k] for v in vals) / len(vals)) for k in range(3)]
            row.append(f"{str(mean):<16}({len(vals)})")
    print("  ".join(row))
