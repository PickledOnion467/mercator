#!/usr/bin/env python3
"""Inventory EU4 graphical resource headers without extracting or rewriting assets."""

import argparse
import collections
import csv
import json
from pathlib import Path, PurePosixPath
import struct
import zipfile


IMAGE_SUFFIXES = {".bmp", ".dds", ".png", ".tga", ".jpg", ".jpeg"}
GRAPHICS_SUFFIXES = IMAGE_SUFFIXES | {
    ".mesh", ".anim", ".asset", ".gfx", ".gui", ".shader", ".fxh", ".fnt",
    ".ttf", ".otf", ".lua", ".map", ".csv", ".txt", ".yml", ".xml", ".font",
}
FIELDS = (
    "origin", "archive", "path", "bytes", "format", "width", "height", "depth",
    "compression", "channels", "mip_levels", "alpha", "orientation", "shape", "note",
)
DXGI = {
    28: ("RGBA8", "RGBA"), 29: ("RGBA8 sRGB", "RGBA"), 61: ("R8", "R"),
    71: ("BC1", "RGB/1-bit alpha"), 72: ("BC1 sRGB", "RGB/1-bit alpha"),
    74: ("BC2", "RGBA"), 75: ("BC2 sRGB", "RGBA"), 77: ("BC3", "RGBA"), 78: ("BC3 sRGB", "RGBA"),
    80: ("BC4 UNORM", "R"), 81: ("BC4 SNORM", "R"), 83: ("BC5 UNORM", "RG"), 84: ("BC5 SNORM", "RG"),
    87: ("BGRA8", "BGRA"), 91: ("BGRA8 sRGB", "BGRA"), 95: ("BC6H UF16", "RGB"),
    96: ("BC6H SF16", "RGB"), 98: ("BC7", "RGBA"), 99: ("BC7 sRGB", "RGBA"),
}
FOURCC = {
    b"DXT1": ("BC1", "RGB/1-bit alpha"), b"DXT2": ("BC2 premultiplied", "RGBA"),
    b"DXT3": ("BC2", "RGBA"), b"DXT4": ("BC3 premultiplied", "RGBA"), b"DXT5": ("BC3", "RGBA"),
    b"ATI1": ("BC4", "R"), b"ATI2": ("BC5", "RG"), b"BC4U": ("BC4 UNORM", "R"),
    b"BC4S": ("BC4 SNORM", "R"), b"BC5U": ("BC5 UNORM", "RG"), b"BC5S": ("BC5 SNORM", "RG"),
}


def unpack(fmt, data, offset):
    return struct.unpack_from(fmt, data, offset)


def read_dds(data):
    if len(data) < 128 or unpack("<I", data, 4)[0] != 124 or unpack("<I", data, 76)[0] != 32:
        return {"format": "DDS", "note": "Invalid or truncated header"}
    _, height, width, _, depth, mips = unpack("<6I", data, 8)
    flags = unpack("<I", data, 80)[0]
    code = data[84:88]
    bits, *masks = unpack("<5I", data, 88)
    caps = unpack("<I", data, 112)[0]
    shape = "cube" if caps & 0x200 else "volume" if caps & 0x200000 else "2D"
    alpha_mode = ""
    note = ""
    if flags & 4 and code == b"DX10":
        if len(data) < 148:
            return {"format": "DDS", "note": "Truncated DX10 header"}
        dxgi, dimension, misc, layers, alpha = unpack("<5I", data, 128)
        compression, channels = DXGI.get(dxgi, (f"DXGI {dxgi}", ""))
        shape = "cube" if misc & 4 else {2: "1D", 3: "2D", 4: "volume"}.get(dimension, "unknown")
        if layers > 1:
            shape += f" array[{layers}]"
        alpha_mode = {1: "straight", 2: "premultiplied", 3: "opaque", 4: "custom"}.get(alpha & 7, "")
    elif flags & 4:
        compression, channels = FOURCC.get(code, (code.decode("ascii", errors="replace"), ""))
    else:
        compression = f"uncompressed {bits}-bit"
        channels = "/".join(f"{c}:{mask:08x}" for c, mask in zip("RGBA", masks) if mask)
        if flags & 1 and masks[-1]:
            alpha_mode = "mask declared"
    if channels == "RGB/1-bit alpha":
        alpha_mode = alpha_mode or "optional 1-bit"
    elif channels in {"RGBA", "BGRA"}:
        alpha_mode = alpha_mode or ("premultiplied" if "premultiplied" in compression else "encoded")
    if shape == "cube" and code != b"DX10" and caps & 0xFC00 != 0xFC00:
        note = "Legacy header does not declare all six faces"
    return dict(format="DDS", width=width, height=height, depth=depth or "", compression=compression,
                channels=channels, mip_levels=mips or 1, alpha=alpha_mode, shape=shape, note=note)


def read_bmp(data):
    dib, = unpack("<I", data, 14)
    if dib < 40:
        return {"format": "BMP", "note": f"DIB {dib} not decoded"}
    width, height, planes, bits, compression = unpack("<iiHHI", data, 18)
    palette_size, = unpack("<I", data, 46)
    channels = f"indexed ({palette_size or 1 << bits} entries)" if 0 < bits <= 8 else {
        16: "RGB/bit masks", 24: "BGR", 32: "BGRX/bit masks",
    }.get(bits, "")
    if compression in {3, 6} and len(data) >= 70:
        masks = unpack("<3I", data, 54)
        channels = "/".join(f"{c}:{mask:08x}" for c, mask in zip("RGB", masks))
    return dict(format="BMP", width=width, height=abs(height), compression={
        0: "uncompressed", 1: "RLE8", 2: "RLE4", 3: "bitfields", 6: "alpha bitfields",
    }.get(compression, f"BI {compression}"), channels=channels, mip_levels=1,
        alpha="bitfield" if compression == 6 else "", orientation="top-down" if height < 0 else "bottom-up",
        note="" if planes == 1 else f"Unexpected planes: {planes}")


def read_tga(data):
    _, has_palette, kind = unpack("<3B", data, 0)
    width, height, bits, descriptor = unpack("<HHBB", data, 12)
    if kind not in {1, 2, 3, 9, 10, 11} or not width or not height:
        return {"format": "TGA", "note": "Unrecognized image type or dimensions"}
    alpha_bits = descriptor & 15
    layout = "indexed" if has_palette else "luminance" if kind in {3, 11} else {16: "5:5:5", 24: "BGR", 32: "BGRA"}.get(bits, "")
    return dict(format="TGA", width=width, height=height, compression="RLE" if kind >= 9 else "uncompressed",
                channels=f"{layout} {bits}-bit", mip_levels=1,
                alpha=f"{alpha_bits} attribute bits" if alpha_bits else "",
                orientation=("top" if descriptor & 32 else "bottom") + ("-right" if descriptor & 16 else "-left"))


def read_png(data):
    width, height, size, kind = unpack(">IIBB", data, 16)
    layout = {0: "luminance", 2: "RGB", 3: "indexed", 4: "luminance+alpha", 6: "RGBA"}.get(kind, "")
    alpha = "encoded" if kind in {4, 6} else ""
    offset = 8
    while not alpha and offset + 8 <= len(data):
        length, chunk = unpack(">I4s", data, offset)
        if chunk == b"tRNS":
            alpha = "tRNS"
        if chunk == b"IDAT":
            break
        offset += length + 12
    return dict(format="PNG", width=width, height=height, compression="DEFLATE", channels=f"{layout} {size}-bit",
                mip_levels=1, alpha=alpha, orientation="top-down")


def decode(path, data):
    kind = PurePosixPath(path).suffix.lower()
    try:
        if data.startswith(b"DDS "):
            return read_dds(data)
        if data.startswith(b"BM") and kind in IMAGE_SUFFIXES:
            return read_bmp(data)
        if data.startswith(b"\x89PNG\r\n\x1a\n"):
            return read_png(data)
        if kind == ".tga":
            return read_tga(data)
        if kind in {".mesh", ".anim"}:
            return {"format": "PDX binary" if data.startswith(b"@@b@") else "unknown",
                    "note": f"Signature {data[:4].hex(' ')}"}
        if kind in IMAGE_SUFFIXES:
            if data.startswith(b"\xff\xd8"):
                return {"format": "JPEG", "compression": "JPEG", "note": "Frame dimensions not decoded"}
            return {"format": "unknown", "note": "No matching image signature"}
        return {"format": "configuration" if kind not in {".ttf", ".otf"} else kind[1:].upper()}
    except (struct.error, ValueError) as error:
        return {"format": kind[1:].upper(), "note": f"Header could not be decoded: {error}"}


def relevant(path):
    relative = PurePosixPath(path.lower())
    if not relative.parts:
        return False
    return relative.suffix in GRAPHICS_SUFFIXES and (
        relative.parts[0] in {"map", "gfx", "interface"} or
        (relative.parts[0] == "common" and relative.parts[1].startswith(("defines", "graphicalculture", "terrain")))
    )


def add_loose(writer, origin, root, counts, errors):
    for folder in ("map", "gfx", "interface", "common"):
        for entry in sorted((root / folder).rglob("*"), key=lambda path: path.as_posix().lower()):
            path = entry.relative_to(root).as_posix()
            if not relevant(path) or not entry.is_file():
                continue
            try:
                with entry.open("rb") as stream:
                    metadata = decode(path, stream.read(4096))
                writer.writerow(dict(origin=origin, path=path, bytes=entry.stat().st_size, **metadata))
                counts[(origin, metadata["format"])] += 1
            except OSError as error:
                errors.append({"origin": origin, "path": path, "error": str(error)})


def add_dlc(writer, root, counts, errors):
    archives = 0
    for entry in sorted((root / "dlc").rglob("*.zip")):
        archive = entry.relative_to(root).as_posix()
        try:
            with zipfile.ZipFile(entry) as package:
                archives += 1
                for member in sorted(package.infolist(), key=lambda item: item.filename.lower()):
                    if member.is_dir() or not relevant(member.filename):
                        continue
                    try:
                        with package.open(member) as stream:
                            metadata = decode(member.filename, stream.read(4096))
                        writer.writerow(dict(origin="dlc", archive=archive, path=member.filename,
                                             bytes=member.file_size, **metadata))
                        counts[("dlc", metadata["format"])] += 1
                    except (OSError, RuntimeError, zipfile.BadZipFile) as error:
                        errors.append({"archive": archive, "path": member.filename, "error": str(error)})
        except (OSError, zipfile.BadZipFile) as error:
            errors.append({"archive": archive, "error": str(error)})
    return archives


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="EU4 installation")
    parser.add_argument("inventory", type=Path, help="output TSV; use a different writable directory")
    parser.add_argument("--mod", type=Path, action="append", default=[], help="optional mounted mod directory")
    args = parser.parse_args()
    roots = [path.resolve() for path in [args.game, *args.mod]]
    if not (roots[0] / "map" / "default.map").is_file() or any(not path.is_dir() for path in roots):
        parser.error("Expected readable game and mounted mod directories")
    destination = args.inventory.resolve()
    if any(destination.is_relative_to(path) for path in roots):
        parser.error("Report location must be outside game and mod directories")
    counts = collections.Counter()
    errors = []
    with destination.open("w", newline="", encoding="utf-8") as out:
        writer = csv.DictWriter(out, FIELDS, delimiter="\t")
        writer.writeheader()
        add_loose(writer, "vanilla", roots[0], counts, errors)
        archives = add_dlc(writer, roots[0], counts, errors)
        for number, path in enumerate(roots[1:], 1):
            add_loose(writer, f"mod-{number}", path, counts, errors)
    summary = {
        "entries": sum(counts.values()), "dlc_archives_read": archives,
        "counts": [{"origin": origin, "format": kind, "resources": value}
                   for (origin, kind), value in sorted(counts.items())],
        "read_errors": errors,
    }
    print(json.dumps(summary, indent=2))
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
