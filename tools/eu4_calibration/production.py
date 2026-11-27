import sys, re, os, statistics
sys.path.insert(0, os.path.dirname(__file__))
import modifiers as M, calib as c, eu4save as e, tax as T

def prices(gamestate_text):
    i = gamestate_text.index('\nchange_price={')
    out = {}
    for m in re.finditer(r'\n\t(\w+)=\{\n\t\tcurrent_price=([\d.]+)', gamestate_text[i:i + 200000]):
        out[m.group(1)] = float(m.group(2))
    return out

def country_production(d, P, owner, mods, price):
    """Monthly production: goods produced (0.2 per base production x (1 + trade_goods_size_modifier) + flat
    trade_goods_size) x price x (1 + production efficiency) x (1 - autonomy), occupied provinces excluded."""
    total = 0.0
    eff_global = mods['production_efficiency']
    size_global = mods['trade_goods_size_modifier'] + mods['global_trade_goods_size_modifier']
    for i, b in P.items():
        if e.owner(b) != owner: continue
        ctrl = re.search(r'\n\t\tcontroller="(\w+)"', b)
        if ctrl and ctrl.group(1) != owner: continue
        goods = re.search(r'\n\t\ttrade_goods=(\w+)', b)
        if not goods: continue
        aut = e.num(b, 'local_autonomy') / 100
        size_local = T.province_local(d, b, 'trade_goods_size_modifier')
        flat = T.province_local(d, b, 'trade_goods_size')
        # Manufactories act as 2 goods scaled with the province's goods size: least squares over 60 countries gave
        # 1.998 per manufactory goods unit (the building's modifier says 1.0).
        produced = (e.num(b, 'base_production') * 0.2 + 2 * flat) * (1 + size_local + size_global)
        eff = 1 + eff_global + T.province_local(d, b, 'local_production_efficiency')
        total += produced * price.get(goods.group(1), 0) * eff * (1 - aut)
    return total / 12

def survey(save, show=()):
    d = M.Definitions(); t, P, C = c.load(save); A = M.advisor_index(t); price = prices(t)
    errs = []
    for tag, b in C.items():
        led = c.ledger(b)
        if not led or led[1] < 1: continue
        mods, _ = M.country_modifiers(d, M.parse(b), A)
        model = country_production(d, P, tag, mods, price)
        errs.append((model / led[1] - 1, tag, led[1], model, mods['production_efficiency']))
    errs.sort(); a = [abs(x[0]) for x in errs]
    print('countries', len(errs), 'median |err| %.1f%%' % (100 * statistics.median(a)),
          'within 1%%: %d, 2%%: %d, 5%%: %d, 10%%: %d' % tuple(sum(x < l for x in a) for l in (.01, .02, .05, .1)))
    for x in errs:
        if x[1] in show: print('  %s actual %.2f model %.2f err %+.1f%% eff %.2f' % (x[1], x[2], x[3], 100 * x[0], x[4]))
    return errs
