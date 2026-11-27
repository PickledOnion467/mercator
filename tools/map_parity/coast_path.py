"""Compare Mercator's shore line path with EU4's on a registered pair of frames.

usage: python tools/map_parity/coast_path.py EU4.bmp MERCATOR.bmp [--region x0,y0,x1,y1] [--overlay out.bmp]

Both images are 24-bit BMPs of the same coast at about the same scale (the EU4 frame is a live screenshot, the
Mercator frame a coast-study capture). Land is told from water by hue (red/yellow land above blue water), and the
shore line is the dark pixels within a few pixels of the land edge, which keeps label text out.

The Mercator frame is fitted to the EU4 one by overlapping their land masks: per-axis scale and an offset, coarse
to fine. Then, for every EU4 line pixel, the distance to the nearest Mercator line pixel is measured (and the
reverse), together with each line's distance from its own land edge. Pure Python: no numpy is needed.
"""
import math
import struct
import sys


def read_bmp(path):
    data = open(path, "rb").read()
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bits = struct.unpack_from("<H", data, 28)[0]
    if bits not in (24, 32):
        raise SystemExit(f"{path}: {bits}-bit BMP not supported")
    step = bits // 8
    stride = (width * step + 3) & ~3
    flip = height > 0
    height = abs(height)
    rows = []
    for y in range(height):
        source = height - 1 - y if flip else y
        start = offset + source * stride
        rows.append(data[start:start + width * step])
    return width, height, step, rows


def classify(image):
    """Per pixel: 1 land, 0 water, and a separate dark mask (candidate line or text)."""
    width, height, step, rows = image
    land = [bytearray(width) for _ in range(height)]
    dark = [bytearray(width) for _ in range(height)]
    luma = [bytearray(width) for _ in range(height)]
    for y in range(height):
        row = rows[y]
        for x in range(width):
            b, g, r = row[x * step], row[x * step + 1], row[x * step + 2]
            value = (299 * r + 587 * g + 114 * b) // 1000
            luma[y][x] = value
            # Water is blue: above both red and green (green and yellow countries stay land).
            land[y][x] = 0 if (b >= r + 6 and b >= g + 4) else 1
    # Dark relative to the local scene: the EU4 frame is a night view, so use each frame's own water level.
    samples = sorted(luma[y][x] for y in range(0, height, 7) for x in range(0, width, 7) if not land[y][x])
    water_level = samples[len(samples) // 2] if samples else 100
    threshold = water_level * 0.55
    for y in range(height):
        for x in range(width):
            dark[y][x] = 1 if luma[y][x] < threshold else 0
    # Black ink reads as water by colour wherever it is drawn. A dark pixel takes the class of most of the non-dark
    # pixels within 3 px, so lines over land stay land and the shore line over water stays water.
    resolved = [bytearray(row) for row in land]
    for y in range(height):
        for x in range(width):
            if not dark[y][x]: continue
            votes = 0
            for yy in range(max(0, y - 3), min(height, y + 4)):
                drow, lrow = dark[yy], land[yy]
                for xx in range(max(0, x - 3), min(width, x + 4)):
                    if not drow[xx]: votes += 1 if lrow[xx] else -1
            resolved[y][x] = 1 if votes > 0 else 0
    return resolved, dark, water_level


def edge_distance(land, width, height, limit):
    """Chessboard distance from each pixel to the nearest land/water boundary, capped at limit (two-pass)."""
    big = limit + 1
    d = [[big] * width for _ in range(height)]
    for y in range(height):
        row = land[y]
        for x in range(width):
            v = row[x]
            if (x + 1 < width and row[x + 1] != v) or (y + 1 < height and land[y + 1][x] != v) or \
               (x > 0 and row[x - 1] != v) or (y > 0 and land[y - 1][x] != v):
                d[y][x] = 0
    for y in range(height):
        for x in range(width):
            v = d[y][x]
            if x > 0: v = min(v, d[y][x - 1] + 1)
            if y > 0: v = min(v, d[y - 1][x] + 1, d[y - 1][max(x - 1, 0)] + 1, d[y - 1][min(x + 1, width - 1)] + 1)
            d[y][x] = v
    for y in range(height - 1, -1, -1):
        for x in range(width - 1, -1, -1):
            v = d[y][x]
            if x + 1 < width: v = min(v, d[y][x + 1] + 1)
            if y + 1 < height: v = min(v, d[y + 1][x] + 1, d[y + 1][max(x - 1, 0)] + 1, d[y + 1][min(x + 1, width - 1)] + 1)
            d[y][x] = v
    return d


def line_pixels(land, dark, width, height, region, near):
    distance = edge_distance(land, width, height, near + 2)
    x0, y0, x1, y1 = region
    points = []
    for y in range(max(0, y0), min(height, y1)):
        for x in range(max(0, x0), min(width, x1)):
            # A shore line pixel is dark, on the water side, and near the land (labels and towns sit on land).
            if dark[y][x] and not land[y][x] and distance[y][x] <= near:
                points.append((x, y))
    return points, distance


def fit(eu4_land, eu4_size, mer_land, mer_size, region):
    """Scale (sx, sy) and offset mapping EU4 pixels to Mercator pixels, maximising land agreement."""
    ew, eh = eu4_size
    mw, mh = mer_size
    x0, y0, x1, y1 = region
    def score(sx, sy, tx, ty, step):
        hits = total = 0
        for y in range(y0, y1, step):
            for x in range(x0, x1, step):
                mx, my = int(sx * x + tx), int(sy * y + ty)
                if 0 <= mx < mw and 0 <= my < mh:
                    total += 1
                    hits += eu4_land[y][x] == mer_land[my][mx]
        return hits / total if total else 0
    best = (0, 1.0, 1.0, 0.0, 0.0)
    # Coarse: per-axis scale (a live frame may be foreshortened or resized unevenly) and offset.
    for sx in [0.80 + 0.03 * i for i in range(14)]:
        for sy in [sx - 0.06, sx - 0.03, sx, sx + 0.03, sx + 0.06]:
            for tx in range(-400, 401, 20):
                for ty in range(-400, 401, 20):
                    value = score(sx, sy, tx, ty, 24)
                    if value > best[0]: best = (value, sx, sy, tx, ty)
    # Fine: per-axis scale and offset, shrinking steps.
    _, sx, sy, tx, ty = best
    for step_s, step_t, grid in [(0.01, 6, 8), (0.004, 2, 4), (0.0015, 1, 3)]:
        improved = True
        while improved:
            improved = False
            for dsx in (-step_s, 0, step_s):
                for dsy in (-step_s, 0, step_s):
                    for dtx in (-step_t, 0, step_t):
                        for dty in (-step_t, 0, step_t):
                            value = score(sx + dsx, sy + dsy, tx + dtx, ty + dty, grid)
                            if value > best[0] + 1e-6:
                                best = (value, sx + dsx, sy + dsy, tx + dtx, ty + dty)
                                improved = True
            _, sx, sy, tx, ty = best
    return best


def boundary(land, width, height, region):
    x0, y0, x1, y1 = region
    out = []
    for y in range(max(1, y0), min(height - 1, y1)):
        row = land[y]
        for x in range(max(1, x0), min(width - 1, x1)):
            if row[x] and (not row[x - 1] or not row[x + 1] or not land[y - 1][x] or not land[y + 1][x]):
                out.append((x, y))
    return out


def project(params, x, y):
    # Mercator = affine in EU4 pixels plus a vertical perspective term: rows further up the tilted live view are
    # foreshortened, so the scale varies with y (q) and x gains a y-dependent scale (k).
    sx, sy, tx, ty, k, q, shear = params
    cx = x - 950.0
    cy = y - 650.0
    return (sx * cx * (1.0 + k * cy) + shear * cy + tx, sy * cy + q * cy * cy + ty)


def refine(eu4_edges, mer_land, mw, mh, guess):
    """Fit the projection to the land edges: mean distance from EU4 edge pixels to Mercator's land edge."""
    field = edge_distance(mer_land, mw, mh, 12)
    sample = eu4_edges[::3]
    def cost(params):
        total = 0.0
        for x, y in sample:
            mx, my = project(params, x, y)
            ix, iy = int(round(mx)), int(round(my))
            total += field[iy][ix] if 0 <= ix < mw and 0 <= iy < mh else 13
        return total / len(sample)
    params = list(guess)
    steps = [0.004, 0.004, 1.0, 1.0, 0.00004, 0.00002, 0.004]
    best = cost(params)
    for _ in range(6):
        improved = True
        while improved:
            improved = False
            for i in range(len(params)):
                for sign in (-1, 1):
                    trial = params[:]
                    trial[i] += sign * steps[i]
                    value = cost(trial)
                    if value < best - 1e-4:
                        best, params, improved = value, trial, True
        steps = [v * 0.5 for v in steps]
    return params, best


def nearest(points, others, radius):
    """Distance from each point to the nearest of others (grid hash), capped at radius."""
    cell = radius
    grid = {}
    for p in others:
        grid.setdefault((int(p[0] // cell), int(p[1] // cell)), []).append(p)
    out = []
    for x, y in points:
        cx, cy = int(x // cell), int(y // cell)
        best = radius
        for gx in (cx - 1, cx, cx + 1):
            for gy in (cy - 1, cy, cy + 1):
                for ox, oy in grid.get((gx, gy), ()):
                    d = math.hypot(ox - x, oy - y)
                    if d < best: best = d
        out.append(best)
    return out


def summary(values):
    values = sorted(values)
    if not values: return "none"
    q = lambda f: values[min(len(values) - 1, int(f * len(values)))]
    return f"n={len(values)} mean={sum(values) / len(values):.2f} median={q(.5):.2f} p90={q(.9):.2f} p99={q(.99):.2f}"


def main():
    args = sys.argv[1:]
    region = None
    overlay = None
    if "--region" in args:
        region = tuple(int(v) for v in args[args.index("--region") + 1].split(","))
    if "--overlay" in args:
        overlay = args[args.index("--overlay") + 1]
    eu4 = read_bmp(args[0])
    mer = read_bmp(args[1])
    ew, eh = eu4[0], eu4[1]
    mw, mh = mer[0], mer[1]
    region = region or (0, 0, ew, eh)
    eu4_land, eu4_dark, eu4_water = classify(eu4)
    mer_land, mer_dark, mer_water = classify(mer)
    value, sx, sy, tx, ty = fit(eu4_land, (ew, eh), mer_land, (mw, mh), region)
    print(f"coarse fit: land agreement {value:.4f}")
    guess = (sx, sy, sx * 950.0 + tx, sy * 650.0 + ty, 0.0, 0.0, 0.0)
    eu4_edges = boundary(eu4_land, ew, eh, region)
    params, edge_cost = refine(eu4_edges, mer_land, mw, mh, guess)
    print(f"edge fit: mean land-edge distance {edge_cost:.2f} px  params {['%.5f' % v for v in params]}")
    eu4_points, eu4_edge = line_pixels(eu4_land, eu4_dark, ew, eh, region, 14)
    corners = [project(params, x, y) for x in (region[0], region[2]) for y in (region[1], region[3])]
    mer_region = (int(min(c[0] for c in corners)), int(min(c[1] for c in corners)),
                  int(max(c[0] for c in corners)), int(max(c[1] for c in corners)))
    mer_points, mer_edge = line_pixels(mer_land, mer_dark, mw, mh, mer_region, 14)
    # Express Mercator points in EU4 pixels: invert the projection by sampling it on the EU4 grid.
    inverse = {}
    for y in range(region[1] - 40, region[3] + 40, 2):
        for x in range(region[0] - 40, region[2] + 40, 2):
            mx, my = project(params, x, y)
            inverse[(int(mx) // 2, int(my) // 2)] = (x, y)
    mapped = []
    for x, y in mer_points:
        hit = inverse.get((x // 2, y // 2))
        if hit: mapped.append(hit)
    sx = sy = (params[0] + params[1]) / 2
    to_mer = nearest(eu4_points, mapped, 25.0)
    to_eu4 = nearest(mapped, eu4_points, 25.0)
    print("EU4 line -> nearest Mercator line (px):", summary(to_mer))
    print("Mercator line -> nearest EU4 line (px):", summary(to_eu4))
    # Distance of each line from its own land edge, on the water side.
    print("EU4 line distance from land edge (px):", summary([eu4_edge[y][x] for x, y in eu4_points if not eu4_land[y][x]]))
    print("Mercator line distance from land edge (px, EU4 scale):",
          summary([mer_edge[y][x] / ((sx + sy) / 2) for x, y in mer_points if not mer_land[y][x]]))
    if overlay:
        # EU4 line red, Mercator line (mapped) cyan, overlap white, over the EU4 land mask in grey.
        stride = (ew * 3 + 3) & ~3
        pixels = bytearray(stride * eh)
        def put(x, y, rgb):
            if 0 <= x < ew and 0 <= y < eh:
                i = (eh - 1 - y) * stride + x * 3
                pixels[i:i + 3] = bytes((rgb[2], rgb[1], rgb[0]))
        for y in range(eh):
            for x in range(ew):
                put(x, y, (70, 70, 70) if eu4_land[y][x] else (20, 30, 50))
        eu4_set = set(eu4_points)
        for x, y in eu4_points: put(x, y, (255, 60, 60))
        for x, y in mapped:
            ix, iy = int(round(x)), int(round(y))
            put(ix, iy, (255, 255, 255) if (ix, iy) in eu4_set else (60, 230, 255))
        header = struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 54 + len(pixels), 0, 0, 54, 40, ew, eh, 1, 24, 0, len(pixels), 2835, 2835, 0, 0)
        open(overlay, "wb").write(header + pixels)
        print("overlay:", overlay)


if __name__ == "__main__":
    main()
