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
        # Option j (index 9, "Let the Lottery decide!") sets the same flags from a random_list but changes no estate
        # loyalty. Told apart for the Merchant's Son, whose option c gives burghers +15 and church -15: a save whose
        # burghers are not well above the church took the lottery (1445 save: WBG, church 31.3 burghers 30.7).
        loyalty = dict(re.findall(r'estate=\{\s*type="?(\w+)"?\s*loyalty=([\d.]+)', m.group(2)))
        lottery = f.group(1) == 'merchants_son' and 'estate_church' in loyalty and 'estate_burghers' in loyalty and             float(loyalty['estate_burghers']) - float(loyalty['estate_church']) < 15
        print('option', m.group(1), 'theocracy.1', 9 if lottery else THEOCRACY_1.index(f.group(1)))
# deity TAG key: the start's personal deity (Hindu and Norse countries roll one at the start).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    f = re.search(r'\n\t\tpersonal_deity="?(\w+)', m.group(2))
    if f: print('deity', m.group(1), f.group(1))
# marriage A B date: the royal marriages formed after the start (diplomacy's royal_marriage blocks), replayed in comparison runs.
i = d.find('\ndiplomacy={'); j = d.find('\n}', i)
for a, b, date in re.findall(r'royal_marriage=\{\s*first="(\w+)"\s*second="(\w+)"\s*start_date=([\d.]+)', d[i:j]):
    if tuple(int(x) for x in date.split('.')) > (1444, 11, 11): print('marriage', a, b, date)
# transfer A B date: transfers of trade power agreed after the start (diplomacy's transfer_trade_power blocks).
for a, b, date in re.findall(r'transfer_trade_power=\{\s*amount=[\d.]+\s*(?:is_enforced=\w+\s*)?first="(\w+)"\s*second="(\w+)"\s*start_date=([\d.]+)', d[i:j]):
    if tuple(int(x) for x in date.split('.')) > (1444, 11, 11): print('transfer', a, b, date)
# goods PROVINCE key: the save's good for each province whose history has trade_goods = unknown (rolled at the start).
# Needs the EU4 install: python rolls_options.py <save> <EU4 folder>
if len(sys.argv) > 2:
    import os
    hist = os.path.join(sys.argv[2], 'history', 'provinces')
    unknown = set()
    for name in os.listdir(hist):
        if re.search(r'trade_goods\s*=\s*unknown', open(os.path.join(hist, name), encoding='latin1').read()):
            unknown.add(re.match(r'(\d+)', name).group(1))
    ps = d.find('\nprovinces={'); pe = d.find('\ncountries={', ps)
    for m in re.finditer(r'\n-(\d+)=\{(.*?)\n\t\}', d[ps:pe], re.S):
        g = re.search(r'\n\t\ttrade_goods=(\w+)', m.group(2))
        if g and m.group(1) in unknown: print('goods', m.group(1), g.group(1))
# aipersonality TAG key: the AI personality drawn at the start (ai={ personality="..." }).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    f = re.search(r'\n\t\tai=\{.*?\n\t\t\tpersonality="(\w+)"', m.group(2), re.S)
    if f and f.group(1) != "nopersonality": print("aipersonality", m.group(1), f.group(1))
# rival TAG OTHER date: the rivals the AI chose (rival={ country date }), for their power projection (has_rival).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    for other, date in re.findall(r'\n\t\trival=\{\s*country="(\w+)"\s*date=([\d.]+)', m.group(2)):
        print('rival', m.group(1), other, date)
# death TAG date adm dip mil heirless: a ruler who died after the start (a monarch={ } entry in the country's history
# dated after 1444.11.11; a republic's are elections and are left out), with the new ruler's skills. heirless is 1 when
# the new ruler is not the last heir the history names before that date (the heir died first: Athens, Loango).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    gov = re.search(r'\n\t\tgovernment=\{.*?government="?(\w+)', m.group(2), re.S)
    if gov and gov.group(1) == 'republic': continue
    h = m.group(2).find('\n\t\thistory={')
    if h < 0: continue
    hist = m.group(2)[h:m.group(2).find('\n\t\t}', h)]
    heir = None
    for date, body in re.findall(r'\n\t\t\t(\d+\.\d+\.\d+)=\{(.*?)\n\t\t\t\}', hist, re.S):
        mon = re.search(r'\n\t\t\t\tmonarch=\{(.*?)\n\t\t\t\t\}', body, re.S)
        if mon and tuple(int(x) for x in date.split('.')) > (1444, 11, 11):
            sk = [re.search(r'\b' + k + r'=(\d+)', mon.group(1)) for k in ('ADM', 'DIP', 'MIL')]
            new_id = re.search(r'id=(\d+)', mon.group(1))
            heirless = 1 if heir and new_id and new_id.group(1) != heir else 0
            print('death', m.group(1), date, *[s.group(1) if s else -1 for s in sk], heirless)
        h2 = re.search(r'\n\t\t\t\their=\{\s*id=\{\s*id=(\d+)', body)
        if h2: heir = h2.group(1)
# Summon the diet (estate_privileges_and_agendas_events.3): the estate the AI chose, as "option TAG event k" (the
# event's options in order: one per estate, start_estate_agenda), from the estate with a completed agenda
# (num_of_estate_agendas_completed) or the save's active_agenda; and "agenda TAG key auto": the active agenda (auto 0: the
# AI did not get the auto-completion flag) or "-" with auto 1 for a completed one whose agenda the save does not name.
DIET_ESTATES = ['estate_brahmins', 'estate_church', 'estate_maratha', 'estate_rajput', 'estate_nobles', 'estate_burghers',
                'estate_jains', 'estate_vaisyas', 'estate_cossacks', 'estate_nomadic_tribes', 'estate_dhimmi',
                'estate_janissaries', 'estate_eunuchs', 'estate_qizilbash', 'estate_ghulams']
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    if 'summon_the_diet_counter' not in m.group(2): continue
    act = re.search(r'\n\t\tactive_agenda=\{\s*agenda="(\w+)"\s*estate="(\w+)"', m.group(2))
    done = [e for e, blk in re.findall(r'\n\t\testate=\{\s*type="(\w+)"(.*?)\n\t\t\}', m.group(2), re.S) if 'num_of_estate_agendas_completed' in blk]
    if act and act.group(2) in DIET_ESTATES:
        print('option', m.group(1), 'estate_privileges_and_agendas_events.3', DIET_ESTATES.index(act.group(2)))
        print('agenda', m.group(1), act.group(1), 0)
    elif len(done) == 1 and done[0] in DIET_ESTATES:
        print('option', m.group(1), 'estate_privileges_and_agendas_events.3', DIET_ESTATES.index(done[0]))
        print('agenda', m.group(1), '-', 1)
# stability TAG level: a stability above 0 that the AI bought with administrative power (the start's history sets none
# above 0 in 1444; a level the save holds above 0 is taken as bought).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    st = re.search(r'\n\t\tstability=([-\d.]+)', m.group(2))
    if st and float(st.group(1)) > 0: print('stability', m.group(1), int(float(st.group(1))))
    # stabilityloss TAG level: a negative stability (random events or a ruler's death in play).
    if st and float(st.group(1)) < 0: print('stabilityloss', m.group(1), int(float(st.group(1))))
# cult TAG key: the fetishist cult or dreamtime story the save's AI picked (fetishist_cult), applied from the start.
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    f = re.search(r'\n\t\tfetishist_cult="?(\w+)', m.group(2))
    if f: print('cult', m.group(1), f.group(1))
# autonomy TAG province date: a province the save's AI lowered the autonomy of (its autonomy_decreased modifier and the
# modifier's end date; the command's day is that date less AUTONOMY_CHANGE_DURATION).
p0 = d.find('\nprovinces={'); p1 = d.find('\ncountries={', p0)
for m in re.finditer(r'\n-(\d+)=\{\n(.*?)(?=\n-\d+=\{\n|\Z)', d[p0:p1], re.S):
    a = re.search(r'modifier="autonomy_decreased"\s*date=([\d.]+)', m.group(2))
    o = re.search(r'\n\t\towner="(\w+)"', m.group(2))
    if a and o: print('autonomy', o.group(1), m.group(1), a.group(1))
# debase TAG: a country whose save holds debase_recharge_need (it debased its currency in play).
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    if re.search(r'\n\t\tdebase_recharge_need=', m.group(2)): print('debase', m.group(1))
# player TAG: the save's player country (the AI's privilege grants and maintenance cuts are not its).
pl = re.search(r'\nplayers_countries=\{\s*"[^"]*"\s*"(\w+)"', d)
if pl: print('player', pl.group(1))
# mothball TAG province: a fort the save holds mothballed (mothball_status=2).
for m in re.finditer(r'\n-(\d+)=\{\n(.*?)(?=\n-\d+=\{\n|\Z)', d[p0:p1], re.S):
    o = re.search(r'\n\t\towner="(\w+)"', m.group(2))
    if o and re.search(r'\n\t\tmothball_status=2', m.group(2)): print('mothball', o.group(1), m.group(1))
# recruit TAG province date unittype: a regiment or ship the save's AI began. Who recruits is decided by the AI's budget
# funds (country +0x404 - +0x410), whose writer is not found statically, so comparison runs replay it.
#  - Units still being built: the province's military_construction (start_date, type).
#  - Units already finished: the cost in lastyearexpense slot 11 (raise army) or 12 (build fleet) that no construction
#    accounts for. That table holds only one-offs before 1 January (1445 save: every construction begun in January is
#    missing from it, every earlier one is in it), so later constructions are left out of the sum. Each finished unit is
#    begun on 1 December in the capital, of the country's own construction type, else "-" (its basic infantry or
#    galley) at 10 ducats a unit (inferred: the earliest construction still running began 8 December, and a regiment
#    takes about 57 days).
start = re.search(r'\nstart_date="?([\d.]+)', d)
start = tuple(map(int, start.group(1).split('.'))) if start else (1444, 11, 11)
def ymd(s): return tuple(map(int, s.split('.')))
building = {}
for m in re.finditer(r'\n-(\d+)=\{\n(.*?)(?=\n-\d+=\{\n|\Z)', d[p0:p1], re.S):
    for b in re.findall(r'military_construction=\{(.*?)\n\t\t\}', m.group(2), re.S):
        f = dict(re.findall(r'\n\t\t\t(\w+)="?([^"\n]+)', b))
        if 'start_date' in f and ymd(f['start_date']) >= start:
            building.setdefault(f['country'], []).append((f['start_date'], m.group(1), f['type'], float(f['cost']), int(f['total']) > 200))
for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
    tag, body = m.group(1), m.group(2)
    for date, prov, unit, cost, ship in building.get(tag, []): print('recruit', tag, prov, date, unit)
    le = re.search(r'lastyearexpense=\{\s*([^}]*)\}', body)
    cap = re.search(r'\n\t\tcapital=(\d+)', body)
    if not le or not cap: continue
    spent = list(map(float, le.group(1).split()))
    for slot, ship in ((11, False), (12, True)):
        if slot >= len(spent) or spent[slot] <= 0: continue
        mine = [x for x in building.get(tag, []) if x[4] == ship]
        rest = spent[slot] - sum(x[3] for x in mine if ymd(x[0]) < (start[0] + 1, 1, 1))
        if rest < 0.5: continue
        unit, cost = (mine[0][2], mine[0][3]) if mine else ('-ship' if ship else '-', 10.0)
        for _ in range(max(1, round(rest / cost))): print('recruit', tag, cap.group(1), '%d.12.1' % start[0], unit)
# eventmod TAG name date: a country or ruler modifier an event gives (add_country_modifier / add_ruler_modifier in the
# install's events/) that the save's country holds, with its end date (-1.1.1: no end). Needs the EU4 folder.
if len(sys.argv) > 2:
    import glob
    from_events = set()
    for f in glob.glob(os.path.join(sys.argv[2], 'events', '*.txt')):
        for e in re.finditer(r'add_(?:country|ruler)_modifier\s*=\s*\{[^}]*?name\s*=\s*"?(\w+)', open(f, encoding='latin1').read()):
            from_events.add(e.group(1))
    for m in re.finditer(r'\n\t([A-Z0-9]{3})=\{\n(.*?)(?=\n\t[A-Z0-9]{3}=\{\n|\Z)', d[c0:c1], re.S):
        for mm in re.finditer(r'\n\t\tmodifier=\{\s*modifier="(\w+)"\s*date=([-\d.]+)', m.group(2)):
            if mm.group(1) in from_events: print('eventmod', m.group(1), mm.group(1), mm.group(2))
    # eventsource name: every modifier an event gives; comparison runs give these only where the save holds them.
    for name in sorted(from_events): print('eventsource', '---', name)
