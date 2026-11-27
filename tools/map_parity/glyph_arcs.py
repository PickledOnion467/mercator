"""Arc statistics of Mercator names from reference-glyphs.tsv (exact glyph centres)."""
import csv, math, sys
rows = list(csv.DictReader(open(sys.argv[1]), delimiter="\t"))
want = sys.argv[2].split(",") if len(sys.argv) > 2 else None
names = {}
for r in rows: names.setdefault(r["country"], []).append((float(r["x"]), float(r["y"]), float(r["height_px"])))
for tag, pts in names.items():
    if want and tag not in want or len(pts) < 3: continue
    a, b = pts[0], pts[-1]
    if b[0] < a[0]: pts = pts[::-1]; a, b = pts[0], pts[-1]
    chord = math.hypot(b[0]-a[0], b[1]-a[1]); ux, uy = (b[0]-a[0])/chord, (b[1]-a[1])/chord
    dev = [(p[0]-a[0])*(-uy) + (p[1]-a[1])*ux for p in pts]
    t = [((p[0]-a[0])*ux + (p[1]-a[1])*uy)/chord for p in pts]
    c = sum(d*tt*(1-tt) for d, tt in zip(dev, t)) / (sum((tt*(1-tt))**2 for tt in t) or 1)
    res = math.sqrt(sum((d - c*tt*(1-tt))**2 for d, tt in zip(dev, t)) / len(dev))
    gaps = [math.hypot(pts[i+1][0]-pts[i][0], pts[i+1][1]-pts[i][1]) for i in range(len(pts)-1)]
    lh = sorted(p[2] for p in pts)[len(pts)//2] * .6   # capital height ~ 0.6 of the glyph cell
    print(f"{tag:<4} letters={len(pts):<2} cap_px={lh:5.1f} chord={chord:6.1f} heading={math.degrees(math.atan2(uy,ux)):6.1f} "
          f"sagitta={c/4:6.1f} bow={c/4/chord:+.3f} fit_rms={res:4.1f} gap/cap={sum(gaps)/len(gaps)/lh:.2f}")
