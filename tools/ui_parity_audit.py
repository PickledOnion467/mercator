"""Element-level parity audit of Mercator's campaign layout against the installed EU4 interface files.

For each Mercator window paired with its EU4 source window, both are parsed into element trees with absolute
positions (the sum of positions down the tree). The page offset is the median displacement of elements whose
sprite is unique in both windows. Every Mercator element is then matched to an EU4 element:
  - by sprite (spriteType / quadTextureSprite), nearest after the offset;
  - text boxes by font, nearest after the offset within 40 px.
Reported: position differences over 1 px, size and font differences, EU4 elements with no Mercator counterpart, and
Mercator elements with no EU4 counterpart. Repeated-row templates (inside listbox types) are audited separately
against EU4 list-item windows where a pairing is given.

usage: python tools/ui_parity_audit.py EU4_ROOT [--json out.json] [--fix]
--fix rewrites the positions of unambiguous sprite matches (unique sprite on both sides) to EU4's.
"""
import json
import re
import statistics
import sys
from pathlib import Path

MERCATOR = Path(__file__).resolve().parent.parent / "assets/eu4-preview/campaign.gui"
SPRITE_KEYS = ("spriteType", "quadTextureSprite")


class Element:
    def __init__(self, kind, parent, line):
        self.kind, self.parent, self.line = kind, parent, line
        self.props, self.children = {}, []
        self.pos_line = None

    @property
    def name(self): return self.props.get("name", "")
    @property
    def sprite(self):
        for k in SPRITE_KEYS:
            if k in self.props: return self.props[k]
        return None
    def local(self):
        # Sliding windows are measured where they show (show_position), as the player sees them.
        p = self.props.get("show_position") or self.props.get("position")
        return p if p else (0, 0)
    def orientation(self):
        for key in ("orientation", "Orientation", "ORIENTATION"):
            if key in self.props: return str(self.props[key]).upper()
        return "UPPER_LEFT"
    def absolute(self):
        # A position is measured from the corner or centre of the parent that the element's orientation names.
        if self.parent is None or self.parent.kind is None:
            return self.local()
        px, py = self.parent.absolute()
        w, h = self.parent.props.get("size") or (0, 0)
        x, y = self.local()
        o = self.orientation()
        if o in ("UPPER_RIGHT", "LOWER_RIGHT", "CENTER_RIGHT"): px += w
        elif o in ("CENTER", "CENTER_UP", "UPPER_CENTER", "CENTER_DOWN", "LOWER_CENTER"): px += w / 2
        if o in ("LOWER_LEFT", "LOWER_RIGHT", "CENTER_DOWN", "LOWER_CENTER"): py += h
        elif o in ("CENTER", "CENTER_LEFT", "CENTER_RIGHT"): py += h / 2
        return px + x, py + y
    def inside_list(self):
        node = self.parent
        while node is not None and node.kind is not None:
            if node.kind.lower() == "listboxtype": return True
            node = node.parent
        return False
    def walk(self):
        for c in self.children:
            yield c
            yield from c.walk()


def parse(path, encoding):
    text = Path(path).read_text(encoding=encoding)
    lines = text.split("\n")
    root = Element(None, None, 0)
    stack = [root]
    # Tokenise the whole file (EU4 often opens a block on the next line), comments removed, line numbers kept.
    cleaned = "\n".join(re.sub(r"#.*", "", raw) for raw in lines)
    starts = [0]
    for i, c in enumerate(cleaned):
        if c == "\n": starts.append(i + 1)
    import bisect
    pattern = r'(\w+)\s*=\s*\{\s*x\s*=\s*(-?[\d.]+)\s*y\s*=\s*(-?[\d.]+)\s*\}|(\w+)\s*=\s*\{|\}|(\w+)\s*=\s*("[^"]*"|[^\s{}]+)'
    for token in re.finditer(pattern, cleaned):
        number = bisect.bisect_right(starts, token.start())
        if True:
            if token.group(1):
                key = token.group(1)
                value = (float(token.group(2)), float(token.group(3)))
                stack[-1].props.setdefault(key, value)
                if key == "position": stack[-1].pos_line = number
            elif token.group(4):
                kind = token.group(4)
                element = Element(kind, stack[-1], number)
                stack[-1].children.append(element)
                stack.append(element)
            elif token.group(0) == "}":
                if len(stack) > 1: stack.pop()
            elif token.group(5):
                value = token.group(6).strip('"')
                stack[-1].props.setdefault(token.group(5), value)
    return root, lines


def find(root, name):
    for e in root.walk():
        if e.name == name: return e
    return None


def is_element(e):
    return e.kind and e.kind.endswith("Type") and e.kind not in ("windowType", "containerWindowType", "WindowType", "positionType")


def audit_pair(m_root, e_root, m_name, e_file, e_name, eu4_root, page_filter=None, offset=None):
    e_tree, _ = parse(eu4_root / "interface" / e_file, "latin-1")
    e_window = find(e_tree, e_name)
    m_window = find(m_root, m_name)
    if e_window is None or m_window is None:
        return {"error": f"missing window {m_name if m_window is None else e_name}"}
    def members(window, mercator):
        out = []
        for e in window.walk():
            if not is_element(e) or e.inside_list(): continue
            # Within the Mercator country window, page containers are audited on their own.
            if mercator and page_filter and page_filter(e): continue
            out.append(e)
        return out
    m_items, e_items = members(m_window, True), members(e_window, False)
    e_abs = {id(e): e.absolute() for e in e_items}
    m_abs = {id(e): e.absolute() for e in m_items}
    def by_sprite(items):
        table = {}
        for e in items:
            if e.sprite: table.setdefault(e.sprite, []).append(e)
        return table
    m_sprites, e_sprites = by_sprite(m_items), by_sprite(e_items)
    deltas = []
    for sprite, ms in m_sprites.items():
        es = e_sprites.get(sprite, [])
        if len(ms) == 1 and len(es) == 1:
            (mx, my), (ex, ey) = m_abs[id(ms[0])], e_abs[id(es[0])]
            deltas.append((mx - ex, my - ey))
    if offset is not None:
        ox, oy = offset
    elif deltas:
        ox = statistics.median(d[0] for d in deltas)
        oy = statistics.median(d[1] for d in deltas)
    else:
        ox = oy = 0.0
    matches, used = [], set()
    def nearest(m, pool):
        mx, my = m_abs[id(m)]
        best, best_d = None, None
        for e in pool:
            if id(e) in used: continue
            ex, ey = e_abs[id(e)]
            d = abs(mx - ox - ex) + abs(my - oy - ey)
            if best is None or d < best_d: best, best_d = e, d
        return best, best_d
    # Sprites first, then text by font.
    for m in m_items:
        if not m.sprite: continue
        e, d = nearest(m, e_sprites.get(m.sprite, []))
        if e is not None:
            used.add(id(e))
            unique = len(m_sprites[m.sprite]) == 1 and len(e_sprites[m.sprite]) == 1
            matches.append((m, e, d, unique))
    # Text boxes, paired best score first: a shared name token outweighs 15 px of distance; without one, only a
    # close box (12 px) in the same font matches.
    texts = [e for e in e_items if e.kind.lower() in ("instanttextboxtype", "textboxtype") and id(e) not in used]
    def tokens(name): return {t for t in name.lower().split("_") if len(t) > 2 and t not in ("label", "value", "text", "title")}
    candidates = []
    for m in m_items:
        if m.sprite or m.kind.lower() not in ("instanttextboxtype", "textboxtype"): continue
        mx, my = m_abs[id(m)]
        for e in texts:
            ex, ey = e_abs[id(e)]
            d = abs(mx - ox - ex) + abs(my - oy - ey)
            shared = len(tokens(m.name) & tokens(e.name)) + (2 if m.name == e.name else 0)
            if not shared and (d > 12 or e.props.get("font") != m.props.get("font")): continue
            if shared and d > 80: continue
            candidates.append((d - 15 * shared, d, bool(shared), m, e))
    candidates.sort(key=lambda c: c[0])
    taken_m = set()
    for score, d, named, m, e in candidates:
        if id(m) in taken_m or id(e) in used: continue
        taken_m.add(id(m)); used.add(id(e))
        matches.append((m, e, d, named))
    matched_m = {id(m) for m, *_ in matches}
    pairs_out = [(m, e, (ox, oy)) for m, e, d, unique in matches]
    report = {"mercator": m_name, "eu4": f"{e_file}:{e_name}", "offset": [ox, oy], "matched": len(matches),
              "mercator_elements": len(m_items), "eu4_elements": len(e_items), "position": [], "size": [], "font": [],
              "missing": [], "extra": [], "fixable": [], "pairs": pairs_out}
    for m, e, d, unique in matches:
        mx, my = m_abs[id(m)]
        ex, ey = e_abs[id(e)]
        dx, dy = round(mx - ox - ex, 1), round(my - oy - ey, 1)
        entry = {"mercator": m.name, "line": m.line, "eu4": e.name, "sprite": m.sprite, "dx": dx, "dy": dy}
        if abs(dx) > 1 or abs(dy) > 1:
            report["position"].append(entry)
            if unique and m.pos_line: report["fixable"].append((m, ex + ox, ey + oy))
        ms, es = m.props.get("size"), e.props.get("size")
        if ms and es and (abs(ms[0] - es[0]) > 1 or abs(ms[1] - es[1]) > 1):
            report["size"].append({"mercator": m.name, "line": m.line, "eu4": e.name, "mercator_size": ms, "eu4_size": es})
        width = e.props.get("maxWidth")
        if ms and width is not None and abs(ms[0] - float(width)) > 1:
            report["size"].append({"mercator": m.name, "line": m.line, "eu4": e.name, "mercator_size": ms, "eu4_size": ("maxWidth", width)})
        norm = lambda f: {"centre": "center"}.get(str(f).lower(), str(f).lower()) if f else "left"
        if m.kind.lower() in ("instanttextboxtype", "textboxtype") and norm(m.props.get("format")) != norm(e.props.get("format")):
            report.setdefault("format", []).append({"mercator": m.name, "line": m.line, "eu4": e.name,
                "mercator_format": m.props.get("format"), "eu4_format": e.props.get("format")})
        mf, ef = m.props.get("font"), e.props.get("font")
        if mf and ef and mf != ef:
            report["font"].append({"mercator": m.name, "line": m.line, "eu4": e.name, "mercator_font": mf, "eu4_font": ef})
    for e in e_items:
        if id(e) not in used:
            report["missing"].append({"eu4": e.name, "kind": e.kind, "sprite": e.sprite, "at": e_abs[id(e)]})
    for m in m_items:
        if id(m) not in matched_m:
            report["extra"].append({"mercator": m.name, "line": m.line, "kind": m.kind, "sprite": m.sprite})
    return report


PAIRS = [
    ("country_government", "countrygovernmentview.gui", "countrygovernmentview"),
    ("country_diplomacy", "countrydiplomacyview.gui", "countrydiplomacyview"),
    ("country_economy", "countryeconomyview.gui", "countryeconomyview"),
    ("country_military", "countrymilitaryview.gui", "countrymilitaryview"),
    ("country_technology", "countrytechnologyview.gui", "countrytechnologyview"),
    ("country_ideas", "countryideasview.gui", "countryideasview"),
    ("country_religion", "countryreligionview.gui", "countryreligionview"),
    ("country_missions", "countrymissionsview.gui", "countrymissionsview"),
    ("country_court", "countrycourtview.gui", "countrycourtview"),
    ("country_subjects", "countrysubjectsview.gui", "countrysubjectview"),
    ("country_trade", "countrytradeview.gui", "countrytradeview"),
    ("country_stability", "countrystabilityview.gui", "countrystabilityview"),
    ("country_decisions", "countrydecisionsview.gui", "countrydecisionsview"),
    ("country_estates", "countryestatesview.gui", "countryestatesview"),
    ("province_window", "provinceview.gui", "provinceview"),
    ("realm_hud", "topbar.gui", "topbar"),
    ("ledger", "ledger.gui", "ledger"),
    ("outliner", "outliner.gui", "outliner"),
]


def main():
    eu4 = Path(sys.argv[1])
    m_root, m_lines = parse(MERCATOR, "utf-8")
    page_names = {p[0] for p in PAIRS}
    def in_page(e):
        node = e.parent
        while node is not None and node.kind is not None:
            if node.name in page_names: return True
            node = node.parent
        return False
    reports = []
    for m_name, e_file, e_name in PAIRS:
        reports.append(audit_pair(m_root, None, m_name, e_file, e_name, eu4))
    page_offsets = [r["offset"] for r in reports if "offset" in r and r["mercator"].startswith("country_") and r["matched"] >= 5]
    common = (statistics.median(o[0] for o in page_offsets), statistics.median(o[1] for o in page_offsets)) if page_offsets else None
    # The tabs and frame share one on-screen offset with the pages they open.
    country = audit_pair(m_root, None, "country_window", "countryview.gui", "countryview", eu4, page_filter=in_page, offset=common)
    reports.insert(0, country)
    fixes = []
    for r in reports:
        if "error" in r:
            print(r["error"]); continue
        print(f"{r['mercator']:<20} vs {r['eu4']:<48} offset=({r['offset'][0]:+.0f},{r['offset'][1]:+.0f}) "
              f"matched {r['matched']}/{r['mercator_elements']} mercator, {r['eu4_elements']} eu4 | "
              f"pos {len(r['position'])} size {len(r['size'])} font {len(r['font'])} format {len(r.get('format', []))} missing {len(r['missing'])} extra {len(r['extra'])}")
        fixes += r.pop("fixable")
        all_pairs = globals().setdefault("ALL_PAIRS", [])
        all_pairs += r.pop("pairs")
    if "--json" in sys.argv:
        Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(reports, indent=1, default=str), encoding="utf-8")
    if "--apply" in sys.argv:
        # Apply EU4's position, width (maxWidth), format and font to the listed Mercator elements only.
        names = set(Path(sys.argv[sys.argv.index("--apply") + 1]).read_text(encoding="utf-8").split())
        changed = 0
        edits = []
        for m, e, (ox, oy) in ALL_PAIRS:
            if m.name not in names: continue
            ex, ey = e.absolute()
            cx, cy = m.absolute()
            lx0, ly0 = m.local()
            want = (int(round(lx0 + ex + ox - cx)), int(round(ly0 + ey + oy - cy)))
            # The element's own lines (up to its first child or closing brace).
            first = m.line
            end = min([c.line for c in m.children] + [first + 40]) if m.children else first + 40
            span = range(first, min(end, len(m_lines)))
            def line_of(key):
                for i in span:
                    if re.match(r"\s*" + key + r"\s*=", m_lines[i]): return i
                    if m_lines[i].strip() == "}": break
                return None
            indent = re.match(r"\s*", m_lines[first]).group(0) if first < len(m_lines) else "	"
            i = line_of("position")
            if i is not None and m.local() != want:
                m_lines[i] = re.sub(r"position\s*=\s*\{[^}]*\}", f"position = {{ x = {want[0]} y = {want[1]} }}", m_lines[i]); changed += 1
            width = e.props.get("maxWidth")
            size = m.props.get("size")
            if width is not None and size and abs(size[0] - float(width)) > 1:
                i = line_of("size")
                if i is not None:
                    m_lines[i] = re.sub(r"size\s*=\s*\{[^}]*\}", f"size = {{ x = {int(float(width))} y = {int(size[1])} }}", m_lines[i]); changed += 1
            if m.kind.lower() in ("instanttextboxtype", "textboxtype"):
                for key in ("format", "font"):
                    value = e.props.get(key)
                    if value is None or str(m.props.get(key, "")).lower().replace("centre", "center") == str(value).lower().replace("centre", "center"): continue
                    i = line_of(key)
                    if i is not None: m_lines[i] = re.sub(key + r'\s*=\s*"?[^"\s]*"?', f'{key} = "{value}"', m_lines[i])
                    else:
                        j = line_of("position")
                        edits.append((j if j is not None else first, f'{indent}{key} = "{value}"'))
                    changed += 1
        for j, text in sorted(edits, reverse=True): m_lines.insert(j + 1, text)
        MERCATOR.write_text(chr(10).join(m_lines), encoding="utf-8")
        print(f"applied {changed} changes")
    if "--fix" in sys.argv:
        for m, ax, ay in fixes:
            cx, cy = m.absolute()
            lx0, ly0 = m.local()
            lx, ly = lx0 + (ax - cx), ly0 + (ay - cy)
            old = m_lines[m.pos_line - 1]
            new = re.sub(r"position\s*=\s*\{[^}]*\}", f"position = {{ x = {int(round(lx))} y = {int(round(ly))} }}", old, count=1)
            m_lines[m.pos_line - 1] = new
        MERCATOR.write_text("\n".join(m_lines), encoding="utf-8")
        print(f"fixed {len(fixes)} positions")


if __name__ == "__main__":
    main()
