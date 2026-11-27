"""Register a live EU4 frame to a Mercator frame by island centroids, then compare shore lines and land edges.

usage: python tools/map_parity/coast_islands.py EU4.bmp MERCATOR.bmp

A uniform inset or fade of the land colour at the shore shrinks an island evenly, so its centroid stays put.
Islands (connected land regions not touching the frame) are matched by relative position and size, an affine map
is fitted by least squares, and then, in EU4 pixels:
  - each EU4 shore-line pixel's distance to the nearest Mercator shore-line pixel;
  - for each island, the mean radius of the EU4 line, the Mercator line and both land edges about its centroid,
    which says how far out each line runs.
"""
import math
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
import coast_path as cp


def components(land, width, height):
    seen = [bytearray(width) for _ in range(height)]
    out = []
    for y in range(height):
        for x in range(width):
            if not land[y][x] or seen[y][x]: continue
            stack = [(x, y)]
            seen[y][x] = 1
            pixels = []
            edge = False
            while stack:
                px, py = stack.pop()
                pixels.append((px, py))
                if px in (0, width - 1) or py in (0, height - 1): edge = True
                for nx, ny in ((px + 1, py), (px - 1, py), (px, py + 1), (px, py - 1)):
                    if 0 <= nx < width and 0 <= ny < height and land[ny][nx] and not seen[ny][nx]:
                        seen[ny][nx] = 1
                        stack.append((nx, ny))
            if edge or len(pixels) < 400: continue
            cx = sum(p[0] for p in pixels) / len(pixels)
            cy = sum(p[1] for p in pixels) / len(pixels)
            out.append({"cx": cx, "cy": cy, "area": len(pixels), "pixels": pixels})
    return out


def solve_affine(pairs):
    # x' = a x + b y + c, y' = d x + e y + f, least squares via normal equations.
    def solve(rows, values):
        n = 3
        m = [[sum(r[i] * r[j] for r in rows) for j in range(n)] for i in range(n)]
        v = [sum(r[i] * t for r, t in zip(rows, values)) for i in range(n)]
        for i in range(n):
            pivot = max(range(i, n), key=lambda k: abs(m[k][i]))
            m[i], m[pivot] = m[pivot], m[i]
            v[i], v[pivot] = v[pivot], v[i]
            for k in range(i + 1, n):
                f = m[k][i] / m[i][i]
                for j in range(i, n): m[k][j] -= f * m[i][j]
                v[k] -= f * v[i]
        x = [0.0] * n
        for i in range(n - 1, -1, -1):
            x[i] = (v[i] - sum(m[i][j] * x[j] for j in range(i + 1, n))) / m[i][i]
        return x
    rows = [(p[0], p[1], 1.0) for p, _ in pairs]
    return solve(rows, [q[0] for _, q in pairs]), solve(rows, [q[1] for _, q in pairs])


def main():
    eu4 = cp.read_bmp(sys.argv[1])
    mer = cp.read_bmp(sys.argv[2])
    ew, eh, mw, mh = eu4[0], eu4[1], mer[0], mer[1]
    eu4_land, eu4_dark, _ = cp.classify(eu4)
    mer_land, mer_dark, _ = cp.classify(mer)
    ei = components(eu4_land, ew, eh)
    mi = components(mer_land, mw, mh)
    print(f"islands: EU4 {len(ei)}, Mercator {len(mi)}")
    # Match: try every pairing of the two largest EU4 islands as anchors, keep the map that matches most islands.
    best = None
    big_e = sorted(ei, key=lambda c: -c["area"])[:6]
    big_m = sorted(mi, key=lambda c: -c["area"])[:6]
    for a in big_e:
        for b in big_e:
            if a is b: continue
            for a2 in big_m:
                for b2 in big_m:
                    if a2 is b2: continue
                    dx, dy = b["cx"] - a["cx"], b["cy"] - a["cy"]
                    mx, my = b2["cx"] - a2["cx"], b2["cy"] - a2["cy"]
                    if abs(dx) < 20 or abs(dy) < 20: continue
                    sx, sy = mx / dx, my / dy
                    if not (0.6 < sx < 1.6 and 0.6 < sy < 1.6): continue
                    tx, ty = a2["cx"] - sx * a["cx"], a2["cy"] - sy * a["cy"]
                    pairs = []
                    for e in ei:
                        px, py = sx * e["cx"] + tx, sy * e["cy"] + ty
                        m = min(mi, key=lambda c: (c["cx"] - px) ** 2 + (c["cy"] - py) ** 2)
                        d = math.hypot(m["cx"] - px, m["cy"] - py)
                        ratio = m["area"] / (e["area"] * sx * sy)
                        if d < 25 and 0.6 < ratio < 1.6: pairs.append((e, m))
                    if best is None or len(pairs) > len(best[0]): best = (pairs, (sx, sy, tx, ty))
    pairs, guess = best
    print(f"matched {len(pairs)} islands with scale {guess[0]:.3f} x {guess[1]:.3f}")
    (a, b, c), (d, e, f) = solve_affine([((p["cx"], p["cy"]), (q["cx"], q["cy"])) for p, q in pairs])
    to_mer = lambda x, y: (a * x + b * y + c, d * x + e * y + f)
    det = a * e - b * d
    to_eu4 = lambda x, y: ((e * (x - c) - b * (y - f)) / det, (-d * (x - c) + a * (y - f)) / det)
    residual = [math.hypot(*(lambda q, m: (q[0] - m["cx"], q[1] - m["cy"]))(to_mer(p["cx"], p["cy"]), q)) for p, q in pairs]
    print(f"affine: x' = {a:.4f} x + {b:.4f} y + {c:.1f}; y' = {d:.4f} x + {e:.4f} y + {f:.1f}; centroid residual mean {sum(residual) / len(residual):.2f} px")
    eu4_points, _ = cp.line_pixels(eu4_land, eu4_dark, ew, eh, (0, 0, ew, eh), 16)
    mer_points, _ = cp.line_pixels(mer_land, mer_dark, mw, mh, (0, 0, mw, mh), 16)
    mapped = [to_eu4(x, y) for x, y in mer_points]
    # Per island: mean radius about the centroid of each line and land edge, measured along rays.
    print("island\tarea\tEU4 land r\tEU4 line r\tMercator land r\tMercator line r  (EU4 px)")
    totals = [0.0, 0.0, 0.0, 0.0]
    count = 0
    for p, q in pairs:
        cx, cy = p["cx"], p["cy"]
        def radii(points, bins=36):
            out = [None] * bins
            for x, y in points:
                ang = math.atan2(y - cy, x - cx)
                k = int((ang + math.pi) / (2 * math.pi) * bins) % bins
                r = math.hypot(x - cx, y - cy)
                if out[k] is None or r < out[k]: out[k] = r
            return out
        reach = math.sqrt(p["area"] / math.pi) * 1.8
        def near(points): return [(x, y) for x, y in points if math.hypot(x - cx, y - cy) < reach]
        e_edge = [(x, y) for x, y in p["pixels"] if not (eu4_land[y][x - 1] and eu4_land[y][x + 1] and eu4_land[y - 1][x] and eu4_land[y + 1][x])]
        m_edge = [to_eu4(x, y) for x, y in q["pixels"] if not (mer_land[y][x - 1] and mer_land[y][x + 1] and mer_land[y - 1][x] and mer_land[y + 1][x])]
        def far(points, bins=36):
            out = [None] * bins
            for x, y in points:
                ang = math.atan2(y - cy, x - cx)
                k = int((ang + math.pi) / (2 * math.pi) * bins) % bins
                r = math.hypot(x - cx, y - cy)
                if out[k] is None or r > out[k]: out[k] = r
            return out
        land_e, land_m = far(e_edge), far(m_edge)
        # The line is the first dark ring beyond the land edge along each ray.
        def ring(points, land_r):
            out = [None] * 36
            for x, y in points:
                ang = math.atan2(y - cy, x - cx)
                k = int((ang + math.pi) / (2 * math.pi) * 36) % 36
                r = math.hypot(x - cx, y - cy)
                if land_r[k] is not None and r >= land_r[k] - 2 and (out[k] is None or r < out[k]): out[k] = r
            return out
        line_e, line_m = ring(near(eu4_points), land_e), ring(near(mapped), land_m)
        rows = [k for k in range(36) if None not in (land_e[k], land_m[k], line_e[k], line_m[k])]
        if len(rows) < 12: continue
        avg = lambda v: sum(v[k] for k in rows) / len(rows)
        values = [avg(land_e), avg(line_e), avg(land_m), avg(line_m)]
        gaps = [line_e[k] - land_e[k] for k in rows]
        mean_gap = sum(gaps) / len(gaps)
        spread = math.sqrt(sum((g - mean_gap) ** 2 for g in gaps) / len(gaps))
        mgaps = [land_m[k] - land_e[k] for k in rows]
        mean_m = sum(mgaps) / len(mgaps)
        mspread = math.sqrt(sum((g - mean_m) ** 2 for g in mgaps) / len(mgaps))
        lm = [line_e[k] - land_m[k] for k in rows]
        mean_lm = sum(lm) / len(lm)
        lspread = math.sqrt(sum((g - mean_lm) ** 2 for g in lm) / len(lm))
        print(f"   EU4 line - EU4 land: {mean_gap:+.1f} +/- {spread:.1f};  Mercator land - EU4 land: {mean_m:+.1f} +/- {mspread:.1f};  EU4 line - Mercator land: {mean_lm:+.1f} +/- {lspread:.1f}")
        print(f"{int(cx)},{int(cy)}\t{p['area']}\t" + "\t".join(f"{v:.1f}" for v in values))
        for i in range(4): totals[i] += values[i] - values[0]
        count += 1
    if count:
        print(f"mean offsets from EU4 land edge (EU4 px): EU4 line {totals[1] / count:+.2f}, Mercator land {totals[2] / count:+.2f}, Mercator line {totals[3] / count:+.2f}")
    print(f"line pixels: EU4 {len(eu4_points)}, Mercator {len(mer_points)}")
    # The live frame darkens toward its corners; compare paths over its central islands only.
    if "--box" in sys.argv:
        bx0, by0, bx1, by1 = (int(v) for v in sys.argv[sys.argv.index("--box") + 1].split(","))
        inside = lambda q: bx0 <= q[0] < bx1 and by0 <= q[1] < by1
        e_in = [q for q in eu4_points if inside(q)]
        m_in = [q for q in mapped if inside(q)]
        print("box: EU4 line -> nearest Mercator line (px):", cp.summary(cp.nearest(e_in, m_in, 25.0)))
        # Land shape: EU4 land edge -> nearest Mercator land edge, both ways.
        e_edges = [q for q in cp.boundary(eu4_land, ew, eh, (bx0, by0, bx1, by1))]
        m_edges = [to_eu4(x, y) for x, y in cp.boundary(mer_land, mw, mh, (0, 0, mw, mh))]
        m_edges = [q for q in m_edges if inside(q)]
        print("box: EU4 land edge -> Mercator land edge (px):", cp.summary(cp.nearest(e_edges, m_edges, 25.0)))
        print("box: Mercator land edge -> EU4 land edge (px):", cp.summary(cp.nearest(m_edges, e_edges, 25.0)))
        print("box: Mercator line -> nearest EU4 line (px):", cp.summary(cp.nearest(m_in, e_in, 25.0)))
    d = cp.nearest(eu4_points, mapped, 25.0)
    print("EU4 line -> nearest Mercator line (px):", cp.summary(d))
    d2 = cp.nearest(mapped, eu4_points, 25.0)
    print("Mercator line -> nearest EU4 line (px):", cp.summary(d2))
    if len(sys.argv) > 3 and not sys.argv[3].startswith("--"):
        import struct
        stride = (ew * 3 + 3) & ~3
        pixels = bytearray(stride * eh)
        def put(x, y, rgb):
            if 0 <= x < ew and 0 <= y < eh:
                i = (eh - 1 - y) * stride + x * 3
                pixels[i:i + 3] = bytes((rgb[2], rgb[1], rgb[0]))
        for y in range(eh):
            for x in range(ew):
                put(x, y, (70, 70, 70) if eu4_land[y][x] else (20, 30, 50))
        for x, y in mapped: put(int(round(x)), int(round(y)), (60, 230, 255))
        for x, y in eu4_points: put(x, y, (255, 60, 60))
        header = struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 54 + len(pixels), 0, 0, 54, 40, ew, eh, 1, 24, 0, len(pixels), 2835, 2835, 0, 0)
        open(sys.argv[3], "wb").write(header + pixels)


if __name__ == "__main__":
    main()
