"""Principal-axis extent and thickness of 1444 territories (texels), largest land component per tag."""
import math, os, struct, sys
sys.path.insert(0, os.path.dirname(__file__))
import border_transects as bt
tags = sys.argv[1].split(",")
owners = bt.history_owners(); ids = bt.province_ids(); waters = bt.water_ids()
d = open(bt.EU4 + "/map/provinces.bmp", "rb").read(); off = struct.unpack("<I", d[10:14])[0]; W, H = 5632, 2048; st = (W * 3 + 3) & ~3
step = 2
grid = {}
for y in range(0, H, step):
    row = off + (H - 1 - y) * st
    for x in range(0, W, step):
        i = row + x * 3; p = ids.get((d[i + 2], d[i + 1], d[i]), 0)
        t = owners.get(p)
        if t in tags and p not in waters: grid[(x, y)] = t
for tag in tags:
    cells = {k for k, v in grid.items() if v == tag}
    # largest 8-connected component
    best = set(); seen = set()
    for c in cells:
        if c in seen: continue
        comp = set([c]); stack = [c]; seen.add(c)
        while stack:
            x, y = stack.pop()
            for dx in (-step, 0, step):
                for dy in (-step, 0, step):
                    n = (x + dx, y + dy)
                    if n in cells and n not in seen: seen.add(n); comp.add(n); stack.append(n)
        if len(comp) > len(best): best = comp
    pts = list(best); n = len(pts)
    mx = sum(p[0] for p in pts) / n; my = sum(p[1] for p in pts) / n
    sxx = sum((p[0]-mx)**2 for p in pts)/n; syy = sum((p[1]-my)**2 for p in pts)/n; sxy = sum((p[0]-mx)*(p[1]-my) for p in pts)/n
    a = .5 * math.atan2(2*sxy, sxx-syy); ux, uy = math.cos(a), math.sin(a)
    if ux < 0: ux, uy = -ux, -uy
    us = sorted((p[0]-mx)*ux + (p[1]-my)*uy for p in pts); vs = sorted(-(p[0]-mx)*uy + (p[1]-my)*ux for p in pts)
    q = lambda arr, f: arr[min(len(arr)-1, int(f*len(arr)))]
    ev=((sxx+syy)/2+math.sqrt(((sxx-syy)/2)**2+sxy**2), (sxx+syy)/2-math.sqrt(((sxx-syy)/2)**2+sxy**2)); print(f"elong={math.sqrt(ev[0]/max(ev[1],1e-9)):.2f} "); print(f"{tag} area={n*step*step:7d} axis={math.degrees(a):6.1f} extent={us[-1]-us[0]:6.1f} extent90={q(us,.95)-q(us,.05):6.1f} thick={vs[-1]-vs[0]:6.1f} thick90={q(vs,.95)-q(vs,.05):6.1f}")
