import sys, re, collections, statistics
sys.path.insert(0, __import__('os').path.dirname(__file__))
import modifiers as M, calib as c, eu4save as e

def province_local(d, b, key):
    """Local modifiers of a province: buildings and province modifiers (event/static)."""
    total = sum(c.bmod(x, key) for x in c.pbuildings(b))
    for name in re.findall(r'\n\t\tmodifier=\{[^}]*?modifier="(\w+)"', b):
        if name in d.event_modifiers: total += M.modifiers_of(d.event_modifiers[name]).get(key, 0)
    return total

def country_tax(d, P, owner, glob, mode='mult', flat=12.0, income=0.0):
    """Monthly tax: provinces' base_tax x (1 + local + global) x (1 - autonomy), occupied ones excluded, plus a flat
    national tax of `flat` ducats a year x (1 + global)."""
    # `income`: flat yearly tax income (global_tax_income: event modifiers, HRE free cities), scaled like the national tax.
    total = (flat + income) * (1 + glob)
    for i, b in P.items():
        if e.owner(b) != owner: continue
        aut = e.num(b, 'local_autonomy') / 100
        local = province_local(d, b, 'local_tax_modifier')
        ctrl = re.search(r'\n\t\tcontroller="(\w+)"', b)
        if ctrl and ctrl.group(1) != owner: continue  # occupied: the owner collects no tax (France 1577: -1.1% with, +19% at -50%)
        base = e.num(b, 'base_tax')
        if mode == 'mult': total += base * (1 + local + glob) * (1 - aut)
        else: total += base * max(0.0, 1 + local + glob - aut)
    return total / 12

def survey(save, show=()):
    d = M.Definitions(); t, P, C = c.load(save); A = M.advisor_index(t)
    hre = hre_tax_income(t, C, P, d)
    print('HRE free cities:', {k: v for k, v in hre.items()})
    errs = []
    for tag, block in C.items():
        led = c.ledger(block)
        if not led or led[0] < 1: continue
        mods, _ = M.country_modifiers(d, M.parse(block), A)
        model = country_tax(d, P, tag, mods['global_tax_modifier'], income=mods['global_tax_income'] + hre.get(tag, 0))
        if model <= 0: continue
        errs.append((model / led[0] - 1, tag, led[0], model))
    errs.sort()
    a = [abs(x[0]) for x in errs]
    print('countries', len(errs), 'median |err| %.1f%%' % (100 * statistics.median(a)),
          'within 1%%: %d, 5%%: %d' % (sum(x < .01 for x in a), sum(x < .05 for x in a)))
    for x in errs:
        if x[1] in show: print('  %s actual %.2f model %.2f err %+.1f%%' % (x[1], x[2], x[3], 100 * x[0]))
    return errs

def hre_tax_income(gamestate_text, C, P, d):
    """Yearly global_tax_income from the HRE: the emperor gets free_cities_in_hre per free city in the Empire, and each
    free city gets free_city_in_hre. A free city is an Empire member (capital province hre=yes) with the free_city reform."""
    emperor = re.search(r'\nempire=\{\s*emperor="(\w+)"', gamestate_text)
    out = {}
    if not emperor: return out
    members = set()
    for tag, block in C.items():
        cap = re.search(r'\n\t\tcapital=(\d+)', block)
        if cap and int(cap.group(1)) in P and 'hre=yes' in P[int(cap.group(1))]: members.add(tag)
    free = [tag for tag in members if re.search(r'"free_city"', C[tag])]
    per_city = M.modifiers_of(d.static['free_cities_in_hre']).get('global_tax_income', 0)
    own = M.modifiers_of(d.static['free_city_in_hre']).get('global_tax_income', 0)
    out[emperor.group(1)] = per_city * len(free)
    for tag in free: out[tag] = out.get(tag, 0) + own
    return out
