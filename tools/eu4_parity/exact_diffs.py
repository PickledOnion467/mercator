"""Small differences of one value type (rule errors rather than dice): python exact_diffs.py <save> <dump> <key> [limit]"""
import sys
from collections import Counter
import exact_check as e
save, dump, key = sys.argv[1:4]
limit = float(sys.argv[4]) if len(sys.argv) > 4 else 0.5
c, p = e.read_save(save)
rows = []
for line in open(dump, encoding='utf-8', errors='replace'):
    f = line.split()
    if len(f) != 4 or f[2] != key:
        continue
    theirs = (c.get(f[1], {}) if f[0] == 'c' else p.get(int(f[1]), {})).get(key)
    if theirs is None:
        continue
    d = round(float(f[3]) - theirs, 3)
    if 0.0015 <= abs(d) < limit:
        rows.append((d, f[1], round(float(f[3]), 3), theirs))
print(key, 'small misses:', len(rows))
print('most common differences:', Counter(r[0] for r in rows).most_common(10))
for r in sorted(rows, key=lambda r: -abs(r[0]))[:15]:
    print('  ', r[1], 'mercator', r[2], 'save', r[3], 'diff', r[0])
