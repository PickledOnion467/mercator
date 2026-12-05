# Prints the "advisor" lines of a comparison-mode rolls file (MERCATOR_ROLLS_FILE) from an EU4 save:
#   advisor TAG type skill since female appear
#   hire TAG type skill date
# one per advisor in a country's pool (active_advisors) or seat (the country's advisor ids) at the save's date.
# since: the advisor's own date; appear: the province-history date it was created on (the start's pool: the start date).
# Usage: python rolls_advisors.py <save.eu4>   (zipped or plain text save)
import re, sys, zipfile

def gamestate(path):
    try:
        return zipfile.ZipFile(path).read('gamestate').decode('latin1')
    except zipfile.BadZipFile:
        return open(path, encoding='latin1').read()

d = gamestate(sys.argv[1])
# Advisor definitions live in the provinces' history: <date>={ advisor={ name type skill ... date ... id={ id type=51 } } }
defs = {}
ps = d.find('\nprovinces={'); pe = d.find('\ncountries={', ps)
for m in re.finditer(r'\n\t\t\t(\d+\.\d+\.\d+)=\{\n\t\t\t\tadvisor=\{\n(.*?)\n\t\t\t\t\}', d[ps:pe], re.S):
    body = m.group(2)
    def field(k):
        f = re.search(r'\n\t+' + k + r'=([^\n]+)', '\n' + body)
        return f.group(1).strip('"') if f else None
    ident = re.search(r'id=\{\s*id=(\d+)', body)
    if not ident: continue
    defs[ident.group(1)] = (field('type'), field('skill') or '1', field('date') or m.group(1), 'female=yes' in body, m.group(1), field('hire_date'))
out = []
a0 = d.find('\nactive_advisors={'); a1 = d.find('\n}', a0)
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{(.*?)\n\t\}', d[a0:a1], re.S):
    out += [(m.group(1), i) for i in re.findall(r'id=(\d+)', m.group(2))]
c0 = d.find('\ncountries={'); c1 = d.find('\nactive_advisors=', c0)
seated = set()
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    ids = [(m.group(1), i) for i in re.findall(r'\n\t\tadvisor=\{\n\t\t\tid=(\d+)', m.group(2))]
    out += ids
    seated |= set(ids)
seen = set()
for tag, i in out:
    if i in seen or i not in defs or not defs[i][0]: continue
    seen.add(i)
    t, skill, since, female, appear, hired = defs[i]
    print('advisor', tag, t, skill, since, 1 if female else 0, appear)
    # The advisors in a country's seats at the save's date, with the day the save's AI hired them (hire_date); comparison
    # runs hire them on that day in place of Mercator's AI choice (the AI's advisor budget is not traced).
    if (tag, i) in seated and hired: print('hire', tag, t, skill, hired)
