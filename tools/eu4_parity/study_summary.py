"""Yearly statistics of an EU4 observer study (tools/eu4_study/run_observer_study.ps1), in the columns of Mercator's
MERCATOR_YEAR_LOG, so a Mercator game can be set beside EU4's (compare_systems.py).

    python study_summary.py <archive dir> <out prefix>

Reads every save_<year>_01_01.eu4 (zip with a text gamestate) and writes
  <prefix>-years.txt   year wars wars_started owned alliances treasury development regiments force_limit over_limit
                       decisions bad_treasury seconds (force_limit, over_limit, decisions and seconds are not in a save: NA)
  <prefix>-events.txt  wars started and ended, alliances, royal marriages and loans, one line each with the year seen.
A missing year (the study's 1491 - 1584 gap) is skipped, not filled in.
"""
import re
import sys
import zipfile
from pathlib import Path

DATE = re.compile(r'^\t\t(\d+)\.(\d+)\.(\d+)=\{', re.M)


def top_block(text, key):
	"""The body of the top-level block `key={` ... matching `\n}`."""
	i = text.find('\n' + key + '={\n')
	if i < 0:
		return ''
	j = text.find('\n}', i + 1)
	return text[i + len(key) + 4:j]


def blocks(text, key, indent):
	"""Every `<indent>key={` block body at that indent level."""
	open_ = '\n' + indent + key + '={'
	close = '\n' + indent + '}'
	out, i = [], text.find(open_)
	while i >= 0:
		j = text.find(close, i + len(open_))
		out.append(text[i + len(open_):j])
		i = text.find(open_, j)
	return out


def value(body, key, indent='\t\t'):
	m = re.search('\n' + indent + key + r'=("?)([^"\n]*)\1', body)
	return m.group(2) if m else None


def countries(text):
	body = top_block(text, 'countries')
	for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{', body):
		end = body.find('\n\t}', m.end())
		yield m.group(1), body[m.end():end]


def wars(text, key):
	for body in blocks(text, key, ''):
		name = value(body, 'name', '\t') or '?'
		dates = DATE.findall(body)
		start = '.'.join(dates[0]) if dates else '?'
		end = '.'.join(dates[-1]) if dates else '?'
		attackers = re.findall(r'add_attacker="(\w+)"', body)
		defenders = re.findall(r'add_defender="(\w+)"', body)
		yield name, start, end, attackers[:1], defenders[:1]


def summarise(path):
	text = zipfile.ZipFile(path).read('gamestate').decode('latin-1')
	year = int(re.search(r'save_(\d+)_', path.name).group(1))
	owned = treasury = development = regiments = bad = 0
	loans = []
	for tag, body in countries(text):
		cities = value(body, 'num_of_cities')
		if not cities or int(cities) <= 0:
			continue
		owned += 1
		t = float(value(body, 'treasury') or 0)
		treasury += t
		if t != t:
			bad += 1
		development += float(value(body, 'raw_development') or 0)
		regiments += body.count('\n\t\t\tregiment={')
		loans += [(tag, value(loan, 'amount', '\t\t\t')) for loan in blocks(body, 'loan', '\t\t')]
	diplomacy = top_block(text, 'diplomacy')
	alliances = [(value(b, 'first', '\t\t'), value(b, 'second', '\t\t'), value(b, 'start_date', '\t\t')) for b in blocks(diplomacy, 'alliance', '\t')]
	marriages = [(value(b, 'first', '\t\t'), value(b, 'second', '\t\t'), value(b, 'start_date', '\t\t')) for b in blocks(diplomacy, 'royal_marriage', '\t')]
	active = list(wars(text, 'active_war'))
	ended = list(wars(text, 'previous_war'))
	return dict(year=year, owned=owned, treasury=treasury, development=development, regiments=regiments, bad=bad,
		alliances=alliances, marriages=marriages, loans=loans, active=active, ended=ended)


def main():
	archive, prefix = Path(sys.argv[1]), sys.argv[2]
	saves = sorted(archive.glob('save_*_01_01.eu4'))
	seen_wars, seen_ended, seen_alliances, seen_marriages = set(), set(), set(), set()
	with open(prefix + '-years.txt', 'w') as years, open(prefix + '-events.txt', 'w') as events:
		years.write('year wars wars_started owned alliances treasury development regiments force_limit over_limit decisions bad_treasury seconds\n')
		previous_year = None
		for save in saves:
			s = summarise(save)
			y = s['year']
			if previous_year is not None and y != previous_year + 1:
				events.write(f'# gap: no saves from {previous_year + 1} to {y - 1}\n')
			all_wars = s['active'] + s['ended']
			started = sum(1 for w in all_wars if w[1].split('.')[0] == str(y - 1))
			for w in s['active']:
				if (w[0], w[1]) not in seen_wars:
					seen_wars.add((w[0], w[1]))
					events.write(f'{y} war_started {w[1]} {",".join(w[3])} vs {",".join(w[4])} "{w[0]}"\n')
			for w in s['ended']:
				if (w[0], w[1]) not in seen_ended:
					seen_ended.add((w[0], w[1]))
					if y != int(saves[0].name.split('_')[1]):
						events.write(f'{y} war_ended {w[1]} - {w[2]} {",".join(w[3])} vs {",".join(w[4])} "{w[0]}"\n')
			for a in s['alliances']:
				if a not in seen_alliances:
					seen_alliances.add(a)
					events.write(f'{y} alliance {a[0]} {a[1]} {a[2]}\n')
			for m in s['marriages']:
				if m not in seen_marriages:
					seen_marriages.add(m)
					events.write(f'{y} royal_marriage {m[0]} {m[1]} {m[2]}\n')
			events.write(f'{y} loans {len(s["loans"])} total {sum(float(a or 0) for _, a in s["loans"]):.1f}\n')
			years.write(f'{y} {len(s["active"])} {started} {s["owned"]} {len(s["alliances"])} {s["treasury"]:.1f} '
				f'{s["development"]:.0f} {s["regiments"]} NA NA NA {s["bad"]} NA\n')
			previous_year = y


if __name__ == '__main__':
	main()
