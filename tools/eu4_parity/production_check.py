"""Production income, split into its stages against an EU4 save.

usage: python production_check.py <save.eu4> <MERCATOR_EXACT_DUMP file> [--show TAG]

EU4's production income (lastmonthincometable slot 1) is, per province, goods produced x price x (1 + production
efficiency) x (1 - autonomy), summed and / 12. The save also stores, per country and good, produced_goods_value (the goods produced,
an amount despite its name) and num_of_goods_produced (the provinces producing it). Comparing those with Mercator's dump ("g TAG good
value count" lines) splits each country's production miss into:
  - provinces: a different set of producing provinces (count differs) - an input (ownership, unknown goods);
  - goods: the same provinces but a different amount of goods produced - the goods formula or its modifiers;
  - after goods: goods equal but income differs - price, production efficiency, autonomy or the month's timing.
Values are exact within 0.0015 after rounding to the save's 3 decimals, as exact_check.py counts them.
"""
import re
import sys
import zipfile
from collections import Counter, defaultdict

EU4 = 'D:/SteamLibrary/steamapps/common/Europa Universalis IV'


def goods_order():
    text = open(EU4 + '/common/tradegoods/00_tradegoods.txt', encoding='latin1').read()
    return ['nogoods'] + re.findall(r'^([a-z_]+)\s*=\s*\{', text, re.M)


def read_save(path):
    with zipfile.ZipFile(path) as z:
        d = z.read('gamestate').decode('latin1')
    order = goods_order()
    out = {}
    c0 = d.find('\ncountries={')
    c1 = d.find('\nactive_advisors=', c0)
    for m in re.finditer(r'\n\t([A-Z0-9-]{3})=\{\n(.*?)\n\t\}', d[c0:c1], re.S):
        b = m.group(2)
        v = re.search(r'produced_goods_value=\{\s*([^}]*)\}', b)
        n = re.search(r'num_of_goods_produced=\{\s*([^}]*)\}', b)
        inc = re.search(r'lastmonthincometable=\{\s*([^}]*)\}', b)
        if not v or not n or not inc:
            continue
        goods = {}
        for i, (x, k) in enumerate(zip(v.group(1).split(), n.group(1).split())):
            if int(k) and i < len(order):
                goods[order[i]] = (float(x), int(k))
        out[m.group(1)] = (goods, float(inc.group(1).split()[1]))
        owned = re.search(r'\n\t\towned_provinces=\{([^}]*)\}', b)
        OWNED[m.group(1)] = owned.group(1).split() if owned else []
    return out


PROVINCES = {}  # EU4 province id -> goods, price, efficiency, keep, monthly production (the dump's pp lines)
OWNED = {}  # tag -> its EU4 province ids (from the save)


def read_dump(path):
    goods = defaultdict(dict)
    income = {}
    for line in open(path, encoding='utf-8', errors='replace'):
        f = line.split()
        if f[0] == 'g' and len(f) == 5:
            goods[f[1]][f[2]] = (float(f[3]), int(f[4]))
        elif f[0] == 'pp' and len(f) == 7:
            PROVINCES[f[1]] = [float(x) for x in f[2:]]
        elif f[0] == 'c' and len(f) == 4 and f[2] == 'income_1':
            income[f[1]] = float(f[3])
    return goods, income


def main():
    args = sys.argv[1:]
    show = args[args.index('--show') + 1] if '--show' in args else None
    save = read_save(args[0])
    goods, income = read_dump(args[1])
    stages = Counter()
    good_miss = Counter()
    examples = defaultdict(list)
    for tag, (sg, sinc) in sorted(save.items()):
        if tag not in income:
            continue
        mg = goods.get(tag, {})
        inc_exact = abs(round(income[tag], 3) - sinc) < 0.0015  # exact_check.py's tolerance: one unit in the 3rd decimal
        same_provinces = {g: k for g, (_, k) in sg.items()} == {g: k for g, (_, k) in mg.items()}
        value_exact = same_provinces and all(abs(round(mg[g][0], 3) - sg[g][0]) < 0.0015 for g in sg)
        if inc_exact:
            stage = 'exact'
        elif not same_provinces:
            stage = 'provinces'
        elif not value_exact:
            stage = 'goods'
            for g in sg:
                if abs(round(mg[g][0], 3) - sg[g][0]) >= 0.0015:
                    good_miss[g] += 1
        else:
            stage = 'after goods'
        stages[stage] += 1
        examples[stage].append((tag, round(income[tag], 3), round(sinc, 3)))
        if show == tag:
            print(tag, 'income mercator', income[tag], 'save', sinc)
            for g in sorted(set(sg) | set(mg)):
                print('  ', g, 'mercator', mg.get(g), 'save', sg.get(g))
            for p in OWNED.get(tag, []):
                if p in PROVINCES:
                    goods_, price, eff, keep, prod = PROVINCES[p]
                    print(f'   province {p}: goods {goods_:.4f} x price {price} x (1 + efficiency {eff:.4f}) x keep {keep:.4f} '
                          f'= {prod:.5f} a month')
    total = sum(stages.values())
    print(f'production income, {total} countries')
    for s in ('exact', 'provinces', 'goods', 'after goods'):
        print(f'  {s:14} {stages[s]:4}  e.g. {examples[s][:4]}')
    print('goods whose value misses (same provinces):', good_miss.most_common(12))


main()
