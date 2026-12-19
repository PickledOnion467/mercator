"""Render procedural EU4 mod layers through the Windows OpenGL preview."""
from pathlib import Path
import argparse
import os
import struct
import subprocess
import tempfile

WIDTH, HEIGHT = 769, 385
PROVINCES = ((0, 0, 0), (181, 37, 59), (73, 145, 36), (40, 67, 172), (120, 34, 221), (219, 170, 47))

def text(root, path, value):
    file = root / path
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(value, encoding="ascii")

def bmp(root, path, width, height, rows, palette=None):
    file = root / path
    file.parent.mkdir(parents=True, exist_ok=True)
    stride = (width * (1 if palette else 3) + 3) & ~3
    padding = bytes(stride - width * (1 if palette else 3))
    raw = b"".join(row + padding for row in reversed(rows))
    table = b"".join(bytes((b, g, r, 0)) for r, g, b in palette) if palette else b""
    offset = 54 + len(table)
    header = struct.pack("<2sIHHI", b"BM", offset + len(raw), 0, 0, offset)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 8 if palette else 24,
                       0, len(raw), 0, 0, len(table) // 4, 0)
    file.write_bytes(header + info + table + raw)

def dds(root, path, width, height, pixel):
    file = root / path
    file.parent.mkdir(parents=True, exist_ok=True)
    header = [124, 0x100F, height, width, width * 4, 0, 0, *([0] * 11)]
    fmt = [32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000]
    raw = b"".join(bytes(pixel(x, y)) for y in range(height) for x in range(width))
    file.write_bytes(b"DDS " + struct.pack("<31I", *(header + fmt + [0x1000, 0, 0, 0, 0])) + raw)

def tga(root, path, width, height, pixel):
    file = root / path
    file.parent.mkdir(parents=True, exist_ok=True)
    raw = b"".join(bytes(pixel(x, y)[::-1]) for y in range(height) for x in range(width))
    file.write_bytes(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 24, 0x20) + raw)

def zone(x, y):
    if ((x - 240) / 177)**2 + ((y - 189) / 147)**2 <= 1:
        if (x - 165)**2 + (y - 153)**2 < 26**2:
            return 4
        return 1 if x < 270 else 2
    if ((x - 530) / 113)**2 + ((y - 250) / 83)**2 <= 1:
        return 5
    return 3

def layers(target):
    base, high = target / "base", target / "override"
    text(base, "descriptor.mod", 'name="Mercator synthetic geography"\n' +
         "".join(f'replace_path="{path}"\n' for path in
                 ("common/country_tags", "common/tradenodes", "history/countries", "history/provinces", "gfx/fonts")))
    text(high, "descriptor.mod", 'name="Mercator test materials"\ndependencies={ "Mercator synthetic geography" }\n')
    text(base, "map/default.map", f"""width={WIDTH}
height={HEIGHT}
max_provinces=5
sea_starts={{ 3 }}
lakes={{ 4 }}
heightmap="fixture_elevation.bmp"
tree_definition="fixture_trees.bmp"
ambient_object="fixture_ambient.txt"
""")
    text(base, "map/definition.csv", "province;red;green;blue;x;x\n" +
         "".join(f"{i};{r};{g};{b};P{i};x\n" for i, (r, g, b) in enumerate(PROVINCES) if i))
    text(base, "map/climate.txt", "impassable = { 5 }\n")
    text(base, "map/area.txt", "near_area={ 1 4 }\nfar_area={ 2 5 }\nwater_area={ 3 }\n")
    text(base, "map/region.txt", "fixture_region={ areas={ near_area far_area } }\nsea_region={ areas={ water_area } }\n")
    text(base, "map/superregion.txt", "fixture_superregion={ fixture_region sea_region }\n")
    text(base, "map/continent.txt", "fixture_continent={ 1 2 5 }\n")
    text(base, "map/adjacencies.csv", "From;To;Type;Through;start_x;start_y;stop_x;stop_y;Comment\n-1;-1;;-1;-1;-1;-1;-1;\n")
    text(base, "map/terrain.txt", """categories={ coast={ } cultured_moor={ terrain_override={ 2 } } ocean={ is_water=yes } }
terrain={ flats={ type=coast color={ 1 } } uplands={ type=cultured_moor color={ 3 } } sea={ type=ocean color={ 15 } } }
""")
    positions = ""
    for ident, (x, y) in enumerate(((229, 204), (329, 216), (551, 118), (165, 153), (531, 250)), 1):
        coord = " ".join(f"{x} {HEIGHT-y}" for _ in range(7))
        positions += f"{ident}={{ position={{ {coord} }} rotation={{ 0 0 0 0 0 0 0 }} }}\n"
    text(base, "map/positions.txt", positions)
    text(base, "map/fixture_ambient.txt", f"""type={{
 type="fixture_park_entity"
 use_animation=no
 scale=0.6
 object={{ position={{ 204 0.1 {HEIGHT - 205} }} rotation={{ 0 0 0 }} }}
}}
""")
    text(base, "common/country_tags/fixture.txt",
         'Z01="countries/Fixture Alder.txt"\nZ02="countries/Fixture Beech.txt"\n')
    text(base, "common/tradenodes/fixture.txt", "fixture_node={ location=1 members={ 1 2 3 } }\n")
    text(base, "common/defines.lua", "LIGHT_DIRECTION_X = 0,\nLIGHT_DIRECTION_Y = -1,\nLIGHT_DIRECTION_Z = 0,\n"
         "NGraphics = {\n MIN_PROVINCES_FOR_NAME_ON_MAP = 1,\n},\n")  # each fixture country owns one province
    for ident, tag, name, color in ((1, "Z01", "Alder", "189 69 43"), (2, "Z02", "Beech", "72 134 65")):
        text(base, f"common/countries/Fixture {name}.txt", f'color={{ {color} }}\ngraphical_culture=fixturegfx\n')
        text(base, f"history/countries/{tag} - {name}.txt", f"capital={ident}\ngovernment=monarchy\n")
        text(base, f"history/provinces/{ident} - {name}.txt",
             f"owner={tag}\ncontroller={tag}\nadd_core={tag}\nbase_tax={ident + 2}\nfort_15th=yes\n")
    text(base, "localisation/fixture_l_english.yml", 'l_english:\n Z01:0 "ALDER"\n Z02:0 "BEECH"\n')
    text(base, "gfx/entities/zzz_fixture.asset",
         'entity={ name="fixturegfx_city_0" pdxmesh="fixture_site" }\nentity={ name="fixture_park_entity" clone="fixturegfx_city_0" }\n')
    text(base, "interface/assets/zzz_fixture.gfx",
         'objectTypes={ pdxmesh={ name="fixture_site" file="gfx/models/Buildings/Western/western_citycenter_01.mesh" scale=0.4 } }\n')
    text(high, "interface/assets/aaa_fixture.gfx",
         'objectTypes={ pdxmesh={ name="fixture_site" file="gfx/models/Buildings/Western/western_citycenter_01.mesh" scale=0.8 } }\n')
    gray = tuple((i, i, i) for i in range(256))
    ids = [bytes(zone(x, y) for x in range(WIDTH)) for y in range(HEIGHT)]
    bmp(base, "map/provinces.bmp", WIDTH, HEIGHT,
        [b"".join(bytes(PROVINCES[i][::-1]) for i in row) for row in ids])
    bmp(base, "map/terrain.bmp", WIDTH, HEIGHT,
        [row.translate(bytes((0, 1, 3, 15, 15, 3)) + bytes(range(6, 256))) for row in ids], gray)
    bmp(base, "map/rivers.bmp", WIDTH, HEIGHT,
        [bytes(255 if i in (3, 4) else 254 for i in row) for row in ids], gray)
    bmp(base, "map/fixture_elevation.bmp", WIDTH, HEIGHT,
        [bytes(80 + int(42 * max(0, 1 - ((x - 243)**2 + (y - 185)**2) / 10000))
               if i in (1, 2, 5) else 14 for x, i in enumerate(row)) for y, row in enumerate(ids)], gray)
    norm = [bytes(250 if channel == 0 else 128 for _ in range(65) for channel in range(3))] * 33
    bmp(base, "map/world_normal.bmp", 65, 33, norm)
    dds(high, "map/terrain/colormap_water.dds", 32, 16,
        lambda x, y: (152 + y, 86 + 3 * x, 18 + y, 255))
    tga(high, "map/terrain/fractal_noise.tga", 32, 32,
        lambda x, y: ((x * 79 + y * 91) % 256, (x * 113 + y * 47) % 256, (x * 31 + y * 179) % 256))
    dds(high, "gfx/fonts/fixture-page.dds", 64, 64,
        lambda x, y: (240, 155, 40, 255 if x % 8 in (2, 3, 5) or y % 8 in (2, 6) else 0))
    font = 'common lineHeight=12 scaleW=64 scaleH=64 pages=1\npage id=0 file="fixture-page.dds"\n'
    for i, char in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ?"):
        font += f"char id={ord(char)} x={i % 8 * 8} y={i // 8 * 8} width=7 height=7 xoffset=0 yoffset=0 xadvance=8 page=0\n"
    text(high, "gfx/fonts/Mapfont.fnt", font)
    return base, high

def render(engine, assets, game, folder, name, mod_layers):
    executable = [str(engine), "--eu4-map-mod", str(assets), str(game)]
    for layer in mod_layers:
        executable.extend(("--layer", str(layer / "descriptor.mod"), str(layer)))
    preview = folder / (name + ".bmp")
    executable.append(str(preview))
    environment = dict(os.environ)
    for option in ("MERCATOR_STATIC_CAPTURE", "MERCATOR_PARITY_SIZE", "MERCATOR_CAMERA_ORTHO"):
        environment.pop(option, None)
    environment.update(ALICE_NO_DIALOGS="1", TEMP=str(folder), TMP=str(folder),
                       MERCATOR_DATA_DIR=str(folder), MERCATOR_GROUND_CAPTURE="1",
                       MERCATOR_MOD_GRAPHICS_CAPTURE="1", MERCATOR_MOD_TRACE="1",
                       MERCATOR_SERVER_LOG=str(folder / "preview.log"))
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    result = subprocess.run(executable, env=environment, cwd=folder, startupinfo=startup, timeout=30)
    report = preview.with_suffix(".bmp.txt")
    messages = report.read_text(encoding="utf-8") if report.is_file() else ""
    if result.returncode:
        trace = preview.with_suffix(".bmp.trace.txt")
        status = trace.read_text(encoding="utf-8") if trace.is_file() else ""
        raise RuntimeError(f"{name} exited {result.returncode}\n{status}{messages}")
    return messages


def verify(engine, assets, game, work):
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="mod-graphics-", dir=work) as temporary:
        folder = Path(temporary)
        base, high = layers(folder)
        lower = render(engine, assets, game, folder, "base", (base,))
        layered = render(engine, assets, game, folder, "layered", (base, high))
        for report in (lower, layered):
            for expected in ("map=769x385 rendered_provinces=5 tags=2 regions=2", "fixture_elevation.bmp",
                             "Z01_capital_id=1", "Z02_capital_id=2", "geometry_edges=5 alice_geometry_edges=5",
                             "detail_atlas_index=3 original_province=2", "diffuse_visible=1 normal_visible=1",
                             "sun_up=1",
                             "ground_province=1 ground_visible=1", "site_province=1 site_visible=1",
                             "water_province=3 water_picked=1 water_animates=1 reflection_visible=1"):
                if expected not in report:
                    raise RuntimeError(f"Missing result {expected!r}\n{report}")
        if "site_scale=0.4" not in lower or "site_scale=0.8" not in layered:
            raise RuntimeError(f"Higher layer did not replace the mesh scale\n{lower}\n{layered}")
        if ("map_font_loaded=0 path=" not in lower or "map_font_loaded=1 path=" not in layered
                or "fixture-page.dds" not in layered or "label_glyphs=5" not in layered):
            raise RuntimeError(f"Directory replacement or declared font atlas failed\n{lower}\n{layered}")
        normalized = layered.replace("\\", "/")
        for path in ("override/map/terrain/colormap_water.dds", "override/map/terrain/fractal_noise.tga"):
            if path not in normalized:
                raise RuntimeError(f"Missing water asset override {path}\n{layered}")

        def different(left, right):
            if (folder / (left + ".bmp")).read_bytes() == (folder / (right + ".bmp")).read_bytes():
                raise RuntimeError(f"Expected different frames for {left} and {right}")

        for left, right in (("base-water", "layered-water"), ("layered-water", "layered-water-later"),
                            ("layered-font-on", "layered-font-off"), ("layered-site-on", "layered-site-off"),
                            ("layered-ground-on", "layered-ground-off")):
            different(left, right)
        print("769x385 map, graphical culture, mesh precedence, replacement font and water overrides verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("assets", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("work", type=Path)
    args = parser.parse_args()
    verify(*(value.resolve() for value in (args.engine, args.assets, args.game, args.work)))
