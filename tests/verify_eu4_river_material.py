"""Verify same-camera stock river texture contribution and time-dependent flow."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from verify_eu4_scene_restore import pixels


def changed(before, after):
    return {index // 3 for index, (a, b) in enumerate(zip(before, after, strict=True)) if a != b}


def verify(directory):
    for site in ("seine", "rhine"):
        def frame(name):
            return pixels(directory / f"{site}-{name}.bmp")

        no_river, stroke, material = (frame(name) for name in ("no-river", "stroke", "animated-100"))
        assert material == frame("repeat"), f"{site} is unstable at the same visual clock value"
        outline = changed(no_river, stroke)
        appearance = changed(stroke, material)
        later, later_background = (frame(name) for name in ("animated-104", "no-river-later"))
        later_footprint = changed(later_background, later)
        motion = {i for i in outline if any(material[3 * i + c] - no_river[3 * i + c] !=
                  later[3 * i + c] - later_background[3 * i + c] for c in range(3))}
        assert len(outline) > 100 and len(appearance) > 100, (site, len(outline), len(appearance))
        assert len(motion) > 25, f"{site} installed textures did not animate"
        assert len(later_footprint - outline) <= len(later_footprint) // 100, f"{site} material escaped the river geometry"
        print(f"{site}: {len(appearance)} pixels changed from stroke, {len(motion)} pixels animated")


def main():
    executable, assets, game, scratch = sys.argv[1:]
    environment = dict(os.environ, MERCATOR_RIVER_MATERIAL="1", MERCATOR_RIVER_STUDY="1",
                       MERCATOR_PARITY_SIZE="960x540", MERCATOR_CAMERA_ORTHO="0",
                       MERCATOR_WATER_REFRACTION="0", MERCATOR_SCENE_RESTORE="0")
    with tempfile.TemporaryDirectory(prefix="river-material-", dir=scratch) as directory:
        output = Path(directory) / "captures"
        proc = subprocess.run([executable, "--eu4-map-parity", assets, game, str(output)],
                              env=environment, timeout=45, check=False)
        if proc.returncode:
            report = output.with_suffix(".txt")
            raise RuntimeError(report.read_text(encoding="utf-8") if report.exists() else proc.returncode)
        verify(output)


if __name__ == "__main__":
    main()
