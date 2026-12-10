"""Compare Mercator's trade nodes with a save's (MERCATOR_TRADE_DUMP=1 lines n / np / nm in the exact dump).

usage: python trade_check.py <save.eu4> <exact dump>
Prints node value and retention ratios, and per-country trade power: over all entries, and over countries whose merchants
sit in the same nodes in both (so the formula is compared apart from the AI's merchant choices)."""
import collections
import re
import statistics as st
import sys
import zipfile


def save_trade(path):
    t = zipfile.ZipFile(path).read('gamestate').decode('latin1')
    i = t.find('\ntrade={')
    blk = t[i:t.find('\n}', i)]
    nodes, power, merchants = {}, {}, collections.defaultdict(set)
    for m in re.finditer(r'\n\tnode=\{\n\t\tdefinitions="(\w+)"(.*?)\n\t\}', blk, re.S):
        b = m.group(2)
        g = lambda k: float((re.search(r'\n\t\t' + k + r'=([-\d.]+)', b) or [0, 0])[1])
        nodes[m.group(1)] = dict(current=g('current'), outgoing=g('outgoing'), retention=g('retention'))
        for mm in re.finditer(r'\n\t\t(\w{3})=\{(.*?)\n\t\t\}', b, re.S):
            v = re.search(r'\bval=([-\d.]+)', mm.group(2))
            if v:
                power[(m.group(1), mm.group(1))] = float(v.group(1))
            if 'has_trader=yes' in mm.group(2):
                merchants[mm.group(1)].add(m.group(1))
    return nodes, power, merchants


def deciles(a):
    return [round(x, 4) for x in st.quantiles(a, n=10)] if len(a) > 1 else a


def main():
    nodes, power, merchants = save_trade(sys.argv[1])
    lines = [l.split() for l in open(sys.argv[2], encoding='utf-8', errors='replace')]
    mine_nodes = {f[1]: (float(f[2]), float(f[3])) for f in lines if len(f) == 4 and f[0] == 'n'}
    mine_power = {(f[1], f[2]): float(f[3]) for f in lines if len(f) == 4 and f[0] == 'np'}
    mine_merchants = collections.defaultdict(set)
    for f in lines:
        if len(f) == 4 and f[0] == 'nm':
            mine_merchants[f[2]].add(f[1])
    value, retention = [], []
    for n, (v, r) in mine_nodes.items():
        s = nodes.get(n)
        if not s:
            continue
        if s['current'] + s['outgoing'] > 0.05:
            value.append(v / (s['current'] + s['outgoing']))
        if v > 0 and s['retention'] > 0:
            retention.append(r / v / s['retention'])
    print('node value ratio deciles', deciles(value))
    print('node retention ratio deciles', deciles(retention))
    moved = {c for c in set(merchants) | set(mine_merchants) if merchants[c] != mine_merchants[c]}
    for label, skip in (('all', set()), ('same merchants', moved)):
        exact = total = 0
        ratios = []
        for k in set(power) | set(mine_power):
            if k[1] in skip:
                continue
            s, m = power.get(k, 0.0), mine_power.get(k, 0.0)
            if s < 0.01 and m < 0.01:
                continue
            total += 1
            exact += abs(s - m) <= 0.0015
            if s > 0.5:
                ratios.append(m / s)
        print(f'power, {label}: exact {exact} of {total}; Mercator / save deciles {deciles(ratios)}')
    print(f'countries whose merchants differ: {len(moved)} of {len(set(merchants) | set(mine_merchants))}')


if __name__ == '__main__':
    main()
