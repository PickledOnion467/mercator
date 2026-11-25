"""Check that the original DDS sky face carries water detail through the GPU material."""
import csv
import os
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import tempfile


def center_luma(path):
    bmp = path.read_bytes()
    offset = struct.unpack_from("<I", bmp, 10)[0]
    width, height, _, depth = struct.unpack_from("<iiHH", bmp, 18)
    assert bmp[:2] == b"BM" and (width, height, depth) == (960, 540, 24)
    stride = (3 * width + 3) & ~3
    levels = []
    for y in range(height // 2 - 60, height // 2 + 60):
        for x in range(width // 2 - 100, width // 2 + 100):
            index = offset + stride * (height - 1 - y) + 3 * x
            b, g, r = bmp[index:index + 3]
            levels.append((54 * r + 183 * g + 19 * b) / 256)
    return levels


def check(captures):
    with (captures / "water-study.tsv").open(encoding="ascii", newline="") as file:
        rows = list(csv.DictReader(file, delimiter="\t"))
    rows = [row for row in rows if row["view"] == "black-sea"]
    assert len({(row["u"], row["v"], row["zoom"]) for row in rows}) == 1
    assert float(rows[0]["zoom"]) == 45
    sea = captures / "black-sea"
    fixed = sea / "baseline.bmp"
    assert fixed.read_bytes() == (sea / "baseline-repeat.bmp").read_bytes(), "Water capture is unstable at fixed phase"
    assert fixed.read_bytes() == (sea / "motion-100.bmp").read_bytes(), "Animation must begin at the baseline phase"

    upward = center_luma(fixed)
    downward = center_luma(sea / "legacy-water.bmp")
    damped = center_luma(sea / "legacy-palette-blend.bmp")
    no_cube = center_luma(sea / "without-cubemap.bmp")
    up_texture = statistics.pstdev(upward)
    down_texture = statistics.pstdev(downward)
    assert up_texture > statistics.pstdev(damped), "The overview palette still mutes close water"
    assert up_texture > max(down_texture, statistics.pstdev(no_cube)) * 2, (up_texture, down_texture)

    def motion(current, following):
        return statistics.mean(abs(a - b) for a, b in zip(current, following, strict=True))

    up_motion = motion(upward, center_luma(sea / "motion-101.bmp"))
    down_motion = motion(downward, center_luma(sea / "legacy-motion-101.bmp"))
    assert up_motion > down_motion * 2, (up_motion, down_motion)
    print(f"Black Sea luma variation {down_texture:.2f} -> {up_texture:.2f}; motion {down_motion:.2f} -> {up_motion:.2f}")


def main():
    executable, assets, game, scratch = sys.argv[1:]
    env = dict(os.environ, MERCATOR_WATER_STUDY="1", MERCATOR_PARITY_SIZE="960x540",
               MERCATOR_WATER_REFRACTION="0", MERCATOR_CAMERA_ORTHO="0")
    with tempfile.TemporaryDirectory(prefix="water-surface-", dir=scratch) as tmp:
        destination = Path(tmp) / "renders"
        result = subprocess.run([executable, "--eu4-map-parity", assets, game, str(destination)],
                                env=env, timeout=50, check=False)
        if result.returncode:
            report = destination.with_suffix(".txt")
            raise RuntimeError(report.read_text(encoding="utf-8") if report.exists() else result.returncode)
        check(destination)


if __name__ == "__main__":
    main()
