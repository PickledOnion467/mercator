"""Write the inputs an EU4 save holds, for Mercator's day-zero check (MERCATOR_IMPORT_STATE).

usage: python save_state.py <save.eu4> <state file> [--no-trade-power]

The day-zero check loads these inputs over Mercator's start, recomputes the derived values without advancing time and
compares them with the values the save stores (day0_check.py). Only inputs are written here, never a derived value, so
the check cannot pass by copying a result. Lines:
  p ID owner TAG / p ID controller TAG      province owner and controller (EU4 province id)
  p ID dev TAX PRODUCTION MANPOWER          base development
  p ID autonomy X                           local autonomy (0 when the save omits it for an owned province)
  c TAG KEY X                               country state: stability, prestige, legitimacy, mercantilism, army_tradition,
                                            navy_tradition, corruption, war_exhaustion, treasury, manpower, sailors,
                                            the budget sliders land_maintenance, naval_maintenance, root_out_corruption_slider
  c TAG luck 0|1                            a lucky nation (luck=yes)
  c TAG tech ADM DIP MIL                    technology (Mercator reports a difference; it is not imported)
  cm TAG NAME DAYS                          a country modifier (events, decisions) with the days it has left, -1
                                            permanent; the country's list is set to exactly these
  adv TAG TYPE SKILL FEMALE DATE CULTURE RELIGION
                                            an advisor in one of the country's seats (DATE: the advisor's own date, for the
                                            salary's age term); the country's seats are set to exactly these
  est TAG ESTATE LOYALTY TERRITORY          an estate's loyalty and land share (percent)
  priv TAG KEY DATE                         an estate privilege held, granted on DATE; the country's privileges are set to
                                            exactly these, and crown land to 100 - the estates' land
  dip KIND FIRST SECOND DATE                a diplomatic relation (alliance, royal_marriage, guarantee: FIRST guarantees
                                            SECOND, transfer_trade_power: FIRST gives to SECOND from DATE); every country's
                                            relations of these kinds become exactly the save's
  ref TAG GOVERNMENT REFORM ...             the government and its reforms in effect (reform_stack reforms, empty levels
                                            left out); a different government type is reported, not imported
  np NODE TAG X                             the country's trade power in a node (save `val`); feeds the merchant
                                            republics' goods bonus, so production can be checked apart from trade power.
                                            --no-trade-power leaves it out (then production uses Mercator's own).
"""
import re
import sys
import zipfile

MONTH_START = [0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334]


def days(date):
    """An EU4 date as 365-day calendar days."""
    y, m, d = (int(x) for x in date.split('.'))
    return y * 365 + MONTH_START[m - 1] + d - 1

COUNTRY_KEYS = ['stability', 'prestige', 'legitimacy', 'mercantilism', 'army_tradition', 'navy_tradition', 'corruption',
                'war_exhaustion', 'treasury', 'manpower', 'sailors', 'land_maintenance', 'naval_maintenance',
                'root_out_corruption_slider']


def main():
    args = sys.argv[1:]
    with zipfile.ZipFile(args[0]) as z:
        d = z.read('gamestate').decode('latin1')
        meta = z.read('meta').decode('latin1')  # the save's date is in the meta file
    out = open(args[1], 'w', encoding='utf-8', newline='\n')
    today = days(re.search(r"(?m)^date=([\d.]+)", meta).group(1))
    counts = {}

    def put(line, kind):
        out.write(line + '\n')
        counts[kind] = counts.get(kind, 0) + 1

    p0 = d.find('\nprovinces={')
    p1 = d.find('\n}\n', p0)
    for m in re.finditer(r'\n-(\d+)=\{\n(.*?)\n\t\}', d[p0:p1], re.S):
        pid, b = m.group(1), m.group(2)
        scalars = dict(re.findall(r'(?m)^\t\t(\w+)="?([-\w.]+)"?$', b))
        owner = scalars.get('owner')
        if owner:
            put(f'p {pid} owner {owner}', 'owner')
            put(f'p {pid} controller {scalars.get("controller", owner)}', 'controller')
            put(f'p {pid} autonomy {scalars.get("local_autonomy", "0")}', 'autonomy')
        if 'base_tax' in scalars:
            put(f'p {pid} dev {scalars["base_tax"]} {scalars.get("base_production", "0")} {scalars.get("base_manpower", "0")}', 'dev')
    # Advisor definitions live in the provinces' history: <date>={ advisor={ name type skill ... id={ id type=51 } } }
    # (as rolls_advisors.py reads them).
    advisors = {}
    for m in re.finditer(r'\n\t\t\t(\d+\.\d+\.\d+)=\{\n\t\t\t\tadvisor=\{\n(.*?)\n\t\t\t\t\}', d[p0:d.find('\ncountries={', p0)], re.S):
        body = m.group(2)
        field = lambda k: (re.search(r'\n\t+' + k + r'=([^\n]+)', '\n' + body) or [None, ''])[1].strip('"')
        ident = re.search(r'id=\{\s*id=(\d+)', body)
        if ident and field('type'):
            advisors[ident.group(1)] = (field('type'), field('skill') or '1', 1 if 'female=yes' in body else 0,
                                        field('date') or m.group(1), field('culture') or '-', field('religion') or '-')
    c0 = d.find('\ncountries={')
    c1 = d.find('\nactive_advisors=', c0)
    parts = re.split(r'\n\t([A-Z0-9-]{3})=\{', d[c0:c1])
    for tag, b in zip(parts[1::2], parts[2::2]):
        scalars = dict(re.findall(r'(?m)^\t\t(\w+)=([-\d.]+)$', b))
        if 'raw_development' not in scalars and 'num_of_cities' not in scalars:
            continue  # a country without land
        for k in COUNTRY_KEYS:
            if k in scalars:
                put(f'c {tag} {k} {scalars[k]}', k)
        put(f'c {tag} luck {1 if re.search(r"(?m)^\t\tluck=yes$", b) else 0}', 'luck')
        for name, block in re.findall(r'\n\t\tmodifier=\{\s*modifier="(\w+)"(.*?)\n\t\t\}', b, re.S):
            until = re.search(r'date=([-\d.]+)', block)
            left = -1 if 'permanent=yes' in block or not until or until.group(1).startswith('-') else max(1, days(until.group(1)) - today)
            put(f'cm {tag} {name} {left}', 'country_modifier')
        for ident in re.findall(r'\n\t\tadvisor=\{\n\t\t\tid=(\d+)', b):
            if ident in advisors:
                put(f'adv {tag} ' + ' '.join(str(x) for x in advisors[ident]), 'advisor')
            else:
                counts['advisor_undefined'] = counts.get('advisor_undefined', 0) + 1
        for block in re.findall(r'\n\t\testate=\{(.*?)\n\t\t\}', b, re.S):
            key = re.search(r'type="(\w+)"', block)
            if not key:
                continue
            loyalty = re.search(r'\n\t\t\tloyalty=([-\d.]+)', block)
            land = re.search(r'\n\t\t\tterritory=([-\d.]+)', block)
            put(f'est {tag} {key.group(1)} {loyalty.group(1) if loyalty else "0"} {land.group(1) if land else "0"}', 'estate')
            for priv, date in re.findall(r'\n(estate_\w+) ([\d.]+)', block):
                put(f'priv {tag} {priv} {date}', 'privilege')
        g = re.search(r'\n\t\tgovernment=\{\s*government="(\w+)"\s*reform_stack=\{\s*reforms=\{([^}]*)\}', b)
        if g:
            reforms = [r.strip('"') for r in g.group(2).split() if r.strip('"')]
            put(f'ref {tag} {g.group(1)} ' + ' '.join(reforms), 'reforms')
        t = re.search(r'\n\t\ttechnology=\{\s*adm_tech=(\d+)\s*dip_tech=(\d+)\s*mil_tech=(\d+)', b)
        if t:
            put(f'c {tag} tech {t.group(1)} {t.group(2)} {t.group(3)}', 'tech')
    i = d.find('\ndiplomacy={')
    for kind, block in re.findall(r'\n\t(alliance|royal_marriage|guarantee|transfer_trade_power)=\{(.*?)\n\t\}', d[i:d.find('\n}', i)], re.S):
        first = re.search(r'first="(\w+)"', block)
        second = re.search(r'second="(\w+)"', block)
        start = re.search(r'start_date=([\d.]+)', block)
        if first and second:
            put(f'dip {kind} {first.group(1)} {second.group(1)} {start.group(1) if start else "1.1.1"}', 'diplomacy')
    if '--no-trade-power' not in args:
        i = d.find('\ntrade={')
        blk = d[i:d.find('\n}', i)]
        for m in re.finditer(r'\n\tnode=\{\n\t\tdefinitions="(\w+)"(.*?)\n\t\}', blk, re.S):
            for mm in re.finditer(r'\n\t\t(\w{3})=\{(.*?)\n\t\t\}', m.group(2), re.S):
                v = re.search(r'\bval=([-\d.]+)', mm.group(2))
                if v and float(v.group(1)) != 0:
                    put(f'np {m.group(1)} {mm.group(1)} {v.group(1)}', 'trade_power')
    out.close()
    print('wrote', ', '.join(f'{k} {v}' for k, v in counts.items()))


main()
