"""Compares Mercator's AI threat lists (dump lines `t A B threat V ...`, MERCATOR_THREAT_DUMP=1) with a save's
`ai = { threat = { id value } }` lists. Usage: python threat_check.py <save.eu4> <dump> [befriend]
With `befriend`, compares the dump's `f A B befriend V` lines with the save's `befriend` lists instead."""
import re, statistics, sys, zipfile


LIST = sys.argv[3] if len(sys.argv) > 3 else 'threat'
PREFIX = {'threat': 't', 'befriend': 'f'}[LIST]


def save_threats(path):
    t = zipfile.ZipFile(path).read('gamestate').decode('latin1')
    cs = t.find('\ncountries={')
    blk = t[cs:t.find('\nactive_advisors=', cs)]
    out = {}
    for m in re.finditer(r'\n\t([A-Z][A-Z0-9]{2})=\{\n(.*?)\n\t\}', blk, re.S):
        c = m.group(2)
        i = c.find('\n\t\tai={')
        if i >= 0:
            a = c[i:c.find('\n\t\t}', i)]
            out[m.group(1)] = {x: int(v) for x, v in re.findall(LIST + r'=\{\s*id="(\w+)"\s*value=(-?\d+)', a)}
    return out


def main():
    save = save_threats(sys.argv[1])
    mine = {}
    for line in open(sys.argv[2], encoding='utf-8', errors='replace'):
        f = line.split()
        if f and f[0] == PREFIX:
            mine.setdefault(f[1], {})[f[2]] = int(f[4])
    pairs = exact = within1 = save_only = mine_only = 0
    ratios = []
    for a in set(save) | set(mine):
        s, m = save.get(a, {}), mine.get(a, {})
        for b in set(s) | set(m):
            if b in s and b in m:
                pairs += 1
                exact += s[b] == min(m[b], 400)
                within1 += abs(s[b] - min(m[b], 400)) <= 1
                if s[b]:
                    ratios.append(min(m[b], 400) / s[b])
            elif b in s:
                save_only += 1
            else:
                mine_only += 1
    print(f'pairs {pairs} exact {exact} within1 {within1} save-only {save_only} mine-only {mine_only}'
          f' median mine/save {statistics.median(ratios):.3f}' if ratios else '')


if __name__ == '__main__':
    main()
