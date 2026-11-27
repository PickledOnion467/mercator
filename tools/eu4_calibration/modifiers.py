"""Sums EU4 modifiers per country from a text gamestate and the installed definitions."""
import os, re, collections
E = r'D:/SteamLibrary/steamapps/common/Europa Universalis IV'
SKIP = {'potential', 'allow', 'trigger', 'ai_will_do', 'chance', 'can_select', 'on_activate', 'on_deactivate', 'effect',
        'removed_effect', 'on_granted', 'on_revoked', 'on_invalid', 'is_valid', 'can_revoke', 'on_cooldown_expires',
        'penalties', 'benefits', 'influence', 'loyalty', 'icon', 'cost', 'mechanics', 'custom_attributes', 'conditional_modifier',
        'on_enabled', 'on_disabled', 'post_removed_effect', 'modifier_by_land_ownership', 'ai'}

def strip(t): return re.sub(r'#[^\n]*', '', t)

def parse(text):
    """Minimal Clausewitz parser: returns list of (key, value) where value is str or list."""
    tokens = re.findall(r'"[^"]*"|[{}=]|[^\s{}=]+', text)
    pos = 0
    def block():
        nonlocal pos
        items = []
        while pos < len(tokens):
            tok = tokens[pos]
            if tok == '}': pos += 1; return items
            if pos + 1 < len(tokens) and tokens[pos + 1] == '=':
                key = tok.strip('"'); pos += 2
                if pos < len(tokens) and tokens[pos] == '{': pos += 1; items.append((key, block()))
                else: items.append((key, tokens[pos].strip('"'))); pos += 1
            elif tok == '{': pos += 1; items.append((None, block()))
            else: items.append((None, tok.strip('"'))); pos += 1
        return items
    return block()

def number(v):
    try: return float(v)
    except (TypeError, ValueError): return None

def modifiers_of(items, inline=True):
    """Numeric modifier entries: inline numbers (when inline) and any `modifier`/`modifiers` sub-blocks."""
    out = collections.Counter()
    for k, v in items:
        if k is None or k in SKIP: continue
        if isinstance(v, list):
            if k in ('modifier', 'modifiers'): out.update(modifiers_of(v, True))
        elif inline:
            n = number(v)
            if n is not None: out[k] += n
    return out

# Mod layers, in load order after the base game: (root, replace_paths). Set with use_mods(); a mod's file replaces the
# same-named file below it, and a replace_path drops everything below it in that folder (as EU4 loads them).
LAYERS = []
# Estate effects scale with loyalty and power (influence). Influence is not saved; on the vanilla 1445 save a mean
# power of 0.3 fitted best (median tax error 2.17%, 188 of 665 countries within 0.5%). Replace with computed influence.
ESTATE_POWER = 0.3

def use_mods(descriptor_paths):
    """Reads EU4 .mod descriptors (path= or archive=, replace_path=) and layers them in the given order."""
    LAYERS.clear()
    for desc in descriptor_paths:
        text = open(desc, encoding='latin-1').read()
        root = re.search(r'^path\s*=\s*"([^"]+)"', text, re.M)
        if not root: continue
        LAYERS.append((root.group(1), [r.rstrip('/') for r in re.findall(r'^replace_path\s*=\s*"([^"]+)"', text, re.M)]))

def files(rel):
    """Resolved .txt files of a folder: name -> path, after mod layering."""
    out = {}
    roots = [(E, [])] + LAYERS
    for root, replaced in roots:
        if rel.rstrip('/') in replaced: out = {}
        d = os.path.join(root, rel)
        if os.path.isdir(d):
            for f in os.listdir(d):
                if f.endswith('.txt'): out[f] = os.path.join(d, f)
    return dict(sorted(out.items()))

def folder(rel):
    out = {}
    for f, path in files(rel).items():
        out.update({k: v for k, v in parse(strip(open(path, encoding='latin-1').read())) if k})
    return out

class Definitions:
    def __init__(self):
        self.ideas = folder('common/ideas')
        self.policies = folder('common/policies')
        self.reforms = folder('common/government_reforms')
        self.privileges = folder('common/estate_privileges')
        self.event_modifiers = folder('common/event_modifiers')
        self.static = folder('common/static_modifiers')
        self.ages = folder('common/ages')
        self.ranks = folder('common/government_ranks')
        self.advisor_types = folder('common/advisortypes')
        self.estates = folder('common/estates')
        # Technology levels in file order (level 0 is the first `technology` block).
        self.tech = {}
        for kind in ('adm', 'dip', 'mil'):
            items = parse(strip(open(files('common/technologies')[kind + '.txt'], encoding='latin-1').read()))
            self.tech[kind] = [v for k, v in items if k == 'technology']
        self.abilities = {}
        for age, items in self.ages.items():
            for k, v in items:
                if k == 'abilities': self.abilities.update({a: b for a, b in v if a})

    def idea_group(self, name, count):
        """Bonuses of the first `count` ideas, plus the start (traditions) and, with all seven, the bonus (ambition)."""
        items = self.ideas.get(name)
        out = collections.Counter()
        if not items: return out
        ideas = [(k, v) for k, v in items if isinstance(v, list) and k not in ('start', 'bonus', 'trigger', 'ai_will_do')]
        for k, v in items:
            if k == 'start': out.update(modifiers_of(v))
            if k == 'bonus' and count >= 7: out.update(modifiers_of(v))
        for k, v in ideas[:count]: out.update(modifiers_of(v))
        return out

def advisor_index(gamestate_text):
    """advisor id -> (type, skill), from the advisor records in province histories."""
    out = {}
    for m in re.finditer(r'advisor=\{\s*name="[^"]*"\s*type=(\w+)\s*skill=(\d+).*?id=\{\s*id=(\d+)', gamestate_text, re.S):
        out[m.group(3)] = (m.group(1), int(m.group(2)))
    return out

def country_modifiers(d, country, advisors=None):
    """country: parsed list of the save's country block. Returns Counter of summed modifiers and a source log."""
    out = collections.Counter(); log = []
    def add(source, mods):
        if mods: out.update(mods); log.append((source, dict(mods)))
    get = lambda key: [v for k, v in country if k == key]
    for groups in get('active_idea_groups'):
        for k, v in groups: add('ideas:' + k, d.idea_group(k, int(float(v))))
    for p in get('active_policy'):
        name = dict((k, v) for k, v in p if k).get('policy')
        if name in d.policies: add('policy:' + name, modifiers_of(d.policies[name]))
    for g in get('government'):
        for k, v in g:
            if k == 'reform_stack':
                for kk, vv in v:
                    if kk == 'reforms':
                        for _, r in vv:
                            if r in d.reforms: add('reform:' + r, modifiers_of(d.reforms[r], inline=False))
    for est in get('estate'):
        for k, v in est:
            if k == 'granted_privileges':
                for _, pair in v:
                    name = pair[0][1] if pair else None
                    if name in d.privileges: add('privilege:' + name, modifiers_of(d.privileges[name], inline=False))
    # Estate loyalty effects (common/estates country_modifier_happy/neutral/angry, by ESTATE_HAPPY_THRESHOLD 60 and
    # ESTATE_ANGRY_THRESHOLD 30). The files say they "scale with loyalty & power"; scaling by loyalty / 100 fitted the
    # 1577 tax ledgers best (median error 7.9% against 8.5% without and 10.1% at full strength). Power is not known.
    for est in get('estate'):
        fields = dict((k, v) for k, v in est if k and not isinstance(v, list))
        kind = fields.get('type'); loyalty = number(fields.get('loyalty')) or 30.0
        if kind not in d.estates: continue
        key = 'country_modifier_happy' if loyalty >= 60 else 'country_modifier_angry' if loyalty < 30 else 'country_modifier_neutral'
        block = dict((k, v) for k, v in d.estates[kind] if k == key).get(key)
        if block: add('estate:%s %s' % (kind, key), collections.Counter({k: v * loyalty / 100 * ESTATE_POWER for k, v in modifiers_of(block).items()}))
    for m in get('modifier'):
        name = dict((k, v) for k, v in m if k).get('modifier')
        if name in d.event_modifiers: add('event:' + name, modifiers_of(d.event_modifiers[name]))
        elif name in d.static: add('static:' + name, modifiers_of(d.static[name]))
    for a in get('active_age_ability'):
        if a in d.abilities: add('age:' + a, modifiers_of(d.abilities[a], inline=False))
    st = number(dict((k, v) for k, v in country if k and not isinstance(v, list)).get('stability'))
    if st:
        key = 'positive_stability' if st > 0 else 'negative_stability'
        add('static:stability x%g' % st, collections.Counter({k: v * abs(st) for k, v in modifiers_of(d.static.get('stability', [])).items()}))
        add('static:' + key + ' x%g' % abs(st), collections.Counter({k: v * abs(st) for k, v in modifiers_of(d.static.get(key, [])).items()}))
    for t in get('technology'):
        levels = dict((k, v) for k, v in t if k)
        for kind in ('adm', 'dip', 'mil'):
            n = int(float(levels.get(kind + '_tech', 0)))
            mods = collections.Counter()
            for level in d.tech[kind][:n + 1]: mods.update(modifiers_of(level))
            add('tech:%s %d' % (kind, n), mods)
    if advisors is not None:
        for a in get('advisor'):
            aid = dict((k, v) for k, v in a if k).get('id')
            if aid in advisors and advisors[aid][0] in d.advisor_types:
                add('advisor:' + advisors[aid][0], modifiers_of(d.advisor_types[advisors[aid][0]], inline=True))
    add('static:base_values', modifiers_of(d.static.get('base_values', [])))
    return out, log
