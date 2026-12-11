"""Day-zero report: Mercator's values recomputed from a save's own inputs (day0_check.sh), compared with the save's, one
subsystem at a time. Values fall in three classes, reported apart:
  - derived: what a formula computes from the state (incomes, expenses, maximum manpower, unrest ...). These measure
    formula accuracy; every miss is a formula or an input the import does not carry yet.
  - imported inputs: read from the save (development, autonomy, prestige ...). They must all be exact; a miss means the
    import is incomplete, not that a formula is wrong.
  - state not imported: values that are neither derived nor imported yet (alliances, subjects, splendor). Their misses
    are missing inputs, and are not formula accuracy.
Tolerance: a value is exact when Mercator's, rounded to the save's 3 decimals, is within 0.0015 of the save's (EU4 holds
fixed point and writes 3 decimals; one unit in the last place is allowed for the rounding of a value Mercator holds in
floating point). "within 1%" is reported beside it. There is deliberately no total over all classes.

usage: python day0_report.py <save.eu4> <day-zero dump> [--worst N]
"""
import sys
from collections import defaultdict

from exact_check import read_save

SUBSYSTEMS = [
    ('taxation', 'derived', ['income_0']),
    ('production', 'derived', ['income_1']),
    ('trade income', 'derived', ['income_2']),
    ('gold', 'derived', ['income_3']),
    ('manpower', 'derived', ['max_manpower']),
    ('sailors', 'derived', ['max_sailors']),
    ('unrest', 'derived', ['average_unrest']),
    ('autonomy', 'derived', ['average_autonomy']),
    ('army maintenance', 'derived', ['expense_6']),
    ('navy maintenance', 'derived', ['expense_7']),
    ('fort maintenance', 'derived', ['expense_8']),
    ('advisors', 'derived', ['expense_0']),
    ('state maintenance', 'derived', ['expense_2']),
    ('missionaries', 'derived', ['expense_10']),
    ('interest', 'derived', ['expense_1']),
    ('root out corruption', 'derived', ['expense_27']),
    ('navy strength', 'derived', ['navy_strength']),
    ('development', 'imported', ['base_tax', 'base_production', 'base_manpower', 'raw_development', 'num_of_cities']),
    ('autonomy', 'imported', ['local_autonomy']),
    ('country state', 'imported', ['stability', 'prestige', 'legitimacy', 'mercantilism', 'army_tradition', 'navy_tradition',
                                   'treasury', 'manpower', 'sailors']),
    ('diplomacy', 'imported', ['num_of_allies']),
    ('diplomacy', 'not imported', ['num_of_subjects']),
    ('splendor', 'not imported', ['splendor']),
]


def main():
    args = sys.argv[1:]
    worst = int(args[args.index('--worst') + 1]) if '--worst' in args else 3
    countries, provinces = read_save(args[0])
    stats = defaultdict(lambda: [0, 0, 0, []])
    for line in open(args[1], encoding='utf-8', errors='replace'):
        f = line.split()
        if len(f) != 4 or f[0] not in ('c', 'p'):
            continue
        kind, who, key, value = f
        theirs = countries.get(who, {}).get(key) if kind == 'c' else provinces.get(int(who), {}).get(key)
        if theirs is None:
            continue
        mine = float(value)
        s = stats[key]
        s[0] += 1
        if abs(round(mine, 3) - theirs) < 0.0015:
            s[1] += 1
        else:
            s[3].append((abs(mine - theirs), who, mine, theirs))
        if abs(mine - theirs) <= 0.01 * abs(theirs) or abs(mine - theirs) < 0.0015:
            s[2] += 1
    for cls in ('derived', 'imported', 'not imported'):
        print(f'== {cls} ==')
        print(f'{"subsystem":22} {"value":18} {"compared":>8} {"exact":>7} {"%":>6} {"within 1%":>9}')
        for name, c, keys in SUBSYSTEMS:
            if c != cls:
                continue
            for key in keys:
                n, exact, near, misses = stats.get(key, [0, 0, 0, []])
                if not n:
                    continue
                print(f'{name:22} {key:18} {n:8} {exact:7} {100.0 * exact / n:5.1f}% {near:9}')
                for diff, who, mine, theirs in sorted(misses, reverse=True)[:worst]:
                    print(f'{"":42} {who:>6} mercator {mine:.3f} save {theirs:.3f}')


if __name__ == '__main__':
    main()
