"""Run the fixed-camera RGB restore study and verify its GPU levels transform."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def pixels(path):
    bitmap = path.read_bytes()
    offset = struct.unpack_from("<I", bitmap, 10)[0]
    width, height, _, bpp = struct.unpack_from("<iiHH", bitmap, 18)
    if (width, height, bpp) != (960, 540, 24) or len(bitmap) - offset != width * height * 3:
        raise ValueError(f"Unexpected capture format in {path}")
    return bitmap[offset:]


def verify(directory):
    levels = bytes(round(max(0, min(255, (byte - .04 * 255) / .76))) for byte in range(256))
    for view in ("crimea-shore", "black-sea"):
        ordinary = pixels(directory / f"{view}-ordinary.bmp")
        actual = pixels(directory / f"{view}-levels.bmp")
        expected = ordinary.translate(levels)
        assert sum(before != after for before, after in zip(actual, ordinary)) > len(ordinary) // 4
        assert max(abs(a - b) for a, b in zip(actual, expected)) <= 1, f"{view} levels mismatch"
        restored = pixels(directory / f"{view}-seasonal.bmp")
        assert sum(abs(a - b) >= 2 for a, b in zip(actual, restored)) > len(actual) // 4, f"{view} seasonal profiles inactive"


def main():
    executable, assets, game, scratch = sys.argv[1:]
    environment = dict(os.environ, MERCATOR_RESTORE_STUDY="1", MERCATOR_PARITY_SIZE="960x540",
                       MERCATOR_WATER_REFRACTION="0",
                       MERCATOR_SCENE_RESTORE="0", MERCATOR_CAMERA_ORTHO="0")
    environment.pop("MERCATOR_WATER_STUDY", None)
    with tempfile.TemporaryDirectory(prefix="scene-restore-", dir=scratch) as directory:
        output = Path(directory) / "captures"
        proc = subprocess.run([executable, "--eu4-map-parity", assets, game, str(output)],
                              env=environment, timeout=50, check=False)
        if proc.returncode:
            report = output.with_suffix(".txt")
            raise RuntimeError(report.read_text(encoding="utf-8") if report.exists() else proc.returncode)
        verify(output)


if __name__ == "__main__":
    main()
