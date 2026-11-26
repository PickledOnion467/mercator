"""Verify that two external GUI layouts moved a live control in the same build."""

import hashlib
from pathlib import Path
import re
import sys


def buttons(report: Path) -> dict[str, tuple[int, int]]:
    return {
        size: (int(x), int(y))
        for x, y, size in re.findall(
            r"inspector_button=(\d+),(\d+)\s+layout=(\d+x\d+)",
            report.read_text(encoding="utf-8"),
        )
    }


def main() -> None:
    captures = Path(sys.argv[1])
    baseline = buttons(captures / "interface.bmp.txt")
    variant = buttons(captures / "external-interface.bmp.txt")
    expected = {"1100x590", "1920x1080", "2560x1440", "3440x1440"}
    if baseline.keys() != expected or variant.keys() != expected:
        raise SystemExit("Both runtime layouts must cover all four tested viewports")
    for size in sorted(expected):
        x, y = baseline[size]
        vx, vy = variant[size]
        if max(abs(x - vx), abs(y - vy)) < 35:
            raise SystemExit(f"Inspector button failed to move substantially at {size}")
        a, b = (captures / f"{prefix}-{size}-campaign.bmp" for prefix in ("interface", "external-interface"))
        if hashlib.sha256(a.read_bytes()).digest() == hashlib.sha256(b.read_bytes()).digest():
            raise SystemExit(f"The campaign framebuffer did not change at {size}")
        print(f"{size} inspector moved from ({x}, {y}) to ({vx}, {vy})")


if __name__ == "__main__":
    main()
