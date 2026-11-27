import sys, re, collections, statistics
sys.path.insert(0, __import__('os').path.dirname(__file__))
import modifiers as M, calib as c, eu4save as e

def province_local(d, b, key):
    """Local modifiers of a province: buildings and province modifiers (event/static)."""
    total = sum(c.bmod(x, key) for x in c.pbuildings(b))
    for name in re.findall(r'\n\t\tmodifier=\{[^}]*?modifier="(\w+)"', b):
        if name in d.event_modifiers: total += M.modifiers_of(d.event_modifiers[name]).get(key, 0)
    return total

def country_tax(d, P, owner, glob, mode='mult', flat=10.0):
    """Monthly tax: provinces' base_tax x (1 + local + global) x (1 - autonomy), occupied ones excluded, plus a flat
    national tax of `flat` ducats a year x (1 + global)."""
    total = flat * (1 + glob)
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
    errs = []
    for tag, block in C.items():
        led = c.ledger(block)
        if not led or led[0] < 1: continue
        mods, _ = M.country_modifiers(d, M.parse(block), A)
        model = country_tax(d, P, tag, mods['global_tax_modifier'])
        if model <= 0: continue
        errs.append((model / led[0] - 1, tag, led[0], model))
    errs.sort()
    a = [abs(x[0]) for x in errs]
    print('countries', len(errs), 'median |err| %.1f%%' % (100 * statistics.median(a)),
          'within 1%%: %d, 5%%: %d' % (sum(x < .01 for x in a), sum(x < .05 for x in a)))
    for x in errs:
        if x[1] in show: print('  %s actual %.2f model %.2f err %+.1f%%' % (x[1], x[2], x[3], 100 * x[0]))
    return errs
