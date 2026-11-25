"""Generate identical Kerch reflection rays for the D3D9 and OpenGL sampler probe."""
import argparse
from pathlib import Path
import csv
import math
import struct

SIDE = 128
CROPS = {"central": (956, 1141), "west": (413, 1081), "east": (1611, 1241)}


def rgb_noise(path):
    data = path.read_bytes()
    if (data[:4] != b"DDS " or struct.unpack_from("<II", data, 12) != (256, 256) or
            struct.unpack_from("<5I", data, 88) != (32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000) or
            len(data) != 128 + 256 * 256 * 4):
        raise ValueError("Expected the installed 256×256 BGRA wave DDS")
    return memoryview(data)[128:]


def sample(data, u, v):
    x, y = u * 256 - .5, v * 256 - .5
    left, top = math.floor(x), math.floor(y)
    s, t = x - left, y - top
    index = [4 * (256 * (iy % 256) + ix % 256) for iy in (top, top + 1) for ix in (left, left + 1)]
    weights = ((1-s)*(1-t), s*(1-t), (1-s)*t, s*t)
    return tuple(sum(data[i + lane] * weight for i, weight in zip(index, weights, strict=True)) / 255.0 for lane in (2, 1, 0))


def unit(vector):
    length = math.sqrt(sum(v*v for v in vector))
    return tuple(v/length for v in vector)


def kerch_rays(data, camera, left, top, seconds):
    width, height, cx, cy, a, b, k = (float(camera[field]) for field in (
        "width", "height", "center_x", "center_y", "units_per_pixel_x", "units_per_pixel_y", "perspective_per_pixel"))
    cosine = a / b
    sine = math.sqrt(1 - cosine*cosine)
    distance = a * sine / (cosine * k)
    for y in range(top, top + SIDE):
        for x in range(left, left + SIDE):
            sx, sy = x + .5 - width/2, y + .5 - height/2
            factor = 1 + k*sy
            wx, wy = cx + a*sx/factor, cy + b*sy/factor
            u, v = wx/5632, wy/2048
            first = sample(data, 300*u + .018*seconds, 300*v + .042*seconds)
            second = sample(data, 390*u - .036*seconds, 390*v - .009*seconds)
            normal = unit((first[0] + second[0] - 1, first[2] + second[2] + .5, first[1] + second[1] - 1))
            ray = unit((wx - cx, -distance*cosine, cy + distance*sine - wy))
            projection = 2 * sum(a*b for a, b in zip(ray, normal, strict=True))
            yield (*(d - projection*n for d, n in zip(ray, normal, strict=True)), 1.0)


def synthetic_rays():
    for y in range(SIDE):
        for x in range(SIDE):
            face = (y // 64) * 3 + min(x // 43, 2)
            u = ((x % 43 + .5) / 43 - .5) * 1.9
            v = ((y % 64 + .5) / 64 - .5) * 1.9
            rays = ((1, -v, -u), (-1, -v, u), (u, 1, v), (u, -1, -v), (u, -v, 1), (-u, -v, -1))
            yield (*rays[face], 1.0)


def crossing_rays():
    for y in range(SIDE):
        for x in range(SIDE):
            yield ((x + .5) * 3.2 / SIDE - 1.6, 1., (y + .5) * 3.2 / SIDE - 1.6, 1.)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("camera", type=Path)
    parser.add_argument("output", type=Path, help="Local buffer, with no copied derivative texture asset")
    args = parser.parse_args()
    data = rgb_noise(args.installation / "map" / "terrain" / "noise-2d.dds")
    with args.camera.open(encoding="ascii", newline="") as source:
        camera, = csv.DictReader(source, delimiter="\t")
    if (float(camera["width"]), float(camera["height"])) != (3440, 1440):
        raise ValueError("The crop coordinates require the registered 3440×1440 Kerch frame")
    with args.output.open("wb") as output:
        output.write(struct.pack("<4sII", b"RAY1", SIDE, 2 + 2*len(CROPS)))

        def write(name, rays):
            output.write(name.encode("ascii").ljust(32, b"\0"))
            for values in rays:
                output.write(struct.pack("<4f", *values))

        write("six-faces", synthetic_rays())
        write("face-edges", crossing_rays())
        for name, (left, top) in CROPS.items():
            for phase, seconds in enumerate((.8, 1.97)):
                write(f"{name}-{phase}", kerch_rays(data, camera, left, top, seconds))


if __name__ == "__main__":
    main()
