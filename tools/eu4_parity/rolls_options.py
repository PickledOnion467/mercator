# Prints the "option" and "deity" lines of a comparison-mode rolls file (MERCATOR_ROLLS_FILE) from an EU4 save:
#   option TAG event k
# the AI's option for an event, read from the flag the option sets. Covered: theocracy.1 (theo_*_flag, options 0-7).
# Usage: python rolls_options.py <save.eu4>   (zipped or plain text save)
import re, sys, zipfile

def gamestate(path):
    try:
        return zipfile.ZipFile(path).read('gamestate').decode('latin1')
    except zipfile.BadZipFile:
        return open(path, encoding='latin1').read()

THEOCRACY_1 = ['local_noble', 'foreign_noble', 'merchants_son', 'talented_theologian', 'local_preacher', 'papal_protege',
               'imam_khatib', 'influential_reformer']
d = gamestate(sys.argv[1])
c0 = d.find('\ncountries={'); c1 = d.find('\nactive_advisors=', c0)
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    f = re.search(r'\btheo_(\w+?)_flag=', m.group(2))
    if f and f.group(1) in THEOCRACY_1:
        print('option', m.group(1), 'theocracy.1', THEOCRACY_1.index(f.group(1)))
# deity TAG key: the start's personal deity (Hindu and Norse countries roll one at the start).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    f = re.search(r'\n\t\tpersonal_deity="?(\w+)', m.group(2))
    if f: print('deity', m.group(1), f.group(1))
# marriage A B date: the royal marriages formed after the start (diplomacy's royal_marriage blocks), replayed in comparison runs.
i = d.find('\ndiplomacy={'); j = d.find('\n}', i)
for a, b, date in re.findall(r'royal_marriage=\{\s*first="(\w+)"\s*second="(\w+)"\s*start_date=([\d.]+)', d[i:j]):
    if tuple(int(x) for x in date.split('.')) > (1444, 11, 11): print('marriage', a, b, date)
