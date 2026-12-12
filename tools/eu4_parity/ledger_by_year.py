"""A year's income and expenses, EU4 against Mercator, by ledger slot and over all countries.

    python -I ledger_by_year.py <EU4 save_<year>_01_01.eu4> <Mercator MERCATOR_LEDGER_LOG file> <year>

EU4: each country's lastyearincome / lastyearexpense (the twelve months before the save) and treasury. Mercator: the
ledger log's line for that year (the year just ended at 1 January). Prints per slot the totals, the countries booking it
and the totals per 1,000 development, then the treasury spread (median, quartiles, share above 1,000 ducats).
"""
import re
import sys
import zipfile

IN = ['tax', 'prod', 'trade', 'gold', 'tariff', 'vassal', 'harbor', 'subs', 'repar', 'loan', 'gift', 'event', 'spoils',
      'fleet', 'siphon', 'condot', 'know', 'blockade', 'loot']
EX = ['adv_sal', 'interest', 'state', 'harbor', 'subs', 'repar', 'army', 'fleet', 'forts', 'colonial', 'mission',
      'raise_army', 'build_fleet', 'build_fort', 'buildings', 'rebels', 'repaid', 'gift', 'hire_adv', 'events', 'peace',
      'vassal', 'tariffs', 'loyal', 'officers', 'siphon', 'condot', 'corrupt', 'embrace', 'gp', 'know', 'tci']


def eu4(path):
	text = zipfile.ZipFile(path).read('gamestate').decode('latin1')
	start = text.find('\ncountries={')
	out = {}
	for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}', text[start:], re.S):
		body = m.group(2)
		inc = re.search(r'lastyearincome=\{\s*([^}]*)\}', body)
		exp = re.search(r'lastyearexpense=\{\s*([^}]*)\}', body)
		tre = re.search(r'\n\t\ttreasury=(-?[\d.]+)', body)
		dev = re.search(r'\n\t\traw_development=([\d.]+)', body)
		if inc and exp and tre and dev and float(dev.group(1)) > 0:
			out[m.group(1)] = (list(map(float, inc.group(1).split())), list(map(float, exp.group(1).split())),
			                   float(tre.group(1)), float(dev.group(1)))
	return out


def mercator(path, year):
	out = {}
	for line in open(path):
		head, inc, exp = line.split('|')
		f = head.split()
		if int(f[0]) == year:
			out[f[1]] = (list(map(float, inc.split())), list(map(float, exp.split())), float(f[2]), 0.0)
	return out


def spread(values):
	v = sorted(values)
	if not v:
		return 'no countries'
	q = lambda x: v[min(len(v) - 1, int(x * len(v)))]
	return f'median {q(.5):8.0f}  quartiles {q(.25):7.0f} / {q(.75):7.0f}  above 1000: {sum(x > 1000 for x in v) / len(v):5.1%}  total {sum(v):10.0f}'


def main():
	save, log, year = sys.argv[1], sys.argv[2], int(sys.argv[3])
	e, m = eu4(save), mercator(log, year)
	print(f'{year}: EU4 {len(e)} countries, Mercator {len(m)}')
	for kind, names, idx in (('income', IN, 0), ('expense', EX, 1)):
		print(f'== {kind}: slot, EU4 total, Mercator total, Mercator / EU4, countries booking it (EU4 / Mercator)')
		for i, n in enumerate(names):
			et = sum(c[idx][i] for c in e.values() if i < len(c[idx]))
			mt = sum(c[idx][i] for c in m.values() if i < len(c[idx]))
			en = sum(1 for c in e.values() if i < len(c[idx]) and c[idx][i] > 0)
			mn = sum(1 for c in m.values() if i < len(c[idx]) and c[idx][i] > 0)
			if et or mt:
				print(f'{i:2} {n:11} {et:10.1f} {mt:10.1f} {mt / et if et else float("inf"):6.2f} {en:4} {mn:4}')
		print(f'   {"sum":11} {sum(sum(c[idx]) for c in e.values()):10.1f} {sum(sum(c[idx]) for c in m.values()):10.1f}')
	print('treasury EU4      ', spread([c[2] for c in e.values()]))
	print('treasury Mercator ', spread([c[2] for c in m.values()]))


if __name__ == '__main__':
	main()
