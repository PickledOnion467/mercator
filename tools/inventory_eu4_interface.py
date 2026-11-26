#!/usr/bin/env python3
"""Inventory locally installed EU4 UI resources without extracting asset bodies."""

import argparse
from collections import Counter
import json
from pathlib import Path, PurePosixPath
import re
from zipfile import BadZipFile, ZipFile

from inventory_eu4_graphics import IMAGE_SUFFIXES, decode

ROOTS = ("interface", "gfx/interface", "gfx/fonts", "gfx/FX", "localisation", "sound")
TOKEN = re.compile(r'#[^\r\n]*|"(?:\\.|[^"\\])*"|[{}=\n]|[^\s"#{}=]+')
REFERENCES = {
    "spritetype", "quadtexturesprite", "texturefile", "effectfile", "font",
    "buttonfont", "text", "buttontext", "tooltip", "tooltiptext",
    "delayedtooltiptext", "clicksound", "oversound", "scrollbartype",
}


def declarations(text):
    """Report named definitions and immediate references. Runtime parsing uses the SDK."""
    stack = []
    recent = []
    current_line = 1
    for match in TOKEN.finditer(text):
        token = match[0]
        if token.startswith("#"):
            continue
        if token == "\n":
            current_line += 1
            continue
        if token == "{":
            kind = recent[-2] if len(recent) >= 2 and recent[-1] == "=" else ("", current_line)
            name, line = kind if isinstance(kind, tuple) else (kind, current_line)
            stack.append({"type": name, "line": line})
        elif token == "}":
            if stack:
                definition = stack.pop()
                if definition.get("name"):
                    yield definition
        elif stack and len(recent) >= 2 and recent[-1] == "=" and isinstance(recent[-2], tuple):
            key = recent[-2][0].lower()
            if key == "name":
                stack[-1]["name"] = token.strip('"')
            elif key in REFERENCES:
                stack[-1].setdefault("references", {}).setdefault(key, []).append(token.strip('"'))
        previous = (token.strip('"'), current_line) if token not in ("{", "}", "=") else token
        recent = (recent + [previous])[-2:]
        current_line += token.count("\n")


def is_ui(path):
    return any(path.casefold().startswith(root.casefold() + "/") for root in ROOTS)


def build_inventory(root):
    files = []
    archive_errors = []
    total_archives = 0
    for category in ROOTS:
        for asset in sorted((root / category).rglob("*")):
            if not asset.is_file():
                continue
            path = asset.relative_to(root).as_posix()
            suffix = asset.suffix.lower()
            record = {"path": path, "bytes": asset.stat().st_size}
            if suffix in {".gfx", ".gui"}:
                text = asset.read_bytes().decode("utf-8-sig", errors="replace")
                record["definitions"] = list(declarations(text))
            elif suffix in IMAGE_SUFFIXES:
                with asset.open("rb") as image:
                    record.update(decode(path, image.read(2048)))
            files.append(record)
    for zip_path in sorted((root / "dlc").rglob("*.zip")):
        total_archives += 1
        archive_path = zip_path.relative_to(root).as_posix()
        try:
            with ZipFile(zip_path) as archive:
                for member in archive.infolist():
                    path = member.filename.replace("\\", "/")
                    if not member.is_dir() and is_ui(path):
                        files.append({"archive": archive_path, "path": path, "bytes": member.file_size})
        except (BadZipFile, OSError) as error:
            archive_errors.append({"archive": archive_path, "error": str(error)})
    categories = {category: sum(item["path"].casefold().startswith(category.casefold() + "/")
                               and "archive" not in item for item in files) for category in ROOTS}
    types = Counter(d["type"] for item in files for d in item.get("definitions", []))
    suffixes = Counter(PurePosixPath(item["path"]).suffix.lower() for item in files if "archive" not in item)
    return {"schema": 1, "vanilla_files_by_root": categories, "vanilla_extensions": dict(sorted(suffixes.items())),
            "named_definition_types": dict(sorted(types.items())), "dlc_archives_examined": total_archives,
            "dlc_ui_members": sum("archive" in item for item in files), "dlc_archive_errors": archive_errors,
            "files": files}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("eu4_root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not (args.eu4_root / "interface" / "frontend.gui").is_file():
        parser.error("Expected an EU4 installation containing interface/frontend.gui")
    if args.output.resolve().is_relative_to(args.eu4_root.resolve()):
        parser.error("Choose an output path outside the EU4 installation")
    inventory = build_inventory(args.eu4_root)
    args.output.write_text(json.dumps(inventory, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    print(json.dumps({key: value for key, value in inventory.items() if key != "files"}, indent=2))


if __name__ == "__main__":
    main()
