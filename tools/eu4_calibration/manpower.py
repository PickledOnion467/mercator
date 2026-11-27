import sys, re, os, statistics
sys.path.insert(0, os.path.dirname(__file__))
import modifiers as M, calib as c, eu4save as e, tax as T

def province_manpower(d, b, owner, statics):
    """Men from one province: base_manpower x BASE_MP_TO_MANPOWER (250) x (1 + local manpower modifiers) x (1 - autonomy)."""
    local = T.province_local(d, b, 'local_manpower_modifier')
    for name in statics(b, owner):
        local += M.modifiers_of(d.static[name]).get('local_manpower_modifier', 0)
    return e.num(b, 'base_manpower') * 250 * (1 + local) * (1 - e.num(b, 'local_autonomy') / 100)

def country_max_manpower(d, P, owner, mods, statics):
    men = sum(province_manpower(d, b, owner, statics) for b in P.values() if e.owner(b) == owner)
    flat = mods['global_manpower'] * 1000
    return (men + flat) * (1 + mods['global_manpower_modifier']) / 1000   # thousands, as saved
