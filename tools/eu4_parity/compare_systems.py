"""Set a Mercator game's year log (MERCATOR_YEAR_LOG) beside EU4's study (study_summary.py), year by year.

    python compare_systems.py <mercator years.txt> <eu4 years.txt> [every]

Prints each shared column for the years both have (every `every` years, default 10), EU4 / Mercator and their ratio,
then the mean ratio of each column. This compares the course of two different games (the same rules should give games
of the same character, not the same game): a ratio far from 1 marks a system that Mercator lacks or runs away with.
"""
import sys


def load(path):
	with open(path) as f:
		head = f.readline().split()
		rows = {}
		for line in f:
			parts = line.split()
			if len(parts) == len(head):
				rows[int(parts[0])] = dict(zip(head, parts))
	return head, rows


def number(text):
	try:
		return float(text)
	except ValueError:
		return None


def main():
	head, mercator = load(sys.argv[1])
	_, eu4 = load(sys.argv[2])
	every = int(sys.argv[3]) if len(sys.argv) > 3 else 10
	columns = [c for c in head[1:] if c != 'seconds' and any(number(r[c]) is not None for r in eu4.values())]
	years = sorted(set(mercator) & set(eu4))
	print('year ' + ' '.join(f'{c:>24}' for c in columns))
	ratios = {c: [] for c in columns}
	for y in years:
		cells = []
		for c in columns:
			m, e = number(mercator[y][c]), number(eu4[y][c])
			ratio = m / e if m is not None and e else None
			if ratio is not None:
				ratios[c].append(ratio)
			cells.append(f'{e:>9.0f}/{m:<9.0f}' + (f'{ratio:5.2f}' if ratio is not None else '    -'))
		if (y - years[0]) % every == 0 or y == years[-1]:
			print(f'{y} ' + ' '.join(f'{x:>24}' for x in cells))
	print('mean Mercator / EU4: ' + ', '.join(f'{c} {sum(v) / len(v):.2f}' for c, v in ratios.items() if v))
	print(f'{len(years)} years compared')


if __name__ == '__main__':
	main()
