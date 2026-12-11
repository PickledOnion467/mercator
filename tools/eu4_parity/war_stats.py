"""War and territory statistics per decade, for a Mercator campaign and an EU4 reference save, side by side.

usage: python war_stats.py --mercator <war log> <years file> [--eu4 <save.eu4> [<save directory>]] [--until YEAR]

Mercator (MERCATOR_WAR_LOG lines, eu4_preview_war.hpp; MERCATOR_YEAR_LOG for wars started):
  peaces, white peaces, provinces moved by peace, mean war length at peace, diplomatic annexations, countries gone.
EU4 (one save; its province histories and previous wars cover the whole game up to its date):
  wars started and their mean length (previous_war histories: first add_attacker to the original attacker's removal),
  provinces changing hands between existing owners (province history owner changes; colonisation, a province's first
  owner, is left out), and, given the directory of yearly saves, countries gone each year (held land on one 1 January,
  none on the next).
Only one EU4 campaign is available, so its numbers are one sample, not a distribution: compare ranges, not values.
"""
import os
import re
import sys
import zipfile
from collections import defaultdict


def decade(year):
    return year // 10 * 10


def mercator(war_log, years_file, until):
    out = defaultdict(lambda: defaultdict(float))
    for line in open(years_file):
        f = line.split()
        if f and f[0].isdigit() and int(f[0]) < until:
            out[decade(int(f[0]))]['wars started'] += int(f[2])
    for line in open(war_log):
        f = line.split()
        if not f or int(f[1]) >= until:
            continue
        d = out[decade(int(f[1]))]
        if f[0] == 'peace':
            d['peaces'] += 1
            d['white peaces'] += f[8] == 'white'
            d['provinces moved'] += int(f[6])
            d['war years (sum)'] += int(f[2]) / 365.0
            d['loser left landless'] += int(f[7]) == 0
        elif f[0] == 'annex':
            d['diplomatic annexations'] += 1
        elif f[0] == 'gone':
            d['countries gone'] += 1
    for d in out.values():
        if d['peaces']:
            d['mean war years'] = d['war years (sum)'] / d['peaces']
        d.pop('war years (sum)', None)
    return out


def days(date):
    y, m, dd = (int(x) for x in date.split('.'))
    return y * 365 + [0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334][m - 1] + dd - 1


def eu4(save, directory, until):
    out = defaultdict(lambda: defaultdict(float))
    d = zipfile.ZipFile(save).read('gamestate').decode('latin1')
    # Wars: previous and active.
    lengths = defaultdict(list)
    for m in re.finditer(r'\n(?:previous_war|active_war)=\{(.*?)\n\}', d, re.S):
        block = m.group(1)
        attacker = re.search(r'original_attacker="(\w+)"', block)
        dates = re.findall(r'\n\t\t(\d+\.\d+\.\d+)=\{([^}]*)\}', block)
        if not attacker or not dates:
            continue
        start = next((dt for dt, body in dates if 'add_attacker' in body), None)
        end = next((dt for dt, body in dates if f'rem_attacker="{attacker.group(1)}"' in body), None)
        if not start or start < '1444.11.11' and days(start) < days('1444.11.11'):
            continue
        year = int(start.split('.')[0])
        if year >= until:
            continue
        out[decade(year)]['wars started'] += 1
        if end:
            lengths[decade(year)].append((days(end) - days(start)) / 365.0)
    for dec, xs in lengths.items():
        out[dec]['mean war years'] = sum(xs) / len(xs)
    # Provinces changing hands.
    p0 = d.find('\nprovinces={')
    p1 = d.find('\n}\n', p0)
    for m in re.finditer(r'\n-(\d+)=\{\n(.*?)\n\t\}', d[p0:p1], re.S):
        h = m.group(2).find('\t\thistory={')
        if h < 0:
            continue
        hist = m.group(2)[h:]
        first = re.search(r'\n\t\t\towner="(\w+)"', hist)
        owner = first.group(1) if first else None
        for dt, tag in re.findall(r'\n\t\t\t(\d+\.\d+\.\d+)=\{\s*owner="(\w+)"', hist):
            year = int(dt.split('.')[0])
            if owner and tag != owner and days(dt) >= days('1444.11.12') and year < until:
                out[decade(year)]['provinces changing hands'] += 1
            owner = tag
    # Countries gone, from the yearly saves.
    if directory:
        saves = sorted(f for f in os.listdir(directory) if re.match(r'save_\d{4}_01_01\.eu4$', f))
        held = {}
        for f in saves:
            year = int(f[5:9])
            if year > until:
                break
            g = zipfile.ZipFile(os.path.join(directory, f)).read('gamestate').decode('latin1')
            q0 = g.find('\nprovinces={')
            tags = set(re.findall(r'\n\t\towner="(\w+)"', g[q0:g.find('\n}\n', q0)]))
            if year - 1 in held:
                out[decade(year - 1)]['countries gone'] += len(held[year - 1] - tags)
            held[year] = tags
    return out


def main():
    args = sys.argv[1:]
    until = int(args[args.index('--until') + 1]) if '--until' in args else 9999
    tables = []
    if '--mercator' in args:
        i = args.index('--mercator')
        tables.append(('Mercator', mercator(args[i + 1], args[i + 2], until)))
    if '--eu4' in args:
        i = args.index('--eu4')
        directory = args[i + 2] if i + 2 < len(args) and not args[i + 2].startswith('--') else None
        tables.append(('EU4', eu4(args[i + 1], directory, until)))
    keys = ['wars started', 'peaces', 'white peaces', 'mean war years', 'provinces moved', 'provinces changing hands',
            'loser left landless', 'diplomatic annexations', 'countries gone']
    decades = sorted({dec for _, t in tables for dec in t})
    for name, t in tables:
        present = [k for k in keys if any(k in t[dec] for dec in decades)]
        print(f'== {name} ==')
        print('decade ' + ' '.join(f'{k:>16}' for k in present))
        for dec in decades:
            print(f'{dec:6} ' + ' '.join(f'{t[dec].get(k, 0):16.1f}' for k in present))


main()
