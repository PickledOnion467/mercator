"""Benchmark input: a private copy of what the engine reads from the game install, so that a Steam update cannot change it
between runs. The large art and sound folders are junctions, and dlc holds only the .dlc files. The install is not changed.
--repair also fixes unbalanced braces and provinces in two trade nodes, which EU4 1.31.0 ships and the strict parser
refuses; do not use it on an install that loads as it is (1.37.5 does, and the repair breaks one of its mission files).

usage: make_input.py <game folder> <new output folder> [--repair]
To remove the output, unlink its junctions first (cmd /c rmdir <junction>); never delete recursively through them.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys

SCRIPTS = {"common", "customizable_localization", "decisions", "events", "history", "map", "missions"}
LINKED = {"gfx", "music", "sound", "soundtrack", "tutorial", "ebook"}


def write_keeping_time(path: pathlib.Path, data: bytes) -> None:
    """The benchmark's input fingerprint uses file times, so a repaired copy keeps the original's."""
    times = path.stat()
    path.write_bytes(data)
    os.utime(path, ns=(times.st_atime_ns, times.st_mtime_ns))


def balance(data: bytes) -> tuple[bytes, int, int]:
    """Drops closing braces that match nothing and closes blocks left open, outside comments and strings."""
    out, depth, dropped, quoted, comment = bytearray(), 0, 0, False, False
    for c in data:
        if c in b"\r\n":
            comment = quoted = False
        elif comment:
            pass
        elif c == 0x22:
            quoted = not quoted
        elif quoted:
            pass
        elif c == 0x23:
            comment = True
        elif c == 0x7B:
            depth += 1
        elif c == 0x7D:
            if depth == 0:
                dropped += 1
                continue
            depth -= 1
        out.append(c)
    return bytes(out) + b"\r\n}" * depth, dropped, depth


def single_trade_node(data: bytes) -> tuple[bytes, list[str]]:
    """Keeps each province in the first trade node that lists it (1.31.0 lists some in two, which the importer refuses)."""
    out, last, stack, seen, moved = bytearray(), 0, [], {}, []
    key = previous = b""
    for token in re.finditer(rb"#[^\n]*|[{}=]|[^\s{}=#]+", data):
        word = token.group()
        if word.startswith(b"#"):
            continue
        if word == b"{":
            stack.append(key)
        elif word == b"}":
            stack.pop()
        elif word == b"=":
            key = previous
        elif len(stack) == 2 and stack[1] == b"members" and seen.setdefault(word, stack[0]) != stack[0]:
            out += data[last:token.start()]
            last = token.end()
            moved.append(f"{word.decode()} ({stack[0].decode()})")
        previous = word
    return bytes(out + data[last:]), moved


def main() -> None:
    game, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    out.mkdir(parents=True)  # fails if it exists
    for entry in game.iterdir():
        target = out / entry.name
        if entry.is_dir() and entry.name == "dlc":
            for path in entry.glob("*/*.dlc"):
                (target / path.parent.name).mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, target / path.parent.name / path.name)
        elif entry.is_dir() and entry.name not in LINKED:
            shutil.copytree(entry, target)
        elif entry.is_dir():
            subprocess.run(["cmd", "/c", "mklink", "/J", str(target), str(entry)], check=True, stdout=subprocess.DEVNULL)
        elif entry.suffix in {".txt", ".json"}:
            shutil.copy2(entry, target)
    if "--repair" not in sys.argv[3:]:
        return
    climate = out / "map" / "climate.txt"  # here the missing brace belongs before the next block, not at the end
    data = climate.read_bytes()
    if balance(data)[2] == 1:
        write_keeping_time(climate, data.replace(b"\nsevere_monsoon = {", b"\n}\nsevere_monsoon = {", 1))
        print("map/climate.txt: closed normal_monsoon")
    for folder in sorted(SCRIPTS):
        for path in sorted((out / folder).rglob("*.txt")):
            fixed, dropped, closed = balance(path.read_bytes())
            if dropped or closed:
                write_keeping_time(path, fixed)
                print(f"{path.relative_to(out).as_posix()}: dropped {dropped}, closed {closed}")
    for path in sorted((out / "common" / "tradenodes").glob("*.txt")):
        fixed, moved = single_trade_node(path.read_bytes())
        if moved:
            write_keeping_time(path, fixed)
            print(f"common/tradenodes/{path.name}: dropped repeated members {', '.join(moved)}")


if __name__ == "__main__":
    main()
