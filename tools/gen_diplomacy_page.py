"""Generate the campaign diplomacy page at EU4's countrydiplomacyview.gui positions (+7, +10 into Mercator's page)."""
import re, sys
P = "assets/eu4-preview/campaign.gui"
DX, DY = 7, 10
T = "\t\t\t\t"
def at(x, y): return f"position = {{ x = {x + DX} y = {y + DY} }}"
out = []
def add(kind, name, lines):
    out.append(f"{T}{kind} = {{\n{T}\tname = \"{name}\"\n" + "".join(f"{T}\t{l}\n" for l in lines) + f"{T}}}\n")
def icon(name, x, y, sprite, tooltip=None, extra=()):
    lines = [at(x, y), f'spriteType = "{sprite}"'] + list(extra)
    if tooltip: lines.append(f'mercator_tooltip = "{tooltip}"')
    add("iconType", name, lines)
def text(name, x, y, w, h=20, binding=None, literal=None, fmt="left", font="vic_18", color=None, extra=()):
    lines = [at(x, y), f"size = {{ x = {w} y = {h} }}", f'font = "{font}"', f'format = "{fmt}"']
    if binding: lines.append(f'mercator_binding = "{binding}"')
    if literal is not None: lines.append(f'text = "{literal}"')
    if color: lines.append(f'mercator_color = "{color}"')
    lines += list(extra)
    add("instantTextBoxType", name, lines)
UNSIM = "150 140 120"
# Header
add("iconType", "diplomacy_shield", [at(-6, 124), "size = { x = 64 y = 64 }", 'mercator_country_binding = "diplomacy_tag"',
    'mercator_style = "shield"', 'mercator_tooltip = "{nation_name}"'])
add("iconType", "diplomacy_religion", [at(74, 125), "size = { x = 32 y = 32 }", 'spriteType = "GFX_icon_religion"', 'mercator_style = "contain"',
    'mercator_frame_binding = "nation_religion_icon"', 'mercator_when = "nation_religion_icon"', 'mercator_tooltip = "State religion: {nation_religion}"'])
text("diplomacy_nation", 132, 123, 200, 26, "nation_name", font="vic_22", extra=['mercator_shadow = "yes"'])
text("diplomacy_rank", 132, 145, 170, 20, "diplomacy_rank")
add("iconType", "diplomacy_rank_icon", [at(285, 128), 'spriteType = "GFX_government_rank_strip"', 'mercator_frame_binding = "diplomacy_rank_frame"',
    'mercator_tooltip = "Government rank: {diplomacy_rank}"'])
text("diplomacy_ruler", 95, 173, 190, 20, "diplomacy_ruler")
for i, (axis, sprite) in enumerate((("adm", "administrative"), ("dip", "diplomatic"), ("mil", "military"))):
    icon(f"diplomacy_skill_icon_{i}", 75 + 50 * i, 192, f"GFX_icon_powers_{sprite}")
    text(f"diplomacy_skill_{i}", 90 + 50 * i, 197, 32, 20, f"diplomacy_ruler_{axis}", fmt="centre", color="142 201 96")
text("diplomacy_heir_label", 17, 243, 60, 20, literal="Heir")
text("diplomacy_heir", 32, 257, 200, 20, "diplomacy_heir")
# Opinion and reputation: simulated. EU4's num_relations, reputation and improve_relation icons and values.
for name, sprite, (ix, iy), (vx, vy), w, fmt, tip in (
        ("opinion", "GFX_diplomacy_action_relation_tooltip", (282, 168), (305, 168), 44, "center", "Opinion: not simulated yet."),
        ("reputation", "GFX_diplomatic_reputation_icon", (282, 184), (305, 186), 44, "center", "Diplomatic reputation: not simulated yet."),
        ("improve", "GFX_improve_relation_modifier", (277, 198), (285, 204), 64, "right", "Improve relations: not simulated yet.")):
    icon(f"diplomacy_{name}_icon", ix, iy, sprite, tip, ['mercator_enabled_when = "simulation_available"'])
    text(f"diplomacy_{name}_value", vx, vy, w, 20, literal="-", fmt=fmt, color=UNSIM)
# Stats grid: (name, icon sprite, icon pos, value pos, value width, binding or literal, tooltip)
grid = [
    ("cultures", "GFX_monarch_cultures_icon", (362, 126), (382, 130), 30, ("diplomacy_cultures", None), "Accepted cultures, the primary included."),
    ("stability", "GFX_icon_stability", (422, 128), (444, 130), 30, (None, "-"), "Stability: not simulated yet."),
    ("adm_tech", "GFX_icon_powers_administrative_tech", (482, 130), (504, 130), 30, ("diplomacy_technology", None), "Administrative technology at the start date."),
    ("policies", "GFX_policies_icon", (362, 163), (382, 160), 30, (None, "0"), "Policies: none are enacted at the start date."),
    ("prestige", "GFX_icon_prestige", (421, 158), (439, 160), 35, (None, "-"), "Prestige: not simulated yet."),
    ("dip_tech", "GFX_icon_powers_diplomatic_tech", (482, 160), (504, 160), 30, ("diplomacy_technology", None), "Diplomatic technology at the start date."),
    ("spies", "GFX_diplomacy_spy_icon", (360, 188), (372, 190), 44, (None, "0"), "Spy networks: none at the start date."),
    ("ideas", "GFX_icon_ideas", (421, 190), (444, 190), 30, (None, "0"), "Idea groups: none are taken at the start date."),
    ("mil_tech", "GFX_icon_powers_military_tech", (482, 190), (504, 190), 30, ("diplomacy_technology", None), "Military technology at the start date."),
    ("revanchism", "GFX_revanchism_icon", (363, 222), (372, 220), 44, (None, "0%"), "Revanchism: none at the start date."),
    ("score", "GFX_icon_score", (422, 222), (430, 220), 44, (None, "-"), "Great power score: not simulated yet."),
    ("corruption", "GFX_icon_corruption_small", (483, 219), (489, 220), 44, (None, "0"), "Corruption: none at the start date."),
    ("land_forcelimit", "GFX_land_forcelimit_icon", (363, 260), (380, 259), 36, (None, "-"), "Land force limit: not simulated yet."),
    ("naval_forcelimit", "GFX_naval_forcelimit_icon", (423, 260), (430, 259), 44, (None, "-"), "Naval force limit: not simulated yet."),
    ("manpower", "GFX_icon_manpower", (482, 259), (489, 259), 44, (None, "-"), "Manpower: not simulated yet."),
]
for name, sprite, (ix, iy), (vx, vy), w, (binding, literal), tip in grid:
    icon(f"diplomacy_{name}_icon", ix, iy, sprite, tip)
    text(f"diplomacy_{name}_value", vx, vy, w, 20, binding, literal, fmt="right", color=UNSIM if literal == "-" else None)
# Enemies and rivals
# EU4 leaves the enemies and rivals boxes empty when there are none.
text("diplomacy_enemies_label", 40, 312, 64, 20, literal="Enemies:")
for i in range(6):
    add("iconType", f"diplomacy_enemy_{i + 1}", [at(100 + 28 * i, 305), "size = { x = 26 y = 30 }",
        f'mercator_country_binding = "diplomacy_enemy_{i + 1}"', 'mercator_style = "shield"'])
text("diplomacy_rivals_label", 40, 346, 64, 20, literal="Rivals:",
     extra=['mercator_tooltip = "Rivals are chosen in play; none are chosen at the start date."'])
# Relations list: EU4's rows, icon then shields
rows = [f"{T}listBoxType = {{\n{T}\tname = \"diplomacy_relations\"\n{T}\t{at(35, 385)}\n{T}\tsize = {{ x = 243 y = 190 }}\n"
        f"{T}\tmercator_repeat = \"diplomacy_rows\"\n{T}\tclipping = \"yes\"\n"
        f"{T}\tcontainerWindowType = {{\n{T}\t\tname = \"diplomacy_relations_row\"\n{T}\t\tposition = {{ x = 0 y = 0 }}\n{T}\t\tsize = {{ x = 243 y = 38 }}\n"
        f"{T}\t\ticonType = {{\n{T}\t\t\tname = \"diplomacy_relations_row_icon\"\n{T}\t\t\tposition = {{ x = 0 y = 2 }}\n"
        f"{T}\t\t\tsize = {{ x = 30 y = 30 }}\n{T}\t\t\tmercator_style = \"contain\"\n"
        f"{T}\t\t\tmercator_sprite_binding = \"row_sprite\"\n{T}\t\t\tmercator_tooltip = \"{{row_label}}\"\n{T}\t\t}}\n"]
for k in range(7):
    rows.append(f"{T}\t\ticonType = {{\n{T}\t\t\tname = \"diplomacy_relations_row_flag_{k + 1}\"\n{T}\t\t\tposition = {{ x = {32 + 28 * k} y = 3 }}\n"
                f"{T}\t\t\tsize = {{ x = 26 y = 30 }}\n{T}\t\t\tmercator_country_binding = \"row_flag_{k + 1}\"\n{T}\t\t\tmercator_style = \"shield\"\n{T}\t\t}}\n")
rows.append(f"{T}\t}}\n{T}}}\n")
out.append("".join(rows))
# Right column: view buttons, then the action list
for i, (name, sprite, tip) in enumerate((("actions", "GFX_diplomatic_actions_button", "Diplomatic actions"),
        ("opinions", "GFX_diplomatic_opinions_button", "Opinions: not simulated yet."),
        ("feedback", "GFX_diplomatic_feedback_button", "Diplomatic feedback: not simulated yet."))):
    add("guiButtonType", f"diplomacy_show_{name}", [at(360 + 40 * i, 297), f'quadTextureSprite = "{sprite}"',
        'mercator_enabled_when = "simulation_available"' if i else 'mercator_style = "button"', f'mercator_tooltip = "{tip}"'])
# The action list: Declare War, then EU4's eight categories; a category opens to list its actions beneath it.
NL, TAB = chr(10), chr(9)
R = T + TAB * 2
def row_element(kind, name, lines):
    body = [f"{R}{kind} = {{", f'{R}{TAB}name = "{name}"'] + [R + TAB + l for l in lines] + [R + "}"]
    return NL.join(body) + NL
template = "".join([
    row_element("guiButtonType", "diplomacy_action_declare", ['position = { x = 4 y = 0 }', 'size = { x = 196 y = 22 }', 'quadTextureSprite = "GFX_list_button"',
        'font = "vic_18"', 'format = "center"', 'mercator_binding = "row_label"', 'mercator_when = "row_heading&!row_category"',
        'mercator_enabled_when = "simulation_available"', 'mercator_tooltip = "Declare War: war is not simulated yet."']),
    row_element("guiButtonType", "diplomacy_action_category", ['position = { x = 4 y = 0 }', 'size = { x = 196 y = 22 }', 'quadTextureSprite = "GFX_list_button"',
        'font = "vic_18"', 'format = "center"', 'mercator_binding = "row_label"', 'mercator_when = "row_category"',
        'mercator_action = "diplomacy_category"', 'mercator_argument = "row"', 'mercator_tooltip = "{row_label}: show or hide its actions."']),
    row_element("iconType", "diplomacy_action_expand", ['position = { x = 14 y = 6 }', 'spriteType = "GFX_diplo_expand_contract"',
        'mercator_frame_binding = "row_expand"', 'mercator_when = "row_category"']),
    row_element("iconType", "diplomacy_action_icon", ['position = { x = 177 y = 1 }', 'size = { x = 22 y = 20 }', 'mercator_style = "contain"',
        'mercator_sprite_binding = "row_icon"', 'mercator_when = "row_heading"']),
    row_element("guiButtonType", "diplomacy_action_entry", ['position = { x = 18 y = 0 }', 'size = { x = 182 y = 22 }', 'quadTextureSprite = "GFX_diploaction_sub_buttons"',
        'font = "vic_18"', 'format = "center"', 'mercator_binding = "row_label"', 'mercator_when = "row_entry"',
        'mercator_enabled_when = "simulation_available"', 'mercator_tooltip = "{row_label}: diplomacy is not simulated yet."']),
])
list_lines = [f"{T}listBoxType = {{", f'{T}{TAB}name = "diplomacy_actions"', f"{T}{TAB}{at(300, 338)}",
    f"{T}{TAB}size = {{ x = 220 y = 216 }}", f'{T}{TAB}mercator_repeat = "diplomacy_actions"', f'{T}{TAB}clipping = "yes"',
    f'{T}{TAB}mercator_when = "diplomacy_foreign"', f"{T}{TAB}containerWindowType = {{", f'{T}{TAB*2}name = "diplomacy_actions_row"',
    f"{T}{TAB*2}position = {{ x = 0 y = 0 }}", f"{T}{TAB*2}size = {{ x = 220 y = 23 }}"]
out.append(NL.join(list_lines) + NL + template + f"{T}{TAB}}}" + NL + f"{T}}}" + NL)
body = "".join(out)
s = open(P, encoding="utf-8").read()
a = s.index('name = "country_diplomacy"\n')
start = s.rindex("containerWindowType = {", 0, a)
d = 0; i = s.index("{", start)
while True:
    if s[i] == "{": d += 1
    elif s[i] == "}":
        d -= 1
        if d == 0: break
    i += 1
head = s[start:s.index('mercator_when = "page_diplomacy"', start) + len('mercator_when = "page_diplomacy"\n')]
indent = s[s.rindex("\n", 0, start) + 1:start]
block = head + body + indent + "}"
s = s[:start] + block + s[i + 1:]
open(P, "w", encoding="utf-8").write(s)
print("diplomacy block lines:", block.count("\n"))
