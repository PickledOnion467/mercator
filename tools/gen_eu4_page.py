"""Rebuild a campaign country page from the installed EU4 window it reproduces.

Every element of the EU4 window (interface/<file>.gui, window <name>) is written into Mercator's page container at its
installed position (+7, +10 into the page, the convention the other pages and the parity audit share), with its
sprite, font, alignment and width. Text keys are localized from the installed English localisation; a key whose text
carries engine variables ($VAL$) or a placeholder sample is a value the engine fills, so it becomes a binding when a
start-date fact is mapped, and otherwise "-" with a tooltip saying it is not simulated. Buttons are drawn but disabled
(the simulation is not running) unless an action is mapped.

usage: python tools/gen_eu4_page.py EU4_ROOT PAGE [PAGE ...]     pages are keys of PAGES below
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ui_parity_audit as audit

MERCATOR = audit.MERCATOR
DX, DY = 7, 10
UNSIM = "150 140 120"


def load_localisation(eu4):
    table = {}
    folder = eu4 / "localisation"
    files = sorted(folder.glob("*_l_english.yml")) + sorted((folder / "replace").glob("*_l_english.yml"))
    for path in files:
        for line in path.read_text(encoding="utf-8-sig", errors="replace").split("\n"):
            m = re.match(r'\s*([A-Za-z0-9_.\-]+):\d*\s*"(.*)"\s*(#.*)?$', line)
            if m: table[m.group(1)] = m.group(2)
    return table


SPRITES = {}


def load_sprites(eu4):
    # name -> (texture, frames), the last declaration winning as in Mercator's sprite catalog.
    for path in sorted((eu4 / "interface").glob("*.gfx")):
        text = path.read_text(encoding="latin-1")
        for block in re.finditer(r"(?:spriteType|corneredTileSpriteType)\s*=\s*\{(.*?)\}", text, re.S | re.I):
            body = re.sub(r"#[^\n]*", "", block.group(1))
            name = re.search(r'name\s*=\s*"([^"]+)"', body)
            texture = re.search(r'texturefile\s*=\s*"([^"]+)"', body, re.I)
            frames = re.search(r"noOfFrames\s*=\s*(\d+)", body, re.I)
            if name and texture:
                SPRITES[name.group(1)] = (texture.group(1).replace("//", "/"), int(frames.group(1)) if frames else 1)


def sprite_size(eu4, sprite):
    # One frame's size in pixels, read from the texture header (DDS, or the DDS that replaces a TGA).
    if sprite not in SPRITES: return None
    texture, frames = SPRITES[sprite]
    path = eu4 / texture
    if not path.exists(): path = path.with_suffix(".dds")
    if not path.exists(): return None
    head = path.read_bytes()[:20]
    if path.suffix.lower() == ".dds":
        height, width = int.from_bytes(head[12:16], "little"), int.from_bytes(head[16:20], "little")
    else:
        width, height = int.from_bytes(head[12:14], "little"), int.from_bytes(head[14:16], "little")
    return width / frames, height


def clean(text):
    # Strip EU4 colour codes (§Y ... §!) and icon codes (£gold£) for plain display.
    text = re.sub(r"§[A-Za-z!]", "", text)
    return re.sub(r"£[a-z_]+£?", "", text)


class Page:
    def __init__(self, key, eu4_file, window, skip=(), bind=None, literal=None, tooltip=None, lists=None, frames=None,
                 rows=None, flatten=(), templates=None, place=None, sizes=None, as_icon=(), set_frames=None, wrap=(), colours=None, stack=None):
        self.key, self.eu4_file, self.window = key, eu4_file, window
        self.skip = set(skip) | {"background", "close_button", "window_title", "bg_top", "bg_bottom", "bg"}
        self.bind = bind or {}          # eu4 element name -> Mercator binding
        self.literal = literal or {}    # eu4 element name -> fixed start-date text
        self.tooltip = tooltip or {}    # eu4 element name -> tooltip
        self.lists = lists or {}        # eu4 listbox name -> (repeat list, row template lines)
        self.frames = frames or {}      # eu4 element name -> frame binding
        self.rows = rows or {}          # eu4 listbox name -> fixed rows written with EU4's row template
        self.flatten = set(flatten)     # eu4 sub-windows whose children are placed directly in the page
        self.place = place or {}        # eu4 element the game positions in code -> window position from a capture
        self.sizes = sizes or {}        # eu4 text -> (width, height) where the game sizes it in code
        self.colours = colours or {}    # eu4 text -> colour the game applies in code
        self.wrap = set(wrap)           # eu4 texts that wrap onto more lines (EU4 maxHeight / code-set width)
        self.viewport_lines = {}
        self.set_frames = set_frames or {}  # eu4 icon -> the frame the game picks in code
        self.as_icon = set(as_icon)     # eu4 buttons drawn as plain icons (display only)
        self.stack = stack or {}        # eu4 listbox -> [(row window, scope)] the game fills once each, top to bottom
        self.templates = templates or {}  # eu4 listbox name -> (repeat list, eu4 row window, {element: binding}, size)


def scaled(p, sprite, lines):
    # EU4 draws an icon with scale = s at s times its frame size; Mercator takes that as an explicit size.
    if "scale" not in p: return
    size = sprite_size(EU4, sprite)
    if size: lines.append(f"size = {{ x = {round(size[0] * float(p['scale']))} y = {round(size[1] * float(p['scale']))} }}")


def emit(page, element, loc, indent, out, top, root=None):
    kind = element.kind
    # Inside a stacked row window (see `stack`), settings are keyed "<scope>.<element>" and names get the scope.
    scope = getattr(page, "scope", None)
    name = f"{scope}.{element.name}" if scope and element.name else element.name
    out_name = f"{scope}_{element.name}" if scope and element.name else element.name
    if name in page.skip or element.name in page.skip or kind in ("positionType",):
        return
    p = element.props
    lines = []
    pos = p.get("position") or (0, 0)
    orientation = element.orientation()
    if top and p.get("position") is None and name not in page.place:
        return  # placed by the game's code, not its files: needs a reference capture
    if top and name in page.place:
        pos = (page.place[name][0] + DX, page.place[name][1] + DY)
        orientation = "UPPER_LEFT"
        if len(page.place[name]) > 2:  # measured only in EU4's layout for screens this tall and taller
            page.viewport_lines[name] = [f"mercator_min_viewport = {{ x = 0 y = {page.place[name][2]} }}"]
    elif top:
        # Resolve the element's anchor against EU4's own window, then place it upper-left in Mercator's page.
        wx, wy = (root or element.parent).absolute()
        ax, ay = element.absolute()
        pos = (ax - wx + DX, ay - wy + DY)
        orientation = "UPPER_LEFT"
    lines.append(f'name = "{page.key}_{out_name}"' if name else 'name = ""')
    lines.append(f"position = {{ x = {int(pos[0])} y = {int(pos[1])} }}")
    if orientation != "UPPER_LEFT": lines.append(f'orientation = "{orientation}"')
    lower = kind.lower()
    if lower in ("windowtype", "containerwindowtype"):
        size = p.get("size")
        out.append(f"{indent}containerWindowType = {{")
        for l in lines: out.append(f"{indent}\t{l}")
        if size: out.append(f"{indent}\tsize = {{ x = {int(size[0])} y = {int(size[1])} }}")
        for child in element.children:
            if child.kind and child.kind.endswith("Type"): emit(page, child, loc, indent + "\t", out, False)
        out.append(f"{indent}}}")
        return
    if lower == "icontype":
        sprite = p.get("spriteType") or p.get("quadTextureSprite")
        if not sprite: return
        lines.append(f'spriteType = "{sprite}"' if "spriteType" in p else f'quadTextureSprite = "{sprite}"')
        scaled(p, sprite, lines)
        if name in page.set_frames: lines.append(f"frame = {page.set_frames[name]}")
        elif "frame" in p: lines.append(f'frame = {p["frame"]}')
        if name in page.frames: lines.append(f'mercator_frame_binding = "{page.frames[name]}"')
        if name in page.tooltip: lines.append(f'mercator_tooltip = "{page.tooltip[name]}"')
        kind_out = "iconType"
    elif lower == "guibuttontype" and (name in page.frames or name in page.as_icon):
        # A button the page only shows (a leader banner or type icon): drawn as an icon with its data frame.
        sprite = p.get("quadTextureSprite") or p.get("spriteType")
        lines.append(f'spriteType = "{sprite}"')
        scaled(p, sprite, lines)
        if name in page.frames: lines.append(f'mercator_frame_binding = "{page.frames[name]}"')
        if name in page.tooltip: lines.append(f'mercator_tooltip = "{page.tooltip[name]}"')
        kind_out = "iconType"
    elif lower in ("guibuttontype", "checkboxtype"):
        sprite = p.get("quadTextureSprite") or p.get("spriteType")
        if sprite: lines.append(f'quadTextureSprite = "{sprite}"')
        label = p.get("buttonText")
        if label:
            lines.append(f'buttonText = "{clean(loc.get(label, label))}"')
            if "buttonFont" in p: lines.append(f'font = "{p["buttonFont"]}"')
        if name in page.bind:
            lines.append(f'mercator_binding = "{page.bind[name]}"')
            lines.append('font = "vic_18"')
            lines.append('format = "center"')
        # A bound button shows data as EU4 draws it (not dimmed); it has no action, so it does nothing.
        if name not in page.bind: lines.append('mercator_enabled_when = "simulation_available"')
        tip = page.tooltip.get(name) or f"{clean(loc.get(label, label)) if label else name.replace('_', ' ').capitalize()}: not simulated yet."
        lines.append(f'mercator_tooltip = "{tip}"')
        kind_out = "guiButtonType"
    elif lower in ("instanttextboxtype", "textboxtype"):
        width = p.get("maxWidth") or (p.get("size") or (100, 20))[0]
        if name in page.sizes: width = page.sizes[name][0]
        # maxHeight limits lines in EU4 rather than clipping, so the box is at least one line of its font tall.
        font_px = int(re.search(r"(\d+)", p.get("font", "vic_18")).group(1)) if re.search(r"\d+", p.get("font", "vic_18")) else 18
        height = max(float(p.get("maxHeight") or 0), font_px + 4)
        if name in page.sizes: height = page.sizes[name][1]
        lines.append(f"size = {{ x = {int(float(width))} y = {int(float(height))} }}")
        if "font" in p: lines.append(f'font = "{p["font"]}"')
        if "format" in p: lines.append(f'format = "{p["format"]}"')
        if name in page.wrap: lines.append('mercator_style = "body"')
        key = p.get("text", "")
        if name in page.bind:
            lines.append(f'mercator_binding = "{page.bind[name]}"')
            if name in page.colours: lines.append(f'mercator_color = "{page.colours[name]}"')
        elif name in page.literal:
            lines.append(f'text = "{page.literal[name]}"')
        elif key in loc and "$" not in loc[key]:
            lines.append(f'text = "{clean(loc[key])}"')
        else:
            lines.append('text = "-"')
            lines.append(f'mercator_color = "{UNSIM}"')
            page.tooltip.setdefault(name, "Not simulated yet.")
        if name in page.tooltip: lines.append(f'mercator_tooltip = "{page.tooltip[name]}"')
        kind_out = "instantTextBoxType"
    elif lower == "listboxtype":
        size = p.get("size") or (100, 100)
        lines.append(f"size = {{ x = {int(size[0])} y = {int(size[1])} }}")
        lines.append('clipping = "yes"')
        if name in page.rows:
            out.append(f"{indent}containerWindowType = {{")
            for l in lines: out.append(f"{indent}	{l}")
            emit_rows(page, name, page.rows[name], indent + "	", out)
            out.append(f"{indent}}}")
            return
        if name in page.templates:
            emit_template(page, name, page.templates[name], loc, indent, out, lines)
            return
        if name in page.stack:
            # A list the game fills with a fixed sequence of row windows: each row becomes a container at the
            # list's position plus the heights of the rows above it.
            y = pos[1]
            for row_window, scope in page.stack[name]:
                row = audit.find(page.tree, row_window)
                size = row.props.get("size")
                out.append(f"{indent}containerWindowType = {{")
                out.append(f'{indent}	name = "{page.key}_{scope}"')
                out.append(f"{indent}	position = {{ x = {int(pos[0])} y = {int(y)} }}")
                out.append(f"{indent}	size = {{ x = {int(size[0])} y = {int(size[1])} }}")
                page.scope = scope
                for child in row.children:
                    if child.kind and child.kind.endswith("Type"): emit(page, child, loc, indent + chr(9), out, False)
                page.scope = None
                out.append(f"{indent}}}")
                y += size[1]
            return
        repeat = page.lists.get(name)
        out.append(f"{indent}listBoxType = {{")
        for l in lines: out.append(f"{indent}\t{l}")
        if repeat:
            out.append(f'{indent}\tmercator_repeat = "{repeat[0]}"')
            for l in repeat[1]: out.append(f"{indent}\t{l}")
        out.append(f"{indent}}}")
        return
    else:
        return  # scrollbars, edit boxes, overlapping boxes: no Mercator counterpart
    lines += page.viewport_lines.get(name, [])
    out.append(f"{indent}{kind_out} = {{")
    for l in lines: out.append(f"{indent}\t{l}")
    out.append(f"{indent}}}")


# countryeconomyview_listitem (200x17): name (-2,-1) w200 left, value2 (94,-1) w100 centre vic_18_grey,
# value (170,-1) w54 right. countryeconomyview_listitem_slider (16 high) holds a 220x16 scrollbar at (3,3):
# 18x18 GFX_scroll_left / GFX_scroll_right at its ends, the 16x16 GFX_scroll_drager_blue between them.
ROW, SLIDER_ROW = 17, 16


def emit_rows(page, listbox, rows, indent, out):
    y = 0
    for index, (label, share, slider) in enumerate(rows):
        base = f"{page.key}_{listbox}_{index}"
        def text(suffix, x, width, fmt, value, font="vic_18", colour=None, tip=None):
            out.append(f"{indent}instantTextBoxType = {{")
            out.append(f'{indent}	name = "{base}_{suffix}"')
            out.append(f"{indent}	position = {{ x = {x} y = {y - 1} }}")
            out.append(f"{indent}	size = {{ x = {width} y = 20 }}")
            out.append(f'{indent}	font = "{font}"')
            out.append(f'{indent}	format = "{fmt}"')
            out.append(f'{indent}	text = "{value}"')
            if colour: out.append(f'{indent}	mercator_color = "{colour}"')
            if tip: out.append(f'{indent}	mercator_tooltip = "{tip}"')
            out.append(f"{indent}}}")
        text("name", -2, 200, "left", label)
        if share: text("share", 94, 100, "centre", "-", "vic_18_grey", UNSIM, f"{label} share: not simulated yet.")
        text("value", 170, 54, "right", "-", "vic_18", UNSIM, f"{label}: not simulated yet.")
        y += ROW
        if slider is not None:
            def icon(suffix, sprite, x, dy, size=None):
                out.append(f"{indent}iconType = {{")
                out.append(f'{indent}	name = "{base}_{suffix}"')
                out.append(f"{indent}	position = {{ x = {x} y = {y + dy} }}")
                if size: out.append(f"{indent}	size = {{ x = {size[0]} y = {size[1]} }}")
                out.append(f'{indent}	spriteType = "{sprite}"')
                out.append(f'{indent}	mercator_tooltip = "{label}: the start-date setting; spending is not simulated yet."')
                out.append(f"{indent}}}")
            icon("track", "yearslider_background", 3, 0, (220, 16))
            icon("down", "GFX_scroll_left", 3, -1)
            icon("up", "GFX_scroll_right", 3 + 220 - 18, -1)
            icon("drager", "GFX_scroll_drager_blue", 3 + 18 + round(slider * (220 - 36 - 16)), 0)
            y += SLIDER_ROW


def emit_template(page, name, template, loc, indent, out, lines):
    # A repeat list whose row is EU4's own row window: each row element keeps its EU4 position and look, and the
    # mapped ones bind to the row's start-date fields. Unmapped row texts and buttons are left out (they would
    # repeat a placeholder on every row).
    repeat, row_window, binds, size, keep = template
    lines = [l for l in lines if not l.startswith("size")] + [f"size = {{ x = {size[0]} y = {size[1]} }}"]
    out.append(f"{indent}listBoxType = {{")
    for l in lines: out.append(f"{indent}\t{l}")
    out.append(f'{indent}\tmercator_repeat = "{repeat}"')
    row = audit.find(page.tree, row_window)
    rsize = row.props.get("size")
    out.append(f"{indent}\tcontainerWindowType = {{")
    out.append(f'{indent}\t\tname = "{page.key}_{name}_row"')
    out.append(f"{indent}\t\tposition = {{ x = 0 y = 0 }}")
    out.append(f"{indent}\t\tsize = {{ x = {int(rsize[0])} y = {int(rsize[1])} }}")
    saved = page.bind
    page.bind = {**saved, **binds}
    for child in row.children:
        if not (child.kind and child.kind.endswith("Type")): continue
        if child.name not in binds and child.name not in keep: continue
        emit(page, child, loc, indent + "\t\t", out, False)
    page.bind = saved
    out.append(f"{indent}\t}}")
    out.append(f"{indent}}}")


def build(eu4, page, loc):
    tree, _ = audit.parse(eu4 / "interface" / page.eu4_file, "latin-1")
    page.tree = tree
    window = audit.find(tree, page.window)
    if window is None: raise SystemExit(f"{page.window} not found")
    out = []
    for child in window.children:
        if not (child.kind and child.kind.endswith("Type")): continue
        if child.name in page.flatten:
            for inner in child.children:
                if inner.kind and inner.kind.endswith("Type"): emit(page, inner, loc, "\t\t\t\t", out, True, window)
        else:
            emit(page, child, loc, "\t\t\t\t", out, True)
    return out


def install(page, body):
    text = MERCATOR.read_text(encoding="utf-8")
    container = f"country_{page.key}"
    at = text.index(f'name = "{container}"')
    start = text.rindex("containerWindowType = {", 0, at)
    depth, i = 0, text.index("{", start)
    while True:
        if text[i] == "{": depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0: break
        i += 1
    head = text[start:text.index(f'mercator_when = "page_{page.key}"', start)]
    head += f'mercator_when = "page_{page.key}"\n'
    indent = text[text.rindex("\n", 0, start) + 1:start]
    block = head + "\n".join(body) + "\n" + indent + "}"
    MERCATOR.write_text(text[:start] + block + text[i + 1:], encoding="utf-8")


MILITARY_TIP = "Not simulated yet: EU4 derives this from technology, ideas and modifiers during play."

PAGES = {
    "economy": Page("economy", "countryeconomyview.gui", "countryeconomyview",
        skip={"countryeconomyview_repayloan", "inflation_linechart", "inflation_dev_icon"},
        bind={"development_base": "nation_development"},
        # The rows and their order as EU4 1.37 shows them (captured from the running game, France, Economy tab).
        # (label, has a share column, slider start position 0..1 or None). New games start with every
        # maintenance slider at full and corruption spending at nothing.
        rows={"incomes_listbox": [("Taxation", True, None), ("Production", True, None), ("Trade", True, None),
                                  ("Gold", False, None), ("Tariffs", True, None), ("Vassals", True, None),
                                  ("Harbor Fees", False, None), ("Subsidies", False, None),
                                  ("Spoils of War", False, None), ("War Reparations", False, None),
                                  ("Condottieri", False, None)],
              "expenses_listbox": [("Advisors", False, None), ("State Maintenance", False, None),
                                   ("Interest", False, None), ("Diplomatic Expenses", False, None),
                                   ("Fort Maintenance", False, None), ("Colonial Maintenance", False, 1.0),
                                   ("Missionaries Maintenance", False, 1.0), ("Root Out Corruption", False, 0.0),
                                   ("Army Maintenance", False, 1.0), ("Fleet Maintenance", False, 1.0)]},
        tooltip={"development_base": "Total development at the start date.",
                 "inflation_info": "Inflation: not simulated yet.", "war_exhaustion": "War exhaustion: not simulated yet.",
                 "incomes_total": "Monthly income: not simulated yet.", "expenses_total": "Monthly expenses: not simulated yet.",
                 "balance": "Monthly balance: not simulated yet."}),
    "military": Page("military", "countrymilitaryview.gui", "countrymilitaryview",
        skip={"CoCbackground", "army_professionalism", "naval_doctrine_button"},
        flatten={"leaderlist_window"},
        bind={"unit_types_label": "nation_unit_tech", "mothball_label": "nation_forts_active",
              "infantry_type_button": "nation_unit_infantry", "cavalry_type_button": "nation_unit_cavalry",
              "artillery_type_button": "nation_unit_artillery", "ship1_type_label": "nation_unit_heavy_ship",
              "ship2_type_label": "nation_unit_light_ship", "ship3_type_label": "nation_unit_galley",
              "ship4_type_label": "nation_unit_transport"},
        tooltip={"mothball_label": "Forts at the start date; every fort starts active.",
                 "infantry_type_button": "The newest infantry the country's unit type has unlocked. Changing units is not simulated yet.",
                 "cavalry_type_button": "The newest cavalry the country's unit type has unlocked. Changing units is not simulated yet.",
                 "artillery_type_button": "The newest artillery unlocked. Changing units is not simulated yet.",
                 "ship1_type_label": "The newest heavy ship unlocked at the start technology level.",
                 "ship2_type_label": "The newest light ship unlocked at the start technology level.",
                 "ship3_type_label": "The newest galley unlocked at the start technology level.",
                 "ship4_type_label": "The newest transport unlocked at the start technology level.",
                 "button_recruit_general": "Recruit a general: not simulated yet.",
                 "button_recruit_conquistador": "Recruit a conquistador: not simulated yet.",
                 "button_recruit_admiral": "Recruit an admiral: not simulated yet.",
                 "button_recruit_explorer": "Recruit an explorer: not simulated yet.",
                 "button_makerulergeneral": "Make the ruler a general: not simulated yet.",
                 "button_makeheirgeneral": "Make the heir a general: not simulated yet.",
                 "mothball_all": "Mothball all forts: not simulated yet.",
                 "activate_all": "Activate all forts: not simulated yet.",
                 "automatic_full_maintenance_checkbox": "Automatically raise maintenance during war: not simulated yet.",
                 "unit_types_label": "The country's technology group at the start date."},
        # Positions EU4 sets in code, measured from the running game (window origin calibrated on the leader
        # list's name text). The recruit and convert-to-general buttons are hidden in that state.
        # Measured at 3440x1440 (EU4's "huge" layout, screen height >= 1048): sprite centres minus half the
        # texture, so transparent margins don't shift them. The recruit row sits on the huge background's
        # bottom edge, so it is only placed there; the fort controls follow the stats above them.
        place={"mothball_all": (11, 509), "activate_all": (58, 509), "mothball_icon": (115, 511),
               "automatic_full_maintenance_checkbox": (12, 558), "automatic_full_maintenance_label": (36, 564),
               "button_recruit_general": (208, 828, 1048), "button_recruit_conquistador": (260, 828, 1048),
               "button_recruit_admiral": (312, 828, 1048), "button_recruit_explorer": (364, 828, 1048),
               "button_makerulergeneral": (416, 828, 1048), "button_makeheirgeneral": (468, 828, 1048)},
        set_frames={"unit_type_infantry": 1, "unit_type_cavalry": 2, "unit_type_artillery": 3,
                    "unit_type_bigship": 4, "unit_type_smallship": 5, "unit_type_galley": 6, "unit_type_transport": 7},
        sizes={"automatic_full_maintenance_label": (150, 40), "mothball_label": (45, 22)},
        wrap={"automatic_full_maintenance_label"},
        colours={"mothball_label": "142 201 96"},
        frames={"leader_types": "row_leader_type", "leader_fire": "row_leader_fire",
                "leader_shock": "row_leader_shock", "leader_maneuever": "row_leader_maneuver",
                "leader_siege": "row_leader_siege"},
        as_icon={"leader_banner2", "leader_types"},
        templates={"leaderlist": ("leaders", "leader_list_entry", {"leader_name": "row_name"}, (360, 170),
                                  {"leader_banner2", "leader_types", "leader_fire", "leader_shock",
                                   "leader_maneuever", "leader_siege"})}),
    "technology": Page("technology", "countrytechnologyview.gui", "countrytechnologyview",
        skip={"countrytechnologyview_bg", "institutions_window", "power_progress", "tech_researchitems",
              "required_institutions_box", "tech_gov_monarchy_unlock", "tech_gov_monarchy", "tech_gov_monarchy_name",
              "tech_gov_republic_unlock", "tech_gov_republic", "tech_gov_republic_name", "tech_gov_tribal_unlock",
              "tech_gov_tribal", "tech_gov_tribal_name", "tech_nav_heavy_ship_unlock", "tech_nav_light_ship_unlock",
              "tech_nav_galley_unlock", "tech_nav_transport_unlock", "tech_unit_infantry_unlock",
              "tech_unit_cavalry_unlock", "tech_unit_artillery_unlock"},
        # EU4 fills `tables` with its three row windows in this order (countrytechnologyview_table_*_tech).
        stack={"tables": [("countrytechnologyview_table_adm_tech", "adm"), ("countrytechnologyview_table_dip_tech", "dip"),
                          ("countrytechnologyview_table_mil_tech", "mil")]},
        # The research box is drawn as EU4 shows it (not dimmed); research itself is not simulated.
        as_icon={"adm.tech_research", "dip.tech_research", "mil.tech_research"},
        bind={'adm.tech_allowed_idea_groups_value': 'tech_allowed_idea_groups', 'adm.tech_production_efficiency_value': 'tech_production_efficiency', 'adm.tech_administrative_efficiency_value': 'tech_administrative_efficiency', 'adm.tech_development_cost_modifier_value': 'tech_development_cost_modifier', 'adm.tech_governing_capacity_value': 'tech_governing_capacity', 'dip.tech_accepted_cultures_value': 'tech_num_accepted_cultures', 'dip.tech_engagement_value': 'tech_naval_engagement_width', 'dip.tech_naval_morale_value': 'tech_naval_morale', 'dip.tech_maintenance_value': 'tech_naval_maintenance', 'dip.tech_trade_efficiency_value': 'tech_trade_efficiency', 'dip.tech_trade_range_value': 'tech_trade_range', 'dip.tech_range_value': 'tech_range', 'dip.tech_colonial_growth_value': 'tech_global_colonial_growth', 'mil.tech_inf_fire_value': 'tech_infantry_fire', 'mil.tech_inf_shock_value': 'tech_infantry_shock', 'mil.tech_cav_fire_value': 'tech_cavalry_fire', 'mil.tech_cav_shock_value': 'tech_cavalry_shock', 'mil.tech_art_fire_value': 'tech_artillery_fire', 'mil.tech_art_shock_value': 'tech_artillery_shock', 'mil.tech_land_morale_value': 'tech_land_morale', 'mil.tech_supply_limit_value': 'tech_supply_limit', 'mil.tech_military_tactics_value': 'tech_military_tactics', 'mil.tech_combatwidth_value': 'tech_combat_width', 'mil.tech_maneuver_value': 'tech_maneuver_value', 'adm.current_tech_level': 'tech_adm_level', 'adm.tech_research_name': 'tech_adm_research', 'dip.current_tech_level': 'tech_dip_level', 'dip.tech_research_name': 'tech_dip_research', 'mil.current_tech_level': 'tech_mil_level', 'mil.tech_research_name': 'tech_mil_research', 'dip.tech_nav_heavy_ship_name': 'nation_unit_heavy_ship', 'dip.tech_nav_light_ship_name': 'nation_unit_light_ship', 'dip.tech_nav_galley_name': 'nation_unit_galley', 'dip.tech_nav_transport_name': 'nation_unit_transport', 'mil.tech_unit_infantry_name': 'nation_unit_infantry', 'mil.tech_unit_cavalry_name': 'nation_unit_cavalry', 'mil.tech_unit_artillery_name': 'nation_unit_artillery'},
        colours={'dip.tech_naval_morale_value': '142 201 96', 'mil.tech_land_morale_value': '142 201 96', 'dip.tech_maintenance_value': '214 75 66'},
        tooltip={**{'adm.tech_allowed_idea_groups_value': "Idea groups allowed: {tech_allowed_idea_groups}: what common/technologies adds up to level {tech_adm_level}, as EU4's technology view shows it.", 'adm.tech_production_efficiency_value': "Production efficiency: {tech_production_efficiency}: what common/technologies adds up to level {tech_adm_level}, as EU4's technology view shows it.", 'adm.tech_administrative_efficiency_value': "Administrative efficiency: {tech_administrative_efficiency}: what common/technologies adds up to level {tech_adm_level}, as EU4's technology view shows it.", 'adm.tech_development_cost_modifier_value': "Development cost: {tech_development_cost_modifier}: what common/technologies adds up to level {tech_adm_level}, as EU4's technology view shows it.", 'adm.tech_governing_capacity_value': "Governing capacity: {tech_governing_capacity}: what common/technologies adds up to level {tech_adm_level}, as EU4's technology view shows it.", 'dip.tech_accepted_cultures_value': "Accepted cultures: {tech_num_accepted_cultures}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_engagement_value': "Naval engagement width: {tech_naval_engagement_width}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_naval_morale_value': "Naval morale: {tech_naval_morale}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_maintenance_value': "Naval maintenance: {tech_naval_maintenance}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_trade_efficiency_value': "Trade efficiency: {tech_trade_efficiency}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_trade_range_value': "Trade range: {tech_trade_range}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_range_value': "Colonial range: {tech_range}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'dip.tech_colonial_growth_value': "Colonial growth: {tech_global_colonial_growth}: what common/technologies adds up to level {tech_dip_level}, as EU4's technology view shows it.", 'mil.tech_inf_fire_value': "Infantry fire: {tech_infantry_fire}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_inf_shock_value': "Infantry shock: {tech_infantry_shock}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_cav_fire_value': "Cavalry fire: {tech_cavalry_fire}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_cav_shock_value': "Cavalry shock: {tech_cavalry_shock}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_art_fire_value': "Artillery fire: {tech_artillery_fire}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_art_shock_value': "Artillery shock: {tech_artillery_shock}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_land_morale_value': "Land morale: {tech_land_morale}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_supply_limit_value': "Supply limit: {tech_supply_limit}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_military_tactics_value': 'Military tactics: {tech_military_tactics}: the engine base of 0.5 plus the common/technologies bonuses up to level {tech_mil_level}. Other modifiers are not simulated yet.', 'mil.tech_combatwidth_value': "Combat width: {tech_combat_width}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'mil.tech_maneuver_value': "Maneuver: {tech_maneuver_value}: what common/technologies adds up to level {tech_mil_level}, as EU4's technology view shows it.", 'adm.current_tech_level': 'Administrative technology level {tech_adm_level}: the start level of the technology group ({nation_technology_group}).', 'adm.tech_research_name': 'Next: {tech_adm_next} (from {tech_adm_next_year}). Research needs monarch power, which is not simulated yet.', 'adm.time_value': 'Ahead-of-time cost: not simulated yet.', 'dip.current_tech_level': 'Diplomatic technology level {tech_dip_level}: the start level of the technology group ({nation_technology_group}).', 'dip.tech_research_name': 'Next: {tech_dip_next} (from {tech_dip_next_year}). Research needs monarch power, which is not simulated yet.', 'dip.time_value': 'Ahead-of-time cost: not simulated yet.', 'mil.current_tech_level': 'Military technology level {tech_mil_level}: the start level of the technology group ({nation_technology_group}).', 'mil.tech_research_name': 'Next: {tech_mil_next} (from {tech_mil_next_year}). Research needs monarch power, which is not simulated yet.', 'mil.time_value': 'Ahead-of-time cost: not simulated yet.', 'dip.tech_nav_heavy_ship_name': 'The newest unit of this kind unlocked at the start technology level.', 'dip.tech_nav_light_ship_name': 'The newest unit of this kind unlocked at the start technology level.', 'dip.tech_nav_galley_name': 'The newest unit of this kind unlocked at the start technology level.', 'dip.tech_nav_transport_name': 'The newest unit of this kind unlocked at the start technology level.', 'mil.tech_unit_infantry_name': "The newest unit of this kind the country's unit type has unlocked at the start technology level.", 'mil.tech_unit_cavalry_name': "The newest unit of this kind the country's unit type has unlocked at the start technology level.", 'mil.tech_unit_artillery_name': "The newest unit of this kind the country's unit type has unlocked at the start technology level."},
                 "show_institutions": "Institutions: spread and embracement are not simulated yet.",
                 "innovativeness_text": "Innovativeness: not simulated yet.",
                 "adm.tech_research": "Research needs monarch power, which is not simulated yet.",
                 "dip.tech_research": "Research needs monarch power, which is not simulated yet.",
                 "mil.tech_research": "Research needs monarch power, which is not simulated yet."}),
}


def main():
    global EU4
    eu4 = EU4 = Path(sys.argv[1])
    load_sprites(eu4)
    loc = load_localisation(eu4)
    for key in sys.argv[2:]:
        page = PAGES[key]
        install(page, build(eu4, page, loc))
        print(f"rebuilt {key}")


if __name__ == "__main__":
    main()
