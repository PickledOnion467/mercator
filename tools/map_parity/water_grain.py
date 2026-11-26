"""Open-water colour and grain (luma RMS after removing a 7x7 local mean) in the registered Baltic view."""
import os, sys
sys.path.insert(0, os.path.dirname(__file__))
from pngread import read_png, read_bmp
import border_transects as bt
R = bt.REVIEW
mer_path = sys.argv[1] if len(sys.argv) > 1 else R + "/fitted/baltic-live-political.bmp"
eu = read_png(R + "/eu4-reference/eu4-map-now.png"); me = read_bmp(mer_path)
# open-water screen boxes (EU4 screen coordinates; the registration error is a few px, boxes are well offshore)
boxes = {"baltic-open": (420, 610, 500, 680), "baltic-south": (330, 760, 400, 800), "black-sea": (700, 1110, 900, 1170)}
def measure(img, box):
    w, h, px = img; x0, y0, x1, y1 = box
    lum = lambda x, y: 0.299 * px[(y*w+x)*3] + 0.587 * px[(y*w+x)*3+1] + 0.114 * px[(y*w+x)*3+2]
    acc = [0, 0, 0]; n = 0; hp = 0.0
    for y in range(y0, y1):
        for x in range(x0, x1):
            i = (y*w+x)*3; acc = [a + b for a, b in zip(acc, px[i:i+3])]; n += 1
            mean = sum(lum(x+dx, y+dy) for dx in range(-3, 4) for dy in range(-3, 4)) / 49
            hp += (lum(x, y) - mean) ** 2
    return [round(a / n) for a in acc], round((hp / n) ** .5, 2)
for name, box in boxes.items():
    print(f"{name:13} EU4 {measure(eu, box)}   Mercator {measure(me, box)}")
