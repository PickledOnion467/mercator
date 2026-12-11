"""Exactness check: Mercator's values against the values an EU4 save stores, value type by value type.

usage: python exact_check.py <save.eu4> <MERCATOR_EXACT_DUMP file> [--show KEY] [--worst N]

The dump comes from a Mercator run of the days the save is past the start (exact_check.sh does both). A value is exact when
it equals the save's after rounding to the save's 3 decimals (EU4 stores fixed point, 1000 = 1.0). Each line of the report:
value type, compared, exact, within 1%, and the share exact. Values the save does not store, or stores for a country or
province Mercator lacks, are not compared.
"""
import re
import sys
import zipfile
from collections import defaultdict

# Not compared: the country's base_tax, which is not the sum of its provinces' base tax (France 1445: 102 against 90,
# Austria 98 against 62, Ulm 20 against 5); what it holds is not traced yet.
COUNTRY_KEYS = ['raw_development', 'num_of_cities', 'average_unrest', 'average_autonomy', 'max_manpower',
                'max_sailors', 'manpower', 'sailors', 'treasury', 'prestige', 'stability', 'legitimacy', 'army_tradition',
                'navy_tradition', 'navy_strength', 'mercantilism', 'splendor', 'num_of_allies', 'num_of_subjects']
PROVINCE_KEYS = ['base_tax', 'base_production', 'base_manpower', 'local_autonomy']


def read_save(path):
    with zipfile.ZipFile(path) as z:
        d = z.read('gamestate').decode('latin1')
    countries, provinces = {}, {}
    c0 = d.find('\ncountries={')
    c1 = d.find('\nactive_advisors=', c0)
    for m in re.finditer(r'\n\t([A-Z0-9-]{3})=\{\n(.*?)\n\t\}', d[c0:c1], re.S):
        vals = {}
        for k in COUNTRY_KEYS:
            x = re.search(r'\n\t\t' + k + r'=([-\d.]+)\n', m.group(2))
            if x:
                vals[k] = float(x.group(1))
        for table, prefix in (('lastmonthincometable', 'income_'), ('lastmonthexpensetable', 'expense_')):
            t = re.search(table + r'=\{([^}]*)\}', m.group(2))
            if t:
                for i, v in enumerate(t.group(1).split()):
                    vals[prefix + str(i)] = float(v)
        countries[m.group(1)] = vals
    p0 = d.find('\nprovinces={')
    p1 = d.find('\n}\n', p0)
    for m in re.finditer(r'\n-(\d+)=\{\n(.*?)\n\t\}', d[p0:p1], re.S):
        vals = {}
        for k in PROVINCE_KEYS:
            x = re.search(r'\n\t\t' + k + r'=([-\d.]+)\n', m.group(2))
            if x:
                vals[k] = float(x.group(1))
        provinces[int(m.group(1))] = vals
    return countries, provinces


def main():
    args = sys.argv[1:]
    show = args[args.index('--show') + 1] if '--show' in args else None
    worst = int(args[args.index('--worst') + 1]) if '--worst' in args else 5
    save, dump = args[0], args[1]
    countries, provinces = read_save(save)
    stats = defaultdict(lambda: [0, 0, 0, []])  # compared, exact, within 1%, misses
    for line in open(dump, encoding='utf-8', errors='replace'):
        f = line.split()
        if len(f) != 4:
            continue
        kind, who, key, value = f
        if kind not in ('c', 'p'):  # trade (n, np, nm) and threat (t) lines have their own checkers
            continue
        mine = float(value)
        if kind == 'c':
            theirs = countries.get(who, {}).get(key)
            label = 'country ' + key
        else:
            theirs = provinces.get(int(who), {}).get(key)
            label = 'province ' + key
        if theirs is None:
            continue
        s = stats[label]
        s[0] += 1
        if abs(round(mine, 3) - theirs) < 0.0015:
            s[1] += 1
        else:
            s[3].append((abs(mine - theirs), who, mine, theirs))
        if abs(mine - theirs) <= 0.01 * max(abs(theirs), 1e-9) or abs(mine - theirs) < 0.0015:
            s[2] += 1
    total = [0, 0]
    print(f'{"value":34} {"compared":>8} {"exact":>7} {"within 1%":>9}  exact share')
    for label in sorted(stats):
        n, exact, near, misses = stats[label]
        total[0] += n
        total[1] += exact
        print(f'{label:34} {n:8} {exact:7} {near:9}  {100.0 * exact / n:6.1f}%')
        if show and label.endswith(' ' + show) or worst and not show:
            for diff, who, mine, theirs in sorted(misses, reverse=True)[:worst if not show else 40]:
                print(f'    {who:>6} mercator {mine:.3f} save {theirs:.3f}')
    print(f'ALL {total[0]} compared, {total[1]} exact ({100.0 * total[1] / max(total[0], 1):.1f}%)')
    attitudes(save, dump)
    trust(save, dump)
    antagonism(save, dump)


SAVE_TRUST = {}


def save_attitudes(path):
    """(TAG, OTHER) -> attitude key from each country's active_relations."""
    with zipfile.ZipFile(path) as z:
        d = z.read('gamestate').decode('latin1')
    c0 = d.find('\ncountries={')
    c1 = d.find('\nactive_advisors=', c0)
    out = {}
    for m in re.finditer(r'\n\t([A-Z0-9-]{3})=\{\n(.*?)\n\t\}', d[c0:c1], re.S):
        r = re.search(r'\n\t\tactive_relations=\{\n(.*?)\n\t\t\}', m.group(2), re.S)
        if not r:
            continue
        for mm in re.finditer(r'\t\t\t([A-Z0-9-]{3})=\{\n(.*?)\t\t\t\}', r.group(1), re.S):
            a = re.search(r'attitude="(\w+)"', mm.group(2))
            if a:
                out[(m.group(1), mm.group(1))] = a.group(1)
            t = re.search(r'trust_value=(\d+)', mm.group(2))
            if t:
                SAVE_TRUST[(m.group(1), mm.group(1))] = int(t.group(1))
    return out


def attitudes(save, dump):
    """The AI attitudes Mercator decides (dump lines "a TAG OTHER attitude"), against the save's."""
    mine = {}
    for line in open(dump, encoding='utf-8', errors='replace'):
        f = line.split()
        if len(f) == 4 and f[0] == 'a':
            mine[(f[1], f[2])] = f[3]
    if not mine:
        return
    theirs = save_attitudes(save)
    by = defaultdict(lambda: [0, 0, defaultdict(int)])
    for pair, att in mine.items():
        if pair not in theirs:
            continue
        s = by[att]
        s[0] += 1
        s[1] += theirs[pair] == att
        if theirs[pair] != att:
            s[2][theirs[pair]] += 1
    recall = defaultdict(lambda: [0, 0])
    for pair, att in theirs.items():
        recall[att][0] += 1
        recall[att][1] += mine.get(pair) == att
    for att in sorted(by):
        n, exact, wrong = by[att]
        print(f'attitude {att:26} decided {n:6} exact {exact:6} ({100.0 * exact / max(n, 1):5.1f}%)  save has {dict(wrong)}')
    for att in sorted(recall):
        n, hit = recall[att]
        print(f'attitude save {att:21} {n:6} found {hit:6}')



def trust(save, dump):
    """Start trust (dump lines "r TAG OTHER value", 50 when absent) against the save's trust_value (50 when absent),
    over the pairs where either is not 50 and the save lists the relation."""
    mine = {}
    for line in open(dump, encoding='utf-8', errors='replace'):
        f = line.split()
        if len(f) == 4 and f[0] == 'r':
            mine[(f[1], f[2])] = float(f[3])
    if not mine:
        return
    listed = save_attitudes(save)
    # pairs the save lists in active_relations (a relation it does not list says nothing about trust)
    pairs = (set(mine) & set(listed)) | set(SAVE_TRUST)
    exact = sum(1 for p in pairs if abs(mine.get(p, 50.0) - SAVE_TRUST.get(p, 50)) < 0.5)
    by = defaultdict(lambda: [0, 0])
    for p in pairs:
        v = SAVE_TRUST.get(p, 50)
        by[v][0] += 1
        by[v][1] += abs(mine.get(p, 50.0) - v) < 0.5
    print(f'trust: {len(pairs)} pairs not 50 in either, {exact} exact; by save value: ' +
          ', '.join(f'{v}: {h}/{n}' for v, (n, h) in sorted(by.items(), key=lambda x: -x[1][0])[:12]))


def antagonism(save, dump):
    """The antagonism RebuildEnemyList adds (dump lines "n TAG OTHER value") against the save's ai antagonize entries
    (each AI keeps at most 20; only the save's entries are compared)."""
    mine = {}
    for line in open(dump, encoding='utf-8', errors='replace'):
        f = line.split()
        # the trade dump's node lines share the letter ("n NODE value retained"): only TAG TAG whole-number lines count
        if len(f) == 4 and f[0] == 'n' and f[3].lstrip('-').isdigit():
            mine[(f[1], f[2])] = int(f[3])
    with zipfile.ZipFile(save) as z:
        d = z.read('gamestate').decode('latin1')
    c0 = d.find('\ncountries={')
    c1 = d.find('\nactive_advisors=', c0)
    theirs = {}
    for m in re.finditer(r'\n\t([A-Z0-9-]{3})=\{\n(.*?)\n\t\}', d[c0:c1], re.S):
        for x, v in re.findall(r'antagonize=\{\s*id="(\w+)"\s*value=(-?\d+)', m.group(2)):
            theirs[(m.group(1), x)] = int(v)
    if not theirs:
        return
    exact = sum(1 for k, v in theirs.items() if mine.get(k, 0) == v)
    within = sum(1 for k, v in theirs.items() if abs(mine.get(k, 0) - v) <= 25)
    print(f'antagonism (RebuildEnemyList term): {exact} of {len(theirs)} save entries exact, {within} within 25')


if __name__ == '__main__':
    main()
