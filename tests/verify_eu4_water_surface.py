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
    assert {float(row["clock_units_per_second"]) for row in rows} == {1.0}
    sea = captures / "black-sea"
    fixed = sea / "baseline.bmp"
    assert fixed.read_bytes() == (sea / "baseline-repeat.bmp").read_bytes(), "Water capture is unstable at fixed phase"
    assert fixed.read_bytes() == (sea / "motion-100.bmp").read_bytes(), "Animation must begin at the baseline phase"
    assert fixed.read_bytes() != (sea / "reflection-base-level.bmp").read_bytes()
    assert (sea / "reflection-finer-mip.bmp").read_bytes() != (sea / "reflection-coarser-mip.bmp").read_bytes()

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


def check_fitted(executable, assets, game, root, env):
    columns = ("view", "landmark", "map_x", "map_y", "screen_x", "screen_y")
    points = root / "fitted.tsv"
    original = Path(assets) / "tools" / "eu4_reference_landmarks.tsv"
    with points.open("w", encoding="ascii", newline="") as file:
        writer = csv.writer(file, delimiter="\t")
        writer.writerow(columns)
        for line in original.read_text(encoding="utf-8").splitlines():
            if line.startswith("east-asia\t"):
                fields = line.split("\t")
                fields[4] = float(fields[4]) * 960 / 3440
                fields[5] = float(fields[5]) * 402 / 1440
                writer.writerow(fields)
    destination = root / "wide"
    settings = dict(env, MERCATOR_REFERENCE_POINTS=str(points), MERCATOR_PARITY_SIZE="960x402",
                    MERCATOR_WATER_REFRACTION="2", MERCATOR_SCENE_RESTORE="1", MERCATOR_SURFACE_PROBES="1")
    result = subprocess.run([executable, "--eu4-map-parity", assets, game, str(destination)],
                            env=settings, timeout=45, check=False)
    if result.returncode:
        report = destination.with_suffix(".txt")
        raise RuntimeError(report.read_text(encoding="utf-8") if report.exists() else result.returncode)

    with (destination / "fitted-water-study.tsv").open(encoding="ascii", newline="") as file:
        variants = {row["variant"]: row for row in csv.DictReader(file, delimiter="\t")}
    assert variants["baseline"]["perspective"] == "0"
    assert float(variants["projection-eye"]["optical_eye_height"]) > 1000
    baseline = (destination / "east-asia-water-baseline.bmp").read_bytes()
    assert baseline == (destination / "east-asia-political.bmp").read_bytes()
    assert baseline == (destination / "east-asia-water-baseline-repeat.bmp").read_bytes()
    bed = (destination / "east-asia-bed-baseline.bmp").read_bytes()
    assert bed == (destination / "east-asia-bed-baseline-repeat.bmp").read_bytes()
    assert bed != (destination / "east-asia-bed-water-colormap-bed.bmp").read_bytes()
    for name in ("without-cubemap", "projection-eye", "native-lighting", "native-fog-projection-eye",
                 "legacy-specular", "legacy-static-normal", "water-colormap-bed"):
        assert (destination / f"east-asia-water-{name}.bmp").read_bytes() != baseline, name


def main():
    executable, assets, game, scratch = sys.argv[1:]
    env = dict(os.environ, MERCATOR_WATER_STUDY="1", MERCATOR_PARITY_SIZE="960x540",
               MERCATOR_WATER_REFRACTION="0", MERCATOR_CAMERA_ORTHO="0")
    env.pop("MERCATOR_REFERENCE_POINTS", None)
    env.pop("MERCATOR_RESTORE_STUDY", None)
    env.pop("MERCATOR_WAVE_CLOCK_STUDY", None)
    env.pop("MERCATOR_WATER_REFLECTION_STUDY", None)
    env.pop("MERCATOR_WAVE_REFERENCE_CAMERA", None)
    with tempfile.TemporaryDirectory(prefix="water-surface-", dir=scratch) as tmp:
        destination = Path(tmp) / "renders"
        result = subprocess.run([executable, "--eu4-map-parity", assets, game, str(destination)],
                                env=env, timeout=50, check=False)
        if result.returncode:
            report = destination.with_suffix(".txt")
            raise RuntimeError(report.read_text(encoding="utf-8") if report.exists() else result.returncode)
        check(destination)
        check_fitted(executable, assets, game, Path(tmp), env)


if __name__ == "__main__":
    main()
