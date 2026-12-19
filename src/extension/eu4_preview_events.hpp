#pragma once
#include <atomic>
// Event state used by events and decisions: country flags and timed country modifiers (EU4 set_country_flag /
// clr_country_flag / has_country_flag, add_country_modifier / remove_country_modifier / has_country_modifier). The
// modifiers' effects come from common/event_modifiers (catalog.named_modifiers) and are added to the country's
// start_modifiers while they last.
#include <string_view>
#include "world_preview_catalog.hpp"
#include <chrono>
#include <mutex>
#include <execution>
#include <numeric>
#include <thread>
#include "eu4_preview_economy.hpp"
#include "eu4_preview_scripted_functions.hpp"
#include "eu4_preview_war.hpp"
#include "eu4_preview_ai_attitude.hpp"
#include "mercator/eu4/script.hpp"
#include <map>
#include <optional>
#include <random>
#include <set>
#include <tuple>

namespace extension {
using namespace std::string_view_literals;
namespace {
inline bool preview_has_country_flag(preview_country const& c, std::string_view flag) {
	return std::ranges::find(c.flags, flag) != c.flags.end();
}
inline void preview_set_country_flag(preview_country& c, std::string_view flag) {
	if(!preview_has_country_flag(c, flag)) c.flags.emplace_back(flag);
}
// Script variables: set_variable, change_variable, subtract_variable, multiply_variable, divide_variable (effects) and
// check_variable (at least), is_variable_equal (triggers), in a country or a province scope. EU4 keeps script numbers in
// fixed point, 1000 = 1.0 (docs/EU4_DECOMPILED_RULES.md), so a variable is a whole number of thousandths: exact, and the
// same on every machine. An unset variable reads 0. The forms: { which = A value = N }, { which = A which = B } (B another
// variable of this scope, or a scope word or tag: A in that country) and the short { A = N } / { A = B }.
// Not traced in eu4.exe: the rounding of a literal with more than three decimals (here to the nearest thousandth),
// the width (here 64 bits), overflow, and division by zero (here: the variable is left as it is).
inline int64_t preview_script_fixed(double v) { return std::llround(v * 1000.0); }
struct preview_variable_operands {
	std::string name, other; // other: the second `which` (or the short form's value when it is not a number)
	std::optional<int64_t> literal;
	bool valid() const { return !name.empty() && (literal || !other.empty()); }
};
inline bool preview_is_script_number(std::string_view v) {
	if(v.empty()) return false;
	size_t i = v[0] == '-' || v[0] == '+' ? 1 : 0;
	bool digit = false;
	for(; i < v.size(); ++i) {
		if(std::isdigit(static_cast<unsigned char>(v[i]))) digit = true;
		else if(v[i] != '.') return false;
	}
	return digit;
}
inline preview_variable_operands preview_variable_operands_of(mercator::eu4::script::Document const& doc, uint32_t block) {
	preview_variable_operands out;
	unsigned children = 0;
	for(auto part = doc.nodes[block].first_child; part; part = doc.nodes[part].next_sibling) {
		auto const& n = doc.nodes[part];
		++children;
		if(n.block) return {};
		std::string v = n.value;
		std::erase(v, '"');
		if(n.key == "which"sv) (out.name.empty() ? out.name : out.other) = v;
		else if(n.key == "value"sv) { if(!preview_is_script_number(v)) return {}; out.literal = preview_script_fixed(std::atof(v.c_str())); }
		else if(children == 1 && !n.next_sibling) {
			out.name = n.key;
			if(preview_is_script_number(v)) out.literal = preview_script_fixed(std::atof(v.c_str()));
			else out.other = v;
		} else return {};
	}
	if(out.literal && !out.other.empty()) return {};
	return out;
}
inline void preview_clear_country_flag(preview_country& c, std::string_view flag) {
	std::erase(c.flags, std::string(flag));
}
inline bool preview_has_country_modifier(preview_country const& c, std::string_view name) {
	return std::ranges::any_of(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
}
// Adds a modifier for `days` days from `today` (a sys::date value; days < 0 is permanent). Re-adding one the country
// has extends it, as EU4 does.
inline bool preview_add_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name, preview_day today, int days) {
	if(country >= catalog.countries.size()) return false;
	const auto definition = catalog.named_modifiers.find(std::string(name));
	if(definition == catalog.named_modifiers.end()) return false;
	auto& c = catalog.countries[country];
	const preview_day until = days < 0 ? 0 : preview_day(std::min<int>(INT_MAX, today + days));
	for(auto& m : c.timed_modifiers)
		if(m.name == name) { if(m.until && (!until || until > m.until)) m.until = until; return true; }
	c.timed_modifiers.push_back({std::string(name), until});
	for(auto const& [key, value] : definition->second) c.start_modifiers[key] += value;
	return true;
}
inline void preview_remove_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	const auto found = std::ranges::find_if(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
	if(found == c.timed_modifiers.end()) return;
	if(const auto definition = catalog.named_modifiers.find(found->name); definition != catalog.named_modifiers.end())
		for(auto const& [key, value] : definition->second) c.start_modifiers[key] -= value;
	c.timed_modifiers.erase(found);
	// A modifier bound to a disaster (add_disaster_modifier) that goes early leaves no binding behind.
	std::erase_if(c.disaster_modifiers, [&](auto const& m) { return m.second == name; });
}
// Daily: modifiers whose time is up are removed.
inline void preview_expire_country_modifiers(preview_catalog& catalog, preview_day today) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		std::vector<std::string> done;
		for(auto const& m : catalog.countries[id].timed_modifiers) if(m.until && m.until <= today) done.push_back(m.name);
		for(auto const& name : done) preview_remove_country_modifier(catalog, unsigned(id), name);
	}
}
// Triggers evaluated during play (events, decisions): the script node's children are ANDed, with the country as
// scope. Handled: AND / OR / NOT, tag, has_country_flag, has_global_flag (none are set), has_dlc, is_year, religion,
// religion_group, primary_culture, culture_group, government, technology_group, has_country_modifier, has_reform,
// exists, is_at_war, owns, capital, any_owned_province (with development, base_tax/production/manpower,
// province_id, is_capital). Anything else is undecided (nullopt), and an undecided trigger never fires an event.
struct preview_trigger_scope {
	preview_catalog const* catalog = nullptr;
	unsigned country = 0;
	int year = 1444;
	uint16_t province = 0; // a province scope (any_owned_province), 0 for the country
	unsigned root = 0, from = 0; // ROOT (0: the first country scope) and FROM (0: none)
	unsigned prev = 0; // PREV: the country scope this one was entered from (0: none, or a province)
	// A province ROOT (a rebel type's spawn_chance, GetMostLikelyRebel FUN_140a93950): culture and religion triggers
	// with ROOT compare with this province's. 0: ROOT is the country `root`.
	uint16_t root_province = 0;
};
// The country a scope word or tag names: ROOT, FROM, THIS (the current country, or a province's owner), a tag (0 when the
// tag does not exist). PREV and event targets are not resolved (nullopt).
// The ruler's and heir's religion and culture (preview_country: empty keys follow the state religion / primary culture).
inline std::string const& preview_ruler_religion(preview_country const& c) { return c.ruler_religion_key.empty() ? c.religion_key : c.ruler_religion_key; }
inline std::string const& preview_heir_religion(preview_country const& c) { return c.heir_religion_key.empty() ? c.religion_key : c.heir_religion_key; }
inline std::string const& preview_ruler_culture(preview_country const& c) { return c.ruler_culture_key.empty() ? c.culture_key : c.ruler_culture_key; }
inline std::string const& preview_heir_culture(preview_country const& c) { return c.heir_culture_key.empty() ? c.culture_key : c.heir_culture_key; }
inline std::optional<unsigned> preview_scope_country(preview_trigger_scope const& scope, std::string_view word) {
	auto const& catalog = *scope.catalog;
	// Scope words are case-insensitive in scripts (`root`, `Root`).
	if(word == "root"sv || word == "Root"sv) word = "ROOT";
	else if(word == "from"sv || word == "From"sv) word = "FROM";
	else if(word == "this"sv || word == "This"sv) word = "THIS";
	else if(word == "prev"sv || word == "Prev"sv) word = "PREV";
	if(word == "ROOT"sv) return scope.root ? scope.root : scope.country;
	if(word == "FROM"sv) return scope.from ? std::optional<unsigned>(scope.from) : std::nullopt;
	if(word == "THIS"sv) return scope.province ? (scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u) : scope.country;
	if(word.starts_with("event_target:")) {
		const auto found = catalog.event_targets.find(std::string(word.substr(13)));
		if(found == catalog.event_targets.end()) return std::nullopt;
		if(found->second.second) return found->second.second < catalog.owners.size() ? catalog.owners[found->second.second] : 0u;
		return found->second.first;
	}
	if(word == "PREV"sv) return scope.prev ? std::optional<unsigned>(scope.prev) : std::nullopt;
	// owner / controller: a province scope's owner or controller (`is_core = owner`, `religion = owner` in rebel types'
	// spawn_chance); undecided in a country scope.
	if(word == "owner"sv || word == "controller"sv) {
		if(!scope.province) return std::nullopt;
		auto const& list = word == "owner"sv ? catalog.owners : catalog.controllers;
		return scope.province < list.size() ? list[scope.province] : 0u;
	}
	const auto found = catalog.tag_index.find(std::string(word));
	return found == catalog.tag_index.end() ? 0u : found->second;
}
// A scope's script variables: the province's in a province scope, else the country's (nullptr: no such scope).
inline std::map<std::string, int64_t, std::less<>> const* preview_variables_in(preview_catalog const& catalog, unsigned country, uint16_t province) {
	if(province) return province < catalog.province_profiles.size() ? &catalog.province_profiles[province].variables : nullptr;
	return country && country < catalog.countries.size() ? &catalog.countries[country].variables : nullptr;
}
inline int64_t preview_variable_value(std::map<std::string, int64_t, std::less<>> const& variables, std::string_view name) {
	const auto found = variables.find(name);
	return found == variables.end() ? 0 : found->second;
}
// The second operand of a variable trigger or effect: the number, another variable of this scope, or the first
// variable in the country a scope word or tag names (THIS: this scope). Nothing when that scope is not known here (PREV
// outside a nested country scope, an unsaved event target, a tag that is not a country now).
inline std::optional<int64_t> preview_variable_operand(preview_trigger_scope const& scope, preview_variable_operands const& ops) {
	if(ops.literal) return *ops.literal;
	auto const& catalog = *scope.catalog;
	const auto* here = preview_variables_in(catalog, scope.country, scope.province);
	if(!here) return std::nullopt;
	const std::string_view word = ops.other;
	if(word == "THIS"sv || word == "this"sv || word == "This"sv) return preview_variable_value(*here, ops.name);
	const bool scope_word = word == "ROOT"sv || word == "root"sv || word == "Root"sv || word == "FROM"sv || word == "from"sv || word == "From"sv ||
		word == "PREV"sv || word == "prev"sv || word == "Prev"sv || word.starts_with("event_target:");
	if(scope_word || catalog.tag_index.contains(ops.other)) {
		const auto country = preview_scope_country(scope, word);
		if(!country || !*country || *country >= catalog.countries.size()) return std::nullopt;
		return preview_variable_value(catalog.countries[*country].variables, ops.name);
	}
	return preview_variable_value(*here, word);
}
// Patriarch authority (religions with has_patriarchs): 0-1. The static modifier patriarch_authority_global scales with it
// on the country; patriarch_authority_local (local_unrest) in its provinces of its religion (preview_province_unrest; its
// local_manpower_modifier is not modelled). Start values: 0 (the 1444 save has MOS 0.1, NOV, MOL and WAL 0.05 two days
// in, from a source not identified).
// Horde unity (instead of legitimacy) needs The Cossacks: the game's own script gives add_horde_unity only with has_dlc = "The
// Cossacks" and steppe_horde, else stability (steppe_flavor.txt). The 1445 save (6 DLCs, no Cossacks) has its hordes at
// legitimacy 100, horde unity 0; the 1444 save (21 DLCs) at horde unity 100, legitimacy 0.
inline bool preview_uses_horde_unity(preview_catalog const& catalog, preview_country const& c) {
	return std::ranges::find(c.reform_keys, std::string("steppe_horde")) != c.reform_keys.end() &&
		std::ranges::find(catalog.active_dlcs, std::string("The Cossacks")) != catalog.active_dlcs.end();
}
inline bool preview_has_patriarchs(preview_catalog const& catalog, preview_country const& c) {
	return catalog.religion_uses.contains(c.religion_key + ":has_patriarchs");
}
inline void preview_sync_patriarch(preview_catalog const& catalog, preview_country& c) {
	const double share = preview_has_patriarchs(catalog, c) ? c.patriarch_authority : 0.0;
	if(share == c.patriarch_applied) return;
	if(const auto terms = catalog.named_modifiers.find("patriarch_authority_global"); terms != catalog.named_modifiers.end())
		for(auto const& [key, value] : terms->second) c.start_modifiers[key] += (share - c.patriarch_applied) * value;
	c.patriarch_applied = share;
}
// Yearly: + yearly_patriarch_authority (the devotion static modifier and others).
inline void preview_patriarch_year(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		if(!c.owned) continue;
		if(preview_has_patriarchs(catalog, c))
			c.patriarch_authority = std::clamp(c.patriarch_authority + preview_country_modifier(c, "yearly_patriarch_authority"), 0.0, 1.0);
		preview_sync_patriarch(catalog, c);
	}
}
// Government mechanic powers (common/government_mechanics; the format per its readme.txt).
inline preview_catalog::gov_power_def const* preview_gov_power_def(preview_catalog const& catalog, std::string const& mechanic, std::string const& power) {
	const auto found = catalog.gov_power_index.find(mechanic + "|" + power);
	return found == catalog.gov_power_index.end() ? nullptr : &catalog.gov_power_defs[found->second];
}
inline bool preview_has_mechanic(preview_country const& c, std::string const& mechanic) {
	return std::ranges::find(c.government_attributes, "mechanic:" + mechanic) != c.government_attributes.end();
}
inline double preview_gov_power(preview_country const& c, preview_catalog::gov_power_def const& d) {
	const auto found = c.gov_powers.find(d.mechanic + "|" + d.power);
	return found == c.gov_powers.end() ? d.start : found->second;
}
inline bool preview_at_war_with(preview_catalog const& catalog, unsigned a, unsigned b) {
	return std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return preview_list_has(w.attackers, a) ? preview_list_has(w.defenders, b) || (preview_list_has(w.attackers, b) && preview_list_has(w.defenders, a))
			: preview_list_has(w.defenders, a) && preview_list_has(w.attackers, b);
	});
}
// The number of its government's reform levels a country has filled, in order (`reform_level`).
inline size_t preview_reform_levels_filled(preview_catalog const& catalog, preview_country const& c) {
	const auto levels = catalog.reform_levels.find(c.government_key);
	if(levels == catalog.reform_levels.end()) return 0;
	size_t filled = 0;
	for(auto const& level : levels->second) {
		if(std::ranges::find(c.vacant_reform_levels, filled) == c.vacant_reform_levels.end() &&
				!std::ranges::any_of(level, [&](std::string const& r) { return std::ranges::find(c.reform_keys, r) != c.reform_keys.end(); })) break;
		++filled;
	}
	return filled;
}
// Countries a country borders by land: an owned province next to one the other owns (the border bitset +0x1af0 that
// FUN_14040e770 fills from the province neighbours). Rebuilt once a day.
// The trigger evaluator's lazily built caches (border lists, province indexes, any_country results) are filled under
// this lock, so the AI's checks can run for many countries at once. Recursive: a cache built while evaluating may
// need another.
inline std::recursive_mutex preview_eval_cache_mutex;
// Bumped when a campaign's state is replaced in place (preview::replace_campaign), so caches keyed by the catalog's
// address and day are rebuilt even on the same day.
inline uint64_t preview_campaign_epoch = 0;
inline std::vector<unsigned> const& preview_border_countries(preview_catalog const& catalog, unsigned country) {
	// Built once a day: the day is published after the lists, so a reader that sees today's day reads them without the lock.
	if(std::atomic_ref<int>(catalog.border_countries_day).load(std::memory_order_acquire) == int(catalog.today) &&
			catalog.border_countries.size() == catalog.countries.size())
		return catalog.border_countries[country];
	const std::lock_guard lock(preview_eval_cache_mutex);
	if(catalog.border_countries_day != int(catalog.today) || catalog.border_countries.size() != catalog.countries.size()) {
		catalog.border_countries.assign(catalog.countries.size(), {});
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.neighbors.size(); ++p) {
			const unsigned a = catalog.owners[p];
			if(!a || a >= catalog.countries.size()) continue;
			for(const auto q : catalog.neighbors[p]) {
				const unsigned b = q < catalog.owners.size() ? catalog.owners[q] : 0u;
				if(b && b != a && b < catalog.countries.size()) catalog.border_countries[a].push_back(b);
			}
		}
		for(auto& list : catalog.border_countries) { std::ranges::sort(list); list.erase(std::unique(list.begin(), list.end()), list.end()); }
		std::atomic_ref<int>(catalog.border_countries_day).store(int(catalog.today), std::memory_order_release);
	}
	return catalog.border_countries[country];
}
// A country's opinion of another (eu4.exe FUN_1403d32b0), as a range: the parts the preview cannot tell widen it.
// - Religion modifiers: same religion: the holder's relation_with_same_religion + the other's
//   reverse_relation_with_same_religion; same group: relation_with_heretics + reverse_relation_with_heretic_religion;
//   else relation_with_heathens + reverse_relation_with_heathen_religion (each rounded to a whole number).
// - Religion: same religion: same_religion (republic_same_religion for a republic holder). Same group: misguided_heretic
//   when either religion is misguided_heretic, else different_religion_same_group; different groups:
//   different_religions_group; each with a _border variant when they border, and a republic_ variant when the holder is
//   a republic or a third condition holds (FUN_1402ffc60 on the other's religion, not identified: both values stay in
//   the range). The Mandate of Heaven and Res Publica parts (syncretic faiths, dictatorships) are off without the DLCs.
// - Culture modifiers: relation_with_same_culture, _same_culture_group, _accepted_culture or _other_culture.
// - Relations: enemy (at war), same_dynasty (a holder with heirs and both rulers of one dynasty), at_war, royal_marriage,
//   guaranteed (the list's direction is not traced: one-way guarantees widen the range), alliance, in_war_together,
//   have_core / have_claim (per province the holder has a core / claim on that the other owns, scaled by strength:
//   below), consort_marriage_ties (either consort comes from the other), the opinion modifiers held, and
//   historical_friend / historical_rival from the holder's own list.
// - None in the preview's world: rivals (and enemy_of_my_enemy, allied_to_rival), hegemons, defenders of the faith,
//   secondary religions, accesses, embargoes, trade power transfers, trade leagues, subsidies, support of independence,
//   excommunication and invasion nations.
// - Aggressive expansion: the aggressive_expansion opinion modifier (preview_spread_ae) is one of the modifiers held.
// - A subject and its overlord: the subject relation's part (liberty desire and subject type) is not ported: undecided.
// owned (optional): each country's provinces in ascending order (owners[p] == country, p < province_profiles.size()),
// precomputed by a caller asking for many pairs while ownership stays put; the result is the same.
inline std::optional<std::pair<double, double>> preview_opinion_range(preview_catalog const& catalog, unsigned holder, unsigned other,
		std::vector<std::vector<uint16_t>> const* owned = nullptr) {
	if(!holder || !other || holder >= catalog.countries.size() || other >= catalog.countries.size()) return std::nullopt;
	auto const& a = catalog.countries[holder];
	auto const& b = catalog.countries[other];
	if(a.overlord == other || b.overlord == holder) return std::nullopt;
	const auto op = [&](char const* name) -> double {
		const auto found = catalog.opinion_modifiers.find(name);
		return found == catalog.opinion_modifiers.end() ? 0.0 : double(found->second.opinion);
	};
	const auto whole = [](double v) { return v < 0 ? std::ceil(v - 0.5) : std::floor(v + 0.5); };
	double lo = 0, hi = 0;
	const auto add = [&](double v) { lo += v; hi += v; };
	const auto either = [&](double x, double y) { lo += std::min(x, y); hi += std::max(x, y); };
	auto const& borders = preview_border_countries(catalog, holder);
	const bool border = std::ranges::binary_search(borders, other);
	// Religion.
	const bool same_religion = !a.religion_key.empty() && a.religion_key == b.religion_key;
	const bool same_group = !a.religion_group_key.empty() && a.religion_group_key == b.religion_group_key;
	if(same_religion)
		add(whole(preview_country_modifier(a, "relation_with_same_religion")) + whole(preview_country_modifier(b, "reverse_relation_with_same_religion")));
	else if(same_group)
		add(whole(preview_country_modifier(a, "relation_with_heretics")) + whole(preview_country_modifier(b, "reverse_relation_with_heretic_religion")));
	else
		add(whole(preview_country_modifier(a, "relation_with_heathens")) + whole(preview_country_modifier(b, "reverse_relation_with_heathen_religion")));
	// The religion opinions count a syncretic match as the same religion (FUN_14036e300): the same religion, the
	// holder's secondary religion as the other's religion, the holder's religion as the other's secondary, or the same
	// secondary religion; same_secondary_religion adds for the last. (A Mandate of Heaven part is off without the DLC.)
	const bool secondary_match = !a.secondary_religion_key.empty() && a.secondary_religion_key == b.secondary_religion_key;
	const bool counts_same = same_religion || (!a.secondary_religion_key.empty() && a.secondary_religion_key == b.religion_key) ||
		(!b.secondary_religion_key.empty() && b.secondary_religion_key == a.religion_key) || secondary_match;
	if(counts_same) {
		add(op(a.gov_republic ? "republic_same_religion" : "same_religion"));
		if(secondary_match) add(op("same_secondary_religion"));
	}
	else {
		std::string key = same_group ? (catalog.religion_misguided.contains(a.religion_key) || catalog.religion_misguided.contains(b.religion_key) ?
			"misguided_heretic" : "different_religion_same_group") : "different_religions_group";
		if(border) key += "_border";
		// The republic_ (milder) variant applies for a republic holder, or (FUN_1402ffc60 on the other's religion: the
		// holder's tolerance of it, heretic or heathen) when that tolerance is above 0. The 1444 save: TUR (tolerance_heathen
		// +3) and MAL (+2) hold -5 of Christians, not -10; with it 418,402 of 441,560 opinion pairs fit (see the rules doc).
		// (Adding the legitimacy static's tolerance, +2 at 100 legitimacy, made it worse: 403,697 exact against 418,766.)
		const double tolerance = same_group ? a.tolerance[1] : a.tolerance[2];
		if(a.gov_republic || tolerance > 0) add(op(("republic_" + key).c_str()));
		else add(op(key.c_str()));
	}
	// Culture.
	if(!a.culture_key.empty() && a.culture_key == b.culture_key) add(whole(preview_country_modifier(a, "relation_with_same_culture")));
	else if(!a.culture_group_key.empty() && a.culture_group_key == b.culture_group_key) add(whole(preview_country_modifier(a, "relation_with_same_culture_group")));
	else if(std::ranges::find(a.accepted_culture_keys, b.culture_key) != a.accepted_culture_keys.end()) add(whole(preview_country_modifier(a, "relation_with_accepted_culture")));
	else add(whole(preview_country_modifier(a, "relation_with_other_culture")));
	// Relations.
	const bool war = preview_at_war_with(catalog, holder, other);
	if(war) add(op("enemy"));
	if(a.gov_heir && !a.ruler_dynasty.empty() && a.ruler_dynasty == b.ruler_dynasty) add(op("same_dynasty"));
	if(war) add(op("at_war"));
	if(std::ranges::find(a.royal_marriages, other) != a.royal_marriages.end() || std::ranges::find(b.royal_marriages, holder) != b.royal_marriages.end()) add(op("royal_marriage"));
	{
		const bool by = std::ranges::find(a.guaranteed_by, other) != a.guaranteed_by.end();
		const bool of = std::ranges::find(b.guaranteed_by, holder) != b.guaranteed_by.end();
		if(by && of) add(op("guaranteed"));
		else if(by || of) either(0, op("guaranteed"));
	}
	if(std::ranges::find(a.allies, other) != a.allies.end() || std::ranges::find(b.allies, holder) != b.allies.end()) add(op("alliance"));
	if(std::ranges::any_of(catalog.wars, [&](auto const& w) {
		const auto in = [&](std::vector<unsigned> const& side, unsigned x) { return preview_list_has(side, x); };
		return (in(w.attackers, holder) && in(w.attackers, other)) || (in(w.defenders, holder) && in(w.defenders, other));
	})) add(op("in_war_together"));
	{
		// Cores and claims (FUN_1403d32b0): the holder's relation flags (+0x45 of its relation with the other; the save's
		// has_core_claim / has_claim): have_core once when the holder has a core on a province the other owns, else
		// have_claim once for a claim. Not per province.
		// The AI's conquest wishes (FUN_140426b40, tooltip THEY_DESIRE): an AI-run holder (FUN_14075cb10) with wanted
		// provinces (holder +0x470, the save's conquer_prov: ai_wanted and ai_scored) of the other's (want_your_provinces),
		// its subjects' (want_subject_provinces) or both (want_your_and_subject_provinces), the modifier's opinion (-15) x
		// their number x a strength factor, rounded, at least the modifier's min (-200) (docs/EU4_DECOMPILED_RULES.md
		// "The strength factor"). Strength (+0x96c8, FUN_14093ca70) = military tactics without discipline x (max manpower in
		// thousands + 2 x the land force limit), at least 1; r = round(1000 x (holder + 1) / (other + 1)), below 1000
		// r - (1000 - r) / 2 and at least 50, else 1000. (Before the AI's lists were modelled the range took 0..-200 for
		// every bordering pair, which kept neighbours from allying: 9 of 78 HRE members allied by 1445 against EU4's 65.)
		bool core = false, claim = false;
		const auto check = [&](size_t p) {
			auto const& profile = catalog.province_profiles[p];
			if(std::ranges::find(profile.core_countries, holder) != profile.core_countries.end()) core = true;
			else if(std::ranges::find(profile.claim_countries, holder) != profile.claim_countries.end()) claim = true;
		};
		if(owned) for(const auto p : (*owned)[other]) check(p);
		else for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
			if(catalog.owners[p] == other) check(p);
		}
		if(core) add(op("have_core"));
		else if(claim) add(op("have_claim"));
		if(!preview_human(catalog, holder, catalog.player) && (!a.ai_wanted.empty() || !a.ai_scored.empty())) {
			int yours = 0, subjects = 0;
			thread_local std::vector<uint16_t> seen;
			seen.clear();
			const auto count = [&](std::vector<std::pair<uint16_t, int>> const& list) {
				for(auto const& [p, value] : list) {
					if(value <= 0 || p >= catalog.owners.size() || std::ranges::find(seen, p) != seen.end()) continue;
					seen.push_back(p);
					const unsigned owner = catalog.owners[p];
					if(owner == other) ++yours;
					else if(owner && owner < catalog.countries.size() && catalog.countries[owner].overlord == other) ++subjects;
				}
			};
			count(a.ai_wanted);
			count(a.ai_scored);
			if(yours || subjects) {
				const auto found = catalog.opinion_modifiers.find(yours && subjects ? "want_your_and_subject_provinces" : yours ? "want_your_provinces" : "want_subject_provinces");
				const double per = found == catalog.opinion_modifiers.end() ? 0.0 : double(found->second.opinion);
				const double minimum = found == catalog.opinion_modifiers.end() ? -200.0 : double(found->second.min);
				const auto strength = [&](preview_country const& k) {
					const double tactics = k.military.military_tactics / std::max(1e-9, k.military.discipline);
					return std::max(1.0, tactics * (k.economy.max_manpower / 1000.0 + 2.0 * k.economy.land_force_limit));
				};
				int64_t r = std::llround(1000.0 * (strength(a) + 1.0) / (strength(b) + 1.0));
				r = r < 1000 ? std::max<int64_t>(50, r - (1000 - r) / 2) : 1000;
				add(std::max(minimum, double(std::llround(per * (yours + subjects) * double(r) / 1000.0))));
			}
		}
	}
	{
		double ties = 0;
		if(a.has_consort && a.consort_country == b.tag) ties += op("consort_marriage_ties");
		if(b.has_consort && b.consort_country == a.tag) ties += op("consort_marriage_ties");
		add(ties);
	}
	{
		double held = 0;
		for(auto const& o : a.opinions) if(o.target == other) held += o.value;
		add(whole(held));
	}
	if(std::ranges::find(a.historical_friends, b.tag) != a.historical_friends.end()) add(op("historical_friend"));
	if(std::ranges::find(a.historical_rivals, b.tag) != a.historical_rivals.end()) add(op("historical_rival"));
	// Rivals (the fixed opinion modifiers rival -100 and allied_to_rival -25; not traced in eu4.exe, inferred): the holder's
	// rivals (preview_country::rivals, from their day), and once when the other is allied with one of them. 1445 save: the
	// Pope rivals Provence, Venice and Savoy, and those three took statue_in_restraint_of_appeals, whose allow needs the
	// Pope's opinion below -50.
	{
		const auto rival_of_holder = [&](unsigned x) {
			return std::ranges::any_of(a.rivals, [&](auto const& r) { return r.first == x && r.second <= int(catalog.today); });
		};
		if(rival_of_holder(other)) add(op("rival"));
		else if(std::ranges::any_of(b.allies, rival_of_holder)) add(op("allied_to_rival"));
	}
	// Border friction (when they border): the other's friction towards the holder is the fort level (province +0x3e4 plus
	// the capital's, FUN_140a26b90) of the first of its provinces FUN_14040e770 finds next to the holder (the order is not
	// traced: the range spans the bordering provinces' levels). x1.25 when the holder's capital borders the other; times
	// border_friction's opinion (-1); /5 for a historical friend; /1.5 for the same culture group and /1.25 more for the
	// same culture; /1.25 for the same religion; whole numbers (rounding not traced: both ways), within the modifier's
	// min and max. A flag on either side turns it off: +0x18f7, the valid byte of the overlord tag at +0x18f0 (as in the great power ranking FUN_1407cdf50), so a subject has no border friction.
	// Aggressive expansion is the aggressive_expansion opinion modifier (preview_spread_ae), counted with the modifiers
	// held above. (FUN_140426b40, once read as an AE floor here, is the core / claim opinion.)
	if(border) {
		double fort_lo = 1e9, fort_hi = 0;
		thread_local std::vector<uint16_t> all;
		if(!owned) { all.clear(); for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) if(catalog.owners[p] == other) all.push_back(uint16_t(p)); }
		for(const auto p : owned ? (*owned)[other] : all) {
			if(p >= catalog.neighbors.size()) continue;
			if(!std::ranges::any_of(catalog.neighbors[p], [&](uint16_t q) { return q < catalog.owners.size() && catalog.owners[q] == holder; })) continue;
			fort_lo = std::min(fort_lo, catalog.province_profiles[p].fort_level);
			fort_hi = std::max(fort_hi, catalog.province_profiles[p].fort_level);
		}
		if(fort_lo > fort_hi) fort_lo = fort_hi = 0;
		const bool capital_borders = a.capital && a.capital < catalog.neighbors.size() &&
			std::ranges::any_of(catalog.neighbors[a.capital], [&](uint16_t q) { return q < catalog.owners.size() && catalog.owners[q] == other; });
		const auto found = catalog.opinion_modifiers.find("border_friction");
		const double per = found == catalog.opinion_modifiers.end() ? -1.0 : double(found->second.opinion);
		const double floor_v = found == catalog.opinion_modifiers.end() ? -200.0 : double(found->second.min);
		const double ceil_v = found == catalog.opinion_modifiers.end() ? 200.0 : double(found->second.max);
		const bool friend_listed = std::ranges::find(a.historical_friends, b.tag) != a.historical_friends.end();
		const auto friction = [&](double fort) {
			double x = (capital_borders ? fort * 1.25 : fort) * per;
			if(friend_listed) x /= 5;
			if(!a.culture_group_key.empty() && a.culture_group_key == b.culture_group_key) {
				x /= 1.5;
				if(a.culture_key == b.culture_key) x /= 1.25;
			}
			if(same_religion) x /= 1.25;
			return std::pair{std::clamp(std::trunc(x), floor_v, ceil_v), std::clamp(std::round(x), floor_v, ceil_v)};
		};
		const auto [t1, r1] = friction(fort_lo);
		const auto [t2, r2] = friction(fort_hi);
		if(!a.overlord && !b.overlord) {
			lo += std::min({t1, r1, t2, r2});
			hi += std::max({t1, r1, t2, r2});
		}
	}
	return std::pair{lo, hi};
}
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any = false);
// An estate's influence counts 0.5 x its land share (the start's split, eu4_preview_import.hpp), so a change of land
// carries 0.5 x the change into the influence. The 1445 save: the countries that seized land hold the clergy's influence
// below 40 (its neutral +0.2 tax scaled by 0.5, not 0.75; FUN_140717910's bands are strict), where 40 held before.
inline void preview_estate_land_moved(preview_country& c, size_t e, double before) {
	if(e < c.estate_influence.size() && e < c.estate_land.size())
		c.estate_influence[e] = std::clamp(c.estate_influence[e] + .5 * (c.estate_land[e] - before), 0.0, 100.0);
}
struct preview_unrest { double total = 0, local = 0, national = 0, culture = 0, religion = 0, catholic = 0, separatism = 0; };
inline preview_unrest preview_province_unrest(preview_catalog const& catalog, uint16_t p);
inline bool preview_culture_accepted(preview_catalog const& catalog, preview_country const& c, std::string const& culture);
// Whether `holder` has a casus belli of `type` against `target`: one a script granted, or for a type the game grants
// itself (not is_triggered_only), its prerequisites_self (the holder) and prerequisites (the holder, FROM the target);
// Undecided conditions: nullopt. valid_for_subject is not a rule on the holder: cb_sengoku has it set to no and requires
// is_subject = yes, and the EU4 study's daimyo subjects declared 31 of their 43 wars of 1445 - 1477 with it. Every
// type that sets it is one an overlord would not use on a subject's behalf (taken as that; Mercator's overlords do not
// declare with their subjects' casus belli, so it changes nothing here). Its reader in eu4.exe is not traced (the key
// is reached through the loader's hashed string table).
inline std::optional<bool> preview_has_casus_belli(preview_catalog const& catalog, unsigned holder, unsigned target, std::string const& type, int year) {
	const auto def = catalog.cb_types.find(type);
	if(def == catalog.cb_types.end() || holder >= catalog.countries.size()) return std::nullopt;
	auto const& c = catalog.countries[holder];
	if(std::ranges::any_of(c.casus_belli, [&](auto const& cb) { return cb.target == target && cb.type == type && cb.until > int(catalog.today); })) return true;
	if(def->second.triggered_only) return false;
	if(def->second.document >= catalog.event_documents.size()) return std::nullopt;
	auto const& cb_doc = *catalog.event_documents[def->second.document];
	const preview_trigger_scope cb_scope{&catalog, holder, year, 0, holder, target};
	std::optional<bool> result = true;
	for(const auto block : {def->second.prerequisites_self, def->second.prerequisites}) {
		if(!block) continue;
		const auto held = preview_eval_trigger(cb_doc, block, cb_scope);
		if(held == false) return false;
		if(!held) result = std::nullopt;
	}
	return result;
}
// The coalition casus belli `holder` holds against `target` (a cb_types entry with coalition = yes, cb_super_badboy in the
// game files), for a member of a coalition against the target; empty when none.
inline std::string preview_coalition_casus_belli(preview_catalog const& catalog, unsigned holder, unsigned target, int year) {
	if(holder >= catalog.countries.size() || catalog.countries[holder].coalition_target != target) return {};
	for(auto const& key : catalog.cb_order) {
		auto const& def = catalog.cb_types.at(key);
		if(!def.coalition || def.war_goal.empty() || !catalog.wargoal_types.contains(def.war_goal)) continue;
		if(preview_has_casus_belli(catalog, holder, target, key, year) == true) return key;
	}
	return {};
}
// Whether a fire_only_once event may no longer fire: it is in the fired set, or it waits in the player's event window
// (where eu4.exe's TriggerEvent has already run it and added it to the set; Mercator runs it when the player chooses).
// Repeatable events always may.
inline bool preview_event_spent(preview_catalog const& catalog, std::string_view id) {
	if(!catalog.once_only_events.contains(id)) return false;
	if(std::ranges::find(catalog.fired_once, id) != catalog.fired_once.end()) return true;
	// An AI's copy that is due counts too: eu4.exe's TriggerEvent runs the AI's option at once and adds the event to the set,
	// so a later country in the same on_startup pass (a human seat) finds it fired (Harbor #440).
	return std::ranges::any_of(catalog.pending_events, [&](auto const& p) { return p.id == id; }) ||
		std::ranges::any_of(catalog.seat_events, [&](auto const& p) { return p.id == id; }) ||
		std::ranges::any_of(catalog.ai_events, [&](auto const& p) { return p.id == id && p.day <= catalog.today; });
}
// An event fires for a country: the player's goes to the event window's queue; any other country's to ai_events, where
// the AI chooses its option when it is due (preview_run_ai_events). A spent fire_only_once event is not queued (eu4.exe's
// country_event effect FUN_1403ce910 returns when the event has +0xa5f set and FUN_14074b2d0 finds it fired). Two
// queued copies of one may still wait together; the first delivered spends it and the next is dropped at delivery.
inline preview_catalog::event_entry const* preview_find_event(preview_catalog const& catalog, std::string_view id);
inline void preview_queue_event(preview_catalog& catalog, unsigned country, std::string const& id, unsigned from, uint16_t province, preview_day day) {
	if(!country || country >= catalog.countries.size()) return;
	if(preview_event_spent(catalog, id)) return;
	preview_catalog::pending_event event{id, from, province, day};
	event.country = country;
	// A hidden event (`hidden = yes`) never waits for a player: it runs like an AI's, unseen (Ante Bellum's on_startup sends
	// ab_start.0 to `ai = no` countries; original EU4 runs it for the players, Harbor #436). Which option a human's hidden
	// event takes is not traced: the AI's choice, and these events have one option.
	const bool human = preview_human(catalog, country, catalog.player);
	if(human) if(const auto* e = preview_find_event(catalog, id); e && e->hidden) { catalog.ai_events.push_back(std::move(event)); return; }
	if(catalog.player && country == catalog.player) { catalog.pending_events.push_back({id, from, province, day}); return; }
	// Another human seat's event waits for its player (preview_answer_seat_event) instead of the AI.
	if(human) { catalog.seat_events.push_back(std::move(event)); return; }
	catalog.ai_events.push_back(std::move(event));
}
// The countries an any_/all_ ally, enemy_country, subject_country or neighbor_country scope runs over.
inline std::vector<unsigned> preview_related_countries(preview_catalog const& catalog, unsigned country, std::string const& key) {
	std::vector<unsigned> who;
	if(country >= catalog.countries.size()) return who;
	if(key.ends_with("ally")) who = catalog.countries[country].allies;
	else if(key.ends_with("enemy_country")) {
		for(auto const& w : catalog.wars) {
			const bool att = std::ranges::find(w.attackers, country) != w.attackers.end();
			const bool def = std::ranges::find(w.defenders, country) != w.defenders.end();
			if(!att && !def) continue;
			for(const auto k : att ? w.defenders : w.attackers) if(std::ranges::find(who, k) == who.end()) who.push_back(k);
		}
	}
	else if(key.ends_with("subject_country")) { for(unsigned k = 1; k < catalog.countries.size(); ++k) if(catalog.countries[k].overlord == country) who.push_back(k); }
	else {
		for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.neighbors.size())) {
			for(const auto q : catalog.neighbors[p])
				if(q < catalog.owners.size() && catalog.owners[q] && catalog.owners[q] != country && std::ranges::find(who, catalog.owners[q]) == who.end())
					who.push_back(catalog.owners[q]);
		}
	}
	return who;
}
// MERCATOR_CLOCK_PROFILE also times each trigger key (self time, without its children), to find the costly ones.
inline bool preview_trigger_profile_on = false;
// MERCATOR_SEED=<n>: one number that moves every dice of a run (the event and battle dice in world_preview_win.cpp and the
// AI's per-country rolls below). 0, the default, leaves the AI rolls as they were.
inline const uint32_t preview_seed_salt = [] { const char* v = std::getenv("MERCATOR_SEED"); return v ? uint32_t(std::strtoul(v, nullptr, 10)) * 2654435761u : 0u; }();
// eu4.exe keeps these values in fixed point (1000 = 1.0); Mercator reads its modifier sums rounded to it.
// value + trunc(yearly x 1000 / 12000) in fixed point, within 0 and the maximum: the monthly gain of legitimacy (0x88,
// FUN_140362d50), horde unity (0x89, FUN_140362ac0), devotion (0x87, FUN_140362e30), meritocracy (0x128, FUN_14032a3c0)
// and absolutism (0x112) in the per-country monthly update FUN_1402f36c0 (integer division, truncating toward zero).
inline double preview_fixed_month(double value, double yearly, double max_value) {
	const int64_t v = std::clamp<int64_t>(preview_fixed(value) + preview_fixed(yearly) * 1000 / 12000, 0, preview_fixed(max_value));
	return double(v) / 1000.0;
}
inline std::unordered_map<std::string, std::pair<double, uint64_t>> preview_trigger_profile;
inline double preview_trigger_profile_child = 0;
inline bool preview_counts_for_unity(preview_catalog const& catalog, preview_country const& c, std::string const& religion); // below
// Religious unity (country +0xee0, the share of development of a counted religion, plus the religious_unity modifier, within
// 0 and 1), as the cardinal weights compute it (preview_cardinal_weights).
inline double preview_religious_unity(preview_catalog const& catalog, unsigned id) {
	auto const& c = catalog.countries[id];
	double development = 0, faithful = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, id, std::min(catalog.owners.size(), catalog.province_profiles.size()))) {
		auto const& d = catalog.province_profiles[p].development;
		development += d[0] + d[1] + d[2];
		if(preview_counts_for_unity(catalog, c, catalog.province_profiles[p].religion_key)) faithful += d[0] + d[1] + d[2];
	}
	return development > 0 ? std::clamp(faithful / development + preview_country_modifier(c, "religious_unity"), 0.0, 1.0) : 0.0;
}
inline std::optional<bool> preview_eval_trigger_node_impl(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope);
inline std::optional<bool> preview_eval_trigger_node(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope) {
	if(!preview_trigger_profile_on) return preview_eval_trigger_node_impl(doc, index, scope);
	const double outer = preview_trigger_profile_child;
	preview_trigger_profile_child = 0;
	const auto begin = std::chrono::steady_clock::now();
	const auto result = preview_eval_trigger_node_impl(doc, index, scope);
	const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
	auto& entry = preview_trigger_profile[doc.nodes[index].key];
	entry.first += total - preview_trigger_profile_child;
	++entry.second;
	preview_trigger_profile_child = outer + total;
	return result;
}
// The long chain of the trigger evaluator, apart from its commonest leaves and AND/OR/NOT (preview_eval_trigger_node_impl).
// Kept out of line: its stack frame is large, and nested AND/OR/NOT then recurse through the small frame only.
// The trigger keys preview_eval_trigger_node_impl and preview_eval_trigger_node_slow test. A node's key is looked up once
// (preview_trigger_key_id) and each test compares that index with preview_tkey("key"), resolved when compiling, instead
// of comparing strings down the chain. Unlisted keys get preview_no_tkey and match none of the tests.
inline constexpr std::array<std::string_view, 415> preview_trigger_keys{
	"has_great_project"sv,
	"check_variable"sv,
	"is_variable_equal"sv,
	"num_of_owned_provinces_with"sv,
	"num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with"sv,
	"any_province"sv,
	"any_owned_province"sv,
	"owner"sv,
	"controller"sv,
	"ROOT"sv,
	"FROM"sv,
	"root"sv,
	"Root"sv,
	"from"sv,
	"From"sv,
	"overlord"sv,
	"emperor"sv,
	"any_ally"sv,
	"any_subject_country"sv,
	"any_neighbor_country"sv,
	"all_ally"sv,
	"all_subject_country"sv,
	"all_neighbor_country"sv,
	"any_enemy_country"sv,
	"all_enemy_country"sv,
	"any_neighbor_province"sv,
	"any_friendly_coast_border_province"sv,
	"had_country_flag"sv,
	"had_province_flag"sv,
	"had_global_flag"sv,
	"had_ruler_flag"sv,
	"had_heir_flag"sv,
	"employed_advisor"sv,
	"has_opinion_modifier"sv,
	"reverse_has_opinion_modifier"sv,
	"has_opinion"sv,
	"reverse_has_opinion"sv,
	"num_of_estate_privileges"sv,
	"any_rival_country"sv,
	"any_hired_mercenary_company"sv,
	"privateer_power"sv,
	"num_investments_in_trade_company_region"sv,
	"has_trade_company_investment_in_area"sv,
	"colonial_parent"sv,
	"any_country"sv,
	"any_known_country"sv,
	"has_casus_belli"sv,
	"is_or_was_tag"sv,
	"trade_share"sv,
	"trading_part"sv,
	"trading_bonus"sv,
	"has_government_power"sv,
	"government_power_frozen"sv,
	"has_trade_modifier"sv,
	"is_in_war"sv,
	"has_spy_network_from"sv,
	"has_spy_network_in"sv,
	"calc_true_if"sv,
	"custom_trigger_tooltip"sv,
	"hidden_trigger"sv,
	"capital_scope"sv,
	"estate_loyalty"sv,
	"estate_influence"sv,
	"has_estate_influence_modifier"sv,
	"estate_territory"sv,
	"has_estate_led_regency"sv,
	"ruler_has_personality_ancestor"sv,
	"heir_has_personality_ancestor"sv,
	"consort_has_personality_ancestor"sv,
	"has_global_modifier_value"sv,
	"core_claim"sv,
	"is_neighbor_of"sv,
	"factor"sv,
	"tooltip"sv,
	"always"sv,
	"papacy_active"sv,
	"is_religion_enabled"sv,
	"has_personal_deity"sv,
	"native_policy"sv,
	"has_adopted_cult"sv,
	"is_incident_active"sv,
	"has_cardinal"sv,
	"is_reformation_center"sv,
	"has_mission"sv,
	"is_rival"sv,
	"mission_completed"sv,
	"has_estate_privilege"sv,
	"num_of_subjects"sv,
	"is_in_deficit"sv,
	"is_in_coalition"sv,
	"leads_coalition"sv,
	"is_in_coalition_war"sv,
	"coalition_target"sv,
	"num_of_coalition_members"sv,
	"has_harmonized_with"sv,
	"vassal"sv,
	"legitimacy_equivalent"sv,
	"is_in_large_debt"sv,
	"num_of_cardinals"sv,
	"ruler_culture"sv,
	"offensive_war_with"sv,
	"defensive_war_with"sv,
	"is_in_trade_league"sv,
	"is_trade_league_leader"sv,
	"is_in_trade_league_with"sv,
	"holy_order"sv,
	"same_continent"sv,
	"trade_embargo_by"sv,
	"trade_embargoing"sv,
	"num_of_rebel_armies"sv,
	"is_papal_controller"sv,
	"naval_forcelimit"sv,
	"trade_efficiency"sv,
	"sailors_percentage"sv,
	"luck"sv,
	"has_advisor"sv,
	"current_icon"sv,
	"has_truce"sv,
	"is_bankrupt"sv,
	"num_of_merchants"sv,
	"land_forcelimit"sv,
	"yearly_corruption_increase"sv,
	"neighbors_tech_discount"sv,
	"num_of_streltsy"sv,
	"truce_with"sv,
	"ruler_religion"sv,
	"reform_desire"sv,
	"trade_income_percentage"sv,
	"average_unrest"sv,
	"num_of_allies"sv,
	"reform_level"sv,
	"num_of_royal_marriages"sv,
	"has_parliament"sv,
	"current_debate"sv,
	"current_size_of_parliament"sv,
	"army_size_percentage"sv,
	"navy_size_percentage"sv,
	"army_size"sv,
	"land_maintenance"sv,
	"naval_maintenance"sv,
	"is_defender_of_faith"sv,
	"num_of_trade_companies"sv,
	"num_of_strong_trade_companies"sv,
	"has_secondary_religion"sv,
	"secondary_religion"sv,
	"is_force_converted"sv,
	"is_incident_happened"sv,
	"has_wartaxes"sv,
	"knows_country"sv,
	"active_imperial_incident"sv,
	"council_position"sv,
	"is_heir_leader"sv,
	"has_discovered"sv,
	"accepted_culture"sv,
	"uses_devotion"sv,
	"is_former_colonial_nation"sv,
	"revolution_target_exists"sv,
	"has_active_policy"sv,
	"hre_size"sv,
	"was_player"sv,
	"colony"sv,
	"num_of_janissaries"sv,
	"has_church_aspect"sv,
	"war_exhaustion"sv,
	"primitives"sv,
	"manpower_percentage"sv,
	"has_privateers"sv,
	"normal_or_historical_nations"sv,
	"is_institution_enabled"sv,
	"development"sv,
	"base_tax"sv,
	"base_production"sv,
	"base_manpower"sv,
	"province_id"sv,
	"is_capital"sv,
	"has_active_triggered_province_modifier"sv,
	"has_province_triggered_modifier"sv,
	"has_owner_accepted_culture"sv,
	"province_trade_power"sv,
	"has_state_patriach"sv,
	"is_territory"sv,
	"is_state_core"sv,
	"unrest"sv,
	"is_overseas"sv,
	"units_in_province"sv,
	"has_port"sv,
	"owned_by"sv,
	"controlled_by"sv,
	"is_core"sv,
	"is_claim"sv,
	"is_permanent_claim"sv,
	"culture"sv,
	"religion"sv,
	"has_owner_culture"sv,
	"has_owner_religion"sv,
	"trade_goods"sv,
	"has_building"sv,
	"is_city"sv,
	"has_province_flag"sv,
	"fort_level"sv,
	"num_free_building_slots"sv,
	"has_siege"sv,
	"sieged_by"sv,
	"province_has_center_of_trade_of_level"sv,
	"has_seat_in_parliament"sv,
	"is_part_of_hre"sv,
	"is_looted"sv,
	"has_monsoon"sv,
	"is_state"sv,
	"is_island"sv,
	"has_province_modifier"sv,
	"has_merchant"sv,
	"colonial_region"sv,
	"exists"sv,
	"is_strongest_trade_power"sv,
	"is_capital_of"sv,
	"type"sv,
	"country_or_non_sovereign_subject_holds"sv,
	"country_or_vassal_holds"sv,
	"area"sv,
	"region"sv,
	"superregion"sv,
	"continent"sv,
	"is_in_capital_area"sv,
	"expelling_minorities"sv,
	"has_climate"sv,
	"development_discounting_tribal"sv,
	"is_random_new_world"sv,
	"has_winter"sv,
	"has_terrain"sv,
	"culture_group"sv,
	"religion_group"sv,
	"local_autonomy"sv,
	"has_construction"sv,
	"is_colony"sv,
	"native_size"sv,
	"colonysize"sv,
	"is_owned_by_trade_company"sv,
	"trade_company_region"sv,
	"has_missionary"sv,
	"has_dlc"sv,
	"is_year"sv,
	"has_global_flag"sv,
	"has_saved_global_event_target"sv,
	"current_age"sv,
	"tag"sv,
	"TAG"sv,
	"has_country_flag"sv,
	"has_ruler_flag"sv,
	"personality"sv,
	"has_heir_flag"sv,
	"num_of_colonies"sv,
	"num_of_trade_embargos"sv,
	"has_any_disaster"sv,
	"has_disaster"sv,
	"has_any_estate_disaster_active"sv,
	"imperial_authority"sv,
	"has_leader"sv,
	"total_own_and_non_tributary_subject_development"sv,
	"patriarch_authority"sv,
	"num_of_colonists"sv,
	"in_league"sv,
	"num_of_provinces_in_states"sv,
	"is_monarch_leader"sv,
	"war_score"sv,
	"is_renting_condottieri_to"sv,
	"gold_income_percentage"sv,
	"tech_difference"sv,
	"num_of_cities"sv,
	"owns_or_non_sovereign_subject_of"sv,
	"num_of_hired_mercenary_companies"sv,
	"max_sailors"sv,
	"navy_size"sv,
	"num_of_heavy_ship"sv,
	"num_of_light_ship"sv,
	"num_of_galley"sv,
	"num_of_transport"sv,
	"monthly_income"sv,
	"heir_religion"sv,
	"heir_culture"sv,
	"alliance_with"sv,
	"marriage_with"sv,
	"war_with"sv,
	"is_subject_of"sv,
	"overlord_of"sv,
	"guaranteed_by"sv,
	"vassal_of"sv,
	"junior_union_with"sv,
	"is_nomad"sv,
	"is_native_tribe"sv,
	"is_migratory_tribe"sv,
	"is_lesser_in_union"sv,
	"is_vassal"sv,
	"ai"sv,
	"has_regency"sv,
	"has_consort_regency"sv,
	"has_institution"sv,
	"has_ruler_modifier"sv,
	"has_idea"sv,
	"num_of_ports"sv,
	"senior_union_with"sv,
	"has_spawned_rebels"sv,
	"has_rebel_faction"sv,
	"num_of_rebel_controlled_provinces"sv,
	"is_revolution_target"sv,
	"is_revolutionary"sv,
	"is_federation_nation"sv,
	"is_federation_leader"sv,
	"num_federation_advancements"sv,
	"num_of_explorers"sv,
	"num_of_conquistadors"sv,
	"has_idea_group"sv,
	"full_idea_group"sv,
	"primary_culture"sv,
	"is_month"sv,
	"historical_friend_with"sv,
	"historical_rival_with"sv,
	"government"sv,
	"technology_group"sv,
	"has_country_modifier"sv,
	"stability"sv,
	"revanchism"sv,
	"prestige"sv,
	"treasury"sv,
	"corruption"sv,
	"legitimacy"sv,
	"legitimacy_or_horde_unity"sv,
	"crown_land_share"sv,
	"army_tradition"sv,
	"navy_tradition"sv,
	"absolutism"sv,
	"inflation"sv,
	"manpower"sv,
	"adm_power"sv,
	"dip_power"sv,
	"mil_power"sv,
	"num_of_loans"sv,
	"years_of_income"sv,
	"total_development"sv,
	"government_rank"sv,
	"mercantilism"sv,
	"republican_tradition"sv,
	"piety"sv,
	"devotion"sv,
	"papal_influence"sv,
	"horde_unity"sv,
	"religious_unity"sv,
	"army_professionalism"sv,
	"meritocracy"sv,
	"church_power"sv,
	"ruler_has_personality"sv,
	"heir_has_personality"sv,
	"consort_has_personality"sv,
	"ruler_age"sv,
	"heir_age"sv,
	"consort_age"sv,
	"is_female"sv,
	"has_consort"sv,
	"has_female_heir"sv,
	"has_female_consort"sv,
	"heir_claim"sv,
	"heir_adm"sv,
	"heir_dip"sv,
	"heir_mil"sv,
	"dynasty"sv,
	"advisor"sv,
	"has_adm_advisor"sv,
	"has_dip_advisor"sv,
	"has_mil_advisor"sv,
	"has_ruler"sv,
	"has_heir"sv,
	"is_emperor"sv,
	"is_elector"sv,
	"was_tag"sv,
	"has_faction"sv,
	"faction_in_power"sv,
	"has_government_mechanic"sv,
	"has_government_attribute"sv,
	"dominant_religion"sv,
	"revolt_percentage"sv,
	"is_emperor_of_china"sv,
	"is_subject_of_type"sv,
	"is_march"sv,
	"has_estate"sv,
	"num_of_powerful_estates"sv,
	"has_any_estates"sv,
	"has_any_active_estate_agenda"sv,
	"can_use_crown_land_interaction"sv,
	"is_great_power"sv,
	"is_subject"sv,
	"has_reform"sv,
	"had_recent_war"sv,
	"is_at_war"sv,
	"adm_tech"sv,
	"dip_tech"sv,
	"mil_tech"sv,
	"overextension_percentage"sv,
	"is_colonial_nation_of"sv,
	"is_colonial_nation"sv,
	"claim"sv,
	"owns_core_province"sv,
	"owns"sv,
	"capital"sv,
	"is_playing_custom_nation"sv,
	"is_tutorial_active"sv,
	"end_game_tags_blocked"sv,
	"has_game_started"sv,
	"max_manpower"sv,
	"have_had_reform"sv,
	"average_home_autonomy"sv,
	"heir_dynasty"sv,
	"has_disaster_progress"sv,
	"tolerance_to_this"sv,
	"nationalism_debug"sv,
	"has_revolution_in_province"sv,
};
inline constexpr uint16_t preview_no_tkey = 0xffff;
consteval uint16_t preview_tkey(std::string_view key) {
	for(size_t i = 0; i < preview_trigger_keys.size(); ++i)
		if(preview_trigger_keys[i] == key) return uint16_t(i);
	throw "a trigger key missing from preview_trigger_keys";
}
inline uint16_t preview_trigger_key_id(std::string_view key) {
	static const auto ids = [] {
		std::unordered_map<std::string_view, uint16_t, preview_fast_hash, std::equal_to<>> m;
		for(size_t i = 0; i < preview_trigger_keys.size(); ++i) m.emplace(preview_trigger_keys[i], uint16_t(i));
		return m;
	}();
	const auto found = ids.find(key);
	return found == ids.end() ? preview_no_tkey : found->second;
}
__declspec(noinline) std::optional<bool> preview_eval_trigger_node_slow(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope, uint16_t kid);
// Each area's, region's, superregion's and continent's provinces in ascending order (preview_catalog::places), built on the
// first use: the import fixes them. The lock is taken only to build it.
inline auto const& preview_places(preview_catalog const& catalog) {
	if(!std::atomic_ref<int>(catalog.places_ready).load(std::memory_order_acquire)) {
		const std::lock_guard places_lock(preview_eval_cache_mutex);
		if(!catalog.places_ready) {
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
				auto const& pr = catalog.province_profiles[p];
				for(auto const* k : {&pr.area_key, &pr.region_key, &pr.superregion_key, &pr.continent_key}) {
					if(k->empty()) continue;
					auto& list = catalog.places[*k];
					if(list.empty() || list.back() != uint16_t(p)) list.push_back(uint16_t(p));
				}
			}
			catalog.province_of_id.clear();
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
				const size_t id = catalog.province_profiles[p].original_id;
				if(id >= catalog.province_of_id.size()) catalog.province_of_id.resize(id + 1, 0);
				if(!catalog.province_of_id[id]) catalog.province_of_id[id] = uint16_t(p);
			}
			catalog.plain_trigger_keys.assign(preview_trigger_keys.size(), 0);
			for(size_t k = 0; k < preview_trigger_keys.size(); ++k)
				catalog.plain_trigger_keys[k] = !catalog.scripted_triggers.contains(preview_trigger_keys[k]) &&
					std::ranges::none_of(catalog.advisor_types, [&](auto const& t) { return t.key == preview_trigger_keys[k]; });
			std::atomic_ref<int>(catalog.places_ready).store(1, std::memory_order_release);
		}
	}
	return catalog.places;
}
// The province with an EU4 province id (the first, as a scan finds it), or 0.
inline uint16_t preview_province_of_id(preview_catalog const& catalog, unsigned id) {
	preview_places(catalog);
	if(id < catalog.province_of_id.size())
		if(const auto p = catalog.province_of_id[id]; p && p < catalog.province_profiles.size() && catalog.province_profiles[p].original_id == id) return p;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) if(catalog.province_profiles[p].original_id == id) return uint16_t(p);
	return 0;
}
// Whether the country with this tag holds land (false: no such country).
inline bool preview_tag_exists(preview_catalog const& catalog, std::string const& tag) {
	if(const auto found = catalog.tag_index.find(tag); found != catalog.tag_index.end() && found->second < catalog.countries.size() &&
			catalog.countries[found->second].tag == tag) return catalog.countries[found->second].owned > 0;
	for(auto const& other : catalog.countries) if(other.tag == tag) return other.owned > 0;
	return false;
}
// A script value without its quotes: the value itself when it has none (nearly always), so no string is built; otherwise
// `storage`, which must outlive the result.
inline std::string const& preview_unquoted(std::string const& value, std::string& storage) {
	if(value.find('"') == std::string::npos) return value;
	storage = value;
	std::erase(storage, '"');
	return storage;
}
inline std::optional<bool> preview_eval_trigger_node_impl(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope) {
	auto const& node = doc.nodes[index];
	// The logic blocks first: no other branch has these keys.
	if(node.block) {
		if(preview_logic_key(node.key, "AND")) return preview_eval_trigger(doc, index, scope);
		if(preview_logic_key(node.key, "OR")) return preview_eval_trigger(doc, index, scope, true);
		if(preview_logic_key(node.key, "NOT")) {
			const auto inner = preview_eval_trigger(doc, index, scope, true);
			return inner ? std::optional<bool>(!*inner) : std::nullopt;
		}
	}
	const auto kid = preview_trigger_key_id(node.key); // looked up once, also for the slow chain
	auto const& catalog = *scope.catalog;
	auto const& c = catalog.countries[scope.country];
	std::string unquoted;
	std::string const& value = preview_unquoted(node.value, unquoted);
	const bool yes = value == "yes"sv, no = value == "no"sv;
	const auto number = [&] { return std::atof(value.c_str()); };
	// Fast path: the commonest leaves (has_dlc, tag, religion, flags ... are most calls in the monthly rolls) answered
	// before the long chain below, with the same answers it gives.
	if(!node.block) {
		auto const& k = node.key;
		if(kid == preview_tkey("has_dlc")) return std::ranges::find(catalog.active_dlcs, value) != catalog.active_dlcs.end();
		if(kid == preview_tkey("is_year")) return scope.year >= int(number());
		// Game-setup facts, fixed for a normal game: no Random New World, no custom nation, no tutorial, end-game tags allowed
		// (the default game rule), and the game has started once rules run.
		if(kid == preview_tkey("is_random_new_world") || kid == preview_tkey("is_playing_custom_nation") || kid == preview_tkey("is_tutorial_active") || kid == preview_tkey("end_game_tags_blocked")) return no;
		if(kid == preview_tkey("has_game_started")) return yes;
		// max_manpower = N: maximum manpower of at least N thousand.
		if(kid == preview_tkey("max_manpower") && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) return c.economy.max_manpower / 1000.0 >= number();
		// have_had_reform = X: X is among the reforms in effect (the reform history is not kept: an approximation that misses
		// reforms since replaced).
		if(kid == preview_tkey("have_had_reform") && !scope.province) return std::ranges::find(c.reform_keys, value) != c.reform_keys.end();
		if(!scope.province && !(value == "ROOT"sv || value == "FROM"sv || value == "PREV"sv || value == "THIS"sv)) {
			if(kid == preview_tkey("tag") || kid == preview_tkey("TAG")) return c.tag == value;
			if(kid == preview_tkey("religion")) return c.religion_key == value;
			if(kid == preview_tkey("has_country_flag")) return preview_has_country_flag(c, value);
			if(kid == preview_tkey("was_tag")) return false; // tag changes are not modelled
			if(kid == preview_tkey("has_country_modifier")) return preview_has_country_modifier(c, value);
			if(kid == preview_tkey("primary_culture")) return c.culture_key == value;
			if(kid == preview_tkey("has_reform")) { // with the government's basic reform, as the trigger below
				if(std::ranges::find(c.reform_keys, value) != c.reform_keys.end()) return true;
				const auto basic = catalog.basic_reform_of.find(c.government_key);
				return basic != catalog.basic_reform_of.end() && basic->second == value;
			}
			if(kid == preview_tkey("culture_group")) return c.culture_group_key == value;
			if(kid == preview_tkey("religion_group")) return c.religion_group_key == value;
		}
	}
	// Hot leaves whose only branch is far down the chain below (has_estate, government, is_at_war ...: many of the crown
	// land interactions' and decisions' checks), answered here with the answers those branches give. Ahead of the chain's
	// generic branches only where none of them applies: those need a province scope, a numeric or ROOT/FROM/PREV/THIS
	// value, or a key that names an advisor type or a scripted trigger. MERCATOR_SLOW_TRIGGERS=1 turns this off, to check
	// that the answers are the same.
	static const bool slow_triggers = std::getenv("MERCATOR_SLOW_TRIGGERS") != nullptr;
	// average_home_autonomy (the country's saved average_home_autonomy): the plain mean of the autonomy of its provinces
	// on the capital's continent. The 1445 save's values (MAL 19.346, KHM 2.973, MAJ 0.125) sit closer to a plain mean
	// than to one weighted by development; the eu4.exe function is not traced.
	if(kid == preview_tkey("average_home_autonomy") && !node.block && !scope.province && !value.empty() && (std::isdigit(static_cast<unsigned char>(value[0])) || value[0] == '.')) {
		double sum = 0;
		int count = 0;
		const auto home = c.capital && c.capital < catalog.province_profiles.size() ? catalog.province_profiles[c.capital].continent : 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size())) {
			if(home && catalog.province_profiles[p].continent && catalog.province_profiles[p].continent != home) continue;
			sum += catalog.province_profiles[p].local_autonomy;
			++count;
		}
		return (count ? sum / count : 0.0) >= std::atof(value.c_str());
	}
	// heir_dynasty = <name>: the heir's dynasty (none without an heir).
	if(kid == preview_tkey("heir_dynasty") && !node.block && !scope.province) return !c.heir.empty() && c.heir_dynasty == preview_script_text(value);
	if(kid == preview_tkey("has_disaster_progress") && node.block) {
		std::string_view which;
		double at = 0;
		for(auto f = node.first_child; f; f = doc.nodes[f].next_sibling) {
			if(doc.nodes[f].key == "disaster"sv) which = doc.nodes[f].value;
			else if(doc.nodes[f].key == "value"sv) at = std::atof(doc.nodes[f].value.c_str());
		}
		for(size_t k = 0; k < catalog.disasters.size(); ++k)
			if(catalog.disasters[k].key == which) return (k < c.disaster_progress.size() ? c.disaster_progress[k] : 0) >= int(std::lround(at * 1000.0));
		return std::nullopt;
	}
	if(!slow_triggers && !node.block && !scope.province && !value.empty() && !std::isdigit(static_cast<unsigned char>(value[0])) && value[0] != '-' && value[0] != '.' &&
			!(value == "ROOT"sv || value == "FROM"sv || value == "PREV"sv || value == "THIS"sv)) {
		auto const& k = node.key;
		const auto plain = [&] {
			if(kid == preview_no_tkey) return !catalog.scripted_triggers.contains(k) && std::ranges::none_of(catalog.advisor_types, [&](auto const& t) { return t.key == k; });
			preview_places(catalog);
			return catalog.plain_trigger_keys[kid] != 0;
		};
		if(kid == preview_tkey("has_estate") && plain()) return std::ranges::find(c.estate_keys, value) != c.estate_keys.end();
		if(kid == preview_tkey("has_government_attribute") && c.government_attributes_known && plain()) {
			if(value == "heir"sv) return c.gov_heir;
			if(value == "monarchy"sv) return c.gov_monarchy;
			if(value == "republic"sv) return c.gov_republic;
			if(value == "is_elective"sv) return c.gov_elective;
			if(value == "has_harem"sv) return c.gov_harem;
			if(value == "religion"sv) return c.gov_religion;
			if(value == "dictatorship"sv) return c.gov_dictatorship;
			if(value == "has_meritocracy"sv) return c.gov_meritocracy;
			if(value == "papacy"sv) return c.gov_papacy;
			if(value == "nomad"sv) return c.gov_nomad;
			if(value == "royal_marriage"sv) return c.gov_royal_marriage;
			return std::ranges::find(c.government_attributes, value) != c.government_attributes.end();
		}
		if(kid == preview_tkey("has_estate_privilege") && plain()) return std::ranges::find(c.privilege_keys, value) != c.privilege_keys.end();
		if(kid == preview_tkey("government") && plain()) return c.government_key == value;
		if(kid == preview_tkey("technology_group") && plain()) return c.technology_group_key == value;
		if(kid == preview_tkey("normal_or_historical_nations") && (yes || no) && plain()) return yes;
		if(kid == preview_tkey("ai") && (yes || no) && plain()) return (!preview_human(catalog, scope.country, catalog.player)) == yes;
		if(kid == preview_tkey("current_age") && plain()) return !catalog.current_age_key.empty() ? std::optional<bool>(catalog.current_age_key == value) : std::nullopt;
		if(kid == preview_tkey("is_subject") && (yes || no) && plain()) {
			auto const& subjects = catalog.economy_constants.is_subject;
			return (scope.country < subjects.size() && subjects[scope.country]) == yes;
		}
		if(kid == preview_tkey("has_any_estates") && (yes || no) && plain()) return !c.estate_keys.empty() == yes;
		if(kid == preview_tkey("exists") && plain()) {
			if(yes || no) return (c.owned > 0) == yes;
			return preview_tag_exists(catalog, value);
		}
		if(kid == preview_tkey("is_at_war") && (yes || no) && plain())
			return std::ranges::any_of(catalog.wars, [&](auto const& w) {
				return std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end(); }) == yes;
	}
	return preview_eval_trigger_node_slow(doc, index, scope, kid);
}
__declspec(noinline) std::optional<bool> preview_eval_trigger_node_slow(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope, uint16_t kid) {
	auto const& node = doc.nodes[index];
	auto const& catalog = *scope.catalog;
	auto const& c = catalog.countries[scope.country];
	std::string unquoted;
	std::string const& value = preview_unquoted(node.value, unquoted);
	const bool yes = value == "yes"sv, no = value == "no"sv;
	const auto number = [&] { return std::atof(value.c_str()); };
	// Culture and religion against a province ROOT (preview_trigger_scope::root_province): in a country scope the
	// country's primary culture, culture group, accepted cultures, religion or religion group; in a province scope the
	// province's culture, culture group, religion or religion group.
	if(scope.root_province && value == "ROOT"sv && scope.root_province < catalog.province_profiles.size() &&
			(kid == preview_tkey("primary_culture") || kid == preview_tkey("culture_group") || kid == preview_tkey("accepted_culture") ||
			kid == preview_tkey("religion") || kid == preview_tkey("religion_group") || kid == preview_tkey("culture"))) {
		auto const& root = catalog.province_profiles[scope.root_province];
		if(scope.province && scope.province < catalog.province_profiles.size()) {
			auto const& here = catalog.province_profiles[scope.province];
			if(kid == preview_tkey("culture") || kid == preview_tkey("primary_culture")) return here.culture_key == root.culture_key;
			if(kid == preview_tkey("culture_group")) return catalog.culture_group_of(here.culture_key) == catalog.culture_group_of(root.culture_key);
			if(kid == preview_tkey("religion")) return here.religion_key == root.religion_key;
			if(kid == preview_tkey("religion_group")) return catalog.religion_group_of(here.religion_key) == catalog.religion_group_of(root.religion_key);
			return std::nullopt;
		}
		if(kid == preview_tkey("primary_culture") || kid == preview_tkey("culture")) return c.culture_key == root.culture_key;
		if(kid == preview_tkey("culture_group")) return c.culture_group_key == catalog.culture_group_of(root.culture_key);
		if(kid == preview_tkey("accepted_culture")) return std::ranges::find(c.accepted_culture_keys, root.culture_key) != c.accepted_culture_keys.end();
		if(kid == preview_tkey("religion")) return c.religion_key == root.religion_key;
		return c.religion_group_key == catalog.religion_group_of(root.religion_key);
	}
	// tolerance_to_this = N (province scope): the owner's tolerance of the province's religion (preview_religion_tolerance,
	// with the legitimacy share as unrest sees it) is at least N. Not traced in eu4.exe.
	if(kid == preview_tkey("tolerance_to_this") && !node.block) {
		if(!scope.province || scope.province >= catalog.province_profiles.size() || scope.province >= catalog.owners.size()) return std::nullopt;
		const unsigned owner = catalog.owners[scope.province];
		if(!owner || owner >= catalog.countries.size()) return std::nullopt;
		return preview_religion_tolerance(catalog, catalog.countries[owner], catalog.province_profiles[scope.province].religion_key, true) >= number();
	}
	// nationalism_debug (a console switch) is off; has_revolution_in_province: no revolutions in the preview.
	if(kid == preview_tkey("nationalism_debug") || kid == preview_tkey("has_revolution_in_province")) return !node.block && (yes || no) ? std::optional<bool>(no) : std::optional<bool>(false);
	// has_great_project = { type = X tier = N } (province scope): a great project of that key (`any`: any) stands here at
	// tier N or above (no tier: any tier). In a country scope it is undecided.
	if(node.block && kid == preview_tkey("has_great_project")) {
		if(!scope.province || scope.province >= catalog.province_profiles.size()) return std::nullopt;
		std::string type;
		int tier = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& n = doc.nodes[part];
			std::string v = n.value;
			std::erase(v, '"');
			if(n.block || v.find('$') != std::string::npos) return std::nullopt;
			if(n.key == "type"sv) type = v;
			else if(n.key == "tier"sv) tier = std::atoi(v.c_str());
			else return std::nullopt;
		}
		if(type.empty()) return std::nullopt;
		for(auto const& [key, at] : catalog.province_profiles[scope.province].great_projects)
			if((type == "any"sv || key == type) && at >= tier) return true;
		return false;
	}
	// check_variable: the variable is at least the operand; is_variable_equal: equal to it (see preview_script_fixed).
	if(node.block && (kid == preview_tkey("check_variable") || kid == preview_tkey("is_variable_equal"))) {
		const auto ops = preview_variable_operands_of(doc, index);
		const auto* here = preview_variables_in(catalog, scope.country, scope.province);
		if(!ops.valid() || !here) return std::nullopt;
		const auto other = preview_variable_operand(scope, ops);
		if(!other) return std::nullopt;
		const auto v = preview_variable_value(*here, ops.name);
		return kid == preview_tkey("check_variable") ? v >= *other : v == *other;
	}
	if(node.block) {
		if(preview_logic_key(node.key, "AND")) return preview_eval_trigger(doc, index, scope);
		if(preview_logic_key(node.key, "OR")) return preview_eval_trigger(doc, index, scope, true);
		if(preview_logic_key(node.key, "NOT")) {
			const auto inner = preview_eval_trigger(doc, index, scope, true);
			return inner ? std::optional<bool>(!*inner) : std::nullopt;
		}
		// num_of_owned_provinces_with = { value = N <province triggers> }: at least N owned provinces where the rest holds.
		// num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with: the same, counting also the provinces of subjects
		// other than tributaries (non-sovereign as country_or_non_sovereign_subject_holds reads it: inferred, not traced).
		if((kid == preview_tkey("num_of_owned_provinces_with") || kid == preview_tkey("num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with")) && !scope.province) {
			const bool subjects = node.key != "num_of_owned_provinces_with"sv;
			const auto counted = [&](unsigned owner) {
				if(owner == scope.country) return true;
				if(!subjects || !owner || owner >= catalog.countries.size()) return false;
				auto const& o = catalog.countries[owner];
				return o.overlord == scope.country && o.subject_type != "tributary_state"sv;
			};
			double at_least = 1;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!doc.nodes[part].block && doc.nodes[part].key == "value"sv) at_least = std::atof(doc.nodes[part].value.c_str());
			size_t yes_count = 0, open = 0;
			for(size_t p = 1; p < catalog.owners.size(); ++p) {
				if(!counted(catalog.owners[p])) continue;
				auto inner = scope;
				inner.province = uint16_t(p);
				std::optional<bool> all = true;
				for(auto part = node.first_child; part && all != false; part = doc.nodes[part].next_sibling) {
					if(!doc.nodes[part].block && doc.nodes[part].key == "value"sv) continue;
					const auto holds = preview_eval_trigger_node(doc, part, inner);
					if(holds == false) all = false;
					else if(!holds) all = std::nullopt;
				}
				if(all == true) ++yes_count;
				else if(!all) ++open;
			}
			if(double(yes_count) >= at_least) return true;
			if(double(yes_count + open) < at_least) return false;
			return std::nullopt;
		}
		// A province by its history id (`789 = { owned_by = ROOT }`): the block in that province's scope.
		if(node.block && !node.key.empty() && std::isdigit(static_cast<unsigned char>(node.key[0]))) {
			const unsigned id = unsigned(std::atoi(node.key.c_str()));
			const auto p = preview_province_of_id(catalog, id);
			if(!p) return std::nullopt;
			auto inner = scope;
			if(!inner.root) inner.root = scope.country;
			inner.province = p;
			return preview_eval_trigger(doc, index, inner);
		}
		// any_province: a scan of the whole map in every country's monthly roll made the rolls 40-50% slower. A block whose
		// first condition is a province attribute with a fixed value (culture, culture_group, religion_group, area, region,
		// superregion, continent, trade_goods) looks only at the provinces with it, from an index rebuilt daily; other
		// blocks stay undecided.
		if(kid == preview_tkey("any_province") && node.block) {
			const auto first = node.first_child;
			if(!first || doc.nodes[first].block) return std::nullopt;
			auto const& fk = doc.nodes[first].key;
			std::string fv = doc.nodes[first].value;
			std::erase(fv, '"');
			static const std::unordered_set<std::string> indexed{"culture", "culture_group", "religion_group", "area", "region", "superregion", "continent", "trade_goods"};
			// is_core / owned_by = <country>: that country's cores / provinces.
			if((fk == "is_core"sv || fk == "owned_by"sv) && !fv.empty()) {
				const auto who = preview_scope_country(scope, fv);
				if(!who) return std::nullopt;
				if(!*who) return false;
				bool open = false;
				for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
					if(fk == "owned_by"sv ? catalog.owners[p] != *who
							: std::ranges::find(catalog.province_profiles[p].core_countries, *who) == catalog.province_profiles[p].core_countries.end()) continue;
					auto inner = scope;
					if(!inner.root) inner.root = scope.country;
					inner.prev = scope.province ? 0u : scope.country;
					inner.province = uint16_t(p);
					if(catalog.owners[p]) inner.country = catalog.owners[p];
					const auto holds = preview_eval_trigger(doc, index, inner);
					if(holds == true) return true;
					if(!holds) open = true;
				}
				return open ? std::nullopt : std::optional<bool>(false);
			}
			if(!indexed.contains(fk) || fv.empty() || preview_scope_country(scope, fv)) return std::nullopt;
			static const preview_catalog* index_catalog = nullptr;
			static int index_day = -1;
			static uint64_t index_epoch = 0;
			static std::unordered_map<std::string, std::vector<uint16_t>> province_index;
			std::unique_lock index_lock(preview_eval_cache_mutex);
			if(index_catalog != &catalog || index_day != int(catalog.today) || index_epoch != preview_campaign_epoch) {
				province_index.clear();
				for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
					auto const& pr = catalog.province_profiles[p];
					const auto put = [&](char const* k, std::string const& v) { if(!v.empty()) province_index[std::string(k) + "=" + v].push_back(uint16_t(p)); };
					put("culture", pr.culture_key);
					put("culture_group", catalog.culture_group_of(pr.culture_key));
					put("religion_group", catalog.religion_group_of(pr.religion_key));
					put("area", pr.area_key);
					put("region", pr.region_key);
					put("superregion", pr.superregion_key);
					put("continent", pr.continent_key);
					put("trade_goods", pr.goods_key);
				}
				index_catalog = &catalog;
				index_day = int(catalog.today);
				index_epoch = preview_campaign_epoch;
			}
			const auto found = province_index.find(fk + "=" + fv);
			if(found == province_index.end()) return false;
			// Copied under the lock: another catalog (the interface's copy, a study's) rebuilds the shared index for itself.
			const std::vector<uint16_t> provinces = found->second;
			index_lock.unlock();
			bool open = false;
			for(const auto p : provinces) {
				auto inner = scope;
				if(!inner.root) inner.root = scope.country;
				inner.prev = scope.province ? 0u : scope.country;
				inner.province = p;
				if(p < catalog.owners.size() && catalog.owners[p]) inner.country = catalog.owners[p];
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) open = true;
			}
			return open ? std::nullopt : std::optional<bool>(false);
		}
		if(kid == preview_tkey("any_owned_province") && !scope.province) {
			bool undecided = false;
			for(const size_t p : preview_provinces_of(catalog.owners, scope.country)) {
				auto inner = scope;
				inner.province = uint16_t(p);
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) undecided = true;
			}
			return undecided ? std::nullopt : std::optional<bool>(false);
		}
		// A province's owner or controller: country tests with ROOT kept.
		if((kid == preview_tkey("owner") || kid == preview_tkey("controller")) && scope.province && scope.province < catalog.owners.size()) {
			const unsigned who = kid == preview_tkey("owner") ? catalog.owners[scope.province] :
				(scope.province < catalog.controllers.size() && catalog.controllers[scope.province] ? catalog.controllers[scope.province] : catalog.owners[scope.province]);
			if(!who) return false;
			auto inner = scope;
			if(!inner.root) inner.root = scope.country;
			inner.country = who;
			inner.province = 0;
			return preview_eval_trigger(doc, index, inner);
		}
		// An event target saved earlier in the chain: a country or a province scope.
		if(node.key.starts_with("event_target:")) {
			const auto found = catalog.event_targets.find(node.key.substr(13));
			if(found == catalog.event_targets.end()) return std::nullopt;
			auto inner = scope;
			if(!inner.root) inner.root = scope.country;
			if(found->second.second) {
				inner.province = found->second.second;
				if(inner.province < catalog.owners.size() && catalog.owners[inner.province]) inner.country = catalog.owners[inner.province];
			} else { inner.country = found->second.first; inner.province = 0; }
			if(!inner.country || inner.country >= catalog.countries.size()) return false;
			return preview_eval_trigger(doc, index, inner);
		}
		// Scope changes to ROOT, FROM or a tag, and to the overlord or the emperor.
		if(kid == preview_tkey("ROOT") || kid == preview_tkey("FROM") || kid == preview_tkey("root") || kid == preview_tkey("Root") || kid == preview_tkey("from") || kid == preview_tkey("From") || (node.key.size() == 3 && std::isupper(static_cast<unsigned char>(node.key[0])) && catalog.tag_index.contains(node.key)) ||
				kid == preview_tkey("overlord") || kid == preview_tkey("emperor")) {
			std::optional<unsigned> who;
			if(kid == preview_tkey("overlord")) who = c.overlord;
			else if(kid == preview_tkey("emperor")) {
				who = 0u;
				for(unsigned k = 1; k < catalog.countries.size(); ++k) if(catalog.countries[k].is_emperor) who = k;
			} else who = preview_scope_country(scope, node.key);
			if(!who) return std::nullopt;
			if(!*who || *who >= catalog.countries.size()) return false; // no such country: its conditions fail
			auto inner = scope;
			if(!inner.root) inner.root = scope.country;
			inner.country = *who;
			inner.prev = scope.province ? 0u : scope.country;
			inner.province = 0;
			return preview_eval_trigger(doc, index, inner);
		}
		// Countries related to this one: allies, subjects, neighbours (owners of land next to its provinces).
		// Enemies: the countries on the other side of a war the country is in.
		if(kid == preview_tkey("any_ally") || kid == preview_tkey("any_subject_country") || kid == preview_tkey("any_neighbor_country") || kid == preview_tkey("all_ally") || kid == preview_tkey("all_subject_country") ||
				kid == preview_tkey("all_neighbor_country") || kid == preview_tkey("any_enemy_country") || kid == preview_tkey("all_enemy_country")) {
			const auto who = preview_related_countries(catalog, scope.country, node.key);
			const bool all = node.key.starts_with("all_");
			bool undecided = false;
			for(const auto k : who) {
				if(!catalog.countries[k].owned) continue;
				auto inner = scope;
				if(!inner.root) inner.root = scope.country;
				inner.country = k;
				inner.prev = scope.province ? 0u : scope.country;
				inner.province = 0;
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(!holds) { undecided = true; continue; }
				if(*holds != all) return !all;
			}
			if(undecided) return std::nullopt;
			return all;
		}
		// Provinces next to this province.
		if(kid == preview_tkey("any_neighbor_province") && scope.province && scope.province < catalog.neighbors.size()) {
			bool undecided = false;
			for(const auto q : catalog.neighbors[scope.province]) {
				if(q >= catalog.province_profiles.size() || catalog.province_profiles[q].kind != preview_province_kind::land) continue;
				auto inner = scope;
				inner.province = q;
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) undecided = true;
			}
			return undecided ? std::nullopt : std::optional<bool>(false);
		}
		// any_friendly_coast_border_province (institution spread): a land province next to this one or one sea zone away,
		// owned by this province's owner or by a country at positive relations with it. Relations are not modelled, so a
		// match owned by another country leaves the test undecided.
		if(kid == preview_tkey("any_friendly_coast_border_province") && scope.province && scope.province < catalog.neighbors.size()) {
			const unsigned owner = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u;
			std::vector<uint16_t> candidates;
			for(const auto q : catalog.neighbors[scope.province]) {
				if(q >= catalog.province_profiles.size()) continue;
				if(catalog.province_profiles[q].kind == preview_province_kind::land) candidates.push_back(q);
				else if(catalog.province_profiles[q].kind == preview_province_kind::sea && q < catalog.neighbors.size())
					for(const auto r : catalog.neighbors[q])
						if(r != scope.province && r < catalog.province_profiles.size() && catalog.province_profiles[r].kind == preview_province_kind::land) candidates.push_back(r);
			}
			bool undecided = false;
			for(const auto q : candidates) {
				const unsigned their = q < catalog.owners.size() ? catalog.owners[q] : 0u;
				if(!their) continue;
				auto inner = scope;
				inner.province = q;
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true && their == owner) return true;
				if(holds != false) undecided = true;
			}
			return undecided ? std::nullopt : std::optional<bool>(false);
		}
		// had_country_flag = { flag = X days = N }: set at least N days ago.
		if(kid == preview_tkey("had_country_flag") || kid == preview_tkey("had_province_flag") || kid == preview_tkey("had_global_flag") ||
				((kid == preview_tkey("had_ruler_flag") || kid == preview_tkey("had_heir_flag")) && !scope.province)) {
			std::string flag;
			double days = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "flag"sv) flag = doc.nodes[part].value;
				else if(doc.nodes[part].key == "days"sv) days = std::atof(doc.nodes[part].value.c_str());
				else if(doc.nodes[part].key == "years"sv) days = 365.0 * std::atof(doc.nodes[part].value.c_str());
				else if(doc.nodes[part].key == "months"sv) days = 30.0 * std::atof(doc.nodes[part].value.c_str());
			}
			// A ruler's or heir's flag: its day beside it (preview_set_person_flag); a day not known leaves it undecided.
			if(kid == preview_tkey("had_ruler_flag") || kid == preview_tkey("had_heir_flag")) {
				const bool heir = kid == preview_tkey("had_heir_flag");
				if(heir && (c.heir.empty() || c.heir != c.heir_flags_of || c.heir_birth != c.heir_flags_birth)) return false;
				auto const& names = heir ? c.heir_flags : c.ruler_flags;
				auto const& set_days = heir ? c.heir_flag_days : c.ruler_flag_days;
				const auto at = std::ranges::find(names, flag);
				if(at == names.end()) return false;
				const size_t i = size_t(at - names.begin());
				if(i >= set_days.size() || set_days[i] == INT_MIN) return std::nullopt;
				return double(catalog.today) - double(set_days[i]) >= days;
			}
			std::unordered_map<std::string, preview_day> const* flags = kid == preview_tkey("had_country_flag") ? &c.flag_dates :
				kid == preview_tkey("had_global_flag") ? &catalog.global_flags : scope.province ? &catalog.province_profiles[scope.province].flags : nullptr;
			if(!flags) return std::nullopt;
			const auto found = flags->find(flag);
			return found != flags->end() && double(catalog.today) - double(found->second) >= days;
		}
		if(kid == preview_tkey("employed_advisor") && !scope.province) {
			for(auto const& a : c.advisors) {
				if(!a) continue;
				bool all = true, undecided = false;
				for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
					auto const& p = doc.nodes[part];
					std::string v = p.value;
					std::erase(v, '"');
					if(p.key == "category"sv) all = all && a->category == (v == "DIP"sv ? 1u : v == "MIL"sv ? 2u : 0u);
					else if(p.key == "type"sv) all = all && a->type == v;
					else if(p.key == "is_female"sv) all = all && a->female == (v == "yes"sv);
					else if(p.key == "is_male"sv) all = all && a->female != (v == "yes"sv);
					else if(p.key == "culture"sv) all = all && (v == "ROOT"sv || v == "PREV"sv ? a->culture == c.culture_key : a->culture == v);
					else if(p.key == "religion"sv) all = all && (v == "ROOT"sv || v == "PREV"sv ? a->religion == c.religion_key : a->religion == v);
					else undecided = true;
				}
				if(all && !undecided) return true;
				if(all && undecided) return std::nullopt;
			}
			return false;
		}
		// has_opinion_modifier = { who modifier }: the scope holds the modifier towards `who`; reverse_: `who` towards the scope.
		if(node.block && (kid == preview_tkey("has_opinion_modifier") || kid == preview_tkey("reverse_has_opinion_modifier"))) {
			static const std::string none;
			auto const* who_text = &none;
			auto const* modifier_text = &none;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "who"sv) who_text = &doc.nodes[part].value;
				else if(doc.nodes[part].key == "modifier"sv) modifier_text = &doc.nodes[part].value;
			}
			std::string who_storage, modifier_storage;
			auto const& who = preview_unquoted(*who_text, who_storage);
			auto const& modifier = preview_unquoted(*modifier_text, modifier_storage);
			const auto other = preview_scope_country(scope, who);
			if(!other) return std::nullopt;
			if(!*other || *other >= catalog.countries.size()) return false;
			const bool reverse = node.key.starts_with("reverse_");
			auto const& holder = reverse ? catalog.countries[*other] : c;
			const unsigned target = reverse ? scope.country : *other;
			return std::ranges::any_of(holder.opinions, [&](auto const& o) { return o.target == target && o.modifier == modifier; });
		}
		// has_opinion = { who value }: the scope's opinion of `who` is at least `value` (reverse_has_opinion: `who`'s of the
		// scope); decided when the whole range of preview_opinion_range is on one side.
		if(node.block && (kid == preview_tkey("has_opinion") || kid == preview_tkey("reverse_has_opinion"))) {
			std::string who;
			double threshold = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "who"sv) who = doc.nodes[part].value;
				else if(doc.nodes[part].key == "value"sv) threshold = std::atof(doc.nodes[part].value.c_str());
			}
			std::erase(who, '"');
			const auto other = preview_scope_country(scope, who);
			if(!other || !*other) return std::nullopt;
			const bool reverse = node.key.starts_with("reverse_");
			const auto range = reverse ? preview_opinion_range(catalog, *other, scope.country) : preview_opinion_range(catalog, scope.country, *other);
			if(!range) return std::nullopt;
			if(range->first >= threshold) return true;
			if(range->second < threshold) return false;
			return std::nullopt;
		}
		// num_of_estate_privileges = { estate value }: privileges held of that estate (a privilege's estate is its key's
		// prefix, estate_nobles_strong_duchies, as common/estate_privileges carries no estate field).
		if(node.block && kid == preview_tkey("num_of_estate_privileges")) {
			std::string estate;
			double at_least = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "estate"sv) estate = doc.nodes[part].value;
				else if(doc.nodes[part].key == "value"sv) at_least = std::atof(doc.nodes[part].value.c_str());
			}
			if(estate.empty()) return std::nullopt;
			const auto held = std::ranges::count_if(c.privilege_keys, [&](std::string const& k) { return k.starts_with(estate + "_"); });
			return double(held) >= at_least;
		}
		if(kid == preview_tkey("any_rival_country")) return false; // rivals are the player's or the AI's choice, none here
		if(kid == preview_tkey("any_hired_mercenary_company")) return false; // the preview hires no mercenary companies
		if(node.block && kid == preview_tkey("privateer_power")) return false; // privateer_power = { country share }: no privateers in the preview
		// Trade company investments (FUN_140d12520): num_investments_in_trade_company_region = { investment value } counts
		// the scope country's (a province scope: its owner's) investments of that kind in the scope province's trade
		// company region; has_trade_company_investment_in_area = { investment investor } asks whether the investor holds
		// it in the scope province's area.
		if(node.block && (kid == preview_tkey("num_investments_in_trade_company_region") || kid == preview_tkey("has_trade_company_investment_in_area"))) {
			if(!scope.province || scope.province >= catalog.province_profiles.size()) return std::nullopt;
			std::string investment, investor;
			double at_least = 1;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				auto const& p = doc.nodes[part];
				if(p.key == "investment"sv) investment = p.value;
				else if(p.key == "investor"sv) investor = p.value;
				else if(p.key == "value"sv) at_least = preview_script_number(p.value);
			}
			if(kid == preview_tkey("has_trade_company_investment_in_area")) {
				const auto who = preview_scope_country(scope, investor.empty() ? std::string_view("THIS") : std::string_view(investor));
				if(!who) return std::nullopt;
				auto const& area = catalog.province_profiles[scope.province].area_key;
				return std::ranges::any_of(catalog.investments_made, [&](auto const& made) {
					return made.country == *who && made.area == area && (investment.empty() || catalog.trade_investments[made.def].key == investment);
				});
			}
			const unsigned who = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : scope.country;
			const std::string region = scope.province < catalog.trade_company_region.size() ? catalog.trade_company_region[scope.province] : std::string{};
			double count = 0;
			if(!region.empty())
				for(auto const& made : catalog.investments_made) {
					if(made.country != who || catalog.trade_investments[made.def].key != investment) continue;
					for(size_t q = 1; q < catalog.province_profiles.size() && q < catalog.trade_company_region.size(); ++q)
						if(catalog.province_profiles[q].area_key == made.area && !catalog.trade_company_region[q].empty()) {
							if(catalog.trade_company_region[q] == region) ++count;
							break;
						}
				}
			return count >= at_least;
		}
		// colonial_parent = { ... }: a colonial nation's overlord; a country that is not one has none.
		if(kid == preview_tkey("colonial_parent") && !scope.province) {
			const bool colonial = c.subject_type == "colony"sv || c.subject_type == "crown_colony"sv || c.subject_type == "private_enterprise"sv ||
				c.subject_type == "self_governing_colony"sv;
			if(!colonial || !c.overlord) return false;
			auto inner = scope;
			if(!inner.root) inner.root = scope.country;
			inner.country = c.overlord;
			inner.prev = scope.province ? 0u : scope.country;
			return preview_eval_trigger(doc, index, inner);
		}
		// any_country / any_known_country = { ... }: some country on the map / some other country the scope knows (owns or
		// has discovered its capital: its history discovered_by names the scope's tag or technology group). Testing every
		// country inside every country's monthly roll was ten times too slow, so only blocks that never refer to another
		// scope (ROOT, FROM, PREV, THIS, event targets) are decided: which countries satisfy them is the same whoever asks,
		// computed once a day and cached; each asker then only looks through those. Other blocks stay undecided.
		if(node.block && (kid == preview_tkey("any_country") || kid == preview_tkey("any_known_country"))) {
			struct cached { const preview_catalog* catalog = nullptr; int day = -1; uint64_t epoch = 0; std::vector<unsigned> yes, open; };
			static std::unordered_map<const void*, int> independent; // 1: no scope words in the block, 2: some
			static std::unordered_map<const void*, cached> results;
			const void* id = &doc.nodes[index];
			std::unique_lock known_lock(preview_eval_cache_mutex);
			auto& known = independent[id];
			if(!known) {
				known = 1;
				std::vector<uint32_t> stack{index};
				while(!stack.empty() && known == 1) {
					const auto at = stack.back();
					stack.pop_back();
					for(auto child = doc.nodes[at].first_child; child; child = doc.nodes[child].next_sibling) {
						auto const& n = doc.nodes[child];
						for(std::string_view word : {std::string_view(n.key), std::string_view(n.value)}) {
							if(word.starts_with("event_target:") || word == "ROOT"sv || word == "FROM"sv || word == "PREV"sv || word == "THIS"sv ||
									word == "root"sv || word == "from"sv || word == "prev"sv || word == "this"sv || word == "Root"sv || word == "From"sv)
								known = 2;
						}
						if(n.block) stack.push_back(child);
					}
				}
			}
			known_lock.unlock();
			const auto counts = [&](unsigned other) {
				if(kid == preview_tkey("any_country")) return true;
				if(other == scope.country) return false;
				const auto cap = catalog.countries[other].capital;
				if(!cap || cap >= catalog.province_profiles.size()) return false;
				if(cap < catalog.owners.size() && catalog.owners[cap] == scope.country) return true;
				return std::ranges::any_of(catalog.province_profiles[cap].discovered_by, [&](std::string const& d) { return d == c.tag || d == c.technology_group_key; });
			};
			// A block that refers to another scope is evaluated for this asker: each country it knows (the cheap test
			// first), stopping at the first that holds.
			if(known != 1) {
				bool open = false;
				for(unsigned other = 1; other < catalog.countries.size(); ++other) {
					if(!catalog.countries[other].owned || !counts(other)) continue;
					auto inner = scope;
					if(!inner.root) inner.root = scope.country;
					inner.country = other;
					inner.prev = scope.province ? 0u : scope.country;
					inner.province = 0;
					const auto holds = preview_eval_trigger(doc, index, inner);
					if(holds == true) return true;
					if(!holds) open = true;
				}
				return open ? std::nullopt : std::optional<bool>(false);
			}
			std::unique_lock results_lock(preview_eval_cache_mutex);
			auto& entry = results[id];
			if(entry.catalog != &catalog || entry.day != int(catalog.today) || entry.epoch != preview_campaign_epoch) {
				entry = {&catalog, int(catalog.today), preview_campaign_epoch, {}, {}};
				for(unsigned other = 1; other < catalog.countries.size(); ++other) {
					if(!catalog.countries[other].owned) continue;
					auto inner = scope;
					inner.country = other;
					inner.prev = scope.province ? 0u : scope.country;
					inner.province = 0;
					const auto holds = preview_eval_trigger(doc, index, inner);
					if(holds == true) entry.yes.push_back(other);
					else if(!holds) entry.open.push_back(other);
				}
			}
			// Read under the lock: another catalog (the interface's copy, a study's) rebuilds the shared entry for itself.
			if(std::ranges::any_of(entry.yes, counts)) return true;
			if(std::ranges::any_of(entry.open, counts)) return std::nullopt;
			return false;
		}
		// has_casus_belli = { type target }: decided for the types only scripts grant (is_triggered_only), the ones the
		// preview tracks; for the others (the engine's own, from cores, claims ...) it stays undecided.
		if(kid == preview_tkey("has_casus_belli")) {
			std::string target, type;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "target"sv) { target = doc.nodes[part].value; std::erase(target, '"'); }
				else if(doc.nodes[part].key == "type"sv) { type = doc.nodes[part].value; std::erase(type, '"'); }
			}
			const auto other = preview_scope_country(scope, target);
			if(!other) return std::nullopt;
			return preview_has_casus_belli(catalog, scope.country, *other, type, scope.year);
		}
		// is_or_was_tag = { tag = X ... }: any of the tags (tag changes are not simulated, so the current tag).
		if(kid == preview_tkey("is_or_was_tag")) {
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].value == c.tag) return true;
			return false;
		}
		// trade_share = { country = X share = N } in a province scope: X's share of the trade power in the province's
		// trade node, in percent (preview_trading_bonus_month's table, Mercator's trade power).
		if(kid == preview_tkey("trade_share") && scope.province) {
			if(!catalog.trading_bonus_ready) return std::nullopt;
			std::string who; double share = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "country"sv) who = doc.nodes[part].value;
				else if(doc.nodes[part].key == "share"sv) share = std::atof(doc.nodes[part].value.c_str());
			}
			const auto country = preview_scope_country(scope, who);
			if(!country) return std::nullopt;
			const auto node_index = catalog.province_profiles[scope.province].trade_node_index;
			if(!node_index || node_index >= catalog.trade_power_share.size()) return share <= 0;
			const auto found = catalog.trade_power_share[node_index].find(*country);
			return (found == catalog.trade_power_share[node_index].end() ? 0.0 : found->second * 100.0) >= share;
		}
		// trading_part = { trade_goods = X value = F }: the country's share of the good's traded amount (the trading bonus
		// approximation's shares) is at least F.
		if(kid == preview_tkey("trading_part")) {
			if(!catalog.trading_bonus_ready) return std::nullopt;
			std::string goods; double share = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "trade_goods"sv) goods = doc.nodes[part].value;
				else if(doc.nodes[part].key == "value"sv) share = std::atof(doc.nodes[part].value.c_str());
			}
			const auto g = catalog.traded_share.find(goods);
			if(g == catalog.traded_share.end()) return share <= 0;
			const auto found = g->second.find(scope.country);
			return (found == g->second.end() ? 0.0 : found->second) >= share;
		}
		// trading_bonus = { trade_goods = X value = yes/no } (eu4_preview_trade.hpp preview_trading_bonus_month, an
		// approximation); undecided until first computed.
		if(kid == preview_tkey("trading_bonus")) {
			if(!catalog.trading_bonus_ready) return std::nullopt;
			std::string goods; bool want = true;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "trade_goods"sv) goods = doc.nodes[part].value;
				else if(doc.nodes[part].key == "value"sv) want = doc.nodes[part].value != "no"sv;
			}
			const auto found = catalog.trading_bonus.find(goods);
			const bool has = found != catalog.trading_bonus.end() && std::ranges::find(found->second, scope.country) != found->second.end();
			return has == want;
		}
		// <area> / <region> / <superregion> = { ... }: holds when any province of it does (read from the game's scripts:
		// the Japan discovery event needs NOT = { 1020 = { has_discovered = ROOT } } with japan_region = { has_discovered =
		// ROOT }, and 1020 is in japan_region, so the scope cannot mean all its provinces). Not traced in eu4.exe.
		// Each place's provinces in ascending order (preview_catalog::places, built once per catalog, not a scan of every
		// province per check). The lock is taken only to build it: the AI's parallel picks read it many times a day.
		auto const& places = preview_places(catalog);
		const auto place = places.find(node.key);
		if(place != places.end()) {
			// type = all: every province of it must hold (eu4's scope blocks take type = all / any; any is the default).
			bool all = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!doc.nodes[part].block && doc.nodes[part].key == "type"sv && doc.nodes[part].value == "all"sv) all = true;
			if(all) {
				bool open = false;
				for(const size_t p : place->second) {
					auto inner = scope;
					if(!inner.root) inner.root = scope.country;
					inner.province = uint16_t(p);
					if(p < catalog.owners.size() && catalog.owners[p]) inner.country = catalog.owners[p];
					const auto holds = preview_eval_trigger(doc, index, inner);
					if(holds == false) return false;
					if(!holds) open = true;
				}
				return open ? std::nullopt : std::optional<bool>(true);
			}
			bool any_province = false, open = false;
			for(const size_t p : place->second) {
				any_province = true;
				auto inner = scope;
				if(!inner.root) inner.root = scope.country;
				inner.province = uint16_t(p);
				if(p < catalog.owners.size() && catalog.owners[p]) inner.country = catalog.owners[p];
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) open = true;
			}
			if(any_province) return open ? std::nullopt : std::optional<bool>(false);
		}
		// has_government_power = { mechanic_type power_type value } / government_power_frozen = { mechanic_type power_type }:
		// the country has the mechanic (a reform grants it) and the power is at least value / frozen.
		if((kid == preview_tkey("has_government_power") || kid == preview_tkey("government_power_frozen")) && !scope.province) {
			std::string mechanic, power; double at_least = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				auto const& f = doc.nodes[part];
				if(f.key == "mechanic_type"sv) mechanic = f.value;
				else if(f.key == "power_type"sv) power = f.value;
				else if(f.key == "value"sv) at_least = std::atof(f.value.c_str());
			}
			const auto d = preview_gov_power_def(catalog, mechanic, power);
			if(!d || !c.government_attributes_known) return std::nullopt;
			if(!preview_has_mechanic(c, mechanic)) return false;
			if(kid == preview_tkey("government_power_frozen")) return c.gov_powers_frozen.contains(mechanic + "|" + power);
			return preview_gov_power(c, *d) >= at_least;
		}
		// has_trade_modifier = { who key }: a trade modifier of that key for that country runs in the province's trade node.
		if(kid == preview_tkey("has_trade_modifier") && scope.province && scope.province < catalog.province_profiles.size()) {
			std::string want_key;
			std::optional<unsigned> who;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "key"sv) want_key = doc.nodes[part].value;
				else if(doc.nodes[part].key == "who"sv) who = preview_scope_country(scope, doc.nodes[part].value);
			}
			if(!who) return std::nullopt;
			const auto n = catalog.province_profiles[scope.province].trade_node_index;
			return std::ranges::any_of(catalog.trade_modifiers, [&](auto const& m) {
				return m.node == n && m.country == *who && m.key == want_key && m.until > int(catalog.today); });
		}
		// is_in_war = { attackers defenders participants attacker_leader defender_leader casus_belli war_goal }: the scope
		// country is in a war that meets every one given (a leader is the side's first country).
		if(kid == preview_tkey("is_in_war") && !scope.province) {
			struct need { std::string key, value; };
			std::vector<need> needs;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!doc.nodes[part].block) needs.push_back({doc.nodes[part].key, doc.nodes[part].value});
			bool open = false;
			for(auto const& w : catalog.wars) {
				const auto in = [](auto const& side, unsigned id) { return std::ranges::find(side, id) != side.end(); };
				if(!in(w.attackers, scope.country) && !in(w.defenders, scope.country)) continue;
				std::optional<bool> fits = true;
				for(auto const& n : needs) {
					if(n.key == "casus_belli"sv) { if(w.casus_belli != n.value) fits = false; continue; }
					if(n.key == "war_goal"sv) { if(w.war_goal != n.value) fits = false; continue; }
					const auto who = preview_scope_country(scope, n.value);
					if(!who) { if(fits == true) fits = std::nullopt; continue; }
					bool ok = false;
					if(n.key == "attackers"sv) ok = in(w.attackers, *who);
					else if(n.key == "defenders"sv) ok = in(w.defenders, *who);
					else if(n.key == "participants"sv) ok = in(w.attackers, *who) || in(w.defenders, *who);
					else if(n.key == "attacker_leader"sv) ok = !w.attackers.empty() && w.attackers.front() == *who;
					else if(n.key == "defender_leader"sv) ok = !w.defenders.empty() && w.defenders.front() == *who;
					else { fits = std::nullopt; continue; }
					if(!ok) fits = false;
				}
				if(fits == true) return true;
				if(!fits) open = true;
			}
			return open ? std::nullopt : std::optional<bool>(false);
		}
		// has_spy_network_from = { who value }: spy networks are not modelled; no country builds one.
		if(kid == preview_tkey("has_spy_network_from") || kid == preview_tkey("has_spy_network_in")) return false;
		// calc_true_if = { amount = N <conditions> }: at least N of the conditions hold (undecided when the undecided ones
		// could tip it).
		if(kid == preview_tkey("calc_true_if")) {
			int amount = 1, holds = 0, open = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block && doc.nodes[part].key == "amount"sv) { amount = std::atoi(doc.nodes[part].value.c_str()); continue; }
				// An all_<country scope> inside calc_true_if counts each country it matches (estate_nobles_strong_duchies:
				// two or more vassals, marches or unions; 13 countries hold it in the 1445 save).
				if(auto const& pk = doc.nodes[part].key; doc.nodes[part].block && !scope.province && (pk == "all_subject_country"sv || pk == "all_ally"sv ||
						pk == "all_neighbor_country"sv || pk == "all_enemy_country"sv)) {
					for(const auto k : preview_related_countries(catalog, scope.country, pk)) {
						if(!catalog.countries[k].owned) continue;
						auto inner = scope;
						if(!inner.root) inner.root = scope.country;
						inner.country = k;
						inner.prev = scope.country;
						const auto r = preview_eval_trigger(doc, part, inner);
						if(r == true) ++holds; else if(!r) ++open;
					}
					continue;
				}
				const auto r = preview_eval_trigger_node(doc, part, scope);
				if(r == true) ++holds; else if(!r) ++open;
			}
			if(holds >= amount) return true;
			if(holds + open < amount) return false;
			return std::nullopt;
		}
		// custom_trigger_tooltip = { tooltip = X <conditions> } and hidden_trigger = { <conditions> }: the conditions.
		if(kid == preview_tkey("custom_trigger_tooltip") || kid == preview_tkey("hidden_trigger")) return preview_eval_trigger(doc, index, scope);
		// capital_scope: the scope country's capital (from a province scope too); a country without one fails.
		if(kid == preview_tkey("capital_scope") && !c.capital) return false;
		if(kid == preview_tkey("capital_scope") && c.capital) {
			auto inner = scope;
			inner.province = c.capital;
			return preview_eval_trigger(doc, index, inner);
		}
		// Block forms handled further down: the estate checks, has_estate_led_regency = { estate } and parameterised
		// scripted triggers. Any other block is undecided.
		if(!(kid == preview_tkey("estate_loyalty") || kid == preview_tkey("estate_influence") || kid == preview_tkey("has_estate_influence_modifier") || kid == preview_tkey("estate_territory") ||
				kid == preview_tkey("has_estate_led_regency") || kid == preview_tkey("ruler_has_personality_ancestor") || kid == preview_tkey("heir_has_personality_ancestor") ||
				kid == preview_tkey("consort_has_personality_ancestor") || kid == preview_tkey("has_trade_modifier") || kid == preview_tkey("has_global_modifier_value") || kid == preview_tkey("has_government_power") || kid == preview_tkey("government_power_frozen") || catalog.scripted_triggers.contains(node.key)))
			return std::nullopt;
	}
	// core_claim = <country>: a core on a province that country owns. Claims are the separate `claim` trigger: eu4.exe's
	// two evaluators (FUN_140c686f0 / FUN_140c68d50, sharing the HAVE_CORE_CLAIM_AGAINST tooltip FUN_140c68a80) test
	// different bits of the relation byte +0x45 (8 and 4), and the base game's cb_core ("provinces that are rightfully
	// ours", core_claim) and cb_conquest ("provinces that we have claims on", claim) would otherwise be the same.
	if(kid == preview_tkey("core_claim") && !node.block && !scope.province) {
		const auto other = preview_scope_country(scope, node.value);
		if(!other) return std::nullopt;
		if(catalog.owner_index && *other < catalog.owner_index->size()) {
			for(const auto p : (*catalog.owner_index)[*other])
				if(std::ranges::find(catalog.province_profiles[p].core_countries, scope.country) != catalog.province_profiles[p].core_countries.end()) return true;
			return false;
		}
		for(const size_t p : preview_provinces_of(catalog.owners, *other, catalog.province_profiles.size())) {
			auto const& pr = catalog.province_profiles[p];
			if(std::ranges::find(pr.core_countries, scope.country) != pr.core_countries.end()) return true;
		}
		return false;
	}
	// is_neighbor_of = <country>: they share a land border (preview_border_countries).
	if(kid == preview_tkey("is_neighbor_of") && !node.block && !scope.province) {
		const auto other = preview_scope_country(scope, node.value);
		if(!other) return std::nullopt;
		return std::ranges::binary_search(preview_border_countries(catalog, scope.country), *other);
	}
	if(kid == preview_tkey("factor")) return true; // a mean_time_to_happen modifier's factor, not a condition
	if(kid == preview_tkey("tooltip") && !node.block) return true; // custom_trigger_tooltip's text, not a condition
	if(kid == preview_tkey("always") && (yes || no)) return yes;
	// papacy_active: the scope's religion (a province's own religion in province scope) has an active papacy (religion data
	// papacy_active; which religion the trigger reads is inferred).
	if(kid == preview_tkey("papacy_active") && (yes || no)) {
		auto const& religion = scope.province && scope.province < catalog.province_profiles.size() ? catalog.province_profiles[scope.province].religion_key : c.religion_key;
		const auto found = catalog.papacy_active.find(religion);
		return (found != catalog.papacy_active.end() && found->second) == yes;
	}
	// is_religion_enabled: a religion without a `date` is enabled from the start; a dated one (protestant ...) once some
	// country or province holds it.
	if(kid == preview_tkey("is_religion_enabled")) {
		const auto found = catalog.religion_enabled.find(value);
		if(found == catalog.religion_enabled.end()) return std::nullopt;
		if(found->second) return true;
		for(auto const& other : catalog.countries) if(other.owned && other.religion_key == value) return true;
		for(auto const& profile : catalog.province_profiles) if(profile.religion_key == value) return true;
		return false;
	}
	// Mechanics the preview has no state for yet are as at the start, where none is set: native policies, cults,
	// incidents, personal deities, disasters, privateers, Curia cardinals, reformation centers, the old missions.
	if(kid == preview_tkey("has_personal_deity")) return c.personal_deity == value;
	if(kid == preview_tkey("native_policy") || kid == preview_tkey("has_adopted_cult") || kid == preview_tkey("is_incident_active") ||
			kid == preview_tkey("has_cardinal") || kid == preview_tkey("is_reformation_center") || kid == preview_tkey("has_mission") ||
			kid == preview_tkey("is_rival") || kid == preview_tkey("mission_completed"))
		return no; // also rivals and completed missions, which only the player's or the AI's choices make
	// Estate privileges: the history's (granting and revoking during play are the player's or the AI's choice).
	if(kid == preview_tkey("has_estate_privilege")) return std::ranges::find(c.privilege_keys, value) != c.privilege_keys.end();
	if(kid == preview_tkey("num_of_subjects")) return double(c.subjects.size()) >= number();
	// is_in_large_debt (the country flag +0x28a0, set monthly from FUN_14033d390): unless the country went bankrupt in
	// the last BANKRUPTCY_DURATION years, it has loans and a negative monthly balance, or its
	// loans add up to more than 60 times its income terms (country +0x770, some categories left out; the tooltip is
	// IN_DEBT_YEARS, so read as 5 years of monthly income). Mercator's income terms: taxation, production and trade; the
	// balance is that income less the land and naval upkeep and interest.
	// is_in_deficit: a negative monthly balance (approximate: income less loan interest and army and navy upkeep; advisors,
	// states and forts are left out).
	if(kid == preview_tkey("is_in_deficit") && (yes || no) && !scope.province) {
		const double trade = scope.country < catalog.country_trade_income.size() ? catalog.country_trade_income[scope.country] : 0.0;
		double interest = 0;
		for(auto const& l : c.military.loans) interest += l.amount * l.interest / 100.0 / 12.0;
		const double balance = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade - interest -
			preview_land_upkeep(catalog, scope.country) - preview_naval_upkeep(catalog, scope.country);
		return (balance < 0) == yes;
	}
	// Coalitions (eu4_preview_ai_coalitions.hpp): is_in_coalition (FUN_140cbdc10: a coalition target whose coalition has
	// members), leads_coalition (FUN_140cbf020: the first member), coalition_target = X (FUN_140c86140), is_in_coalition_war
	// (FUN_140d94740: a war of a coalition casus belli the country fights in), num_of_coalition_members = N (the members of
	// the coalition it is in, or else of the one against it; inferred, the trigger's code not located).
	if((kid == preview_tkey("is_in_coalition") || kid == preview_tkey("leads_coalition") || kid == preview_tkey("is_in_coalition_war")) && (yes || no) && !scope.province) {
		const unsigned t = c.coalition_target;
		const bool in = t && t < catalog.countries.size() && !catalog.countries[t].coalition_members.empty();
		if(kid == preview_tkey("is_in_coalition")) return in == yes;
		if(kid == preview_tkey("leads_coalition")) return (in && catalog.countries[t].coalition_members.front() == scope.country) == yes;
		const bool fighting = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			const auto def = catalog.cb_types.find(w.casus_belli);
			return def != catalog.cb_types.end() && def->second.coalition &&
				(std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end());
		});
		return fighting == yes;
	}
	if(kid == preview_tkey("coalition_target") && !node.block && !scope.province) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && c.coalition_target == *who;
	}
	if(kid == preview_tkey("num_of_coalition_members") && !node.block && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		const unsigned t = c.coalition_target;
		const size_t members = t && t < catalog.countries.size() ? catalog.countries[t].coalition_members.size() : c.coalition_members.size();
		return double(members) >= std::atof(value.c_str());
	}
	if(kid == preview_tkey("has_harmonized_with") && !node.block) return false;
	// vassal = N: subjects of a vassal type (vassal, march, daimyo_vassal, client_vassal, client_march; inferred).
	if(kid == preview_tkey("vassal") && !node.block && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		double count = 0;
		for(unsigned k = 1; k < catalog.countries.size(); ++k) {
			auto const& o = catalog.countries[k];
			if(o.overlord == scope.country && o.owned && (o.subject_type == "vassal"sv || o.subject_type == "march"sv || o.subject_type == "daimyo_vassal"sv ||
					o.subject_type == "client_vassal"sv || o.subject_type == "client_march"sv)) ++count;
		}
		return count >= number();
	}
	// legitimacy_equivalent = N: legitimacy, or for a republic republican tradition, for a theocracy devotion, for a steppe
	// horde horde unity (meritocracy needs the Mandate of Heaven; inferred from the game's description).
	if(kid == preview_tkey("legitimacy_equivalent") && !node.block && !scope.province) {
		double v = c.legitimacy;
		if(preview_uses_horde_unity(catalog, c)) v = c.horde_unity;
		else if(c.gov_republic) v = c.republican_tradition;
		else if(c.gov_religion) v = c.devotion;
		return v >= number();
	}
	if(kid == preview_tkey("is_in_large_debt") && (yes || no) && !scope.province) {
		const double trade = scope.country < catalog.country_trade_income.size() ? catalog.country_trade_income[scope.country] : 0.0;
		const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade;
		double loans = 0, interest = 0;
		for(auto const& l : c.military.loans) { loans += l.amount; interest += l.amount * l.interest / 100.0 / 12.0; }
		if(c.last_bankruptcy != INT_MIN && int(catalog.today) - c.last_bankruptcy < int(catalog.defines.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0)) return no;
		const bool deficit = !c.military.loans.empty() && income - interest - preview_land_upkeep(catalog, scope.country) - preview_naval_upkeep(catalog, scope.country) < 0;
		return (deficit || loans > 60.0 * income) == yes;
	}
	// num_of_cardinals = N: the active cardinals in the country's provinces (preview_start_cardinals); undecided before
	// they are placed.
	if(kid == preview_tkey("num_of_cardinals") && !node.block && !scope.province) {
		if(!catalog.cardinals_placed) return std::nullopt;
		size_t count = 0;
		for(const auto p : catalog.cardinals) if(p < catalog.owners.size() && catalog.owners[p] == scope.country) ++count;
		return double(count) >= number();
	}
	// ruler_culture = X: the ruler's culture (the history monarch's culture, else the primary culture) is X's ruler's
	// culture (a country) or X (a culture key).
	if(kid == preview_tkey("ruler_culture") && !node.block && !scope.province) {
		const auto culture_of = [&](preview_country const& k) { return k.ruler_culture_key.empty() ? k.culture_key : k.ruler_culture_key; };
		if(catalog.culture_groups.contains(value)) return culture_of(c) == value;
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && *who < catalog.countries.size() && culture_of(c) == culture_of(catalog.countries[*who]);
	}
	// offensive_war_with / defensive_war_with = X: the country attacks / defends in a war against X.
	if((kid == preview_tkey("offensive_war_with") || kid == preview_tkey("defensive_war_with")) && !node.block && !scope.province) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		const bool attacking = kid == preview_tkey("offensive_war_with");
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			auto const& ours = attacking ? w.attackers : w.defenders;
			auto const& theirs = attacking ? w.defenders : w.attackers;
			return std::ranges::find(ours, scope.country) != ours.end() && std::ranges::find(theirs, *who) != theirs.end();
		});
	}
	// Trade leagues and holy orders are not modelled: no country is in a league, no province has a holy order.
	// Trade leagues: members know their leader (history's Hanseatic League); joining and leaving are not modelled.
	if((kid == preview_tkey("is_in_trade_league") || kid == preview_tkey("is_trade_league_leader")) && (yes || no) && !scope.province) {
		const bool leader = std::ranges::any_of(catalog.countries, [&](auto const& k) { return k.owned && k.trade_league_leader == scope.country; });
		const bool in = leader || c.trade_league_leader;
		return (kid == preview_tkey("is_trade_league_leader") ? leader : in) == yes;
	}
	if(kid == preview_tkey("is_in_trade_league_with")) return false;
	if(kid == preview_tkey("holy_order") && !node.block) return false;
	// same_continent = X (country scope): the two capitals are on one continent.
	if(kid == preview_tkey("same_continent") && !node.block && !scope.province) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		if(!*who || *who >= catalog.countries.size()) return false;
		const auto a = c.capital, b = catalog.countries[*who].capital;
		if(!a || !b || a >= catalog.province_profiles.size() || b >= catalog.province_profiles.size()) return false;
		return catalog.province_profiles[a].continent == catalog.province_profiles[b].continent;
	}
	// Embargoes and rebels are not modelled: no embargo, no rebel army.
	if(kid == preview_tkey("trade_embargo_by") || kid == preview_tkey("trade_embargoing")) return false;
	// num_of_rebel_armies = N: the armies of the rebel factions rising in the country.
	if(kid == preview_tkey("num_of_rebel_armies") && !node.block) {
		int armies = 0;
		for(auto const& army : catalog.armies)
			if(army.rebel_faction && !army.units.empty())
				for(auto const& f : catalog.rebel_factions) armies += f.id == army.rebel_faction && f.country == scope.country;
		return double(armies) >= number();
	}
	// is_papal_controller: the Curia controller. The 1444 save has the religion's papal_tag (common/religions, vanilla PAP)
	// as controller; control changes through invested papal influence, which is not modelled, so it stays there.
	if(kid == preview_tkey("is_papal_controller") && (yes || no))
		return (c.owned && std::ranges::find(catalog.papal_tags, c.tag) != catalog.papal_tags.end()) == yes;
	if(kid == preview_tkey("naval_forcelimit") && !node.block && !scope.province && c.economy.known) return c.economy.naval_force_limit >= number();
	if(kid == preview_tkey("trade_efficiency") && !node.block && !scope.province) return preview_trade_efficiency(c) >= number();
	// sailors_percentage = F: the sailor pool over its maximum.
	if(kid == preview_tkey("sailors_percentage") && !node.block && !scope.province && c.economy.known)
		return c.economy.max_sailors > 0 ? c.military.sailors / c.economy.max_sailors >= number() : 0.0 >= number();
	// luck: a lucky nation (preview_choose_lucky_nations). The random-lucky rule (RANDOM_LUCKY_* defines) is not modelled.
	if(kid == preview_tkey("luck") && (yes || no) && !scope.province) return c.lucky == yes;
	// has_advisor = yes: an advisor is employed. current_icon: Orthodox icons are not modelled (none chosen).
	if(kid == preview_tkey("has_advisor") && (yes || no) && !scope.province) return std::ranges::any_of(c.advisors, [](auto const& a) { return a.has_value(); }) == yes;
	if(kid == preview_tkey("current_icon") && !node.block) return false;
	// has_truce: a truce of the country runs. is_bankrupt: it went bankrupt within BANKRUPTCY_DURATION (5) years
	// (country +0xe00, as GoBankrupt and the AI's test FUN_1400bebd0 read it).
	if(kid == preview_tkey("has_truce") && (yes || no) && !scope.province)
		return std::ranges::any_of(catalog.truces, [&](auto const& t) { return (t.first == scope.country || t.second == scope.country) && t.until > catalog.today; }) == yes;
	if(kid == preview_tkey("is_bankrupt") && (yes || no) && !scope.province)
		return (c.last_bankruptcy != INT_MIN && int(catalog.today) - c.last_bankruptcy < int(catalog.defines.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0)) == yes;
	// Country values Mercator keeps: merchants, the land force limit, the yearly corruption change.
	if(kid == preview_tkey("num_of_merchants") && !node.block && !scope.province) return c.merchants >= number();
	if(kid == preview_tkey("land_forcelimit") && !node.block && !scope.province && c.economy.known) return c.economy.land_force_limit >= number();
	if(kid == preview_tkey("yearly_corruption_increase") && !node.block && !scope.province) return preview_country_modifier(c, "yearly_corruption") >= number();
	// neighbors_tech_discount = x (eu4.exe FUN_140cef890): for each technology category, the neighbour-bonus source's cost
	// modifier (preview_neighbor_tech_month), negated; true when any is at least x (fixed point, 1000 = 1).
	if(kid == preview_tkey("neighbors_tech_discount") && !node.block && !scope.province) {
		const auto x = std::lround(number() * 1000.0);
		for(const double applied : c.neighbor_tech_applied) if(std::lround(-applied * 1000.0) >= x) return true;
		return false;
	}
	// num_of_streltsy: streltsy regiments are not modelled (none).
	if(kid == preview_tkey("num_of_streltsy") && !node.block) return 0.0 >= number();
	// truce_with = X: a truce between the two runs.
	if(kid == preview_tkey("truce_with") && !node.block && !scope.province) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return std::ranges::any_of(catalog.truces, [&](auto const& t) {
			return ((t.first == scope.country && t.second == *who) || (t.first == *who && t.second == scope.country)) && t.until > catalog.today; });
	}
	// ruler_religion = X: the ruler's religion is X, or (a scope) that country's state religion.
	if(kid == preview_tkey("ruler_religion") && !node.block && !scope.province) {
		if(catalog.religion_country_modifiers.contains(value) || catalog.religion_groups.contains(value) ||
				std::ranges::any_of(catalog.countries, [&](auto const& k) { return k.religion_key == value; }))
			return preview_ruler_religion(c) == value;
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && *who < catalog.countries.size() && preview_ruler_religion(c) == catalog.countries[*who].religion_key;
	}
	// reform_desire = N: the Papacy's reform desire (preview_reform_desire_year).
	if(kid == preview_tkey("reform_desire") && !node.block) return catalog.reform_desire >= number();
	// trade_income_percentage = F: trade income's share of the monthly income (taxation, production and trade), as a
	// fraction.
	if(kid == preview_tkey("trade_income_percentage") && !node.block && !scope.province) {
		const double trade = scope.country < catalog.country_trade_income.size() ? catalog.country_trade_income[scope.country] : 0.0;
		const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade;
		return income > 0 && trade / income >= number();
	}
	// average_unrest = N: the mean unrest (preview_province_unrest) of the country's provinces.
	if(kid == preview_tkey("average_unrest") && !node.block && !scope.province) {
		double sum = 0; size_t count = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country))
			if(catalog.owners[p] == scope.country) { sum += preview_province_unrest(catalog, uint16_t(p)).total; ++count; }
		return count && sum / double(count) >= number();
	}
	if(kid == preview_tkey("num_of_allies")) return double(c.allies.size()) >= number();
	if(kid == preview_tkey("reform_level")) return double(preview_reform_levels_filled(catalog, c)) >= number();
	if(kid == preview_tkey("num_of_royal_marriages")) return double(c.royal_marriages.size()) >= number();
	// has_parliament = yes: one of the country's reforms has the custom attribute has_parliament.
	if(kid == preview_tkey("has_parliament") && (yes || no))
		return std::ranges::any_of(c.reform_keys, [&](std::string const& r) {
			const auto found = catalog.reform_data_by_key.find(r);
			return found != catalog.reform_data_by_key.end() && std::ranges::find(found->second.attributes, std::string("has_parliament")) != found->second.attributes.end();
		}) == yes;
	// current_debate = <issue>: the parliament debates that issue; current_size_of_parliament = N: at least N seats
	// (owned provinces with a seat, eu4_preview_parliament.hpp's count).
	if(kid == preview_tkey("current_debate")) {
		const auto found = catalog.parliaments.find(scope.country);
		return found != catalog.parliaments.end() && found->second.issue == value;
	}
	if(kid == preview_tkey("current_size_of_parliament")) {
		size_t seats = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == scope.country && catalog.province_profiles[p].parliament) ++seats;
		return double(seats) >= number();
	}
	// army_size_percentage / navy_size_percentage = X: regiments (ships) over the land (naval) force limit.
	if(kid == preview_tkey("army_size_percentage") || kid == preview_tkey("navy_size_percentage")) {
		const bool navy = kid == preview_tkey("navy_size_percentage");
		const double limit = navy ? c.economy.naval_force_limit : c.economy.land_force_limit;
		if(limit <= 0) return std::nullopt;
		size_t units = 0;
		for(auto const& army : catalog.armies) if(army.owner == scope.country && army.navy == navy) units += army.units.size();
		return double(units) / limit >= number();
	}
	// army_size = N: N regiments or more in the country's armies (inferred). It was left undecided while estates started at
	// 30, when seize_land's x 0.2 (NOT all estates at 50 and NOT army_size = 6) would have hit every small country; with
	// the start at 50 it only bites after a loss of loyalty: the 1445 save's heirless theocracies after theocracy.1 seize
	// with 6 regiments (Muenster, Trier, Utrecht, Liege) and not with 5 (Augsburg, Alsace, Mainz, Salzburg, Verden, Magdeburg).
	if(kid == preview_tkey("army_size") && !node.block && !scope.province) {
		size_t units = 0;
		for(auto const& army : catalog.armies) if(army.owner == scope.country && !army.navy) units += army.units.size();
		return double(units) >= number();
	}
	// land_maintenance / naval_maintenance = X: the slider at X or more.
	if(kid == preview_tkey("land_maintenance") && !node.block && !scope.province) return c.land_maintenance >= number();
	if(kid == preview_tkey("naval_maintenance") && !node.block && !scope.province) return c.naval_maintenance >= number();
	// None in the preview yet: defenders of the faith, forced conversions, incidents, estate-led regencies.
	if(kid == preview_tkey("is_defender_of_faith") && (yes || no)) return no;
	// num_of_trade_companies: the trade company regions where the country has provinces in its company;
	// num_of_strong_trade_companies: those with TRADE_COMPANY_STRONG_LIMIT of the region's trade power, as counted by the
	// last preview_trade_companies_month.
	if(kid == preview_tkey("num_of_trade_companies") || kid == preview_tkey("num_of_strong_trade_companies")) {
		std::vector<std::string> regions;
		for(size_t p = 1; p < catalog.in_trade_company.size() && p < catalog.owners.size(); ++p)
			if(catalog.in_trade_company[p] && catalog.owners[p] == scope.country && std::ranges::find(regions, catalog.trade_company_region[p]) == regions.end())
				regions.push_back(catalog.trade_company_region[p]);
		if(kid == preview_tkey("num_of_strong_trade_companies"))
			return double(scope.country < catalog.strong_trade_companies.size() ? catalog.strong_trade_companies[scope.country] : 0) >= number();
		return double(regions.size()) >= number();
	}
	// has_secondary_religion = yes / <religion>, secondary_religion = <religion or scope word>: the country's secondary
	// religion (the history's, then the secondary_religion effect).
	if(kid == preview_tkey("has_secondary_religion")) return (yes || no) ? (!c.secondary_religion_key.empty()) == yes : c.secondary_religion_key == value;
	if(kid == preview_tkey("secondary_religion") && !node.block) {
		if(yes || no) return (!c.secondary_religion_key.empty()) == yes;
		if(catalog.religion_groups.contains(value)) return c.secondary_religion_key == value;
		const auto other = preview_scope_country(scope, value);
		if(!other) return std::nullopt;
		return *other && *other < catalog.countries.size() && c.secondary_religion_key == catalog.countries[*other].religion_key;
	}
	if(kid == preview_tkey("is_force_converted") && (yes || no)) return no;
	if(kid == preview_tkey("is_incident_happened")) return false;
	if(kid == preview_tkey("has_estate_led_regency") && (yes || no)) return no;
	if(kid == preview_tkey("has_estate_led_regency") && node.block) return false; // estate-led regencies are not modelled
	// has_wartaxes: war taxes are raised (preview_country::war_taxes, country +0xd08).
	if(kid == preview_tkey("has_wartaxes") && (yes || no)) return c.war_taxes == yes;
	// knows_country = X: the country owns X's capital or the capital's history discovered_by names its group or tag.
	if(kid == preview_tkey("knows_country")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		if(!*who || *who >= catalog.countries.size()) return false;
		if(!catalog.countries[*who].owned) return false; // a country that does not exist is not known (its capital is gone)
		const auto cap = catalog.countries[*who].capital;
		if(!cap || cap >= catalog.province_profiles.size()) return std::nullopt;
		if(cap < catalog.owners.size() && catalog.owners[cap] == scope.country) return true;
		return std::ranges::any_of(catalog.province_profiles[cap].discovered_by, [&](std::string const& d) { return d == c.tag || d == c.technology_group_key; });
	}
	// None in the preview yet: imperial incidents, the Council of Trent (no reformation), heirs leading armies.
	if(kid == preview_tkey("active_imperial_incident")) return false;
	if(kid == preview_tkey("council_position")) return false;
	if(kid == preview_tkey("is_heir_leader") && (yes || no)) {
		const int now = catalog.start_days + int(catalog.today);
		const bool leads = scope.country < catalog.management.size() && std::ranges::any_of(catalog.management[scope.country].roster, [&](auto const& r) { return r.person == 2 && r.death > now; });
		return leads == yes;
	}
	// has_discovered = <province id> (country scope): the province's history discovered_by names the country's technology
	// group or tag, or the country owns it (exploration during play is not simulated).
	if(kid == preview_tkey("has_discovered") && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		const unsigned id = unsigned(std::atoi(value.c_str()));
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
			auto const& profile = catalog.province_profiles[p];
			if(profile.original_id != id) continue;
			if(p < catalog.owners.size() && catalog.owners[p] == scope.country) return true;
			return std::ranges::any_of(profile.discovered_by, [&](std::string const& d) { return d == c.tag || d == c.technology_group_key; });
		}
		return false;
	}
	// accepted_culture = X: X is one of the country's accepted cultures (the history's; promotions in play are choices).
	if(kid == preview_tkey("accepted_culture")) return std::ranges::find(c.accepted_culture_keys, value) != c.accepted_culture_keys.end();
	// uses_devotion: the government's reforms have has_devotion (theocracies), not the religion. seize_land's ai_will_do is 0
	// for a country that uses devotion and has no heir, so the HRE theocracies keep their land (1445 save: Alsace church 35).
	if(kid == preview_tkey("uses_devotion") && (yes || no) && c.gov_known) return c.gov_devotion == yes;
	// uses_piety / uses_karma / ... = yes: the country's religion has that flag.
	if(node.key.starts_with("uses_") && (yes || no)) return catalog.religion_uses.contains(c.religion_key + ":" + node.key) == yes;
	// None in the preview yet: former colonial nations, revolutions.
	if(kid == preview_tkey("is_former_colonial_nation") && (yes || no)) return no;
	if(kid == preview_tkey("revolution_target_exists") && (yes || no)) return no;
	// has_active_policy = <policy>: the policy is among the country's active ones (preview_enact_policy).
	if(kid == preview_tkey("has_active_policy"))
		return std::ranges::any_of(c.active_policies, [&](auto const& a) { return a.policy < catalog.policies.size() && catalog.policies[a.policy].key == value; });
	// <religion> = N / <trade good> = N (country scope): at least N owned provinces of that religion / producing it.
	if(!scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		if(!std::atomic_ref<int>(catalog.goods_keys_ready).load(std::memory_order_acquire)) {
			const std::lock_guard lock(preview_eval_cache_mutex);
			if(!catalog.goods_keys_ready) {
				for(auto const& profile : catalog.province_profiles) if(!profile.goods_key.empty()) catalog.goods_keys_seen.insert(profile.goods_key);
				std::atomic_ref<int>(catalog.goods_keys_ready).store(1, std::memory_order_release);
			}
		}
		const bool religion = catalog.religion_groups.contains(node.key);
		if(religion || catalog.goods_keys_seen.contains(node.key)) {
			size_t count = 0;
			for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
				if(catalog.owners[p] == scope.country && (religion ? catalog.province_profiles[p].religion_key : catalog.province_profiles[p].goods_key) == node.key) ++count;
			return double(count) >= number();
		}
	}
	// An advisor type as a trigger (artist = 3): an employed advisor of the type with at least that skill.
	if(!scope.province && std::ranges::any_of(catalog.advisor_types, [&](auto const& t) { return t.key == node.key; }))
		return std::ranges::any_of(c.advisors, [&](auto const& a) { return a && a->type == node.key && double(a->skill) >= number(); });
	// hre_size = N: countries whose capital is in the Empire (the start's membership; no changes yet).
	if(kid == preview_tkey("hre_size")) {
		size_t members = 0;
		for(auto const& k : catalog.countries)
			if(k.owned && k.capital && k.capital < catalog.province_profiles.size() && catalog.province_profiles[k.capital].hre) ++members;
		return double(members) >= number();
	}
	// was_player: the country is played by a human (every seat; a seat taken over by the AI is not remembered).
	if(kid == preview_tkey("was_player") && (yes || no)) return preview_human(catalog, scope.country, catalog.player) == yes;
	// colony = N: colonies being settled; the preview has no colonisation yet.
	if(kid == preview_tkey("colony")) return 0.0 >= number();
	// Mechanics none have in the preview: Janissaries, Protestant church aspects (chosen by the player or the AI).
	if(kid == preview_tkey("num_of_janissaries")) return 0.0 >= number();
	if(kid == preview_tkey("has_church_aspect")) return false;
	// war_exhaustion = X: the modelled value (preview_war_exhaustion_month, land battles); after enemies have held the
	// country's provinces it is only a lower bound (occupation is not traced).
	if(kid == preview_tkey("war_exhaustion")) {
		if(c.war_exhaustion >= number()) return true;
		return c.war_exhaustion_lower_bound ? std::nullopt : std::optional<bool>(false);
	}
	// primitives = yes: the technology group has is_primitive = yes.
	if(kid == preview_tkey("primitives") && (yes || no)) return catalog.primitive_tech_groups.contains(c.technology_group_key) == yes;
	// manpower_percentage = X: the manpower pool over the maximum (the pool starts full, an approximation: see military_values).
	if(kid == preview_tkey("manpower_percentage")) {
		if(c.economy.max_manpower <= 0) return std::nullopt;
		return c.military.manpower / c.economy.max_manpower >= number();
	}
	if(kid == preview_tkey("has_privateers") && (yes || no)) return no;
	// The game rule for nations is its default, normal or historical.
	if(kid == preview_tkey("normal_or_historical_nations") && (yes || no)) return yes;
	if(kid == preview_tkey("is_institution_enabled")) {
		const auto at = std::ranges::find(catalog.institution_keys, value);
		if(at == catalog.institution_keys.end()) return std::nullopt;
		const auto k = size_t(at - catalog.institution_keys.begin());
		return k < catalog.institution_spawned.size() && catalog.institution_spawned[k];
	}
	// A scripted trigger: `name = yes` holds when its block holds, `name = no` when it does not. A parameterised call
	// (`name = { param = value ... }`) evaluates a copy of the block with each $param$ replaced by its value; a $param$
	// left without a value, or a [[param] conditional block, leaves it undecided.
	if(const auto scripted = catalog.scripted_triggers.find(node.key); scripted != catalog.scripted_triggers.end()) {
		if(node.block) {
			std::vector<std::pair<std::string, std::string>> params;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!doc.nodes[part].block) params.emplace_back("$" + doc.nodes[part].key + "$", doc.nodes[part].value);
			auto const& source = *catalog.event_documents[scripted->second.first];
			mercator::eu4::script::Document copy;
			copy.nodes.emplace_back();
			bool unresolved = false;
			const auto substitute = [&](std::string text) {
				for(auto const& [name, v] : params)
					for(size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + v.size())) text.replace(at, name.size(), v);
				if(text.find('$') != std::string::npos) unresolved = true;
				return text;
			};
			// Copies `from` (and its subtree) as the last child of `parent` in `copy`.
			std::function<void(uint32_t, uint32_t)> clone = [&](uint32_t from, uint32_t parent) {
				auto const& n = source.nodes[from];
				const auto at = uint32_t(copy.nodes.size());
				mercator::eu4::script::Node m = n;
				m.key = substitute(n.key);
				m.value = substitute(n.value);
				m.parent = parent; m.first_child = 0; m.next_sibling = 0;
				copy.nodes.push_back(std::move(m));
				if(!copy.nodes[parent].first_child) copy.nodes[parent].first_child = at;
				else {
					auto last = copy.nodes[parent].first_child;
					while(copy.nodes[last].next_sibling) last = copy.nodes[last].next_sibling;
					copy.nodes[last].next_sibling = at;
				}
				// [[name] ... ] keeps its content when the call passes name, [[!name] ... ] when it does not (the parser
				// gives the markers as bare words: "[[name]" and "]").
				std::vector<bool> keep;
				for(auto child = n.first_child; child; child = source.nodes[child].next_sibling) {
					auto const& c = source.nodes[child];
					if(!c.block && c.key.empty() && c.value.starts_with("[[") && c.value.ends_with("]")) {
						std::string name = c.value.substr(2, c.value.size() - 3);
						const bool negate = !name.empty() && name.front() == '!';
						if(negate) name.erase(0, 1);
						const bool given = std::ranges::any_of(params, [&](auto const& pr) { return pr.first == "$" + name + "$"; });
						keep.push_back(given != negate);
						continue;
					}
					if(!c.block && c.key.empty() && c.value == "]"sv && !keep.empty()) { keep.pop_back(); continue; }
					if(std::ranges::all_of(keep, [](bool k) { return k; })) clone(child, at);
				}
			};
			clone(scripted->second.second, 0);
			if(unresolved) return std::nullopt;
			return preview_eval_trigger(copy, copy.nodes[0].first_child, scope);
		}
		if(!yes && !no) return std::nullopt;
		const auto holds = preview_eval_trigger(*catalog.event_documents[scripted->second.first], scripted->second.second, scope);
		if(!holds) return std::nullopt;
		return *holds == yes;
	}
	if(scope.province) {
		auto const& profile = catalog.province_profiles[scope.province];
		const double development = profile.development[0] + profile.development[1] + profile.development[2];
		// A variable in place of the number (estate_church_develop_x: base_tax = "province_adm_var"): province variables are
		// not kept, so undecided.
		if((kid == preview_tkey("development") || kid == preview_tkey("base_tax") || kid == preview_tkey("base_production") || kid == preview_tkey("base_manpower")) &&
				!value.empty() && !std::isdigit(static_cast<unsigned char>(value[0])) && value[0] != '-' && value[0] != '.')
			return std::nullopt;
		if(kid == preview_tkey("development")) return development >= number();
		if(kid == preview_tkey("base_tax")) return profile.development[0] >= number();
		if(kid == preview_tkey("base_production")) return profile.development[1] >= number();
		if(kid == preview_tkey("base_manpower")) return profile.development[2] >= number();
		if(kid == preview_tkey("province_id")) return profile.original_id == unsigned(number());
		if(kid == preview_tkey("is_capital") && (yes || no)) return (c.capital == scope.province) == yes;
		// has_active_triggered_province_modifier = X: added to the province, and its potential and trigger hold there.
		if(kid == preview_tkey("has_active_triggered_province_modifier") && !node.block) {
			if(std::ranges::find(profile.triggered_modifiers, value) == profile.triggered_modifiers.end()) return false;
			const auto def = catalog.province_triggered_modifiers.find(value);
			if(def == catalog.province_triggered_modifiers.end() || def->second.document >= catalog.event_documents.size()) return std::nullopt;
			auto const& d = *catalog.event_documents[def->second.document];
			std::optional<bool> result = true;
			for(const auto block : {def->second.potential, def->second.trigger}) {
				if(!block) continue;
				const auto holds = preview_eval_trigger(d, block, scope);
				if(holds == false) return false;
				if(!holds) result = std::nullopt;
			}
			return result;
		}
		if(kid == preview_tkey("has_province_triggered_modifier") && !node.block)
			return std::ranges::find(profile.triggered_modifiers, value) != profile.triggered_modifiers.end();
		// has_owner_accepted_culture: the province's culture is accepted by its owner. province_trade_power = N.
		if(kid == preview_tkey("has_owner_accepted_culture") && (yes || no)) {
			const auto o = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u;
			if(!o || o >= catalog.countries.size() || profile.culture_key.empty()) return no;
			return preview_culture_accepted(catalog, catalog.countries[o], profile.culture_key) == yes;
		}
		if(kid == preview_tkey("province_trade_power") && !node.block) return preview_province_trade_power(catalog, scope.province) >= number();
		// has_state_patriach: patriarchs are consecrated by a state action (CONSECRATE_PATRIACH_...), not modelled: none.
		if(kid == preview_tkey("has_state_patriach") && (yes || no)) return no;
		// is_territory: an owned province outside its owner's states.
		if(kid == preview_tkey("is_territory") && (yes || no)) {
			const auto o = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u;
			if(!o) return no;
			return (!catalog.states.contains(profile.area_key + "|" + std::to_string(o))) == yes;
		}
		// is_state_core = X: a core of X that X owns in one of its states.
		if(kid == preview_tkey("is_state_core") && !node.block) {
			const auto who = value == "owner"sv ? std::optional<unsigned>(scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u) : preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			if(!*who || scope.province >= catalog.owners.size() || catalog.owners[scope.province] != *who) return false;
			if(std::ranges::find(profile.core_countries, *who) == profile.core_countries.end()) return false;
			return catalog.states.contains(profile.area_key + "|" + std::to_string(*who));
		}
		// unrest = N: the province's unrest (preview_province_unrest).
		if(kid == preview_tkey("unrest") && !node.block && !value.empty() && (std::isdigit(static_cast<unsigned char>(value[0])) || value[0] == '-'))
			return preview_province_unrest(catalog, scope.province).total >= number();
		// is_overseas: on another continent than its owner's capital.
		if(kid == preview_tkey("is_overseas") && (yes || no)) {
			const auto o = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u;
			const auto cap = o && o < catalog.countries.size() ? catalog.countries[o].capital : uint16_t(0);
			if(!cap || cap >= catalog.province_profiles.size()) return std::nullopt;
			return (catalog.province_profiles[cap].continent != profile.continent) == yes;
		}
		// units_in_province = <country>: that country has regiments in the province.
		if(kid == preview_tkey("units_in_province") && !node.block && !value.empty() && !std::isdigit(static_cast<unsigned char>(value[0]))) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			return std::ranges::any_of(catalog.armies, [&](auto const& army) { return !army.navy && army.owner == *who && army.location == scope.province && !army.units.empty(); });
		}
		// units_in_province = N: the regiments (of any owner) in the province.
		if(kid == preview_tkey("units_in_province") && !node.block && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
			size_t units = 0;
			for(auto const& army : catalog.armies) if(!army.navy && army.location == scope.province) units += army.units.size();
			return double(units) >= number();
		}
		if(kid == preview_tkey("has_port") && (yes || no)) return profile.coastal == yes;
		// Owner, controller, cores and claims (scope words or tags), culture, religion, goods, buildings, flags, modifiers.
		const unsigned owner = scope.province < catalog.owners.size() ? catalog.owners[scope.province] : 0u;
		const unsigned controller = scope.province < catalog.controllers.size() && catalog.controllers[scope.province] ? catalog.controllers[scope.province] : owner;
		if(kid == preview_tkey("owned_by") || kid == preview_tkey("controlled_by") || kid == preview_tkey("is_core") || kid == preview_tkey("is_claim") || kid == preview_tkey("is_permanent_claim")) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			if(kid == preview_tkey("owned_by")) return owner && owner == *who;
			if(kid == preview_tkey("controlled_by")) return controller && controller == *who;
			if(kid == preview_tkey("is_claim")) return std::ranges::find(profile.claim_countries, *who) != profile.claim_countries.end();
			// Permanent claims come only from add_permanent_claim (province history has none).
			if(kid == preview_tkey("is_permanent_claim")) return std::ranges::find(profile.permanent_claim_countries, *who) != profile.permanent_claim_countries.end();
			return std::ranges::find(profile.core_countries, *who) != profile.core_countries.end();
		}
		if(kid == preview_tkey("culture") || kid == preview_tkey("religion")) {
			// The province's start culture and religion (conversions in play are not modelled); ROOT compares with the root country's.
			std::string own = kid == preview_tkey("culture") ? profile.culture_key : profile.religion_key;
			if(own.empty()) return std::nullopt;
			if(value == "ROOT"sv || value == "FROM"sv || value == "THIS"sv || value == "PREV"sv || value == "owner"sv || value == "controller"sv) {
				const auto who = preview_scope_country(scope, value);
				if(!who || !*who) return std::nullopt;
				auto const& other = catalog.countries[*who];
				return own == (kid == preview_tkey("culture") ? other.culture_key : other.religion_key);
			}
			return own == value;
		}
		if(kid == preview_tkey("has_owner_culture") && (yes || no)) return owner && (profile.culture_key == catalog.countries[owner].culture_key) == yes;
		if(kid == preview_tkey("has_owner_religion") && (yes || no)) return owner && (profile.religion_key == catalog.countries[owner].religion_key) == yes;
		if(kid == preview_tkey("trade_goods")) return profile.goods_key == value;
		if(kid == preview_tkey("has_building")) return std::ranges::find(profile.buildings, value) != profile.buildings.end();
		if(kid == preview_tkey("is_city") && (yes || no)) return yes; // every owned province in 1444 is a city (colonies are not modelled)
		if(kid == preview_tkey("has_province_flag")) return profile.flags.contains(value);
		if(kid == preview_tkey("fort_level")) return profile.fort_level >= number();
		if(kid == preview_tkey("privateer_power")) return 0.0 >= number(); // no privateers in the preview
		// num_free_building_slots = N: the province's building slots not yet filled.
		if(kid == preview_tkey("num_free_building_slots")) return profile.building_slots - double(profile.buildings.size()) >= number();
		// has_siege: a siege of the province is going on; sieged_by = <country>: by that country.
		if(kid == preview_tkey("has_siege") && (yes || no))
			return std::ranges::any_of(catalog.sieges, [&](auto const& sg) { return sg.province == scope.province; }) == yes;
		if(kid == preview_tkey("sieged_by")) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			return std::ranges::any_of(catalog.sieges, [&](auto const& sg) { return sg.province == scope.province && sg.besieger == *who; });
		}
		if(kid == preview_tkey("province_has_center_of_trade_of_level")) return double(profile.center_of_trade) >= number();
		if(kid == preview_tkey("has_seat_in_parliament") && (yes || no)) return profile.parliament == yes;
		if(kid == preview_tkey("is_part_of_hre") && (yes || no)) return profile.hre == yes; // the start's membership (no changes yet)
		// is_looted: loot has been taken and not fully recovered (preview_loot_month; inferred meaning).
		if(kid == preview_tkey("is_looted") && (yes || no)) return (scope.province < catalog.province_loot_left.size() && catalog.province_loot_left[scope.province] < 1.0) == yes;
		// has_discovered = <country>: the province's history `discovered_by` names the country's technology group or tag, or
		// the country owns it (exploration during play is not simulated).
		if(kid == preview_tkey("has_discovered")) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			if(!*who || *who >= catalog.countries.size()) return false;
			if(owner == *who) return true;
			auto const& k = catalog.countries[*who];
			return std::ranges::any_of(profile.discovered_by, [&](std::string const& d) { return d == k.tag || d == k.technology_group_key; });
		}
		// has_monsoon = X: the province's current monsoon (FUN_14095d970 sets it): its climate.txt monsoon zone, while its
		// region's map/region.txt monsoon season covers today. The game gates this on a DLC flag (0x14233ff98): Dharma's
		// (FUN_140cc6140 sets it from the DLC mask bit 0x2000 that FUN_140cc5ba0 gives "Dharma").
		if(kid == preview_tkey("has_monsoon")) {
			const size_t level = value == "mild_monsoon"sv ? 1 : value == "normal_monsoon"sv ? 2 : value == "severe_monsoon"sv ? 3 : 0;
			if(!level) return std::nullopt;
			if(std::ranges::find(catalog.active_dlcs, std::string("Dharma")) == catalog.active_dlcs.end()) return false;
			if(scope.province >= catalog.monsoon_zones.size() || catalog.monsoon_zones[scope.province] != level) return false;
			const auto seasons = catalog.monsoon_seasons.find(profile.region_key);
			if(seasons == catalog.monsoon_seasons.end()) return false;
			const int today = (catalog.start_days + int(catalog.today)) % 365;
			for(auto const& [first, last] : seasons->second)
				if(first <= last ? (today >= first && today <= last) : (today >= first || today <= last)) return true;
			return false;
		}
		// Institutions: `<institution> = N` holds when its presence here is N or more.
		if(!catalog.institution_keys.empty())
			if(const auto at = std::ranges::find(catalog.institution_keys, node.key); at != catalog.institution_keys.end()) {
				const auto k = size_t(at - catalog.institution_keys.begin());
				if(scope.province >= catalog.province_institutions.size() || k >= catalog.province_institutions[scope.province].size()) return number() <= 0;
				return catalog.province_institutions[scope.province][k] >= number();
			}
		// is_state: the province's area is a state of its owner (at the start every owned area, as the 1444 save shows;
		// areas taken later are territories, since making states is not simulated).
		if(kid == preview_tkey("is_state") && (yes || no))
			return (owner && catalog.states.contains(profile.area_key + "|" + std::to_string(owner))) == yes;
		// is_island: a land province without land neighbours.
		if(kid == preview_tkey("is_island") && (yes || no)) {
			bool land = false;
			if(scope.province < catalog.neighbors.size())
				for(const auto q : catalog.neighbors[scope.province])
					if(q < catalog.province_profiles.size() && catalog.province_profiles[q].kind == preview_province_kind::land) land = true;
			return (!land) == yes;
		}
		if(kid == preview_tkey("has_province_modifier"))
			return std::ranges::any_of(profile.event_modifiers, [&](auto const& m) { return m.name == value; }) ||
				std::ranges::any_of(profile.modifiers, [&](auto const& m) { return m == value; });
		// has_merchant = X: X has a merchant at work in the province's trade node (decided for human seats only).
		if(kid == preview_tkey("has_merchant") && !node.block) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			if(!*who || *who >= catalog.countries.size()) return false;
			if(!preview_human(catalog, *who, catalog.player)) return std::nullopt; // the AI's merchants are not placed (AI not modelled); every human seat's are
			const auto n = profile.trade_node_index;
			return std::ranges::any_of(catalog.countries[*who].merchants_placed, [&](auto const& m) { return m.node == n && !m.days_left; });
		}
		// colonial_region = X: the province is in that colonial region (common/colonial_regions).
		if(kid == preview_tkey("colonial_region") && !node.block)
			return scope.province < catalog.colonial_region_key.size() && catalog.colonial_region_key[scope.province] == value;
		// exists = TAG from a province scope: the country exists (as from a country scope).
		if(kid == preview_tkey("exists") && !(yes || no)) {
			return preview_tag_exists(catalog, value);
		}
		// is_strongest_trade_power = X (province): X has the largest trade power share in the province's trade node (the
		// shares as preview_trading_bonus_month keeps them).
		if(kid == preview_tkey("is_strongest_trade_power") && !node.block && scope.province && scope.province < catalog.province_profiles.size()) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			const auto n = catalog.province_profiles[scope.province].trade_node_index;
			if(!n || n >= catalog.trade_power_share.size() || catalog.trade_power_share[n].empty()) return std::nullopt;
			unsigned best = 0; double top = -1;
			for(auto const& [k, v] : catalog.trade_power_share[n]) if(v > top) { top = v; best = k; }
			return best == *who;
		}
		// is_capital_of = X: the province is X's capital.
		if(kid == preview_tkey("is_capital_of")) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			return *who && *who < catalog.countries.size() && catalog.countries[*who].capital == scope.province;
		}
		// type = all / any inside a scope block (read there).
		if(kid == preview_tkey("type") && (value == "all"sv || value == "any"sv)) return true;
		// country_or_non_sovereign_subject_holds = X: the owner is X or a subject of X other than a tributary (tributaries
		// keep their sovereignty; inferred from the name and the wiki, not traced in eu4.exe).
		// country_or_vassal_holds: taken as the same test (any subject but a tributary; inferred from the name).
		if(kid == preview_tkey("country_or_non_sovereign_subject_holds") || kid == preview_tkey("country_or_vassal_holds")) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			if(!owner || !*who) return false;
			if(owner == *who) return true;
			auto const& o = catalog.countries[owner];
			return o.overlord == *who && o.subject_type != "tributary_state"sv;
		}
		// Location: area, region, superregion, continent, climate (temperate when none), terrain.
		if(kid == preview_tkey("area")) return profile.area_key == value;
		if(kid == preview_tkey("region")) return profile.region_key == value;
		if(kid == preview_tkey("superregion")) return profile.superregion_key == value;
		if(kid == preview_tkey("continent")) return profile.continent_key == value;
		// is_in_capital_area: the province is in the area of its owner's capital.
		if(kid == preview_tkey("is_in_capital_area") && (yes || no)) {
			const auto cap = owner && owner < catalog.countries.size() ? catalog.countries[owner].capital : uint16_t(0);
			return (cap && cap < catalog.province_profiles.size() && !profile.area_key.empty() && catalog.province_profiles[cap].area_key == profile.area_key) == yes;
		}
		if(kid == preview_tkey("expelling_minorities") && (yes || no)) return no; // expelling minorities is not modelled
		// same_continent = <country or province>: the country's capital (or the province) is on this province's continent.
		if(kid == preview_tkey("same_continent")) {
			uint16_t other = 0;
			if(const auto who = preview_scope_country(scope, value); who && *who && *who < catalog.countries.size()) other = catalog.countries[*who].capital;
			if(!other || other >= catalog.province_profiles.size() || profile.continent_key.empty()) return std::nullopt;
			return catalog.province_profiles[other].continent_key == profile.continent_key;
		}
		if(kid == preview_tkey("has_climate")) return profile.climate_key == value;
		// has_winter = mild_winter / normal_winter / severe_winter: the province's map/climate.txt winter (zones 1, 2, 3).
		// development_discounting_tribal = N: the province's development at least N (the tribal-land discount is not
		// modelled; it matters only for tribal land, which no 1444 province has). Tradegoods' chance uses it (cloth, glass,
		// paper need 18).
		if(kid == preview_tkey("development_discounting_tribal") && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0])))
			return double(profile.development[0] + profile.development[1] + profile.development[2]) >= number();
		if(kid == preview_tkey("is_random_new_world")) return value == "no"sv; // Random New World is not supported: always off
		if(kid == preview_tkey("has_winter")) {
			const int zone = scope.province < catalog.winter_zones.size() ? int(catalog.winter_zones[scope.province]) : 0;
			return (value == "mild_winter"sv && zone == 1) || (value == "normal_winter"sv && zone == 2) || (value == "severe_winter"sv && zone == 3);
		}
		if(kid == preview_tkey("has_terrain")) return profile.terrain_name == value;
		if(kid == preview_tkey("culture_group")) return profile.culture_key.empty() ? std::nullopt : std::optional<bool>(catalog.culture_group_of(profile.culture_key) == value);
		if(kid == preview_tkey("religion_group")) return profile.religion_key.empty() ? std::nullopt : std::optional<bool>(catalog.religion_group_of(profile.religion_key) == value);
		if(kid == preview_tkey("local_autonomy") && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) return profile.local_autonomy >= number();
		if(kid == preview_tkey("has_construction")) return std::ranges::any_of(catalog.constructions, [&](auto const& k) {
			return k.province == scope.province && (value == "yes"sv || catalog.building_defs[k.building].key == value); });
		// Owned provinces in 1444 are cities: no colony, no natives, no trade company, no missionary at work.
		if(owner) {
			if(kid == preview_tkey("is_colony") && (yes || no)) return no;
			if(kid == preview_tkey("native_size") || kid == preview_tkey("colonysize")) return false;
			if(kid == preview_tkey("is_owned_by_trade_company") && (yes || no))
				return (scope.province < catalog.in_trade_company.size() && catalog.in_trade_company[scope.province]) == yes;
			// trade_company_region = X: the province is in that trade company region (common/trade_companies).
			if(kid == preview_tkey("trade_company_region")) return scope.province < catalog.trade_company_region.size() && catalog.trade_company_region[scope.province] == value;
			if(kid == preview_tkey("has_missionary") && (yes || no)) return no;
		}
		// Scope-independent conditions.
		if(kid == preview_tkey("has_dlc")) return std::ranges::find(catalog.active_dlcs, value) != catalog.active_dlcs.end();
		if(kid == preview_tkey("is_year")) return scope.year >= int(number());
		if(kid == preview_tkey("has_global_flag")) return catalog.global_flags.contains(value);
		// has_saved_global_event_target = name: a global target under that name exists (Anbennar's Raj vizier cohesion). Mercator
		// keeps chain-local targets in the same map, so has_saved_event_target is left undecided.
		if(kid == preview_tkey("has_saved_global_event_target")) return catalog.event_targets.contains(value);
		if(kid == preview_tkey("current_age")) return !catalog.current_age_key.empty() ? std::optional<bool>(catalog.current_age_key == value) : std::nullopt;
		return std::nullopt;
	}
	if(kid == preview_tkey("tag") || kid == preview_tkey("TAG")) {
		if(value == "ROOT"sv || value == "FROM"sv || value == "THIS"sv || value == "PREV"sv) {
			const auto who = preview_scope_country(scope, value);
			if(!who) return std::nullopt;
			return *who == scope.country;
		}
		return c.tag == value;
	}
	if(kid == preview_tkey("has_country_flag")) return preview_has_country_flag(c, value);
	if(kid == preview_tkey("has_ruler_flag")) return std::ranges::find(c.ruler_flags, value) != c.ruler_flags.end();
	if(kid == preview_tkey("personality")) return c.ai_personality == value; // the AI personality (ai_diplomat, ai_militarist, ...)
	// has_heir_flag: set for the present heir (a flag of an earlier heir does not count).
	if(kid == preview_tkey("has_heir_flag")) return !c.heir.empty() && c.heir == c.heir_flags_of && c.heir_birth == c.heir_flags_birth &&
		std::ranges::find(c.heir_flags, value) != c.heir_flags.end();
	// Not modelled, so none as at the start: colonies (colonisation), trade embargoes, disasters.
	if((kid == preview_tkey("num_of_colonies") || kid == preview_tkey("num_of_trade_embargos")) && !node.block) return 0.0 >= number();
	// Disasters (eu4_preview_disasters.hpp): running ones, and progress in thousandths.
	if(kid == preview_tkey("has_any_disaster") && (yes || no)) return c.active_disasters.empty() == no;
	if(kid == preview_tkey("has_disaster") && !node.block) {
		for(const auto k : c.active_disasters) if(k < catalog.disasters.size() && catalog.disasters[k].key == value) return true;
		return false;
	}
	if(kid == preview_tkey("has_any_estate_disaster_active") && (yes || no)) {
		const bool any = std::ranges::any_of(c.active_disasters, [&](uint16_t k) {
			return k < catalog.disasters.size() && catalog.disasters[k].key.starts_with("estate_") && catalog.disasters[k].key.ends_with("_disaster"); });
		return any == yes;
	}
	if(kid == preview_tkey("imperial_authority") && !node.block) return catalog.imperial_authority >= number();
	// has_leader = "Name": a living leader of the country has that name (the history's leaders as the management panel
	// lists them, "Type · Name"; leaders recruited or killed in play are not tracked).
	if(kid == preview_tkey("has_leader") && !node.block && !scope.province && scope.country < catalog.management.size()) {
		std::string name = value;
		std::erase(name, '"');
		const auto wanted = preview_script_text(name);
		return std::ranges::any_of(catalog.management[scope.country].leaders, [&](std::wstring const& row) {
			return row == wanted || (row.size() > wanted.size() + 3 && row.ends_with(L" · " + wanted)); });
	}
	// total_own_and_non_tributary_subject_development = N: the country's development and its non-tributary subjects'.
	if(kid == preview_tkey("total_own_and_non_tributary_subject_development") && !node.block && !scope.province) {
		double total = double(c.total_development);
		for(unsigned k = 1; k < catalog.countries.size(); ++k)
			if(catalog.countries[k].overlord == scope.country && catalog.countries[k].subject_type != "tributary_state"sv) total += double(catalog.countries[k].total_development);
		return total >= number();
	}
	if(kid == preview_tkey("patriarch_authority") && !node.block && !scope.province) return c.patriarch_authority >= number();
	// has_global_modifier_value = { which value }: the country's modifier total is at least value.
	if(kid == preview_tkey("has_global_modifier_value") && node.block && !scope.province) {
		std::string which; double at_least = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "which"sv) which = doc.nodes[part].value;
			else if(doc.nodes[part].key == "value"sv) at_least = std::atof(doc.nodes[part].value.c_str());
		}
		if(which.empty()) return std::nullopt;
		return preview_country_modifier(c, which) >= at_least;
	}
	// num_of_colonists = N: the country's colonists (the colonists modifier); in_league: the Holy Roman Empire's religious
	// leagues are not modelled (none is joined).
	if(kid == preview_tkey("num_of_colonists") && !node.block && !scope.province) return std::floor(preview_country_modifier(c, "colonists")) >= number();
	if(kid == preview_tkey("in_league") && !node.block) return false;
	// num_of_provinces_in_states = N: the country's provinces in its states.
	if(kid == preview_tkey("num_of_provinces_in_states") && !node.block && !scope.province) {
		double count = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == scope.country && catalog.states.contains(catalog.province_profiles[p].area_key + "|" + std::to_string(scope.country))) ++count;
		return count >= number();
	}
	if(kid == preview_tkey("is_monarch_leader") && (yes || no) && !scope.province) return (!c.ruler.empty() && c.ruler_leader) == yes;
	// war_score = N: the country's side's score in its war (preview_war_score). 0 at peace; with several wars undecided
	// (which one eu4.exe reads is not traced). Condottieri are not rented in the preview.
	if(kid == preview_tkey("war_score") && !node.block && !scope.province) {
		std::optional<double> score;
		int wars = 0;
		for(auto const& w : catalog.wars) {
			const bool att = std::ranges::find(w.attackers, scope.country) != w.attackers.end();
			if(!att && std::ranges::find(w.defenders, scope.country) == w.defenders.end()) continue;
			++wars;
			score = preview_war_score(catalog, w, att);
		}
		if(wars == 0) return 0.0 >= number();
		if(wars > 1) return std::nullopt;
		return *score >= number();
	}
	if(kid == preview_tkey("is_renting_condottieri_to") && !node.block) return false;
	// gold_income_percentage = F: the share of income from gold mines (income is tax, production, gold and trade as for
	// monthly_income).
	if(kid == preview_tkey("gold_income_percentage") && !node.block && !scope.province && c.economy.known) {
		const double gold = c.economy.monthly_gold;
		const double trade = scope.country < catalog.country_trade_income.size() ? catalog.country_trade_income[scope.country] : 0.0;
		const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade;
		return income > 0 ? gold / income >= number() : 0.0 >= number();
	}
	// tech_difference = N (eu4.exe FUN_140bfc090): the sum over the three technologies of this country's level minus the
	// previous scope's (its owner for a province) is at least N.
	if(kid == preview_tkey("tech_difference") && !node.block && !scope.province) {
		if(!scope.prev || scope.prev >= catalog.countries.size()) return std::nullopt;
		auto const& other = catalog.countries[scope.prev];
		double sum = 0;
		for(size_t t = 0; t < 3; ++t) sum += double(c.tech[t]) - double(other.tech[t]);
		return sum >= number();
	}
	// num_of_cities = <country>: at least as many owned provinces as that country.
	if(kid == preview_tkey("num_of_cities") && !node.block && !scope.province && !value.empty() && !std::isdigit(static_cast<unsigned char>(value[0]))) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return !*who || *who >= catalog.countries.size() || c.owned >= catalog.countries[*who].owned;
	}
	// owns_or_non_sovereign_subject_of = <province id>: the country or a non-tributary subject of it owns the province.
	if(kid == preview_tkey("owns_or_non_sovereign_subject_of") && !node.block && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		const unsigned id = unsigned(std::atoi(value.c_str()));
		for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
			if(catalog.province_profiles[p].original_id != id) continue;
			const auto o = catalog.owners[p];
			if(!o) return false;
			if(o == scope.country) return true;
			return catalog.countries[o].overlord == scope.country && catalog.countries[o].subject_type != "tributary_state"sv;
		}
		return false;
	}

	if(kid == preview_tkey("num_of_hired_mercenary_companies") && !node.block) return 0.0 >= number(); // the preview hires none
	if(kid == preview_tkey("max_sailors") && !node.block && !scope.province && c.economy.known) return c.economy.max_sailors >= number();
	// navy_size / num_of_heavy_ship etc. = N: the ships of the country's fleets (of that kind).
	if((kid == preview_tkey("navy_size") || kid == preview_tkey("num_of_heavy_ship") || kid == preview_tkey("num_of_light_ship") || kid == preview_tkey("num_of_galley") ||
			kid == preview_tkey("num_of_transport")) && !node.block && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		const std::string kind = kid == preview_tkey("navy_size") ? std::string() : node.key.substr(7);
		double ships = 0;
		for(auto const& army : catalog.armies) if(army.navy && army.owner == scope.country)
			for(auto const& u : army.units) if(kind.empty() || (u.type < catalog.unit_types.size() && catalog.unit_types[u.type].kind == kind)) ++ships;
		return ships >= number();
	}
	// monthly_income = N: tax, production and trade income (approximate: tariffs, subjects' payments and gold mines' own
	// line are not modelled; gold is counted in production).
	if(kid == preview_tkey("monthly_income") && !node.block && !scope.province && c.economy.known) {
		const double trade = scope.country < catalog.country_trade_income.size() ? catalog.country_trade_income[scope.country] : 0.0;
		return c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade >= number();
	}
	// heir_religion / heir_culture = X: the heir's religion or culture is X, or (a scope) that country's state religion or
	// primary culture. False without an heir.
	if(kid == preview_tkey("heir_religion") && !node.block && !scope.province) {
		if(c.heir.empty()) return false;
		if(catalog.religion_country_modifiers.contains(value) || catalog.religion_groups.contains(value) ||
				std::ranges::any_of(catalog.countries, [&](auto const& k) { return k.religion_key == value; }))
			return preview_heir_religion(c) == value;
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && *who < catalog.countries.size() && preview_heir_religion(c) == catalog.countries[*who].religion_key;
	}
	if(kid == preview_tkey("heir_culture") && !node.block && !scope.province) {
		if(c.heir.empty()) return false;
		if(catalog.culture_groups.contains(value)) return preview_heir_culture(c) == value;
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && *who < catalog.countries.size() && preview_heir_culture(c) == catalog.countries[*who].culture_key;
	}
	// <building> = N (country scope): the owned provinces with that building.
	if(!node.block && !scope.province && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0])) &&
			std::ranges::any_of(catalog.building_defs, [&](auto const& b) { return b.key == node.key; })) {
		double count = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == scope.country && std::ranges::find(catalog.province_profiles[p].buildings, node.key) != catalog.province_profiles[p].buildings.end()) ++count;
		return count >= number();
	}
	if(kid == preview_tkey("has_global_flag")) return catalog.global_flags.contains(value);
	if(kid == preview_tkey("has_saved_global_event_target")) return catalog.event_targets.contains(value); // see the province branch
	// Relations: allies, marriages, wars, subjects (scope words or tags).
	if(kid == preview_tkey("alliance_with") || kid == preview_tkey("marriage_with") || kid == preview_tkey("war_with") || kid == preview_tkey("is_subject_of") || kid == preview_tkey("overlord_of") ||
			kid == preview_tkey("guaranteed_by")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		if(kid == preview_tkey("alliance_with")) return std::ranges::find(c.allies, *who) != c.allies.end();
		if(kid == preview_tkey("marriage_with")) return std::ranges::find(c.royal_marriages, *who) != c.royal_marriages.end();
		if(kid == preview_tkey("war_with")) return preview_at_war_with(catalog, scope.country, *who);
		if(kid == preview_tkey("is_subject_of")) return *who && c.overlord == *who;
		if(kid == preview_tkey("guaranteed_by")) return std::ranges::find(c.guaranteed_by, *who) != c.guaranteed_by.end();
		return *who && *who < catalog.countries.size() && catalog.countries[*who].overlord == scope.country;
	}
	// vassal_of / junior_union_with = X: the scope is X's vassal / the junior of X's personal union.
	if(kid == preview_tkey("vassal_of") || kid == preview_tkey("junior_union_with")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		if(!*who || c.overlord != *who) return false;
		return kid == preview_tkey("vassal_of") ? c.subject_type == "vassal"sv || c.subject_type == "daimyo_vassal"sv : c.subject_type == "personal_union"sv;
	}
	// The government reforms' nomad, native_mechanic and allow_migration flags (inferred from the names: the triggers
	// are not traced in eu4.exe).
	if(kid == preview_tkey("is_nomad") && (yes || no) && c.government_attributes_known) return c.gov_nomad == yes;
	if(kid == preview_tkey("is_native_tribe") && (yes || no) && c.government_attributes_known) return c.gov_native == yes;
	if(kid == preview_tkey("is_migratory_tribe") && (yes || no) && c.government_attributes_known) return c.gov_migratory == yes;
	if(kid == preview_tkey("is_lesser_in_union") && (yes || no)) return (c.subject_type == "personal_union"sv) == yes;
	if(kid == preview_tkey("is_vassal") && (yes || no)) return (c.subject_type == "vassal"sv || c.subject_type == "daimyo_vassal"sv) == yes;
	if(kid == preview_tkey("ai") && (yes || no)) return (!preview_human(catalog, scope.country, catalog.player)) == yes;
	if(kid == preview_tkey("current_age")) return !catalog.current_age_key.empty() ? std::optional<bool>(catalog.current_age_key == value) : std::nullopt;
	if(kid == preview_tkey("has_regency") && (yes || no)) return c.regency == yes;
	if(kid == preview_tkey("has_consort_regency") && (yes || no)) return (c.regency && c.consort_regent) == yes;
	if(kid == preview_tkey("has_institution")) return std::ranges::find(c.institutions, value) != c.institutions.end();
	if(kid == preview_tkey("has_ruler_modifier")) return std::ranges::find(c.ruler_modifiers, value) != c.ruler_modifiers.end();
	// has_idea = X: an idea of a chosen group that has been taken (ideas are taken in order).
	if(kid == preview_tkey("has_idea")) {
		for(auto const& choice : c.idea_choices) {
			auto const& def = catalog.idea_groups[choice.group];
			for(size_t k = 0; k < def.idea_keys.size() && k < choice.taken; ++k) if(def.idea_keys[k] == value) return true;
		}
		return false;
	}
	// <idea group> = N: N or more ideas taken in that group (0 when the group is not chosen).
	if(!value.empty() && std::isdigit(static_cast<unsigned char>(value[0])) && node.key.ends_with("_ideas"))
		if(const auto group = std::ranges::find(catalog.idea_groups, node.key, &preview_catalog::idea_group_def::key); group != catalog.idea_groups.end()) {
			const auto group_index = uint16_t(group - catalog.idea_groups.begin());
			for(auto const& choice : c.idea_choices) if(choice.group == group_index) return double(choice.taken) >= number();
			return number() <= 0;
		}
	if(kid == preview_tkey("num_of_ports")) {
		double ports = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == scope.country && catalog.province_profiles[p].coastal) ++ports;
		return ports >= number();
	}
	if(kid == preview_tkey("senior_union_with")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && *who < catalog.countries.size() && catalog.countries[*who].overlord == scope.country && catalog.countries[*who].subject_type == "personal_union"sv;
	}
	// Mechanics with no state in the preview, as at the start where none is set: rebels, revolutions, federations,
	// explorers and conquistadors (leaders the player or the AI recruits).
	// has_spawned_rebels = <type>: a faction of that type has risen in the country (a province scope reads its owner).
	if(kid == preview_tkey("has_spawned_rebels") && !node.block) {
		const unsigned who = scope.province && scope.province < catalog.owners.size() ? catalog.owners[scope.province] : scope.country;
		return std::ranges::any_of(catalog.rebel_factions, [&](auto const& f) { return f.alive && f.country == who && catalog.rebel_types[f.type].key == value; });
	}
	// has_rebel_faction = REB | <type> (province scope): a faction rose in the province.
	if(kid == preview_tkey("has_rebel_faction") && !node.block && scope.province)
		return std::ranges::any_of(catalog.rebel_factions, [&](auto const& f) { return f.alive && f.province == scope.province && (value == "REB"sv || catalog.rebel_types[f.type].key == value); });
	// num_of_rebel_controlled_provinces = N: the country's provinces REB holds.
	if(kid == preview_tkey("num_of_rebel_controlled_provinces") && !node.block) {
		int held = 0;
		if(catalog.rebel_country)
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p)
				held += catalog.owners[p] == scope.country && catalog.controllers[p] == catalog.rebel_country;
		return double(held) >= number();
	}
	if(kid == preview_tkey("is_revolution_target") || kid == preview_tkey("is_revolutionary") ||
			kid == preview_tkey("is_federation_nation") || kid == preview_tkey("is_federation_leader"))
		return yes || no ? std::optional<bool>(no) : std::optional<bool>(false);
	if(kid == preview_tkey("num_federation_advancements") || kid == preview_tkey("num_of_explorers") ||
			kid == preview_tkey("num_of_conquistadors"))
		return number() <= 0;
	if(kid == preview_tkey("has_idea_group") || kid == preview_tkey("full_idea_group")) {
		for(auto const& choice : c.idea_choices) {
			auto const& def = catalog.idea_groups[choice.group];
			if(def.key == value) return kid == preview_tkey("has_idea_group") || choice.taken >= def.idea_modifiers.size();
		}
		return false;
	}
	// Ruler and heir skills (adm = N, heir_mil = N ...) at N or more; the keys are case-insensitive in the scripts
	// (ADM = 6, heir_ADM = 6 in common/ruler_personalities).
	if(node.key.size() <= 8 && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		std::string skill = node.key;
		for(auto& ch : skill) ch = char(std::tolower(static_cast<unsigned char>(ch)));
		const auto slot = [](std::string_view k) { return k.ends_with("adm") ? 0 : k.ends_with("dip") ? 1 : 2; };
		if(skill == "adm"sv || skill == "dip"sv || skill == "mil"sv) {
			if(c.ruler.empty()) return false;
			return double(c.ruler_skills[slot(skill)]) >= number();
		}
		if(skill == "heir_adm"sv || skill == "heir_dip"sv || skill == "heir_mil"sv)
			return !c.heir.empty() && double(c.heir_skills[slot(skill)]) >= number();
	}
	if((kid == preview_tkey("religion") || kid == preview_tkey("primary_culture") || kid == preview_tkey("religion_group") || kid == preview_tkey("culture_group")) &&
			(value == "ROOT"sv || value == "FROM"sv || value == "THIS"sv)) {
		const auto who = preview_scope_country(scope, value);
		if(!who || !*who) return std::nullopt;
		auto const& other = catalog.countries[*who];
		if(kid == preview_tkey("religion")) return c.religion_key == other.religion_key;
		if(kid == preview_tkey("primary_culture")) return c.culture_key == other.culture_key;
		if(kid == preview_tkey("religion_group")) return c.religion_group_key == other.religion_group_key;
		return c.culture_group_key == other.culture_group_key;
	}
	if(kid == preview_tkey("has_dlc")) return std::ranges::find(catalog.active_dlcs, value) != catalog.active_dlcs.end();
	if(kid == preview_tkey("is_year")) return scope.year >= int(number());
	// is_month = N: the month (January 0) is at least N, on the 365-day calendar.
	if(kid == preview_tkey("is_month")) {
		const int days = catalog.start_days + int(catalog.today);
		const int day_of_year = ((days % 365) + 365) % 365;
		static constexpr int month_starts[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
		int month = 0;
		while(month < 11 && day_of_year >= month_starts[month + 1]) ++month;
		return month >= int(number());
	}
	// historical_friend_with / historical_rival_with = <country>: either country's history lists the other (inferred: the
	// history lists are read into country+0x7f8 / +0x820 by FUN_140949740; the trigger code is not traced, and 56 of the
	// 68 listed pairs are listed on both sides).
	if(kid == preview_tkey("historical_friend_with") || kid == preview_tkey("historical_rival_with")) {
		const auto other = preview_scope_country(scope, value);
		if(!other) return std::nullopt;
		if(!*other || *other >= catalog.countries.size()) return false;
		const bool friends = kid == preview_tkey("historical_friend_with");
		auto const& o = catalog.countries[*other];
		auto const& mine = friends ? c.historical_friends : c.historical_rivals;
		auto const& theirs = friends ? o.historical_friends : o.historical_rivals;
		return std::ranges::find(mine, o.tag) != mine.end() || std::ranges::find(theirs, c.tag) != theirs.end();
	}
	// Scope comparisons, except for the triggers below that resolve the scope word themselves (claim = FROM is cb_conquest's
	// prerequisite; leaving it here made every conquest casus belli undecided).
	if((value == "ROOT"sv || value == "FROM"sv || value == "PREV"sv || value == "THIS"sv) && node.key != "dynasty"sv && node.key != "is_colonial_nation_of"sv &&
			node.key != "claim"sv && node.key != "truce_with"sv && node.key != "dominant_religion"sv)
		return std::nullopt;
	if(kid == preview_tkey("religion")) return c.religion_key == value;
	if(kid == preview_tkey("religion_group")) return c.religion_group_key == value;
	if(kid == preview_tkey("primary_culture")) return c.culture_key == value;
	// culture = X in a country scope: the primary culture (the trigger's documented country reading; the eu4.exe handler is
	// not traced). 01_government_names.txt's norse entry asks it of every monarchy, so leaving it undecided ended the title
	// search for England and others ("King Henry VI Lancaster" in 09_diplo_england_opinions).
	if(kid == preview_tkey("culture")) return c.culture_key == value;
	if(kid == preview_tkey("culture_group")) return c.culture_group_key == value;
	if(kid == preview_tkey("government")) return c.government_key == value;
	if(kid == preview_tkey("technology_group")) return c.technology_group_key == value;
	if(kid == preview_tkey("has_country_modifier")) return preview_has_country_modifier(c, value);
	// Numeric country conditions: EU4's `key = N` holds at N or more.
	if(!value.empty() && (std::isdigit(static_cast<unsigned char>(value[0])) || value[0] == '-' || value[0] == '.')) {
		const double n = number();
		const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold;
		if(kid == preview_tkey("stability")) return c.stability >= n;
		if(kid == preview_tkey("revanchism")) return c.revanchism >= n;
		if(kid == preview_tkey("prestige")) return c.prestige >= n;
		if(kid == preview_tkey("treasury")) return c.military.treasury >= n;
		if(kid == preview_tkey("corruption")) return c.corruption >= n;
		if(kid == preview_tkey("legitimacy")) return c.legitimacy >= n;
		// legitimacy_or_horde_unity: horde unity for a steppe horde, legitimacy otherwise.
		if(kid == preview_tkey("legitimacy_or_horde_unity"))
			return (preview_uses_horde_unity(catalog, c) ? c.horde_unity : c.legitimacy) >= n;
		// crown_land_share: the crown's share of land (percent), when every estate condition was decided.
		if(kid == preview_tkey("crown_land_share")) {
			if(!c.estates_known) return std::nullopt;
			return c.crown_land >= n;
		}
		if(kid == preview_tkey("army_tradition")) return c.military.army_tradition >= n;
		if(kid == preview_tkey("navy_tradition")) return c.navy_tradition >= n;
		if(kid == preview_tkey("absolutism")) return c.absolutism >= n;
		if(kid == preview_tkey("inflation")) return c.military.inflation >= n;
		if(kid == preview_tkey("manpower")) return c.military.manpower >= n * 1000.0;
		if(kid == preview_tkey("adm_power")) return c.military.power[0] >= n;
		if(kid == preview_tkey("dip_power")) return c.military.power[1] >= n;
		if(kid == preview_tkey("mil_power")) return c.military.power[2] >= n;
		if(kid == preview_tkey("num_of_loans")) return double(c.military.loans.size()) >= n;
		if(kid == preview_tkey("years_of_income")) return income > 0 ? c.military.treasury / (12.0 * income) >= n : c.military.treasury >= 0 && n <= 0;
		if(kid == preview_tkey("num_of_cities")) return double(c.owned) >= n;
		if(kid == preview_tkey("total_development")) return double(c.total_development) >= n;
		if(kid == preview_tkey("government_rank")) return double(c.rank) >= n;
		if(kid == preview_tkey("mercantilism")) return c.mercantilism >= n;
		if(kid == preview_tkey("republican_tradition")) return c.republican_tradition >= n;
		if(kid == preview_tkey("piety")) return c.piety >= n;
		if(kid == preview_tkey("devotion")) return c.devotion >= n;
		if(kid == preview_tkey("papal_influence")) return c.papal_influence >= n;
		if(kid == preview_tkey("horde_unity")) return c.horde_unity >= n;
		if(kid == preview_tkey("religious_unity")) return preview_religious_unity(catalog, scope.country) >= n;
		if(kid == preview_tkey("army_professionalism")) return c.army_professionalism >= n;
		if(kid == preview_tkey("meritocracy")) return c.meritocracy >= n;
		if(kid == preview_tkey("church_power")) return c.church_power >= n;
	}
	// ruler/heir/consort_has_personality_ancestor = { key = X }: eu4.exe (FUN_140ce9a00) resolves both X_personality and
	// ancestor_X_personality; which one it tests is inferred from the matching scripted effects
	// (add_ruler_personality_ancestor ...): the ancestor one for a totemist country with Leviathan, the plain one otherwise.
	if((kid == preview_tkey("ruler_has_personality_ancestor") || kid == preview_tkey("heir_has_personality_ancestor") || kid == preview_tkey("consort_has_personality_ancestor")) &&
			node.block && !scope.province) {
		std::string key;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(!doc.nodes[part].block && doc.nodes[part].key == "key"sv) key = doc.nodes[part].value;
		if(key.empty()) return std::nullopt;
		const bool ancestor = c.religion_key == "totemism"sv && std::ranges::find(catalog.active_dlcs, "Leviathan") != catalog.active_dlcs.end();
		const std::string personality = (ancestor ? "ancestor_" + key : key) + "_personality";
		if(kid == preview_tkey("heir_has_personality_ancestor"))
			return !c.heir.empty() && std::ranges::find(c.heir_personalities, personality) != c.heir_personalities.end();
		if(kid == preview_tkey("consort_has_personality_ancestor"))
			return c.has_consort && std::ranges::find(c.consort_personalities, personality) != c.consort_personalities.end();
		if(std::ranges::find(c.ruler_personalities, personality) != c.ruler_personalities.end()) return true;
		if(c.personalities_rolled || c.regency) return false;
		return std::nullopt;
	}
	// Personalities from the country history; a ruler may have others EU4 gives at the start, so a missing one is undecided.
	if(kid == preview_tkey("ruler_has_personality") && std::ranges::find(c.ruler_personalities, value) != c.ruler_personalities.end()) return true;
	if(kid == preview_tkey("ruler_has_personality") && (c.personalities_rolled || c.regency)) return false; // a regency council has none
	// heir_has_personality / consort_has_personality: the rolled ones (preview_ruler_personalities_month).
	if(kid == preview_tkey("heir_has_personality") && !node.block) return !c.heir.empty() && std::ranges::find(c.heir_personalities, value) != c.heir_personalities.end();
	if(kid == preview_tkey("consort_has_personality") && !node.block) return c.has_consort && std::ranges::find(c.consort_personalities, value) != c.consort_personalities.end();
	// Rulers, heirs and consorts: ages advance from their birth days; skills, gender, claim, dynasty.
	{
		const auto age_of = [&](int birth, int start_age) -> std::optional<int> {
			if(birth != INT_MIN) return (int(catalog.today) - birth) / 365;
			if(start_age >= 0) return start_age + int(catalog.today) / 365;
			return std::nullopt;
		};
		if((kid == preview_tkey("ruler_age") || kid == preview_tkey("heir_age") || kid == preview_tkey("consort_age")) && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
			if(kid == preview_tkey("ruler_age") && c.ruler.empty()) return false;
			if(kid == preview_tkey("heir_age") && c.heir.empty()) return false;
			if(kid == preview_tkey("consort_age") && !c.has_consort) return false;
			// A regency council without a birth date of its own is born on 1.1.1 (the 1444 save's Ragusa: birth_date=1.1.1),
			// so its age is the current year.
			if(kid == preview_tkey("ruler_age") && c.regency && c.ruler_birth == INT_MIN) return double(int((catalog.start_days + catalog.today) / 365)) >= number();
			const auto age = kid == preview_tkey("ruler_age") ? age_of(c.ruler_birth, c.ruler_age) : kid == preview_tkey("heir_age") ? age_of(c.heir_birth, c.heir_age) : age_of(c.consort_birth, -1);
			if(!age) return std::nullopt;
			return double(*age) >= number();
		}
		if(kid == preview_tkey("is_female") && (yes || no)) return !c.ruler.empty() && c.ruler_female == yes;
		if(kid == preview_tkey("has_consort") && (yes || no)) return c.has_consort == yes;
		if(kid == preview_tkey("has_female_heir") && (yes || no)) return !c.heir.empty() && c.heir_female == yes;
		if(kid == preview_tkey("has_female_consort") && (yes || no)) return c.has_consort && c.consort_female == yes;
		if(kid == preview_tkey("heir_claim") && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) return !c.heir.empty() && c.heir_claim >= number();
		if((kid == preview_tkey("heir_adm") || kid == preview_tkey("heir_dip") || kid == preview_tkey("heir_mil")) && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0])))
			return !c.heir.empty() && double(c.heir_skills[kid == preview_tkey("heir_adm") ? 0 : kid == preview_tkey("heir_dip") ? 1 : 2]) >= number();
		if(kid == preview_tkey("dynasty")) {
			if(c.ruler.empty()) return false;
			if(value == "ROOT"sv || value == "FROM"sv || value == "THIS"sv) {
				const auto who = preview_scope_country(scope, value);
				if(!who || !*who) return std::nullopt;
				return !catalog.countries[*who].ruler.empty() && catalog.countries[*who].ruler_dynasty == c.ruler_dynasty;
			}
			return c.ruler_dynasty == preview_script_text(value);
		}
	}
	// Advisors: an employed one of a type; has_adm/dip/mil_advisor; employed_advisor = { category type culture religion is_female/is_male }.
	if(kid == preview_tkey("advisor")) return std::ranges::any_of(c.advisors, [&](auto const& a) { return a && a->type == value; });
	if((kid == preview_tkey("has_adm_advisor") || kid == preview_tkey("has_dip_advisor") || kid == preview_tkey("has_mil_advisor")) && (yes || no))
		return c.advisors[kid == preview_tkey("has_adm_advisor") ? 0 : kid == preview_tkey("has_dip_advisor") ? 1 : 2].has_value() == yes;
	if(kid == preview_tkey("has_ruler") && (yes || no)) return !c.ruler.empty() == yes;
	// has_ruler = "Name": the ruler's name (quotes stripped).
	if(kid == preview_tkey("has_ruler") && !node.block) {
		std::string name = value;
		std::erase(name, '"');
		return !c.ruler.empty() && c.ruler == preview_script_text(name);
	}
	if(kid == preview_tkey("has_heir") && (yes || no)) return !c.heir.empty() == yes;
	// uses_devotion: a reform has has_devotion (theocracies). seize_land's ai_will_do x 0 with no heir: the theocracies
	// (Alsace, Augsburg, Magdeburg, Riga ...) keep their estates' land in the 1445 save.
	if(kid == preview_tkey("uses_devotion") && (yes || no) && c.gov_known) return c.gov_devotion == yes;
	if(kid == preview_tkey("is_emperor") && (yes || no)) return c.is_emperor == yes;
	if(kid == preview_tkey("is_elector") && (yes || no)) return c.is_elector == yes;
	if(kid == preview_tkey("was_tag")) return false; // tag changes are not modelled: no country has had another tag
	// Factions come from the reforms' factions lists (attributes "faction:<name>"). has_faction = X: the government has it.
	// faction_in_power = X: false without factions; their influence is not modelled, so otherwise undecided.
	if((kid == preview_tkey("has_faction") || kid == preview_tkey("faction_in_power")) && !node.block && c.government_attributes_known) {
		const bool has = std::ranges::find(c.government_attributes, "faction:" + value) != c.government_attributes.end();
		if(kid == preview_tkey("has_faction") || !has) return has;
		return std::nullopt;
	}
	// has_government_mechanic = X: a reform of the country grants the mechanic (government_abilities).
	if(kid == preview_tkey("has_government_mechanic") && !node.block && c.government_attributes_known)
		return std::ranges::find(c.government_attributes, "mechanic:" + value) != c.government_attributes.end();
	if(kid == preview_tkey("has_government_attribute") && c.government_attributes_known) {
		// The reforms' flags count as attributes too: estate_church_heir_shrine's is_valid needs heir (43 Fetishist
		// countries hold it in the 1445 save).
		if(value == "heir"sv) return c.gov_heir;
		if(value == "monarchy"sv) return c.gov_monarchy;
		if(value == "republic"sv) return c.gov_republic;
		if(value == "is_elective"sv) return c.gov_elective;
		if(value == "has_harem"sv) return c.gov_harem;
		if(value == "religion"sv) return c.gov_religion;
		if(value == "dictatorship"sv) return c.gov_dictatorship;
		if(value == "has_meritocracy"sv) return c.gov_meritocracy;
		if(value == "papacy"sv) return c.gov_papacy;
		if(value == "nomad"sv) return c.gov_nomad;
		if(value == "royal_marriage"sv) return c.gov_royal_marriage;
		return std::ranges::find(c.government_attributes, value) != c.government_attributes.end();
	}
	// dominant_religion = X: the religion with the most development among the country's provinces (a tie is undecided;
	// the rule is inferred from the game's description, not traced).
	if(kid == preview_tkey("dominant_religion") && !node.block && !scope.province && c.owned) {
		std::unordered_map<std::string, double> weight;
		for(const size_t p : preview_provinces_of(catalog.owners, scope.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == scope.country) {
				auto const& pr = catalog.province_profiles[p];
				weight[pr.religion_key] += double(pr.development[0] + pr.development[1] + pr.development[2]);
			}
		std::string best; double top_weight = -1; bool tie = false;
		for(auto const& [religion, w] : weight) {
			if(w > top_weight) { best = religion; top_weight = w; tie = false; }
			else if(w == top_weight) tie = true;
		}
		if(tie) return std::nullopt;
		if(!catalog.religion_groups.contains(value) && std::ranges::none_of(catalog.countries, [&](auto const& k) { return k.religion_key == value; })) {
			const auto who = preview_scope_country(scope, value); // dominant_religion = ROOT: that country's religion
			if(!who) return std::nullopt;
			return *who && *who < catalog.countries.size() && best == catalog.countries[*who].religion_key;
		}
		return best == value;
	}
	// revolt_percentage = F: rebels are not modelled (no province is rebel-held).
	if(kid == preview_tkey("revolt_percentage") && !node.block) return 0.0 >= number();
	// is_emperor_of_china: the catalog's Emperor of China (set at the start from history, kept by saves).
	if(kid == preview_tkey("is_emperor_of_china") && (yes || no)) return (catalog.celestial_emperor && catalog.countries.data() + catalog.celestial_emperor == &c) == yes;
	if(kid == preview_tkey("is_part_of_hre") || kid == preview_tkey("dominant_religion") || kid == preview_tkey("is_emperor_of_china"))
		if(const auto found = c.start_facts.find(node.key); found != c.start_facts.end() && !found->second.empty()) return found->second == value;
	// The subject's type (common/subject_types key); a country that is nobody's subject is no subject of any type.
	if(kid == preview_tkey("is_subject_of_type")) return c.overlord != 0 && c.subject_type == value;
	if(kid == preview_tkey("is_march") && (yes || no)) return (c.overlord != 0 && c.subject_type == "march"sv) == yes;
	// Estates: loyalty and influence at N or more, and timed influence modifiers.
	// estate_territory = { estate territory }: the estate's land share (percent) is at least territory.
	if(kid == preview_tkey("estate_territory") && node.block) {
		std::string estate; double share = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "estate"sv) estate = doc.nodes[part].value;
			else if(doc.nodes[part].key == "territory"sv) share = std::atof(doc.nodes[part].value.c_str());
		}
		const auto at = std::ranges::find(c.estate_keys, estate);
		if(at == c.estate_keys.end()) return share <= 0;
		const size_t e = size_t(at - c.estate_keys.begin());
		return (e < c.estate_land.size() ? c.estate_land[e] : 0.0) >= share;
	}
	if((kid == preview_tkey("estate_loyalty") || kid == preview_tkey("estate_influence") || kid == preview_tkey("has_estate_influence_modifier")) && node.block) {
		std::string estate, desc;
		double amount = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.key == "estate"sv) estate = p.value;
			else if(p.key == "loyalty"sv || p.key == "influence"sv) amount = std::atof(p.value.c_str());
			else if(p.key == "modifier"sv || p.key == "desc"sv) desc = p.value;
		}
		bool less_than = false;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "less_than"sv && doc.nodes[part].value == "yes"sv) less_than = true;
		const auto holds = [&](size_t e) {
			double v = 0;
			if(kid == preview_tkey("estate_loyalty")) v = e < c.estate_loyalty.size() ? c.estate_loyalty[e] : 0.0;
			else {
				v = e < c.estate_influence.size() ? c.estate_influence[e] : 0.0;
				for(auto const& m : c.estate_influence_modifiers) if(m.estate == e) v += m.influence;
			}
			return less_than ? v < amount : v >= amount;
		};
		// estate = all: every estate the country has (inferred from seize_land: the 1445 save's seizers, all estates near 30,
		// spawn no rebels; the seven whose theocracy.1 option left an estate at 15 do).
		if(estate == "all"sv && node.key != "has_estate_influence_modifier"sv) {
			if(c.estate_keys.empty()) return false;
			for(size_t e = 0; e < c.estate_keys.size(); ++e) if(!holds(e)) return false;
			return true;
		}
		const auto at = std::ranges::find(c.estate_keys, estate);
		if(at == c.estate_keys.end()) return false;
		const size_t e = size_t(at - c.estate_keys.begin());
		if(kid == preview_tkey("has_estate_influence_modifier"))
			return std::ranges::any_of(c.estate_influence_modifiers, [&](auto const& m) { return m.estate == e && m.desc == desc; });
		return holds(e);
	}
	if(kid == preview_tkey("has_estate")) return std::ranges::find(c.estate_keys, value) != c.estate_keys.end();
	// num_of_powerful_estates = N (FUN_140cc4f60 / FUN_140cc54f0): at least N of the country's estates have influence of
	// 70 or more (the literal 70000 in thousandths; no define). Influence as estate_influence reads it (the base with the
	// development share, plus the influence modifiers). With estates not all decided at the start, a count short of N
	// stays undecided.
	if(kid == preview_tkey("num_of_powerful_estates") && !node.block && !value.empty()) {
		const double n = std::atof(value.c_str());
		int count = 0;
		for(size_t e = 0; e < c.estate_keys.size(); ++e) {
			double v = e < c.estate_influence.size() ? c.estate_influence[e] : 0.0;
			for(auto const& m : c.estate_influence_modifiers) if(m.estate == e) v += m.influence;
			if(v >= 70.0) ++count;
		}
		if(double(count) >= n) return true;
		if(!c.estates_known) return std::nullopt;
		return false;
	}
	// Estate agendas and crown land interactions: has_any_estates, has_any_active_estate_agenda (an agenda started by
	// start_estate_agenda and not yet completed), can_use_crown_land_interaction = key (its cooldown has passed and its
	// trigger holds; summon_the_diet's ai_will_do asks it of seize_land).
	if(kid == preview_tkey("has_any_estates") && (yes || no)) return !c.estate_keys.empty() == yes;
	if(kid == preview_tkey("has_any_active_estate_agenda") && (yes || no)) return (c.active_agenda >= 0) == yes;
	if(kid == preview_tkey("can_use_crown_land_interaction") && !node.block && !scope.province) {
		const auto it = std::ranges::find_if(catalog.crown_land_interactions, [&](auto const& x) { return x.key == value; });
		if(it == catalog.crown_land_interactions.end()) return std::nullopt;
		if(const auto ready = c.interaction_ready.find(value); ready != c.interaction_ready.end() && ready->second > int(catalog.today)) return false;
		if(!it->trigger) return true;
		return preview_eval_trigger(*catalog.event_documents[it->document], it->trigger, scope);
	}
	// is_great_power: among the ranked great powers (preview_rank_great_powers); undecided before the first ranking.
	if(kid == preview_tkey("is_great_power") && (yes || no)) {
		if(catalog.great_powers.empty()) return std::nullopt;
		return (std::ranges::find(catalog.great_powers, scope.country) != catalog.great_powers.end()) == yes;
	}
	if(kid == preview_tkey("is_subject") && (yes || no)) {
		auto const& subjects = catalog.economy_constants.is_subject;
		return (scope.country < subjects.size() && subjects[scope.country]) == yes;
	}
	// has_reform also holds for the government's basic reform (common/governments basic_reform: monarchy_mechanic ...), which
	// every country of that government has without listing it; zz_default_government_names.txt names monarchies by it.
	if(kid == preview_tkey("has_reform")) {
		if(std::ranges::find(c.reform_keys, value) != c.reform_keys.end()) return true;
		const auto basic = catalog.basic_reform_of.find(c.government_key);
		return basic != catalog.basic_reform_of.end() && basic->second == value;
	}
	if(kid == preview_tkey("exists")) {
		if(yes || no) return (c.owned > 0) == yes;
		return preview_tag_exists(catalog, value);
	}
	// had_recent_war = N (eu4.exe FUN_140c86d70): true at war (country byte +0x289b); otherwise the whole months from the
	// last war's end to today (year x 12 + month), divided by 12 and truncated, are at most N.
	if(kid == preview_tkey("had_recent_war") && !node.block && !scope.province) {
		if(std::ranges::any_of(catalog.wars, [&](auto const& w) {
				return std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end(); }))
			return true;
		if(!c.last_war_known) return std::nullopt;
		const auto months = [](int days) {
			static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
			const int day = days % 365;
			int month = 0;
			while(month < 11 && day >= before[size_t(month + 1)]) ++month;
			return days / 365 * 12 + month;
		};
		const int last = c.last_war_ended == INT_MIN ? 365 : c.last_war_ended; // 1.1.1
		return double((months(catalog.start_days + int(catalog.today)) - months(last)) / 12) <= number();
	}
	if(kid == preview_tkey("is_at_war") && (yes || no))
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end(); }) == yes;
	if(kid == preview_tkey("adm_tech") || kid == preview_tkey("dip_tech") || kid == preview_tkey("mil_tech")) {
		const size_t tree = kid == preview_tkey("adm_tech") ? 0 : kid == preview_tkey("dip_tech") ? 1 : 2;
		return double(c.tech[tree]) >= number();
	}
	if(kid == preview_tkey("is_or_was_tag")) return c.tag == value; // tag changes are not simulated
	if(kid == preview_tkey("overextension_percentage")) return c.overextension >= number(); // a fraction: 1 is 100%
	// is_colonial_nation_of = X: the country is X's colonial nation (a subject of a colony type).
	if(kid == preview_tkey("is_colonial_nation_of") && !node.block && !scope.province) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return *who && c.overlord == *who && (c.subject_type == "colony"sv || c.subject_type == "crown_colony"sv ||
			c.subject_type == "self_governing_colony"sv || c.subject_type == "private_enterprise"sv); // as is_colonial_nation
	}
	if(kid == preview_tkey("is_colonial_nation") && (yes || no))
		return (c.subject_type == "colony"sv || c.subject_type == "crown_colony"sv || c.subject_type == "private_enterprise"sv ||
			c.subject_type == "self_governing_colony"sv) == yes;
	// claim = <country> in country scope (cb_conquest's prerequisite): the scope country claims a province the other owns.
	if(kid == preview_tkey("claim")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		if(catalog.owner_index && *who < catalog.owner_index->size()) {
			for(const auto p : (*catalog.owner_index)[*who])
				if(std::ranges::find(catalog.province_profiles[p].claim_countries, scope.country) != catalog.province_profiles[p].claim_countries.end()) return true;
			return false;
		}
		for(size_t p = 1; p < std::min(catalog.owners.size(), catalog.province_profiles.size()); ++p)
			if(catalog.owners[p] == *who && std::ranges::find(catalog.province_profiles[p].claim_countries, scope.country) != catalog.province_profiles[p].claim_countries.end()) return true;
		return false;
	}
	if(kid == preview_tkey("truce_with")) {
		const auto who = preview_scope_country(scope, value);
		if(!who) return std::nullopt;
		return std::ranges::any_of(catalog.truces, [&](auto const& t) {
			return t.until > catalog.today && ((t.first == scope.country && t.second == *who) || (t.second == scope.country && t.first == *who)); });
	}
	if(kid == preview_tkey("owns_core_province") || kid == preview_tkey("is_core")) {
		const auto id = unsigned(number());
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
			if(catalog.province_profiles[p].original_id != id) continue;
			auto const& cores = catalog.province_profiles[p].core_countries;
			const bool core = std::ranges::find(cores, scope.country) != cores.end();
			return kid == preview_tkey("is_core") ? core : core && catalog.owners[p] == scope.country;
		}
		return false;
	}
	if(kid == preview_tkey("owns") || kid == preview_tkey("capital")) {
		const auto id = unsigned(number());
		if(kid == preview_tkey("capital")) return c.capital < catalog.province_profiles.size() && catalog.province_profiles[c.capital].original_id == id;
		const auto p = preview_province_of_id(catalog, id);
		return p && p < catalog.owners.size() && catalog.owners[p] == scope.country;
	}
	return std::nullopt;
}
// Debugging aid: when set, effects that are not handled are counted by key (studies only).
inline std::unordered_map<std::string, size_t>* preview_unhandled_effects = nullptr;
// Debugging aid: when set, leaf conditions that stay undecided are counted by key (studies only).
inline std::unordered_map<std::string, size_t>* preview_undecided_keys = nullptr;
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any) {
	bool undecided = false;
	// if / else_if / else in a trigger: an if whose limit holds requires its other conditions; one whose limit fails holds
	// and leaves the following else_if / else to apply. An undecided limit leaves the chain undecided.
	bool chain_pending = false;
	const auto conditions = [&](uint32_t node) -> std::optional<bool> {
		bool open = false;
		for(auto part = doc.nodes[node].first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) continue;
			const auto h = preview_eval_trigger_node(doc, part, scope);
			if(h == false) return false;
			if(!h) open = true;
		}
		return open ? std::nullopt : std::optional<bool>(true);
	};
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		auto const& key = doc.nodes[child].key;
		std::optional<bool> holds;
		if(doc.nodes[child].block && (key == "if"sv || key == "else_if"sv || key == "else"sv)) {
			if(key != "if"sv && !chain_pending) { holds = true; }
			else {
				uint32_t limit = 0;
				for(auto part = doc.nodes[child].first_child; part; part = doc.nodes[part].next_sibling)
					if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
				const auto lim = key == "else"sv || !limit ? std::optional<bool>(true) : preview_eval_trigger(doc, limit, scope);
				if(!lim) { holds = std::nullopt; chain_pending = false; }
				else if(*lim) { holds = conditions(child); chain_pending = false; }
				else { holds = true; chain_pending = key != "else"sv; }
			}
		} else {
			chain_pending = false;
			holds = preview_eval_trigger_node(doc, child, scope);
		}
		if(!holds) {
			if(preview_undecided_keys) {
				bool leaf = !doc.nodes[child].block;
				if(!leaf) { leaf = true; for(auto g = doc.nodes[child].first_child; g; g = doc.nodes[g].next_sibling) if(doc.nodes[g].block) leaf = false; }
				if(leaf || (!preview_logic_key(doc.nodes[child].key, "AND") && !preview_logic_key(doc.nodes[child].key, "OR") && !preview_logic_key(doc.nodes[child].key, "NOT")))
					++(*preview_undecided_keys)[doc.nodes[child].key + (scope.province ? "@p" : "")];
				// Debugging: MERCATOR_UNDECIDED_TRACE=<key> records where the first few undecided ones are (sorted first).
				static const std::string trace_key = [] { char buf[128] = {}; return GetEnvironmentVariableA("MERCATOR_UNDECIDED_TRACE", buf, sizeof(buf)) ? std::string(buf) : std::string(); }();
				static int traced = 0;
				if(!trace_key.empty() && doc.nodes[child].key == trace_key && traced < 6) {
					++traced;
					std::string inner;
					for(auto g = doc.nodes[child].first_child; g && inner.size() < 120; g = doc.nodes[g].next_sibling) inner += doc.nodes[g].key + "=" + (doc.nodes[g].block ? "{}" : doc.nodes[g].value) + ";";
					(*preview_undecided_keys)["TRACE " + doc.source + ":" + std::to_string(doc.nodes[child].line) + " " + inner] = 100000000;
				}
			}
			undecided = true;
			continue;
		}
		if(any && *holds) return true;
		if(!any && !*holds) return false;
	}
	if(undecided) return std::nullopt;
	return !any;
}
// Effects (an event option or an effect block), run for a country. Handled: add_prestige, add_treasury,
// add_stability, add_adm_power / add_dip_power / add_mil_power, add_years_of_income, add_country_modifier (name,
// duration in days, -1 permanent), remove_country_modifier, set_country_flag, clr_country_flag, country_event (queued
// for the player), if / else_if / else with limit, hidden_effect, and the no-op custom_tooltip / tooltip. Others are
// counted in `unhandled` and skipped.
// A ruler or heir flag with the day it was set, the two lists kept in step (a list of days shorter than its flags, as a
// capture without days restores, is padded with INT_MIN: unknown).
inline void preview_set_person_flag(std::vector<std::string>& flags, std::vector<int>& days, std::string const& flag, int day) {
	days.resize(flags.size(), INT_MIN);
	if(std::ranges::find(flags, flag) != flags.end()) return;
	flags.push_back(flag);
	days.push_back(day);
}
inline void preview_clear_person_flag(std::vector<std::string>& flags, std::vector<int>& days, std::string_view flag) {
	days.resize(flags.size(), INT_MIN);
	if(const auto at = std::ranges::find(flags, flag); at != flags.end()) {
		days.erase(days.begin() + (at - flags.begin()));
		flags.erase(at);
	}
}
struct preview_effect_context {
	preview_catalog* catalog = nullptr;
	unsigned country = 0;
	preview_day today = 0;
	int year = 1444;
	std::vector<preview_catalog::pending_event>* queued_events = nullptr;
	size_t unhandled = 0;
	uint16_t province = 0; // a province scope (capital_scope, random_owned_province ...), 0 for the country
	std::mt19937* random = nullptr; // random_owned_province's pick
	unsigned depth = 0; // scripted effects calling scripted effects
	unsigned root = 0; // ROOT (0: the event's country)
	unsigned from = 0; // FROM (the country of the event that fired this one)
	// PREV when it is a country: set by the province scopes entered from a country scope, and good only while the scope is
	// still (prev_country, prev_province); a scope that does not set it (owner, neighbours ...) leaves it unknown.
	unsigned prev = 0, prev_country = 0;
	uint16_t prev_province = 0;
	// The province scope a country scope (ROOT = { } etc.) was entered from: its PREV (move_capital_effect's set_capital = PREV).
	uint16_t prev_scope_province = 0;
	unsigned prev_here() const { return prev && prev_country == country && prev_province == province ? prev : 0u; }
};
// Adds (sign 1) or takes away (sign -1) a province's local modifiers in its economy terms: local tax, production
// efficiency, goods, trade_goods_size, force limits and local_manpower_modifier (manpower scales with 1 + the total).
inline void preview_apply_province_modifiers(preview_catalog& catalog, uint16_t p, std::vector<std::pair<std::string, double>> const& modifiers, double sign) {
	if(!p || p >= catalog.province_profiles.size()) return;
	const auto value = [&](std::string_view key) {
		double total = 0;
		for(auto const& [name, amount] : modifiers) if(name == key) total += amount;
		return total * sign;
	};
	const auto manpower_terms = [&] {
		double total = 0;
		for(auto const& m : catalog.province_profiles[p].event_modifiers)
			if(const auto found = catalog.named_modifiers.find(m.name); found != catalog.named_modifiers.end())
				for(auto const& [name, amount] : found->second) if(name == "local_manpower_modifier"sv) total += amount;
		return total;
	};
	const double before = manpower_terms();
	if(p < catalog.province_local_tax.size()) catalog.province_local_tax[p] += value("local_tax_modifier");
	if(p < catalog.province_local_manpower.size()) catalog.province_local_manpower[p] += value("local_manpower_modifier");
	if(p < catalog.province_local_efficiency.size()) catalog.province_local_efficiency[p] += value("local_production_efficiency");
	if(p < catalog.province_local_goods.size()) catalog.province_local_goods[p] += value("trade_goods_size_modifier");
	// Province and triggered modifiers' flat trade_goods_size is goods produced one for one (Sweden's stora_kopparberget
	// +5: 0.4 + 5 copper x its goods bonus gives the 1445 save's 6.22; manufactories have their own factor, buildings.hpp).
	if(p < catalog.province_raw_goods.size()) catalog.province_raw_goods[p] += value("trade_goods_size");
	if(p < catalog.province_land_forcelimit.size()) catalog.province_land_forcelimit[p] += value("land_forcelimit");
	if(p < catalog.province_naval_forcelimit.size()) catalog.province_naval_forcelimit[p] += value("naval_forcelimit");
	if(p < catalog.province_governing_local.size()) catalog.province_governing_local[p] += value("local_governing_cost");
	if(p < catalog.province_governing_increase.size()) catalog.province_governing_increase[p] += value("local_governing_cost_increase");
	if(p < catalog.province_local_unrest.size()) catalog.province_local_unrest[p] += value("local_unrest");
	if(const double flat = value("province_trade_power_value"); flat != 0) {
		if(catalog.province_trade_power_value.size() < catalog.province_profiles.size()) catalog.province_trade_power_value.resize(catalog.province_profiles.size(), 0.0);
		catalog.province_trade_power_value[p] += flat;
	}
	if(p < catalog.province_manpower.size()) {
		const double after = before + value("local_manpower_modifier");
		if(1.0 + before > 0.0) catalog.province_manpower[p] *= (1.0 + after) / (1.0 + before);
	}
	auto& profile = catalog.province_profiles[p];
	profile.local_development_cost += value("local_development_cost");
	profile.local_build_cost += value("local_build_cost");
	profile.local_build_time += value("local_build_time");
	profile.local_great_project_upgrade_cost += value("local_great_project_upgrade_cost");
	profile.local_great_project_upgrade_time += value("local_great_project_upgrade_time");
	profile.local_core_creation += value("local_core_creation");
	profile.local_autonomy = std::clamp(profile.local_autonomy + value("local_autonomy"), 0.0, 100.0);
}
// Daily: timed province modifiers run out.
inline void preview_expire_province_modifiers(preview_catalog& catalog, preview_day today) {
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		auto& list = catalog.province_profiles[p].event_modifiers;
		for(size_t k = 0; k < list.size();) {
			if(list[k].until && list[k].until <= today) {
				if(const auto found = catalog.named_modifiers.find(list[k].name); found != catalog.named_modifiers.end())
					preview_apply_province_modifiers(catalog, uint16_t(p), found->second, -1.0);
				list.erase(list.begin() + std::ptrdiff_t(k));
			} else ++k;
		}
	}
}
// A province's development changes by `amount` (EU4 keeps each part at least 1): tax counts in the next economy
// aggregation; trade goods produced (0.2 per base production), manpower and sailors scale with the part they come from.
inline void preview_change_development(preview_catalog& catalog, uint16_t province, size_t part, double amount) {
	if(!province || province >= catalog.province_profiles.size()) return;
	auto& development = catalog.province_profiles[province].development;
	const int before = development[part];
	const int after = std::max(1, before + int(std::lround(amount)));
	if(after == before) return;
	const int total_before = development[0] + development[1] + development[2];
	development[part] = after;
	const int total_after = development[0] + development[1] + development[2];
	// The province's total as the map and the province window show it (it was set only at the import).
	if(province < catalog.development.size()) catalog.development[province] = total_after;
	if(part == 1 && province < catalog.province_raw_goods.size()) catalog.province_raw_goods[province] += 0.2 * (after - before);
	if(part == 2 && province < catalog.province_manpower.size() && before > 0) catalog.province_manpower[province] *= double(after) / before;
	if(province < catalog.province_sailors.size() && total_before > 0) catalog.province_sailors[province] *= double(total_after) / total_before;
}
inline void preview_fire_on_action(preview_catalog& catalog, std::string const& name, unsigned country, std::mt19937* dice);
// A personal union's junior partner shares its senior's ruler, heir and consort (the 1444 save: NOR and SWE carry DAN's
// monarch id, FLA, HOL and BRB BUR's monarch and heir ids).
inline bool preview_union_junior(preview_country const& c, unsigned senior) {
	return c.overlord == senior && c.subject_type == "personal_union"sv;
}
inline void preview_copy_heir(preview_country const& from, preview_country& to) {
	to.heir = from.heir;
	to.heir_dynasty = from.heir_dynasty;
	to.heir_skills = from.heir_skills;
	to.heir_birth = from.heir_birth;
	to.heir_age = from.heir_age;
	to.heir_female = from.heir_female;
	to.heir_claim = from.heir_claim;
	to.heir_culture_key = from.heir_culture_key;
	to.heir_religion_key = from.heir_religion_key;
}
inline void preview_copy_ruler(preview_country const& from, preview_country& to) {
	to.ruler = from.ruler;
	to.ruler_dynasty = from.ruler_dynasty;
	to.ruler_skills = from.ruler_skills;
	to.ruler_birth = from.ruler_birth;
	to.ruler_age = from.ruler_age;
	to.ruler_female = from.ruler_female;
	to.ruler_inauguration = from.ruler_inauguration;
	to.ruler_culture_key = from.ruler_culture_key;
	to.ruler_religion_key = from.ruler_religion_key;
	to.regency = from.regency;
	to.consort_regent = from.consort_regent;
	to.has_consort = from.has_consort;
	to.consort_name = from.consort_name;
	to.consort_dynasty = from.consort_dynasty;
	to.consort_skills = from.consort_skills;
	to.consort_birth = from.consort_birth;
	to.consort_female = from.consort_female;
	preview_copy_heir(from, to);
}
// A new ruler takes over (CreateNewMonarch FUN_14031ead0, which every succession goes through): after the ruler is set
// it fires on_monarch_death, then on_regent for a regency (a regency council or a consort regent) or on_new_monarch.
// It then runs again for every personal-union junior of the country (the loop over countries whose union senior, +0x18f0,
// is this one): the junior takes the same ruler, and with it the heir (FUN_14030f530) and consort (FUN_14030f6a0). For the
// junior that is a succession of its own: the old ruler's modifiers, personalities and flags go, stability drops by
// MONARCH_DEATH_STABILITY_PENALTY under the same rule as preview_kill_ruler (FUN_14031db30 runs inside CreateNewMonarch),
// and its on_actions fire. (The junior's legitimacy handling inside CreateNewMonarch is not traced and left as it was.)
inline void preview_fire_succession(preview_catalog& catalog, unsigned country, std::mt19937* dice) {
	preview_fire_on_action(catalog, "on_monarch_death", country, dice);
	preview_fire_on_action(catalog, catalog.countries[country].regency ? "on_regent" : "on_new_monarch", country, dice);
	for(unsigned j = 1; j < catalog.countries.size(); ++j) {
		if(j == country || !preview_union_junior(catalog.countries[j], country)) continue;
		auto& junior = catalog.countries[j];
		for(auto const& m : junior.ruler_modifiers) preview_remove_country_modifier(catalog, j, m);
		junior.ruler_modifiers.clear();
		junior.ruler_personalities.clear();
		junior.personalities_rolled = false;
		junior.ruler_flags.clear(); junior.ruler_flag_days.clear(); junior.ruler_leader = false;
		if(preview_country_modifier(junior, "no_stability_loss_on_monarch_death") <= 0 && !junior.gov_religion && !junior.regency)
			{ preview_stab_reason = "junior_death"; preview_set_stability(catalog, j, std::clamp(junior.stability - 1.0, -3.0, 3.0)); }
		preview_copy_ruler(catalog.countries[country], junior);
		preview_fire_succession(catalog, j, dice);
	}
}
// Monarch generation shared by new rulers and heirs.
// Skills (FUN_140a4b6a0): base = MONARCH_MIN_SKILL (0) + floor(monarch_admin/diplomatic/military_power); below
// MONARCH_MAX_SKILL (6) it gains rand % (span/2 + 1) + rand % (span - span/2 + 1), span = 6 - base; then 0..6.
// (A +0/1 bonus for some governments and two unidentified country flags is not ported.)
inline std::array<int, 3> preview_generate_skills(preview_catalog const& catalog, preview_country const& c, std::mt19937& dice) {
	std::array<int, 3> skills{};
	const int lo = catalog.defines.get_int("NCountry.MONARCH_MIN_SKILL", 0), hi = std::max(lo, catalog.defines.get_int("NCountry.MONARCH_MAX_SKILL", 6));
	static constexpr std::array<char const*, 3> bonus_keys{"monarch_admin_power", "monarch_diplomatic_power", "monarch_military_power"};
	for(size_t k = 0; k < 3; ++k) {
		int skill = std::max(lo, lo + int(preview_country_modifier(c, bonus_keys[k])));
		if(skill < hi) {
			const int span = hi - skill, half = span / 2;
			skill += int(dice() >> 1) % (half + 1) + int(dice() >> 1) % (span - half + 1);
		}
		skills[k] = std::clamp(skill, lo, hi);
	}
	return skills;
}
// A weighted draw from monarch_names (FUN_140da9880): `male_only` (mode 0, new rulers FUN_1403146f0) draws male names
// at their weight; otherwise (mode 2, heirs) female names (negative weights) count at |weight| x
// (1 + female_advisor_chance), the modifier the game reads here (index 0x75). Returns false without names (the game
// then falls back to the culture's names, which are not loaded).
inline bool preview_draw_monarch_name(preview_country const& c, std::mt19937& dice, bool male_only, std::wstring& name, bool& female) {
	const long long female_weight = male_only ? 0 : std::max(0LL, 1000LL + (long long)std::lround(preview_country_modifier(c, "female_advisor_chance") * 1000));
	const auto weight = [&](int w) { return w >= 0 ? 1000LL * w : female_weight * -w; };
	long long total = 0;
	for(auto const& entry : c.monarch_names) total += weight(entry.second);
	if(total <= 0) return false;
	long long pick = std::uniform_int_distribution<long long>(0, total - 1)(dice);
	for(auto const& entry : c.monarch_names) {
		pick -= weight(entry.second);
		if(pick < 0) { name = entry.first; female = entry.second < 0; return true; }
	}
	return false;
}
inline void preview_monarch_leader_gone(preview_catalog& catalog, unsigned country, bool heir); // below
// The heir is crowned (FUN_14030b170): legitimacy = the heir's claim, the heir's person becomes the ruler.
inline void preview_crown_heir(preview_catalog& catalog, unsigned country, std::mt19937* dice = nullptr) {
	auto& c = catalog.countries[country];
	c.ruler = c.heir;
	c.ruler_culture_key = c.heir_culture_key;
	c.ruler_religion_key = c.heir_religion_key;
	c.heir_culture_key.clear();
	c.heir_religion_key.clear();
	c.ruler_dynasty = c.heir_dynasty;
	c.ruler_skills = c.heir_skills;
	c.ruler_birth = c.heir_birth;
	c.ruler_age = c.heir_age;
	c.ruler_female = c.heir_female;
	c.legitimacy = std::clamp(c.heir_claim, 0.0, 100.0);
	c.regency = false;
	c.consort_regent = false;
	c.ruler_inauguration = int(catalog.today);
	c.ruler_personalities = std::move(c.heir_personalities); // the heir's personalities become the ruler's
	c.heir_personalities.clear();
	c.heir.clear();
	c.heir_birth = INT_MIN;
	c.heir_claim = 0;
	// The heir's general is now the ruler's.
	if(country < catalog.management.size())
		for(auto& r : catalog.management[country].roster)
			if(r.person == 2 && r.death > catalog.start_days + int(catalog.today)) { r.person = 1; c.ruler_leader = true; }
	preview_fire_succession(catalog, country, dice);
}
// The dynasty of a new person (FUN_1402d07e0): a government with maintain_dynasty (government attribute, read by
// FUN_1407ad110) keeps the current dynasty; otherwise rand % the count picks from the primary culture's dynasty_names
// (FUN_140793490, the culture's dynasties in file order), else from its culture group's (FUN_140793520). Empty when
// neither has any (the game then uses a list of the country's, not identified).
inline std::wstring preview_draw_dynasty(preview_catalog const& catalog, preview_country const& c, std::mt19937& dice) {
	if(c.gov_maintain_dynasty && !c.ruler_dynasty.empty()) return c.ruler_dynasty;
	const int roll = int(dice() >> 1);
	if(const auto f = catalog.culture_names.find(c.culture_key); f != catalog.culture_names.end() && !f->second.dynasty.empty())
		return f->second.dynasty[size_t(roll % int(f->second.dynasty.size()))];
	if(const auto f = catalog.culture_group_names.find(catalog.culture_group_of(c.culture_key)); f != catalog.culture_group_names.end() && !f->second.dynasty.empty())
		return f->second.dynasty[size_t(roll % int(f->second.dynasty.size()))];
	return {};
}
// A new monarch when there is no heir (CreateNewMonarch FUN_14031ead0 -> FUN_140a48cb0): a male name from
// monarch_names, born preview_monarch_age_years before today (FUN_140a48750), the generated skills. A monarchy's new
// monarch takes preview_draw_dynasty. SetCurrentMonarch (FUN_1403118a0) sets legitimacy to LEGITIMACY_DYNASTY_CHANGE
// (20) when the dynasty changed, unless elective or the old ruler was a regent.
// Not ported: a royal-marriage claimant's dynasty (FUN_14031a040) and personal unions.
inline void preview_new_monarch(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& c = catalog.countries[country];
	std::wstring name = L"-";
	bool female = false;
	preview_draw_monarch_name(c, dice, true, name, female);
	const auto old_dynasty = c.ruler_dynasty;
	const bool was_regent = c.regency;
	c.ruler = name;
	c.ruler_culture_key.clear();
	c.ruler_religion_key.clear();
	c.ruler_female = false;
	if(c.gov_monarchy) c.ruler_dynasty = preview_draw_dynasty(catalog, c, dice);
	c.ruler_skills = preview_generate_skills(catalog, c, dice);
	const int years = preview_monarch_age_years(c, int(dice() >> 1));
	c.ruler_birth = int(catalog.today) - years * 365;
	c.ruler_age = years;
	c.regency = false;
	c.consort_regent = false;
	c.ruler_inauguration = int(catalog.today);
	if(c.gov_monarchy && !c.gov_elective && !was_regent && c.ruler_dynasty != old_dynasty) c.legitimacy = 20;
	preview_fire_succession(catalog, country, &dice);
}
// The day `months` calendar months after `day` (days from the start; EU4's 365-day calendar, the day of the month kept
// and cut to the month's length).
inline int preview_add_months(preview_catalog const& catalog, int day, int months) {
	static constexpr std::array<int, 12> lengths{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const int absolute = catalog.start_days + day;
	int year = absolute / 365, of_year = absolute % 365, month = 0;
	while(month < 11 && of_year >= before[size_t(month + 1)]) ++month;
	const int day_of_month = of_year - before[size_t(month)];
	const int total = month + months;
	year += total / 12;
	month = total % 12;
	return year * 365 + before[size_t(month)] + std::min(day_of_month, lengths[size_t(month)] - 1) - catalog.start_days;
}
// Opinion modifiers (eu4.exe FUN_14028c4f0, the add; FUN_14094db70, the yearly decay).
// - Adding one the holder already has towards the target adds `opinion` to its value (they stack) and keeps the later
//   expiry; a new one starts at `opinion`. Either way the value is clamped to [min, max]; on a stacked add, max_vassal
//   replaces max (when set) for a holder whose overlord (+0x18f0) is the target.
// - `months` gives the expiry; without it the modifier lasts until it has decayed to 0.
inline void preview_add_opinion(preview_catalog& catalog, unsigned holder, unsigned target, std::string const& name) {
	const auto found = catalog.opinion_modifiers.find(name);
	if(found == catalog.opinion_modifiers.end() || !holder || !target || holder >= catalog.countries.size()) return;
	auto const& d = found->second;
	auto& c = catalog.countries[holder];
	const int expires = d.months > 0 ? preview_add_months(catalog, int(catalog.today), d.months) : INT_MAX;
	for(auto& o : c.opinions) {
		if(o.target != target || o.modifier != name) continue;
		const int max = c.overlord == target && d.max_vassal != 0 ? d.max_vassal : d.max;
		o.value = std::clamp(o.value + d.opinion, double(d.min), double(std::max(d.min, max)));
		if(expires != INT_MAX && (o.expires == INT_MAX || o.expires < expires)) o.expires = expires;
		return;
	}
	c.opinions.push_back({target, name, std::clamp(double(d.opinion), double(d.min), double(std::max(d.min, d.max))), expires});
}
inline void preview_remove_opinion(preview_catalog& catalog, unsigned holder, unsigned target, std::string const& name) {
	if(!holder || holder >= catalog.countries.size()) return;
	std::erase_if(catalog.countries[holder].opinions, [&](auto const& o) { return o.target == target && o.modifier == name; });
}
// The year tick (January 1, FUN_14075e260 -> FUN_1402f7e90 for every country): each opinion modifier without
// delayed_decay moves towards 0 by yearly_decay, x (1 + improve_relation_modifier of the holder) for a negative value,
// then is clamped to [min, max] (max_vassal when set and the holder's overlord is the target). A modifier at 0 that
// decays is gone. delayed_decay is set by improving relations (FUN_140a73540 / FUN_140a73ad0, +0x24 / +0x25): taken
// here as no decay while a diplomat improves the relation, either direction (inferred; when the flag clears is not traced).
inline void preview_opinion_year_tick(preview_catalog& catalog) {
	for(unsigned holder = 0; holder < catalog.countries.size(); ++holder) {
		auto& c = catalog.countries[holder];
		for(auto& o : c.opinions) {
			if(o.modifier == "improved_relation"sv && o.target < catalog.countries.size() &&
				(std::ranges::find(catalog.countries[o.target].improving, holder) != catalog.countries[o.target].improving.end() ||
					std::ranges::find(c.improving, o.target) != c.improving.end()))
				continue;
			const auto found = catalog.opinion_modifiers.find(o.modifier);
			if(found == catalog.opinion_modifiers.end()) continue;
			auto const& d = found->second;
			double decay = d.decay;
			if(o.value < 0) decay *= std::max(0.0, 1.0 + preview_country_modifier(c, "improve_relation_modifier"));
			if(o.value > 0) o.value = std::max(0.0, o.value - decay);
			else if(o.value < 0) o.value = std::min(0.0, o.value + decay);
			const int max = c.overlord == o.target && d.max_vassal != 0 ? d.max_vassal : d.max;
			o.value = std::clamp(o.value, double(d.min), double(std::max(d.min, max)));
		}
		std::erase_if(c.opinions, [&](auto const& o) {
			const auto found = catalog.opinion_modifiers.find(o.modifier);
			return found != catalog.opinion_modifiers.end() && found->second.decay > 0 && o.value == 0 && o.expires == INT_MAX;
		});
	}
}
// Power projection entries decay towards 0 by their yearly_decay at the year tick (inferred: the timing of this decay
// is not traced; opinions decay at the year tick). Entries at 0 are dropped.
// The country's power projection: the sum of its entries rounded to a whole number (the saves' current_power_projection:
// has_rival 1.5 gives 2, 1.166 and 1.332 give 1, 1.83 gives 2), at least 0.
inline double preview_power_projection(preview_country const& k) {
	double sum = 0;
	for(auto const& [type, value] : k.power_projection) sum += value;
	return std::max(0.0, double(std::lround(sum)));
}
// The monthly has_rival entry (inferred from both saves, not traced): it appears at 1 with the first rival and gains
// n / 12 at each monthly update for n rivals, cut to 0.001 (1444 save, two updates in: 1.166, 1.332 and 1.5 for 1, 2 and 3
// rivals; 1445 save, five: 1.415, 1.830 and 2.25; a second rival chosen 1444.12.10 gives 1.581), at most its max (15).
inline void preview_rival_power_projection_month(preview_catalog& catalog) {
	for(auto& k : catalog.countries) {
		if(!k.owned) continue;
		int n = 0;
		for(auto const& [other, day] : k.rivals) if(day <= int(catalog.today) && other < catalog.countries.size() && catalog.countries[other].owned) ++n;
		if(!n) continue;
		auto entry = std::ranges::find(k.power_projection, std::string("has_rival"), &std::pair<std::string, double>::first);
		if(entry == k.power_projection.end()) { k.power_projection.emplace_back("has_rival", 1.0); entry = k.power_projection.end() - 1; }
		double top = 15;
		if(const auto def = catalog.power_projection_defs.find("has_rival"); def != catalog.power_projection_defs.end()) top = def->second.max;
		entry->second = std::min(top, entry->second + std::floor(n * 1000.0 / 12.0 + 1e-9) / 1000.0);
	}
}
// Re-applies only the power_projection static (as preview_apply_level_modifiers does), for the monthly prestige update.
inline void preview_apply_power_projection_static(preview_catalog& catalog) {
	const auto terms = catalog.level_static_modifiers.find("power_projection");
	if(terms == catalog.level_static_modifiers.end()) return;
	for(auto& k : catalog.countries) {
		if(!k.owned) continue;
		const double now = preview_power_projection(k) / 100.0;
		double& applied = k.static_scale_applied["power_projection"];
		if(now == applied) continue;
		for(auto const& [key, value] : terms->second) k.start_modifiers[key] += preview_fixed_term(value, now) - preview_fixed_term(value, applied);
		applied = now;
	}
}
inline void preview_power_projection_year_tick(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		for(auto& [type, value] : c.power_projection) {
			const auto def = catalog.power_projection_defs.find(type);
			if(def == catalog.power_projection_defs.end()) continue;
			const double decay = def->second.decay;
			value = value > 0 ? std::max(0.0, value - decay) : std::min(0.0, value + decay);
			value = std::clamp(value, def->second.min, def->second.max);
		}
		std::erase_if(c.power_projection, [](auto const& e) { return e.second == 0; });
	}
}
// Splendor (the country month update FUN_1402f36c0): with Mandate of Heaven (the DLC flag at 0x14233ff2c, which also
// gates meritocracy) each country gains its monthly_splendor (base_values gives 1) every month.
inline void preview_splendor_month(preview_catalog& catalog) {
	if(std::ranges::find(catalog.active_dlcs, std::string("Mandate of Heaven")) == catalog.active_dlcs.end()) return;
	for(auto& c : catalog.countries)
		if(c.owned) c.splendor = std::max(0.0, c.splendor + preview_country_modifier(c, "monthly_splendor"));
}
// Opinion modifiers whose months have run out are removed (daily), and casus belli likewise.
inline void preview_expire_opinions(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		std::erase_if(c.opinions, [&](auto const& o) { return o.expires != INT_MAX && o.expires <= int(catalog.today); });
		std::erase_if(c.casus_belli, [&](auto const& cb) { return cb.until != INT_MAX && cb.until <= int(catalog.today); });
	}
}
// change_religion. A country's religion feeds its tolerance, missionary strength, envoys and trade bonuses through the
// religion's `country` modifiers: the old religion's part is taken out and the new one's put in. The names and icon
// follow (the icon from another country or province of that religion). Then on_religion_change fires (the on_action
// eu4.exe fires for it; its effects come from the scripts). A province's religion changes its label and icon.
inline void preview_change_country_religion(preview_catalog& catalog, unsigned country, std::string const& religion, std::mt19937* dice) {
	if(!country || country >= catalog.countries.size() || !catalog.religion_country_modifiers.contains(religion)) return;
	auto& c = catalog.countries[country];
	// The ruler and heir convert with the country (HussiteFaith.txt: change_religion, then set_ruler_religion = overlord
	// for a junior partner whose ruler must keep the overlord's faith).
	c.ruler_religion_key.clear();
	c.heir_religion_key.clear();
	if(c.religion_key == religion) return;
	const auto apply = [&](std::string const& key, double sign) {
		const auto found = catalog.religion_country_modifiers.find(key);
		if(found == catalog.religion_country_modifiers.end()) return;
		for(auto const& [name, value] : found->second) {
			const double v = value * sign;
			if(name == "tolerance_own"sv) c.tolerance[0] += v;
			else if(name == "tolerance_heretic"sv) c.tolerance[1] += v;
			else if(name == "tolerance_heathen"sv) c.tolerance[2] += v;
			else if(name == "global_missionary_strength"sv) c.missionary_strength += v;
			else if(name == "merchants"sv) c.merchants += v;
			else if(name == "diplomats"sv) c.diplomats += v;
			else if(name == "missionaries"sv) c.missionaries += v;
			else if(name == "colonists"sv) c.colonists += v;
			else if(name == "trade_efficiency"sv) c.trade_efficiency_bonus += v;
			else if(name == "trade_range_modifier"sv) c.trade_range_bonus += v;
		}
	};
	apply(c.religion_key, -1);
	apply(religion, 1);
	c.religion_key = religion;
	c.religion_group_key = catalog.religion_group_of(religion);
	if(const auto name = catalog.religion_names.find(religion); name != catalog.religion_names.end()) c.religion = name->second;
	if(const auto name = catalog.religion_names.find(c.religion_group_key); name != catalog.religion_names.end()) c.religion_group = name->second;
	for(auto const& other : catalog.countries)
		if(&other != &c && other.religion_key == religion && other.religion_icon) { c.religion_icon = other.religion_icon; break; }
	preview_fire_on_action(catalog, "on_religion_change", country, dice);
}
inline void preview_change_province_religion(preview_catalog& catalog, uint16_t province, std::string const& religion) {
	if(!province || province >= catalog.province_profiles.size() || !catalog.religion_country_modifiers.contains(religion)) return;
	auto& profile = catalog.province_profiles[province];
	profile.religion_key = religion;
	if(const auto name = catalog.religion_names.find(religion); name != catalog.religion_names.end()) {
		const auto at = std::ranges::find(catalog.province_labels, name->second);
		if(at != catalog.province_labels.end()) profile.religion = uint32_t(at - catalog.province_labels.begin());
		else { profile.religion = uint32_t(catalog.province_labels.size()); catalog.province_labels.push_back(name->second); }
	}
	for(auto const& other : catalog.province_profiles)
		if(&other != &profile && other.religion_key == religion && other.religion_icon) { profile.religion_icon = other.religion_icon; break; }
}
inline bool preview_culture_accepted(preview_catalog const& catalog, preview_country const& c, std::string const& culture);
inline void preview_set_rolled_goods(preview_catalog& catalog, size_t p, preview_catalog::goods_chance const& g);
// A province takes another culture (change_culture): a culture of common/cultures, its key and its map label. Triggers read
// the key; any_province's culture index is rebuilt daily, so it sees the change from the next day.
inline bool preview_change_province_culture(preview_catalog& catalog, uint16_t province, std::string const& culture) {
	if(!province || province >= catalog.province_profiles.size() || !catalog.culture_groups.contains(culture)) return false;
	auto& profile = catalog.province_profiles[province];
	profile.culture_key = culture;
	if(const auto name = catalog.culture_labels.find(culture); name != catalog.culture_labels.end()) {
		const auto at = std::ranges::find(catalog.province_labels, name->second);
		if(at != catalog.province_labels.end()) profile.culture = uint32_t(at - catalog.province_labels.begin());
		else { profile.culture = uint32_t(catalog.province_labels.size()); catalog.province_labels.push_back(name->second); }
	}
	return true;
}
// Missionaries.
// - Strength in a province (FUN_140355d80): the country's global_missionary_strength (base_values 0.02, stability ...)
//   + the province's local_missionary_strength + global_heretic_missionary_strength (a religion of the same group) or
//   global_heathen_missionary_strength, at most 0.99. The province's part, from common/static_modifiers (their
//   application is inferred): development -0.001 a point, non_core / territory -0.02, non_accepted_culture -0.02,
//   in_trade_company -0.2.
// - Progress (FUN_140355cd0, the missionary's tick FUN_140255f10): strength x 100 / 30 % a day x the maintenance slider
//   (here always full), while the sender controls the province; done at 100% (the province takes the sender's
//   religion) or once the province has it already. Under rebel control it falls 5% a day (no rebels here).
// - A province works on one thing at a time (FUN_140a1baf0): a missionary, coring, a culture change or a building.
// - Maintenance (FUN_14034c890, a yearly figure: its caller FUN_140fdf5b0 takes / 12 x the slider a month):
//   MISSIONARY_MAINTENANCE_DEVELOPMENT_FACTOR 0.5 x min(development, 30) x (MISSIONARY_MAINTENANCE_AUTONOMY_BASE 1 +
//   0.75 x autonomy) x (1 + ADVISOR_COST_INCREASE_PER_YEAR 0.005 a year since the start), and here x (1 +
//   missionary_maintenance_cost, which FUN_14034c730 reads; its use there is not traced).
// - Sending (inferred, the send command's checks are not traced): the country's own province of another religion, a
//   free missionary (`missionaries`, base 1), nothing else at work there, and strength above 0.
inline bool preview_missionary_at(preview_catalog const& catalog, uint16_t p) {
	return std::ranges::any_of(catalog.missionaries, [&](auto const& m) { return m.province == p; });
}
inline double preview_missionary_strength(preview_catalog const& catalog, unsigned country, uint16_t p) {
	if(!country || country >= catalog.countries.size() || p >= catalog.province_profiles.size()) return 0.0;
	auto const& c = catalog.countries[country];
	auto const& profile = catalog.province_profiles[p];
	double strength = preview_country_modifier(c, "global_missionary_strength");
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	strength -= .001 * (profile.development[0] + profile.development[1] + profile.development[2]);
	const bool core = owner && std::ranges::find(profile.core_countries, owner) != profile.core_countries.end();
	const bool territory = owner && !catalog.states.contains(profile.area_key + "|" + std::to_string(owner));
	if(!core || territory) strength -= .02;
	if(owner && owner < catalog.countries.size()) {
		auto const& o = catalog.countries[owner];
		if(!preview_culture_accepted(catalog, o, profile.culture_key)) strength -= .02;
	}
	if(p < catalog.in_trade_company.size() && catalog.in_trade_company[p])
		for(auto const& [key, value] : catalog.in_trade_company_modifiers) if(key == "local_missionary_strength"sv) strength += value;
	strength += catalog.religion_group_of(profile.religion_key) == c.religion_group_key ?
		preview_country_modifier(c, "global_heretic_missionary_strength") : preview_country_modifier(c, "global_heathen_missionary_strength");
	return std::min(.99, strength);
}
inline double preview_missionary_daily(preview_catalog const& catalog, unsigned country, uint16_t p) {
	return std::max(0.0, preview_missionary_strength(catalog, country, p)) * 100.0 / 30.0;
}
inline double preview_missionary_maintenance(preview_catalog const& catalog, unsigned country, uint16_t p) {
	if(!country || country >= catalog.countries.size() || p >= catalog.province_profiles.size()) return 0.0;
	auto const& profile = catalog.province_profiles[p];
	const double development = std::min(30.0, double(profile.development[0] + profile.development[1] + profile.development[2]));
	const int years = int(catalog.today) / 365;
	return .5 * development * (1.0 + .75 * profile.local_autonomy / 100.0) * (1.0 + .005 * years) / 12.0 *
		(1.0 + preview_country_modifier(catalog.countries[country], "missionary_maintenance_cost"));
}
inline bool preview_can_send_missionary(preview_catalog const& catalog, unsigned country, uint16_t p, bool need_strength = true) {
	if(!country || country >= catalog.countries.size() || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	auto const& c = catalog.countries[country];
	auto const& profile = catalog.province_profiles[p];
	if(profile.religion_key.empty() || profile.religion_key == c.religion_key) return false;
	const auto busy = std::ranges::count_if(catalog.missionaries, [&](auto const& m) { return m.country == country; });
	if(double(busy) >= preview_country_modifier(c, "missionaries")) return false;
	if(preview_missionary_at(catalog, p)) return false;
	if(std::ranges::any_of(c.coring, [&](auto const& e) { return e.province == p; })) return false;
	if(std::ranges::any_of(catalog.constructions, [&](auto const& k) { return k.province == p; })) return false;
	return !need_strength || preview_missionary_strength(catalog, country, p) > 0;
}
inline bool preview_send_missionary(preview_catalog& catalog, unsigned country, uint16_t p, bool need_strength = true) {
	if(!preview_can_send_missionary(catalog, country, p, need_strength)) return false;
	catalog.missionaries.push_back({p, country, catalog.today});
	if(catalog.province_conversion_progress.size() < catalog.owners.size()) catalog.province_conversion_progress.resize(catalog.owners.size(), 0.0);
	return true;
}
inline void preview_missionaries_day(preview_catalog& catalog) {
	if(catalog.province_conversion_progress.size() < catalog.owners.size()) catalog.province_conversion_progress.resize(catalog.owners.size(), 0.0);
	for(size_t i = 0; i < catalog.missionaries.size();) {
		const auto p = catalog.missionaries[i].province;
		const auto country = catalog.missionaries[i].country;
		auto const& c = catalog.countries[country];
		bool done = p >= catalog.owners.size() || catalog.owners[p] != country || catalog.province_profiles[p].religion_key == c.religion_key;
		if(!done && p < catalog.controllers.size() && (catalog.controllers[p] == country || !catalog.controllers[p])) {
			catalog.province_conversion_progress[p] += preview_missionary_daily(catalog, country, p);
			if(catalog.province_conversion_progress[p] >= 100.0) {
				preview_change_province_religion(catalog, p, c.religion_key);
				done = true;
			}
		}
		if(done) {
			if(p < catalog.province_conversion_progress.size()) catalog.province_conversion_progress[p] = 0;
			catalog.missionaries.erase(catalog.missionaries.begin() + std::ptrdiff_t(i));
		} else ++i;
	}
}
inline void preview_missionaries_month(preview_catalog& catalog) {
	for(auto const& m : catalog.missionaries)
		if(m.country < catalog.countries.size()) { const double cost = preview_missionary_maintenance(catalog, m.country, m.province); catalog.countries[m.country].military.treasury -= cost; catalog.countries[m.country].military.expense_book[10] += cost; }
}
// The AI's missionaries (eu4.exe FUN_140173370, the religion minister; candidates FUN_1401738f0, score FUN_140173d30):
// - Budget: the missionary budget post's spending (country +0x43c) less the current missionary maintenance. The post is
//   not ported: here 0.05 x monthly income (tax, production, gold, trade), calibrated: the 1445 save has 37 senders;
//   0.05 gives 38 (27 the same countries), 0.08 gives 55 and MISSIONARY_FRACTION's 0.15 gives 89. The save's picks bound
//   each budget between 0.13 and 0.9 ducats with no fixed share of income, so the post's real allocation is needed.
// - Open: EU4 rarely picks the capital, which the x10 puts first here (Bohemia, Bengal, Jaunpur, Syria, the Timurids);
//   the cause is not found (byte +0x46e is the controller tag's kind, so its filter drops country-controlled provinces
//   with a positive FUN_1402ffc60, not capitals). Same province as the save: 17
//   of 27.
// - Candidates: owned provinces it controls and has a core on, of another religion, free of other work, where its base
//   missionary strength (global + heretic/heathen modifiers, FUN_140355d80) is at least 0.010.
// - Score: base strength x 100 / (1 + its tolerance of the province's religion when positive; FUN_1402ffc60, read as
//   the tolerance, inferred) x 3 in the capital's area x 2 for a heathen religion x 10 for the capital x 1.5 for each
//   land neighbour of the country's religion x (1 - autonomy / 500); a candidate needs at least 1. Not ported: x5 / x20
//   for a religion with local missionary strength of 1 or more, x200 for provinces in a list at +0x590, and a per-
//   province factor from +0x628 (taken as 1).
// - Sending: candidates by score, highest first; each is sent while its monthly maintenance is below the budget left,
//   which it then takes (the send needs a free missionary). Run after the month's booking: the 1445 save's 37 missions
//   began on 2-4 December, after the first.
inline void preview_ai_missionaries(preview_catalog& catalog, unsigned player) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || preview_human(catalog, id, player) || c.religion_key.empty()) continue;
		const auto busy = std::ranges::count_if(catalog.missionaries, [&](auto const& m) { return m.country == id; });
		if(double(busy) >= preview_country_modifier(c, "missionaries")) continue;
		const double trade = id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0;
		double budget = 0.05 * (c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade);
		for(auto const& m : catalog.missionaries) if(m.country == id) budget -= preview_missionary_maintenance(catalog, id, m.province);
		if(budget <= 0) continue;
		std::vector<std::pair<double, uint16_t>> candidates;
		for(uint16_t p = 0; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
			if(catalog.owners[p] != id || (p < catalog.controllers.size() && catalog.controllers[p] != id)) continue;
			auto const& profile = catalog.province_profiles[p];
			if(profile.religion_key.empty() || profile.religion_key == c.religion_key) continue;
			if(std::ranges::find(profile.core_countries, id) == profile.core_countries.end()) continue;
			const bool heretic = catalog.religion_group_of(profile.religion_key) == c.religion_group_key;
			const double base = std::min(.99, preview_country_modifier(c, "global_missionary_strength") +
				preview_country_modifier(c, heretic ? "global_heretic_missionary_strength" : "global_heathen_missionary_strength"));
			if(base < .010 || !preview_can_send_missionary(catalog, id, p, false)) continue;
			const double tolerance = preview_religion_tolerance(catalog, c, profile.religion_key, true);
			double score = base * 100.0 / (tolerance > 0 ? 1.0 + tolerance : 1.0);
			if(c.capital < catalog.province_profiles.size() && !profile.area_key.empty() && profile.area_key == catalog.province_profiles[c.capital].area_key) score *= 3.0;
			if(!heretic) score *= 2.0;
			if(p == c.capital) score *= 10.0;
			if(p < catalog.neighbors.size())
				for(const auto q : catalog.neighbors[p])
					if(q < catalog.province_profiles.size() && (q >= catalog.water_province.size() || !catalog.water_province[q]) && catalog.province_profiles[q].religion_key == c.religion_key)
						score *= 1.5;
			score *= 1.0 - profile.local_autonomy / 500.0;
			if(score >= 1.0) candidates.emplace_back(score, p);
		}
		std::ranges::stable_sort(candidates, [](auto const& a, auto const& b) { return a.first > b.first; });
		for(auto const& [score, p] : candidates) {
			const double cost = preview_missionary_maintenance(catalog, id, p);
			if(cost < budget && preview_send_missionary(catalog, id, p, false)) budget -= cost;
		}
	}
}
// A country's reforms change (add_government_reform, remove_government_reform). The old reforms' modifiers come off and
// the new ones' go on (the basic reform counts while the list does not hold it, as at the import); the government
// attributes the rules read (heir, monarchy, is_elective, has_harem, duration ...) and the custom attributes are rebuilt
// from the basic reform then the reforms in order, over defaults_reform's values; the government page lists the reforms.
// Envoy counts are kept apart from start_modifiers; a reform's diplomats, merchants, missionaries or colonists move them too.
inline void preview_adjust_envoys(preview_country& c, std::string const& name, double value) {
	if(name == "diplomats"sv) c.diplomats += value;
	else if(name == "merchants"sv) c.merchants += value;
	else if(name == "missionaries"sv) c.missionaries += value;
	else if(name == "colonists"sv) c.colonists += value;
}
inline void preview_set_reforms(preview_catalog& catalog, unsigned country, std::vector<std::string> reforms) {
	auto& c = catalog.countries[country];
	const auto with_basic = [&](std::vector<std::string> const& list) {
		std::vector<std::string> all;
		if(const auto basic = catalog.basic_reform_of.find(c.government_key); basic != catalog.basic_reform_of.end() &&
				std::ranges::find(list, basic->second) == list.end())
			all.push_back(basic->second);
		all.insert(all.end(), list.begin(), list.end());
		return all;
	};
	for(auto const& key : with_basic(c.reform_keys))
		if(const auto d = catalog.reform_data_by_key.find(key); d != catalog.reform_data_by_key.end())
			for(auto const& [name, value] : d->second.modifiers) { c.start_modifiers[name] -= value; preview_adjust_envoys(c, name, -value); }
	c.reform_keys = std::move(reforms);
	c.gov_heir = c.gov_monarchy = c.gov_elective = c.gov_harem = c.gov_religion = c.gov_republic = false;
	c.gov_dictatorship = c.gov_meritocracy = c.gov_papacy = c.gov_maintain_dynasty = c.gov_term_election = c.gov_foreign_slave_rulers = false;
	c.gov_nomad = c.gov_native = c.gov_migratory = c.gov_devotion = c.gov_tribal = false;
	c.gov_royal_marriage = true;
	c.gov_term_years = 0;
	c.government_attributes.clear();
	c.reforms.clear();
	for(auto const& key : with_basic(c.reform_keys)) {
		const auto d = catalog.reform_data_by_key.find(key);
		if(d == catalog.reform_data_by_key.end()) continue;
		for(auto const& [name, value] : d->second.modifiers) { c.start_modifiers[name] += value; preview_adjust_envoys(c, name, value); }
		for(auto const& [flag, on] : d->second.flags) {
			if(flag == "heir"sv) c.gov_heir = on;
			else if(flag == "monarchy"sv) c.gov_monarchy = on;
			else if(flag == "is_elective"sv) c.gov_elective = on;
			else if(flag == "has_harem"sv) c.gov_harem = on;
			else if(flag == "religion"sv) c.gov_religion = on;
			else if(flag == "republic"sv) c.gov_republic = on;
			else if(flag == "dictatorship"sv) c.gov_dictatorship = on;
			else if(flag == "has_meritocracy"sv) c.gov_meritocracy = on;
			else if(flag == "has_devotion"sv) c.gov_devotion = on;
			else if(flag == "papacy"sv) c.gov_papacy = on;
			else if(flag == "maintain_dynasty"sv) c.gov_maintain_dynasty = on;
			else if(flag == "has_term_election"sv) c.gov_term_election = on;
			else if(flag == "foreign_slave_rulers"sv) c.gov_foreign_slave_rulers = on;
			else if(flag == "nomad"sv) c.gov_nomad = on;
			else if(flag == "native_mechanic"sv) c.gov_native = on;
			else if(flag == "tribal"sv) c.gov_tribal = on;
			else if(flag == "allow_migration"sv) c.gov_migratory = on;
			else if(flag == "royal_marriage"sv) c.gov_royal_marriage = on;
			else if(flag == "has_devotion"sv) c.gov_devotion = on;
		}
		if(d->second.duration >= 0) c.gov_term_years = d->second.duration;
		c.government_attributes.insert(c.government_attributes.end(), d->second.attributes.begin(), d->second.attributes.end());
		if(std::ranges::find(c.reform_keys, key) != c.reform_keys.end()) c.reforms.push_back({d->second.name, d->second.effect, d->second.icon});
	}
	const auto has = [&](char const* a) { return std::ranges::find(c.government_attributes, std::string(a)) != c.government_attributes.end(); };
	c.gov_elective = c.gov_elective || has("is_elective");
	c.gov_harem = c.gov_harem || has("has_harem");
	c.government_attributes_known = true;
}
// The start's reforms checked against their potential: a history reform whose potential fails is dropped, leaving its
// level empty. The 1445.2.2 save (Domination and Dharma off): France has history feudal_france_reform (needs Domination)
// and an empty level ("" in its reform_stack); Kandy and Mysore have history nayankara_reform (needs Dharma) and
// plutocratic_reform, with only plutocratic_reform in effect. An undecided potential keeps the reform.
inline void preview_start_validate_reforms(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned) continue;
		const auto levels = catalog.reform_levels.find(c.government_key);
		if(levels == catalog.reform_levels.end()) continue;
		const auto holds = [&](std::string const& reform) -> std::optional<bool> {
			const auto cond = catalog.reform_condition_nodes.find(reform);
			if(cond == catalog.reform_condition_nodes.end() || !cond->second.potential || cond->second.document >= catalog.event_documents.size()) return true;
			return preview_eval_trigger(*catalog.event_documents[cond->second.document], cond->second.potential,
				{&catalog, id, (catalog.start_days + int(catalog.today)) / 365, 0, id});
		};
		auto next = c.reform_keys;
		const auto before = next.size();
		// A dropped reform with lock_level_when_selected leaves its level vacant but filled: in the 1445 save the 51 history
		// reforms dropped for missing DLCs (mandala, nayankara, gond, margraviate ...) were replaced by the AI, and only
		// France's feudal_france_reform (the one locked) left "" (France then pays its appanages 0.15 of their tax, not 0.4).
		std::erase_if(next, [&](std::string const& key) {
			if(holds(key) != false) return false;
			const auto d = catalog.reform_data_by_key.find(key);
			if(d != catalog.reform_data_by_key.end() && std::ranges::any_of(d->second.flags, [](auto const& f) { return f.first == "lock_level_when_selected"sv && f.second; }))
				for(size_t level = 0; level < levels->second.size(); ++level)
					if(std::ranges::find(levels->second[level], key) != levels->second[level].end()) c.vacant_reform_levels.push_back(level);
			return true;
		});
		const bool was_horde = std::ranges::find(c.reform_keys, std::string("steppe_horde")) != c.reform_keys.end();
		if(next.size() != before) preview_set_reforms(catalog, id, std::move(next));
		// A horde whose steppe_horde is dropped is a plain tribe: legitimacy 100,
		// no horde unity (1444 save: SHY's reforms are only tribe_mechanic, legitimacy 100; why the game drops its steppe_horde
		// is not traced, and Mercator keeps it).
		if(was_horde && std::ranges::find(catalog.countries[id].reform_keys, std::string("steppe_horde")) == catalog.countries[id].reform_keys.end()) {
			catalog.countries[id].legitimacy = 100.0;
			catalog.countries[id].horde_unity = 0.0;
		}
	}
}
// add_government_reform = X: X replaces the country's reform in the reform level of its government that lists X (no
// change when no level of the government lists it).
inline bool preview_add_government_reform(preview_catalog& catalog, unsigned country, std::string const& reform) {
	auto const& c = catalog.countries[country];
	const auto levels = catalog.reform_levels.find(c.government_key);
	if(levels == catalog.reform_levels.end()) return false;
	for(auto const& level : levels->second) {
		if(std::ranges::find(level, reform) == level.end()) continue;
		std::vector<std::string> next;
		bool placed = false;
		for(auto const& key : c.reform_keys) {
			if(std::ranges::find(level, key) != level.end()) { if(!placed) { next.push_back(reform); placed = true; } }
			else next.push_back(key);
		}
		if(!placed) next.push_back(reform);
		preview_set_reforms(catalog, country, std::move(next));
		return true;
	}
	return false;
}
// Government reforms in play:
// - the reform level a country is at: the first of its government's levels (common/governments reform_levels) without
//   one of its reforms; the levels filled are `reform_level`;
// - the next level costs nothing for the first level, else GOVERNMENT_REFORM_BASE_COST (100) + (levels filled - 1) x
//   GOVERNMENT_REFORM_COST_INCREASE (40), paid from reform progress (FUN_14040b350; no modifier); a government has no
//   more than its levels;
// - a reform can be picked when its `potential` holds, and enacted when its `trigger` holds too (undecided counts as no).
inline double preview_next_reform_cost(preview_catalog const& catalog, preview_country const& c) {
	const size_t n = preview_reform_levels_filled(catalog, c);
	return n == 0 ? 0.0 : catalog.defines.get("NGovernment.GOVERNMENT_REFORM_BASE_COST", 100.0) + catalog.defines.get("NGovernment.GOVERNMENT_REFORM_COST_INCREASE", 40.0) * double(n - 1);
}
// The reforms of the next level the country could pick (potential holds), each with whether its trigger holds.
inline std::vector<std::pair<std::string, bool>> preview_reform_options(preview_catalog const& catalog, unsigned country, int year) {
	std::vector<std::pair<std::string, bool>> options;
	auto const& c = catalog.countries[country];
	const auto levels = catalog.reform_levels.find(c.government_key);
	if(levels == catalog.reform_levels.end()) return options;
	const size_t n = preview_reform_levels_filled(catalog, c);
	if(n >= levels->second.size()) return options;
	for(auto const& key : levels->second[n]) {
		const auto found = catalog.reform_condition_nodes.find(key);
		if(found == catalog.reform_condition_nodes.end()) continue;
		auto const& doc = *catalog.event_documents[found->second.document];
		const preview_trigger_scope scope{&catalog, country, year};
		if(found->second.potential && preview_eval_trigger(doc, found->second.potential, scope) != true) continue;
		options.emplace_back(key, !found->second.trigger || preview_eval_trigger(doc, found->second.trigger, scope) == true);
	}
	return options;
}
// Enacting a reform of the next level: it must be one of the options with its trigger holding and the progress must
// cover the cost, which is paid.
inline bool preview_enact_reform(preview_catalog& catalog, unsigned country, std::string const& reform, int year) {
	auto& c = catalog.countries[country];
	const double cost = preview_next_reform_cost(catalog, c);
	if(c.reform_progress < cost) return false;
	const auto options = preview_reform_options(catalog, country, year);
	if(!std::ranges::any_of(options, [&](auto const& o) { return o.first == reform && o.second; })) return false;
	if(!preview_add_government_reform(catalog, country, reform)) return false;
	c.reform_progress -= cost;
	return true;
}
// The AI's reforms (eu4.exe FUN_1400a44f0, ai.cpp): every 15 days for each country (its id % 15 against the day), when
// its progress covers the next level's cost, it enacts the next level's enactable reform with the highest weight: the
// reform's `ai` factor times the factors of its `modifier` blocks that hold (capped at 300000). Ties are drawn at random
// (the draw's details are not read; uniform here). Not ported: a governing-capacity adjustment for reforms with
// governing_capacity modifiers (governing capacity is not modelled), and centralising states after the last level.
inline void preview_ai_reforms(preview_catalog& catalog, int year, std::mt19937& dice) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned || (catalog.player && preview_human(catalog, id, catalog.player)) || int(id % 15) != int(catalog.today) % 15) continue;
		if(k.reform_progress < preview_next_reform_cost(catalog, k)) continue;
		const auto options = preview_reform_options(catalog, id, year);
		double best = 0; // the running best starts at 0: zero weights tie in, negative ones never do
		std::vector<std::string const*> top;
		for(auto const& [key, can] : options) {
			if(!can) continue;
			double weight = 1;
			if(const auto found = catalog.reform_condition_nodes.find(key); found != catalog.reform_condition_nodes.end() && found->second.ai) {
				auto const& doc = *catalog.event_documents[found->second.document];
				const preview_trigger_scope scope{&catalog, id, year};
				for(auto f = doc.nodes[found->second.ai].first_child; f; f = doc.nodes[f].next_sibling) {
					auto const& fn = doc.nodes[f];
					if(!fn.block && fn.key == "factor"sv) weight = std::atof(fn.value.c_str());
					else if(fn.block && fn.key == "modifier"sv) {
						double factor = 1;
						for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
							if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
						if(preview_eval_trigger(doc, f, scope) == true) weight *= factor;
					}
				}
			}
			weight = std::min(weight, 300000.0);
			if(weight > best) { best = weight; top.clear(); }
			if(weight == best) top.push_back(&key);
		}
		if(top.empty()) continue;
		const std::string chosen = *top[std::uniform_int_distribution<size_t>(0, top.size() - 1)(dice)];
		preview_enact_reform(catalog, id, chosen, year);
	}
}
inline std::vector<uint16_t> preview_border_provinces(preview_catalog const& catalog, std::vector<std::vector<uint16_t>> const& owned, unsigned x);
inline int preview_border_distance(preview_catalog const& catalog, std::vector<uint16_t> const& a, std::vector<uint16_t> const& b, glm::vec2 map_size,
		bool touch_only);
// Each country's provinces, for the border distances of calls to arms.
inline std::vector<std::vector<uint16_t>> preview_owned_provinces(preview_catalog const& catalog) {
	std::vector<std::vector<uint16_t>> owned(catalog.countries.size());
	for(size_t p = 1; p < catalog.owners.size(); ++p)
		if(catalog.owners[p] && catalog.owners[p] < owned.size()) owned[catalog.owners[p]].push_back(uint16_t(p));
	return owned;
}
// The called country's border distance to its nearest enemy (FUN_1402d21e0 over the enemies; each side's own and
// subjects' provinces, as FUN_1402d0b30 takes them). -1 when the map size is not known yet.
inline int preview_call_enemy_distance(preview_catalog const& catalog, std::vector<std::vector<uint16_t>> const& owned, unsigned called,
		std::vector<unsigned> const& enemies) {
	if(catalog.map_size.x <= 0 || called >= owned.size()) return -1;
	const auto mine = preview_border_provinces(catalog, owned, called);
	int best = 0xffff;
	for(const auto e : enemies) {
		if(e >= owned.size()) continue;
		best = std::min(best, preview_border_distance(catalog, mine, preview_border_provinces(catalog, owned, e), catalog.map_size, false));
		if(best == 0) break;
	}
	return best;
}
// a's aggressive expansion opinion of b (the aggressive_expansion opinion modifier, FUN_140383db0 with the static
// modifier at DAT_14233ff08 + 400), whole points towards zero as the exe's short.
inline int preview_ae_opinion(preview_catalog const& catalog, unsigned a, unsigned b) {
	double ae = 0;
	for(auto const& o : catalog.countries[a].opinions) if(o.target == b && o.modifier == "aggressive_expansion"sv) ae += o.value;
	return int(ae);
}
inline int preview_opinion_points(preview_catalog const& catalog, unsigned a, unsigned b, std::vector<std::vector<uint16_t>> const* owned) {
	if(const auto range = preview_opinion_range(catalog, a, b, owned)) return int((range->first + range->second) / 2.0);
	return 0;
}
// FUN_1402f1590 (inferred: an overlord-subject tie, either country the other's overlord).
inline bool preview_subject_tie(preview_catalog const& catalog, unsigned a, unsigned b) {
	return catalog.countries[a].overlord == b || catalog.countries[b].overlord == a;
}
// The outraged attitude's score (vtable 141c3b928, FUN_1400e6c00): a's aggressive expansion opinion of b at most
// AE_COALITION_THRESHOLD and its opinion of b below 0; towards its current coalition target, AE below 0 and opinion
// below 50. Not between overlord and subject.
inline bool preview_ai_outraged(preview_catalog const& catalog, unsigned a, unsigned b, std::vector<std::vector<uint16_t>> const* owned) {
	if(preview_subject_tie(catalog, a, b)) return false;
	const bool current = catalog.countries[a].coalition_target == b;
	const int ae = preview_ae_opinion(catalog, a, b);
	if(current ? ae >= 0 : ae > int(catalog.defines.get("NDiplomacy.AE_COALITION_THRESHOLD", -50.0))) return false;
	return preview_opinion_points(catalog, a, b, owned) < (current ? 50 : 0);
}
// The predicates of a's attitude towards b that the call-to-arms score reads (vtable slots +0x18, +0x20, +0x28, +0x30,
// +0x38, +0x40 as bits 1 - 32; docs/EU4_AI_TRACE.md "Attitude predicates"), for the attitudes Mercator decides:
// rivalry and the overlord-subject ones (preview_ai_attitude), allied (vtable 141c3b4f0: +0x30, +0x38; 953 of the 956
// alliance directions of the study's 1450 save, 947 of 950 in 1465), outraged, domineering and hostile. One attitude
// each, in that order (inferred: eu4.exe keeps the best-scoring one). The others count as neutral (none).
inline unsigned preview_ai_attitude_flags(preview_catalog const& catalog, unsigned a, unsigned b) {
	constexpr unsigned f18 = 1, f20 = 2, f28 = 4, f30 = 8, f38 = 16, f40 = 32;
	if(!a || !b || a >= catalog.countries.size() || b >= catalog.countries.size()) return 0;
	const auto att = preview_ai_attitude(catalog, a, b);
	if(att == "attitude_rivalry"sv || att == "attitude_rebellious"sv) return f18 | f20;
	if(att == "attitude_overlord"sv) return f28 | f30 | f38 | f40;
	if(att == "attitude_loyal"sv) return f30 | f38;
	if(att == "attitude_disloyal"sv) return f20;
	auto const& ka = catalog.countries[a];
	if(std::ranges::find(ka.allies, b) != ka.allies.end()) return f30 | f38;
	if(preview_ai_outraged(catalog, a, b, nullptr)) return f18 | f20;
	if(std::ranges::find(ka.ai_domineering, b) != ka.ai_domineering.end()) return f18 | f28 | f38;
	if(std::ranges::find(ka.ai_hostile, b) != ka.ai_hostile.end()) return f18;
	return 0;
}
// An AI ally's answer to a call to arms: eu4.exe's call action accepts when its score (FUN_140542b00 ->
// FUN_140395c70) is above 0 (FUN_1405426d0, AI_WILL_NOT_ACCEPT_CALL); docs/EU4_AI_TRACE.md "Call-to-arms score".
// `called` is asked by `caller` to fight `enemies` (the other side's countries); `defensive` is the call's defensive
// flag (param_8). Ported terms, with the exe's integer and x 1000 fixed-point arithmetic:
// - -1000 when the called country is one of the enemies. The religion terms (-1000 SAME_RELIGION_AS_OPPOSITION, -100
//   for the enemy's group but not the caller's) run only when the call action's flag +0x55 (param_14) is clear; what
//   sets it is not traced. Choice: they are left out (the flag taken as set), since applied to every call they would
//   keep Catholic allies out of every war against Catholics, unlike EU4 play;
// - -1000 when it is allied with an enemy or guarantees one; -1000 when bankrupt (FUN_14033b350, within
//   BANKRUPTCY_DURATION 5 years);
// - defensive: +30 (DIPLO_DEFENSIVE_WAR);
// - trust in the caller (FUN_1400e6690): (t - 50) / 2, from preview_start_trust;
// - 5 x the diplomatic_reputation modifier;
// - army a = regiments x 1000 / land force limit: a < 500 costs (0.5 - a) x 20 (DAT_141d99d94, DAT_141dc1844), / 3
//   when defensive, x 2 when a < 250; manpower m = (pool + 0.01) x 1000 / (max + 0.01): m < 750 costs (0.75 - a) x 20
//   (the exe reuses the army ratio a here), / 3 when defensive, x 2 when m < 500 and again when m < 250;
// - war exhaustion x 5 (x 2 first above 50);
// - offensive calls (param_8 clear): -1000 when the called country joined the caller's offensive war within
//   OFFENSIVE_WAR_COOLDOWN (10) years (DIPLO_RECENT_OFFENSIVE_CALL: the relation's date + the define, in years, x 2 for
//   a human caller, against today); then, as both AI callers build the call (the declaration's FUN_140502e80 and the
//   tick's FUN_140133b70 set +0x53, "pay favours", and leave +0x54 clear unless a human calls an AI), -1000 when the
//   called country's favours with the caller (its relation +0x20) are below CALL_TO_ARMS_COST (10)
//   (DIPLO_NOT_ENOUGH_FAVORS, "Cost in favors to call ally to arms when you're not promising them territory"). The
//   promising-territory branch (+0x53 clear: +20 when the called country holds a core or claim on an enemy province,
//   FUN_140302220 / FUN_1403022d0, else -1000) is the human's choice and is not taken by the AI. Whether the cooldown
//   date is set on the call or on joining is not traced: it is set on joining (preview_declare_war), with the favours
//   paid then.
// - the called country's attitude towards the caller (preview_ai_attitude_flags; FUN_140395c70 after DIPLO_DEFENSIVE_WAR,
//   DIPLO_ATTITUDE): +10 with +0x40 when defensive; -30 without +0x30 or with +0x28 when offensive; -20 (defensive) or
//   -120 for each of +0x18 and +0x20. The exemption of a defensive call under the relation tests FUN_140a69f90 /
//   FUN_140a6a150 is not identified (taken as not holding), nor the -100 of FUN_1403d2d00;
// - each enemy e (DIPLO_WANT_WAR): -10 (defensive) or -30 for each of +0x38 and +0x30 of the attitude towards e, +20
//   for each of +0x18 and +0x20, and - (aggressive expansion opinion of e) / 5 (truncated); divided by the number of
//   enemies (integer) unless e is the first of them (FUN_1400d00a0: the tags differ).
// Not ported, for want of inputs: the opinion of the caller when negative (table +0x2380), generals' traits, the
// offensive call's other-war, truce and stability-cost terms, the HRE +50 case (DIPLO_PART_OF_EMPIRE), coalition,
// empire and subject rules.
inline int preview_call_to_arms_score(preview_catalog const& catalog, unsigned called, unsigned caller, std::vector<unsigned> const& enemies, bool defensive,
		int enemy_distance = -1) {
	auto const& k = catalog.countries[called];
	int score = 0;
	if(std::ranges::find(enemies, called) != enemies.end()) return -1000;
	for(const auto e : enemies) {
		if(std::ranges::find(k.allies, e) != k.allies.end()) score -= 1000;
		else if(std::ranges::find(catalog.countries[e].guaranteed_by, called) != catalog.countries[e].guaranteed_by.end()) score -= 1000;
	}
	if(k.last_bankruptcy != INT_MIN && int(catalog.today) - k.last_bankruptcy < int(catalog.defines.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0)) score -= 1000;
	if(defensive) score += 30;
	{
		const unsigned f = preview_ai_attitude_flags(catalog, called, caller);
		int t = 0;
		if(defensive && (f & 32)) t = 10;
		if(!defensive && (!(f & 8) || (f & 4))) t -= 30;
		if(f & 1) t -= defensive ? 20 : 120;
		if(f & 2) t -= defensive ? 20 : 120;
		score += t;
	}
	for(const auto e : enemies) {
		if(e >= catalog.countries.size()) continue;
		const unsigned f = preview_ai_attitude_flags(catalog, called, e);
		int t = 0;
		if(f & 16) t -= defensive ? 10 : 30;
		if(f & 8) t -= defensive ? 10 : 30;
		if(f & 1) t += 20;
		if(f & 2) t += 20;
		t += -preview_ae_opinion(catalog, called, e) / 5;
		if(e != enemies.front()) t /= int(enemies.size());
		score += t;
	}
	// DIPLO_ENEMIES_TOO_FAR_AWAY (FUN_140395c70): when neither the called country nor its subjects come within
	// CONQUEST_INTEREST_DISTANCE (100, DAT_14233e540) of an enemy (the border distance FUN_1402d21e0, the minimum over
	// the enemies), - min(1000, distance - 100). The call's flag +0x48, which turns the test off when clear, is set by
	// both callers (the declaration's calls FUN_140502e80 and the AI's FUN_140133b70; cleared only for some coalition
	// calls, FUN_140506290). Not ported: the exemption for an enemy in the called country's FUN_1400e66a0 list and the
	// rival case (DIPLO_RIVAL_ENEMIES_TOO_FAR_AWAY, FUN_1403d2d00); Mercator keeps no rivals.
	if(const int interest = catalog.defines.get_int("NAI.CONQUEST_INTEREST_DISTANCE", 100); enemy_distance > interest)
		score -= std::min(1000, enemy_distance - interest);
	score += (int(preview_start_trust(catalog, called, caller)) - 50) / 2;
	score += int(5.0 * preview_country_modifier(k, "diplomatic_reputation"));
	int regiments = 0;
	for(auto const& army : catalog.armies)
		if(army.owner == called && !army.navy) regiments += int(army.units.size());
	const int limit = int(std::llround(k.economy.land_force_limit * 1000.0));
	const int a = limit == 0 ? -1 : int(std::int64_t(regiments) * 1000 * 1000 / limit);
	if(a < 500) {
		int cost = int((std::int64_t(500 - a) * 20000) / 1000 / 1000);
		if(defensive) cost /= 3;
		if(a < 250) cost *= 2;
		if(cost > 0) score -= cost;
	}
	const std::int64_t pool = std::llround(k.military.manpower * 1000.0) + 10, max = std::llround(k.economy.max_manpower * 1000.0) + 10;
	const int m = max == 0 ? -1 : int(pool * 1000 / max);
	if(m < 750) {
		int cost = int((std::int64_t(750 - a) * 20000) / 1000 / 1000);
		if(defensive) cost /= 3;
		if(m < 500) cost *= 2;
		if(m < 250) cost *= 2;
		if(cost > 0) score -= cost;
	}
	double exhaustion = k.war_exhaustion;
	if(exhaustion > 50.0) exhaustion *= 2.0;
	score -= int(exhaustion * 5.0);
	if(!defensive) {
		const auto rel = std::ranges::find_if(k.favor_relations, [&](auto const& r) { return r.target == caller; });
		const int favors = rel == k.favor_relations.end() ? 0 : rel->favors;
		if(rel != k.favor_relations.end() && rel->offensive_call_day != INT_MIN) {
			const int years = catalog.defines.get_int("NDiplomacy.OFFENSIVE_WAR_COOLDOWN", 10) * (preview_human(catalog, caller, catalog.player) ? 2 : 1);
			if(preview_add_months(catalog, rel->offensive_call_day, 12 * years) > int(catalog.today)) score -= 1000;
		}
		if(favors < int(std::llround(catalog.defines.get("NDiplomacy.CALL_TO_ARMS_COST", 10.0) * 1000.0))) score -= 1000;
	}
	return score;
}
// The two sides a war of attacker on defender would have (preview_declare_war, and the AI's feasibility coalition):
// each leader with its subjects whose type joins_overlords_wars, then the allies who accept the call, defender first.
// A coalition war (a casus belli with coalition = yes): the members of the coalition against the defender join the
// attacker with their subjects, and the attacker calls no allies (inferred: EU4's coalition war is the coalition's).
inline std::pair<std::vector<unsigned>, std::vector<unsigned>> preview_war_sides(preview_catalog const& catalog, unsigned attacker, unsigned defender,
		std::vector<std::vector<uint16_t>> const* owned_in = nullptr, bool coalition = false) {
	std::vector<std::vector<uint16_t>> owned_here;
	if(!owned_in && catalog.map_size.x > 0) owned_here = preview_owned_provinces(catalog);
	auto const& owned = owned_in ? *owned_in : owned_here;
	struct { std::vector<unsigned> attackers, defenders; } war{{attacker}, {defender}};
	const auto join_subjects = [&](std::vector<unsigned>& side, unsigned leader) {
		for(unsigned s = 1; s < catalog.countries.size(); ++s) {
			auto const& k = catalog.countries[s];
			if(k.overlord != leader || !k.owned || s == attacker || s == defender) continue;
			const auto joins = catalog.subject_joins_overlord_wars.find(k.subject_type);
			if(joins == catalog.subject_joins_overlord_wars.end() || !joins->second) continue;
			if(std::ranges::find(war.attackers, s) != war.attackers.end() || std::ranges::find(war.defenders, s) != war.defenders.end()) continue;
			side.push_back(s);
		}
	};
	join_subjects(war.attackers, attacker);
	join_subjects(war.defenders, defender);
	if(coalition)
		for(const auto m : catalog.countries[defender].coalition_members) {
			if(m == attacker || m >= catalog.countries.size() || !catalog.countries[m].owned) continue;
			if(std::ranges::find(war.attackers, m) != war.attackers.end() || std::ranges::find(war.defenders, m) != war.defenders.end()) continue;
			war.attackers.push_back(m);
			join_subjects(war.attackers, m);
		}
	const auto call_allies = [&](std::vector<unsigned>& side, std::vector<unsigned> const& other, unsigned leader, bool defensive) {
		const auto allies = catalog.countries[leader].allies;
		for(const auto ally : allies) {
			if(!ally || ally >= catalog.countries.size() || !catalog.countries[ally].owned) continue;
			if(std::ranges::find(war.attackers, ally) != war.attackers.end() || std::ranges::find(war.defenders, ally) != war.defenders.end()) continue;
			if(preview_call_to_arms_score(catalog, ally, leader, other, defensive, owned.empty() ? -1 : preview_call_enemy_distance(catalog, owned, ally, other)) > 0) side.push_back(ally);
		}
	};
	call_allies(war.defenders, war.attackers, defender, true);
	if(!coalition) call_allies(war.attackers, war.defenders, attacker, false);
	return {std::move(war.attackers), std::move(war.defenders)};
}
// The casus bellis attacker may declare with on defender, as preview_declare_war looks for them: the coalition's, then
// each common/cb_types type (file order) it holds and whose war goal is known.
inline std::vector<std::string> preview_declarable_casus_belli(preview_catalog const& catalog, unsigned attacker, unsigned defender) {
	std::vector<std::string> found;
	if(!attacker || !defender || attacker >= catalog.countries.size() || defender >= catalog.countries.size()) return found;
	const int year = int((catalog.start_days + catalog.today) / 365);
	if(auto coalition = preview_coalition_casus_belli(catalog, attacker, defender, year); !coalition.empty()) found.push_back(std::move(coalition));
	for(auto const& key : catalog.cb_order) {
		auto const& def = catalog.cb_types.at(key);
		if(def.war_goal.empty() || !catalog.wargoal_types.contains(def.war_goal)) continue;
		if(std::ranges::find(found, key) == found.end() && preview_has_casus_belli(catalog, attacker, defender, key, year) == true) found.push_back(key);
	}
	return found;
}
// A war begins between two countries (the declare-war button, declare_war_with_cb). Each side's subjects whose subject
// type has joins_overlords_wars (common/subject_types) join on its side: eu4.exe's call-to-arms score gives such a
// subject 1000 (FUN_140542b00, subject type flag +0x123), which the call accepts (score above 0). The price check against
// the subject's opinion of the overlord (FUN_140541e30, DIPLO_NOT_ENOUGH_OPINION_FOR_SUBJECT) is not modelled (Mercator
// keeps no opinion; noted in docs/UNATTENDED_REPORT_2026-12-09.md). Then each side's leader calls its allies, the defender
// first: an ally joins when preview_call_to_arms_score is above 0 (defensive for the defender's allies).
//
// The casus belli: `cb` when given (declare_war_with_cb), else the first type in common/cb_types order that the attacker
// holds against the defender (preview_has_casus_belli) and whose war_goal is known. EU4's player picks one in the
// declare war view and the AI its best; the file order stands in for both (an approximation). The war goal
// (common/wargoal_types, attacker side):
//  - its badboy_factor and peace_cost_factor, for the defender's provinces its allowed_provinces holds (evaluated at the
//    declaration in the province's scope, ROOT the attacker and FROM the defender; all of them without the block);
//  - a superiority goal ticks from the battle score; take_capital targets the defender's capital; the other province
//    goals the allowed province of most development (EU4's player chooses it; an approximation).
// Without a casus belli: fallback_wargoal (superiority) and the attacker loses STABHIT_FROM_NO_CB (2) stability
// (FUN_140507200; 1 under a condition not identified, not modelled). `without_cb`: the player picked No Casus Belli in
// the declare war dialog, so none is looked for.
inline void preview_declare_war(preview_catalog& catalog, unsigned attacker, unsigned defender, std::string cb = {}, bool without_cb = false) {
	if(!attacker || !defender || attacker == defender || attacker >= catalog.countries.size() || defender >= catalog.countries.size()) return;
	const int year = int((catalog.start_days + catalog.today) / 365);
	// A coalition member declares with its coalition's casus belli when it holds one (inferred: the AI's casus belli
	// choice is not traced; the coalition's brings the whole coalition in).
	if(cb.empty() && !without_cb) cb = preview_coalition_casus_belli(catalog, attacker, defender, year);
	if(cb.empty() && !without_cb)
		for(auto const& key : catalog.cb_order) {
			auto const& def = catalog.cb_types.at(key);
			if(def.war_goal.empty() || !catalog.wargoal_types.contains(def.war_goal)) continue;
			if(preview_has_casus_belli(catalog, attacker, defender, key, year) == true) { cb = key; break; }
		}
	catalog.wars.push_back({{attacker}, {defender}, catalog.countries[attacker].name + L" against " + catalog.countries[defender].name});
	auto& war = catalog.wars.back();
	const auto cb_def = catalog.cb_types.find(cb);
	std::tie(war.attackers, war.defenders) = preview_war_sides(catalog, attacker, defender, nullptr, cb_def != catalog.cb_types.end() && cb_def->second.coalition);
	war.start = catalog.today;
	preview_war_sync_participants(war);
	// The attacker's allies who answered its call pay CALL_TO_ARMS_COST of their favours with it and start the
	// OFFENSIVE_WAR_COOLDOWN (preview_call_to_arms_score).
	if(cb_def == catalog.cb_types.end() || !cb_def->second.coalition) {
		const auto allies = catalog.countries[attacker].allies;
		for(const auto ally : allies) {
			if(ally >= catalog.countries.size() || std::ranges::find(war.attackers, ally) == war.attackers.end()) continue;
			auto& rel = [&]() -> preview_country::favor_relation& {
				auto& rs = catalog.countries[ally].favor_relations;
				for(auto& r : rs) if(r.target == attacker) return r;
				return rs.emplace_back(preview_country::favor_relation{attacker, 0, 0, INT_MIN});
			}();
			rel.favors = std::max(0, rel.favors - int(std::llround(catalog.defines.get("NDiplomacy.CALL_TO_ARMS_COST", 10.0) * 1000.0)));
			rel.offensive_call_day = int(catalog.today);
		}
	}
	// MERCATOR_AI_CALL_DEBUG: each of the defender's allies who stays out, with the score's inputs; and each of the
	// attacker's, with its favours towards the attacker and whether the offensive-call cooldown runs.
	if(static const bool call_debug = std::getenv("MERCATOR_AI_CALL_DEBUG") != nullptr; call_debug) {
		for(const auto ally : catalog.countries[attacker].allies) {
			if(ally >= catalog.countries.size() || std::ranges::find(war.attackers, ally) != war.attackers.end()) continue;
			auto const& k = catalog.countries[ally];
			const auto rel = std::ranges::find_if(k.favor_relations, [&](auto const& r) { return r.target == attacker; });
			std::fprintf(stderr, "offensive call refused %s for %s score %d favors %.3f last-call-day %d day %d\n", k.tag.c_str(), catalog.countries[attacker].tag.c_str(),
				preview_call_to_arms_score(catalog, ally, attacker, war.defenders, false), rel == k.favor_relations.end() ? 0.0 : rel->favors / 1000.0,
				rel == k.favor_relations.end() ? -1 : rel->offensive_call_day, int(catalog.today));
		}
		const auto owned = preview_owned_provinces(catalog);
		for(const auto ally : catalog.countries[defender].allies) {
			if(ally >= catalog.countries.size() || std::ranges::find(war.defenders, ally) != war.defenders.end() || std::ranges::find(war.attackers, ally) != war.attackers.end()) continue;
			auto const& k = catalog.countries[ally];
			const int dist = catalog.map_size.x > 0 ? preview_call_enemy_distance(catalog, owned, ally, war.attackers) : -1;
			bool allied_enemy = false;
			for(const auto e : war.attackers) allied_enemy = allied_enemy || std::ranges::find(k.allies, e) != k.allies.end();
			int regiments = 0;
			for(auto const& army : catalog.armies) if(army.owner == ally && !army.navy) regiments += int(army.units.size());
			std::fprintf(stderr, "call refused %s for %s against %s score %d distance %d allied-enemy %d trust %d regiments %d limit %.1f manpower %.1f/%.1f exhaustion %.1f in-war %d day %d\n",
				k.tag.c_str(), catalog.countries[defender].tag.c_str(), catalog.countries[attacker].tag.c_str(),
				preview_call_to_arms_score(catalog, ally, defender, war.attackers, true, dist), dist, int(allied_enemy), int(preview_start_trust(catalog, ally, defender)),
				regiments, k.economy.land_force_limit, k.military.manpower, k.economy.max_manpower, k.war_exhaustion, int(std::ranges::count_if(catalog.wars, [&](auto const& w) { return std::ranges::find(w.attackers, ally) != w.attackers.end() || std::ranges::find(w.defenders, ally) != w.defenders.end(); })), int(catalog.today));
		}
	}
	if(std::FILE* log = preview_war_log())
		std::fprintf(log, "war %d %s %s %zu %zu %s allies %zu %zu\n", int((catalog.start_days + catalog.today) / 365), catalog.countries[attacker].tag.c_str(),
			catalog.countries[defender].tag.c_str(), war.attackers.size(), war.defenders.size(), cb.empty() ? "none" : cb.c_str(),
			catalog.countries[attacker].allies.size(), catalog.countries[defender].allies.size());
	const auto def = catalog.cb_types.find(cb);
	const auto goal = def == catalog.cb_types.end() ? catalog.wargoal_types.end() : catalog.wargoal_types.find(def->second.war_goal);
	if(goal == catalog.wargoal_types.end()) {
		war.superiority = true;
		war.war_goal = "fallback_wargoal";
		if(cb.empty()) preview_stab_reason = "no_cb";
		if(cb.empty()) preview_set_stability(catalog, attacker, std::clamp(catalog.countries[attacker].stability - 2.0, -3.0, 3.0));
		const auto fallback = catalog.wargoal_types.find("fallback_wargoal");
		if(fallback != catalog.wargoal_types.end()) war.goal_peace_cost = fallback->second.peace_cost_factor;
		return;
	}
	auto const& g = goal->second;
	war.casus_belli = cb;
	war.war_goal = def->second.war_goal;
	war.goal_badboy = g.badboy_factor;
	war.goal_peace_cost = g.peace_cost_factor;
	war.goal_prestige = g.prestige_factor;
	war.superiority = g.type == "superiority"sv;
	if(g.demand_provinces)
		for(const size_t p : preview_provinces_of(catalog.owners, defender, catalog.province_profiles.size())) {
			bool allowed = true;
			if(g.allowed_provinces && g.document < catalog.event_documents.size())
				allowed = preview_eval_trigger(*catalog.event_documents[g.document], g.allowed_provinces,
					{&catalog, defender, year, uint16_t(p), attacker, defender}) == true;
			if(allowed) war.goal_provinces.push_back(uint16_t(p));
		}
	if(war.superiority) return;
	uint16_t target = 0;
	if(g.type == "take_capital"sv) target = catalog.countries[defender].capital;
	else {
		double best = -1;
		for(const auto p : war.goal_provinces) {
			auto const& d = catalog.province_profiles[p].development;
			if(d[0] + d[1] + d[2] > best) { best = d[0] + d[1] + d[2]; target = p; }
		}
	}
	if(target && target < catalog.province_profiles.size()) war.goal_province = catalog.province_profiles[target].original_id;
	else war.superiority = true; // no province to target: ticks like a superiority goal
}
// A country becomes `overlord`'s subject of `type` during play: the overlord's subject list (with the type's title and
// sprite, as the import fills them) and the type's static modifiers on the subject.
inline void preview_make_subject(preview_catalog& catalog, unsigned overlord, unsigned subject, std::string const& type) {
	auto& s = catalog.countries[subject];
	auto& o = catalog.countries[overlord];
	s.overlord = overlord;
	s.subject_type = type;
	s.subject_since = catalog.start_days + int(catalog.today);
	const auto info = catalog.subject_types.find(type);
	o.subjects.emplace_back(subject, info == catalog.subject_types.end() ? preview_script_text(type) : info->second.title);
	o.subject_sprites.push_back(info == catalog.subject_types.end() ? std::string{} : info->second.sprite);
	if(info != catalog.subject_types.end())
		for(auto const& [key, value] : info->second.modifiers) s.start_modifiers[key] += value;
}
inline std::wstring preview_event_text(preview_catalog const& catalog, std::string const& key, unsigned country);
inline void preview_complete_mission(preview_catalog& catalog, unsigned country, size_t index, preview_day today, int year);
inline void preview_set_government_rank(preview_catalog& catalog, preview_country& c, unsigned rank);
// Nation formation (change_tag = TAG, the form-nation decisions): the country takes the tag's identity while keeping its
// slot (provinces, armies, the player's seat): tag, name, adjective, flag, colour, national ideas (the old traditions,
// unlocked ideas and ambition come off its modifiers, the new ones go on, as many ideas unlocked as before), monarch,
// army, fleet and leader names, historical idea groups and the tag's province name set. The tag's dormant slot takes the
// old identity, so the old tag can be formed or released later. Refused when the tag is unknown or exists.
inline bool preview_change_tag(preview_catalog& catalog, unsigned country, std::string_view requested) {
	std::string tag(requested);
	std::erase(tag, '"');
	const auto found = catalog.tag_index.find(tag);
	if(!country || country >= catalog.countries.size() || found == catalog.tag_index.end()) return false;
	const unsigned target = found->second;
	if(target == country || target >= catalog.countries.size() || catalog.countries[target].owned) return false;
	auto& c = catalog.countries[country];
	auto& d = catalog.countries[target];
	const auto national = [&](double sign) {
		const auto add = [&](std::vector<std::pair<std::string, double>> const& list) {
			for(auto const& [key, value] : list) { c.start_modifiers[key] += sign * value; preview_adjust_envoys(c, key, sign * value); }
		};
		add(c.national_traditions);
		for(size_t i = 0; i < c.national_ideas_unlocked && i < c.national_idea_modifiers.size(); ++i) add(c.national_idea_modifiers[i]);
		if(!c.national_idea_modifiers.empty() && c.national_ideas_unlocked >= c.national_idea_modifiers.size()) add(c.national_ambition);
	};
	national(-1.0);
	std::swap(c.tag, d.tag);
	std::swap(c.label, d.label);
	std::swap(c.name, d.name);
	std::swap(c.adjective, d.adjective);
	std::swap(c.default_name, d.default_name);
	std::swap(c.flag, d.flag);
	std::swap(c.color, d.color);
	std::swap(c.national_ideas, d.national_ideas);
	std::swap(c.national_ideas_key, d.national_ideas_key); // the script key goes with the group (Harbor #566)
	std::swap(c.traditions, d.traditions);
	std::swap(c.ambition, d.ambition);
	std::swap(c.idea_summary_pictures, d.idea_summary_pictures);
	std::swap(c.idea_summary_values, d.idea_summary_values);
	std::swap(c.ideas, d.ideas);
	std::swap(c.national_idea_modifiers, d.national_idea_modifiers);
	std::swap(c.national_ambition, d.national_ambition);
	std::swap(c.national_traditions, d.national_traditions);
	std::swap(c.monarch_names, d.monarch_names);
	std::swap(c.army_names, d.army_names);
	std::swap(c.fleet_names, d.fleet_names);
	std::swap(c.leader_names, d.leader_names);
	std::swap(c.historical_idea_groups, d.historical_idea_groups);
	std::swap(c.province_name_sets[0], d.province_name_sets[0]);
	c.national_ideas_unlocked = std::min<unsigned>(c.national_ideas_unlocked, unsigned(c.national_idea_modifiers.size()));
	national(1.0);
	catalog.tag_index[c.tag] = country;
	catalog.tag_index[d.tag] = target;
	c.formed_from = target;
	return true;
}
// The dynasty ruling a country (FUN_14030fa50): the ruler's when there is a ruler who is not a regent, else the heir's.
inline std::wstring const& preview_ruling_dynasty(preview_country const& c) {
	return !c.ruler.empty() && !c.regency ? c.ruler_dynasty : c.heir_dynasty;
}
// Whether a country can take part in personal unions (FUN_14036e4a0): its religion group has
// can_form_personal_unions and its government is not a republic (accessor FUN_1407ac230, offset 0x98).
inline bool preview_can_form_unions(preview_catalog const& catalog, preview_country const& c) {
	const auto group = catalog.personal_union_groups.find(catalog.religion_group_of(c.religion_key));
	return group != catalog.personal_union_groups.end() && group->second && !c.gov_republic;
}
// Inheritance by personal union when a monarch dies without an heir (FUN_14031c890, the branch after the heir checks).
// - The country must be able to form unions, not be a union junior and not be a union senior.
// - The game goes on when FUN_140318740, a value 0..99 hashed from the year and the monarch, heir and tag ids, is 75 or
//   more, or when some country holds a claim on the throne (relation bit 0x46 & 1, not modelled). The hash cannot be
//   reproduced here, so a uniform roll stands in for it: a 25% chance.
// - The claimant (FUN_14031a040) is another monarchy, not a union junior (+0x18f0), with a ruling dynasty and either
//   a royal marriage with the country or the country's ruling dynasty, of the highest prestige (+1000000 with a claim on
//   the throne). It must be able to form unions too. (FUN_14031a040 also skips countries in a relation list at +0x50
//   that is not identified.)
// - It becomes the senior of a personal union (FUN_1404e5630 with the "personal_union" subject type), and the junior
//   takes its ruler, heir and consort.
// Not ported: the war of succession instead of a union (FUN_140317b30, for a hash of 75-79 when the claimant is at least
// twice as large by a measure at +0x1344) and the claimant list (FUN_140319c50) of countries with claims.
inline bool preview_inherit_union(preview_catalog& catalog, unsigned country, std::mt19937& dice) {
	auto& c = catalog.countries[country];
	if(!c.gov_monarchy || c.gov_term_election || !preview_can_form_unions(catalog, c)) return false;
	if(c.subject_type == "personal_union"sv) return false;
	for(auto const& k : catalog.countries) if(k.owned && k.overlord == country && k.subject_type == "personal_union"sv) return false;
	if(int(dice() >> 1) % 100 < 75) return false;
	unsigned best = 0;
	double best_score = -1e18;
	auto const& dynasty = preview_ruling_dynasty(c);
	for(unsigned x = 1; x < catalog.countries.size(); ++x) {
		auto const& k = catalog.countries[x];
		if(x == country || !k.owned || !k.gov_known || !k.gov_monarchy || k.subject_type == "personal_union"sv) continue;
		auto const& their = preview_ruling_dynasty(k);
		if(their.empty()) continue;
		const bool married = std::ranges::find(c.royal_marriages, x) != c.royal_marriages.end();
		if(!married && their != dynasty) continue;
		if(k.prestige > best_score) { best_score = k.prestige; best = x; }
	}
	if(!best || !preview_can_form_unions(catalog, catalog.countries[best])) return false;
	preview_make_subject(catalog, best, country, "personal_union");
	preview_copy_ruler(catalog.countries[best], c);
	return true;
}
// The ruler dies (kill_ruler, a natural death; FUN_14031c890 after the roll). The ruler's modifiers, personalities
// and flags go, and the consort. Stability drops by MONARCH_DEATH_STABILITY_PENALTY (1) (FUN_14031db30) unless
// no_stability_loss_on_monarch_death or a religious government (+ MONARCH_DEATH_LEADER_STABILITY_PENALTY for a
// ruler who led an army, not modelled). Then:
// - an heir of age (AGE_OF_ADULTHOOD 15, FUN_14030b0b0) is crowned;
// - an under-age heir stays heir, crowned when of age (FUN_14030b0b0 false). With a consort, the consort rules as
//   regent (FUN_14030bff0: CreateNewMonarch with the consort as a regent; the consort's dynasty is not a dynasty
//   change while the heir's dynasty is the old ruler's, and karma moves KARMA_RESTORE_ON_RULER_DEATH towards 0).
//   The legitimacy the game then sets from the consort (FUN_140362c50 with the consort's value at vtable 0x98) is not
//   identified and is left as it was. Without a consort, a regency council (FUN_140324ed0);
// - with no heir, a monarchy with a harem waits for the harem (not ported, a regency here); otherwise a new monarch.
// Not ported: personal unions, elections (a new ruler stands in) and the on_monarch_death on_action.
inline void preview_kill_ruler(preview_catalog& catalog, unsigned country, std::mt19937* dice) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	for(auto const& m : c.ruler_modifiers) preview_remove_country_modifier(catalog, country, m);
	c.ruler_modifiers.clear();
	c.ruler_personalities.clear();
	c.personalities_rolled = false;
	c.ruler_flags.clear(); c.ruler_flag_days.clear(); c.ruler_leader = false;
	preview_monarch_leader_gone(catalog, country, false);
	const bool had_consort = c.has_consort;
	c.has_consort = false;
	c.consort_personalities.clear();
	if(preview_country_modifier(c, "no_stability_loss_on_monarch_death") <= 0 && !c.gov_religion && !c.regency)
		{ preview_stab_reason = "death"; preview_set_stability(catalog, country, std::clamp(c.stability - 1.0, -3.0, 3.0)); }
	const auto years = [&](int day) {
		const auto year = [&](int d) { const int days = catalog.start_days + d; return days >= 0 ? days / 365 : -((-days + 364) / 365); };
		return year(int(catalog.today)) - year(day);
	};
	if(!c.heir.empty() && (c.heir_birth == INT_MIN || years(c.heir_birth) >= 15)) {
		preview_crown_heir(catalog, country, dice);
	} else if(!c.heir.empty() && had_consort) {
		c.ruler = c.consort_name;
		c.ruler_dynasty = c.consort_dynasty;
		c.ruler_skills = c.consort_skills;
		c.ruler_birth = c.consort_birth;
		c.ruler_age = c.consort_birth == INT_MIN ? 0 : years(c.consort_birth);
		c.ruler_female = c.consort_female;
		c.ruler_inauguration = int(catalog.today);
		c.regency = true;
		c.consort_regent = true;
		c.consort_name.clear();
		c.consort_dynasty.clear();
		c.consort_birth = INT_MIN;
		preview_fire_succession(catalog, country, dice);
	} else if(!c.heir.empty()) {
		c.ruler.clear();
		c.regency = true; // a regency council until the heir is of age; its skills are not modelled (0)
		preview_fire_succession(catalog, country, dice);
	} else if(dice && preview_inherit_union(catalog, country, *dice)) {
		// the country is now the junior of a personal union with the claimant's ruler
	} else if(c.gov_harem || !dice) {
		c.ruler.clear();
		c.regency = true;
	} else {
		preview_new_monarch(catalog, country, *dice);
	}
}
// Natural death and heir birth, daily rolls (country.cpp):
// - Ruler (FUN_14031c890): MONARCH_DEATH (4) x an age factor (to 40: 1; 41-50: 2; 51-60: 4; 61-70: 10; 71-80: 50; 81-90:
//   300; older: 1000) x max(MONARCH_DEATH_MIN_CHANCE_MODIFIER 0.1, 1 - monarch_lifespan), out of 182500 a day.
// - Heir (FUN_140308420): HEIR_DEATH (1) x the same factors from 20 (under 20: 0), out of 91250 a day.
// - Heir birth (FUN_140308570), for a monarchy with heirs and no heir: BASE_HEIR_BIRTH (120) / a fertility divisor by
//   the ruler's age and sex x (1 + heir_chance), out of 182500 a day; heir_chance 1 or more makes it certain. The
//   divisors (MALE/FEMALE_FERTILITY_*: male under 30 / 40 / 50: 2 / 4 / 10, female under 20 / 30 / 40: 2 / 4 / 1000,
//   older: none) follow the define names; the decompiled comparisons do not read cleanly. The new heir: a name from
//   the country's monarch names, generated skills, the ruler's dynasty, born today; its claim (not found in
//   FUN_14030d200) is taken as the ruler's legitimacy, at most NEW_HEIR_CLAIM_MAX (75).
inline double preview_age_death_factor(int age) {
	return age > 90 ? 1000.0 : age > 80 ? 300.0 : age > 70 ? 50.0 : age > 60 ? 10.0 : age > 50 ? 4.0 : age > 40 ? 2.0 : 1.0;
}
inline void preview_life_and_death_day(preview_catalog& catalog, std::mt19937& dice) {
	const auto age_of = [&](int birth) { return birth == INT_MIN ? -1 : (int(catalog.today) - birth) / 365; };
	std::uniform_real_distribution<double> roll(0.0, 1.0);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned) continue;
		if(!c.ruler.empty() && !c.regency && c.ruler_birth != INT_MIN) {
			const double chance = catalog.defines.get("NCountry.MONARCH_DEATH", 4.0) * preview_age_death_factor(age_of(c.ruler_birth)) *
				std::max(catalog.defines.get("NCountry.MONARCH_DEATH_MIN_CHANCE_MODIFIER", 0.1), 1.0 - preview_country_modifier(c, "monarch_lifespan")) / 182500.0;
			if(roll(dice) < chance && !catalog.replay_deaths) { preview_kill_ruler(catalog, id, &dice); continue; } // a replayed run draws but ignores it
		}
		if(!c.heir.empty() && c.heir_birth != INT_MIN) {
			const int age = age_of(c.heir_birth);
			if(age >= 20 && roll(dice) < preview_age_death_factor(age) / 91250.0) { c.heir.clear(); c.heir_birth = INT_MIN; c.heir_claim = 0; c.heir_personalities.clear(); continue; }
		}
		if(c.gov_heir && c.heir.empty() && !c.regency && !c.ruler.empty() && c.ruler_birth != INT_MIN) {
			const int age = age_of(c.ruler_birth);
			const double divisor = c.ruler_female ? (age < 20 ? 2.0 : age < 30 ? 4.0 : age < 40 ? 1000.0 : 0.0) :
				(age < 30 ? 2.0 : age < 40 ? 4.0 : age < 50 ? 10.0 : 0.0);
			const double heir_chance = preview_country_modifier(c, "heir_chance");
			if(divisor <= 0 && heir_chance < 1.0) continue;
			const bool born = heir_chance >= 1.0 || roll(dice) < catalog.defines.get("NCountry.BASE_HEIR_BIRTH", 120.0) / divisor * (1.0 + heir_chance) / 182500.0;
			if(!born) continue;
			std::wstring name;
			bool female = false;
			if(!preview_draw_monarch_name(c, dice, false, name, female)) continue;
			c.heir = name;
			c.heir_female = female;
			c.heir_culture_key.clear();
			c.heir_religion_key.clear();
			c.heir_dynasty = c.ruler_dynasty;
			c.heir_skills = preview_generate_skills(catalog, c, dice);
			c.heir_birth = int(catalog.today);
			c.heir_age = 0;
			c.heir_claim = std::clamp(c.legitimacy, 0.0, 75.0);
		}
	}
}
// The advisor pool fills up monthly (advisorpool.cpp FUN_1401b69a0; the new advisor FUN_1401adfb0): for each category
// (adm, dip, mil), while the pool and the hired seat hold fewer than advisor_pool (modifier 0x74, base_values 3), a new
// advisor appears:
// - its type: among the category's types, the highest of a weight x a random 1..2, the weight divided by 10 for a type
//   already in the pool or hired; the weight is the type's `chance` (factor x each modifier's factor whose conditions
//   hold, with the capital as the province scope; an undecided condition does not hold);
// - its skill: 1, 2 or 3 from a country value (+0x770, not identified) and the skills already present; taken as 1;
// - its date: today, half the time 1 to 10 years earlier (so its death roll may start sooner);
// - female: (FEMALE_ADVISOR_CHANCE 2 + 100 x female_advisor_chance) % with Women in History (flag 0x14233ff68);
// - its culture and religion: a province of the country (the preview takes the capital); a name from the country's
//   monarch names.
inline void preview_fill_advisor_pools(preview_catalog& catalog, int today, std::mt19937& dice) {
	const bool women = std::ranges::find(catalog.active_dlcs, std::string("Women in History")) != catalog.active_dlcs.end();
	std::uniform_real_distribution<double> unit(0.0, 1.0);
	// Comparison mode: the rolls file's advisors join their pools on their dates, in place of the roll below.
	for(auto& r : catalog.rolled_advisors) {
		if(r.added || r.appear > today || r.country >= catalog.countries.size()) continue;
		r.added = true;
		auto& c = catalog.countries[r.country];
		auto a = r.a;
		if(c.capital < catalog.province_profiles.size()) {
			auto const& home = catalog.province_profiles[c.capital];
			a.culture = home.culture_key;
			a.religion = c.religion_key.empty() ? home.religion_key : c.religion_key;
		}
		c.advisor_pool.push_back(std::move(a));
	}
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || c.capital >= catalog.province_profiles.size() || c.pool_from_rolls) continue;
		const int target = int(std::floor(preview_country_modifier(c, "advisor_pool") + 1e-9));
		for(unsigned category = 0; category < 3; ++category) {
			const auto present = [&] {
				int n = int(std::ranges::count_if(c.advisor_pool, [&](auto const& a) { return a.category == category; }));
				if(c.advisors[category]) ++n;
				return n;
			};
			for(int guard = 0; present() < target && guard < 10; ++guard) {
				std::string best;
				double best_weight = -1;
				for(auto const& t : catalog.advisor_types) {
					if(t.category != category) continue;
					double chance = 1.0;
					if(t.chance && t.document < catalog.event_documents.size()) {
						auto const& doc = *catalog.event_documents[t.document];
						const preview_trigger_scope scope{&catalog, id, (catalog.start_days + today) / 365, c.capital, id};
						for(auto part = doc.nodes[t.chance].first_child; part; part = doc.nodes[part].next_sibling) {
							auto const& n = doc.nodes[part];
							if(!n.block && n.key == "factor"sv) chance *= std::atof(n.value.c_str());
							else if(n.block && n.key == "modifier"sv && preview_eval_trigger(doc, part, scope) == true)
								for(auto f = n.first_child; f; f = doc.nodes[f].next_sibling)
									if(doc.nodes[f].key == "factor"sv) chance *= std::atof(doc.nodes[f].value.c_str());
						}
					}
					if(chance <= 0) continue;
					double weight = chance * (1.0 + unit(dice));
					const bool taken = std::ranges::any_of(c.advisor_pool, [&](auto const& a) { return a.type == t.key; }) ||
						(c.advisors[category] && c.advisors[category]->type == t.key);
					if(taken) weight /= 10.0;
					if(weight > best_weight) { best_weight = weight; best = t.key; }
				}
				if(best.empty()) break;
				preview_country::advisor a;
				a.type = best;
				a.category = category;
				a.skill = 1;
				a.since = today - (unit(dice) < .5 ? 365 * (1 + int(unit(dice) * 10.0)) : 0);
				a.female = women && unit(dice) < (2.0 + 100.0 * preview_country_modifier(c, "female_advisor_chance")) / 100.0;
				auto const& home = catalog.province_profiles[c.capital];
				a.culture = home.culture_key;
				a.religion = c.religion_key.empty() ? home.religion_key : c.religion_key;
				bool female = false;
				std::wstring name;
				a.name = preview_draw_monarch_name(c, dice, !a.female, name, female) ? name : std::wstring(L"-");
				c.advisor_pool.push_back(std::move(a));
			}
		}
	}
}
// Accepted cultures: promoting and demoting (the government view's promote_button / demote_button).
//  - Promote (check FUN_1402fae60): not the primary culture (+0x1228) nor already accepted (FUN_1402fc3e0); the
//    culture's development in the country's provinces that are in a state (+0x2e0) at least
//    NCountry.CULTURE_MIN_DEVELOPMENT_TO_PROMOTE (ADD_ACC_CULTURE_TOO_WEAK); the accepted cultures (+0x1240) below the
//    slots (FUN_1402faaf0: num_accepted_cultures; ADD_ACC_CULTURE_TOO_MANY); diplomatic power (+0x264) for the cost
//    (FUN_1409526d0 type 0x21: PS_ADD_ACCEPTED_CULTURE x (1 + promote_culture_cost, modifier 0x138), finished with
//    all_power_cost; ADD_ACCEPTED_CULTURE_NO_POINTS). The effect (dispatcher FUN_14094fcb0 case 0x21) adds the culture
//    (FUN_1402fc110).
//  - Demote (check FUN_1402fb700): an accepted culture other than the primary; the cost (type 0x22:
//    PS_REMOVE_ACCEPTED_CULTURE x (1 + promote_culture_cost)) in diplomatic power (REM_ACCEPTED_CULTURE_NO_POINTS). The
//    effect (case 0x22) removes it (FUN_1402fc270) and gives each of the country's provinces of that culture the static
//    modifier accepted_culture_demoted for PS_REMOVE_ACCEPTED_CULTURE_UNREST_DURATION x 360 days (FUN_1409f9de0).
// The add_accepted_culture / remove_accepted_culture effects change the list without cost or unrest.
// Approximated: an empire's whole culture group is accepted at the start (eu4_preview_import.hpp) and is counted
// against the slots here; EU4 may keep those apart.
inline double preview_culture_change_cost(preview_catalog const& catalog, preview_country const& c, bool promote) {
	return std::floor(catalog.defines.get(promote ? "NCountry.PS_ADD_ACCEPTED_CULTURE" : "NCountry.PS_REMOVE_ACCEPTED_CULTURE", promote ? 100.0 : 10.0) *
		(1.0 + preview_country_modifier(c, "promote_culture_cost")) * std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
inline int64_t preview_culture_state_development(preview_catalog const& catalog, unsigned country, std::string_view culture) {
	int64_t total = 0;
	for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q) {
		auto const& profile = catalog.province_profiles[q];
		if(catalog.owners[q] != country || profile.kind != preview_province_kind::land || profile.culture_key != culture) continue;
		if(!catalog.states.contains(profile.area_key + "|" + std::to_string(country))) continue;
		total += profile.development[0] + profile.development[1] + profile.development[2];
	}
	return total;
}
inline bool preview_culture_accepted(preview_country const& c, std::string_view culture) {
	return culture == c.culture_key || std::ranges::find(c.accepted_culture_keys, culture) != c.accepted_culture_keys.end();
}
inline std::string_view preview_promote_culture_refusal(preview_catalog const& catalog, unsigned country, std::string_view culture) {
	if(!country || country >= catalog.countries.size() || culture.empty()) return "NO_COUNTRY";
	auto const& c = catalog.countries[country];
	if(preview_culture_accepted(c, culture)) return "NO_COUNTRY";
	if(preview_culture_state_development(catalog, country, culture) < int64_t(catalog.defines.get("NCountry.CULTURE_MIN_DEVELOPMENT_TO_PROMOTE", 20.0))) return "ADD_ACC_CULTURE_TOO_WEAK";
	if(double(c.accepted_culture_keys.size()) >= std::floor(preview_country_modifier(c, "num_accepted_cultures") + 1e-9)) return "ADD_ACC_CULTURE_TOO_MANY";
	if(std::floor(c.military.power[1]) < preview_culture_change_cost(catalog, c, true)) return "ADD_ACCEPTED_CULTURE_NO_POINTS";
	return {};
}
inline std::string_view preview_demote_culture_refusal(preview_catalog const& catalog, unsigned country, std::string_view culture) {
	if(!country || country >= catalog.countries.size() || culture.empty()) return "NO_COUNTRY";
	auto const& c = catalog.countries[country];
	if(culture == c.culture_key || std::ranges::find(c.accepted_culture_keys, culture) == c.accepted_culture_keys.end()) return "NO_COUNTRY";
	if(std::floor(c.military.power[1]) < preview_culture_change_cost(catalog, c, false)) return "REM_ACCEPTED_CULTURE_NO_POINTS";
	return {};
}
// Adds or removes an accepted culture, and moves its row between the government view's lists.
inline void preview_set_culture_accepted(preview_catalog& catalog, unsigned country, std::string const& culture, bool accepted) {
	auto& c = catalog.countries[country];
	auto& keys = c.accepted_culture_keys;
	if(accepted == (std::ranges::find(keys, culture) != keys.end()) || culture == c.culture_key) return;
	if(accepted) keys.push_back(culture);
	else std::erase(keys, culture);
	auto& from = accepted ? c.other_cultures : c.accepted_cultures;
	auto& to = accepted ? c.accepted_cultures : c.other_cultures;
	if(const auto row = std::ranges::find(from, culture, &preview_country::culture_share::key); row != from.end()) {
		to.push_back(*row);
		from.erase(row);
	} else if(accepted) {
		const auto label = catalog.culture_labels.find(culture);
		to.push_back({label != catalog.culture_labels.end() ? label->second : simple_fs::utf8_to_native(culture), 0, 0, culture});
	}
}
// Changing the primary culture (the government view's select button; check FUN_1402fa1f0):
//  - not the primary already; accepted or of the primary culture's group (SET_PRIMARY_CULTURE_WRONG_TYPE);
//  - at least half (the exe's literal 500 thousandths) of the development of the country's state provinces
//    (FUN_1402fcfa0: provinces with a state, +0x2e0) is of that culture (SET_PRIMARY_CULTURE_TOO_WEAK, $NEED$ 50);
//  - diplomatic power for the cost (FUN_1409526d0 type 0x20: NCountry.PS_SET_PRIMARY_CULTURE, no modifier term,
//    finished with all_power_cost; SET_PRIMARY_CULTURE_NO_POINTS).
// The effect (FUN_14094fcb0 case 0x20): FUN_1402fbf00 sets the primary culture and takes it off the accepted list,
// then the old primary is accepted (FUN_1402fc110) unless it already is (FUN_1402fc440).
// Not ported: CHANGE_CULTURE_CANNOT_GOV_REFORMS (a government mechanic's culture setting, not identified).
inline int preview_culture_state_share(preview_catalog const& catalog, unsigned country, std::string_view culture) {
	int64_t total = 0, own = 0;
	for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q) {
		auto const& profile = catalog.province_profiles[q];
		if(catalog.owners[q] != country || profile.kind != preview_province_kind::land) continue;
		if(!catalog.states.contains(profile.area_key + "|" + std::to_string(country))) continue;
		const int64_t d = profile.development[0] + profile.development[1] + profile.development[2];
		total += d;
		if(profile.culture_key == culture) own += d;
	}
	return total ? int(own * 1000 / total) : 0;
}
inline double preview_primary_culture_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_SET_PRIMARY_CULTURE", 100.0) * std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
inline std::string_view preview_primary_culture_refusal(preview_catalog const& catalog, unsigned country, std::string const& culture) {
	if(!country || country >= catalog.countries.size() || culture.empty()) return "NO_COUNTRY";
	auto const& c = catalog.countries[country];
	if(culture == c.culture_key) return "NO_COUNTRY";
	if(std::ranges::find(c.accepted_culture_keys, culture) == c.accepted_culture_keys.end() && catalog.culture_group_of(culture) != catalog.culture_group_of(c.culture_key))
		return "SET_PRIMARY_CULTURE_WRONG_TYPE";
	if(preview_culture_state_share(catalog, country, culture) < 500) return "SET_PRIMARY_CULTURE_TOO_WEAK";
	if(std::floor(c.military.power[1]) < preview_primary_culture_cost(catalog, c)) return "SET_PRIMARY_CULTURE_NO_POINTS";
	return {};
}
// The primary culture change's state updates without its cost or checks (the command below, and Harbor #284's save
// restore binder): the culture and its group with their labels, the old primary accepted, and the government view's rows
// with the new primary first among the accepted.
inline void preview_apply_primary_culture(preview_catalog& catalog, unsigned country, std::string const& culture) {
	if(!country || country >= catalog.countries.size() || culture.empty()) return;
	auto& c = catalog.countries[country];
	if(culture == c.culture_key) return;
	const std::string old = c.culture_key;
	std::erase(c.accepted_culture_keys, culture);
	c.culture_key = culture;
	c.culture_group_key = catalog.culture_group_of(culture);
	if(std::ranges::find(c.accepted_culture_keys, old) == c.accepted_culture_keys.end()) c.accepted_culture_keys.push_back(old);
	const auto label = [&](std::string const& key) {
		const auto f = catalog.culture_labels.find(key);
		return f != catalog.culture_labels.end() ? f->second : simple_fs::utf8_to_native(key);
	};
	c.culture = label(culture);
	c.culture_group = label(c.culture_group_key);
	// The government view's rows: the new primary first among the accepted, the old one after it.
	preview_country::culture_share row{c.culture, 0, 0, culture};
	if(const auto at = std::ranges::find(c.accepted_cultures, culture, &preview_country::culture_share::key); at != c.accepted_cultures.end()) {
		row = *at;
		c.accepted_cultures.erase(at);
	} else if(const auto other = std::ranges::find(c.other_cultures, culture, &preview_country::culture_share::key); other != c.other_cultures.end()) {
		row = *other;
		c.other_cultures.erase(other);
	}
	c.accepted_cultures.insert(c.accepted_cultures.begin(), row);
}
inline bool preview_set_primary_culture(preview_catalog& catalog, unsigned country, std::string const& culture) {
	if(!preview_primary_culture_refusal(catalog, country, culture).empty()) return false;
	auto& c = catalog.countries[country];
	c.military.power[1] -= preview_primary_culture_cost(catalog, c);
	preview_apply_primary_culture(catalog, country, culture);
	return true;
}
inline bool preview_promote_culture(preview_catalog& catalog, unsigned country, std::string const& culture) {
	if(!preview_promote_culture_refusal(catalog, country, culture).empty()) return false;
	auto& c = catalog.countries[country];
	c.military.power[1] -= preview_culture_change_cost(catalog, c, true);
	preview_set_culture_accepted(catalog, country, culture, true);
	return true;
}
inline bool preview_demote_culture(preview_catalog& catalog, unsigned country, std::string const& culture) {
	if(!preview_demote_culture_refusal(catalog, country, culture).empty()) return false;
	auto& c = catalog.countries[country];
	c.military.power[1] -= preview_culture_change_cost(catalog, c, false);
	preview_set_culture_accepted(catalog, country, culture, false);
	const auto modifier = catalog.named_modifiers.find("accepted_culture_demoted");
	if(modifier == catalog.named_modifiers.end()) return true;
	const preview_day until = preview_day(int(catalog.today) + int(catalog.defines.get("NCountry.PS_REMOVE_ACCEPTED_CULTURE_UNREST_DURATION", 5.0)) * 360);
	for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q) {
		auto& profile = catalog.province_profiles[q];
		if(catalog.owners[q] != country || profile.culture_key != culture) continue;
		if(const auto held = std::ranges::find(profile.event_modifiers, std::string("accepted_culture_demoted"), &preview_province_profile::timed_modifier::name); held != profile.event_modifiers.end())
			held->until = until;
		else {
			profile.event_modifiers.push_back({"accepted_culture_demoted", until});
			preview_apply_province_modifiers(catalog, uint16_t(q), modifier->second, 1.0);
		}
	}
	return true;
}
inline void preview_run_effects(mercator::eu4::script::Document const& doc, uint32_t block, preview_effect_context& ctx);
// Sets a project's tier (FUN_1407d2cf0): when it rises, the new tier's on_upgraded runs in the province, the owner in
// scope. The modifiers follow on the next preview_great_project_modifiers pass.
inline void preview_set_great_project_tier(preview_catalog& catalog, uint16_t p, std::string_view key, int tier) {
	if(p >= catalog.province_profiles.size() || tier < 0 || tier > 3) return;
	auto& projects = catalog.province_profiles[p].great_projects;
	const auto at = std::ranges::find(projects, key, &std::pair<std::string, int>::first);
	if(at == projects.end() || at->second == tier) return;
	const int before = at->second;
	at->second = tier;
	if(tier <= before) return;
	const auto def = catalog.great_project_defs.find(std::string(key));
	if(def == catalog.great_project_defs.end()) return;
	const uint32_t block = def->second.on_upgraded[size_t(tier)];
	if(!block || def->second.document >= catalog.event_documents.size()) return;
	preview_effect_context ctx;
	ctx.catalog = &catalog;
	ctx.country = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	ctx.province = p;
	ctx.from = ctx.country;
	ctx.today = catalog.today;
	ctx.year = (catalog.start_days + int(catalog.today)) / 365;
	preview_run_effects(*catalog.event_documents[def->second.document], block, ctx);
}
inline void preview_trade_modifier_add(preview_catalog& catalog, mercator::eu4::script::Document const& doc, uint32_t index,
		preview_trigger_scope const& scope, uint16_t node) {
	preview_catalog::trade_modifier m;
	m.node = node;
	m.until = INT_MAX;
	for(auto part = doc.nodes[index].first_child; part; part = doc.nodes[part].next_sibling) {
		auto const& f = doc.nodes[part];
		if(f.block) continue;
		if(f.key == "who"sv) { const auto who = preview_scope_country(scope, f.value); m.country = who ? *who : 0u; }
		else if(f.key == "duration"sv) { const int days = std::atoi(f.value.c_str()); if(days >= 0) m.until = int(catalog.today) + days; }
		else if(f.key == "power"sv) m.power = std::atof(f.value.c_str());
		else if(f.key == "key"sv) m.key = f.value;
	}
	if(!m.country || !m.node) return;
	// The same key for the same country in the node replaces the old one (inferred).
	std::erase_if(catalog.trade_modifiers, [&](auto const& o) { return o.node == m.node && o.country == m.country && o.key == m.key; });
	catalog.trade_modifiers.push_back(std::move(m));
}
inline double preview_ai_will_do(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope);
// generate_estate_agenda: draws one of the estate's agendas (see pick_random_estate_if_present in preview_run_effect).
inline void preview_generate_estate_agenda(preview_catalog& catalog, preview_effect_context& ctx, std::string const& estate) {
	if(ctx.country >= catalog.countries.size()) return;
	auto& c = catalog.countries[ctx.country];
	if(std::ranges::find(c.estate_keys, estate) == c.estate_keys.end()) return;
	// Comparison runs: the save's agenda (rolled_agendas), when it is one of this estate's.
	if(const auto rolled = catalog.rolled_agendas.find(ctx.country); rolled != catalog.rolled_agendas.end() && rolled->second.key.starts_with(estate + "_"))
		for(size_t k = 0; k < catalog.estate_agendas.size(); ++k)
			if(catalog.estate_agendas[k].key == rolled->second.key) { c.agenda_cache[estate] = int(k); return; }
	const preview_trigger_scope scope{&catalog, ctx.country, ctx.year, 0, ctx.country};
	std::vector<std::pair<double, int>> pool;
	double total = 0;
	for(size_t k = 0; k < catalog.estate_agendas.size(); ++k) {
		auto const& a = catalog.estate_agendas[k];
		if(!a.key.starts_with(estate + "_")) continue;
		auto const& doc = *catalog.event_documents[a.document];
		if(a.can_select && preview_eval_trigger(doc, a.can_select, scope) != true) continue;
		const double weight = a.selection_weight ? preview_ai_will_do(doc, a.selection_weight, scope) : 1.0;
		if(weight <= 0) continue;
		pool.emplace_back(weight, int(k));
		total += weight;
	}
	if(pool.empty()) { c.agenda_cache.erase(estate); return; }
	double pick = ctx.random ? std::uniform_real_distribution<double>(0.0, total)(*ctx.random) : 0.0;
	for(auto const& [weight, k] : pool)
		if((pick -= weight) <= 0) { c.agenda_cache[estate] = k; return; }
	c.agenda_cache[estate] = pool.back().second;
}
// The active estate agenda completes when its task_requirements hold (the AI's auto_complete_estate_agenda flags,
// set by summon_the_diet with 9 in 10, make them hold at once): task_completed_effect runs and the estate's completed
// count goes up. Checked daily here (the native check's cadence is not traced; the 1445 save's agenda countries that
// bought stability with the +50 administrative power of estate_nobles_improve_prestige had it in the first days).
inline void preview_estate_agendas_day(preview_catalog& catalog, int year, std::mt19937& dice) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || c.active_agenda < 0 || size_t(c.active_agenda) >= catalog.estate_agendas.size()) continue;
		auto const& a = catalog.estate_agendas[size_t(c.active_agenda)];
		auto const& doc = *catalog.event_documents[a.document];
		if(preview_eval_trigger(doc, a.task_requirements, {&catalog, id, year, 0, id}) != true) continue;
		c.active_agenda = -1;
		for(auto const& e : c.estate_keys) if(a.key.starts_with(e + "_")) { ++c.agendas_completed[e]; break; }
		if(a.task_completed_effect) {
			preview_effect_context ctx{&catalog, id, catalog.today, year, &catalog.pending_events};
			ctx.random = &dice;
			preview_run_effects(doc, a.task_completed_effect, ctx);
		}
	}
}
inline void preview_spawn_rebels(preview_effect_context& ctx, mercator::eu4::script::Document const& doc, uint32_t node); // eu4_preview_rebels.hpp
inline std::vector<std::pair<std::string, double>> preview_devastation_terms(preview_catalog const& catalog);
inline void preview_devastation_apply(preview_catalog& catalog, uint16_t p, std::vector<std::pair<std::string, double>> const& terms);
inline void preview_run_effect(mercator::eu4::script::Document const& doc, uint32_t index, preview_effect_context& ctx, bool& previous_branch_taken) {
	auto const& node = doc.nodes[index];
	auto& catalog = *ctx.catalog;
	auto& c = catalog.countries[ctx.country];
	std::string value = node.value;
	std::erase(value, '"');
	const double number = std::atof(value.c_str());
	const auto& key = node.key;
	if(key == "if"sv || key == "else_if"sv || key == "else"sv) {
		if(key != "if"sv && previous_branch_taken) return;
		bool holds = true;
		if(key != "else"sv)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)
					holds = preview_eval_trigger(doc, part, {&catalog, ctx.country, ctx.year, ctx.province, ctx.root}) == true;
		previous_branch_taken = key == "if"sv ? holds : previous_branch_taken || holds;
		if(holds) {
			// One branch flag for all the children, so an else / else_if inside follows its own if (not reset per child).
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) continue;
				preview_run_effect(doc, part, ctx, inner);
			}
		}
		return;
	}
	previous_branch_taken = false;
	// spawn_rebels (province scope, eu4_preview_rebels.hpp).
	if(node.block && key == "spawn_rebels"sv) { preview_spawn_rebels(ctx, doc, index); return; }
	// clear_rebels = yes (country scope): its rebel armies disband and their factions end (the exe's CLEAR_REBELS effect
	// is not decompiled; its provinces held by REB stay held until retaken).
	if(key == "clear_rebels"sv) {
		for(auto& army : catalog.armies)
			if(army.rebel_faction)
				for(auto const& f : catalog.rebel_factions)
					if(f.id == army.rebel_faction && f.country == ctx.country) { army.units.clear(); army.path.clear(); army.state = preview_army::activity::idle; }
		return;
	}
	// export_to_variable = { which|variable_name = A value = V [who = <country>] }: a game value into this scope's variable A.
	// Handled values: trigger_value:always (1), trigger_value:is_year (the year), development / base_tax / base_production
	// / base_manpower (province, also as trigger_value:), total_development, treasury, ADM / DIP / MIL (the ruler's skills).
	// Others (construction_progress, opinion, modifier: ...) and `with` count as unhandled.
	if(node.block && key == "export_to_variable"sv) {
		std::string name, source, who;
		bool other_key = false;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& n = doc.nodes[part];
			std::string v = n.value;
			std::erase(v, '"');
			if(n.block) other_key = true;
			else if(n.key == "which"sv || n.key == "variable_name"sv) name = v;
			else if(n.key == "value"sv) source = v;
			else if(n.key == "who"sv) who = v;
			else other_key = true;
		}
		auto* variables = ctx.province ? (ctx.province < catalog.province_profiles.size() ? &catalog.province_profiles[ctx.province].variables : nullptr)
			: (ctx.country && ctx.country < catalog.countries.size() ? &c.variables : nullptr);
		if(source.starts_with("trigger_value:") && source != "trigger_value:always"sv && source != "trigger_value:is_year"sv) source = source.substr(14);
		std::optional<double> amount;
		unsigned from_country = ctx.province ? (ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u) : ctx.country;
		uint16_t from_province = ctx.province;
		if(!who.empty()) {
			const auto k = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from, ctx.prev_here()}, who);
			if(!k || !*k) from_country = 0; else { from_country = *k; from_province = 0; }
		}
		if(source == "trigger_value:always"sv) amount = 1;
		else if(source == "trigger_value:is_year"sv) amount = ctx.year;
		else if(from_province && from_province < catalog.province_profiles.size() &&
				(source == "development"sv || source == "base_tax"sv || source == "base_production"sv || source == "base_manpower"sv)) {
			auto const& d = catalog.province_profiles[from_province].development;
			amount = source == "development"sv ? double(d[0] + d[1] + d[2]) : double(d[source == "base_tax"sv ? 0 : source == "base_production"sv ? 1 : 2]);
		} else if(!from_province && from_country && from_country < catalog.countries.size()) {
			auto const& k = catalog.countries[from_country];
			if(source == "total_development"sv) amount = double(k.total_development);
			else if(source == "treasury"sv) amount = k.military.treasury;
			else if(source == "ADM"sv || source == "DIP"sv || source == "MIL"sv) amount = double(k.ruler_skills[source == "ADM"sv ? 0 : source == "DIP"sv ? 1 : 2]);
			// liberty_desire (Anbennar's Rahen subjects, Harbor #467): 0 for a country that is no subject; a subject's monthly
			// value (preview_update_liberty_desire), left unhandled for a subject type Mercator does not compute.
			else if(source == "liberty_desire"sv) { if(!k.overlord) amount = 0; else if(k.liberty_desire >= 0) amount = k.liberty_desire; }
		}
		if(name.empty() || other_key || !amount || !variables) { ++ctx.unhandled; return; }
		(*variables)[name] = preview_script_fixed(*amount);
		return;
	}
	// Script variables (see preview_script_fixed), in this scope: a province's in a province scope, else the country's.
	if(node.block && (key == "set_variable"sv || key == "change_variable"sv || key == "subtract_variable"sv || key == "multiply_variable"sv ||
			key == "divide_variable"sv)) {
		const auto ops = preview_variable_operands_of(doc, index);
		const preview_trigger_scope here{&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from, ctx.prev_here()};
		const auto amount = ops.valid() ? preview_variable_operand(here, ops) : std::nullopt;
		auto* variables = ctx.province ? (ctx.province < catalog.province_profiles.size() ? &catalog.province_profiles[ctx.province].variables : nullptr)
			: (ctx.country && ctx.country < catalog.countries.size() ? &c.variables : nullptr);
		if(!amount || !variables) { ++ctx.unhandled; return; }
		auto& v = (*variables)[ops.name];
		if(key == "set_variable"sv) v = *amount;
		else if(key == "change_variable"sv) v += *amount;
		else if(key == "subtract_variable"sv) v -= *amount;
		else if(key == "multiply_variable"sv) v = v * *amount / 1000;
		else if(*amount) v = v * 1000 / *amount;
		return;
	}
	// round_variable = { which = X value = M }: X to a whole number, M = 0 the nearest (ties away from zero), 1 up (ceiling),
	// -1 down (floor: -1.25 -> -2). Measured in original EU4 (Harbor #551, 24 probes); eu4.exe's effect is not traced.
	// Other modes are left unhandled.
	if(key == "round_variable"sv && node.block) {
		std::string_view name;
		std::optional<int> mode;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& n = doc.nodes[part];
			if(n.block) continue;
			if(n.key == "which"sv) name = n.value;
			else if(n.key == "value"sv) mode = std::atoi(n.value.c_str());
		}
		auto* variables = ctx.province ? (ctx.province < catalog.province_profiles.size() ? &catalog.province_profiles[ctx.province].variables : nullptr)
			: (ctx.country && ctx.country < catalog.countries.size() ? &c.variables : nullptr);
		if(name.empty() || !mode || *mode < -1 || *mode > 1 || !variables) { ++ctx.unhandled; return; }
		const auto found = variables->find(std::string(name));
		if(found == variables->end()) return; // an unset variable is 0, which rounds to itself
		auto& v = found->second;
		const auto whole = v / 1000, part = v % 1000;
		if(*mode == 0) v = (part >= 500 ? whole + 1 : part <= -500 ? whole - 1 : whole) * 1000;
		else if(*mode == 1) v = (part > 0 ? whole + 1 : whole) * 1000;
		else v = (part < 0 ? whole - 1 : whole) * 1000;
		return;
	}
	// while = { limit = { ... } effects } / while = { count = N effects }: the effects again while the limit holds (or N
	// times). An undecided limit ends the loop; at most 1000 rounds (a guard: the game's own cap is not traced).
	if(key == "while"sv && node.block) {
		uint32_t limit = 0;
		int count = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
			else if(!doc.nodes[part].block && doc.nodes[part].key == "count"sv) count = std::atoi(doc.nodes[part].value.c_str());
		}
		for(int round = 0; round < 1000; ++round) {
			if(count >= 0 ? round >= count : (!limit || preview_eval_trigger(doc, limit, {&catalog, ctx.country, ctx.year, ctx.province, ctx.root}) != true)) break;
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "limit"sv || doc.nodes[part].key == "count"sv) continue;
				preview_run_effect(doc, part, ctx, inner);
			}
		}
		return;
	}
	// add_mandate: the Mandate of Heaven needs its DLC; without it there is no mandate to change.
	if(key == "add_mandate"sv && std::ranges::find(catalog.active_dlcs, "Mandate of Heaven") == catalog.active_dlcs.end()) return;
	if(key == "hidden_effect"sv) { preview_run_effects(doc, index, ctx); return; }
	if(key == "custom_tooltip"sv || key == "tooltip"sv || key == "name"sv || key == "ai_chance"sv || key == "highlight"sv || key == "trigger"sv) return;
	// random_list = { weight = { [modifier = { factor conditions }] effects } ... }: one entry by weight.
	if(key == "random_list"sv && node.block) {
		std::vector<std::pair<double, uint32_t>> entries;
		double total = 0;
		for(auto entry = node.first_child; entry; entry = doc.nodes[entry].next_sibling) {
			if(!doc.nodes[entry].block) continue;
			double weight = std::atof(doc.nodes[entry].key.c_str());
			for(auto part = doc.nodes[entry].first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].block && doc.nodes[part].key == "modifier"sv &&
						preview_eval_trigger(doc, part, {&catalog, ctx.country, ctx.year, ctx.province, ctx.root}) == true)
					for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
						if(doc.nodes[f].key == "factor"sv) weight *= std::atof(doc.nodes[f].value.c_str());
			if(weight > 0) { entries.emplace_back(weight, entry); total += weight; }
		}
		if(total <= 0) return;
		double pick = ctx.random ? std::uniform_real_distribution<double>(0.0, total)(*ctx.random) : 0.0;
		for(auto const& [weight, entry] : entries) {
			if((pick -= weight) > 0) continue;
			bool inner = false;
			for(auto part = doc.nodes[entry].first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "modifier"sv)) preview_run_effect(doc, part, ctx, inner);
			break;
		}
		return;
	}
	// random = { chance = N effects }: the effects with N% chance.
	if(key == "random"sv && node.block) {
		double chance = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "chance"sv) chance = std::atof(doc.nodes[part].value.c_str());
		if(!ctx.random || std::uniform_real_distribution<double>(0.0, 100.0)(*ctx.random) >= chance) return;
		bool inner = false;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key != "chance"sv) preview_run_effect(doc, part, ctx, inner);
		return;
	}
	// trigger_switch = { on_trigger = key  value = { effects } ... }: the first value the trigger holds for.
	if(key == "trigger_switch"sv && node.block) {
		std::string trigger_key;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "on_trigger"sv) trigger_key = doc.nodes[part].value;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(!doc.nodes[part].block) continue;
			// Evaluate `trigger_key = <case>` by building it from this document's node: the case key is the value.
			mercator::eu4::script::Document probe;
			probe.nodes.resize(2);
			probe.nodes[0].first_child = 1;
			probe.nodes[1].key = trigger_key;
			probe.nodes[1].value = doc.nodes[part].key;
			const auto holds = preview_eval_trigger(probe, 0, {&catalog, ctx.country, ctx.year, ctx.province, ctx.root});
			if(holds != true) continue;
			preview_run_effects(doc, part, ctx);
			break;
		}
		return;
	}
	// Country scopes: ROOT, FROM, a tag, the overlord, the emperor, a province's owner or controller.
	if(node.block && key == "emperor"sv) {
		unsigned who = 0;
		for(unsigned k = 1; k < catalog.countries.size(); ++k) if(catalog.countries[k].owned && catalog.countries[k].is_emperor) { who = k; break; }
		if(!who) return;
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		if(!ctx.root) ctx.root = ctx.country;
		ctx.country = who;
		ctx.province = 0;
		preview_run_effects(doc, index, ctx);
		ctx.country = outer_country;
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	// PREV = { } from a province scope entered from a country (capital_scope = { PREV = { cavalry = PREV } }, Anbennar's
	// centaur.3): that country, with the province as its PREV.
	const bool prev_block = node.block && ctx.province && ctx.prev_here() && (key == "PREV"sv || key == "prev"sv || key == "Prev"sv);
	if(prev_block || node.block && (key == "ROOT"sv || key == "root"sv || key == "Root"sv || key == "FROM"sv || key == "from"sv || key == "From"sv || key == "overlord"sv || key == "owner"sv || key == "controller"sv ||
			(key.size() == 3 && std::isupper(static_cast<unsigned char>(key[0])) && catalog.tag_index.contains(key)))) {
		unsigned who = 0;
		if(prev_block) who = ctx.prev_here();
		else if(key == "ROOT"sv || key == "root"sv || key == "Root"sv) who = ctx.root ? ctx.root : ctx.country;
		else if(key == "FROM"sv || key == "from"sv || key == "From"sv) who = ctx.from;
		else if(key == "overlord"sv) who = c.overlord;
		else if(key == "owner"sv) who = ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u;
		else if(key == "controller"sv) who = ctx.province < catalog.controllers.size() && catalog.controllers[ctx.province] ? catalog.controllers[ctx.province] :
			(ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u);
		else who = catalog.tag_index.at(key);
		if(!who || !catalog.countries[who].owned) return;
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province, outer_prev_scope = ctx.prev_scope_province;
		if(!ctx.root) ctx.root = ctx.country;
		ctx.country = who;
		ctx.province = 0;
		ctx.prev_scope_province = outer_province;
		preview_run_effects(doc, index, ctx);
		ctx.country = outer_country;
		ctx.root = outer_root;
		ctx.province = outer_province;
		ctx.prev_scope_province = outer_prev_scope;
		return;
	}
	// Flags: global (any scope) and province (province scope); country flags keep the day set.
	if(key == "set_global_flag"sv) { catalog.global_flags.try_emplace(value, ctx.today); return; }
	if(key == "clr_global_flag"sv) { catalog.global_flags.erase(value); return; }
	// Province scopes: the capital, one random owned province, or every owned province, each with an optional limit.
	// Country scopes: every_ / random_ country, neighbor_country (a land border: a province next to one of ours) and
	// known_country (discovery is not modelled: every existing country counts as known), each with an optional limit.
	if(node.block && (key == "every_country"sv || key == "random_country"sv || key == "every_neighbor_country"sv || key == "random_neighbor_country"sv ||
			key == "every_known_country"sv || key == "random_known_country"sv || key == "every_subject_country"sv || key == "random_subject_country"sv)) {
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
		const unsigned self = ctx.province ? (ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u) : ctx.country;
		std::vector<bool> neighbor;
		if(key.ends_with("neighbor_country")) {
			neighbor.assign(catalog.countries.size(), false);
			for(const size_t p : preview_provinces_of(catalog.owners, self, catalog.neighbors.size())) {
				for(const auto q : catalog.neighbors[p])
					if(q < catalog.owners.size() && catalog.owners[q] && catalog.owners[q] != self) neighbor[catalog.owners[q]] = true;
			}
		}
		const unsigned root = ctx.root ? ctx.root : self;
		std::vector<unsigned> chosen;
		for(unsigned x = 1; x < catalog.countries.size(); ++x) {
			if(x == self || !catalog.countries[x].owned) continue;
			if(!neighbor.empty() && !neighbor[x]) continue;
			if(key.ends_with("subject_country") && catalog.countries[x].overlord != self) continue;
			if(limit && preview_eval_trigger(doc, limit, {&catalog, x, ctx.year, 0, root, ctx.from}) != true) continue;
			chosen.push_back(x);
		}
		if(key.starts_with("random_") && chosen.size() > 1) {
			const size_t pick = ctx.random ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			chosen = {chosen[pick]};
		}
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		ctx.root = root;
		for(const auto x : chosen) {
			ctx.country = x;
			ctx.province = 0;
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)) preview_run_effect(doc, part, ctx, inner);
		}
		ctx.country = outer_country;
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	// every_province / random_province: every land province of the map (with an optional limit).
	if(node.block && (key == "every_province"sv || key == "random_province"sv)) {
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
		const unsigned root = ctx.root ? ctx.root : ctx.country;
		std::vector<uint16_t> chosen;
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
			if(catalog.province_profiles[p].kind != preview_province_kind::land) continue;
			const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
			if(limit && preview_eval_trigger(doc, limit, {&catalog, owner ? owner : ctx.country, ctx.year, uint16_t(p), root, ctx.from}) != true) continue;
			chosen.push_back(uint16_t(p));
		}
		if(key == "random_province"sv && chosen.size() > 1) {
			const size_t pick = ctx.random ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			chosen = {chosen[pick]};
		}
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		ctx.root = root;
		for(const auto p : chosen) {
			ctx.province = p;
			if(p < catalog.owners.size() && catalog.owners[p]) ctx.country = catalog.owners[p];
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)) preview_run_effect(doc, part, ctx, inner);
			ctx.country = outer_country;
		}
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	// spawn_rebels_seize_land_switch (01_scripted_effects_for_estates.txt), run natively: seize_land_effect with
	// scale = num_of_owned_areas / 10 + 1 (its trigger_switch, 1 -> 1 ... 1000 -> 101). Each pass picks a random owned
	// province in the capital area or a state core, in an area not yet seized, with highest_supply_limit_in_area (taken
	// among ROOT's provinces of the area: against all of them Trier, Liege and Utrecht had none, and the save seizes them); after
	// the first pass (and while one exists) it must also be off the capital, in an area next to a seized province. Every
	// province of ROOT's in that area is flagged, and one without has_estate_unrest_flag gets estate_land_seized 10
	// (taken as base unrest, see add_named_unrest) and the flag. Rebels are not modelled.
	if(key == "spawn_rebels_seize_land_switch"sv) {
		const auto& areas = catalog.areas;
		auto area_of = [&](size_t p) { return p < areas.size() ? areas[p] : uint16_t(0); };
		std::vector<uint16_t> owned;
		std::set<uint16_t> owned_areas, seized;
		for(const size_t p : preview_provinces_of(catalog.owners, ctx.country))
			if(catalog.owners[p] == ctx.country) { owned.push_back(uint16_t(p)); if(area_of(p)) owned_areas.insert(area_of(p)); }
		const int scale = std::min<int>(101, int(owned_areas.size()) / 10 + 1);
		const uint16_t cap = uint16_t(c.capital);
		const uint16_t cap_area = area_of(cap);
		auto eligible = [&](uint16_t p, bool strict) {
			const auto a = area_of(p);
			if(!a || seized.contains(a) || p >= catalog.province_profiles.size()) return false;
			auto const& profile = catalog.province_profiles[p];
			const bool state_core = std::ranges::find(profile.core_countries, ctx.country) != profile.core_countries.end() &&
				catalog.states.contains(profile.area_key + "|" + std::to_string(ctx.country));
			if(a != cap_area && !state_core) return false;
			if(strict) {
				if(p == cap) return false;
				bool next = false;
				for(size_t q = 1; q < catalog.owners.size() && !next; ++q) {
					if(area_of(q) != a || q >= catalog.neighbors.size()) continue;
					for(const auto n : catalog.neighbors[q])
						if(n < catalog.owners.size() && catalog.owners[n] == ctx.country && seized.contains(area_of(n))) { next = true; break; }
				}
				if(!next) return false;
			}
			const double own = preview_supply_limit(catalog, p, ctx.country);
			for(size_t q = 1; q < catalog.owners.size(); ++q)
				if(q != p && area_of(q) == a && catalog.owners[q] == ctx.country &&
					preview_supply_limit(catalog, uint16_t(q), ctx.country) > own + 1e-9) return false;
			return true;
		};
		for(int pass = 0; pass < scale; ++pass) {
			std::vector<uint16_t> chosen;
			for(const auto p : owned) if(eligible(p, true)) chosen.push_back(p);
			if(chosen.empty()) for(const auto p : owned) if(eligible(p, false)) chosen.push_back(p);
			if(chosen.empty()) continue;
			const size_t pick = ctx.random && chosen.size() > 1 ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			const auto a = area_of(chosen[pick]);
			seized.insert(a);
			if(catalog.province_base_unrest.size() < catalog.province_profiles.size()) catalog.province_base_unrest.resize(catalog.province_profiles.size(), 0.0);
			for(const auto p : owned) {
				if(area_of(p) != a) continue;
				auto& profile = catalog.province_profiles[p];
				if(profile.flags.contains("has_estate_unrest_flag")) continue;
				catalog.province_base_unrest[p] += 10.0;
				profile.flags.try_emplace("has_estate_unrest_flag", ctx.today);
			}
		}
		return;
	}
	if(node.block && (key == "capital_scope"sv || key == "random_owned_province"sv || key == "every_owned_province"sv)) {
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
		std::vector<uint16_t> chosen;
		if(key == "capital_scope"sv) { if(c.capital) chosen.push_back(uint16_t(c.capital)); }
		else for(size_t p = 1; p < catalog.owners.size(); ++p)
			if(catalog.owners[p] == ctx.country && (!limit || preview_eval_trigger(doc, limit, {&catalog, ctx.country, ctx.year, uint16_t(p)}) == true))
				chosen.push_back(uint16_t(p));
		if(key == "random_owned_province"sv && chosen.size() > 1) {
			const size_t pick = ctx.random ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			chosen = {chosen[pick]};
		}
		const auto outer = ctx.province;
		const auto outer_prev = std::tuple{ctx.prev, ctx.prev_country, ctx.prev_province};
		for(const auto p : chosen) {
			ctx.province = p;
			ctx.prev = outer ? 0u : ctx.country; ctx.prev_country = ctx.country; ctx.prev_province = p;
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)) preview_run_effect(doc, part, ctx, inner);
		}
		ctx.province = outer;
		std::tie(ctx.prev, ctx.prev_country, ctx.prev_province) = outer_prev;
		return;
	}
	// Event targets: the current scope under a name, for event_target:name later in the chain.
	if(key == "save_event_target_as"sv || key == "save_global_event_target_as"sv) {
		catalog.event_targets[value] = {ctx.province ? 0u : ctx.country, ctx.province};
		return;
	}
	if(node.block && key.starts_with("event_target:")) {
		const auto found = catalog.event_targets.find(key.substr(13));
		if(found == catalog.event_targets.end()) { ++ctx.unhandled; return; }
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		if(!ctx.root) ctx.root = ctx.country;
		if(found->second.second) {
			ctx.province = found->second.second;
			ctx.country = ctx.province < catalog.owners.size() && catalog.owners[ctx.province] ? catalog.owners[ctx.province] : ctx.country;
		} else { ctx.country = found->second.first; ctx.province = 0; }
		preview_run_effects(doc, index, ctx);
		ctx.country = outer_country;
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	// Province scopes by id (`452 = { ... }`, the province's history id) and by area or region (`bohemia_area = { ... }`:
	// every province of it, with an optional limit).
	if(node.block && !key.empty() && (std::isdigit(static_cast<unsigned char>(key[0])) || key.ends_with("_area") || key.ends_with("_region"))) {
		std::vector<uint16_t> chosen;
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
		const unsigned root = ctx.root ? ctx.root : ctx.country;
		if(std::isdigit(static_cast<unsigned char>(key[0]))) {
			const unsigned id = unsigned(std::atoi(key.c_str()));
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
				if(catalog.province_profiles[p].original_id == id) { chosen.push_back(uint16_t(p)); break; }
		} else {
			const bool area = key.ends_with("_area");
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
				auto const& profile = catalog.province_profiles[p];
				if((area ? profile.area_key : profile.region_key) != key) continue;
				const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
				if(limit && preview_eval_trigger(doc, limit, {&catalog, owner ? owner : ctx.country, ctx.year, uint16_t(p), root, ctx.from}) != true) continue;
				chosen.push_back(uint16_t(p));
			}
		}
		if(chosen.empty() && std::isdigit(static_cast<unsigned char>(key[0]))) { ++ctx.unhandled; return; }
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		const auto outer_prev = std::tuple{ctx.prev, ctx.prev_country, ctx.prev_province};
		ctx.root = root;
		for(const auto q : chosen) {
			ctx.province = q;
			if(q < catalog.owners.size() && catalog.owners[q]) ctx.country = catalog.owners[q];
			ctx.prev = outer_province ? 0u : outer_country; ctx.prev_country = ctx.country; ctx.prev_province = q;
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)) preview_run_effect(doc, part, ctx, inner);
			ctx.country = outer_country;
		}
		ctx.root = outer_root;
		ctx.province = outer_province;
		std::tie(ctx.prev, ctx.prev_country, ctx.prev_province) = outer_prev;
		return;
	}
	// random_neighbor_province / every_neighbor_province (province scope): land provinces next to this one, with a limit.
	if(node.block && ctx.province && (key == "random_neighbor_province"sv || key == "every_neighbor_province"sv)) {
		uint32_t limit = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) limit = part;
		const unsigned root = ctx.root ? ctx.root : ctx.country;
		std::vector<uint16_t> chosen;
		if(ctx.province < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[ctx.province]) {
				if(q >= catalog.province_profiles.size() || catalog.province_profiles[q].kind != preview_province_kind::land) continue;
				const unsigned owner = q < catalog.owners.size() ? catalog.owners[q] : 0u;
				if(limit && preview_eval_trigger(doc, limit, {&catalog, owner ? owner : ctx.country, ctx.year, q, root, ctx.from}) != true) continue;
				chosen.push_back(q);
			}
		if(key == "random_neighbor_province"sv && chosen.size() > 1) {
			const size_t pick = ctx.random ? std::uniform_int_distribution<size_t>(0, chosen.size() - 1)(*ctx.random) : 0;
			chosen = {chosen[pick]};
		}
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		ctx.root = root;
		for(const auto q : chosen) {
			ctx.province = q;
			if(q < catalog.owners.size() && catalog.owners[q]) ctx.country = catalog.owners[q];
			bool inner = false;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)) preview_run_effect(doc, part, ctx, inner);
			ctx.country = outer_country;
		}
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	// infantry / cavalry / artillery = PREV in a country scope entered from a province (capital_scope = { PREV = { cavalry =
	// PREV } }, Anbennar's centaur.3): the scope country's regiment, raised in that province. Observed: centaur.3 and
	// centaur.200 give I72 and I74 four cavalry in original EU4 (Harbor #452/#456).
	if(!ctx.province && ctx.prev_scope_province && !node.block && (key == "infantry"sv || key == "cavalry"sv || key == "artillery"sv) &&
			(value == "PREV"sv || value == "prev"sv || value == "Prev"sv)) {
		const auto saved = ctx;
		ctx.province = ctx.prev_scope_province;
		ctx.prev = ctx.prev_country = ctx.country;
		ctx.prev_province = ctx.province;
		preview_run_effect(doc, index, ctx, previous_branch_taken);
		const auto unhandled = ctx.unhandled;
		ctx = saved;
		ctx.unhandled = unhandled;
		return;
	}
	if(ctx.province) {
		auto& profile = catalog.province_profiles[ctx.province];
		if(key == "set_province_flag"sv) { profile.flags.try_emplace(value, ctx.today); return; }
		// add_devastation = N: the province's devastation, within 0 and 100 (its effects follow the monthly update).
		if(key == "add_devastation"sv) {
			catalog.province_devastation.resize(std::max(catalog.province_devastation.size(), size_t(ctx.province) + 1), 0.0);
			catalog.province_devastation[ctx.province] = std::clamp(catalog.province_devastation[ctx.province] + number, 0.0, 100.0);
			// Its modifiers hold at once (Bohemia's Hussite devastation, flavor_boh.15's immediate: EU4 shows the 12,215 max
			// manpower before an option is chosen, Harbor #558), not from the next month.
			preview_devastation_apply(catalog, ctx.province, preview_devastation_terms(catalog));
			return;
		}
		// add / remove_province_triggered_modifier = X: the province's list (its modifiers themselves are not applied).
		if(key == "add_province_triggered_modifier"sv) { if(std::ranges::find(profile.triggered_modifiers, value) == profile.triggered_modifiers.end()) profile.triggered_modifiers.push_back(value); return; }
		if(key == "remove_province_triggered_modifier"sv) { std::erase(profile.triggered_modifiers, value); return; }
		if(key == "clr_province_flag"sv) { profile.flags.erase(value); return; }
		// add_great_project_tier = { type = X tier = N } (FUN_14067efe0): the project here gains N tiers (FUN_1407d2cf0
		// keeps it within 0..3), running the new tier's on_upgraded when it rises.
		if(key == "add_great_project_tier"sv && node.block) {
			std::string type;
			int amount = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "type"sv) type = doc.nodes[part].value;
				else if(doc.nodes[part].key == "tier"sv) amount = std::atoi(doc.nodes[part].value.c_str());
			}
			const auto here = std::ranges::find(profile.great_projects, type, &std::pair<std::string, int>::first);
			if(here == profile.great_projects.end()) return;
			const int to = here->second + amount;
			if(to >= 0 && to <= 3) preview_set_great_project_tier(catalog, ctx.province, type, to);
			return;
		}
		if((key == "add_province_modifier"sv || key == "add_permanent_province_modifier"sv) && node.block) {
			std::string name;
			int days = -1;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "name"sv) { name = doc.nodes[part].value; std::erase(name, '"'); }
				else if(doc.nodes[part].key == "duration"sv) days = std::atoi(doc.nodes[part].value.c_str());
			}
			const auto found = catalog.named_modifiers.find(name);
			if(found == catalog.named_modifiers.end()) { ++ctx.unhandled; return; }
			const preview_day until = days < 0 ? preview_day(0) : preview_day(std::min(INT_MAX, int(ctx.today) + days));
			if(const auto existing = std::ranges::find(profile.event_modifiers, name, &preview_province_profile::timed_modifier::name); existing != profile.event_modifiers.end())
				existing->until = until; // re-adding refreshes the duration
			else {
				profile.event_modifiers.push_back({name, until});
				preview_apply_province_modifiers(catalog, ctx.province, found->second, 1.0);
			}
			return;
		}
		if(key == "remove_province_modifier"sv) {
			if(const auto existing = std::ranges::find(profile.event_modifiers, value, &preview_province_profile::timed_modifier::name); existing != profile.event_modifiers.end()) {
				if(const auto found = catalog.named_modifiers.find(value); found != catalog.named_modifiers.end())
					preview_apply_province_modifiers(catalog, ctx.province, found->second, -1.0);
				profile.event_modifiers.erase(existing);
			}
			return;
		}
		// add_trade_modifier = { who duration power key }: trade power for `who` in the province's trade node.
		if(key == "add_trade_modifier"sv && node.block) {
			preview_trade_modifier_add(catalog, doc, index, {&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, profile.trade_node_index);
			return;
		}
		// add_unrest = N: the province's base unrest (+0x408; inferred from the console's add_baseunrest and the monthly
		// decay FUN_1409f3400, which takes UNREST_DECAY / 12 off it each month, down to 0).
		if(key == "add_unrest"sv && !node.block) {
			if(catalog.province_base_unrest.size() < catalog.province_profiles.size()) catalog.province_base_unrest.resize(catalog.province_profiles.size(), 0.0);
			if(ctx.province < catalog.province_base_unrest.size()) catalog.province_base_unrest[ctx.province] = std::max(0.0, catalog.province_base_unrest[ctx.province] + number);
			return;
		}
		// add_named_unrest = { name value }: the save keeps it by name (named_unrest={ { estate_land_seized 9.751 } }), and it
		// decays as base unrest does: 10 on 1444.11.12 is 9.751 after three month ends (UNREST_DECAY / 12 = 0.083 each).
		// Taken here as base unrest (inferred).
		if(key == "add_named_unrest"sv && node.block) {
			double amount = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].key == "value"sv) amount = std::atof(doc.nodes[part].value.c_str());
			if(catalog.province_base_unrest.size() < catalog.province_profiles.size()) catalog.province_base_unrest.resize(catalog.province_profiles.size(), 0.0);
			if(ctx.province < catalog.province_base_unrest.size()) catalog.province_base_unrest[ctx.province] = std::max(0.0, catalog.province_base_unrest[ctx.province] + amount);
			return;
		}
		// set_in_empire = yes / no: the province joins or leaves the Holy Roman Empire (the countries' start facts for
		// is_part_of_hre are not refreshed).
		if(key == "set_in_empire"sv && (value == "yes"sv || value == "no"sv)) { profile.hre = value == "yes"sv; return; }
		// cede_province = <country>: the province goes to that country (owner and controller) once the day's events ran.
		if(key == "cede_province"sv && !node.block) {
			preview_trigger_scope scope{&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from};
			const auto who = preview_scope_country(scope, value);
			if(!who) { ++ctx.unhandled; return; }
			if(*who && *who < catalog.countries.size()) catalog.pending_cessions.emplace_back(ctx.province, *who);
			return;
		}
		if(key == "add_core"sv || key == "remove_core"sv || key == "add_claim"sv || key == "remove_claim"sv || key == "add_permanent_claim"sv) {
			preview_trigger_scope scope{&catalog, ctx.country, ctx.year, ctx.province, ctx.root};
			const auto who = preview_scope_country(scope, value);
			if(!who || !*who) { ++ctx.unhandled; return; }
			auto& list = key.ends_with("core") ? profile.core_countries : profile.claim_countries;
			const bool adding = key.starts_with("add");
			const auto at = std::ranges::find(list, *who);
			if(adding && at == list.end()) {
				list.push_back(*who);
				if(static const bool claim_debug = std::getenv("MERCATOR_CLAIM_DEBUG") != nullptr; claim_debug && !key.ends_with("core"))
					std::fprintf(stderr, "claim+ %s %u %s\n", catalog.countries[*who].tag.c_str(), unsigned(ctx.province), *preview_stab_event ? preview_stab_event : "-");
			}
			if(!adding && at != list.end()) list.erase(at);
			if(key == "add_permanent_claim"sv && std::ranges::find(profile.permanent_claim_countries, *who) == profile.permanent_claim_countries.end())
				profile.permanent_claim_countries.push_back(*who);
			if(key == "remove_claim"sv) std::erase(profile.permanent_claim_countries, *who);
			return;
		}
		if(key == "add_local_autonomy"sv) {
			// Manpower and sailors were computed with (1 - autonomy); they scale with the kept share. Tax and production follow
			// in the next economy aggregation.
			const double before = profile.local_autonomy;
			profile.local_autonomy = std::clamp(before + number, 0.0, 100.0);
			const bool capital = ctx.province < catalog.owners.size() && catalog.owners[ctx.province] &&
				catalog.countries[catalog.owners[ctx.province]].capital == ctx.province;
			if(!capital && before < 100.0) {
				const double ratio = (100.0 - profile.local_autonomy) / (100.0 - before);
				if(ctx.province < catalog.province_manpower.size()) catalog.province_manpower[ctx.province] *= ratio;
				if(ctx.province < catalog.province_sailors.size()) catalog.province_sailors[ctx.province] *= ratio;
			}
			return;
		}
		// add_development_from_building / remove_development_from_building = { building type value }: the buildings' own
		// development (on_built / on_destroyed); kept as plain development here.
		if((key == "add_development_from_building"sv || key == "remove_development_from_building"sv) && node.block) {
			std::string type;
			double amount = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "type"sv) type = doc.nodes[part].value;
				else if(doc.nodes[part].key == "value"sv) amount = preview_script_number(doc.nodes[part].value);
			}
			const size_t kind = type == "tax"sv ? 0 : type == "production"sv ? 1 : type == "manpower"sv ? 2 : 3;
			if(kind > 2) { ++ctx.unhandled; return; }
			preview_change_development(catalog, ctx.province, kind, key == "add_development_from_building"sv ? amount : -amount);
			return;
		}
		if(key == "add_base_tax"sv) { preview_change_development(catalog, ctx.province, 0, number); return; }
		if(key == "add_base_production"sv) { preview_change_development(catalog, ctx.province, 1, number); return; }
		if(key == "add_base_manpower"sv) { preview_change_development(catalog, ctx.province, 2, number); return; }
		// infantry / cavalry / artillery = <country>: a full regiment of that country's unit of the kind (unit_keys 0, 1, 2)
		// appears in the province, joining that country's idle army there or forming a new one.
		if((key == "infantry"sv || key == "cavalry"sv || key == "artillery"sv) && !node.block) {
			const uint16_t at = ctx.province;
			const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from, ctx.prev_here()}, value);
			if(!at || !who || !*who || *who >= catalog.countries.size()) { ++ctx.unhandled; return; }
			auto const& owner = catalog.countries[*who];
			const size_t kind = key == "infantry"sv ? 0 : key == "cavalry"sv ? 1 : 2;
			const auto type = std::ranges::find(catalog.unit_types, owner.unit_keys[kind], &preview_unit_type::key);
			if(type == catalog.unit_types.end()) { ++ctx.unhandled; return; }
			unsigned ordinal = 1;
			for(auto const& army : catalog.armies)
				for(auto const& unit : army.units) ordinal += !army.navy && unit.home == at;
			preview_regiment regiment{uint16_t(type - catalog.unit_types.begin()), 1.f, float(preview_max_morale(owner, false)), at,
				uint8_t(std::min(255u, ordinal))};
			auto joined = std::ranges::find_if(catalog.armies, [&](auto const& a) {
				return a.owner == *who && !a.navy && a.location == at && !a.units.empty() && a.state == preview_army::activity::idle;
			});
			if(joined != catalog.armies.end()) { joined->units.push_back(regiment); return; }
			preview_army army;
			army.owner = *who;
			army.location = at;
			const auto existing = size_t(std::ranges::count_if(catalog.armies, [&](auto const& a) { return a.owner == *who && !a.navy; }));
			army.name = existing < owner.army_names.size() ? owner.army_names[existing] : L"Army " + std::to_wstring(existing + 1);
			army.units.push_back(regiment);
			catalog.armies.push_back(std::move(army));
			return;
		}
		// kill_units = { who = <country> type = <kind or unit key> amount = N } (province scope): up to N of that country's
		// units of the type in the province are removed (Anbennar's setup takes I78's and its vassals' start cavalry and
		// ships, Harbor #474). Which units go first is not traced: armies in order, each from its last unit.
		if(key == "kill_units"sv && node.block) {
			std::string who_word, type;
			long amount = LONG_MAX;
			for(auto f = node.first_child; f; f = doc.nodes[f].next_sibling) {
				auto const& fn = doc.nodes[f];
				if(fn.key == "who"sv) who_word = fn.value;
				else if(fn.key == "type"sv) type = fn.value;
				else if(fn.key == "amount"sv) amount = std::max(0L, std::atol(fn.value.c_str()));
			}
			const auto who = who_word.empty() ? std::optional<unsigned>(ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u) :
				preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from, ctx.prev_here()}, who_word);
			if(!who || !*who || type.empty()) { ++ctx.unhandled; return; }
			for(auto& army : catalog.armies) {
				if(amount <= 0) break;
				if(army.owner != *who || army.location != ctx.province || army.units.empty()) continue;
				for(size_t u = army.units.size(); u-- > 0 && amount > 0;) {
					const auto t = army.units[u].type;
					if(t >= catalog.unit_types.size() || (catalog.unit_types[t].kind != type && catalog.unit_types[t].key != type)) continue;
					army.units.erase(army.units.begin() + std::ptrdiff_t(u));
					--amount;
				}
			}
			return;
		}
		if(key == "change_religion"sv && !node.block) {
			std::string religion = value;
			if(!catalog.religion_country_modifiers.contains(religion)) {
				const auto other = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, religion);
				if(!other || !*other) { ++ctx.unhandled; return; }
				religion = catalog.countries[*other].religion_key;
			}
			preview_change_province_religion(catalog, ctx.province, religion);
			return;
		}
		// change_trade_goods = <good> (province scope): the good, with its base price and force limits (as a rolled good).
		// Production, trade value and goods produced read the key at their next monthly pass.
		if(key == "change_trade_goods"sv && !node.block) {
			const auto good = catalog.goods_defs.find(value);
			if(good == catalog.goods_defs.end()) { ++ctx.unhandled; return; }
			preview_set_rolled_goods(catalog, ctx.province, good->second);
			return;
		}
		// change_culture = <culture> | <scope word or tag> | owner (province scope): the culture, or that country's primary
		// culture (owner: the province's owner).
		if(key == "change_culture"sv && !node.block) {
			std::string culture = value;
			if(!catalog.culture_groups.contains(culture)) {
				const auto other = value == "owner"sv ? std::optional<unsigned>(ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u)
					: preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from, ctx.prev_here()}, culture);
				if(!other || !*other) { ++ctx.unhandled; return; }
				culture = catalog.countries[*other].culture_key;
			}
			if(!preview_change_province_culture(catalog, ctx.province, culture)) ++ctx.unhandled;
			return;
		}
		// add_claim / remove_claim / add_permanent_claim = <country>: the province's claims (permanent ones also listed apart).
		if((key == "add_claim"sv || key == "remove_claim"sv || key == "add_permanent_claim"sv) && !node.block) {
			const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, value);
			if(!who) { ++ctx.unhandled; return; }
			if(!*who) return;
			auto& claims = profile.claim_countries;
			if(key == "remove_claim"sv) std::erase(claims, *who);
			else if(std::ranges::find(claims, *who) == claims.end()) {
				claims.push_back(*who);
				if(static const bool claim_debug = std::getenv("MERCATOR_CLAIM_DEBUG") != nullptr; claim_debug)
					std::fprintf(stderr, "claim+ %s %u %s\n", catalog.countries[*who].tag.c_str(), unsigned(ctx.province), *preview_stab_event ? preview_stab_event : "-");
			}
			if(key == "remove_claim"sv) std::erase(profile.permanent_claim_countries, *who);
			else if(key == "add_permanent_claim"sv && std::ranges::find(profile.permanent_claim_countries, *who) == profile.permanent_claim_countries.end())
				profile.permanent_claim_countries.push_back(*who);
			return;
		}
		// add_institution_embracement = { which value }: the province's presence of the institution, clamped to 0..100
		// (FUN_140a28670, as the monthly growth adds it).
		if(key == "add_institution_embracement"sv && node.block) {
			std::string which;
			double amount = 0;
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "which"sv) { which = doc.nodes[part].value; std::erase(which, '"'); }
				else if(doc.nodes[part].key == "value"sv) amount = std::atof(doc.nodes[part].value.c_str());
			}
			const auto at = std::ranges::find(catalog.institution_keys, which);
			if(at == catalog.institution_keys.end() || ctx.province >= catalog.province_institutions.size()) { ++ctx.unhandled; return; }
			auto& presence = catalog.province_institutions[ctx.province][size_t(at - catalog.institution_keys.begin())];
			presence = float(std::clamp(double(presence) + amount, 0.0, 100.0));
			return;
		}
		// change_province_name / rename_capital: the province's name and its capital's, as the province view shows them.
		if((key == "change_province_name"sv || key == "rename_capital"sv) && !node.block) {
			std::string text = value;
			std::erase(text, '"');
			std::wstring name = preview_script_text(text);
			if(const auto loc = catalog.event_texts.find(text); loc != catalog.event_texts.end() && !loc->second.empty()) name = loc->second;
			if(key == "rename_capital"sv) {
				const auto at = std::ranges::find(catalog.province_labels, name);
				profile.capital_name = uint32_t(at - catalog.province_labels.begin());
				if(at == catalog.province_labels.end()) catalog.province_labels.push_back(name);
			} else {
				if(catalog.province_name_overrides.size() <= ctx.province) catalog.province_name_overrides.resize(size_t(ctx.province) + 1);
				catalog.province_name_overrides[ctx.province] = std::move(name);
			}
			return;
		}
		// A scripted effect called from a province scope (move_capital_effect = yes) runs its block in that scope.
		if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end() && !node.block &&
				value == "yes"sv && ctx.depth <= 8) {
			++ctx.depth;
			preview_run_effects(*catalog.event_documents[scripted->second.first], scripted->second.second, ctx);
			--ctx.depth;
			return;
		}
		// province_event is handled below with the province kept (its owner gets the event).
		if(!(key == "province_event"sv && node.block)) {
			++ctx.unhandled;
			if(preview_unhandled_effects) ++(*preview_unhandled_effects)[key + "@p"];
			return;
		}
	}
	// Estate agendas (summon_the_diet's estate_privileges_and_agendas_events.3). pick_random_estate_if_present = { flag
	// estate_action } (01_scripted_effects_for_estates.txt, run natively for its [[estate_action] block): a random estate
	// the country has whose estate_<key>_<flag> flag is not set (random_list of weight 1 each) gets the flag and, with
	// estate_action = generate_estate_agenda, an agenda. generate_estate_agenda = estate: an agenda of that estate whose
	// can_select holds, drawn by selection_weight (factor x the holding modifiers' factors). start_estate_agenda = estate:
	// the drawn agenda becomes the active one and its pre_effect runs. clear_estate_agenda_cache drops the draws. The draw
	// is inferred from the scripts (the native code is not traced); an undecided can_select leaves the agenda out.
	if(key == "pick_random_estate_if_present"sv && node.block) {
		std::string flag, action;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "flag"sv) flag = doc.nodes[part].value;
			else if(doc.nodes[part].key == "estate_action"sv) action = doc.nodes[part].value;
		}
		std::vector<std::string> open;
		for(auto const& e : c.estate_keys) if(!preview_has_country_flag(c, e + "_" + flag)) open.push_back(e);
		if(open.empty()) return;
		const auto pick = open[ctx.random ? std::uniform_int_distribution<size_t>(0, open.size() - 1)(*ctx.random) : 0];
		preview_set_country_flag(c, pick + "_" + flag);
		if(action == "generate_estate_agenda"sv) preview_generate_estate_agenda(catalog, ctx, pick);
		return;
	}
	if(key == "generate_estate_agenda"sv && !node.block) { preview_generate_estate_agenda(catalog, ctx, node.value); return; }
	if(key == "start_estate_agenda"sv && !node.block) {
		const auto drawn = c.agenda_cache.find(node.value);
		if(drawn == c.agenda_cache.end() || drawn->second < 0) return;
		c.active_agenda = drawn->second;
		// Comparison runs: whether the save's AI got summon_the_diet's auto-completion flag (no when its agenda is still
		// active in the save). Set here, as the rolls are read after the first day's crown land pass.
		if(const auto rolled = catalog.rolled_agendas.find(ctx.country); rolled != catalog.rolled_agendas.end()) {
			std::erase(c.flags, std::string("auto_complete_estate_agenda_all"));
			if(rolled->second.auto_complete) c.flags.emplace_back("auto_complete_estate_agenda_all");
		}
		auto const& a = catalog.estate_agendas[size_t(drawn->second)];
		if(a.pre_effect) preview_run_effects(*catalog.event_documents[a.document], a.pre_effect, ctx);
		return;
	}
	if(key == "clear_estate_agenda_cache"sv) { c.agenda_cache.clear(); return; }
	// A scripted effect called with `= yes` runs its block. A parameterised call (`name = { param = value ... }`) runs a copy
	// of the block with each $param$ replaced by its value (seize_land's take_estate_land_share_massive = { estate = all });
	// a $param$ left without a value leaves it unhandled. [[name] ... ] keeps its content when the call passes name,
	// [[!name] ... ] when it does not (as for scripted triggers).
	if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end() && node.block && ctx.depth <= 8) {
		std::vector<std::pair<std::string, std::string>> params;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(!doc.nodes[part].block) params.emplace_back("$" + doc.nodes[part].key + "$", doc.nodes[part].value);
		auto const& source = *catalog.event_documents[scripted->second.first];
		mercator::eu4::script::Document copy;
		copy.nodes.emplace_back();
		bool unresolved = false;
		const auto substitute = [&](std::string text) {
			for(auto const& [name, v] : params)
				for(size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + v.size())) text.replace(at, name.size(), v);
			if(text.find('$') != std::string::npos || text.starts_with("[[")) unresolved = true;
			return text;
		};
		std::function<void(uint32_t, uint32_t)> clone = [&](uint32_t from, uint32_t parent) {
			auto const& n = source.nodes[from];
			const auto at = uint32_t(copy.nodes.size());
			mercator::eu4::script::Node m = n;
			m.key = substitute(n.key);
			m.value = substitute(n.value);
			m.parent = parent; m.first_child = 0; m.next_sibling = 0;
			copy.nodes.push_back(std::move(m));
			if(!copy.nodes[parent].first_child) copy.nodes[parent].first_child = at;
			else {
				auto last = copy.nodes[parent].first_child;
				while(copy.nodes[last].next_sibling) last = copy.nodes[last].next_sibling;
				copy.nodes[last].next_sibling = at;
			}
			std::vector<bool> keep;
			for(auto child = n.first_child; child; child = source.nodes[child].next_sibling) {
				auto const& c = source.nodes[child];
				if(!c.block && c.key.empty() && c.value.starts_with("[[") && c.value.ends_with("]")) {
					std::string name = c.value.substr(2, c.value.size() - 3);
					const bool negate = !name.empty() && name.front() == '!';
					if(negate) name.erase(0, 1);
					const bool given = std::ranges::any_of(params, [&](auto const& pr) { return pr.first == "$" + name + "$"; });
					keep.push_back(given != negate);
					continue;
				}
				if(!c.block && c.key.empty() && c.value == "]"sv && !keep.empty()) { keep.pop_back(); continue; }
				if(std::ranges::all_of(keep, [](bool k) { return k; })) clone(child, at);
			}
		};
		const auto root = uint32_t(copy.nodes.size());
		copy.nodes.push_back(source.nodes[scripted->second.second]);
		copy.nodes[root].parent = 0; copy.nodes[root].first_child = 0; copy.nodes[root].next_sibling = 0;
		copy.nodes[0].first_child = root;
		for(auto child = source.nodes[scripted->second.second].first_child; child; child = source.nodes[child].next_sibling) clone(child, root);
		if(unresolved) { ++ctx.unhandled; return; }
		++ctx.depth;
		preview_run_effects(copy, root, ctx);
		--ctx.depth;
		return;
	}
	if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end()) {
		if(node.block || value != "yes"sv || ctx.depth > 8) { ++ctx.unhandled; return; }
		++ctx.depth;
		preview_run_effects(*catalog.event_documents[scripted->second.first], scripted->second.second, ctx);
		--ctx.depth;
		return;
	}
	// Nation formation (decisions' form-nation effects).
	if(key == "change_tag"sv && !node.block) { if(!preview_change_tag(catalog, ctx.country, value)) ++ctx.unhandled; return; }
	if(key == "swap_non_generic_missions"sv) {
		// The new tag's mission tree in place of the old one (each as imported for the start, with its completion state;
		// EU4's keeping of completed generic missions is not modelled).
		if(value == "yes"sv && c.formed_from && c.formed_from < catalog.countries.size()) {
			auto& other = catalog.countries[c.formed_from];
			std::swap(c.missions, other.missions);
			std::swap(c.mission_rows, other.mission_rows);
			std::swap(c.mission_arrows, other.mission_arrows);
			std::swap(c.mission_start_tag, other.mission_start_tag);
		}
		return;
	}
	if(key == "override_country_name"sv && !node.block) {
		if(c.default_name.empty()) c.default_name = c.name;
		std::string name = value;
		std::erase(name, '"');
		c.name = preview_event_text(catalog, name, ctx.country);
		c.label = c.name;
		return;
	}
	if(key == "restore_country_name"sv) {
		if(value == "yes"sv && !c.default_name.empty()) { c.name = c.label = c.default_name; c.default_name.clear(); }
		return;
	}
	// The tag's own colour: change_tag already gives the new tag's, and Mercator has no colour override to undo.
	if(key == "restore_country_color"sv) return;
	if(key == "set_government_rank"sv && !node.block) {
		const int rank = int(number);
		if(rank < 1) { ++ctx.unhandled; return; }
		preview_set_government_rank(catalog, c, unsigned(rank));
		return;
	}
	if(key == "set_capital"sv && !node.block) {
		uint16_t p = 0;
		if(value == "PREV"sv || value == "prev"sv) p = ctx.prev_scope_province;
		else if(value == "THIS"sv) p = ctx.province;
		else {
			const auto id = unsigned(std::atoi(value.c_str()));
			for(size_t q = 1; q < catalog.province_profiles.size() && !p; ++q) if(catalog.province_profiles[q].original_id == id) p = uint16_t(q);
		}
		if(!p || p >= catalog.owners.size() || catalog.owners[p] != ctx.country) { ++ctx.unhandled; return; }
		c.capital = p;
		return;
	}
	// set_ruler_religion / set_heir_religion / set_ruler_culture / set_heir_culture = X: a religion or culture key, or a
	// scope (ROOT, overlord, a tag ...) for that country's state religion or primary culture. The heir ones do nothing
	// without an heir. Stored only where they differ from the country's own (preview_ruler_religion etc.).
	if((key == "set_ruler_religion"sv || key == "set_heir_religion"sv || key == "set_ruler_culture"sv || key == "set_heir_culture"sv) && !node.block) {
		const bool religion = key.ends_with("religion");
		const bool heir = key.starts_with("set_heir");
		std::string to = value;
		std::erase(to, '"');
		if(!(religion ? catalog.religion_country_modifiers.contains(to) : !catalog.culture_group_of(to).empty())) {
			const auto who = to == "overlord"sv ? std::optional<unsigned>(c.overlord) :
				preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, to);
			if(!who || !*who || *who >= catalog.countries.size()) { ++ctx.unhandled; return; }
			to = religion ? catalog.countries[*who].religion_key : catalog.countries[*who].culture_key;
		}
		if(heir && c.heir.empty()) return;
		auto& slot = religion ? (heir ? c.heir_religion_key : c.ruler_religion_key) : (heir ? c.heir_culture_key : c.ruler_culture_key);
		slot = to == (religion ? c.religion_key : c.culture_key) ? std::string{} : to;
		return;
	}
	if(key == "change_technology_group"sv && !node.block) {
		c.technology_group_key = value;
		c.technology_group = preview_script_text(value);
		if(const auto loc = catalog.event_texts.find(value); loc != catalog.event_texts.end() && !loc->second.empty()) c.technology_group = loc->second;
		return;
	}
	if(key == "change_unit_type"sv && !node.block) { c.unit_type_key = value; return; }
	// add_permanent_claim / add_claim = <province id> in a country scope: the country's claim on that province.
	if((key == "add_permanent_claim"sv || key == "add_claim"sv) && !node.block && !value.empty() && std::isdigit(static_cast<unsigned char>(value[0]))) {
		const auto id = unsigned(std::atoi(value.c_str()));
		for(size_t q = 1; q < catalog.province_profiles.size(); ++q)
			if(catalog.province_profiles[q].original_id == id) {
				auto& claims = catalog.province_profiles[q].claim_countries;
				if(std::ranges::find(claims, ctx.country) == claims.end()) claims.push_back(ctx.country);
				return;
			}
		++ctx.unhandled;
		return;
	}
	// complete_mission = key: the mission is completed and its effect runs (preview_complete_mission).
	if(key == "complete_mission"sv && !node.block) {
		for(size_t i = 0; i < c.missions.size(); ++i)
			if(c.missions[i].key == value) {
				if(!c.missions[i].completed && ctx.depth <= 8) { ++ctx.depth; preview_complete_mission(catalog, ctx.country, i, ctx.today, ctx.year); --ctx.depth; }
				return;
			}
		return; // not in this country's tree: nothing to complete
	}
	if(key == "change_primary_culture"sv && !node.block) {
		std::string culture = value;
		if(culture == "ROOT"sv || culture == "FROM"sv || culture == "PREV"sv || culture == "THIS"sv) {
			const unsigned from = culture == "FROM"sv ? ctx.from : culture == "PREV"sv ? ctx.prev_here() : culture == "ROOT"sv ? (ctx.root ? ctx.root : ctx.country) : 0u;
			if(culture == "THIS"sv && ctx.province && ctx.province < catalog.province_profiles.size()) culture = catalog.province_profiles[ctx.province].culture_key;
			else if(from && from < catalog.countries.size()) culture = catalog.countries[from].culture_key;
			else { ++ctx.unhandled; return; }
		}
		if(catalog.culture_group_of(culture).empty()) { ++ctx.unhandled; return; }
		c.culture_key = culture;
		c.culture_group_key = catalog.culture_group_of(culture);
		c.culture = preview_script_text(culture);
		if(const auto loc = catalog.event_texts.find(culture); loc != catalog.event_texts.end() && !loc->second.empty()) c.culture = loc->second;
		return;
	}
	if(key == "add_prestige"sv) { c.prestige = std::clamp(c.prestige + number, -100.0, 100.0); return; }
	if((key == "add_accepted_culture"sv || key == "remove_accepted_culture"sv) && !node.block) {
		std::string culture{value};
		if(culture == "ROOT"sv || culture == "FROM"sv || culture == "PREV"sv) { ++ctx.unhandled; return; }
		preview_set_culture_accepted(catalog, ctx.country, culture, key == "add_accepted_culture"sv);
		return;
	}
	if(key == "add_treasury"sv) { c.military.treasury += number; if(number >= 0) c.military.income_book[11] += number; else c.military.expense_book[19] -= number; return; }
	// add_war_exhaustion (FUN_1405f9bf0): added through FUN_140364c20, which keeps it at 0 or more (no upper clamp there).
	// add_heir_claim = N: the heir's claim, within 0 and 100.
	// secondary_religion = <religion or scope word>: the country's secondary (syncretic) religion, then on_secondary_
	// religion_change; change_to_secondary_religion = yes makes it the state religion (change_religion) and clears it.
	if(key == "secondary_religion"sv && !node.block) {
		std::string religion = value;
		if(!catalog.religion_groups.contains(religion)) {
			const auto other = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, religion);
			if(!other || !*other || *other >= catalog.countries.size()) { ++ctx.unhandled; return; }
			religion = catalog.countries[*other].religion_key;
		}
		c.secondary_religion_key = religion;
		preview_fire_on_action(catalog, "on_secondary_religion_change", ctx.country, ctx.random);
		return;
	}
	if(key == "change_to_secondary_religion"sv && !node.block) {
		if(value == "yes"sv && !c.secondary_religion_key.empty()) {
			const std::string religion = c.secondary_religion_key;
			c.secondary_religion_key.clear();
			preview_change_country_religion(catalog, ctx.country, religion, ctx.random);
		}
		return;
	}
	if(key == "add_heir_claim"sv) { if(!c.heir.empty()) c.heir_claim = std::clamp(c.heir_claim + number, 0.0, 100.0); return; }
	if(key == "change_government_reform_progress"sv) { c.reform_progress = std::max(0.0, c.reform_progress + number); return; }
	if(key == "add_war_exhaustion"sv) { c.war_exhaustion = std::max(0.0, c.war_exhaustion + number); return; }
	if(key == "add_stability"sv) { preview_stab_reason = *preview_stab_event ? preview_stab_event : "effect"; preview_set_stability(catalog, ctx.country, std::clamp(c.stability + number, -3.0, 3.0)); return; }
	// Country values Mercator keeps: corruption and legitimacy (0-100), army tradition (0-100), inflation (percent,
	// not below 0), manpower (add_manpower is in thousands of men) and sailors (men).
	if(key == "add_corruption"sv) { c.corruption = std::clamp(c.corruption + number, 0.0, 100.0); return; }
	// Estates: loyalty (0-100) and timed influence modifiers.
	if((key == "add_estate_loyalty"sv || key == "add_estate_influence_modifier"sv) && node.block) {
		std::string estate, desc;
		double amount = 0;
		int days = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.key == "estate"sv) estate = p.value;
			else if(p.key == "loyalty"sv || p.key == "influence"sv) amount = std::atof(p.value.c_str());
			else if(p.key == "desc"sv) desc = p.value;
			else if(p.key == "duration"sv) days = std::atoi(p.value.c_str());
		}
		// estate = all (seize_land's -20): every estate the country has.
		if(estate == "all"sv && key == "add_estate_loyalty"sv) {
			for(auto& l : c.estate_loyalty) l = std::clamp(l + amount, 0.0, 100.0);
			return;
		}
		// estate = all for an influence modifier (summon_the_diet's EST_VAL_DIET_SUMMONED +5): one on every estate.
		if(estate == "all"sv) {
			for(size_t e = 0; e < c.estate_keys.size(); ++e)
				c.estate_influence_modifiers.push_back({e, desc, amount, days < 0 ? preview_day(0) : preview_day(std::min(INT_MAX, int(ctx.today) + days))});
			return;
		}
		const auto at = std::ranges::find(c.estate_keys, estate);
		if(at == c.estate_keys.end()) return; // the country has no such estate: nothing happens
		const size_t e = size_t(at - c.estate_keys.begin());
		if(key == "add_estate_loyalty"sv) {
			if(e < c.estate_loyalty.size()) c.estate_loyalty[e] = std::clamp(c.estate_loyalty[e] + amount, 0.0, 100.0);
		} else c.estate_influence_modifiers.push_back({e, desc, amount, days < 0 ? preview_day(0) : preview_day(std::min(INT_MAX, int(ctx.today) + days))});
		return;
	}
	if(key == "add_mercantilism"sv) { c.mercantilism = std::clamp(c.mercantilism + number, 0.0, 100.0); return; }
	if(key == "add_republican_tradition"sv) { c.republican_tradition = std::clamp(c.republican_tradition + number, 0.0, 100.0); return; }
	if(key == "add_piety"sv) { c.piety = std::clamp(c.piety + number, -1.0, 1.0); return; }
	if(key == "add_devotion"sv) { c.devotion = std::clamp(c.devotion + number, 0.0, 100.0); return; }
	if(key == "add_papal_influence"sv) { c.papal_influence = std::max(0.0, c.papal_influence + number); return; }
	if(key == "add_horde_unity"sv) { c.horde_unity = std::clamp(c.horde_unity + number, 0.0, 100.0); return; }
	if(key == "add_army_professionalism"sv) { c.army_professionalism = std::clamp(c.army_professionalism + number, 0.0, 1.0); return; }
	if(key == "add_meritocracy"sv) { c.meritocracy = std::clamp(c.meritocracy + number, 0.0, 100.0); return; }
	if(key == "add_church_power"sv) { c.church_power = std::max(0.0, c.church_power + number); return; }
	if(key == "add_legitimacy"sv) { c.legitimacy = std::clamp(c.legitimacy + number, 0.0, 100.0); return; }
	if(key == "add_army_tradition"sv) { c.military.army_tradition = std::clamp(c.military.army_tradition + number, 0.0, 100.0); return; }
	if(key == "add_navy_tradition"sv) { c.navy_tradition = std::clamp(c.navy_tradition + number, 0.0, 100.0); return; }
	// change_estate_land_share = { estate share }: the estate's land share (percent) changes by share, within 0 and 100.
	if(key == "change_estate_land_share"sv && node.block) {
		std::string estate; double share = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "estate"sv) estate = doc.nodes[part].value;
			else if(doc.nodes[part].key == "share"sv) share = std::atof(doc.nodes[part].value.c_str());
		}
		if(c.estate_land.size() < c.estate_keys.size()) c.estate_land.resize(c.estate_keys.size(), 0.0);
		// estate = all: the share in total, from the estates in proportion to their land, to or from the crown (1445 save:
		// seize_land's -5 takes Moscow's estates from 70 to 65, each x 13/14, the crown from 30 to 35).
		if(estate == "all"sv) {
			double held = 0;
			for(const auto l : c.estate_land) held += l;
			if(held <= 0) return;
			const double moved = std::max(-held, share);
			for(size_t e = 0; e < c.estate_land.size(); ++e) {
				const double before = c.estate_land[e];
				c.estate_land[e] = std::clamp(before + moved * before / held, 0.0, 100.0);
				preview_estate_land_moved(c, e, before);
			}
			c.crown_land = std::clamp(c.crown_land - moved, 0.0, 100.0);
			return;
		}
		const auto at = std::ranges::find(c.estate_keys, estate);
		if(at == c.estate_keys.end()) return;
		const size_t e = size_t(at - c.estate_keys.begin());
		const double before = c.estate_land[e];
		c.estate_land[e] = std::clamp(c.estate_land[e] + share, 0.0, 100.0);
		c.crown_land = std::clamp(c.crown_land - (c.estate_land[e] - before), 0.0, 100.0);
		preview_estate_land_moved(c, e, before);
		return;
	}
	// goto (the player's camera), set_saved_name / clear_saved_name (names for event text) change nothing simulated.
	if(key == "goto"sv || key == "set_saved_name"sv || key == "clear_saved_name"sv) return;
	// add_truce_with = X: a truce with X, for TRUCE_YEARS (5; the effect's own length is not traced).
	if(key == "add_truce_with"sv) {
		const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, value);
		if(!who || !*who || *who == ctx.country) return;
		catalog.truces.push_back({ctx.country, *who, preview_day(std::min<int>(INT_MAX, int(catalog.today) + 5 * 365))});
		return;
	}
	if(key == "add_reform_desire"sv) { catalog.reform_desire = std::clamp(catalog.reform_desire + number, 0.0, 2.0); return; }
	if(key == "add_reform_desire_scale"sv) { catalog.reform_desire_scale += number; return; }
	if(key == "add_absolutism"sv) { c.absolutism = std::clamp(c.absolutism + number, 0.0, std::max(0.0, preview_country_modifier(c, "max_absolutism"))); return; }
	if(key == "add_inflation"sv) {
		// The static `inflation` modifier applies once per point, as for loans (preview_take_loan).
		const double change = std::max(0.0, c.military.inflation + number) - c.military.inflation;
		c.military.inflation += change;
		for(auto const& [modifier, amount] : catalog.inflation_terms) c.start_modifiers[modifier] += change * amount;
		return;
	}
	if(key == "add_manpower"sv) { c.military.manpower = std::max(0.0, c.military.manpower + number * 1000.0); return; }
	if(key == "add_sailors"sv) { c.military.sailors = std::max(0.0, c.military.sailors + number); return; }
	if(key == "add_adm_power"sv) { c.military.power[0] += number; return; }
	if(key == "add_dip_power"sv) { c.military.power[1] += number; return; }
	if(key == "add_mil_power"sv) { c.military.power[2] += number; return; }
	// A parliament bribe's power price (common/parliament_bribes): the power is paid.
	if(key == "adm_power_cost"sv) { c.military.power[0] -= number; return; }
	if(key == "dip_power_cost"sv) { c.military.power[1] -= number; return; }
	if(key == "mil_power_cost"sv) { c.military.power[2] -= number; return; }
	if(key == "add_years_of_income"sv) { const double v = number * 12.0 * (c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold); c.military.treasury += v; if(v >= 0) c.military.income_book[11] += v; else c.military.expense_book[19] -= v; return; }
	if(key == "set_country_flag"sv) { preview_set_country_flag(c, value); c.flag_dates.try_emplace(value, ctx.today); return; }
	// Disasters (eu4_preview_disasters.hpp). end_disaster ends a running one without its on_end event; its modifier and
	// those of add_disaster_modifier go with it.
	if(key == "end_disaster"sv && !node.block) {
		for(size_t k = 0; k < catalog.disasters.size(); ++k) {
			if(catalog.disasters[k].key != value) continue;
			const auto at = std::ranges::find(c.active_disasters, uint16_t(k));
			if(at == c.active_disasters.end()) return;
			c.active_disasters.erase(at);
			for(auto const& [mod, amount] : catalog.disasters[k].modifiers) c.start_modifiers[mod] -= amount;
			std::vector<std::string> expiring;
			std::erase_if(c.disaster_modifiers, [&](auto const& m) { if(m.first == int(k)) { expiring.push_back(m.second); return true; } return false; });
			for(auto const& name : expiring) preview_remove_country_modifier(catalog, ctx.country, name);
			return;
		}
		return;
	}
	if((key == "add_disaster_progress"sv || key == "add_disaster_modifier"sv) && node.block) {
		std::string which, name;
		double amount = 0;
		int days = -1;
		for(auto f = node.first_child; f; f = doc.nodes[f].next_sibling) {
			auto const& n = doc.nodes[f];
			std::string v = n.value;
			std::erase(v, '"');
			if(n.key == "disaster"sv) which = v;
			else if(n.key == "value"sv) amount = std::atof(v.c_str());
			else if(n.key == "name"sv) name = v;
			else if(n.key == "duration"sv) days = std::atoi(v.c_str());
		}
		for(size_t k = 0; k < catalog.disasters.size(); ++k) {
			if(catalog.disasters[k].key != which) continue;
			if(key == "add_disaster_progress"sv) {
				// Only into an existing slot: the country reset (FUN_1402e1a30) sizes and zeroes every country's progress
				// (+0xcb0) and moving (+0xcc8) arrays to the disaster count, and a save without them loads with none, where
				// original EU4 changed nothing (Harbor #405). Mercator sizes them at the start (startup_fired).
				if(k >= c.disaster_progress.size()) break;
				c.disaster_progress[k] = std::clamp(c.disaster_progress[k] + int(std::lround(amount * 1000.0)), 0, 100000);
			} else if(!name.empty() && preview_add_country_modifier(catalog, ctx.country, name, ctx.today, days)) {
				c.disaster_modifiers.emplace_back(int(k), name); // EXPIRES_AT_END_OF_DISASTER
			}
			return;
		}
		++ctx.unhandled;
		return;
	}
	// set_in_empire = yes / no (country scope): all the country's provinces join or leave the Holy Roman Empire.
	if(key == "set_in_empire"sv && (value == "yes"sv || value == "no"sv)) {
		for(const size_t p : preview_provinces_of(catalog.owners, ctx.country, catalog.province_profiles.size()))
			if(catalog.owners[p] == ctx.country) catalog.province_profiles[p].hre = value == "yes"sv;
		return;
	}
	// Ruler and heir flags keep the day they were set beside them (a native save writes ruler_flags = { key = date }).
	if(key == "set_ruler_flag"sv) { preview_set_person_flag(c.ruler_flags, c.ruler_flag_days, value, int(ctx.today)); return; }
	if(key == "clr_ruler_flag"sv) { preview_clear_person_flag(c.ruler_flags, c.ruler_flag_days, value); return; }
	if(key == "set_heir_flag"sv || key == "clr_heir_flag"sv) {
		if(c.heir.empty()) return;
		if(c.heir_flags_of != c.heir || c.heir_flags_birth != c.heir_birth) { c.heir_flags.clear(); c.heir_flag_days.clear(); c.heir_flags_of = c.heir; c.heir_flags_birth = c.heir_birth; }
		if(key == "clr_heir_flag"sv) preview_clear_person_flag(c.heir_flags, c.heir_flag_days, value);
		else preview_set_person_flag(c.heir_flags, c.heir_flag_days, value, int(ctx.today));
		return;
	}
	if(key == "clr_country_flag"sv) { preview_clear_country_flag(c, value); c.flag_dates.erase(value); return; }
	// Rulers, heirs and consorts. define_ruler / define_heir / define_consort read name, dynasty, adm/dip/mil (a missing
	// skill is drawn between MONARCH_MIN_SKILL 0 and MONARCH_MAX_SKILL 6, or up to max_random_* when given), age, female and
	// claim. A new ruler drops the old ruler's modifiers, personalities and flags and ends a regency; with a claim, it is
	// the legitimacy. kill_ruler crowns the heir (legitimacy = the heir's claim) or leaves a regency council, and costs
	// MONARCH_DEATH_STABILITY_PENALTY (1) stability. Names and dynasties the script leaves out are not generated (kept).
	if((key == "define_ruler"sv || key == "define_heir"sv || key == "define_consort"sv) && node.block) {
		std::string name, dynasty;
		std::array<int, 3> skills{-1, -1, -1};
		const int max_skill = ctx.catalog ? ctx.catalog->defines.get_int("NCountry.MONARCH_MAX_SKILL", 6) : 6;
		std::array<int, 3> max_random{max_skill, max_skill, max_skill};
		int age = -1;
		std::optional<bool> female;
		double claim = -1;
		std::string person_culture, person_religion; // culture = / religion = (a key, or a scope's own)
		bool person_identity_unknown = false;
		static constexpr std::array<char const*, 3> skill_keys{"adm", "dip", "mil"};
		static constexpr std::array<char const*, 3> max_keys{"max_random_adm", "max_random_dip", "max_random_mil"};
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			std::string v = p.value;
			std::erase(v, '"');
			if(p.key == "name"sv) name = v;
			else if(p.key == "dynasty"sv) dynasty = v;
			else if(p.key == "age"sv) age = std::atoi(v.c_str());
			else if(p.key == "female"sv) female = v == "yes"sv;
			else if(p.key == "male"sv) female = v != "yes"sv;
			else if(p.key == "claim"sv) claim = std::atof(v.c_str());
			else if((p.key == "culture"sv || p.key == "religion"sv) && ctx.catalog) {
				const bool religion = p.key == "religion"sv;
				auto& out = religion ? person_religion : person_culture;
				if(religion ? ctx.catalog->religion_country_modifiers.contains(v) : !ctx.catalog->culture_group_of(v).empty()) out = v;
				else if(const auto who = preview_scope_country({ctx.catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, v); who && *who && *who < ctx.catalog->countries.size())
					out = religion ? ctx.catalog->countries[*who].religion_key : ctx.catalog->countries[*who].culture_key;
				else person_identity_unknown = true;
			}
			for(size_t k = 0; k < 3; ++k) {
				if(p.key == skill_keys[k]) skills[k] = std::atoi(v.c_str());
				if(p.key == max_keys[k]) max_random[k] = std::atoi(v.c_str());
			}
		}
		for(size_t k = 0; k < 3; ++k)
			if(skills[k] < 0) skills[k] = ctx.random ? std::uniform_int_distribution<int>(0, std::max(0, max_random[k]))(*ctx.random) : 0;
		const int birth = age >= 0 ? int(ctx.today) - age * 365 : INT_MIN;
		// dynasty = <scope word or tag>: that country's ruler's dynasty; PREV (not tracked in effects) and original_dynasty
		// keep the current one rather than storing the word.
		std::optional<std::wstring> scoped_dynasty;
		if(dynasty == "original_dynasty"sv || dynasty == "PREV"sv || dynasty == "prev"sv || dynasty == "Prev"sv) dynasty.clear();
		else if(!dynasty.empty() && ctx.catalog) {
			const bool word = dynasty == "ROOT"sv || dynasty == "root"sv || dynasty == "Root"sv || dynasty == "FROM"sv || dynasty == "from"sv ||
				dynasty == "From"sv || dynasty == "THIS"sv || dynasty == "this"sv || dynasty == "This"sv || dynasty.starts_with("event_target:");
			const bool tag = dynasty.size() == 3 && ctx.catalog->tag_index.contains(dynasty);
			if(word || tag) {
				const preview_trigger_scope scope{ctx.catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from};
				const auto who = preview_scope_country(scope, dynasty);
				if(who && *who && *who < ctx.catalog->countries.size()) scoped_dynasty = ctx.catalog->countries[*who].ruler_dynasty;
				dynasty.clear();
			}
		}
		if(key == "define_ruler"sv) {
			for(auto const& m : c.ruler_modifiers) preview_remove_country_modifier(catalog, ctx.country, m);
			c.ruler_modifiers.clear();
			c.ruler_personalities.clear();
			c.personalities_rolled = false;
			c.ruler_flags.clear(); c.ruler_flag_days.clear(); c.ruler_leader = false;
			c.regency = false;
			c.consort_regent = false;
			if(!name.empty()) c.ruler = preview_script_text(name);
			else if(c.ruler.empty()) c.ruler = L"-";
			if(!dynasty.empty()) c.ruler_dynasty = preview_script_text(dynasty);
			else if(scoped_dynasty && !scoped_dynasty->empty()) c.ruler_dynasty = *scoped_dynasty;
			c.ruler_skills = skills;
			c.ruler_birth = birth;
			c.ruler_age = age;
			c.ruler_inauguration = int(ctx.today);
			if(female) c.ruler_female = *female;
			if(claim >= 0) c.legitimacy = std::clamp(claim, 0.0, 100.0);
			c.ruler_culture_key = person_culture == c.culture_key ? std::string{} : person_culture;
			c.ruler_religion_key = person_religion == c.religion_key ? std::string{} : person_religion;
			if(person_identity_unknown) ++ctx.unhandled;
		} else if(key == "define_heir"sv) {
			c.heir = name.empty() ? (c.heir.empty() ? std::wstring(L"-") : c.heir) : preview_script_text(name);
			if(!dynasty.empty()) c.heir_dynasty = preview_script_text(dynasty);
			else if(scoped_dynasty && !scoped_dynasty->empty()) c.heir_dynasty = *scoped_dynasty;
			else if(c.heir_dynasty.empty()) c.heir_dynasty = c.ruler_dynasty;
			c.heir_skills = skills;
			// No age (or age 0): born today (FUN_140656db0: a birth year below 10, the unset 1.1.1, becomes today).
			c.heir_birth = birth == INT_MIN ? int(ctx.today) : birth;
			c.heir_age = age < 0 ? 0 : age;
			c.heir_female = female.value_or(false);
			c.heir_claim = claim >= 0 ? claim : 0.0;
			c.heir_culture_key = person_culture == c.culture_key ? std::string{} : person_culture;
			c.heir_religion_key = person_religion == c.religion_key ? std::string{} : person_religion;
			if(person_identity_unknown) ++ctx.unhandled;
		} else {
			c.has_consort = true;
			if(!name.empty()) c.consort_name = preview_script_text(name);
			if(!dynasty.empty()) c.consort_dynasty = preview_script_text(dynasty);
			else if(scoped_dynasty && !scoped_dynasty->empty()) c.consort_dynasty = *scoped_dynasty;
			c.consort_skills = skills;
			c.consort_birth = birth;
			// No age: the mean of two rolls over AGE_OF_ADULTHOOD (15) .. MAX_QUEEN_AGE (35) 360-day years, in days
			// (FUN_140656db0's random branch, taken to be the consort's: it uses MAX_QUEEN_AGE).
			if(birth == INT_MIN) {
				const int adult = ctx.catalog ? ctx.catalog->defines.get_int("NCountry.AGE_OF_ADULTHOOD", 15) : 15;
				const int span = std::max(1, ((ctx.catalog ? ctx.catalog->defines.get_int("NCountry.MAX_QUEEN_AGE", 35) : 35) - adult) * 360);
				const int r1 = ctx.random ? std::uniform_int_distribution<int>(0, span - 1)(*ctx.random) : span / 2;
				const int r2 = ctx.random ? std::uniform_int_distribution<int>(0, span - 1)(*ctx.random) : span / 2;
				c.consort_birth = int(ctx.today) - ((r1 + r2) / 2 + adult * 360);
			}
			c.consort_female = female.value_or(!c.ruler_female);
		}
		return;
	}
	if(key == "kill_ruler"sv && (value == "yes"sv || node.block)) { preview_kill_ruler(catalog, ctx.country, ctx.random); return; }
	// remove_heir = {}: the heir is removed as kill_heir removes it (no death of a ruler-to-be is reported in the preview).
	if((key == "kill_heir"sv || key == "remove_heir"sv) && (value == "yes"sv || node.block)) { preview_monarch_leader_gone(catalog, ctx.country, true); c.heir.clear(); c.heir_birth = INT_MIN; c.heir_claim = 0; c.heir_personalities.clear(); c.heir_culture_key.clear(); c.heir_religion_key.clear(); return; }
	if(key == "add_heir_personality"sv) { if(std::ranges::find(c.heir_personalities, value) == c.heir_personalities.end()) c.heir_personalities.push_back(value); return; }
	if(key == "add_queen_personality"sv || key == "add_consort_personality"sv) { if(std::ranges::find(c.consort_personalities, value) == c.consort_personalities.end()) c.consort_personalities.push_back(value); return; }
	if((key == "remove_consort"sv || key == "kill_consort"sv) && (value == "yes"sv || node.block)) { c.has_consort = false; return; }
	if(key == "change_adm"sv || key == "change_dip"sv || key == "change_mil"sv) {
		auto& skill = c.ruler_skills[key == "change_adm"sv ? 0 : key == "change_dip"sv ? 1 : 2];
		skill = std::clamp(skill + int(std::lround(number)), 0, 6);
		return;
	}
	if(key == "change_heir_adm"sv || key == "change_heir_dip"sv || key == "change_heir_mil"sv) {
		auto& skill = c.heir_skills[key == "change_heir_adm"sv ? 0 : key == "change_heir_dip"sv ? 1 : 2];
		skill = std::clamp(skill + int(std::lround(number)), 0, 6);
		return;
	}
	if(key == "add_ruler_personality"sv) { if(std::ranges::find(c.ruler_personalities, value) == c.ruler_personalities.end()) c.ruler_personalities.push_back(value); return; }
	if(key == "remove_ruler_personality"sv) { std::erase(c.ruler_personalities, value); return; }
	// Advisors. define_advisor puts an advisor in the pool to hire (type, skill (1 when not given), name, female,
	// discount, culture and religion (the country's when not given)); kill_advisor / remove_advisor = type and
	// remove_advisor_by_category = ADM/DIP/MIL empty the seat.
	if(key == "define_advisor"sv && node.block) {
		preview_country::advisor a;
		a.culture = c.culture_key;
		a.religion = c.religion_key;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			std::string v = p.value;
			std::erase(v, '"');
			if(p.key == "type"sv) a.type = v;
			else if(p.key == "skill"sv) a.skill = std::clamp(std::atoi(v.c_str()), 1, 5);
			else if(p.key == "name"sv) a.name = preview_script_text(v);
			else if(p.key == "female"sv) a.female = v == "yes"sv;
			else if(p.key == "discount"sv) a.discount = v == "yes"sv;
			else if((p.key == "culture"sv || p.key == "religion"sv) && v != "ROOT"sv && v != "owner"sv) {
				const bool religion = p.key == "religion"sv;
				// A scope (event_target:name, saved by save_event_target_as) stands for its province's or country's own
				// culture or religion (CultureandReligionEvents' rising_star_advisor: event_target:wrong_religion_province).
				if(v.starts_with("event_target:")) {
					const auto found = catalog.event_targets.find(v.substr(13));
					if(found == catalog.event_targets.end()) continue;
					if(const auto province = found->second.second; province && province < catalog.province_profiles.size())
						v = religion ? catalog.province_profiles[province].religion_key : catalog.province_profiles[province].culture_key;
					else if(const auto country = found->second.first; country && country < catalog.countries.size())
						v = religion ? catalog.countries[country].religion_key : catalog.countries[country].culture_key;
					else continue;
				} else if(v == "FROM"sv || v == "PREV"sv || v == "THIS"sv) {
					const auto target = v == "FROM"sv ? ctx.from : v == "PREV"sv ? ctx.prev_here() : 0u;
					if(v == "THIS"sv && ctx.province && ctx.province < catalog.province_profiles.size())
						v = religion ? catalog.province_profiles[ctx.province].religion_key : catalog.province_profiles[ctx.province].culture_key;
					else if(target && target < catalog.countries.size())
						v = religion ? catalog.countries[target].religion_key : catalog.countries[target].culture_key;
					else continue;
				}
				(religion ? a.religion : a.culture) = v;
			}
		}
		bool known = false;
		for(auto const& t : catalog.advisor_types) if(t.key == a.type) { a.category = t.category; known = true; }
		if(!known) { ++ctx.unhandled; return; }
		if(a.name.empty()) a.name = L"-";
		a.since = int(ctx.today);
		c.advisor_pool.push_back(std::move(a));
		return;
	}
	if(key == "kill_advisor"sv || key == "remove_advisor"sv) {
		for(size_t k = 0; k < 3; ++k)
			if(c.advisors[k] && (c.advisors[k]->type == value || value == "random"sv)) {
				for(auto const& t : catalog.advisor_types)
					if(t.key == c.advisors[k]->type) for(auto const& [mk, mv] : t.modifiers) c.start_modifiers[mk] -= mv;
				c.advisors[k].reset();
			}
		return;
	}
	if(key == "remove_advisor_by_category"sv) {
		const size_t k = value == "DIP"sv ? 1 : value == "MIL"sv ? 2 : 0;
		if(c.advisors[k]) {
			for(auto const& t : catalog.advisor_types)
				if(t.key == c.advisors[k]->type) for(auto const& [mk, mv] : t.modifiers) c.start_modifiers[mk] -= mv;
			c.advisors[k].reset();
		}
		return;
	}
	// A ruler modifier (common/event_modifiers) for the current ruler, timed like a country modifier.
	if(key == "add_ruler_modifier"sv && node.block) {
		std::string name;
		int days = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "name"sv) { name = doc.nodes[part].value; std::erase(name, '"'); }
			else if(doc.nodes[part].key == "duration"sv) days = std::atoi(doc.nodes[part].value.c_str());
		}
		if(catalog.event_source_modifiers.contains(name) && std::ranges::none_of(catalog.rolled_event_modifiers, [&](auto const& r) { return r.country == ctx.country && r.name == name; }))
			return; // comparison mode: only where the save holds it (eventmod)
		if(!preview_add_country_modifier(catalog, ctx.country, name, ctx.today, days)) { ++ctx.unhandled; return; }
		if(std::ranges::find(c.ruler_modifiers, name) == c.ruler_modifiers.end()) c.ruler_modifiers.push_back(name);
		return;
	}
	if(key == "remove_ruler_modifier"sv) { preview_remove_country_modifier(catalog, ctx.country, value); std::erase(c.ruler_modifiers, value); return; }
	// add_yearly_manpower = N: N years of the manpower pool's recovery.
	if(key == "add_yearly_manpower"sv) { c.military.manpower = std::max(0.0, c.military.manpower + number * 12.0 * c.economy.monthly_manpower); return; }
	if(key == "add_yearly_sailors"sv) { c.military.sailors = std::max(0.0, c.military.sailors + number * 12.0 * c.economy.monthly_sailors); return; }
	if(key == "remove_country_modifier"sv) { preview_remove_country_modifier(catalog, ctx.country, value); return; }
	if(key == "add_country_modifier"sv && node.block) {
		std::string name;
		int days = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.key == "name"sv) { name = p.value; std::erase(name, '"'); }
			else if(p.key == "duration"sv) days = std::atoi(p.value.c_str());
		}
		// Comparison mode: an event's modifier only where the save's country holds it (eventmod; the save's dice).
		if(catalog.event_source_modifiers.contains(name) && std::ranges::none_of(catalog.rolled_event_modifiers, [&](auto const& r) { return r.country == ctx.country && r.name == name; }))
			return;
		if(!preview_add_country_modifier(catalog, ctx.country, name, ctx.today, days)) ++ctx.unhandled;
		return;
	}
	// country_event / province_event = { id days }: queued for the scope's country (only the player's events are run;
	// other countries' are chosen by the AI, not simulated). FROM in the new event is this event's country.
	// declare_war_with_cb = { who casus_belli }: the scope declares war on `who` with that casus belli
	// (preview_declare_war), between any two countries (the AI makes peace: preview_ai_peace_day). Nothing happens when
	// they are already at war.
	if(key == "declare_war_with_cb"sv && node.block) {
		std::string who;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "who"sv) { who = doc.nodes[part].value; std::erase(who, '"'); }
		const auto target = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, who);
		if(!target) { ++ctx.unhandled; return; }
		if(!*target || !catalog.countries[*target].owned || preview_at_war_with(catalog, ctx.country, *target)) return;
		std::string cb;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(doc.nodes[part].key == "casus_belli"sv) cb = doc.nodes[part].value;
		static const bool log = std::getenv("MERCATOR_SCRIPT_WAR_DEBUG") != nullptr; // stderr: each scripted declaration
		if(log) std::fprintf(stderr, "script war %d %s %s %s\n", int(catalog.today), catalog.countries[ctx.country].tag.c_str(), catalog.countries[*target].tag.c_str(), cb.c_str());
		preview_declare_war(catalog, ctx.country, *target, cb);
		return;
	}
	// set_estate_privilege / remove_estate_privilege = <privilege>: the privilege list (has_estate_privilege,
	// num_of_estate_privileges). The privileges' influence and modifiers are only counted at the start.
	if((key == "set_estate_privilege"sv || key == "remove_estate_privilege"sv) && !node.block) {
		std::string privilege = value;
		std::erase(privilege, '"');
		if(key == "remove_estate_privilege"sv) std::erase(c.privilege_keys, privilege);
		else if(std::ranges::find(c.privilege_keys, privilege) == c.privilege_keys.end()) c.privilege_keys.push_back(privilege);
		return;
	}
	// create_vassal / create_march / vassalize = <country>, create_subject = { subject_type subject }: the country becomes
	// the scope's subject of that type (preview_make_subject), when it is on the map and nobody's subject.
	if(((key == "create_vassal"sv || key == "create_march"sv || key == "vassalize"sv) && !node.block) || (key == "create_subject"sv && node.block)) {
		std::string target = value, type = key == "create_march"sv ? "march" : "vassal";
		if(node.block)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "subject"sv) target = doc.nodes[part].value;
				else if(doc.nodes[part].key == "subject_type"sv) type = doc.nodes[part].value;
			}
		std::erase(target, '"');
		const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, target);
		if(!who || !catalog.subject_types.contains(type)) { ++ctx.unhandled; return; }
		if(!*who || *who == ctx.country || *who >= catalog.countries.size() || !catalog.countries[*who].owned || catalog.countries[*who].overlord) return;
		preview_make_subject(catalog, ctx.country, *who, type);
		return;
	}
	// add_government_power / set_government_power / freeze_government_power / unfreeze_government_power =
	// { mechanic_type power_type [value] }: only for a country with the mechanic. add scales with
	// <power>_gain_modifier (readme); the value stays within the power's min and max.
	if((key == "add_government_power"sv || key == "set_government_power"sv || key == "freeze_government_power"sv || key == "unfreeze_government_power"sv) && node.block) {
		std::string mechanic, power; double amount = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& f = doc.nodes[part];
			if(f.key == "mechanic_type"sv) mechanic = f.value;
			else if(f.key == "power_type"sv) power = f.value;
			else if(f.key == "value"sv) amount = std::atof(f.value.c_str());
		}
		const auto d = preview_gov_power_def(catalog, mechanic, power);
		if(!d) { ++ctx.unhandled; return; }
		if(!preview_has_mechanic(c, mechanic)) return;
		const auto id = mechanic + "|" + power;
		if(key == "freeze_government_power"sv) { c.gov_powers_frozen.insert(id); return; }
		if(key == "unfreeze_government_power"sv) { c.gov_powers_frozen.erase(id); return; }
		double v = key == "set_government_power"sv ? amount : preview_gov_power(c, *d) + amount * (1.0 + preview_country_modifier(c, power + "_gain_modifier"));
		c.gov_powers[id] = std::clamp(v, d->min, std::max(d->min, d->max));
		return;
	}
	// add_patriarch_authority = F: within 0..1, for a religion with patriarchs.
	if(key == "add_patriarch_authority"sv && !node.block) {
		if(preview_has_patriarchs(catalog, c)) c.patriarch_authority = std::clamp(c.patriarch_authority + number, 0.0, 1.0);
		preview_sync_patriarch(catalog, c);
		return;
	}
	// define_ruler_to_general = { ... }: the ruler leads armies (is_monarch_leader); the general's pips are not modelled.
	if(key == "define_ruler_to_general"sv) { if(!c.ruler.empty()) c.ruler_leader = true; return; }
	// create_union = <country>: that country becomes the scope's junior partner in a personal union and takes its ruler
	// (as an inheritance does: preview_make_subject, preview_copy_ruler); nothing when it is someone's subject already.
	if(key == "create_union"sv && !node.block) {
		const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, value);
		if(!who) { ++ctx.unhandled; return; }
		if(!*who || *who == ctx.country || *who >= catalog.countries.size() || !catalog.countries[*who].owned || catalog.countries[*who].overlord) return;
		preview_make_subject(catalog, ctx.country, *who, "personal_union");
		preview_copy_ruler(catalog.countries[ctx.country], catalog.countries[*who]);
		return;
	}
	// free_vassal = <country>: the country's subject becomes independent: the relation, the overlord's list entry and the
	// subject type's static modifiers go.
	if(key == "free_vassal"sv && !node.block) {
		const auto who = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, value);
		if(!who) { ++ctx.unhandled; return; }
		if(!*who || *who >= catalog.countries.size() || catalog.countries[*who].overlord != ctx.country) return;
		auto& subject = catalog.countries[*who];
		if(const auto info = catalog.subject_types.find(subject.subject_type); info != catalog.subject_types.end())
			for(auto const& [name, v] : info->second.modifiers) subject.start_modifiers[name] -= v;
		auto& overlord = catalog.countries[ctx.country];
		for(size_t k = 0; k < overlord.subjects.size(); ++k)
			if(overlord.subjects[k].first == *who) {
				overlord.subjects.erase(overlord.subjects.begin() + std::ptrdiff_t(k));
				if(k < overlord.subject_sprites.size()) overlord.subject_sprites.erase(overlord.subject_sprites.begin() + std::ptrdiff_t(k));
				break;
			}
		subject.overlord = 0;
		subject.subject_type.clear();
		return;
	}
	// set_religion_papacy_active = { religion active }.
	if(key == "set_religion_papacy_active"sv && node.block) {
		std::string religion;
		bool active = true;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "religion"sv) { religion = doc.nodes[part].value; std::erase(religion, '"'); }
			else if(doc.nodes[part].key == "active"sv) active = doc.nodes[part].value == "yes"sv;
		}
		if(religion.empty()) { ++ctx.unhandled; return; }
		catalog.papacy_active.insert_or_assign(religion, active);
		return;
	}
	// add_casus_belli / reverse_add_casus_belli = { target type months }: the scope (reverse: the target) holds a casus belli
	// of the type against the other, for `months` (else the type's months; none: until removed). remove_casus_belli takes it
	// away. Casus belli the engine grants on its own (cores, claims ...) are not modelled.
	if(node.block && (key == "add_casus_belli"sv || key == "reverse_add_casus_belli"sv || key == "remove_casus_belli"sv)) {
		std::string target, type;
		int months = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.key == "target"sv) { target = p.value; std::erase(target, '"'); }
			else if(p.key == "type"sv) { type = p.value; std::erase(type, '"'); }
			else if(p.key == "months"sv) months = std::atoi(p.value.c_str());
		}
		const auto other = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, target);
		const auto def = catalog.cb_types.find(type);
		if(!other || def == catalog.cb_types.end()) { ++ctx.unhandled; return; }
		if(!*other || *other >= catalog.countries.size()) return;
		const bool reverse = key == "reverse_add_casus_belli"sv;
		auto& holder = catalog.countries[reverse ? *other : ctx.country];
		const unsigned against = reverse ? ctx.country : *other;
		std::erase_if(holder.casus_belli, [&](auto const& cb) { return cb.target == against && cb.type == type; });
		if(key == "remove_casus_belli"sv) return;
		// No casus belli against oneself, in either direction: Anbennar's Flavour_Sanghariyar.txt grants to a five-tag list
		// that includes the recipient, and original EU4 keeps only the 26 pairs between different tags (Codex, Harbor #429
		// and #434, three dates; observed, the exe's check is not traced).
		if(*other == ctx.country) return;
		const int span = months >= 0 ? months : def->second.months;
		holder.casus_belli.push_back({against, type, span > 0 ? preview_add_months(catalog, int(catalog.today), span) : INT_MAX});
		return;
	}
	// add_splendor = N.
	if(key == "add_splendor"sv && !node.block) { c.splendor = std::max(0.0, c.splendor + number); return; }
	// add_power_projection = { type amount }: the type's entry gains amount x its power, kept within its min and max.
	if(key == "add_power_projection"sv && node.block) {
		std::string type;
		double amount = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "type"sv) { type = doc.nodes[part].value; std::erase(type, '"'); }
			else if(doc.nodes[part].key == "amount"sv) amount = std::atof(doc.nodes[part].value.c_str());
		}
		const auto def = catalog.power_projection_defs.find(type);
		if(def == catalog.power_projection_defs.end()) { ++ctx.unhandled; return; }
		auto entry = std::ranges::find(c.power_projection, type, &std::pair<std::string, double>::first);
		if(entry == c.power_projection.end()) { c.power_projection.emplace_back(type, 0.0); entry = c.power_projection.end() - 1; }
		entry->second = std::clamp(entry->second + amount * def->second.power, def->second.min, def->second.max);
		return;
	}
	// change_personal_deity = X: the old deity's modifiers come off, X's go on.
	if(key == "change_personal_deity"sv && !node.block) {
		const auto found = catalog.deity_modifiers.find(value);
		if(found == catalog.deity_modifiers.end()) { ++ctx.unhandled; return; }
		if(const auto old = catalog.deity_modifiers.find(c.personal_deity); old != catalog.deity_modifiers.end())
			for(auto const& [name, v] : old->second) c.start_modifiers[name] -= v;
		for(auto const& [name, v] : found->second) c.start_modifiers[name] += v;
		c.personal_deity = value;
		return;
	}
	// change_government = X: the government type becomes X with the first reform of its first reform level (the reform
	// chosen is inferred, not traced; scripts usually add the reform they want next with add_government_reform).
	if(key == "change_government"sv && !node.block) {
		const auto levels = catalog.reform_levels.find(value);
		if(levels == catalog.reform_levels.end() || levels->second.empty() || levels->second[0].empty()) { ++ctx.unhandled; return; }
		if(c.government_key == value) return;
		preview_set_reforms(catalog, ctx.country, {}); // the old reforms' modifiers come off under the old basic reform
		for(auto const& key2 : {catalog.basic_reform_of.find(c.government_key)})
			if(key2 != catalog.basic_reform_of.end())
				if(const auto d = catalog.reform_data_by_key.find(key2->second); d != catalog.reform_data_by_key.end())
					for(auto const& [name, v] : d->second.modifiers) c.start_modifiers[name] -= v;
		c.government_key = value;
		if(const auto basic = catalog.basic_reform_of.find(value); basic != catalog.basic_reform_of.end())
			if(const auto d = catalog.reform_data_by_key.find(basic->second); d != catalog.reform_data_by_key.end())
				for(auto const& [name, v] : d->second.modifiers) c.start_modifiers[name] += v;
		preview_set_reforms(catalog, ctx.country, {levels->second[0].front()});
		return;
	}
	if((key == "add_government_reform"sv || key == "remove_government_reform"sv) && !node.block) {
		if(key == "add_government_reform"sv) {
			if(!preview_add_government_reform(catalog, ctx.country, value)) ++ctx.unhandled;
		} else {
			auto next = c.reform_keys;
			std::erase(next, value);
			if(next.size() != c.reform_keys.size()) preview_set_reforms(catalog, ctx.country, std::move(next));
		}
		return;
	}
	// change_religion = <religion> (or a scope word or tag: that country's religion), for the scope country (the province
	// scope is handled with the province effects).
	if(key == "change_religion"sv && !node.block) {
		std::string religion = value;
		if(!catalog.religion_country_modifiers.contains(religion)) {
			const auto other = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, religion);
			if(!other || !*other) { ++ctx.unhandled; return; }
			religion = catalog.countries[*other].religion_key;
		}
		preview_change_country_religion(catalog, ctx.country, religion, ctx.random);
		return;
	}
	// add_opinion = { who modifier }: the scope's opinion of `who` gains the modifier; reverse_add_opinion: `who`'s opinion
	// of the scope. remove_opinion / reverse_remove_opinion take it away. (A `who` that cannot be resolved is unhandled.)
	if(node.block && (key == "add_opinion"sv || key == "reverse_add_opinion"sv || key == "remove_opinion"sv || key == "reverse_remove_opinion"sv)) {
		std::string who, modifier;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "who"sv) who = doc.nodes[part].value;
			else if(doc.nodes[part].key == "modifier"sv) modifier = doc.nodes[part].value;
		}
		std::erase(who, '"');
		std::erase(modifier, '"');
		const auto other = preview_scope_country({&catalog, ctx.country, ctx.year, ctx.province, ctx.root, ctx.from}, who);
		const unsigned self = ctx.province ? (ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u) : ctx.country;
		if(!other || !catalog.opinion_modifiers.contains(modifier)) { ++ctx.unhandled; return; }
		if(!*other || !self || *other == self) return;
		const bool reverse = key.starts_with("reverse_");
		const unsigned holder = reverse ? *other : self, target = reverse ? self : *other;
		if(key.ends_with("add_opinion")) preview_add_opinion(catalog, holder, target, modifier);
		else preview_remove_opinion(catalog, holder, target, modifier);
		return;
	}
	if((key == "country_event"sv || key == "province_event"sv) && node.block) {
		std::string id;
		int days = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "id"sv) id = doc.nodes[part].value;
			else if(doc.nodes[part].key == "days"sv) days = std::atoi(doc.nodes[part].value.c_str());
		}
		const unsigned target = key == "province_event"sv ? (ctx.province < catalog.owners.size() ? catalog.owners[ctx.province] : 0u) : ctx.country;
		const auto due = preview_day(std::min(INT_MAX, int(ctx.today) + std::max(0, days)));
		if(ctx.queued_events && target && target == catalog.player)
			ctx.queued_events->push_back({id, ctx.root ? ctx.root : ctx.country, key == "province_event"sv ? ctx.province : uint16_t(0), due});
		else if(target)
			preview_queue_event(catalog, target, id, ctx.root ? ctx.root : ctx.country, key == "province_event"sv ? ctx.province : uint16_t(0), due);
		return;
	}
	if(node.block && key == "FROM"sv) {
		if(!ctx.from) { ++ctx.unhandled; return; }
		const auto outer_country = ctx.country, outer_root = ctx.root;
		const auto outer_province = ctx.province;
		if(!ctx.root) ctx.root = ctx.country;
		ctx.country = ctx.from;
		ctx.province = 0;
		preview_run_effects(doc, index, ctx);
		ctx.country = outer_country;
		ctx.root = outer_root;
		ctx.province = outer_province;
		return;
	}
	++ctx.unhandled;
	if(preview_unhandled_effects) ++(*preview_unhandled_effects)[key];
}
inline void preview_run_effects(mercator::eu4::script::Document const& doc, uint32_t block, preview_effect_context& ctx) {
	bool previous = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) preview_run_effect(doc, child, ctx, previous);
}
// The event entry for an id, or nullptr.
inline preview_catalog::event_entry const* preview_find_event(preview_catalog const& catalog, std::string_view id) {
	if(const auto at = catalog.country_event_index.find(id); at != catalog.country_event_index.end() && at->second < catalog.country_events.size() &&
			catalog.country_events[at->second].id == id)
		return &catalog.country_events[at->second];
	for(auto const& e : catalog.country_events) if(e.id == id) return &e;
	return nullptr;
}
// An on_action fires for a country (eu4.exe FUN_140943d00 with the on_action's slot): its effects run in the country's
// scope, its `events` whose trigger holds are queued, and one of its `random_events` is picked by weight among those
// whose trigger holds, the id 0 standing for no event (preview_queue_event: the player's window or the AI).
// One on_action-style block (also a disaster's on_monthly, which eu4.exe runs through the same FUN_140943d00).
inline void preview_run_on_action_block(preview_catalog& catalog, uint32_t document, uint32_t block, unsigned country, std::mt19937* dice) {
	const int days = catalog.start_days + int(catalog.today);
	const int year = days >= 0 ? days / 365 : -((-days + 364) / 365);
	const auto valid = [&](std::string const& id) {
		const auto* e = preview_find_event(catalog, id);
		if(!e) return false;
		if(!e->trigger) return true;
		return preview_eval_trigger(*catalog.event_documents[e->document], e->trigger, {&catalog, country, year}) == true;
	};
	{
		const auto keep = catalog.event_documents[document]; // the document outlives effects that load more
		auto const& doc = *keep;
		preview_effect_context ctx{&catalog, country, catalog.today, year, &catalog.pending_events};
		ctx.random = dice;
		bool previous = false;
		for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(node.block && node.key == "events"sv) {
				for(auto item = node.first_child; item; item = doc.nodes[item].next_sibling) {
					const std::string id = doc.nodes[item].key.empty() ? doc.nodes[item].value : doc.nodes[item].key;
					if(valid(id)) preview_queue_event(catalog, country, id, 0, 0, catalog.today);
				}
			} else if(node.block && node.key == "random_events"sv) {
				if(!dice) continue;
				std::vector<std::pair<double, std::string>> choices;
				double total = 0;
				for(auto item = node.first_child; item; item = doc.nodes[item].next_sibling) {
					const double weight = std::atof(doc.nodes[item].key.c_str());
					const std::string id = doc.nodes[item].value;
					if(weight > 0 && (id == "0"sv || valid(id))) { choices.emplace_back(weight, id); total += weight; }
				}
				if(total <= 0) continue;
				double pick = std::uniform_real_distribution<double>(0.0, total)(*dice);
				for(auto const& [weight, id] : choices)
					if((pick -= weight) <= 0) { if(id != "0"sv) preview_queue_event(catalog, country, id, 0, 0, catalog.today); break; }
			} else {
				preview_run_effect(doc, child, ctx, previous);
			}
		}
	}
}
// The special countries eu4.exe keeps in its country list without provinces (gamestate +0x1d08, FUN_14075f110).
inline bool preview_special_startup_tag(std::string_view tag) { return tag == "REB"sv || tag == "PIR"sv || tag == "NAT"sv; }
inline void preview_fire_on_action(preview_catalog& catalog, std::string const& name, unsigned country, std::mt19937* dice) {
	const auto found = catalog.on_actions.find(name);
	if(found == catalog.on_actions.end() || !country || country >= catalog.countries.size()) return;
	++catalog.on_actions_fired[name];
	for(auto const& [document, block] : found->second) preview_run_on_action_block(catalog, document, block, country, dice);
}
// The k-th `option` block of an event (0 when it has fewer).
inline uint32_t preview_event_option(preview_catalog const& catalog, preview_catalog::event_entry const& e, size_t k) {
	auto const& doc = *catalog.event_documents[e.document];
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "option"sv && k-- == 0) return field;
	return 0;
}
// Runs the event's immediate block and its k-th option for a country (and, for a province event, in its province);
// chained events go to the pending queue. Returns the number of effects that were skipped as not handled.
// As eu4.exe's TriggerEvent (FUN_1406f4f40): a fire_only_once event already in the fired set does nothing, and one that
// runs is added to the set at the end (FUN_14077ad40 on gamestate +0x1e70), after its immediate block and option.
inline size_t preview_apply_event_option(preview_catalog& catalog, unsigned country, preview_catalog::event_entry const& e, size_t k, preview_day today, int year,
		unsigned from = 0, uint16_t province = 0, std::function<size_t()> const& choose = {}) {
	if(e.once && std::ranges::find(catalog.fired_once, e.id) != catalog.fired_once.end()) return 0;
	auto const& doc = *catalog.event_documents[e.document];
	std::mt19937 random(uint32_t(today) * 7919u + country + preview_seed_salt);
	preview_effect_context ctx{&catalog, country, today, year, &catalog.pending_events};
	ctx.random = &random;
	ctx.from = from;
	ctx.province = province;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "immediate"sv) preview_run_effects(doc, field, ctx);
	// An AI country chooses its option after the immediate block has run (the options' triggers and ai_chance see what
	// it set: estate_privileges_and_agendas_events.3 offers the estates its immediate block flagged).
	if(choose) k = choose();
	// MERCATOR_EVENT_LOG=<file>: one line per event taken (day, country, event id, option, stability before), for parity work.
	if(const char* log = std::getenv("MERCATOR_EVENT_LOG"); log && country < catalog.countries.size()) {
		static std::ofstream out(log, std::ios::binary);
		out << today << ' ' << catalog.countries[country].tag << ' ' << e.id << ' ' << k << ' ' << catalog.countries[country].stability << "\n";
		out.flush();
	}
	static thread_local std::string stab_event; stab_event = std::string(e.id);
	if(const auto option = preview_event_option(catalog, e, k)) { preview_stab_event = stab_event.c_str(); preview_run_effects(doc, option, ctx); preview_stab_event = ""; }
	// `after` runs once whichever option was chosen.
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling)
		if(doc.nodes[field].block && doc.nodes[field].key == "after"sv) preview_run_effects(doc, field, ctx);
	if(e.once && std::ranges::find(catalog.fired_once, e.id) == catalog.fired_once.end()) catalog.fired_once.push_back(e.id);
	return ctx.unhandled;
}
// Trade companies (FUN_1403ba280): a province can join its owner's trade company when it is not in a state (an area
// owned at the start: catalog.states), not in the HRE, in a trade company region, not already in one, and not in the
// capital's super-region. TRADE_COMPANY_RELIGION_RESTRICTION is 0 in vanilla; the removal cooldown does not arise
// (provinces never leave).
inline bool preview_can_add_trade_company(preview_catalog const& catalog, unsigned country, uint16_t p) {
	if(!country || p >= catalog.owners.size() || catalog.owners[p] != country || p >= catalog.province_profiles.size()) return false;
	auto const& profile = catalog.province_profiles[p];
	if(catalog.states.contains(profile.area_key + "|" + std::to_string(country))) return false;
	if(profile.hre) return false;
	if(p >= catalog.trade_company_region.size() || catalog.trade_company_region[p].empty()) return false;
	// FUN_1409f8620: Wealth of Nations or Dharma (flags 0x14233ff50 / 0x14233ff98, FUN_140cc6140) and not in a colonial region.
	if(std::ranges::find(catalog.active_dlcs, std::string("Wealth of Nations")) == catalog.active_dlcs.end() &&
			std::ranges::find(catalog.active_dlcs, std::string("Dharma")) == catalog.active_dlcs.end()) return false;
	if(p < catalog.in_colonial_region.size() && catalog.in_colonial_region[p]) return false;
	if(p < catalog.in_trade_company.size() && catalog.in_trade_company[p]) return false;
	auto const& c = catalog.countries[country];
	if(c.capital && c.capital < catalog.province_profiles.size() && !profile.superregion_key.empty() &&
			catalog.province_profiles[c.capital].superregion_key == profile.superregion_key) return false;
	return true;
}
// Joining: the province gets the static modifier in_trade_company (province_trade_power_modifier +100%, naval force
// limit +0.5, local_governing_cost +0.25 ...). The governing cost and force limit terms are applied here; trade power
// and institution spread are read in preview_province_trade_power and preview_institution_speed. Missionary strength
// (local) is not modelled.
inline bool preview_add_trade_company(preview_catalog& catalog, unsigned country, uint16_t p) {
	if(!preview_can_add_trade_company(catalog, country, p)) return false;
	if(catalog.in_trade_company.size() < catalog.owners.size()) catalog.in_trade_company.resize(catalog.owners.size(), false);
	catalog.in_trade_company[p] = true;
	for(auto const& [key, value] : catalog.in_trade_company_modifiers) {
		if(key == "local_governing_cost"sv && p < catalog.province_governing_local.size()) catalog.province_governing_local[p] += value;
		if(key == "naval_forcelimit"sv && p < catalog.province_naval_forcelimit.size()) catalog.province_naval_forcelimit[p] += value;
	}
	return true;
}
// Province unrest (FUN_140a07320, the province view's value; FUN_140a075a0 its tooltip): 0 for an unowned province, a
// country in unconditional surrender, or a colony; otherwise the province's local_unrest (its modifiers, +0x2de4) +
// a base value and named temporary unrest (+0x408, +0x418: not simulated, 0) + the owner's global_unrest (+0x645c) +
// unrest_catholic_provinces in a Catholic province (+0x578 of the religion). Of the province's static modifiers
// (inferred from common/static_modifiers, their application is not traced): non_accepted_culture (+2) for a culture the
// owner has not accepted, with non_accepted_culture_republic (-0.5) for a republic; the owner's tolerance of the
// province's religion (own, heretic: same group, heathen), as tolerance (-1 a point) when positive or intolerance
// (-1.25 a point, so +1.25 a point below 0) when negative; separatism (above). Not ported: missionaries,
// suppressing regiments, autonomy changes, harsh treatment. Cultural union: preview_culture_accepted.
// Whether a country accepts a culture: its primary or accepted cultures, or its culture group under a cultural union
// (FUN_1402fc810: with Common Sense, government rank at least CULTURAL_UNION_MIN_RANK 3; without it, development at
// least CULTURAL_UNION_MIN_DEV 1000; two government checks ahead of these, FUN_1407ae9d0 / FUN_1407aea60, and a reform
// field at +0x1420 are not identified).
inline bool preview_culture_accepted(preview_catalog const& catalog, preview_country const& c, std::string const& culture) {
	if(culture.empty() || culture == c.culture_key || std::ranges::find(c.accepted_culture_keys, culture) != c.accepted_culture_keys.end()) return true;
	const bool common_sense = std::ranges::find(catalog.active_dlcs, std::string("Common Sense")) != catalog.active_dlcs.end();
	bool union_ = false;
	if(common_sense) union_ = c.rank >= catalog.defines.get("NCountry.CULTURAL_UNION_MIN_RANK", 3.0);
	else {
		double development = 0;
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] < catalog.countries.size() && &catalog.countries[catalog.owners[q]] == &c)
				development += catalog.province_profiles[q].development[0] + catalog.province_profiles[q].development[1] + catalog.province_profiles[q].development[2];
		union_ = development >= catalog.defines.get("NCountry.CULTURAL_UNION_MIN_DEV", 1000.0);
	}
	return union_ && !c.culture_group_key.empty() && catalog.culture_group_of(culture) == c.culture_group_key;
}
// Separatism (CProvince::GetNationalismTimeOutYears FUN_140a08700, FUN_140a08c10, FUN_140a09080): it runs out
// YEARS_OF_NATIONALISM (30) + the owner's years_of_nationalism (+ local_years_of_nationalism, not tracked) years after
// the owner took the province, counted in calendar years; none while the owner has a core there (the timeout's core
// check, evaluated live). The preview starts it when a peace hands a province over; the history's earlier conquests and
// the timeout's further exceptions (an original owner at +0x460, a colonial condition) are not ported.
inline int preview_separatism_years(preview_catalog const& catalog, uint16_t p) {
	if(p >= catalog.province_conquered_year.size() || catalog.province_conquered_year[p] == INT_MIN || p >= catalog.owners.size()) return 0;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner >= catalog.countries.size() || p >= catalog.province_profiles.size()) return 0;
	auto const& cores = catalog.province_profiles[p].core_countries;
	if(std::ranges::find(cores, owner) != cores.end()) return 0;
	const int timeout = std::max(0, catalog.defines.get_int("NCountry.YEARS_OF_NATIONALISM", 30) + int(preview_country_modifier(catalog.countries[owner], "years_of_nationalism")));
	const int year = (catalog.start_days + int(catalog.today)) / 365;
	return std::max(0, catalog.province_conquered_year[p] + timeout - year);
}
// Government mechanic powers each month: a new ruler resets the powers that ask for it; unfrozen ones grow by
// base_monthly_growth + monthly_<power> (the readme's generated modifier; the monarch_power skill gain is not modelled);
// then the scaled modifiers follow the share between start_value and end_value (reverse: 1 - the share; outside the range
// capped, or 0 with extend_beyond_value = no). A mechanic that is not available (its trigger) or not granted counts as 0.
// Estate loyalty drift (eu4.exe FUN_14037c730 monthly, FUN_1407191a0 rate, FUN_140719280 equilibrium). Equilibrium:
// ESTATE_DEFAULT_LOYALTY (30) + 100 x all_estate_loyalty_equilibrium + 100 x each of the estate's loyalty modifiers
// (estates_preload, when its trigger holds) + the estate's loyalty_modifier blocks whose triggers hold, clamped to 0..100.
// Not here: timed estate loyalty modifiers, privileges' loyalty and ESTATE_DISLIKE_ALLIANCE_ON_VC. Each month loyalty
// moves by (+-ESTATE_LOYALTY_DECAY_BASE_MIN (2) + (BASE_MAX 5 - BASE_MIN) x 0.02 x gap) / 12 towards it, without passing it.
// Undecided triggers count as not holding.
inline double preview_estate_equilibrium(preview_catalog const& catalog, unsigned id, size_t e) {
	auto const& c = catalog.countries[id];
	const int year = int((catalog.start_days + catalog.today) / 365);
	double equilibrium = catalog.defines.get("NCountry.ESTATE_DEFAULT_LOYALTY", 30.0) + 100.0 * preview_country_modifier(c, "all_estate_loyalty_equilibrium");
	if(e < c.estate_keys.size())
		if(const auto terms = catalog.estate_loyalty_terms.find(c.estate_keys[e]); terms != catalog.estate_loyalty_terms.end())
			for(auto const& t : terms->second) {
				if(t.trigger && preview_eval_trigger(*catalog.event_documents[t.document], t.trigger, {&catalog, id, year, 0}) != true) continue;
				equilibrium += t.modifier.empty() ? t.loyalty : 100.0 * preview_country_modifier(c, t.modifier);
			}
	// Held privileges' loyalty (loyalty = 0.1: +10; fitted to the 1445 save's loyalty drift, see the rules doc).
	if(e < c.estate_keys.size())
		for(auto const& held : c.privilege_keys)
			for(auto const& def : catalog.privilege_defs)
				if(def.key == held && def.estate == c.estate_keys[e]) equilibrium += 100.0 * def.loyalty;
	return std::clamp(equilibrium, 0.0, 100.0);
}
// Granting a privilege: the estate's influence (+100 x influence) and land share move, the benefits, penalties and
// max_absolutism apply as country modifiers, and on_granted runs. Not here: conditional_modifier,
// modifier_by_land_ownership, the scaled conditional modifiers, cooldowns and is_valid checks after granting.
inline void preview_grant_privilege(preview_catalog& catalog, unsigned id, preview_catalog::privilege_def const& def) {
	auto& c = catalog.countries[id];
	if(std::ranges::find(c.privilege_keys, def.key) != c.privilege_keys.end()) return;
	c.privilege_keys.push_back(def.key);
	c.privilege_granted[def.key] = int(catalog.today);
	const auto e = size_t(std::ranges::find(c.estate_keys, def.estate) - c.estate_keys.begin());
	if(e < c.estate_influence.size()) c.estate_influence[e] = std::clamp(c.estate_influence[e] + 100.0 * def.influence, 0.0, 100.0);
	if(e < c.estate_land.size() && def.land_share != 0) {
		const double before = c.estate_land[e];
		c.estate_land[e] = std::clamp(c.estate_land[e] + def.land_share, 0.0, 100.0);
		c.crown_land = std::clamp(c.crown_land - def.land_share, 0.0, 100.0);
		preview_estate_land_moved(c, e, before);
	}
	for(auto const& [key, value] : def.modifiers) c.start_modifiers[key] += value;
	if(def.on_granted && def.document < catalog.event_documents.size()) {
		preview_effect_context ctx{&catalog, id};
		preview_run_effects(*catalog.event_documents[def.document], def.on_granted, ctx);
	}
}
// Revoking (the revoke command, vtable 0x141c38df8): the grant undone (influence, land share, modifiers), on_revoked run,
// and the estate's loyalty changed by ESTATE_DROP_LOYALTY_IF_LOST_PRIVILEDGE (-0.2, i.e. -20) + loyalty_change_on_revoked
// (FUN_14037da20). Allowed (FUN_14071f430) when the privilege is held, the estate's loyalty is at least its influence
// (unless allow_free_estate_privilege_revocation), cooldown_years have passed since the grant, and can_revoke holds.
inline bool preview_can_revoke_privilege(preview_catalog const& catalog, unsigned id, preview_catalog::privilege_def const& def) {
	auto const& c = catalog.countries[id];
	if(std::ranges::find(c.privilege_keys, def.key) == c.privilege_keys.end()) return false;
	const auto e = size_t(std::ranges::find(c.estate_keys, def.estate) - c.estate_keys.begin());
	if(preview_country_modifier(c, "allow_free_estate_privilege_revocation") <= 0 && e < c.estate_loyalty.size() && e < c.estate_influence.size() &&
			c.estate_loyalty[e] < std::clamp(c.estate_influence[e], 0.0, 100.0)) return false;
	const auto granted = c.privilege_granted.find(def.key);
	if(int(catalog.today) < (granted != c.privilege_granted.end() ? granted->second : 0) + int(365.0 * def.cooldown_years)) return false;
	if(def.can_revoke && def.document < catalog.event_documents.size()) {
		const preview_trigger_scope scope{&catalog, id, int((catalog.start_days + catalog.today) / 365), 0, id};
		if(preview_eval_trigger(*catalog.event_documents[def.document], def.can_revoke, scope) != true) return false;
	}
	return true;
}
inline void preview_revoke_privilege(preview_catalog& catalog, unsigned id, preview_catalog::privilege_def const& def) {
	auto& c = catalog.countries[id];
	const auto held = std::ranges::find(c.privilege_keys, def.key);
	if(held == c.privilege_keys.end()) return;
	c.privilege_keys.erase(held);
	c.privilege_granted.erase(def.key);
	const auto e = size_t(std::ranges::find(c.estate_keys, def.estate) - c.estate_keys.begin());
	if(e < c.estate_influence.size()) c.estate_influence[e] = std::clamp(c.estate_influence[e] - 100.0 * def.influence, 0.0, 100.0);
	if(e < c.estate_land.size() && def.land_share != 0) {
		const double before = c.estate_land[e];
		c.estate_land[e] = std::clamp(c.estate_land[e] - def.land_share, 0.0, 100.0);
		c.crown_land = std::clamp(c.crown_land + def.land_share, 0.0, 100.0);
		preview_estate_land_moved(c, e, before);
	}
	for(auto const& [key, value] : def.modifiers) c.start_modifiers[key] -= value;
	if(e < c.estate_loyalty.size())
		c.estate_loyalty[e] = std::clamp(c.estate_loyalty[e] + 100.0 * (-0.2 + preview_country_modifier(c, "loyalty_change_on_revoked")), 0.0, 100.0);
	if(def.on_revoked && def.document < catalog.event_documents.size()) {
		preview_effect_context ctx{&catalog, id};
		preview_run_effects(*catalog.event_documents[def.document], def.on_revoked, ctx);
	}
}
inline double preview_technology_cost(preview_catalog const& catalog, unsigned country, size_t tree, int year); // eu4_preview_technology.hpp
inline double preview_core_cost(preview_catalog const& catalog, uint16_t p, unsigned country); // eu4_preview_cores.hpp
inline bool preview_ai_has_core(preview_catalog const& catalog, uint16_t p, unsigned country) {
	return p < catalog.province_profiles.size() &&
		std::ranges::find(catalog.province_profiles[p].core_countries, country) != catalog.province_profiles[p].core_countries.end();
}
// The AI's need for each monarch power (FUN_1400ab1a0), in points: 10 - the ruler's skill; + 1 + the missing ideas of each
// unfinished idea group of that category; - (the years to the next technology level (at most 20), blended toward the years
// to the level after (at most 30) by the stored power / the next level's cost) / 5, military + 2 when that is negative.
// +1 admin for ai_militarist / ai_colonialist, +1 diplomatic for ai_diplomat / ai_capitalist (the AI personality). Not
// here: the power-cost balance (FUN_1401818f0, rounded).
inline std::array<double, 3> preview_ai_power_needs(preview_catalog const& catalog, unsigned id) {
	std::array<double, 3> need{};
	auto const& c = catalog.countries[id];
	for(size_t p = 0; p < 3; ++p) need[p] = 10.0 - (c.ruler.empty() ? 0 : c.ruler_skills[p]);
	for(auto const& choice : c.idea_choices)
		if(choice.group < catalog.idea_groups.size()) {
			auto const& g = catalog.idea_groups[choice.group];
			if(choice.taken < g.idea_keys.size() && g.category < 3) need[g.category] += double(g.idea_keys.size() - choice.taken) + 1.0;
		}
	// The power-cost balance (FUN_1401818f0), admin only: the coring cost / 100 of each owned province the AI would core
	// (FUN_1400b6430; here: no core and not being cored), and with negative stability the stability cost / 100 per point,
	// rounded to whole points.
	{
		double balance = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, id, catalog.province_profiles.size()))
			if(catalog.owners[p] == id && !preview_ai_has_core(catalog, uint16_t(p), id) &&
					!std::ranges::any_of(c.coring, [&](auto const& entry) { return entry.province == p; }))
				balance += preview_core_cost(catalog, uint16_t(p), id) / 100.0;
		if(c.stability < 0) balance += preview_stability_cost(catalog.defines, c) / 100.0 * std::ceil(-c.stability);
		need[0] += std::round(balance);
	}
	if(c.ai_personality == "ai_militarist"sv || c.ai_personality == "ai_colonialist"sv) need[0] += 1.0;
	else if(c.ai_personality == "ai_diplomat"sv || c.ai_personality == "ai_capitalist"sv) need[1] += 1.0;
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(size_t p = 0; p < 3; ++p) {
		auto const& levels = catalog.technologies[p];
		const unsigned next = c.tech[p] + 1;
		const double first = std::min(20.0, next < levels.size() ? double(levels[next].year - year) : 999.0);
		const double second = std::min(30.0, next + 1 < levels.size() ? double(levels[next + 1].year - year) : 999.0);
		const double cost = std::max(1.0, preview_technology_cost(catalog, id, p, year));
		const double r = std::clamp(c.military.power[p] / cost, 0.0, 1.0);
		const double blended = second * r + first * (1.0 - r);
		need[p] -= blended / 5.0;
		if(p == 2 && blended < 0) need[p] += 2.0;
	}
	return need;
}
// The privilege weight (FUN_14009b410): 1 + 2 x loyalty - influence - 2 x land share / 100, + 5 x the privilege's
// country_admin/diplomatic/military_power x the need for that power / 100.
inline double preview_privilege_weight(preview_catalog::privilege_def const& def, std::array<double, 3> const& need) {
	double weight = 1.0 + 2.0 * def.loyalty - def.influence - 2.0 * def.land_share / 100.0;
	static constexpr std::array<char const*, 3> power{"country_admin_power", "country_diplomatic_power", "country_military_power"};
	for(auto const& [key, value] : def.modifiers)
		for(size_t p = 0; p < 3; ++p) if(key == power[p]) weight += 5.0 * value * need[p] / 100.0;
	return weight;
}
// The AI's privilege grants (eu4.exe FUN_1400a00e0, ai.cpp): a privilege of one of the country's estates, not held,
// whose is_valid and can_select hold, scores its ai_will_do (factor x the factors of its holding modifiers) x the weight
// FUN_14009b410 = 1 + 2 x loyalty - influence - 2 x land share / 100, minus ESTATE_PRIVILEGE_LAST_PENALTY (3) when it would
// fill the estate's last slot. The estate must hold fewer than min(ESTATE_MAX_PRIVILEGES 6, its slots) and stay under
// ESTATE_MAX_WANTED_INFLUENCE (73) and ESTATE_MIN_WANTED_CROWNLAND (33) (FUN_14009b330). The best score above
// ESTATE_PRIVILEGE_GRANT_THRESHOLD (9.99) is granted, and the pass repeats (EU4 grants one a day from the country's day of
// a 64-day cycle; the saves show the first grants on 1444.11.12-15). The weight's monarch power term is
// preview_privilege_weight's. Not here: the slot modifiers. Revoking is below. Undecided conditions count as not holding.
// An ai_will_do block's weight: factor x the factor of each modifier whose conditions hold (undecided: not held).
inline double preview_ai_will_do(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope) {
	if(!block) return 0;
	double will = 1;
	for(auto f = doc.nodes[block].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& fn = doc.nodes[f];
		if(!fn.block && fn.key == "factor"sv) will *= std::atof(fn.value.c_str());
		else if(fn.block && fn.key == "modifier"sv) {
			double factor = 1;
			for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
				if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
			if(preview_eval_trigger(doc, f, scope) == true) will *= factor;
		}
	}
	return will;
}
// The calendar year (as preview_calendar_year in eu4_preview_institutions.hpp, which includes this file).
inline int preview_scripted_function_year(preview_catalog const& catalog) {
	const int days = catalog.start_days + int(catalog.today);
	return days >= 0 ? days / 365 : -((-days + 364) / 365);
}
// A scripted function (common/scripted_functions; eu4.exe FUN_140acccf0 / FUN_140acd150): true when it is missing or has
// no conditions; otherwise false at the first condition whose potential holds (all its triggers) and whose allow does
// not, with that condition's tooltip key in `failed_tooltip`. Country functions run with ROOT = the country; province
// functions with ROOT = the province and FROM = the country (preview_scripted_function_province).
inline bool preview_scripted_function(preview_catalog const& catalog, std::string const& name, preview_trigger_scope const& scope,
		std::string const** failed_tooltip = nullptr) {
	const auto found = catalog.scripted_functions.find(name);
	if(found == catalog.scripted_functions.end()) return true;
	auto const& doc = *catalog.event_documents[found->second.document];
	for(auto const& condition : found->second.conditions) {
		if(condition.potential && preview_eval_trigger(doc, condition.potential, scope) != true) continue;
		if(condition.allow && preview_eval_trigger(doc, condition.allow, scope) != true) {
			if(failed_tooltip) *failed_tooltip = &condition.tooltip;
			return false;
		}
	}
	return true;
}
inline bool preview_scripted_function_province(preview_catalog const& catalog, std::string const& name, uint16_t province, unsigned country,
		std::string const** failed_tooltip) {
	if(!catalog.scripted_functions.contains(name)) return true;
	const unsigned owner = province < catalog.owners.size() ? catalog.owners[province] : 0;
	preview_trigger_scope scope{&catalog, owner, preview_scripted_function_year(catalog), province};
	scope.from = country;
	scope.root_province = province;
	return preview_scripted_function(catalog, name, scope, failed_tooltip);
}
inline bool preview_scripted_function_country(preview_catalog const& catalog, std::string const& name, unsigned country, std::string const** failed_tooltip) {
	if(!catalog.scripted_functions.contains(name)) return true;
	return preview_scripted_function(catalog, name, preview_trigger_scope{&catalog, country, preview_scripted_function_year(catalog)}, failed_tooltip);
}
// An action's absolutism in the current age (FUN_14008cd10, applied by FUN_1402a0a20): the age's absolutism block
// gives the change per action (harsh_treatment, stability, strengthen_government, war_exhaustion,
// increase/decrease_autonomy_command, automatic/manual_seat_in_parliament, debase_currency,
// execute_rebel_acceptance_command) x `multiplier` / 1000 (1 for every caller but debasing, which multiplies by its
// charges inline in FUN_1405d4900). With a province (the autonomy and seat actions) the change is scaled by its
// development / 20. Absolutism stays within 0 and max_absolutism. eu4.exe skips it under a session setting
// (FUN_1407ae860, not identified).
inline void preview_absolutism_action(preview_catalog& catalog, unsigned country, std::string_view action, uint16_t province,
		int64_t multiplier) {
	if(!country || country >= catalog.countries.size() || !catalog.current_age_index || catalog.current_age_index > catalog.age_defs.size()) return;
	auto const& actions = catalog.age_defs[catalog.current_age_index - 1].absolutism_actions;
	const auto found = std::ranges::find(actions, action, &std::pair<std::string, int64_t>::first);
	if(found == actions.end()) return;
	int64_t change = found->second * multiplier / 1000;
	if(province && province < catalog.province_profiles.size()) {
		auto const& d = catalog.province_profiles[province].development;
		const int64_t development = int64_t(d[0] + d[1] + d[2]) * 1000;
		change = development * 1000 / 20000 * change / 1000;
	}
	auto& c = catalog.countries[country];
	c.absolutism = std::clamp(c.absolutism + double(change) / 1000.0, 0.0, std::max(0.0, preview_country_modifier(c, "max_absolutism")));
}
// The AI's missions (eu4.exe FUN_1400a32f0 in the AI tick, on the days whose day of the month equals the country's index
// modulo 15): every mission of the country's tree that can be completed (FUN_1408d4fc0: not completed, its
// required_missions completed, its trigger holding) is completed (a complete-mission command each, so missions that
// only become available through these wait for the next pass). 1445 save: 38 countries hold thriving_arms_industry
// from the generic build_army_mission (army_size_percentage = 1), taken between 1444.11.22 and 1445.2.2.
// A mission's prerequisites (its required_missions) are all completed: EU4 draws the others greyed.
inline bool preview_mission_unlocked(preview_country const& c, preview_mission_cell const& m) {
	return std::ranges::all_of(m.required_keys, [&](std::string const& key) {
		return std::ranges::any_of(c.missions, [&](auto const& other) { return other.key == key && other.completed; });
	});
}
// A mission can be completed (FUN_1408d4fc0): not completed, its required missions completed, its trigger holding.
inline bool preview_mission_ready(preview_catalog const& catalog, unsigned country, size_t index, int year) {
	if(!country || country >= catalog.countries.size() || index >= catalog.countries[country].missions.size()) return false;
	auto const& c = catalog.countries[country];
	auto const& m = c.missions[index];
	if(m.completed || m.key.empty() || !m.trigger || !preview_mission_unlocked(c, m)) return false;
	const preview_trigger_scope scope{&catalog, country, year};
	return preview_eval_trigger(*catalog.event_documents[m.document], m.trigger, scope) == true;
}
// Completes a mission (the complete-mission command, for the player's button and the AI): marks it and runs its effect,
// with a random stream from the day and the country.
inline void preview_complete_mission(preview_catalog& catalog, unsigned country, size_t index, preview_day today, int year) {
	auto& m = catalog.countries[country].missions[index];
	m.completed = true;
	if(static const bool mission_debug = std::getenv("MERCATOR_CLAIM_DEBUG") != nullptr; mission_debug) {
		size_t units = 0;
		for(auto const& army : catalog.armies) if(army.owner == country && !army.navy) units += army.units.size();
		std::fprintf(stderr, "mission %s %s day %d regiments %zu force_limit %.2f\n", catalog.countries[country].tag.c_str(), m.key.c_str(), int(today), units,
			catalog.countries[country].economy.land_force_limit);
	}
	if(!m.effect) return;
	std::mt19937 random(uint32_t(today) * 7919u + country + preview_seed_salt);
	preview_effect_context ctx{&catalog, country, today, year, &catalog.pending_events};
	ctx.random = &random;
	preview_stab_event = m.key.c_str(); // names the mission in the MERCATOR_STAB_DEBUG / MERCATOR_CLAIM_DEBUG lines
	preview_run_effects(*catalog.event_documents[m.document], m.effect, ctx);
	preview_stab_event = "";
}
// The AI's missions whose conditions hold (only reads the game).
inline std::vector<size_t> preview_ai_ready_missions(preview_catalog const& catalog, unsigned country, int year) {
	std::vector<size_t> ready;
	if(!country || country >= catalog.countries.size() || !catalog.countries[country].owned) return ready;
	for(size_t i = 0; i < catalog.countries[country].missions.size(); ++i)
		if(preview_mission_ready(catalog, country, i, year)) ready.push_back(i);
	return ready;
}
inline void preview_ai_missions(preview_catalog& catalog, unsigned country, preview_day today, int year) {
	for(const auto i : preview_ai_ready_missions(catalog, country, year)) preview_complete_mission(catalog, country, i, today, year);
}
// The AI's wanted provinces, mission term (eu4.exe FUN_140183420 in the strategy update; FUN_14017e630 adds to the
// list behind the save's conquer_prov). For every mission of the country's tree whose required missions are completed and
// which is not, its ai_weight (factor x the factors of its holding modifiers; 1 without an ai_weight block) is handed to each
// condition of its trigger (the conditions' vtable +0x58: FUN_140be79a0 for province-id conditions, FUN_140be93e0 in a
// province scope; each adds its province when the condition fails for the AI). Mercator counts:
// - `<id> = { ... }` and `owns` / `owns_core_province` / `controls` / `owns_or_non_sovereign_subject_of = <id>`: the province,
//   when the AI does not own it;
// - `<area> = { ... }`: each of the area's provinces where an `owned_by` / `controlled_by` / `country_or_non_sovereign_subject_holds`
//   / `religion` / `culture` = ROOT child does not hold (Makassar, animist, wants Borneo's Sunni provinces);
// - if / else_if / else (inferred): an `if` body is always visited, an `else_if` only when its limit holds and no earlier one's
//   did, `else` when none did (Makassar on Sulawesi: Borneo, the chain's `if`, and Sulawesi, not Sumatra).
// Unowned provinces and the AI's own are left out; values add up per province. Against the 1444 save at 2 days
// (MERCATOR_WANT_AT_DUMP): value-1 entries 1,531 of 1,788 exact, value-2 197 of 278, 174 provinces listed that the save lacks.
// The province score (preview_ai_province_score, below) fills the rest of the list.
// The AI's province score (eu4.exe FUN_140187c00, run over every province by CalcObjectives FUN_140187ad0 into the
// conquer_prov list; docs/EU4_AI_TRACE.md "The province score FUN_140187c00"), x 1000, the value round(total / 1000).
// Ported terms (militarist "mil", balanced "bal", capitalist, diplomat, colonialist from the strategy's personality):
// - a core of the AI: +100000 (+150000 mil or bal); a province of an ally (FUN_1403c4e90, taken as the alliance list): 0;
//   -50000 for each other core holder allied to the AI (FUN_1403739f0);
// - neighbours owned by the AI: +20000 (+40000 mil), +20000 when one lies in the capital's area; neighbours in more than
//   one area: +50000, or +500000 when one is the capital's area and the owner is not the AI's subject;
// - a sea neighbour touching the AI's land counts as reach (the coastal flag), and a neighbour of the owner's that borders
//   the AI as an inland reach;
// - a claim: +40000 (+60000 mil), not for capitalist or diplomat, nor against an ally;
// - bordering, or reach with 200 development: mil +20000 when near the AI's capital, colonialist +20000 when far;
// - a coastal province (+0x22a & 2) with reach or a border: +10000 / +20000, gated by FUN_140b593b0 (not identified;
//   taken as closed, see below);
// - each subject holding a core or claim on it: +10000 (+20000 mil or bal), +20000 more for a core;
// - with a border or reach: a rival owner (or its overlord) +20000 (+40000 mil or bal); for mil, bal near the capital or
//   colonialist far from it: +30000 / +20000 by the province's +0x440 (not the trade node; taken as not holding), another
//   religion group +20000 (+40000 mil);
// - far from both capitals: (s - 50000) / 10; then 0 below 1; a rival owner +20000;
// - bordering: + base tax x 2 x 1000 (FUN_140a0d6b0), + 20000 per neighbour of an unidentified type (taken as none);
// - x 1.5 (see below).
// "Far" (FUN_1409fabe0) is taken as another continent. Not ported (each taken as neutral): Rome and the holy sites, the
// HRE and emperor terms, capitals' penalties, the religion-count, trade-company and centre-of-trade terms, the
// core-creation cost, the stronger-owner, relation and truce terms, discovery. A gate is missing: England in the
// 1444 save scores none of its bordering provinces, and the save's lists are shorter (1,878 entries listed here that the
// save lacks). Against England1444_11_13 (save personalities), conquer_prov exact 1,791 -> 1,924 of 5,534.
inline int preview_ai_province_score(preview_catalog const& catalog, unsigned ai, uint16_t p) {
	if(p >= catalog.owners.size() || p >= catalog.province_profiles.size()) return 0;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner == ai || catalog.province_profiles[p].kind != preview_province_kind::land) return 0;
	auto const& a = catalog.countries[ai];
	auto const& o = catalog.countries[owner];
	auto const& prof = catalog.province_profiles[p];
	const auto& pers = a.ai_personality;
	const bool mil = pers == "ai_militarist"sv, bal = pers == "ai_balanced"sv, capi = pers == "ai_capitalist"sv,
		dip = pers == "ai_diplomat"sv, col = pers == "ai_colonialist"sv;
	const auto in = [](auto const& v, unsigned x) { return std::ranges::find(v, x) != v.end(); };
	const auto allied = [&](unsigned x) { return in(a.allies, x); };
	if(allied(owner)) return 0;
	const bool core = in(prof.core_countries, ai), claim = in(prof.claim_countries, ai);
	const auto area_of = [&](uint16_t q) { return q < catalog.areas.size() ? catalog.areas[q] : uint16_t(0); };
	const auto water = [&](uint16_t q) { return q < catalog.water_province.size() && catalog.water_province[q]; };
	const auto continent = [&](uint16_t q) { return q < catalog.province_profiles.size() ? catalog.province_profiles[q].continent : 0u; };
	const bool far_ai = a.capital && continent(p) != continent(a.capital);
	const bool far_owner = o.capital && continent(p) != continent(o.capital);
	int s = 0;
	// MERCATOR_CONQ_TERMS: the terms, written to stderr as `cterm AI province name:value ...`.
	static const bool terms_debug = std::getenv("MERCATOR_CONQ_TERMS") != nullptr;
	std::string terms;
	int last = 0;
	const auto mark = [&](char const* name) { if(terms_debug && s != last) { terms += ' '; terms += name; terms += ':'; terms += std::to_string(s - last); } last = s; };
	if(core) s += (mil || bal) ? 150000 : 100000;
	else for(const auto x : prof.core_countries) if(x != ai && allied(x)) s -= 50000;
	mark("core");
	// Neighbours.
	int own_neighbours = 0;
	bool capital_area = false, reach = false, inland_reach = false;
	std::vector<uint16_t> areas;
	const auto borders_ai = [&](uint16_t q) {
		if(q >= catalog.neighbors.size()) return false;
		for(const auto r : catalog.neighbors[q]) if(r < catalog.owners.size() && catalog.owners[r] == ai) return true;
		return false;
	};
	if(p < catalog.neighbors.size())
		for(const auto q : catalog.neighbors[p]) {
			if(q >= catalog.owners.size()) continue;
			if(!water(q) && catalog.owners[q] == ai) {
				++own_neighbours;
				if(std::ranges::find(areas, area_of(q)) == areas.end()) areas.push_back(area_of(q));
				if(a.capital && area_of(q) == area_of(a.capital)) capital_area = true;
				continue;
			}
			if(reach || !borders_ai(q)) continue;
			if(water(q)) reach = true;
			else if(catalog.owners[q] == owner) inland_reach = true;
		}
	const bool border = own_neighbours > 0;
	if(border) {
		s += mil ? 40000 : 20000;
		if(capital_area) s += 20000;
	}
	mark("border");
	if(areas.size() > 1) s += capital_area && o.overlord != ai ? 500000 : 50000;
	mark("areas");
	if(claim && !capi && !dip) s += mil ? 60000 : 40000;
	mark("claim");
	if(border || (reach && a.total_development >= 200)) {
		if(mil && !far_ai) s += 20000;
		if(col && far_ai) s += 20000;
	}
	mark("milcol");
	// The coastal term (+0x22a & 2 with a border or reach: +10000 / +20000) is gated by FUN_140b593b0 (not identified); taken
	// as not holding: with it, 236 of the England1444_11_13 values were 20000 too high.
	mark("coast");
	// Subjects' cores and claims.
	if(o.overlord != ai)
		for(unsigned x = 1; x < catalog.countries.size(); ++x) {
			if(catalog.countries[x].overlord != ai || !catalog.countries[x].owned) continue;
			const bool xc = in(prof.core_countries, x);
			if(!xc && !in(prof.claim_countries, x)) continue;
			s += (mil || bal) ? 20000 : 10000;
			if(xc) s += 20000;
		}
	mark("subjects");
	const auto rival = [&](unsigned x) { return std::ranges::any_of(a.rivals, [&](auto const& r) { return r.first == x; }); };
	if(border || reach || (inland_reach && a.total_development >= 200 && (mil || bal))) {
		if(rival(owner) || (o.overlord && rival(o.overlord))) s += (mil || bal) ? 40000 : 20000;
		mark("rivalT");
		if(mil || (bal && !far_ai) || (col && far_ai)) {
			const uint16_t node = prof.trade_node_index;
			const uint16_t home = a.capital && a.capital < catalog.province_profiles.size() ? catalog.province_profiles[a.capital].trade_node_index : 0;
			// +0x440 == the AI's +0x1228: +30000, else FUN_1402fc3e0: +20000. +0x440 is not the trade node (as the trade node,
			// 224 values were 30000 too high); not identified, taken as not holding.
			(void)node; (void)home;
			mark("tradeT");
			if(catalog.religion_group_of(o.religion_key) != catalog.religion_group_of(a.religion_key)) s += mil ? 40000 : 20000;
		}
	}
	mark("reachblock");
	if(far_owner && far_ai) s = (s - 50000) * 1000 / 10000;
	mark("far");
	if(s < 1) return 0;
	if(rival(owner)) s += 20000;
	mark("rival2");
	if(border) {
		// + 20000 for each neighbour of type 1 (the list's +0x1c): not identified, taken as none.
		// FUN_140a0d6b0(province): the base tax (England1444_11_13: a 3-development province 2000, a 9-development one 6000).
		s += 2 * 1000 * prof.development[0];
	}
	mark("dev");
	// x 1.5 when the game's per-country table (+0x2220, indexed by the country and the province's +0xe8 +0x120) holds, else
	// x 0.5; taken as holding: 1,473 of the 1,886 England1444_11_13 values of AIs under the 400 ceiling are multiples of 3.
	s = int(int64_t(s) * 1500 / 1000);
	const int v = (s < 0 ? s - 500 : s + 500) / 1000;
	if(terms_debug) std::fprintf(stderr, "cterm %s %d%s reach:%d border:%d\n", a.tag.c_str(), int(prof.original_id), terms.c_str(), int(reach), int(border));
	return v > 0 ? v : 0;
}
inline void preview_ai_mission_wants(preview_catalog& catalog, unsigned country, int year) {
	if(!country || country >= catalog.countries.size() || !catalog.countries[country].owned) return;
	// EU4 province id -> Mercator's (fixed after the import; built once, not per country and month).
	auto& by_original = catalog.province_by_original;
	if(by_original.empty())
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) by_original.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
	auto& c = catalog.countries[country];
	std::unordered_map<uint16_t, int> wanted;
	const auto done = [&](std::string const& key) {
		return std::ranges::any_of(c.missions, [&](auto const& m) { return m.key == key && m.completed; });
	};
	const preview_trigger_scope scope{&catalog, country, year};
	const auto candidate = [&](size_t p) { return p < catalog.owners.size() && catalog.owners[p] && catalog.owners[p] != country; };
	for(auto const& m : c.missions) {
		if(m.completed || m.key.empty() || !m.trigger || !std::ranges::all_of(m.required_keys, done)) continue;
		auto const& doc = *catalog.event_documents[m.document];
		const int weight = m.ai_weight ? int(preview_ai_will_do(doc, m.ai_weight, scope)) : 1;
		if(weight <= 0) continue;
		std::unordered_set<uint16_t> named;
		const auto add_original = [&](unsigned id) { if(const auto f = by_original.find(id); f != by_original.end()) named.insert(f->second); };
		const auto walk = [&](auto&& self, uint32_t node) -> void {
			bool chain_taken = false;
			for(auto child = doc.nodes[node].first_child; child; child = doc.nodes[child].next_sibling) {
				auto const& n = doc.nodes[child];
				if(n.block && (n.key == "if"sv || n.key == "else_if"sv || n.key == "else"sv)) {
					uint32_t limit = 0;
					for(auto f = n.first_child; f; f = doc.nodes[f].next_sibling) if(doc.nodes[f].block && doc.nodes[f].key == "limit"sv) limit = f;
					const bool holds = n.key == "else"sv ? !chain_taken : (!limit || preview_eval_trigger(doc, limit, scope) == true);
					if(n.key == "if"sv) { chain_taken = holds; self(self, child); }
					else if(holds && !chain_taken) { chain_taken = true; self(self, child); }
					continue;
				}
				if(n.block && n.key == "limit"sv) continue;
				if(n.block && n.key.ends_with("_area")) {
					auto const& places = preview_places(catalog);
					const auto place = places.find(n.key);
					if(place == places.end()) continue;
					for(const size_t p : place->second) {
						if(catalog.province_profiles[p].area_key != n.key || !candidate(p)) continue;
						auto inner = scope;
						inner.root = country;
						inner.province = uint16_t(p);
						bool add = false;
						for(auto f = n.first_child; f && !add; f = doc.nodes[f].next_sibling) {
							auto const& x = doc.nodes[f];
							if(x.block || x.value != "ROOT"sv) continue;
							if(x.key == "owned_by"sv || x.key == "controlled_by"sv || x.key == "country_or_non_sovereign_subject_holds"sv || x.key == "religion"sv || x.key == "culture"sv)
								add = preview_eval_trigger_node(doc, f, inner) != true;
						}
						if(add) named.insert(uint16_t(p));
					}
					continue;
				}
				if(!n.key.empty() && std::isdigit(static_cast<unsigned char>(n.key[0]))) {
					if(n.block) add_original(unsigned(std::atoi(n.key.c_str())));
					continue;
				}
				if(!n.block && (n.key == "owns"sv || n.key == "owns_core_province"sv || n.key == "controls"sv || n.key == "owns_or_non_sovereign_subject_of"sv) &&
						!n.value.empty() && std::isdigit(static_cast<unsigned char>(n.value[0]))) {
					add_original(unsigned(std::atoi(n.value.c_str())));
					continue;
				}
				if(n.block) self(self, child);
			}
		};
		walk(walk, m.trigger);
		for(const auto p : named)
			if(candidate(p)) wanted[p] += weight;
	}
	// The province score (preview_ai_province_score) over the provinces that can score: cores, claims, the neighbours of
	// the AI's land and of the seas it touches, and its subjects' cores and claims.
	// The mission entries keep their values (England1444_11_13: they stay 1 and 2 in lists at the 400 ceiling); the scored
	// provinces are merged on their own.
	std::vector<std::pair<uint16_t, int>> scored;
	{
		std::vector<char> seen(catalog.province_profiles.size(), 0);
		const auto consider = [&](uint16_t q) {
			if(q >= seen.size() || seen[q] || wanted.contains(q)) return;
			seen[q] = 1;
			if(const int v = preview_ai_province_score(catalog, country, q); v > 0) scored.push_back({q, v});
		};
		for(size_t q = 1; q < catalog.province_profiles.size(); ++q) {
			auto const& prof = catalog.province_profiles[q];
			if(std::ranges::find(prof.core_countries, country) != prof.core_countries.end() ||
					std::ranges::find(prof.claim_countries, country) != prof.claim_countries.end()) consider(uint16_t(q));
		}
		for(const size_t q : preview_provinces_of(catalog.owners, country, catalog.neighbors.size())) {
			for(const auto r : catalog.neighbors[q]) {
				consider(r);
				if(r < catalog.water_province.size() && catalog.water_province[r] && r < catalog.neighbors.size())
					for(const auto t : catalog.neighbors[r]) consider(t);
			}
		}
	}
	// The strategy lists' merge (FUN_14017fc00) on the scored provinces: a first value above 400 becomes 400 and every other
	// v round(v x 1000 / f), f = top x 1000 x 1000 / 400000 (143 of the 593 AIs in England1444_11_13 are at 400).
	std::ranges::sort(scored, [](auto const& a, auto const& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
	if(!scored.empty() && scored.front().second > 400) {
		const int64_t f = int64_t(scored.front().second) * 1000 * 1000 / 400000;
		scored.front().second = 400;
		for(size_t i = 1; i < scored.size(); ++i) {
			int64_t w = int64_t(scored[i].second) * 1000 * 1000 / f;
			w += w < 0 ? -500 : 500;
			scored[i].second = int(w / 1000);
		}
	}
	c.ai_scored.clear();
	for(auto const& [q, v] : scored) if(v > 0) c.ai_scored.push_back({q, v});
	c.ai_wanted.assign(wanted.begin(), wanted.end());
	std::ranges::sort(c.ai_wanted, [](auto const& a, auto const& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
}
// The AI's decisions (eu4.exe FUN_1400b5e10, from the AI tick FUN_1400b0fa0 once a month: on the day of the month equal
// to the country's index modulo the month's length). Unless the player changed its AI settings (FUN_1409d45a0), the
// country walks the decisions in load order and takes the first whose potential and allow hold and whose ai_will_do
// (FUN_140487f60: the factor x each holding modifier's factor, in thousandths) is at least 1/1000; at most one a month.
// The decision also must not be on a list at country +0xe0 (not identified; taken as empty). Triggers Mercator cannot
// decide count as not holding. 1445 save: 49 of 56 Muslim countries whose ruler has DIP >= 3 hold sect_practices
// (denouncement_of_sect_practices), none of the others.
// The decision the AI takes this month (its index), or -1: only reads the catalog, so it can run for many countries at once.
inline int preview_ai_pick_decision(preview_catalog const& catalog, unsigned country, int year) {
	if(!country || country >= catalog.countries.size() || !catalog.countries[country].owned) return -1;
	const preview_trigger_scope scope{&catalog, country, year};
	for(auto const& d : catalog.decisions) {
		if(!d.effect || !d.ai_will_do) continue;
		auto const& doc = *catalog.event_documents[d.document];
		const auto begin = preview_trigger_profile_on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
		const bool potential = !d.potential || preview_eval_trigger(doc, d.potential, scope) == true;
		const bool allowed = potential && (!d.allow || preview_eval_trigger(doc, d.allow, scope) == true);
		if(preview_trigger_profile_on) {
			auto& entry = preview_trigger_profile["decision " + d.key + (potential ? " (potential holds)" : "")];
			entry.first += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
			++entry.second;
		}
		if(!allowed) continue;
		if(preview_ai_will_do(doc, d.ai_will_do, scope) < 0.001) continue;
		return int(&d - catalog.decisions.data());
	}
	return -1;
}
inline void preview_ai_take_decision(preview_catalog& catalog, unsigned country, size_t which, preview_day today, int year) {
	auto const& d = catalog.decisions[which];
	std::mt19937 random(uint32_t(today) * 7919u + country + preview_seed_salt);
	preview_effect_context ctx{&catalog, country, today, year, &catalog.pending_events};
	ctx.random = &random;
	preview_run_effects(*catalog.event_documents[d.document], d.effect, ctx);
	catalog.decisions_taken.emplace_back(country, which);
}
// The player's execute button on the decisions page: the decision is taken when its potential and allow hold now (the
// page enables the button by the same two triggers); ai_will_do is the AI's choice and does not apply. The effect runs
// as the AI's does. Returns whether it was taken.
inline bool preview_player_take_decision(preview_catalog& catalog, unsigned country, size_t which, preview_day today, int year) {
	if(!country || country >= catalog.countries.size() || !catalog.countries[country].owned || which >= catalog.decisions.size()) return false;
	auto const& d = catalog.decisions[which];
	if(!d.effect) return false;
	auto const& doc = *catalog.event_documents[d.document];
	const preview_trigger_scope scope{&catalog, country, year};
	if(d.potential && preview_eval_trigger(doc, d.potential, scope) != true) return false;
	if(d.allow && preview_eval_trigger(doc, d.allow, scope) != true) return false;
	preview_ai_take_decision(catalog, country, which, today, year);
	return true;
}
// Decision coverage audit (MERCATOR_DECISION_AUDIT): for each decision, the first country whose potential holds (else
// the first where it is not known to fail), its allow there, and running its effect for that country (on the catalog
// given, so the caller passes a copy). Records the conditions Mercator left undecided and the effects it did not handle.
// Only the branches taken are visited, so an effect behind an if/limit that did not hold is not checked.
struct preview_decision_audit_row {
	std::string key;
	unsigned country = 0;
	std::optional<bool> potential, allow;
	std::map<std::string, size_t> undecided, unhandled;
};
inline std::vector<preview_decision_audit_row> preview_audit_decisions(preview_catalog& catalog, int year) {
	std::vector<preview_decision_audit_row> rows;
	auto* const saved_undecided = preview_undecided_keys;
	auto* const saved_unhandled = preview_unhandled_effects;
	for(size_t which = 0; which < catalog.decisions.size(); ++which) {
		auto const& d = catalog.decisions[which];
		auto& row = rows.emplace_back();
		row.key = d.key;
		if(d.document >= catalog.event_documents.size()) continue;
		auto const& doc = *catalog.event_documents[d.document];
		unsigned maybe = 0;
		for(unsigned id = 1; id < catalog.countries.size() && !row.country; ++id) {
			if(!catalog.countries[id].owned) continue;
			const auto potential = d.potential ? preview_eval_trigger(doc, d.potential, preview_trigger_scope{&catalog, id, year}) : std::optional<bool>(true);
			if(potential == true) { row.country = id; row.potential = true; }
			else if(!potential && !maybe) maybe = id;
		}
		if(!row.country && maybe) { row.country = maybe; row.potential = std::nullopt; }
		else if(!row.country) { row.potential = false; continue; }
		std::unordered_map<std::string, size_t> undecided, unhandled;
		preview_undecided_keys = &undecided;
		if(d.potential) preview_eval_trigger(doc, d.potential, preview_trigger_scope{&catalog, row.country, year});
		row.allow = d.allow ? preview_eval_trigger(doc, d.allow, preview_trigger_scope{&catalog, row.country, year}) : std::optional<bool>(true);
		preview_undecided_keys = nullptr;
		preview_unhandled_effects = &unhandled;
		if(d.effect) preview_ai_take_decision(catalog, row.country, which, catalog.today, year);
		preview_unhandled_effects = nullptr;
		row.undecided.insert(undecided.begin(), undecided.end());
		row.unhandled.insert(unhandled.begin(), unhandled.end());
	}
	preview_undecided_keys = saved_undecided;
	preview_unhandled_effects = saved_unhandled;
	return rows;
}
// Policies (common/policies). Enacting (eu4.exe FUN_140958e10): refused when the policy is active already
// (ALREADY_HAS_POLICY), when its conditions do not hold (potential and allow here), or when the category's active
// policies have reached its possible number (MAX_POLICIES_ALREADY, preview_policies_possible). Repealing
// (FUN_1409594d0): refused until NCountry.MINIMUM_POLICY_TIME years (365 days each: eu4.exe's 8,760 hours) after it
// was enacted (NOT_CANCEL_POLICY_UNTIL). The policy's modifiers hold while it is active; effect runs on enacting,
// removed_effect on repealing. The monthly cost is preview_policy_cost.
inline std::string_view preview_policy_refusal(preview_catalog const& catalog, unsigned country, size_t which, int year) {
	if(!country || country >= catalog.countries.size() || which >= catalog.policies.size()) return "NO_POLICY_AVAILABLE";
	auto const& k = catalog.countries[country];
	auto const& p = catalog.policies[which];
	if(std::ranges::any_of(k.active_policies, [&](auto const& a) { return a.policy == which; })) return "ALREADY_HAS_POLICY";
	auto const& doc = *catalog.event_documents[p.document];
	const preview_trigger_scope scope{&catalog, country, year};
	if(p.potential && preview_eval_trigger(doc, p.potential, scope) != true) return "NO_POLICY_AVAILABLE";
	if(p.allow && preview_eval_trigger(doc, p.allow, scope) != true) return "NO_POLICY_AVAILABLE";
	if(preview_policies_active(k, p.category) >= preview_policies_possible(catalog.defines, k, p.category)) return "MAX_POLICIES_ALREADY";
	return {};
}
// The policy's allow conditions as the decision tooltip lists them (preview_decision_tooltip's format).
inline std::wstring preview_policy_requirements(preview_catalog const& catalog, size_t which, unsigned country, int year) {
	auto const& p = catalog.policies[which];
	auto const& doc = *catalog.event_documents[p.document];
	const preview_trigger_scope scope{&catalog, country, year, 0, country};
	std::wstring out = L"Requirements:";
	for(auto child = p.allow ? doc.nodes[p.allow].first_child : 0u; child; child = doc.nodes[child].next_sibling) {
		auto const& n = doc.nodes[child];
		const auto held = preview_eval_trigger_node(doc, child, scope);
		out += held ? (*held ? L"\n  (yes) " : L"\n  (no) ") : L"\n  (unknown) ";
		out += preview_script_text(n.key) + (n.block ? std::wstring(L" = { ... }") : L" = " + preview_script_text(n.value));
	}
	return out;
}
inline bool preview_enact_policy(preview_catalog& catalog, unsigned country, size_t which, int year) {
	if(!preview_policy_refusal(catalog, country, which, year).empty()) return false;
	auto& k = catalog.countries[country];
	auto const& p = catalog.policies[which];
	k.active_policies.push_back({uint16_t(which), p.category, int32_t(catalog.today)});
	for(auto const& [key, value] : p.modifiers) k.start_modifiers[key] += value;
	if(p.effect) {
		std::mt19937 random(uint32_t(catalog.today) * 7919u + country + preview_seed_salt);
		preview_effect_context ctx{&catalog, country, catalog.today, year, &catalog.pending_events};
		ctx.random = &random;
		preview_run_effects(*catalog.event_documents[p.document], p.effect, ctx);
	}
	return true;
}
// The day a policy may be repealed from, or -1 when it is not active.
inline int preview_policy_repeal_day(preview_catalog const& catalog, preview_country const& k, size_t which) {
	for(auto const& a : k.active_policies)
		if(a.policy == which) return a.day + int(catalog.defines.get("NCountry.MINIMUM_POLICY_TIME", 10) * 365);
	return -1;
}
inline bool preview_repeal_policy(preview_catalog& catalog, unsigned country, size_t which, int year) {
	if(!country || country >= catalog.countries.size() || which >= catalog.policies.size()) return false;
	auto& k = catalog.countries[country];
	const int from = preview_policy_repeal_day(catalog, k, which);
	if(from < 0 || int(catalog.today) < from) return false;
	auto const& p = catalog.policies[which];
	std::erase_if(k.active_policies, [&](auto const& a) { return a.policy == which; });
	for(auto const& [key, value] : p.modifiers) k.start_modifiers[key] -= value;
	if(p.removed_effect) {
		std::mt19937 random(uint32_t(catalog.today) * 7919u + country + preview_seed_salt);
		preview_effect_context ctx{&catalog, country, catalog.today, year, &catalog.pending_events};
		ctx.random = &random;
		preview_run_effects(*catalog.event_documents[p.document], p.removed_effect, ctx);
	}
	return true;
}
// Recruiting a general (eu4.exe leadercommands.cpp CCreateLeaderCommand FUN_14086c1a0; the button's tooltip and check
// FUN_140b7caf0 / FUN_140307370). The cost (FUN_140951980 type 3): NCountry.PS_BUY_GENERAL x (1 + leader_cost
// (modifier 0x14e) + general_cost (0x133)), finished as every power cost with all_power_cost (FUN_1409524d0), paid in
// military power (+0x268). Not ported: the division by (1 - x) for a negative value at country +0x2448 +0x38.
// The other kinds (CCreateLeaderCommand FUN_14086c1a0, leader type +0x58: 0 general, 1 admiral, 2 conquistador,
// 3 explorer): cost types 4 / 5 / 6 are PS_BUY_ADMIRAL x (1 + leader_cost + admiral_cost (0x176)), PS_BUY_CONQUISTADOR
// and PS_BUY_EXPLORER x (1 + leader_cost); the admiral and explorer are paid in diplomatic power (+0x264), the general
// and conquistador in military.
enum class preview_leader_kind : uint8_t { general = 0, admiral = 1, conquistador = 2, explorer = 3 };
inline bool preview_leader_kind_naval(preview_leader_kind k) { return k == preview_leader_kind::admiral || k == preview_leader_kind::explorer; }
inline double preview_recruit_leader_cost(preview_catalog const& catalog, preview_country const& c, preview_leader_kind kind) {
	static constexpr std::array<char const*, 4> defines{"NCountry.PS_BUY_GENERAL", "NCountry.PS_BUY_ADMIRAL", "NCountry.PS_BUY_CONQUISTADOR", "NCountry.PS_BUY_EXPLORER"};
	const double kind_cost = kind == preview_leader_kind::general ? preview_country_modifier(c, "general_cost") :
		kind == preview_leader_kind::admiral ? preview_country_modifier(c, "admiral_cost") : 0.0;
	return std::floor(catalog.defines.get(defines[size_t(kind)], 50.0) * (1.0 + preview_country_modifier(c, "leader_cost") + kind_cost) *
		std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
inline double preview_recruit_general_cost(preview_catalog const& catalog, preview_country const& c) {
	return preview_recruit_leader_cost(catalog, c, preview_leader_kind::general);
}
// A new general's pips (leader.cpp FUN_140863420), from its power: army tradition (country +0xe40, FUN_1402c6180) x
// NMilitary.REGULAR_LEADER_POWER, in thousandths as the exe has them.
//  - Each skill's maximum (FUN_1408622b0): LEADER_MAX_PIPS + max_general_<skill>. S is their sum.
//  - The range (FUN_140863210): min = ceil(power / 100 x S / 4) + 1, at least LEADER_MIN_PIPS;
//    max = round(power / 50 x S / 4) + 6. The total is rand % (max - min + 1) + min.
//  - A total above 10 gives every skill ((total - 11) / 4) + 1, the rest of the total stays to share.
//  - Each skill gains its leader modifier, whole pips: siege leader_siege, maneuver leader_land_manuever, fire
//    leader_land_fire, shock leader_land_shock (the slot order siege, maneuver, fire, shock, checked in the disassembly).
//  - Each remaining pip: rand % 10: 0 siege, 1-3 shock, 4-6 fire, 7-9 maneuver.
//  - Each skill is clamped to 0 .. its maximum. The exe's maximum lookup is by index (siege, shock, fire, maneuver),
//    which may not pair with the slot order; Mercator pairs maxima by skill name (they differ only with max_general_*).
// The other kinds (FUN_140863420 by leader type, FUN_1408622b0, FUN_14086c1a0): admirals and explorers draw on navy
// tradition (+0xe44) with the max_admiral_* maxima and leader_naval_fire / _shock / leader_naval_manuever (plus
// leader_siege); conquistadors and explorers scale the tradition by NMilitary.EXPLORER_LEADER_POWER instead of
// REGULAR_LEADER_POWER. The roll is otherwise the general's.
// Returns fire, shock, maneuver, siege (preview_army::general_pips order).
inline std::array<int, 4> preview_roll_leader_pips(preview_catalog const& catalog, preview_country const& c, preview_leader_kind kind, std::mt19937& random,
		long long power_override = LLONG_MIN) {
	const bool naval = preview_leader_kind_naval(kind);
	const auto fixed = [](double v) { return (long long)std::llround(v * 1000.0); };
	const auto whole = [&](char const* key) { return int(fixed(preview_country_modifier(c, key)) / 1000); };
	const int base_max = int(catalog.defines.get("NMilitary.LEADER_MAX_PIPS", 6));
	// fire, shock, maneuver, siege
	const std::array<int, 4> maxima = naval ?
		std::array<int, 4>{base_max + whole("max_admiral_fire"), base_max + whole("max_admiral_shock"), base_max + whole("max_admiral_maneuver"), base_max + whole("max_admiral_siege")} :
		std::array<int, 4>{base_max + whole("max_general_fire"), base_max + whole("max_general_shock"), base_max + whole("max_general_maneuver"), base_max + whole("max_general_siege")};
	const long long sum = maxima[0] + maxima[1] + maxima[2] + maxima[3];
	const long long quarter = sum * 1000 * 1000 / 4000;
	const bool scout = kind == preview_leader_kind::conquistador || kind == preview_leader_kind::explorer;
	const long long power = power_override != LLONG_MIN ? power_override : fixed(naval ? c.navy_tradition : c.military.army_tradition) *
		fixed(scout ? catalog.defines.get("NMilitary.EXPLORER_LEADER_POWER", 0.8) : catalog.defines.get("NMilitary.REGULAR_LEADER_POWER", 1.0)) / 1000;
	const long long low = power * 1000 / 100000 * quarter / 1000;
	int minimum = int(low / 1000 + (low % 1000 != 0 && low > 0 ? 1 : 0)) + 1;
	minimum = std::max(minimum, int(catalog.defines.get("NMilitary.LEADER_MIN_PIPS", 1)));
	const long long high = power * 1000 / 50000 * quarter / 1000;
	const int maximum = int((high < 0 ? high - 500 : high + 500) / 1000) + 6;
	const auto draw = [&](int n) { return n > 0 ? int(random() % unsigned(n)) : 0; };
	int total = draw(maximum - minimum + 1) + minimum;
	std::array<int, 4> pips{}; // fire, shock, maneuver, siege
	if(total > 10) {
		const int each = ((total - 11) >> 2) + 1;
		for(auto& v : pips) v += each;
		total -= each * 4;
	}
	pips[3] += whole("leader_siege");
	pips[2] += whole(naval ? "leader_naval_manuever" : "leader_land_manuever");
	pips[0] += whole(naval ? "leader_naval_fire" : "leader_land_fire");
	pips[1] += whole(naval ? "leader_naval_shock" : "leader_land_shock");
	for(; total > 0; --total) {
		const int r = draw(10);
		++pips[r == 0 ? 3 : r < 4 ? 1 : r < 7 ? 0 : 2];
	}
	for(size_t i = 0; i < 4; ++i) pips[i] = std::clamp(pips[i], 0, std::max(0, maxima[i]));
	return pips;
}
inline std::array<int, 4> preview_roll_general_pips(preview_catalog const& catalog, preview_country const& c, std::mt19937& random) {
	return preview_roll_leader_pips(catalog, c, preview_leader_kind::general, random);
}
inline bool preview_can_recruit_general(preview_catalog const& catalog, preview_country const& c) {
	return preview_recruit_general_cost(catalog, c) <= std::floor(c.military.power[2]);
}
// The military view's other recruit buttons (FUN_140fafb40): the cost within the power; the admiral also needs a
// naval force limit of at least 1, the explorer and conquistador may_explore and not can_not_build_colonies.
inline bool preview_can_recruit_leader(preview_catalog const& catalog, preview_country const& c, preview_leader_kind kind) {
	if(kind == preview_leader_kind::general) return preview_can_recruit_general(catalog, c);
	if(kind == preview_leader_kind::admiral && std::floor(c.economy.naval_force_limit) < 1) return false;
	if(kind != preview_leader_kind::admiral && (preview_country_modifier(c, "may_explore") <= 0 || preview_country_modifier(c, "can_not_build_colonies") > 0)) return false;
	return preview_recruit_leader_cost(catalog, c, kind) <= std::floor(c.military.power[preview_leader_kind_naval(kind) ? 1 : 2]);
}
// The recruit: pays the cost, rolls the pips and names the general from the country's leader_names (random, as
// FUN_140313d90 picks), and adds it to the country's leaders unassigned (catalog.management, as the start leaders).
inline bool preview_recruit_general(preview_catalog& catalog, unsigned country) {
	if(!country || country >= catalog.countries.size() || country >= catalog.management.size()) return false;
	auto& c = catalog.countries[country];
	if(!preview_can_recruit_general(catalog, c)) return false;
	c.military.power[2] -= preview_recruit_general_cost(catalog, c);
	std::mt19937 random(uint32_t(catalog.today) * 7919u + country * 31u + 17u + preview_seed_salt);
	const auto pips = preview_roll_general_pips(catalog, c, random);
	std::wstring name = c.leader_names.empty() ? std::wstring(L"General") : c.leader_names[random() % c.leader_names.size()];
	auto& record = catalog.management[country];
	record.leaders.push_back(L"General \u00b7 " + name);
	record.leader_frames.push_back({1, uint8_t(pips[0] + 1), uint8_t(pips[1] + 1), uint8_t(pips[2] + 1), uint8_t(pips[3] + 1)});
	record.roster.push_back({catalog.next_leader_id++, 1, name, pips, catalog.start_days + int(catalog.today), INT_MAX});
	return true;
}
// Recruiting an admiral, conquistador or explorer: as the general, with the kind's cost, power, pips and leader frame
// (2 admiral, 3 conquistador, 4 explorer).
inline bool preview_recruit_leader(preview_catalog& catalog, unsigned country, preview_leader_kind kind) {
	if(kind == preview_leader_kind::general) return preview_recruit_general(catalog, country);
	if(!country || country >= catalog.countries.size() || country >= catalog.management.size()) return false;
	auto& c = catalog.countries[country];
	if(!preview_can_recruit_leader(catalog, c, kind)) return false;
	c.military.power[preview_leader_kind_naval(kind) ? 1 : 2] -= preview_recruit_leader_cost(catalog, c, kind);
	std::mt19937 random(uint32_t(catalog.today) * 7919u + country * 31u + 17u + uint32_t(kind) * 104729u + preview_seed_salt);
	const auto pips = preview_roll_leader_pips(catalog, c, kind, random);
	static constexpr std::array<char const*, 4> title_keys{"GENERAL", "ADMIRAL", "CONQUISTADOR", "EXPLORER"};
	static constexpr std::array<char const*, 4> titles{"General", "Admiral", "Conquistador", "Explorer"};
	const auto title_found = catalog.event_texts.find(title_keys[size_t(kind)]);
	const std::wstring title = title_found != catalog.event_texts.end() && !title_found->second.empty() ? title_found->second : simple_fs::utf8_to_native(titles[size_t(kind)]);
	std::wstring name = c.leader_names.empty() ? title : c.leader_names[random() % c.leader_names.size()];
	const uint8_t frame = uint8_t(size_t(kind) == 1 ? 2 : size_t(kind) == 2 ? 3 : 4);
	auto& record = catalog.management[country];
	record.leaders.push_back(title + L" \u00b7 " + name);
	record.leader_frames.push_back({frame, uint8_t(pips[0] + 1), uint8_t(pips[1] + 1), uint8_t(pips[2] + 1), uint8_t(pips[3] + 1)});
	record.roster.push_back({catalog.next_leader_id++, frame, name, pips, catalog.start_days + int(catalog.today), INT_MAX});
	return true;
}
// The ruler or heir as general (the military view's button_makerulergeneral / button_makeheirgeneral; tooltip
// FUN_140b7caf0). The ruler may (FUN_140307600) without a regency council (CONVERT_RULER_NOT_POSSIBLE_3), when not
// female unless may_recruit_female_generals (modifier 0xd5; _2) and not already a leader (_IRO); the heir
// (FUN_140307910) with an heir (CONVHEIR_NO_HEIR), not elective (CONVHEIR_ELECTIVE), not already (CONVHEIR_ALREADY), not
// female unless allowed (CONVHEIR_FEMALE), 15 or older (CONVHEIR_AGE, its _DESC: "15 years or older"). Not ported: the
// junior union partner refusal (_4, CONVHEIR_UNION), the government's heirs_may_lead check (CONVHEIR_NO_GOV) and the
// historical-monarchs game rule (CONVHEIR_NO_RULES). Free (NO_MIL_COST_MAINT). The pips roll as a recruited general's with the
// person's tradition (FUN_140a51370): military skill x 7 + half the army tradition, in place of the army tradition.
// The general leaves with the person: preview_monarch_leader_gone (a dead ruler's, a removed heir's); the heir's
// becomes the ruler's at the crowning; a ruler-general killed as a leader kills the ruler (preview_advance_leaders).
inline std::string_view preview_monarch_general_refusal(preview_catalog const& catalog, unsigned country, bool heir) {
	if(!country || country >= catalog.countries.size() || country >= catalog.management.size()) return "NO_COUNTRY";
	auto const& c = catalog.countries[country];
	const int now = catalog.start_days + int(catalog.today);
	const bool leads = std::ranges::any_of(catalog.management[country].roster, [&](auto const& r) { return r.person == (heir ? 2 : 1) && r.death > now; });
	if(!heir) {
		if(c.regency || c.ruler.empty() || c.ruler == L"-") return "CONVERT_RULER_NOT_POSSIBLE_3_IRO";
		if(c.ruler_leader || leads) return "CONVERT_RULER_NOT_POSSIBLE_IRO"; // also a general by history or define_ruler_to_general
		if(c.ruler_female && preview_country_modifier(c, "may_recruit_female_generals") <= 0) return "CONVERT_RULER_NOT_POSSIBLE_2_IRO";
		return {};
	}
	if(c.heir.empty()) return "CONVHEIR_NO_HEIR";
	if(c.gov_elective) return "CONVHEIR_ELECTIVE";
	if(leads) return "CONVHEIR_ALREADY";
	if(c.heir_female && preview_country_modifier(c, "may_recruit_female_generals") <= 0) return "CONVHEIR_FEMALE";
	if(c.heir_birth != INT_MIN) {
		const auto year = [&](int d) { const int days = catalog.start_days + d; return days >= 0 ? days / 365 : -((-days + 364) / 365); };
		if(year(int(catalog.today)) - year(c.heir_birth) < 15) return "CONVHEIR_AGE";
	}
	return {};
}
inline long long preview_monarch_general_power(preview_country const& c, bool heir) {
	const int mil = heir ? c.heir_skills[2] : c.ruler_skills[2];
	return (long long)mil * 7000 + (long long)std::llround(c.military.army_tradition * 1000.0) * 500 / 1000;
}
inline bool preview_convert_monarch_to_general(preview_catalog& catalog, unsigned country, bool heir) {
	if(!preview_monarch_general_refusal(catalog, country, heir).empty()) return false;
	auto& c = catalog.countries[country];
	std::mt19937 random(uint32_t(catalog.today) * 7919u + country * 31u + (heir ? 211u : 197u) + preview_seed_salt);
	const auto pips = preview_roll_leader_pips(catalog, c, preview_leader_kind::general, random, preview_monarch_general_power(c, heir));
	const auto title_found = catalog.event_texts.find("GENERAL");
	const std::wstring title = title_found != catalog.event_texts.end() && !title_found->second.empty() ? title_found->second : std::wstring(L"General");
	const std::wstring name = heir ? c.heir : c.ruler;
	auto& record = catalog.management[country];
	record.leaders.push_back(title + L" \u00b7 " + name);
	record.leader_frames.push_back({1, uint8_t(pips[0] + 1), uint8_t(pips[1] + 1), uint8_t(pips[2] + 1), uint8_t(pips[3] + 1)});
	record.roster.push_back({catalog.next_leader_id++, 1, name, pips, catalog.start_days + int(catalog.today), INT_MAX, uint8_t(heir ? 2 : 1)});
	if(!heir) c.ruler_leader = true;
	return true;
}
// The ruler's (heir's) general leaves with the person: dead today, off any army it led.
inline void preview_monarch_leader_gone(preview_catalog& catalog, unsigned country, bool heir) {
	if(country >= catalog.management.size()) return;
	const int now = catalog.start_days + int(catalog.today);
	auto& roster = catalog.management[country].roster;
	for(size_t l = 0; l < roster.size(); ++l) {
		if(roster[l].person != (heir ? 2 : 1) || roster[l].death <= now) continue;
		roster[l].death = now;
		roster[l].person = 0;
		for(auto& army : catalog.armies)
			if(army.owner == country && army.leader == int(l)) { army.general.clear(); army.general_pips = {}; army.leader = -1; }
	}
}

// Reducing war exhaustion (eu4.exe power spending type 0x16). Cost (FUN_1409526d0 case 0x16): NCountry.PS_REDUCE_WAREXHAUSTION
// (75) x (1 + war_exhaustion_cost, modifier 0x54), finished as every power cost with all_power_cost (FUN_1409524d0, as
// reduce inflation's in eu4_preview_ai_spending.hpp), in diplomatic power: the precondition FUN_14038d270 compares it
// with the country's +0x264 (+0x260 is administrative in the inflation check FUN_14038d5a0), and the game's hint text
// says war exhaustion is reduced by spending diplomatic power. The precondition: war exhaustion above 0 (else
// NOREDUCE_WAR_NO_WE), the cost within the power (else NOREDUCE_WAR_NO_POINTS), then a script check (FUN_140accac0,
// taken as passing as for inflation). The executor (FUN_14094fcb0 case 0x16) adds -NCountry.WAREXHAUSTION_REDUCTION (2)
// through FUN_140364cb0, whose setter FUN_140364c20 stops at 0 (no upper clamp).
inline double preview_reduce_war_exhaustion_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_REDUCE_WAREXHAUSTION", 75.0) * (1.0 + preview_country_modifier(c, "war_exhaustion_cost")) *
		std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
// Promoting mercantilism (the trade view's promote_mercantilism; power spending type 0x1a). Precondition FUN_1403f47a0:
// mercantilism (+0x1098) below 100 (else ALREADY_MAX_MERC), the cost within the diplomatic power (+0x264; else
// NO_PROMOTE_MERC_NO_POINTS; tooltip PROMOTE_MERC_IRO). Cost (FUN_1409526d0 case 0x1a): NCountry.PS_PROMOTE_MERCANTILISM
// (100) x (1 + mercantilism_cost, modifier 0x1a7), finished with all_power_cost (FUN_1409524d0). The executor
// (FUN_14094fcb0 case 0x1a) adds NCountry.PROMOTE_MERCANTILISM_INCREASE (1) through FUN_1405ef600 (at most 100 taken).
inline double preview_promote_mercantilism_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_PROMOTE_MERCANTILISM", 100.0) * (1.0 + preview_country_modifier(c, "mercantilism_cost")) *
		std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
// "" when allowed, else the refusal's key.
inline char const* preview_promote_mercantilism_refusal(preview_catalog const& catalog, preview_country const& c) {
	if(c.mercantilism >= 100.0) return "ALREADY_MAX_MERC";
	if(preview_promote_mercantilism_cost(catalog, c) > c.military.power[1]) return "NO_PROMOTE_MERC_NO_POINTS";
	return "";
}
inline bool preview_promote_mercantilism(preview_catalog& catalog, preview_country& c) {
	if(*preview_promote_mercantilism_refusal(catalog, c)) return false;
	c.military.power[1] -= preview_promote_mercantilism_cost(catalog, c);
	c.mercantilism = std::clamp(c.mercantilism + catalog.defines.get("NCountry.PROMOTE_MERCANTILISM_INCREASE", 1.0), 0.0, 100.0);
	return true;
}
// Strengthening the government (the government view's strengthen_government; power spending type 0x23). The value it
// raises, in eu4.exe's order (precondition FUN_1403f78e0, executor FUN_1403f8520): horde unity for a horde
// (FUN_1407ac7f0; here steppe_horde with The Cossacks), meritocracy (FUN_1407ac710, government +0xd0), legitimacy for a
// monarchy (FUN_1407ac1a0, +0xf0), republican tradition for a republic or dictatorship without meritocracy
// (FUN_1407ac3a0: +0x98 / +0xa0), devotion for a has_devotion government without meritocracy (FUN_1407ac6e0); none of
// these: no button. At 100 the refusal is STR_GOV_ALREADY_MAX_*; then the cost (FUN_1409526d0 case 0x23:
// NCountry.PS_STRENGTHEN_GOVERNMENT, no specific modifier, finished with all_power_cost) within the military power
// (+0x268; else STR_GOV_NO_POINTS). The executor adds NCountry.STRENGTHEN_GOVERNMENT_* clamped to 0..100. Not modelled:
// the revolutionary zeal gain (REVOLUTIONARY_ZEAL_GAIN_STRENGTHEN_GOVERNMENT) for a revolutionary government.
enum class preview_government_value { none, horde_unity, meritocracy, legitimacy, republican_tradition, devotion };
inline preview_government_value preview_strengthen_government_value(preview_catalog const& catalog, preview_country const& c) {
	if(preview_uses_horde_unity(catalog, c)) return preview_government_value::horde_unity;
	if(c.gov_meritocracy) return preview_government_value::meritocracy;
	if(c.gov_monarchy) return preview_government_value::legitimacy;
	if(c.gov_republic || c.gov_dictatorship) return preview_government_value::republican_tradition;
	if(c.gov_devotion) return preview_government_value::devotion;
	return preview_government_value::none;
}
inline double* preview_government_value_of(preview_country& c, preview_government_value v) {
	switch(v) {
		case preview_government_value::horde_unity: return &c.horde_unity;
		case preview_government_value::meritocracy: return &c.meritocracy;
		case preview_government_value::legitimacy: return &c.legitimacy;
		case preview_government_value::republican_tradition: return &c.republican_tradition;
		case preview_government_value::devotion: return &c.devotion;
		default: return nullptr;
	}
}
// The define's key suffix, the refusal at 100 and the gain line, per value.
inline std::array<char const*, 3> preview_government_value_keys(preview_government_value v) {
	switch(v) {
		case preview_government_value::horde_unity: return {"HORDE_UNITY", "STR_GOV_ALREADY_MAX_HORDE_UNIT", "STR_HORDE_UNITY"};
		case preview_government_value::meritocracy: return {"MERITOCRACY", "STR_GOV_ALREADY_MAX_MERITOCRACY", "STR_MERITOCRACY"};
		case preview_government_value::legitimacy: return {"LEGITIMACY", "STR_GOV_ALREADY_MAX_LEGITIMACY", "STR_LEGITIMACY"};
		case preview_government_value::republican_tradition: return {"REPUBLICAN_TRADITION", "STR_GOV_ALREADY_MAX_REP_TRAD", "STR_REPUBLIC"};
		case preview_government_value::devotion: return {"DEVOTION", "STR_GOV_ALREADY_MAX_DEVOTION", "STR_DEVOITION"};
		default: return {"", "", ""};
	}
}
inline double preview_strengthen_government_gain(preview_catalog const& catalog, preview_government_value v) {
	// Vanilla's values (defines.lua) when a define is missing: 3 republican tradition, 10 for the others.
	return catalog.defines.get(std::string("NCountry.STRENGTHEN_GOVERNMENT_") + preview_government_value_keys(v)[0],
		v == preview_government_value::republican_tradition ? 3.0 : v == preview_government_value::none ? 0.0 : 10.0);
}
inline double preview_strengthen_government_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_STRENGTHEN_GOVERNMENT", 100.0) * std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
}
// "" when allowed, else the refusal's key ("-" without Rights of Man or when the government has none of the values: no
// tooltip). FUN_1403f78e0 first tests the Rights of Man flag (DAT_14233ff20; the "Disable All DLC" console toggle
// DAT_14233fed6 also turns it off).
inline char const* preview_strengthen_government_refusal(preview_catalog const& catalog, preview_country const& c) {
	if(std::ranges::find(catalog.active_dlcs, std::string("Rights of Man")) == catalog.active_dlcs.end()) return "-";
	const auto v = preview_strengthen_government_value(catalog, c);
	if(v == preview_government_value::none) return "-";
	if(*preview_government_value_of(const_cast<preview_country&>(c), v) >= 100.0) return preview_government_value_keys(v)[1];
	if(preview_strengthen_government_cost(catalog, c) > c.military.power[2]) return "STR_GOV_NO_POINTS";
	return "";
}
inline bool preview_strengthen_government(preview_catalog& catalog, preview_country& c) {
	if(*preview_strengthen_government_refusal(catalog, c)) return false;
	const auto v = preview_strengthen_government_value(catalog, c);
	c.military.power[2] -= preview_strengthen_government_cost(catalog, c);
	double& value = *preview_government_value_of(c, v);
	value = std::clamp(value + preview_strengthen_government_gain(catalog, v), 0.0, 100.0);
	preview_absolutism_action(catalog, unsigned(&c - catalog.countries.data()), "strengthen_government");
	return true;
}
// Raising the government rank (the government view's government_upgrade; set-rank command, vtable 141c53918).
// The rank a country may hold when it asks for `wanted` (FUN_140317620): above NCountry.MAX_GOV_RANK it is refused
// (CANNOT_UPGRADE_RANK_MAX_RANK). A reform's fixed_rank (the last one in the reform list, the basic reform first) holds
// the rank (CANNOT_UPGRADE_RANK_FIXED_RANK), and the Holy Roman Emperor's is held at the maximum. Otherwise a subject
// is capped at its type's max_government_rank (0: none; CANNOT_UPGRADE_RANK_SUBJECT), and a country whose capital is
// in the Empire at NCountry.HRE_MAX_RANK_ELECTOR (an elector) or HRE_MAX_RANK (CANNOT_UPGRADE_RANK_HRE[_ELECTOR]).
// Not modelled: the branch for a game without the Emperor DLC's rule (FUN_140317620 at 0x14031785e).
struct preview_rank_check { int rank = 0; char const* refusal = ""; };
inline preview_rank_check preview_allowed_rank(preview_catalog const& catalog, unsigned country, int wanted) {
	auto const& c = catalog.countries[country];
	const int max_rank = int(catalog.defines.get("NCountry.MAX_GOV_RANK", 3.0));
	if(wanted > max_rank) return {std::max(1, max_rank), "CANNOT_UPGRADE_RANK_MAX_RANK"};
	int fixed = 0;
	const auto fixed_of = [&](std::string const& key) {
		if(const auto d = catalog.reform_data_by_key.find(key); d != catalog.reform_data_by_key.end() && d->second.fixed_rank > 0) fixed = d->second.fixed_rank;
	};
	if(const auto basic = catalog.basic_reform_of.find(c.government_key); basic != catalog.basic_reform_of.end()) fixed_of(basic->second);
	for(auto const& key : c.reform_keys) fixed_of(key);
	const bool hre_exists = std::ranges::any_of(catalog.countries, [](auto const& k) { return k.owned && k.is_emperor; });
	if(c.is_emperor && hre_exists) fixed = max_rank;
	char const* refusal = "";
	int rank = wanted;
	if(fixed) {
		if(fixed != wanted) refusal = "CANNOT_UPGRADE_RANK_FIXED_RANK_GENERIC";
		rank = fixed;
	} else {
		if(c.overlord)
			if(const auto cap = catalog.subject_max_rank.find(c.subject_type); cap != catalog.subject_max_rank.end() && cap->second > 0 && cap->second < rank) {
				rank = cap->second;
				refusal = "CANNOT_UPGRADE_RANK_SUBJECT";
			}
		const bool in_hre = c.capital && c.capital < catalog.province_profiles.size() && catalog.province_profiles[c.capital].hre;
		if(hre_exists && in_hre) {
			const int cap = int(catalog.defines.get(c.is_elector ? "NCountry.HRE_MAX_RANK_ELECTOR" : "NCountry.HRE_MAX_RANK", c.is_elector ? 2.0 : 1.0));
			if(cap < rank) { rank = cap; refusal = c.is_elector ? "CANNOT_UPGRADE_RANK_HRE_ELECTOR" : "CANNOT_UPGRADE_RANK_HRE"; }
		}
	}
	return {std::clamp(rank, 1, max_rank), refusal};
}
// The requirements for rank r (FUN_1403167b0): development (total_development) at least MIN_DEVELOPMENT_FOR_GOV_RANK_2
// for 2, _3 for 3, _3 + (r - 2) x ADDITIONAL_MIN_DEVELOPMENT_FOR_GOV_RANK_X above; prestige at least
// MIN_PRESTIGE_FOR_GOV_RANK_2 / _3 / _X. The prestige the upgrade adds (executor FUN_1402bac00) is that same
// requirement (eu4.exe reads 0x14233e4fc / 4f8 / 4f4, not the PRESTIGE_GAIN defines its tooltip shows).
inline double preview_rank_min_development(preview_catalog const& catalog, int r) {
	if(r <= 2) return catalog.defines.get("NCountry.MIN_DEVELOPMENT_FOR_GOV_RANK_2", 300.0);
	const double third = catalog.defines.get("NCountry.MIN_DEVELOPMENT_FOR_GOV_RANK_3", 1000.0);
	return r == 3 ? third : third + double(r - 2) * catalog.defines.get("NCountry.ADDITIONAL_MIN_DEVELOPMENT_FOR_GOV_RANK_X", 500.0);
}
inline double preview_rank_min_prestige(preview_catalog const& catalog, int r) {
	return r <= 2 ? catalog.defines.get("NCountry.MIN_PRESTIGE_FOR_GOV_RANK_2", 50.0) : r == 3 ? catalog.defines.get("NCountry.MIN_PRESTIGE_FOR_GOV_RANK_3", 75.0) :
		catalog.defines.get("NCountry.MIN_PRESTIGE_FOR_GOV_RANK_X", 75.0);
}
// "" when the country may rise one rank, else the refusal key ("-" at the maximum with no message to show).
inline char const* preview_rank_upgrade_refusal(preview_catalog const& catalog, unsigned country) {
	if(!country || country >= catalog.countries.size()) return "-";
	auto const& c = catalog.countries[country];
	const int r = int(c.rank) + 1;
	const auto allowed = preview_allowed_rank(catalog, country, r);
	if(allowed.rank != r) return *allowed.refusal ? allowed.refusal : "CANNOT_UPGRADE_RANK_FIXED_RANK_GENERIC";
	if(c.overlord && c.subject_type == "personal_union") return "CANNOT_UPGRADE_RANK_JUNIOR_PARTNER";
	if(double(c.total_development) < preview_rank_min_development(catalog, r)) return "CANNOT_UPGRADE_RANK_NEED_DEVELOPMENT";
	if(c.prestige < preview_rank_min_prestige(catalog, r)) return "CANNOT_UPGRADE_RANK_NEED_PRESTIGE";
	return "";
}
// Sets the rank (FUN_140317110): the old rank's common/government_ranks modifiers out, the new one's in.
inline void preview_set_government_rank(preview_catalog& catalog, preview_country& c, unsigned rank) {
	if(rank == c.rank) return;
	if(const auto old = catalog.rank_modifiers.find(c.rank); old != catalog.rank_modifiers.end())
		for(auto const& [name, value] : old->second) { c.start_modifiers[name] -= value; preview_adjust_envoys(c, name, -value); }
	c.rank = rank;
	c.rank_defaulted = false;
	if(const auto now = catalog.rank_modifiers.find(rank); now != catalog.rank_modifiers.end())
		for(auto const& [name, value] : now->second) { c.start_modifiers[name] += value; preview_adjust_envoys(c, name, value); }
}
inline bool preview_upgrade_rank(preview_catalog& catalog, unsigned country) {
	if(*preview_rank_upgrade_refusal(catalog, country)) return false;
	auto& c = catalog.countries[country];
	const int r = int(c.rank) + 1;
	preview_set_government_rank(catalog, c, unsigned(r));
	c.prestige = std::clamp(c.prestige + preview_rank_min_prestige(catalog, r), -100.0, 100.0); // AddPrestige (FUN_140333650)
	return true;
}
inline bool preview_can_reduce_war_exhaustion(preview_catalog const& catalog, preview_country const& c) {
	// can_reduce_war_exhaustion (common/scripted_functions; the Mayan reform blocks it in vanilla).
	const auto id = unsigned(&c - catalog.countries.data());
	return c.war_exhaustion > 0.0 && preview_reduce_war_exhaustion_cost(catalog, c) <= c.military.power[1] &&
		preview_scripted_function(catalog, "can_reduce_war_exhaustion", preview_trigger_scope{&catalog, id, preview_scripted_function_year(catalog)});
}
inline bool preview_reduce_war_exhaustion(preview_catalog& catalog, preview_country& c) {
	if(!preview_can_reduce_war_exhaustion(catalog, c)) return false;
	c.military.power[1] -= preview_reduce_war_exhaustion_cost(catalog, c);
	c.war_exhaustion = std::max(0.0, c.war_exhaustion - catalog.defines.get("NCountry.WAREXHAUSTION_REDUCTION", 2.0));
	preview_absolutism_action(catalog, unsigned(&c - catalog.countries.data()), "war_exhaustion");
	// The static modifier follows at once (as the monthly pass does with its change).
	if(const double delta = c.war_exhaustion - c.war_exhaustion_applied; delta != 0) {
		for(auto const& [key, value] : catalog.war_exhaustion_modifiers) c.start_modifiers[key] += value * delta;
		c.war_exhaustion_applied = c.war_exhaustion;
	}
	return true;
}
// The decision's tooltip: each top-level condition of allow with whether it holds now for the country (evaluated by the
// trigger code; written as the script writes it, not in EU4's localised wording), then the effects as the event window
// describes an option's. Undecided conditions are marked as such.
inline void preview_describe_effects(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block,
		unsigned country, int year, uint16_t province, std::wstring& out, unsigned depth);
inline std::wstring preview_decision_tooltip(preview_catalog const& catalog, size_t which, unsigned country, int year) {
	if(which >= catalog.decisions.size()) return {};
	auto const& d = catalog.decisions[which];
	auto const& doc = *catalog.event_documents[d.document];
	const preview_trigger_scope scope{&catalog, country, year, 0, country};
	std::wstring out = d.title;
	if(d.allow && doc.nodes[d.allow].first_child) {
		out += L"\nRequirements:";
		for(auto child = doc.nodes[d.allow].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& n = doc.nodes[child];
			const auto held = preview_eval_trigger_node(doc, child, scope);
			out += held ? (*held ? L"\n  (yes) " : L"\n  (no) ") : L"\n  (unknown) ";
			out += preview_script_text(n.key);
			out += n.block ? std::wstring(L" = { ... }") : L" = " + preview_script_text(n.value);
		}
	}
	if(d.effect) {
		std::wstring effects;
		preview_describe_effects(catalog, doc, d.effect, country, year, 0, effects, 0);
		if(!effects.empty()) out += L"\nEffects:\n" + effects;
	}
	return out;
}
// A mission's tooltip, as the decision's: its title, whether it is complete, its prerequisites, each top-level condition
// of its trigger with whether it holds now (as the script writes it, not in EU4's localised wording), then its effects.
inline std::wstring preview_mission_tooltip(preview_catalog const& catalog, unsigned country, size_t index, int year) {
	if(!country || country >= catalog.countries.size() || index >= catalog.countries[country].missions.size()) return {};
	auto const& c = catalog.countries[country];
	auto const& m = c.missions[index];
	std::wstring out = m.name;
	if(m.completed) out += L"\nCompleted.";
	else if(!preview_mission_unlocked(c, m)) out += L"\nNot yet available.";
	else out += preview_mission_ready(catalog, country, index, year) ? L"\nCan be completed now." : L"\nNot yet completed.";
	if(!m.required.empty()) out += L"\nRequires: " + m.required;
	if(m.key.empty() || m.document >= catalog.event_documents.size()) return out;
	auto const& doc = *catalog.event_documents[m.document];
	if(m.trigger && doc.nodes[m.trigger].first_child) {
		const preview_trigger_scope scope{&catalog, country, year, 0, country};
		out += L"\nConditions:";
		for(auto child = doc.nodes[m.trigger].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& n = doc.nodes[child];
			const auto held = preview_eval_trigger_node(doc, child, scope);
			out += held ? (*held ? L"\n  (yes) " : L"\n  (no) ") : L"\n  (unknown) ";
			out += preview_script_text(n.key);
			out += n.block ? std::wstring(L" = { ... }") : L" = " + preview_script_text(n.value);
		}
	}
	if(m.effect) {
		std::wstring effects;
		preview_describe_effects(catalog, doc, m.effect, country, year, 0, effects, 0);
		if(!effects.empty()) out += L"\nEffects:\n" + effects;
	}
	return out;
}
inline void preview_ai_decisions(preview_catalog& catalog, unsigned country, preview_day today, int year) {
	if(const int which = preview_ai_pick_decision(catalog, country, year); which >= 0) preview_ai_take_decision(catalog, country, size_t(which), today, year);
}
// Runs pick(i) for the countries in `ids` and apply(i, result) in their order, as a loop that picks and applies each in
// turn would: picks only read the game, so they run on all cores, a batch ahead; after an apply changes the game (pick
// returned something), the countries after it are picked again from the new state. Single-threaded when the trigger
// profile or the undecided-trigger log is on (they share counters), or with MERCATOR_SERIAL_AI=1.
template<class Result, class Pick, class Apply>
inline void preview_parallel_picks(std::vector<unsigned> const& ids, Pick&& pick, Apply&& apply) {
	static const bool serial_env = std::getenv("MERCATOR_SERIAL_AI") != nullptr;
	if(serial_env || preview_trigger_profile_on || preview_undecided_keys) {
		for(const auto id : ids) if(const Result r = pick(id)) apply(id, r);
		return;
	}
	// One pick a core per batch: after an apply the rest of the batch is picked again, so a larger batch wastes the work
	// of every pass where most countries act (the first month's privileges: about 8 times the work at 64).
	static const size_t batch = std::max<size_t>(4, std::thread::hardware_concurrency());
	std::vector<Result> picks(ids.size());
	std::vector<size_t> slots;
	size_t next = 0;
	while(next < ids.size()) {
		const size_t stop = std::min(ids.size(), next + batch);
		slots.resize(stop - next);
		std::iota(slots.begin(), slots.end(), next);
		std::for_each(std::execution::par, slots.begin(), slots.end(), [&](size_t i) { picks[i] = pick(ids[i]); });
		size_t i = next;
		while(i < stop && !picks[i]) ++i;
		if(i < stop) {
			apply(ids[i], picks[i]);
			next = i + 1;
		} else {
			next = stop;
		}
	}
}
// The AI's crown land interactions (eu4.exe FUN_1400a00e0's last step, ai.cpp): of the interactions whose trigger holds
// and whose cooldown has passed (FUN_1404128b0), the one with the highest ai_will_do (FUN_140727e60) above
// ESTATE_INTERACTION_THRESHOLD (49.9) is carried out (command vtable 0x141c38ea0), and cannot be used again for its
// cooldown_months x (1 + estate_interaction_cooldown_modifier). In the saves many AIs seize land on 1444.11.12 (recent_land_seizure). Not here: the random_seed and
// the re-check that follows (+0x39). Undecided conditions count as not holding.
// The interaction one country carries out today, or none: only reads the catalog (see preview_parallel_picks).
inline preview_catalog::crown_land_interaction const* preview_ai_pick_crown_land_interaction(preview_catalog const& catalog, unsigned id, unsigned player, int year, int today) {
	static const bool debug_interactions = std::getenv("MERCATOR_DEBUG_INTERACTIONS") != nullptr;
	if(preview_human(catalog, id, player) || !catalog.countries[id].owned || catalog.countries[id].estate_keys.empty()) return nullptr;
	preview_catalog::crown_land_interaction const* best = nullptr;
	double best_will = catalog.defines.get("NAI.ESTATE_INTERACTION_THRESHOLD", 49.9);
	const preview_trigger_scope scope{&catalog, id, year, 0, id};
	for(auto const& it : catalog.crown_land_interactions) {
		if(const auto ready = catalog.countries[id].interaction_ready.find(it.key); ready != catalog.countries[id].interaction_ready.end() && ready->second > today) continue;
		auto const& doc = *catalog.event_documents[it.document];
		if(it.trigger && preview_eval_trigger(doc, it.trigger, scope) != true) continue;
		const double will = preview_ai_will_do(doc, it.ai_will_do, scope);
		if(debug_interactions) std::fprintf(stderr, "interaction %s %s day %d will %g\n", catalog.countries[id].tag.c_str(), it.key.c_str(), today, will);
		if(will > best_will) { best_will = will; best = &it; }
	}
	return best;
}
// One round of a country's privilege pass (below): the privilege it grants and the one it revokes, either may be none.
// Only reads the catalog.
inline std::pair<preview_catalog::privilege_def const*, preview_catalog::privilege_def const*> preview_ai_privilege_round(
		preview_catalog const& catalog, unsigned id, std::array<double, 3> const& need, int year) {
	auto const& c = catalog.countries[id];
	preview_catalog::privilege_def const* best = nullptr;
	const size_t max_privileges = size_t(std::max(0, catalog.defines.get_int("NAI.ESTATE_MAX_PRIVILEGES", 6)));
	const double last_penalty = catalog.defines.get("NAI.ESTATE_PRIVILEGE_LAST_PENALTY", 3.0);
	double best_score = catalog.defines.get("NAI.ESTATE_PRIVILEGE_GRANT_THRESHOLD", 9.99);
	for(auto const& def : catalog.privilege_defs) {
		const auto e = size_t(std::ranges::find(c.estate_keys, def.estate) - c.estate_keys.begin());
		if(e >= c.estate_keys.size() || std::ranges::find(c.privilege_keys, def.key) != c.privilege_keys.end()) continue;
		size_t held = 0;
		for(auto const& k : c.privilege_keys) if(k.starts_with(def.estate + "_")) ++held;
		if(held >= max_privileges) continue;
		const double influence = e < c.estate_influence.size() ? c.estate_influence[e] : 0.0;
		if(def.influence > 0 && influence + 100.0 * def.influence >= 73.0) continue;
		// FUN_14009b330: a land privilege needs the estate's influence (not its land) below 73.
		if(def.land_share > 0 && (influence >= 73.0 || c.crown_land - def.land_share < 33.0)) continue;
		auto const& doc = *catalog.event_documents[def.document];
		const preview_trigger_scope scope{&catalog, id, year, 0, id};
		if(def.is_valid && preview_eval_trigger(doc, def.is_valid, scope) != true) continue;
		if(def.can_select && preview_eval_trigger(doc, def.can_select, scope) != true) continue;
		double will = 0;
		if(def.ai_will_do) {
			will = 1;
			for(auto f = doc.nodes[def.ai_will_do].first_child; f; f = doc.nodes[f].next_sibling) {
				auto const& fn = doc.nodes[f];
				if(!fn.block && fn.key == "factor"sv) will *= std::atof(fn.value.c_str());
				else if(fn.block && fn.key == "modifier"sv) {
					double factor = 1;
					for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
						if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
					if(preview_eval_trigger(doc, f, scope) == true) will *= factor;
				}
			}
		}
		double score = will * preview_privilege_weight(def, need);
		if(held + 1 >= max_privileges) score -= last_penalty;
		if(score > best_score) { best_score = score; best = &def; }
	}
	// Revoking (the same pass): each held privilege scores ai_will_do x the same weight, minus the last-slot penalty
	// when its estate's slots are full; the lowest below ESTATE_PRIVILEGE_REVOKE_THRESHOLD (5.01) that may be revoked
	// is, unless it is the one granted.
	preview_catalog::privilege_def const* worst = nullptr;
	double worst_score = catalog.defines.get("NAI.ESTATE_PRIVILEGE_REVOKE_THRESHOLD", 5.01);
	for(auto const& def : catalog.privilege_defs) {
		if(&def == best || std::ranges::find(c.privilege_keys, def.key) == c.privilege_keys.end()) continue;
		size_t held = 0;
		for(auto const& k : c.privilege_keys) if(k.starts_with(def.estate + "_")) ++held;
		const preview_trigger_scope scope{&catalog, id, year, 0, id};
		const double will = def.ai_will_do ? preview_ai_will_do(*catalog.event_documents[def.document], def.ai_will_do, scope) : 0.0;
		double score = will * preview_privilege_weight(def, need);
		if(held >= max_privileges) score -= last_penalty;
		if(score < worst_score && preview_can_revoke_privilege(catalog, id, def)) { worst_score = score; worst = &def; }
	}
	return {best, worst};
}
// The AI's daily estate pass (eu4.exe ai.cpp FUN_1400a00e0), for countries with provinces that the AI runs:
// - it runs when (days since year 0) mod 64 equals the country's index mod 64 (that sets the AI's flag +0x3a), and on
//   every later day while the flag is set (the save index is Mercator's id - 1);
// - one privilege round: the best grant above the threshold, and the lowest-scoring revoke (preview_ai_privilege_round);
// - then the crown land interaction with the highest ai_will_do above ESTATE_INTERACTION_THRESHOLD
//   (preview_ai_pick_crown_land_interaction), carried out;
// - a pass that grants, revokes and finds no interaction clears the flag.
// The passes are picked on all cores (preview_parallel_picks) and applied in country order.
inline void preview_ai_estate_pass(preview_catalog& catalog, unsigned player) {
	const int days = catalog.start_days + int(catalog.today);
	const int year = days / 365;
	const int today = int(catalog.today);
	using def_ptr = preview_catalog::privilege_def const*;
	using interaction_ptr = preview_catalog::crown_land_interaction const*;
	struct pick {
		def_ptr best = nullptr, worst = nullptr;
		interaction_ptr interaction = nullptr;
		explicit operator bool() const { return best || worst || interaction; }
	};
	std::vector<unsigned> ids;
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(preview_human(catalog, id, player) || id == catalog.rolled_player || !c.owned || c.estate_keys.empty()) continue;
		if(int((id - 1) % 64) == days % 64) c.estate_pass_active = true;
		if(c.estate_pass_active) ids.push_back(id);
	}
	std::vector<char> acted(catalog.countries.size());
	const auto interaction_apply = [&](unsigned id, interaction_ptr best) {
		// cooldown_months x (1 + estate_interaction_cooldown_modifier, modifier 0x206).
		const double cooldown = 30.0 * best->cooldown_months * std::max(0.0, 1.0 + preview_country_modifier(catalog.countries[id], "estate_interaction_cooldown_modifier"));
		catalog.countries[id].interaction_ready[best->key] = today + int(cooldown);
		if(best->effect) {
			// The day and a dice for the effect (summon_the_diet's random_list: 9 in 10 AIs auto-complete the agenda).
			std::mt19937 random(uint32_t(today) * 7919u + id + preview_seed_salt);
			preview_effect_context ctx{&catalog, id, preview_day(today), year, &catalog.pending_events};
			ctx.random = &random;
			preview_run_effects(*catalog.event_documents[best->document], best->effect, ctx);
		}
	};
	preview_parallel_picks<pick>(ids,
		[&](unsigned id) {
			pick r;
			std::tie(r.best, r.worst) = preview_ai_privilege_round(catalog, id, preview_ai_power_needs(catalog, id), year);
			if(!r.best && !r.worst) r.interaction = preview_ai_pick_crown_land_interaction(catalog, id, player, year, today);
			return r;
		},
		[&](unsigned id, pick r) {
			acted[id] = 1;
			if(r.best) preview_grant_privilege(catalog, id, *r.best);
			if(r.worst) preview_revoke_privilege(catalog, id, *r.worst);
			// The interaction is chosen after the grant and the revoke, from the state they leave.
			if(r.best || r.worst) r.interaction = preview_ai_pick_crown_land_interaction(catalog, id, player, year, today);
			if(r.interaction) interaction_apply(id, r.interaction);
		});
	for(const auto id : ids) if(!acted[id]) catalog.countries[id].estate_pass_active = false;
}
inline void preview_ai_privileges(preview_catalog& catalog, unsigned player) {
	// The interactions run in the same daily pass as the grants (FUN_1400a00e0), so a land seizure on the first day comes
	// before the grants of the following days (1445 save: Moscow and Makuria seize on 1444.11.12, Makuria grants
	// estate_church_religious_state on 11.13 with the crown land the seizure gave). The interactions run daily here
	// (world_preview_win.cpp's day), the grants monthly.
	// Up to six rounds per country (grant and revoke, then again). The first round is picked for all countries on all cores
	// (preview_parallel_picks); a country that grants or revokes runs its later rounds in turn, as the plain loop did.
	const int year = int((catalog.start_days + catalog.today) / 365);
	using def_ptr = preview_catalog::privilege_def const*;
	struct pick {
		std::array<double, 3> need{};
		def_ptr best = nullptr, worst = nullptr;
		explicit operator bool() const { return best || worst; }
	};
	std::vector<unsigned> ids;
	for(unsigned id = 1; id < catalog.countries.size(); ++id) ids.push_back(id);
	preview_parallel_picks<pick>(ids,
		[&](unsigned id) {
			pick r;
			if(preview_human(catalog, id, player) || id == catalog.rolled_player || !catalog.countries[id].owned || catalog.countries[id].estate_keys.empty()) return r;
			r.need = preview_ai_power_needs(catalog, id);
			std::tie(r.best, r.worst) = preview_ai_privilege_round(catalog, id, r.need, year);
			return r;
		},
		[&](unsigned id, pick r) {
			for(int round = 0; round < 6; ++round) {
				if(round) std::tie(r.best, r.worst) = preview_ai_privilege_round(catalog, id, r.need, year);
				if(!r.best && !r.worst) break;
				if(r.best) preview_grant_privilege(catalog, id, *r.best);
				if(r.worst) preview_revoke_privilege(catalog, id, *r.worst);
			}
		});
}
// slot >= 0: only the countries whose monthly update falls on that day of the month (from 0): id % 30 == slot. EU4 spreads
// the country months over the days by country index (inferred from the 1445 save: 35 of its 36 countries that summoned
// the diet on the first days have save index % 30 of 9 or 10, i.e. their loyalty had drifted below 50 on 1444.11.11-12,
// before the AI's first crown land pass; Mercator's id is the save index + 1). slot -1: every country.
inline void preview_estate_loyalty_month(preview_catalog& catalog, int slot = -1) {
	const double decay_min = catalog.defines.get("NCountry.ESTATE_LOYALTY_DECAY_BASE_MIN", 2.0), decay_max = catalog.defines.get("NCountry.ESTATE_LOYALTY_DECAY_BASE_MAX", 5.0);
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || (slot >= 0 && int(id % 30) != slot)) continue;
		for(size_t e = 0; e < c.estate_keys.size() && e < c.estate_loyalty.size(); ++e) {
			const double equilibrium = preview_estate_equilibrium(catalog, unsigned(id), e);
			double& loyalty = c.estate_loyalty[e];
			const double gap = equilibrium - loyalty;
			if(std::abs(gap) < 0.001) continue;
			const double step = ((gap > 0 ? decay_min : -decay_min) + (decay_max - decay_min) * 0.02 * gap) / 12.0;
			loyalty = std::clamp(gap > 0 ? std::min(loyalty + step, equilibrium) : std::max(loyalty + step, equilibrium), 0.0, 100.0);
		}
	}
}
inline void preview_gov_powers_month(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || !c.government_attributes_known) continue;
		const bool new_ruler = c.gov_power_ruler != c.ruler;
		c.gov_power_ruler = c.ruler;
		for(auto const& d : catalog.gov_power_defs) {
			const auto key = d.mechanic + "|" + d.power;
			bool active = preview_has_mechanic(c, d.mechanic);
			if(active && d.available && d.document < catalog.event_documents.size())
				active = preview_eval_trigger(*catalog.event_documents[d.document], d.available, {&catalog, id, (catalog.start_days + int(catalog.today)) / 365, 0, id}) == true;
			double v = preview_gov_power(c, d);
			if(active) {
				if(new_ruler && d.reset_on_new_ruler) v = d.start;
				if(!c.gov_powers_frozen.contains(key)) v += d.growth + preview_country_modifier(c, "monthly_" + d.power);
				v = std::clamp(v, d.min, std::max(d.min, d.max));
				c.gov_powers[key] = v;
			}
			for(size_t i = 0; i < d.scaled_modifiers.size(); ++i) {
				auto const& sc = d.scaled_modifiers[i];
				double share = 0;
				if(active && sc.to != sc.from) {
					share = (v - sc.from) / (sc.to - sc.from);
					if(!sc.extend && (share < 0 || share > 1)) share = 0;
					share = std::clamp(share, 0.0, 1.0);
					if(sc.reverse) share = 1.0 - share;
				}
				auto& applied = c.gov_power_applied[key + "|" + std::to_string(i)];
				if(share == applied) continue;
				for(auto const& [name, value] : sc.modifiers) c.start_modifiers[name] += (share - applied) * value;
				applied = share;
			}
		}
	}
}
// The Holy Roman Empire's monthly imperial authority change (FUN_140707aa0; tooltip keys in brackets), in the
// emperor's modifiers:
// - +0.1 when no member is at war with another member (PEACE_IN_EMPIRE);
// - free cities, at most MAX_FREE_CITIES (12) + max_free_cities, x IMPERIAL_CITY_IA (0.005) x (1 + free_city_imperial_authority);
// - princes (FUN_140708c60): members / HRE_PRINCE_AUTHORITY_THRESHOLD (25) x IMPERIAL_AUTHORITY_FROM_PRINCES (0.075) - 0.075,
//   x (1 + imperial_authority) when positive, / (1 + imperial_authority) when negative (HRE_NUM_PRINCES_IMPACT);
// - LACK_OF_ELECTORS_HIT (-0.1) per elector missing below DESIRED_NUM_OF_ELECTORS (7) + max_electors, and per elector
//   that is a subject (VASSALIZED_ELECTORS);
// - HRE_HERETIC_PENALTY (-0.01) per member not of the empire's religion (catholic), halved after Westphalia (not modelled);
// - HRE_FOREIGN_CONTROL_PENALTY (-0.005) per empire province held by a country that is not a member;
// - + imperial_authority_value; a positive total x (1 + imperial_authority).
// Members: countries whose capital is in the empire. Free cities: members with the free_city reform. Inferred: that the
// prince count includes the emperor, and that the empire's religion is catholic throughout (no Reformation yet).
inline double preview_imperial_authority_month(preview_catalog const& catalog) {
	unsigned emperor = 0;
	for(unsigned k = 1; k < catalog.countries.size(); ++k) if(catalog.countries[k].owned && catalog.countries[k].is_emperor) { emperor = k; break; }
	if(!emperor) return 0;
	auto const& e = catalog.countries[emperor];
	const auto member = [&](unsigned k) {
		auto const& c = catalog.countries[k];
		return c.owned && c.capital && c.capital < catalog.province_profiles.size() && catalog.province_profiles[c.capital].hre;
	};
	int princes = 0, free_cities = 0, electors = 0, vassal_electors = 0, heretics = 0, foreign = 0;
	for(unsigned k = 1; k < catalog.countries.size(); ++k) {
		if(!member(k)) continue;
		auto const& c = catalog.countries[k];
		++princes;
		if(std::ranges::find(c.reform_keys, std::string("free_city")) != c.reform_keys.end()) ++free_cities;
		if(c.is_elector) { ++electors; if(c.overlord) ++vassal_electors; }
		if(c.religion_key != "catholic"sv) ++heretics;
	}
	// Foreign control: owned by a non-member, or by a member that is a non-member's subject (the define's "owned or
	// vassalised"; with it the 1444 save's 78 members, 12 free cities and 21 such provinces give 0.214 a month, exactly
	// the 20.000 -> 20.642 of the 1444.11.13 and 1445.2.2 saves over three monthly ticks).
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(!catalog.province_profiles[p].hre || !o || o >= catalog.countries.size()) continue;
		if(!member(o) || (catalog.countries[o].overlord && !member(catalog.countries[o].overlord))) ++foreign;
	}
	bool peace = true;
	for(auto const& w : catalog.wars) {
		const bool a = std::ranges::any_of(w.attackers, member), d = std::ranges::any_of(w.defenders, member);
		if(a && d) { peace = false; break; }
	}
	const double growth = preview_country_modifier(e, "imperial_authority");
	double total = peace ? 0.1 : 0.0;
	total += std::min(double(free_cities), 12.0 + std::floor(preview_country_modifier(e, "max_free_cities"))) * 0.005 *
		(1.0 + preview_country_modifier(e, "free_city_imperial_authority"));
	double from_princes = double(princes) / 25.0 * 0.075 - 0.075;
	from_princes = from_princes > 0 ? from_princes * (1.0 + growth) : from_princes / (1.0 + growth);
	total += from_princes;
	const double desired = 7.0 + std::floor(preview_country_modifier(e, "max_electors"));
	if(electors < desired) total += (desired - electors) * -0.1;
	total += vassal_electors * -0.1;
	total += heretics * -0.01;
	total += foreign * -0.005;
	total += preview_country_modifier(e, "imperial_authority_value");
	if(total > 0) total *= 1.0 + growth;
	return total;
}
inline void preview_imperial_authority_tick(preview_catalog& catalog) {
	catalog.imperial_authority = std::clamp(catalog.imperial_authority + preview_imperial_authority_month(catalog), 0.0, 100.0);
	preview_sync_emperor_bonuses(catalog);
}
// Provinces whose history gives `trade_goods = unknown` get a good at the start, weighted by each good's `chance`
// (factor x the factors of the modifiers whose conditions hold in the province; an undecided condition counts as not
// holding). The game rolls this per new game (the 1445.2.2 save has Wadai's two unknown provinces as wool); here a fixed
// seed makes it repeatable. The weighted pick itself is inferred, not traced.
// Gives a province a rolled good, replacing one rolled before (its force limits come off first).
inline void preview_set_rolled_goods(preview_catalog& catalog, size_t p, preview_catalog::goods_chance const& g) {
	auto& profile = catalog.province_profiles[p];
	if(profile.goods_key != "unknown"sv) {
		if(p < catalog.province_land_forcelimit.size()) catalog.province_land_forcelimit[p] -= profile.goods_land_forcelimit;
		if(p < catalog.province_naval_forcelimit.size()) catalog.province_naval_forcelimit[p] -= profile.goods_naval_forcelimit;
	}
	profile.goods_key = g.key;
	profile.goods_base_price = g.price;
	profile.goods_land_forcelimit = g.land_forcelimit;
	profile.goods_naval_forcelimit = g.naval_forcelimit;
	if(p < catalog.province_land_forcelimit.size()) catalog.province_land_forcelimit[p] += g.land_forcelimit;
	if(p < catalog.province_naval_forcelimit.size()) catalog.province_naval_forcelimit[p] += g.naval_forcelimit;
	if(const auto name = catalog.goods_labels.find(g.key); name != catalog.goods_labels.end()) {
		const auto at = std::ranges::find(catalog.province_labels, name->second);
		if(at != catalog.province_labels.end()) profile.goods = uint32_t(at - catalog.province_labels.begin());
		else { profile.goods = uint32_t(catalog.province_labels.size()); catalog.province_labels.push_back(name->second); }
	}
}
inline void preview_assign_unknown_goods(preview_catalog& catalog, uint32_t seed) {
	std::mt19937 dice{seed};
	const int year = (catalog.start_days + int(catalog.today)) / 365;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		auto& profile = catalog.province_profiles[p];
		if(profile.goods_key != "unknown"sv || profile.kind != preview_province_kind::land) continue;
		const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		const preview_trigger_scope scope{&catalog, owner, year, uint16_t(p), owner};
		std::vector<double> weights;
		double total = 0;
		for(auto const& g : catalog.goods_chances) {
			auto const& doc = *catalog.event_documents[g.document];
			double w = 0;
			bool have = false;
			for(auto part = doc.nodes[g.chance].first_child; part; part = doc.nodes[part].next_sibling) {
				auto const& n = doc.nodes[part];
				if(!n.block && n.key == "factor"sv) { w = std::atof(n.value.c_str()); have = true; }
				else if(n.block && n.key == "modifier"sv && preview_eval_trigger(doc, part, scope) == true)
					for(auto f = n.first_child; f; f = doc.nodes[f].next_sibling)
						if(!doc.nodes[f].block && doc.nodes[f].key == "factor"sv) w *= std::atof(doc.nodes[f].value.c_str());
			}
			weights.push_back(have ? std::max(0.0, w) : 0.0);
			total += weights.back();
		}
		if(total <= 0) continue;
		double roll = std::uniform_real_distribution<double>(0.0, total)(dice);
		for(size_t i = 0; i < weights.size(); ++i) {
			if(roll < weights[i] || i + 1 == weights.size()) {
				preview_set_rolled_goods(catalog, p, catalog.goods_chances[i]);
				break;
			}
			roll -= weights[i];
		}
	}
}
// A personal union's junior partner shares the senior's ruler (the 1444 save: Sweden, whose history has no monarch before
// 1448, has the Danish king's skills: army tradition 11.07 = 5 + 2 x 3). At load the junior takes the senior's ruler, and
// its start army tradition (5 + 2 x military skill) and monarch power (14 months of gain) follow from it.
// Country history effects the history record does not read (add_prestige, add_army_tradition, change_estate_land_share,
// if blocks ...), run once at the start through the event effects: Ming's add_prestige = 45 gives 50 prestige in the
// 1444 save, and its if blocks the 25 / 10 autonomy of Canton (28.5) and Beijing (13.5).
inline void preview_run_history_effects(preview_catalog& catalog) {
	if(catalog.history_effects_run) return;
	catalog.history_effects_run = true;
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto const& c = catalog.countries[id];
		if(!c.owned || c.history_effects.empty() || c.history_effects_document >= catalog.event_documents.size()) continue;
		const auto document = catalog.event_documents[c.history_effects_document];
		const auto effects = c.history_effects;
		preview_effect_context ctx{&catalog, id};
		bool previous = false;
		for(const auto node : effects) preview_run_effect(*document, node, ctx, previous);
	}
}
inline void preview_start_traditions(preview_catalog& catalog, unsigned id); // eu4_preview_military.hpp
inline void preview_start_union_rulers(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || c.subject_type != "personal_union"sv || !c.overlord || c.overlord >= catalog.countries.size()) continue;
		auto const& senior = catalog.countries[c.overlord];
		if(senior.ruler.empty()) continue;
		preview_copy_ruler(senior, c);
		preview_start_traditions(catalog, id); // the senior ruler's skills (eu4_preview_military.hpp)
		for(size_t k = 0; k < 3; ++k) c.military.power[k] = 14.0 * preview_monthly_power(catalog.defines, c, k);
	}
}
// The monthly decay of base unrest (FUN_1409f3400): UNREST_DECAY (1.0) / 12 a month, down to 0.
inline void preview_base_unrest_month(preview_catalog& catalog) {
	for(auto& u : catalog.province_base_unrest) u = std::max(0.0, u - 1.0 / 12.0);
}
inline preview_unrest preview_province_unrest(preview_catalog const& catalog, uint16_t p) {
	preview_unrest u;
	if(!p || p >= catalog.owners.size() || p >= catalog.province_profiles.size()) return u;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner >= catalog.countries.size()) return u;
	auto const& c = catalog.countries[owner];
	auto const& profile = catalog.province_profiles[p];
	u.local = p < catalog.province_local_unrest.size() ? catalog.province_local_unrest[p] : 0.0;
	u.national = preview_country_modifier(c, "global_unrest") + preview_religion_modifier(catalog, c, "global_unrest");
	// A culture of the owner's group takes the same_culture_group static (tax and manpower only, as the tax already counts it),
	// not non_accepted_culture's local_unrest +2 (1445 save: Guelders' Flemish, Mainz's and Thuringia's Franconian provinces).
	if(!preview_culture_accepted(catalog, c, profile.culture_key) &&
			(c.culture_group_key.empty() || catalog.culture_group_of(profile.culture_key) != catalog.culture_group_of(c.culture_key)))
		u.culture = 2.0 + (c.gov_republic ? -.5 : 0.0);
	if(!profile.religion_key.empty()) {
		const double tolerance = preview_religion_tolerance(catalog, c, profile.religion_key, true);
		u.religion = tolerance > 0 ? -tolerance : -1.25 * tolerance;
		if(profile.religion_key == "catholic"sv) u.catholic = preview_country_modifier(c, "unrest_catholic_provinces");
	}
	u.separatism = catalog.nationalism_unrest * preview_separatism_years(catalog, p); // the nationalism static modifier, a year left
	if(p < catalog.province_base_unrest.size()) u.local += catalog.province_base_unrest[p];
	if(c.patriarch_applied > 0 && profile.religion_key == c.religion_key)
		if(const auto terms = catalog.named_modifiers.find("patriarch_authority_local"); terms != catalog.named_modifiers.end())
			for(auto const& [key, value] : terms->second) if(key == "local_unrest"sv) u.local += value * c.patriarch_applied;
	u.total = u.local + u.national + u.culture + u.religion + u.catholic + u.separatism;
	return u;
}
// Raising and lowering autonomy (the commands FUN_140aa9da0 / FUN_140aaa250, their checks FUN_1403dc1c0 / FUN_1403dca00).
// - Both: the country's own province it controls, and neither autonomy_increased nor autonomy_decreased on it
//   (AUTONOMY_ALREADY_INCED / _DECED), and a change at all (AUTONOMY_*_NO_EFFECT).
// - Lowering: not at war (AUTONOMY_AT_WAR) and autonomy at least DECREASE_AUTONOMY_MIN (10); DECREASE_AUTONOMY_STEP
//   (-25); the province gets autonomy_decreased (local_unrest +10) and loses recent_uprising (not simulated).
// - Raising: autonomy at most INCREASE_AUTONOMY_MAX (91), not the capital (CAPITAL_MAX_AUTONOMY 0); INCREASE_AUTONOMY_STEP
//   (+25); the province gets autonomy_increased (local_unrest -10).
// - The modifier lasts AUTONOMY_CHANGE_DURATION (10950 days) x (1 + autonomy_change_time) (FUN_1403fa650).
// Not ported: the authority cost or gain for Inti countries (AUTHORITY_FROM_AUTONOMY) and a religious condition on raising.
inline bool preview_can_change_autonomy(preview_catalog const& catalog, unsigned country, uint16_t p, bool raise) {
	if(!country || country >= catalog.countries.size() || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	if(p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != country) return false;
	auto const& profile = catalog.province_profiles[p];
	if(std::ranges::any_of(profile.event_modifiers, [](auto const& m) { return m.name == "autonomy_increased"sv || m.name == "autonomy_decreased"sv; })) return false;
	// can_increase_autonomy / can_decrease_autonomy (common/scripted_functions; ROOT the province).
	if(!preview_scripted_function_province(catalog, raise ? "can_increase_autonomy" : "can_decrease_autonomy", p, country, nullptr)) return false;
	const double autonomy = profile.local_autonomy;
	if(raise) {
		if(autonomy > catalog.defines.get("NEconomy.INCREASE_AUTONOMY_MAX", 91.0) || catalog.countries[country].capital == p) return false;
		return autonomy < 100.0;
	}
	const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, country) != w.attackers.end() || std::ranges::find(w.defenders, country) != w.defenders.end(); });
	return !at_war && autonomy >= catalog.defines.get("NEconomy.DECREASE_AUTONOMY_MIN", 10.0);
}
inline bool preview_change_autonomy(preview_catalog& catalog, unsigned country, uint16_t p, bool raise, preview_day today) {
	if(!preview_can_change_autonomy(catalog, country, p, raise)) return false;
	auto& profile = catalog.province_profiles[p];
	const double before = profile.local_autonomy;
	preview_apply_province_modifiers(catalog, p, {{"local_autonomy", raise ? catalog.defines.get("NEconomy.INCREASE_AUTONOMY_STEP", 25.0) : catalog.defines.get("NEconomy.DECREASE_AUTONOMY_STEP", -25.0)}}, 1.0);
	if(profile.local_autonomy == before) return false;
	const std::string name = raise ? "autonomy_increased" : "autonomy_decreased";
	if(const auto found = catalog.named_modifiers.find(name); found != catalog.named_modifiers.end()) {
		const double days = 10950.0 * (1.0 + preview_country_modifier(catalog.countries[country], "autonomy_change_time"));
		profile.event_modifiers.push_back({name, preview_day(std::min(2147483647.0, double(today) + days))});
		preview_apply_province_modifiers(catalog, p, found->second, 1.0);
	}
	preview_absolutism_action(catalog, country, raise ? "increase_autonomy_command" : "decrease_autonomy_command", p);
	return true;
}
// Devastation, monthly (FUN_140a2bac0, the province's monthly change):
// - CONTROL_DEVASTATION_IMPACT (-1) / 12 when the owner controls the province, with no siege there (+0x388) and not
//   blockaded (flag 0x40); PASSIVE_DEVASTATION_IMPACT (-10) / 12 for an unowned province; SURRENDER_DEVASTATION_IMPACT
//   (-3.4) / 12 for an owner in unconditional surrender (not simulated);
// - + the province's local_monthly_devastation (modifier 300) and the owner's global_monthly_devastation (0x1b1): the
//   static modifiers occupied (+0.2), under_siege (+0.1) and blockaded (+0.25), and the province's timed modifiers
//   (scorched_earth +0.25, event modifiers);
// - forts and revanchism (below); not ported: migratory tribes.
// Devastation stays within 0..100. The devastation static modifier (goods produced -200%, manpower and sailors -200%,
// development cost +20%, institution spread -200%, supply -50% at 100) applies in proportion (inferred, as for
// over_extension); the preview applies its goods, manpower and development cost terms.
inline double preview_devastation_change(preview_catalog const& catalog, uint16_t p) {
	if(!p || p >= catalog.owners.size() || p >= catalog.province_profiles.size() || catalog.province_profiles[p].kind != preview_province_kind::land) return 0.0;
	const unsigned owner = catalog.owners[p];
	const unsigned controller = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : owner;
	const bool sieged = std::ranges::any_of(catalog.sieges, [&](auto const& s) { return s.province == p; });
	const bool blockaded = p < catalog.province_blockaded.size() && catalog.province_blockaded[p];
	double change = 0;
	if(!owner) change += -10.0 / 12.0;
	else if(controller == owner && !sieged && !blockaded) {
		change += -1.0 / 12.0;
		// Forts (FUN_140a273a0): the adjacent province the owner owns and controls with the highest fort level, else
		// (approximated) the province's own fort; FORT_DEVASTATION_IMPACT (-10) x that level / the highest fort level
		// among the owner's provinces (the country's +0x2020, taken to be that) / 12.
		double fort = 0, highest = 0;
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p])
				if(q < catalog.owners.size() && catalog.owners[q] == owner && (q >= catalog.controllers.size() || !catalog.controllers[q] || catalog.controllers[q] == owner))
					fort = std::max(fort, catalog.province_profiles[q].fort_level);
		if(fort <= 0) fort = catalog.province_profiles[p].fort_level;
		if(fort > 0) {
			for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
				if(catalog.owners[q] == owner) highest = std::max(highest, catalog.province_profiles[q].fort_level);
			if(highest > 0) change += catalog.defines.get("NMilitary.FORT_DEVASTATION_IMPACT", -10.0) * fort / highest / 12.0;
		}
		// Revanchism: REVANCHISM_DEVASTATION_IMPACT (-0.02) x the owner's revanchism / 12.
		if(owner < catalog.countries.size()) change += catalog.defines.get("NMilitary.REVANCHISM_DEVASTATION_IMPACT", -0.02) * catalog.countries[owner].revanchism / 12.0;
	}
	if(owner && controller != owner) change += catalog.occupied_devastation;
	if(sieged) change += catalog.siege_devastation;
	if(blockaded) change += catalog.blockade_devastation;
	change += preview_province_timed_modifier(catalog, p, "local_monthly_devastation");
	if(owner && owner < catalog.countries.size()) change += preview_country_modifier(catalog.countries[owner], "global_monthly_devastation");
	return change;
}
// Revanchism decays by REVANCHISM_MONTHLY_DECAY (0.833) a month (the monthly country update FUN_1402f2f20). Its effect
// (FUN_140934fb0, the country's modifier slot +0x248) is the static modifier recovery_motivation (static slot 0x9f0:
// global_tax_modifier +0.5, manpower_recovery_speed +0.5, global_unrest -5, interest -1 ...) x revanchism / 100, applied
// here as the change since last month.
inline void preview_revanchism_month(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		c.revanchism = std::max(0.0, c.revanchism - catalog.defines.get("NDiplomacy.REVANCHISM_MONTHLY_DECAY", 0.833));
		const double share = c.revanchism / 100.0, delta = share - c.revanchism_applied;
		if(delta == 0) continue;
		for(auto const& [key, value] : catalog.recovery_motivation_modifiers) c.start_modifiers[key] += value * delta;
		c.revanchism_applied = share;
	}
}
// Corruption, monthly (the country update FUN_1402f36c0): + the yearly_corruption modifier (0xb1, FUN_1403ed730) / 12,
// kept within 0 and 100 (FUN_1402c61b0). Sources of yearly_corruption besides ideas, reforms and the static modifiers
// already applied (positive_stability, over_extension ...):
//  - lagging technology (FUN_140937430): when the country's highest and lowest of its three technology levels differ by
//    more than 2, (difference - 2) x LAGGINGTECH_CORRUPTION (0.1), at most LAGGINGTECH_CORRUPTION_MAX (0.5).
// Its effect (FUN_140938b90, the country slot +0xa00) is the static modifier corruption x corruption / 100, applied here
// as the change since last month.
//
// Rooting out corruption (FUN_1403ed920): the static modifier root_out_corruption x u, where u is the share of the budget
// slider (+0xed4) needed: the smallest multiple of 0.01 with 12 x corruption + the yearly corruption without it + u x
// root_out's yearly_corruption <= 0, within 0 and the slider (applied by FUN_140938b90). Its monthly cost (FUN_1403ed850,
// expense 0x1b) is CORRUPTION_COST (0.05) x the autonomy-adjusted development (+0xe20, FUN_140338dd0: development x
// (1 - autonomy / 100) over the owned provinces) x u.
inline double preview_root_out_yearly(preview_catalog const& catalog) {
	double r = 0;
	for(auto const& [key, value] : catalog.root_out_modifiers) if(key == "yearly_corruption"sv) r += value;
	return r;
}
inline double preview_root_out_share(preview_catalog const& catalog, preview_country const& c) {
	const double r = preview_root_out_yearly(catalog);
	if(r >= 0 || c.root_out_slider <= 0) return 0.0;
	const double base = preview_country_modifier(c, "yearly_corruption") - c.root_out_applied * r;
	const double needed = std::ceil(std::max(0.0, (12.0 * c.corruption + base) / -r) * 100.0 - 1e-9) / 100.0;
	return std::clamp(needed, 0.0, std::min(1.0, c.root_out_slider));
}
inline double preview_autonomy_adjusted_development(preview_catalog const& catalog, unsigned country) {
	double total = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size())) {
		auto const& profile = catalog.province_profiles[p];
		total += double(profile.development[0] + profile.development[1] + profile.development[2]) * (1.0 - preview_effective_autonomy(catalog, p) / 100.0);
	}
	return total;
}
inline double preview_root_out_cost(preview_catalog const& catalog, unsigned country) {
	// NCountry.CORRUPTION_COST (0.05) per autonomy-adjusted development a month at the full slider.
	return country < catalog.countries.size() ? catalog.defines.get("NCountry.CORRUPTION_COST", 0.05) * preview_autonomy_adjusted_development(catalog, country) * catalog.countries[country].root_out_applied : 0.0;
}
// Ages, monthly (FUN_140771000 from the monthly game update FUN_14075d690): while the next age's can_start holds
// (FUN_14008bac0; the ages' start years are not tested there), its progress (game +0x2428) gains 100 /
// AGE_USHER_IN_TIME (120 months). At 100 the next age begins, the progress returns to 0 and on_new_age (on_actions
// +0xe48) fires for every country (the game's country list at +0x1ce8; Mercator: the countries that exist). The age's
// other effects are not run. can_start is evaluated with no country in scope; an undecided condition stops progress.
inline void preview_ages_month(preview_catalog& catalog, int year, std::mt19937* dice = nullptr) {
	const auto next = catalog.current_age_index; // 1-based current; the next age's 0-based index
	if(!next || next >= catalog.age_defs.size()) return;
	auto const& age = catalog.age_defs[next];
	if(age.can_start && age.document < catalog.event_documents.size()) {
		const preview_trigger_scope scope{&catalog, 0, year};
		if(preview_eval_trigger(*catalog.event_documents[age.document], age.can_start, scope) != true) return;
	}
	catalog.age_progress += 100.0 / std::max(1.0, catalog.defines.get("NGame.AGE_USHER_IN_TIME", 120.0));
	if(catalog.age_progress < 100.0 - 1e-9) return;
	catalog.age_progress = 0;
	catalog.current_age_index = next + 1;
	catalog.current_age_key = age.key;
	catalog.current_age = age.title;
	for(unsigned id = 1; id < catalog.countries.size(); ++id)
		if(catalog.countries[id].owned) preview_fire_on_action(catalog, "on_new_age", id, dice);
}
// Absolutism, monthly (FUN_1402f36c0): when the current age enables it (its absolutism block; FUN_1403fa490 reads the
// age's flag at +0xe8), + yearly_absolutism (0x112) / 12 (FUN_1402a0a20), within 0 and max_absolutism (0x113). A
// revolutionary country gains yearly_revolutionary_zeal instead (not modelled).
inline void preview_absolutism_month(preview_catalog& catalog) {
	if(!catalog.current_age_index || catalog.current_age_index > catalog.age_defs.size() || !catalog.age_defs[catalog.current_age_index - 1].absolutism) return;
	for(auto& k : catalog.countries)
		if(k.owned)
			k.absolutism = preview_fixed_month(k.absolutism, preview_country_modifier(k, "yearly_absolutism"), std::max(0.0, preview_country_modifier(k, "max_absolutism")));
}
// Great power score (FUN_1407cf0c0 x FUN_1407cb730, in the ranking FUN_1407cdf50):
//  - the country's development (+0xe1c: FUN_140338dd0 without the autonomy reduction) + GREAT_POWER_SUBJECT_CONTRIBUTION
//    (0.5) x its subjects' development;
//  - x 1.5^-n, n the institutions that have spawned and the country has not embraced (FUN_141706370 / FUN_141706490 on
//    1.5, read as a logarithm and an exponential).
// The ranking takes countries that are nobody's subject (the overlord tag's valid byte +0x18f7 is 0) and own
// provinces, and keeps the best NUM_OF_GREAT_POWERS (8). Not modelled: the leaving great powers (LEAVING_GREAT_POWER_YEARS)
// that stay listed for 5 years.
inline double preview_great_power_score(preview_catalog const& catalog, unsigned id) {
	if(!id || id >= catalog.countries.size()) return 0.0;
	const auto development_of = [&](unsigned who) {
		double d = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, who, catalog.province_profiles.size()))
			if(catalog.owners[p] == who) { auto const& v = catalog.province_profiles[p].development; d += v[0] + v[1] + v[2]; }
		return d;
	};
	auto const& c = catalog.countries[id];
	double score = development_of(id);
	// Tributaries do not count (inferred: the 1445 save has Ming 1102, its own development, where its tributaries' half
	// would give 1555; Majapahit, Ava and Okayama likewise).
	for(auto const& [subject, type] : c.subjects) if(subject >= catalog.countries.size() || catalog.countries[subject].subject_type != "tributary_state"sv) score += .5 * development_of(subject);
	int missing = 0;
	for(size_t i = 0; i < catalog.institution_spawned.size() && i < catalog.institution_keys.size(); ++i)
		if(catalog.institution_spawned[i] && std::ranges::find(c.institutions, catalog.institution_keys[i]) == c.institutions.end()) ++missing;
	return score * std::pow(1.5, -double(missing));
}
inline void preview_rank_great_powers(preview_catalog& catalog) {
	std::vector<unsigned> owning(catalog.countries.size(), 0);
	for(size_t p = 1; p < catalog.owners.size(); ++p) if(catalog.owners[p] < owning.size()) ++owning[catalog.owners[p]];
	std::vector<std::pair<double, unsigned>> ranked;
	for(unsigned id = 1; id < catalog.countries.size(); ++id)
		if(owning[id] && !catalog.countries[id].overlord) ranked.emplace_back(preview_great_power_score(catalog, id), id);
	std::ranges::sort(ranked, std::greater<>{});
	catalog.great_powers.clear();
	for(size_t k = 0; k < ranked.size() && k < 8; ++k) catalog.great_powers.push_back(ranked[k].second);
}
// The start's cardinals (FUN_140db6c40): MIN_CARDINALS (7) + the years since the scenario start (at most MAX_CARDINALS
// 49), chosen by FUN_140a47e10 among the provinces of the Papacy's religion (catholic) whose owner shares it and that
// have no cardinal. A province's weight (FUN_140dbc840), when its development is at least MINIMUM_DEVELOPMENT_ALLOWED
// (10):
//   unity x (1 + owner development / COUNTRY_DEVELOPMENT_DIVIDER 200) x development / (1 + 0.5 x (the owner's
//   cardinals so far)),
// unity being the owner's religious unity (+0xee0 + the religious_unity modifier, within 0 and 1; 1 with
// no_religion_penalty). Approximations: religious unity is not computed by Mercator and is taken as the share of the
// owner's development in its state religion; eu4.exe keeps a running top list over provinces in order, Mercator picks
// the best weight one at a time. Cardinals added later (FUN_140db6a70, a random pick among the NUMBER_OF_POSSIBLE_CARDINALS
// 10 best) and cardinals' deaths are not modelled.
// Religious unity's share counts a province whose religion is the state's, the country's syncretic (secondary) religion, or a
// heresy the country tolerates (its heretic tolerance from base values, religion and traditions above 0). Inferred from
// the 1445 save's religious_unity: Bosnia, Athens, Naxos and Cyprus (Orthodox provinces, heretic tolerance 2) hold 1.0, as do
// the Tengri hordes whose provinces are of their syncretic Confucian or Vajrayana faith; 615 of 651 countries fit (610 with the
// state religion alone). A Catholic country's Orthodox provinces count as well (inferred, cause not found: Venice, Hungary,
// Poland, Masovia, Lithuania and Albania hold 1.0 at heretic tolerance -2; 11 of 12 Catholic countries with Orthodox provinces
// fit, Genoa 0.836 against 0.887; the reverse, Herzegovina's Catholic provinces, does not fit). 621 of 651 fit.
inline bool preview_counts_for_unity(preview_catalog const& catalog, preview_country const& c, std::string const& religion) {
	if(religion == c.religion_key || (!c.secondary_religion_key.empty() && religion == c.secondary_religion_key)) return true;
	if(c.religion_key == "catholic"sv && religion == "orthodox"sv) return true;
	return c.tolerance[1] > 0 && !religion.empty() && catalog.religion_group_of(religion) == c.religion_group_key;
}
// The cardinal weight of every eligible province (FUN_140dbc840), given the cardinals each country holds.
inline std::vector<std::pair<double, uint16_t>> preview_cardinal_weights(preview_catalog const& catalog, std::vector<int> const& held) {
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	std::vector<double> development(catalog.countries.size(), 0.0), faithful(catalog.countries.size(), 0.0);
	for(size_t p = 1; p < provinces; ++p) {
		const auto o = catalog.owners[p];
		if(!o || o >= catalog.countries.size()) continue;
		auto const& d = catalog.province_profiles[p].development;
		development[o] += d[0] + d[1] + d[2];
		if(preview_counts_for_unity(catalog, catalog.countries[o], catalog.province_profiles[p].religion_key)) faithful[o] += d[0] + d[1] + d[2];
	}
	std::vector<std::pair<double, uint16_t>> weights;
	for(size_t p = 1; p < provinces; ++p) {
		auto const& pr = catalog.province_profiles[p];
		const auto o = catalog.owners[p];
		if(!o || o >= catalog.countries.size() || pr.religion_key != "catholic"sv || catalog.countries[o].religion_key != "catholic"sv) continue;
		if(std::ranges::find(catalog.cardinals, uint16_t(p)) != catalog.cardinals.end()) continue;
		const double dev = pr.development[0] + pr.development[1] + pr.development[2];
		if(dev < 10.0) continue;
		const double unity = development[o] > 0 ? std::clamp(faithful[o] / development[o] + preview_country_modifier(catalog.countries[o], "religious_unity"), 0.0, 1.0) : 0.0;
		const double weight = unity * (1.0 + development[o] / 200.0) * dev / (1.0 + .5 * held[o]);
		if(weight > 0) weights.emplace_back(weight, uint16_t(p));
	}
	return weights;
}
inline std::vector<int> preview_cardinals_held(preview_catalog const& catalog) {
	std::vector<int> held(catalog.countries.size(), 0);
	for(const auto p : catalog.cardinals) if(p < catalog.owners.size() && catalog.owners[p] < held.size()) ++held[catalog.owners[p]];
	return held;
}
inline void preview_start_cardinals(preview_catalog& catalog) {
	catalog.cardinals.clear();
	catalog.cardinals_placed = true;
	for(int k = 0; k < 7; ++k) {
		const auto weights = preview_cardinal_weights(catalog, preview_cardinals_held(catalog));
		if(weights.empty()) break;
		catalog.cardinals.push_back(std::ranges::max(weights).second);
	}
}
// Cardinals each year:
//  - removed (FUN_140db5bf0) when their province or its owner is no longer of the Papacy's religion, or when the owner
//    holds more than MAX_CARDINALS_PER_COUNTRY (7). Cardinals have no age.
//  - one added (FUN_140db6a70 from the yearly FUN_140db5a40) while there are fewer than MAX_CARDINALS (49): the
//    NUMBER_OF_POSSIBLE_CARDINALS (10) best weights are listed (FUN_140a47e10) and one is picked uniformly at random
//    (the first draw; the weighted walk after it only ends the loop).
// How often the removal runs is not traced; Mercator runs it with the yearly addition.
// Reform desire, yearly (FUN_140db5a40): + scale x REFORM_DESIRE_PER_YEAR (0.002), within 0 and 2. It starts at 0
// (the saves agree), but the saves show another, larger source not found yet (0.049 by 1445.2.2, 1.121 by 1517), so
// this grows far too slowly.
inline void preview_reform_desire_year(preview_catalog& catalog) {
	catalog.reform_desire = std::clamp(catalog.reform_desire + catalog.reform_desire_scale * catalog.defines.get("NReligion.REFORM_DESIRE_PER_YEAR", 0.002), 0.0, 2.0);
}
inline void preview_cardinals_year(preview_catalog& catalog, std::mt19937& dice) {
	if(!catalog.cardinals_placed) return;
	auto held = preview_cardinals_held(catalog);
	std::erase_if(catalog.cardinals, [&](uint16_t p) {
		const auto o = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		const bool drop = !o || o >= catalog.countries.size() || catalog.province_profiles[p].religion_key != "catholic"sv ||
			catalog.countries[o].religion_key != "catholic"sv || held[o] > 7;
		if(drop && o < held.size()) --held[o];
		return drop;
	});
	if(catalog.cardinals.size() >= 49) return;
	auto weights = preview_cardinal_weights(catalog, preview_cardinals_held(catalog));
	if(weights.empty()) return;
	std::ranges::sort(weights, std::greater<>{});
	if(weights.size() > 10) weights.resize(10);
	catalog.cardinals.push_back(weights[std::uniform_int_distribution<size_t>(0, weights.size() - 1)(dice)].second);
}
// Province triggered modifiers, monthly: an added modifier whose potential and trigger hold in the province (its
// owner's scope) has its modifiers applied; one that stops holding, or is removed, has them taken away. How often
// eu4.exe re-evaluates them is not traced. Their on_activation / on_deactivation effects run in the province's scope
// (the obsidian sources' MAY_active_obsidian_source, province_trade_power_value 2.5, held by all seven in the 1445 save).
inline void preview_triggered_modifiers_month(preview_catalog& catalog) {
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
		auto& profile = catalog.province_profiles[p];
		if(profile.triggered_modifiers.empty() && profile.triggered_active.empty()) continue;
		std::vector<std::string> active;
		for(auto const& name : profile.triggered_modifiers) {
			const auto def = catalog.province_triggered_modifiers.find(name);
			if(def == catalog.province_triggered_modifiers.end() || def->second.document >= catalog.event_documents.size()) continue;
			auto const& d = *catalog.event_documents[def->second.document];
			const preview_trigger_scope scope{&catalog, catalog.owners[p], int((catalog.start_days + catalog.today) / 365), uint16_t(p)};
			bool holds = true;
			for(const auto block : {def->second.potential, def->second.trigger})
				if(block && preview_eval_trigger(d, block, scope) != true) holds = false;
			if(holds) active.push_back(name);
		}
		for(auto const& name : profile.triggered_active)
			if(std::ranges::find(active, name) == active.end())
				if(const auto def = catalog.province_triggered_modifiers.find(name); def != catalog.province_triggered_modifiers.end()) {
					preview_apply_province_modifiers(catalog, uint16_t(p), def->second.modifiers, -1.0);
					if(def->second.on_deactivation) {
						preview_effect_context ctx{&catalog, catalog.owners[p]};
						ctx.province = uint16_t(p);
						preview_run_effects(*catalog.event_documents[def->second.document], def->second.on_deactivation, ctx);
					}
				}
		for(auto const& name : active)
			if(std::ranges::find(profile.triggered_active, name) == profile.triggered_active.end()) {
				auto const& def = catalog.province_triggered_modifiers.at(name);
				preview_apply_province_modifiers(catalog, uint16_t(p), def.modifiers, 1.0);
				if(def.on_activation) {
					preview_effect_context ctx{&catalog, catalog.owners[p]};
					ctx.province = uint16_t(p);
					preview_run_effects(*catalog.event_documents[def.document], def.on_activation, ctx);
				}
			}
		catalog.province_profiles[p].triggered_active = std::move(active);
	}
}
// Ruler personalities (FUN_140312c50, the country update): an adult ruler (AGE_OF_ADULTHOOD 15) has 1 personality,
// a second after FIRST_EXTRA_PERSONALITY (10) years of rule and a third after another YEARS_PER_EXTRA_PERSONALITY (15),
// at most 1 + MAX_EXTRA_PERSONALITIES (3). Each new one (FUN_140a4f9f0) is picked uniformly from a list holding every
// personality the ruler lacks, whose allow and ruler_allow allow hold, as many times as its weight: the chance base 1
// (FUN_140ab4650; the role's base is 0) + the factor of each chance modifier whose conditions hold, in ruler_allow's
// chance and the general chance, in whole points. Regencies get none. Heirs' and consorts' personalities are not
// modelled.
inline double preview_personality_weight(preview_catalog const& catalog, preview_catalog::personality_def const& def, preview_trigger_scope const& scope, uint32_t role_chance) {
	auto const& d = *catalog.event_documents[def.document];
	double weight = 1.0;
	for(const auto block : {role_chance, def.chance}) {
		if(!block) continue;
		for(auto m = d.nodes[block].first_child; m; m = d.nodes[m].next_sibling) {
			if(!d.nodes[m].block || d.nodes[m].key != "modifier"sv) continue;
			double factor = 0;
			for(auto f = d.nodes[m].first_child; f; f = d.nodes[f].next_sibling)
				if(!d.nodes[f].block && d.nodes[f].key == "factor"sv) factor = std::atof(d.nodes[f].value.c_str());
			if(preview_eval_trigger(d, m, scope) == true) weight += factor;
		}
	}
	return std::floor(weight);
}
// Fills `held` up to `target` personalities for one role (0 ruler, 1 heir, 2 consort): FUN_140a4f9f0's pick.
inline void preview_roll_personalities(preview_catalog const& catalog, std::vector<std::string>& held, size_t target, int role,
		preview_trigger_scope const& scope, std::mt19937& dice) {
	while(held.size() < target) {
		std::vector<size_t> list;
		for(size_t k = 0; k < catalog.personality_defs.size(); ++k) {
			auto const& def = catalog.personality_defs[k];
			if(std::ranges::find(held, def.key) != held.end()) continue;
			const auto allow = role == 0 ? def.ruler_allow : role == 1 ? def.heir_allow : def.consort_allow;
			const auto chance = role == 0 ? def.ruler_chance : role == 1 ? def.heir_chance : def.consort_chance;
			if(def.allow && preview_eval_trigger(*catalog.event_documents[def.document], def.allow, scope) != true) continue;
			if(allow && preview_eval_trigger(*catalog.event_documents[def.document], allow, scope) != true) continue;
			const double w = preview_personality_weight(catalog, def, scope, chance);
			for(int n = 0; n < int(w); ++n) list.push_back(k);
		}
		if(list.empty()) break;
		held.push_back(catalog.personality_defs[list[std::uniform_int_distribution<size_t>(0, list.size() - 1)(dice)]].key);
	}
}
// Heirs and consorts (FUN_140a500e0) count by age instead: 1 at AGE_OF_ADULTHOOD (15), 2 at 15 + 10, then one more every
// 15 years, at most 3.
inline size_t preview_personalities_by_age(int age) {
	if(age < 15) return 0;
	if(age < 25) return 1;
	return age < 40 ? 2 : 3;
}
// AI personalities (common/ai_personalities): each AI country draws one at the start, weighted by the chance block (its
// factor times the factor of each modifier block whose triggers hold; human has factor 0). The 1445 save has ai_militarist
// 203, ai_balanced 166, ai_capitalist 148, ai_diplomat 148. Not modelled: redrawing on a new ruler.
inline void preview_start_ai_personalities(preview_catalog& catalog, unsigned player, std::mt19937& dice) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || preview_human(catalog, id, player) || !c.ai_personality.empty()) continue;
		std::vector<double> weights;
		for(auto const& def : catalog.ai_personality_defs) {
			double weight = 0;
			if(def.chance && def.document < catalog.event_documents.size()) {
				auto const& doc = *catalog.event_documents[def.document];
				const preview_trigger_scope scope{&catalog, id, year};
				weight = 1;
				for(auto f = doc.nodes[def.chance].first_child; f; f = doc.nodes[f].next_sibling) {
					auto const& fn = doc.nodes[f];
					if(!fn.block && fn.key == "factor"sv) weight *= std::atof(fn.value.c_str());
					else if(fn.block && fn.key == "modifier"sv) {
						double factor = 1;
						for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
							if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
						if(preview_eval_trigger(doc, f, scope) == true) weight *= factor;
					}
				}
			}
			weights.push_back(std::max(0.0, weight));
		}
		// The draw (traced, CAIStrategy::Recalculate FUN_140182580): each personality rolls rand % its weight (whole
		// numbers; none at 0), and the highest roll wins, the first on a tie (was a weighted roulette draw).
		int best = 0;
		for(size_t i = 0; i < weights.size(); ++i) {
			const int w = int(weights[i]);
			if(w <= 0) continue;
			const int roll = int(std::uniform_int_distribution<int>(0, w - 1)(dice));
			if(best < roll) { best = roll; c.ai_personality = catalog.ai_personality_defs[i].key; }
		}
	}
}
// Factions (common/factions) of a country whose government reforms list them (merchant republics, Ming's celestial
// empire, pirate republics). Start influence: the first faction listed 40, the others share 60 (the 1445 save's untouched
// EIC, VOC, NSS, PRY, TOR and LIB show 40/30/30 with the first, MIL, faction at 40; inferred, not traced). The faction
// with the most influence is in power and its modifier applies.
inline void preview_sync_factions(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		std::string top;
		double best = -1;
		for(auto const& [key, influence] : c.factions) if(influence > best) { best = influence; top = key; }
		if(top == c.faction_applied) continue;
		if(const auto old = catalog.faction_defs.find(c.faction_applied); old != catalog.faction_defs.end())
			for(auto const& [key, value] : old->second.modifiers) c.start_modifiers[key] -= value;
		if(const auto now = catalog.faction_defs.find(top); now != catalog.faction_defs.end())
			for(auto const& [key, value] : now->second.modifiers) c.start_modifiers[key] += value;
		c.faction_applied = top;
	}
}
// With Mandate of Heaven the Emperor of China starts without factions: common/factions/00_factions.txt says the Celestial
// Empire factions are "cleared and replaced by Empire of China at start of game if MoH DLC is active" (engine code, not
// script; not traced in eu4.exe). Evidence: the 1445 save, without the DLC, keeps MNG's three factions; Codex's live
// EU4 with it drops them (Harbor #91).
inline void preview_start_factions(preview_catalog& catalog) {
	const bool mandate = std::ranges::find(catalog.active_dlcs, "Mandate of Heaven") != catalog.active_dlcs.end();
	for(auto& c : catalog.countries) {
		if(!c.owned || !c.factions.empty()) continue;
		if(mandate)
			if(const auto found = c.start_facts.find("is_emperor_of_china"); found != c.start_facts.end() && found->second == "yes") continue;
		std::vector<std::string> keys;
		for(auto const& r : c.reform_keys)
			if(const auto found = catalog.reform_data_by_key.find(r); found != catalog.reform_data_by_key.end())
				for(auto const& a : found->second.attributes)
					if(a.starts_with("faction:") && std::ranges::find(keys, a.substr(8)) == keys.end()) keys.push_back(a.substr(8));
		for(size_t i = 0; i < keys.size(); ++i)
			c.factions.emplace_back(keys[i], i == 0 ? 40.0 : keys.size() > 1 ? 60.0 / double(keys.size() - 1) : 0.0);
	}
	preview_sync_factions(catalog);
}
// The AI's faction boost (eu4.exe FUN_140158d20, monthly with the AI): the faction of the monarch power its personality
// favours (ADM for ai_capitalist and ai_balanced, DIP for ai_diplomat and ai_colonialist, MIL for ai_militarist) gets
// FACTION_BOOST_SIZE (10) for PS_FACTION_BOOST (10) of that power when it is not already in power. The others lose the 10
// evenly (inferred from the 1445 save: 40/30/30 becomes 35/25/40 for VEN, GEN, RAG, PSK (balanced) and NOV, HSA
// (capitalist), and Ming (diplomat) 35/40/25). Not modelled: the reserve test on the power (country +0x260) and drift.
inline void preview_ai_faction_boost(preview_catalog& catalog, unsigned player) {
	const double boost_cost = catalog.defines.get("NCountry.PS_FACTION_BOOST", 10.0), boost_size = catalog.defines.get("NCountry.FACTION_BOOST_SIZE", 10.0);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || preview_human(catalog, id, player) || c.factions.size() < 2) continue;
		auto const& p = c.ai_personality;
		const int power = p == "ai_capitalist"sv || p == "ai_balanced"sv ? 0 : p == "ai_diplomat"sv || p == "ai_colonialist"sv ? 1 : p == "ai_militarist"sv ? 2 : -1;
		if(power < 0 || c.military.power[size_t(power)] < boost_cost) continue;
		for(size_t i = 0; i < c.factions.size(); ++i) {
			const auto def = catalog.faction_defs.find(c.factions[i].first);
			if(def == catalog.faction_defs.end() || def->second.power != power || c.faction_applied == c.factions[i].first) continue;
			c.factions[i].second += boost_size;
			for(size_t j = 0; j < c.factions.size(); ++j)
				if(j != i) c.factions[j].second = std::max(0.0, c.factions[j].second - boost_size / double(c.factions.size() - 1));
			c.military.power[size_t(power)] -= boost_cost;
			break;
		}
	}
	preview_sync_factions(catalog);
}
// The ruler's personalities give their country modifiers (common/ruler_personalities: greedy_personality global_tax_modifier
// -0.1, industrious_personality global_trade_goods_size_modifier +0.1 ...). Mercator had rolled them for triggers only. The
// 1445 save: Luneburg's and Pattala's tax is base x 1.0 against 1.1 elsewhere (greedy rulers); Crimea's, Tyo's and Rifu's
// production raw goods x 1.02 x 1.1 (industrious). Heir and consort personalities are not applied (their effect is not
// established).
inline void preview_sync_personality_modifiers(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		std::unordered_map<std::string, double> want;
		if(c.owned && !c.ruler.empty() && !c.regency)
			for(auto const& key : c.ruler_personalities)
				for(auto const& def : catalog.personality_defs)
					if(def.key == key) { for(auto const& [m, v] : def.modifiers) want[m] += v; break; }
		for(auto& [m, applied] : c.personality_applied) {
			const double now = want.contains(m) ? want[m] : 0.0;
			if(now != applied) { c.start_modifiers[m] += now - applied; applied = now; }
		}
		for(auto const& [m, v] : want)
			if(!c.personality_applied.contains(m)) { c.start_modifiers[m] += v; c.personality_applied[m] = v; }
	}
}
inline void preview_ruler_personalities_month(preview_catalog& catalog, std::mt19937& dice) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned) continue;
		const preview_trigger_scope scope{&catalog, id, year};
		if(!c.ruler.empty() && !c.regency) {
			const int age = c.ruler_birth != INT_MIN ? (int(catalog.today) - c.ruler_birth) / 365 : c.ruler_age;
			if(age >= 15) {
				const int reign = c.ruler_inauguration != INT_MIN ? (int(catalog.today) - c.ruler_inauguration) / 365 : 0;
				c.personalities_rolled = true; // the held ones are known while the new ones are picked
				preview_roll_personalities(catalog, c.ruler_personalities, 1 + (reign >= 10 ? 1 : 0) + (reign >= 25 ? 1 : 0), 0, scope, dice);
			}
		}
		if(!c.heir.empty() && c.heir_birth != INT_MIN)
			preview_roll_personalities(catalog, c.heir_personalities, preview_personalities_by_age((int(catalog.today) - c.heir_birth) / 365), 1, scope, dice);
		if(c.has_consort && c.consort_birth != INT_MIN)
			preview_roll_personalities(catalog, c.consort_personalities, preview_personalities_by_age((int(catalog.today) - c.consort_birth) / 365), 2, scope, dice);
	}
	preview_sync_personality_modifiers(catalog);
}
inline void preview_corruption_month(preview_catalog& catalog) {
	for(auto& c : catalog.countries) {
		if(!c.owned) continue;
		const auto [low, high] = std::ranges::minmax(c.tech);
		const double lag = high - low > 2 ? std::min(catalog.defines.get("NCountry.LAGGINGTECH_CORRUPTION_MAX", 0.5),
			double(high - low - 2) * catalog.defines.get("NCountry.LAGGINGTECH_CORRUPTION", 0.1)) : 0.0;
		c.start_modifiers["yearly_corruption"] += lag - c.tech_lag_corruption;
		c.tech_lag_corruption = lag;
		// The AI roots out corruption through the budget's corruption post (eu4.exe FUN_140121220). Its slider (+0xed4) is
		// the post's spending (+0x450) / the full cost, at most 1 (FUN_1400b0fa0). The post's maximum, with x the corruption,
		// T = max(1, DEBASE_ADDED_CORRUPTION 2), u the share needed (FUN_1403ed920, cap 1), base the yearly corruption without
		// the root-out and offset = full cost x base / (u x 1) (what holds the corruption against its yearly gain):
		// nothing with 2x < the number of loans, or unless u x (-1) + base < 0.001; x <= T/4: 0; T/4 < x < T/2: offset x
		// (x - T/4) / (T/4); T/2 <= x <= T: offset; x > T: offset + (full - offset) x (x - T) / (max(10, T + 1) - T), full
		// beyond; at most CORRUPTION_BUDGET_FRACTION (0.25) x monthly income. The post's minimum (0.2 x the maximum above T)
		// and the allocation between posts are not ported: Mercator spends the maximum. The share used is then only what the
		// corruption needs (preview_root_out_share). 1445 save: 116 countries spent 24.6 ducats, the 38 near 2.0 corruption
		// (debased) only enough to slow its gain; the save's spending at near-zero corruption is not explained by this post.
		if(const unsigned id = unsigned(&c - catalog.countries.data()); !preview_human(catalog, id, catalog.player)) {
			const double income = c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold +
				(id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0);
			const double full = catalog.defines.get("NCountry.CORRUPTION_COST", 0.05) * preview_autonomy_adjusted_development(catalog, id);
			c.root_out_slider = 0;
			if(full > 0) {
				const double r = preview_root_out_yearly(catalog);
				const double base = preview_country_modifier(c, "yearly_corruption") - c.root_out_applied * r;
				const double needed = r < 0 ? std::clamp(std::ceil(std::max(0.0, (12.0 * c.corruption + base) / -r) * 100.0 - 1e-9) / 100.0, 0.0, 1.0) : 0.0;
				const double reduction = r * needed; // local_164
				const double T = std::max(1.0, catalog.defines.get("NEconomy.DEBASE_ADDED_CORRUPTION", 2.0));
				double most = 0;
				if(2.0 * c.corruption >= double(c.military.loans.size()) && reduction < 0 && reduction + base < .001) {
					const double offset = std::max(0.0, full * base / -reduction); // uVar16
					const double x = c.corruption;
					if(x <= T / 4) most = 0;
					else if(x < T / 2) most = (x - T / 4) / (T / 4) * offset;
					else if(x <= T) most = offset;
					else { const double top = std::max(10.0, T + 1); most = x < top ? offset + (full - offset) * (x - T) / (top - T) : full; }
				}
				most = std::min(most, catalog.defines.get("NAI.CORRUPTION_BUDGET_FRACTION", 0.25) * income);
				c.root_out_slider = std::clamp(most / full, 0.0, 1.0);
			}
		}
		if(const double u = preview_root_out_share(catalog, c); u != c.root_out_applied) {
			for(auto const& [key, value] : catalog.root_out_modifiers) c.start_modifiers[key] += value * (u - c.root_out_applied);
			c.root_out_applied = u;
		}
		{ const double cost = preview_root_out_cost(catalog, unsigned(&c - catalog.countries.data())); c.military.treasury -= cost; c.military.expense_book[27] += cost;
		}
		c.corruption = std::clamp(c.corruption + preview_country_modifier(c, "yearly_corruption") / 12.0, 0.0, 100.0);
		const double share = c.corruption / 100.0, delta = share - c.corruption_applied;
		if(delta == 0) continue;
		for(auto const& [key, value] : catalog.corruption_modifiers) c.start_modifiers[key] += value * delta;
		c.corruption_applied = share;
	}
}
// The devastation static's terms that Mercator applies, scaled by devastation / 100.
inline std::vector<std::pair<std::string, double>> preview_devastation_terms(preview_catalog const& catalog) {
	std::vector<std::pair<std::string, double>> terms;
	for(auto const& [key, value] : catalog.devastation_modifiers)
		if(key == "trade_goods_size_modifier"sv || key == "local_manpower_modifier"sv || key == "local_development_cost"sv) terms.emplace_back(key, value);
	return terms;
}
// Brings a province's applied devastation terms up to its devastation now.
inline void preview_devastation_apply(preview_catalog& catalog, uint16_t p, std::vector<std::pair<std::string, double>> const& terms) {
	if(p >= catalog.province_devastation.size()) return;
	if(catalog.devastation_applied.size() <= p) catalog.devastation_applied.resize(size_t(p) + 1, 0.0);
	const double share = catalog.province_devastation[p] / 100.0, delta = share - catalog.devastation_applied[p];
	if(delta == 0 || terms.empty()) return;
	preview_apply_province_modifiers(catalog, p, terms, delta);
	catalog.devastation_applied[p] = share;
}
inline void preview_devastation_month(preview_catalog& catalog) {
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	catalog.province_devastation.resize(provinces, 0.0);
	catalog.devastation_applied.resize(provinces, 0.0);
	const auto terms = preview_devastation_terms(catalog);
	for(size_t p = 1; p < provinces; ++p) {
		auto& d = catalog.province_devastation[p];
		d = std::clamp(d + preview_devastation_change(catalog, uint16_t(p)), 0.0, 100.0);
		preview_devastation_apply(catalog, uint16_t(p), terms);
	}
}
// Prosperity, monthly per state (eu4.exe states.cpp, the state update FUN_140abbf00). Kept x1000 there, 0..100 here.
// - It can grow (FUN_140abc470) when the owner's stability is at least 1 (NO_PROSP_NO_POSSTABI) and, per province of the
//   state, a check run through FUN_140ac4ed0 holds: taken to be "no devastation" (PROSPEROUS_HOW: "if stability is
//   positive and there is no devastation in the state"; the callback is not read).
// - Then a d20 (rand % 20) below the ruler's ADM + DIP + MIL adds PROSPERITY_INCREASE_SIZE (1) + the state's provinces'
//   local_prosperity_growth (modifier 0x1b3) + the owner's global_prosperity_growth (0x1b2) (FUN_140abbed0, clamped).
// - Otherwise, when a province of the state has devastation or stability is negative (FUN_140abc610), it changes by
//   PROSPERITY_MONTHLY_DECLINE (-2). With stability in 0..1 and no devastation it holds.
// - Crossing 100 refreshes the state's provinces' modifiers: at 100 they carry the prosperity static modifier.
// It runs with Mandate of Heaven (FUN_140abbf00 opens on 0x14233ff2c, the flag the state view's prosperity gauge also
// needs); without it states keep no prosperity.
// The state's provinces are the owner's in the area (the state's owner check at +0x1c). Mercator drops the prosperity of
// areas that stop being states; EU4's behaviour there is not read.
inline void preview_prosperity_month(preview_catalog& catalog, std::mt19937& dice) {
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	catalog.prosperity_applied.resize(provinces, 0);
	if(std::ranges::find(catalog.active_dlcs, "Mandate of Heaven") == catalog.active_dlcs.end()) return;
	catalog.province_devastation.resize(provinces, 0.0);
	std::map<std::string, std::vector<uint16_t>> members; // ordered, so the dice are drawn in a fixed order
	for(size_t p = 1; p < provinces; ++p) {
		const unsigned owner = catalog.owners[p];
		auto const& area = catalog.province_profiles[p].area_key;
		if(!owner || area.empty()) continue;
		auto key = area + "|" + std::to_string(owner);
		if(catalog.states.contains(key)) members[std::move(key)].push_back(uint16_t(p));
	}
	std::erase_if(catalog.state_prosperity, [&](auto const& s) { return !members.contains(s.first); });
	const double decline = catalog.defines.get("NCountry.PROSPERITY_MONTHLY_DECLINE", -2.0), size = catalog.defines.get("NCountry.PROSPERITY_INCREASE_SIZE", 1.0);
	const auto local_growth = [&](uint16_t p) {
		double total = 0;
		for(auto const& m : catalog.province_profiles[p].event_modifiers)
			if(const auto found = catalog.named_modifiers.find(m.name); found != catalog.named_modifiers.end())
				for(auto const& [name, amount] : found->second) if(name == "local_prosperity_growth"sv) total += amount;
		return total;
	};
	std::vector<uint8_t> prosperous(provinces, 0);
	for(auto const& [key, list] : members) {
		const unsigned owner = catalog.owners[list.front()];
		auto const& k = catalog.countries[owner];
		const bool devastated = std::ranges::any_of(list, [&](uint16_t p) { return catalog.province_devastation[p] > 0.0; });
		double& prosperity = catalog.state_prosperity[key];
		if(k.stability >= 1.0 && !devastated) {
			const int skills = k.ruler.empty() ? 0 : k.ruler_skills[0] + k.ruler_skills[1] + k.ruler_skills[2];
			if(int(std::uniform_int_distribution<int>(0, INT_MAX)(dice) % 20) < skills) {
				double gain = size + preview_country_modifier(k, "global_prosperity_growth");
				for(const auto p : list) gain += local_growth(p);
				prosperity = std::clamp(prosperity + gain, 0.0, 100.0);
			}
		} else if(devastated || k.stability < 0.0) {
			prosperity = std::clamp(prosperity + decline, 0.0, 100.0);
		}
		if(prosperity >= 100.0) for(const auto p : list) prosperous[p] = 1;
	}
	for(size_t p = 1; p < provinces; ++p)
		if(prosperous[p] != catalog.prosperity_applied[p]) {
			preview_apply_province_modifiers(catalog, uint16_t(p), catalog.prosperity_modifiers, prosperous[p] ? 1.0 : -1.0);
			catalog.prosperity_applied[p] = prosperous[p];
		}
}
inline unsigned preview_prosperous_states(preview_catalog const& catalog, unsigned country) {
	const auto suffix = "|" + std::to_string(country);
	unsigned count = 0;
	for(auto const& [key, value] : catalog.state_prosperity)
		if(value >= 100.0 && key.ends_with(suffix)) ++count;
	return count;
}
// Looting, monthly (the province update FUN_1409f35c0 runs FUN_1409f7a80):
// - Looters (FUN_1409f7f40): armies in the province of countries at war with its owner, not fighting and not moving.
//   Each loots (FUN_1401a38f0) its regiments' strength x INF_LOOT 0.1 / CAV_LOOT 0.3 / ART_LOOT 0.05 ducats x (1 +
//   loot_amount). Together at most LOOTED_MAX (5) a month, and at most the loot left: the province's remaining share x
//   its development x LOOTED_SCALE (1) x (1 + the first looter's available_province_loot) (FUN_1409fcbe0).
// - Taking it (FUN_1409fce10): the share falls by loot / that total, devastation rises by LOOT_DEVASTATION_IMPACT (10)
//   x the same fraction, and the day is kept. Each looting country gets its part (by capacity) as income; the owner's
//   ledger records the loss (FUN_140338b30, 0x22), not taken from its treasury here.
// - Recovery: LOOTED_DAYS (730) after the last looting, the share grows LOOTED_RECOVERY (0.1) a month up to 1.
inline double preview_loot_capacity(preview_catalog const& catalog, preview_army const& army) {
	double loot = 0;
	const double cav = catalog.defines.get("NMilitary.CAV_LOOT", 0.3), art = catalog.defines.get("NMilitary.ART_LOOT", 0.05), inf = catalog.defines.get("NMilitary.INF_LOOT", 0.1);
	for(auto const& unit : army.units) {
		auto const& kind = catalog.unit_types[unit.type].kind;
		loot += unit.strength * (kind == "cavalry"sv ? cav : kind == "artillery"sv ? art : kind == "infantry"sv ? inf : 0.0);
	}
	return army.owner < catalog.countries.size() ? loot * (1.0 + preview_country_modifier(catalog.countries[army.owner], "loot_amount")) : loot;
}
inline double preview_loot_available(preview_catalog const& catalog, uint16_t p, unsigned looter) {
	auto const& d = catalog.province_profiles[p].development;
	double total = double(d[0] + d[1] + d[2]);
	if(looter && looter < catalog.countries.size()) total *= 1.0 + preview_country_modifier(catalog.countries[looter], "available_province_loot");
	return total;
}
inline void preview_loot_month(preview_catalog& catalog, int today) {
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	catalog.province_loot_left.resize(provinces, 1.0);
	catalog.province_last_looted.resize(provinces, INT_MIN);
	catalog.province_devastation.resize(provinces, 0.0);
	const auto at_war = [&](unsigned a, unsigned b) {
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			const auto in = [](std::vector<unsigned> const& side, unsigned x) { return std::ranges::find(side, x) != side.end(); };
			return (in(w.attackers, a) && in(w.defenders, b)) || (in(w.attackers, b) && in(w.defenders, a));
		});
	};
	for(size_t p = 1; p < provinces; ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || catalog.province_profiles[p].kind != preview_province_kind::land) continue;
		std::vector<std::pair<unsigned, double>> looters;
		double total = 0;
		for(auto const& army : catalog.armies) {
			if(army.navy || army.location != p || army.owner == owner || army.state != preview_army::activity::idle || !at_war(army.owner, owner)) continue;
			const double capacity = preview_loot_capacity(catalog, army);
			if(capacity <= 0) continue;
			auto found = std::ranges::find_if(looters, [&](auto const& l) { return l.first == army.owner; });
			if(found == looters.end()) looters.push_back({army.owner, capacity}); else found->second += capacity;
			total += capacity;
		}
		auto& left = catalog.province_loot_left[p];
		if(total > 0) {
			const double available = preview_loot_available(catalog, uint16_t(p), looters.front().first);
			double loot = std::min(total, 5.0);
			if(left * available < loot) { loot = left * available; left = 0; }
			else if(available > 0) left -= loot / available;
			if(available > 0) catalog.province_devastation[p] = std::clamp(catalog.province_devastation[p] + 10.0 * loot / available, 0.0, 100.0);
			const bool fresh = catalog.province_last_looted[p] == INT_MIN || catalog.province_last_looted[p] + 730 <= today;
			catalog.province_last_looted[p] = today;
			for(auto const& [country, capacity] : looters) {
				auto& k = catalog.countries[country];
				const double share = loot * capacity / total;
				k.military.treasury += share;
				k.military.income_book[18] += share;
				// A steppe horde (FUN_1407ac920 is taken to be that) gains NOMAD_LOOT_TRADITION (0.01) army tradition from a
				// province looted afresh (LOOTED_DAYS since the last looting), and HORDE_UNITY_PER_LOOT (0.25) horde unity a
				// ducat, x5 when the country takes part in no war (as FUN_1409f7a80 reads the war table; inferred).
				if(std::ranges::find(k.reform_keys, std::string("steppe_horde")) != k.reform_keys.end()) {
					if(fresh) k.military.army_tradition = std::min(100.0, k.military.army_tradition + catalog.defines.get("NMilitary.NOMAD_LOOT_TRADITION", 0.01));
					const bool in_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
						return std::ranges::find(w.attackers, country) != w.attackers.end() || std::ranges::find(w.defenders, country) != w.defenders.end(); });
					k.horde_unity = std::clamp(k.horde_unity + catalog.defines.get("NCountry.HORDE_UNITY_PER_LOOT", 0.25) * share * (in_war ? 1.0 : 5.0), 0.0, 100.0);
				}
			}
		}
		if(left < 1.0 && catalog.province_last_looted[p] != INT_MIN && today >= catalog.province_last_looted[p] + catalog.defines.get_int("NMilitary.LOOTED_DAYS", 730)) left = std::min(1.0, left + catalog.defines.get("NMilitary.LOOTED_RECOVERY", 0.1));
	}
}
// Trade company investments (common/tradecompany_investments). Who can invest (FUN_140b40520 -> FUN_140b3fb60 ->
// FUN_140b40210): Dharma (0x14233ff98); the investor has a province of its trade company in the area; it holds neither
// this investment nor one this one upgrades into (`upgrades_to`, walked upwards) in the area; `allow` holds, with the
// first province of the area the investor owns as scope (FUN_140b3f460); and the treasury covers the cost. The cost
// (FUN_140b3f580): the investment's cost, less the cost of the investor's investment of the same category in the area
// (an upgrade), times 1 + trade_company_investment_cost (modifier 0x154).
inline uint16_t preview_investment_scope(preview_catalog const& catalog, unsigned country, std::string const& area) {
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size()))
		if(catalog.owners[p] == country && catalog.province_profiles[p].area_key == area) return uint16_t(p);
	return 0;
}
inline bool preview_has_company_province_in_area(preview_catalog const& catalog, unsigned country, std::string const& area) {
	for(size_t p = 1; p < catalog.in_trade_company.size() && p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.in_trade_company[p] && catalog.owners[p] == country && catalog.province_profiles[p].area_key == area) return true;
	return false;
}
inline preview_catalog::trade_investment const* preview_held_investment(preview_catalog const& catalog, unsigned country, std::string const& area, std::string_view key) {
	for(auto const& made : catalog.investments_made)
		if(made.country == country && made.area == area && catalog.trade_investments[made.def].key == key) return &made;
	return nullptr;
}
inline double preview_investment_cost(preview_catalog const& catalog, unsigned country, std::string const& area, size_t def) {
	auto const& investment = catalog.trade_investments[def];
	double cost = investment.cost;
	for(auto const& made : catalog.investments_made)
		if(made.country == country && made.area == area && catalog.trade_investments[made.def].category == investment.category) {
			cost -= catalog.trade_investments[made.def].cost;
			break;
		}
	return cost * (1.0 + preview_country_modifier(catalog.countries[country], "trade_company_investment_cost"));
}
inline bool preview_can_invest(preview_catalog const& catalog, unsigned country, std::string const& area, size_t def, int year) {
	if(country == 0 || country >= catalog.countries.size() || def >= catalog.trade_investments.size()) return false;
	if(std::ranges::find(catalog.active_dlcs, std::string("Dharma")) == catalog.active_dlcs.end()) return false;
	if(!preview_has_company_province_in_area(catalog, country, area)) return false;
	// This investment, or one it upgrades into, already held in the area.
	std::string key = catalog.trade_investments[def].key;
	for(size_t guard = 0; !key.empty() && guard < catalog.trade_investments.size(); ++guard) {
		if(preview_held_investment(catalog, country, area, key)) return false;
		const auto next = std::ranges::find_if(catalog.trade_investments, [&](auto const& d) { return d.key == key; });
		key = next == catalog.trade_investments.end() ? std::string{} : next->upgrades_to;
	}
	auto const& investment = catalog.trade_investments[def];
	if(investment.allow) {
		const preview_trigger_scope scope{&catalog, country, year, preview_investment_scope(catalog, country, area), country};
		if(preview_eval_trigger(*catalog.event_documents[investment.document], investment.allow, scope) != true) return false;
	}
	return catalog.countries[country].military.treasury >= preview_investment_cost(catalog, country, area, def);
}
// The region of an area: the trade company region of its provinces.
inline std::string preview_area_company_region(preview_catalog const& catalog, std::string const& area) {
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.trade_company_region.size(); ++p)
		if(catalog.province_profiles[p].area_key == area && !catalog.trade_company_region[p].empty()) return catalog.trade_company_region[p];
	return {};
}
// The investments' province terms (the confirmation text, CONFIRM_TRADE_COMPANY_INVESTMENT_DESC): area_modifier on every
// province of the area, company_province_area_modifier on the investor's trade company provinces in the area,
// company_region_modifier on every province of the trade company region. Recomputed after each change and monthly
// (company membership changes). owner_company_region_modifier (trade_steering in the region) is not modelled.
inline void preview_update_investment_modifiers(preview_catalog& catalog) {
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	catalog.investment_province_applied.resize(provinces);
	std::vector<std::string> regions;
	for(auto const& made : catalog.investments_made) regions.push_back(preview_area_company_region(catalog, made.area));
	for(size_t p = 1; p < provinces; ++p) {
		std::vector<std::pair<std::string, double>> terms;
		auto const& area = catalog.province_profiles[p].area_key;
		const bool company = p < catalog.in_trade_company.size() && catalog.in_trade_company[p];
		const std::string region = p < catalog.trade_company_region.size() ? catalog.trade_company_region[p] : std::string{};
		for(size_t i = 0; i < catalog.investments_made.size(); ++i) {
			auto const& made = catalog.investments_made[i];
			auto const& def = catalog.trade_investments[made.def];
			if(area == made.area) {
				terms.insert(terms.end(), def.area.begin(), def.area.end());
				if(company && catalog.owners[p] == made.country) terms.insert(terms.end(), def.company_area.begin(), def.company_area.end());
			}
			if(!region.empty() && region == regions[i]) terms.insert(terms.end(), def.company_region.begin(), def.company_region.end());
		}
		auto& applied = catalog.investment_province_applied[p];
		if(terms == applied) continue;
		if(!applied.empty()) preview_apply_province_modifiers(catalog, uint16_t(p), applied, -1.0);
		if(!terms.empty()) preview_apply_province_modifiers(catalog, uint16_t(p), terms, 1.0);
		applied = std::move(terms);
	}
}
// Making an investment: the treasury pays the cost, the investor's investment of the same category in the area (the
// tier this one upgrades) is replaced, and the owner modifier is added as a permanent country modifier.
inline bool preview_make_investment(preview_catalog& catalog, unsigned country, std::string const& area, size_t def, int year, preview_day today) {
	if(!preview_can_invest(catalog, country, area, def, year)) return false;
	{ const double cost = preview_investment_cost(catalog, country, area, def); catalog.countries[country].military.treasury -= cost; catalog.countries[country].military.expense_book[31] += cost; }
	auto const& category = catalog.trade_investments[def].category;
	for(auto it = catalog.investments_made.begin(); it != catalog.investments_made.end(); ++it)
		if(it->country == country && it->area == area && catalog.trade_investments[it->def].category == category) {
			preview_remove_country_modifier(catalog, country, "trade_investment_" + catalog.trade_investments[it->def].key);
			catalog.investments_made.erase(it);
			break;
		}
	catalog.investments_made.push_back({area, country, uint16_t(def)});
	preview_add_country_modifier(catalog, country, "trade_investment_" + catalog.trade_investments[def].key, today, -1);
	preview_update_investment_modifiers(catalog);
	return true;
}
// Trade company standing, monthly (FUN_140b3be80, per trade company region): the region's power is the trade power
// of all its provinces, and each country's company there the power of its provinces in the company. A company with at
// least TRADE_COMPANY_STRONG_LIMIT (0.51) of the region is strong (byte +0x41; only set with Wealth of Nations,
// 0x14233ff50); each company entry holds the static modifier trade_company_strong (merchants +1), applied here to its
// owner per strong company (inferred from the entry's copy of the modifier, +0x48).
// The trade company bonus (FUN_14095e190 with FUN_140b60340): a province gets trade_company_bonus
// (trade_goods_size_modifier +1.0) times the sum, over the trade companies in its trade node, of the company's share
// of the node's power times its owner's trade_company_efficiency, the value of the last institution in file order the
// owner has embraced (common/institutions: feudalism 0.2 ... global_trade 1.0). Approximations: a company sits in the
// node of its provinces, and the node's power is the trade power of all provinces in the node.
inline void preview_trade_companies_month(preview_catalog& catalog) {
	const size_t provinces = catalog.owners.size(), countries = catalog.countries.size();
	const bool wealth = std::ranges::find(catalog.active_dlcs, std::string("Wealth of Nations")) != catalog.active_dlcs.end();
	std::unordered_map<std::string, double> region_power;
	std::map<std::pair<std::string, unsigned>, double> company_power;
	std::map<std::pair<std::string, unsigned>, uint16_t> company_node;
	std::vector<double> node_power(catalog.trade_outgoing.size(), 0.0);
	for(size_t p = 1; p < provinces && p < catalog.province_profiles.size(); ++p) {
		const double power = preview_province_trade_power(catalog, uint16_t(p));
		const auto node = catalog.province_profiles[p].trade_node_index;
		if(node && node < node_power.size()) node_power[node] += power;
		if(p >= catalog.trade_company_region.size() || catalog.trade_company_region[p].empty()) continue;
		region_power[catalog.trade_company_region[p]] += power;
		if(p < catalog.in_trade_company.size() && catalog.in_trade_company[p] && catalog.owners[p] && catalog.owners[p] < countries) {
			const auto key = std::make_pair(catalog.trade_company_region[p], unsigned(catalog.owners[p]));
			company_power[key] += power;
			company_node.try_emplace(key, node);
		}
	}
	double strong_merchants = 0;
	for(auto const& [key, value] : catalog.trade_company_strong_modifiers) if(key == "merchants"sv) strong_merchants += value;
	double bonus_goods = 0;
	for(auto const& [key, value] : catalog.trade_company_bonus_modifiers) if(key == "trade_goods_size_modifier"sv) bonus_goods += value;
	std::vector<double> strong(countries, 0.0);
	catalog.strong_trade_companies.assign(countries, 0);
	std::vector<double> node_bonus(node_power.size(), 0.0);
	for(auto const& [key, power] : company_power) {
		const double region = region_power[key.first];
		if(wealth && region > 0 && power / region >= catalog.trade_company_strong_limit) {
			strong[key.second] += strong_merchants;
			++catalog.strong_trade_companies[key.second];
		}
		const auto node = company_node[key];
		if(!node || node >= node_power.size() || node_power[node] <= 0) continue;
		double efficiency = 0;
		auto const& embraced = catalog.countries[key.second].institutions;
		for(size_t k = 0; k < catalog.institution_keys.size() && k < catalog.institutions.size(); ++k)
			if(std::ranges::find(embraced, catalog.institution_keys[k]) != embraced.end()) efficiency = catalog.institutions[k].trade_company_efficiency;
		node_bonus[node] += power / node_power[node] * efficiency;
	}
	catalog.trade_company_strong_applied.resize(countries, 0.0);
	for(size_t c = 1; c < countries; ++c) {
		catalog.countries[c].merchants += strong[c] - catalog.trade_company_strong_applied[c];
		catalog.trade_company_strong_applied[c] = strong[c];
	}
	catalog.trade_company_bonus_applied.resize(provinces, 0.0);
	for(size_t p = 1; p < provinces && p < catalog.province_profiles.size() && p < catalog.province_local_goods.size(); ++p) {
		const auto node = catalog.province_profiles[p].trade_node_index;
		const double bonus = node && node < node_bonus.size() ? bonus_goods * node_bonus[node] : 0.0;
		catalog.province_local_goods[p] += bonus - catalog.trade_company_bonus_applied[p];
		catalog.trade_company_bonus_applied[p] = bonus;
	}
	if(!catalog.investments_made.empty()) preview_update_investment_modifiers(catalog);
}
// Naval blockades (FUN_140a1c550, per sea zone): every stationary fleet in a sea zone that is hostile to a port's
// controller (at war with it), with ships, has blockade power: its ships' `blockade` (common/units) x (1 +
// blockade_efficiency + 0.1 per admiral siege pip) (FUN_140911d00). The ports opening on the
// zone take that power in turn: each needs its development x DEVELOPMENT_FOR_BLOCKADE_COST (0.5) (FUN_140a1ce10), and
// one that gets all of it is blockaded (province flag 0x40 at +0x958). A port here is a coastal province next to the
// zone (EU4 gives each one port zone, +0x550; a province next to two zones counts for both, an approximation).
inline void preview_update_blockades(preview_catalog& catalog) {
	catalog.province_blockaded.assign(catalog.owners.size(), false);
	for(size_t sea = 1; sea < catalog.neighbors.size() && sea < catalog.water_province.size(); ++sea) {
		if(!catalog.water_province[sea]) continue;
		std::vector<std::pair<unsigned, double>> fleets;
		for(auto const& fleet : catalog.armies)
			if(fleet.navy && fleet.location == sea && fleet.state == preview_army::activity::idle && !fleet.units.empty() && fleet.owner < catalog.countries.size()) {
				double power = 0;
				for(auto const& ship : fleet.units)
					if(ship.type < catalog.unit_types.size()) power += catalog.unit_types[ship.type].blockade;
				// ADMIRAL_BLOCKADE_BONUS_PER_SIEGE_PIP (0.1) for each of the admiral's siege pips (FUN_140911d00).
				power *= 1.0 + preview_country_modifier(catalog.countries[fleet.owner], "blockade_efficiency") + catalog.defines.get("NMilitary.ADMIRAL_BLOCKADE_BONUS_PER_SIEGE_PIP", 0.1) * std::max(0, fleet.general_pips[3]);
				if(power > 0) fleets.emplace_back(fleet.owner, power);
			}
		if(fleets.empty()) continue;
		// The ports in the game's order (FUN_140a33570 with FUN_140a1c2e0): those with a real controller first, then those
		// with a field at +0x388 set (not identified, not used here), then by development, smallest first.
		std::vector<uint16_t> ports;
		for(const auto p : catalog.neighbors[sea])
			if(p < catalog.owners.size() && p < catalog.province_profiles.size() && catalog.owners[p] && catalog.province_profiles[p].coastal &&
					(p >= catalog.port_sea.size() || !catalog.port_sea[p] || catalog.port_sea[p] == sea)) ports.push_back(p);
		const auto development = [&](uint16_t p) { auto const& d = catalog.province_profiles[p].development; return d[0] + d[1] + d[2]; };
		std::ranges::stable_sort(ports, [&](uint16_t x, uint16_t y) { return development(x) < development(y); });
		for(const auto p : ports) {
			const unsigned controller = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : catalog.owners[p];
			auto const& d = catalog.province_profiles[p].development;
			double need = double(d[0] + d[1] + d[2]) * 0.5;
			for(auto& [owner, power] : fleets) {
				if(power <= 0 || !preview_at_war_with(catalog, owner, controller)) continue;
				const double used = std::min(power, need);
				power -= used;
				need -= used;
				if(need <= 0) break;
			}
			if(need <= 0) catalog.province_blockaded[p] = true;
		}
	}
}
// War exhaustion each month (FUN_1402f36c0): it changes by the country's war_exhaustion modifier, within 0 and
// MAX_WAR_EXHAUSTION (20). The modifier holds the static modifier `peace` (-0.1) for a country not at war (the slot is
// +0x5a0; where it is attached is not traced, the name is taken at its word) besides ideas and other sources. A country
// some of whose provinces an enemy holds is marked: occupation (total_occupation) adds war exhaustion in a way not traced.
// Monthly autonomy change: the owner's global_autonomy (government rank 2 -0.025, rank 3 -0.05, reforms, ideas ...) plus
// the static `peace` (-0.1) when not at war, kept within 0..100. Between the 1444.11.13 and 1445.1.20 saves autonomy fell
// by 0.3 in duchies, 0.375 in kingdoms and 0.45 in Ming: three months of -0.1, -0.125, -0.15. Not here: provinces'
// local_autonomy modifiers and minimum autonomy (territories, colonies, corruption). Manpower and sailors, computed with
// (1 - autonomy), are rescaled as add_local_autonomy does; tax and production follow in the next economy aggregation.
// The sound EU4 plays when the player's state changes, or "" for none. EU4's gamestate +0x7484 gates them; it is set in
// the in-game view.
// - stabilityup / stabilitydown when the player's stability rises or falls (FUN_140337d20).
// - declarewar when the player declares a war, declarewar_onus when a war is declared on the player. These come from the
//   declaration (FUN_140501290) and cover only the declarer and its target, not allies called in.
// - revolt when a rebel faction of the player's rises (the uprising FUN_140a85650 tells the player; the REVOLT message
//   has no message log to go to yet).
// - peace_accepted when a peace is made (FUN_140598ed0). It plays when the peace's party at param_1[3] is the player.
//   Which party that field holds is not traced, so Mercator plays it whenever the player leaves a war.
// EU4 skips each sound while it still plays (FUN_1405c3070); one sound a call here, the first of the list above that
// applies in the order war, revolt, peace, stability. `memory` holds the previous call's state; a new player only resets it.
struct preview_state_sound_memory {
	unsigned player = 0;
	double stability = 0;
	uint32_t uprisings = 0; // the player's risen rebel factions
	std::vector<std::wstring> wars; // names of the wars the player is in
};
inline std::string preview_state_sound(preview_catalog const& catalog, unsigned player, preview_state_sound_memory& memory) {
	std::vector<std::wstring> wars;
	std::string sound;
	if(player && player < catalog.countries.size()) {
		const bool known = player == memory.player;
		for(auto const& war : catalog.wars) {
			const bool attacker = std::ranges::find(war.attackers, player) != war.attackers.end();
			if(!attacker && std::ranges::find(war.defenders, player) == war.defenders.end()) continue;
			wars.push_back(war.name);
			if(!known || !sound.empty() || std::ranges::find(memory.wars, war.name) != memory.wars.end()) continue;
			if(!war.attackers.empty() && war.attackers.front() == player) sound = "declarewar";
			else if(!war.defenders.empty() && war.defenders.front() == player) sound = "declarewar_onus";
		}
		const double stability = catalog.countries[player].stability;
		const uint32_t uprisings = player < catalog.uprisings.size() ? catalog.uprisings[player] : 0u;
		if(known && sound.empty() && uprisings > memory.uprisings) sound = "revolt";
		memory.uprisings = uprisings;
		if(known && sound.empty()) {
			if(std::ranges::any_of(memory.wars, [&](auto const& name) { return std::ranges::find(wars, name) == wars.end(); })) sound = "peace_accepted";
			else if(stability > memory.stability) sound = "stabilityup";
			else if(stability < memory.stability) sound = "stabilitydown";
		}
		memory.stability = stability;
	}
	memory.player = player;
	memory.wars = std::move(wars);
	return sound;
}
// One common/great_projects entry into its definition (eu4.exe's parser FUN_1407d3bd0 for the tiers): every field is
// read from the file, so a mod's projects and changed vanilla ones load as vanilla's.
inline void preview_read_great_project(mercator::eu4::script::Document const& document, uint32_t top, preview_catalog::great_project_def& def) {
	// A script value's base, as its reader FUN_1408be8c0 stores it: `factor = N` as is; `days = N`, `months = N` as
	// 30 days, `years = N` as 365 days. Its `modifier = { factor triggers }` entries (FUN_1407d6a50 / FUN_1407d7430
	// scale the base by each whose triggers hold) are not read: vanilla has none.
	const auto base_of = [&](uint32_t block, std::string_view field) {
		for(auto c = document.nodes[block].first_child; c; c = document.nodes[c].next_sibling)
			if(!document.nodes[c].block && document.nodes[c].key == field) return std::atof(document.nodes[c].value.c_str());
		return 0.0;
	};
	const auto days_of = [&](uint32_t block) { return base_of(block, "days") + 30.0 * base_of(block, "months") + 365.0 * base_of(block, "years"); };
	for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
		auto const& n = document.nodes[f];
		if(!n.block) {
			if(n.key == "type") def.type = n.value;
			else if(n.key == "build_cost") def.build_cost = std::atof(n.value.c_str());
			else if(n.key == "starting_tier") def.starting_tier = std::clamp(std::atoi(n.value.c_str()), 0, 3);
			continue;
		}
		if(n.key == "can_use_modifiers_trigger") def.can_use = f;
		else if(n.key == "can_upgrade_trigger") def.can_upgrade = f;
		else if(n.key == "keep_trigger") def.keep = f;
		else if(n.key == "build_trigger") def.build_trigger = f;
		else if(n.key == "on_built") def.on_built = f;
		else if(n.key == "on_destroyed") def.on_destroyed = f;
		else if(n.key == "time") def.build_days = days_of(f);
		else if(n.key.size() == 6 && n.key.starts_with("tier_") && n.key[5] >= '0' && n.key[5] <= '3') {
			const size_t t = size_t(n.key[5] - '0');
			for(auto part = n.first_child; part; part = document.nodes[part].next_sibling) {
				if(!document.nodes[part].block) continue;
				auto const& k = document.nodes[part].key;
				if(k == "province_modifiers") def.province_modifiers[t] = preview_modifiers_of(document, part);
				else if(k == "area_modifier") def.area_modifiers[t] = preview_modifiers_of(document, part);
				else if(k == "region_modifier") def.region_modifiers[t] = preview_modifiers_of(document, part);
				else if(k == "country_modifiers") def.country_modifiers[t] = preview_modifiers_of(document, part);
				else if(k == "upgrade_time") def.upgrade_days[t] = days_of(part);
				else if(k == "cost_to_upgrade") def.upgrade_cost[t] = base_of(part, "factor");
				else if(k == "on_upgraded") def.on_upgraded[t] = part;
				else if(k == "conditional_modifier") {
					preview_catalog::great_project_conditional c;
					for(auto q = document.nodes[part].first_child; q; q = document.nodes[q].next_sibling) {
						if(!document.nodes[q].block) continue;
						if(document.nodes[q].key == "trigger") c.trigger = q;
						else if(document.nodes[q].key == "modifier") c.modifiers = preview_modifiers_of(document, q);
					}
					if(!c.modifiers.empty()) def.conditional_modifiers[t].push_back(std::move(c));
				}
			}
		}
	}
}
// Great projects' modifiers (common/great_projects tier_N), as eu4.exe gathers them. FUN_1407d0b40 builds a project's
// sets from its current tier; FUN_14095dff0, each province's pass, takes them from every project whose active check
// holds (Mercator: can_use_modifiers_trigger in the project's province, the Forbidden City's owner = { has_reform =
// celestial_empire }):
//  - province_modifiers: the project's own province;
//  - area_modifier: every province of the project's area with the project province's owner (province +0x468);
//  - region_modifier: likewise every province of its region with that owner;
//  - country_modifiers, and each conditional_modifier whose trigger holds (province scope, as in vanilla's owner = { }
//    tests): the owner.
// Changes go through the applied lists (profile / country monument_applied), so only differences are added or taken away.
inline void preview_great_project_modifiers(preview_catalog& catalog, int year) {
	if(catalog.great_project_defs.empty()) return;
	using terms = std::vector<std::pair<std::string, double>>;
	std::vector<terms> wanted(catalog.countries.size());
	std::unordered_map<uint16_t, terms> local;
	const auto add = [](terms& into, terms const& more) {
		for(auto const& [key, value] : more) {
			const auto at = std::ranges::find(into, key, &std::pair<std::string, double>::first);
			if(at != into.end()) at->second += value; else into.emplace_back(key, value);
		}
	};
	// The change from one applied list to another: the new terms minus the old.
	const auto diff = [](terms const& now, terms const& before) {
		terms change = now;
		for(auto const& [key, value] : before) {
			const auto at = std::ranges::find(change, key, &std::pair<std::string, double>::first);
			if(at != change.end()) at->second -= value; else change.emplace_back(key, -value);
		}
		return change;
	};
	const auto holds = [&](uint32_t document, uint32_t trigger, unsigned owner, uint16_t p) {
		return !trigger || (document < catalog.event_documents.size() &&
			preview_eval_trigger(*catalog.event_documents[document], trigger, {&catalog, owner, year, p}) == true);
	};
	// Area and region spreads, gathered first so the provinces are walked once: (area or region id, owner) -> terms.
	struct spread { uint32_t place = 0; unsigned owner = 0; bool region = false; terms const* modifiers = nullptr; };
	std::vector<spread> spreads;
	const size_t provinces = std::min(catalog.province_profiles.size(), catalog.owners.size());
	for(size_t p = 1; p < provinces; ++p) {
		auto const& profile = catalog.province_profiles[p];
		if(profile.great_projects.empty()) continue;
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= catalog.countries.size() || !catalog.countries[owner].owned) continue;
		for(auto const& [key, tier] : profile.great_projects) {
			const auto def = catalog.great_project_defs.find(key);
			if(def == catalog.great_project_defs.end() || tier < 0 || tier > 3) continue;
			auto const& d = def->second;
			const auto t = size_t(tier);
			if(!holds(d.document, d.can_use, owner, uint16_t(p))) continue;
			add(local[uint16_t(p)], d.province_modifiers[t]);
			add(wanted[owner], d.country_modifiers[t]);
			for(auto const& c : d.conditional_modifiers[t])
				if(holds(d.document, c.trigger, owner, uint16_t(p))) add(wanted[owner], c.modifiers);
			if(!d.area_modifiers[t].empty() && profile.area) spreads.push_back({profile.area, owner, false, &d.area_modifiers[t]});
			if(!d.region_modifiers[t].empty() && profile.region) spreads.push_back({profile.region, owner, true, &d.region_modifiers[t]});
		}
	}
	if(!spreads.empty())
		for(size_t q = 1; q < provinces; ++q) {
			auto const& profile = catalog.province_profiles[q];
			for(auto const& s : spreads)
				if(catalog.owners[q] == s.owner && (s.region ? profile.region : profile.area) == s.place) add(local[uint16_t(q)], *s.modifiers);
		}
	for(size_t p = 1; p < provinces; ++p) {
		auto& profile = catalog.province_profiles[p];
		const auto found = local.find(uint16_t(p));
		if(found == local.end() && profile.monument_applied.empty()) continue;
		terms now = found != local.end() ? std::move(found->second) : terms{};
		if(now != profile.monument_applied) {
			preview_apply_province_modifiers(catalog, uint16_t(p), diff(now, profile.monument_applied), 1.0);
			profile.monument_applied = std::move(now);
		}
	}
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(wanted[id] == c.monument_applied) continue;
		for(auto const& [key, value] : diff(wanted[id], c.monument_applied)) c.start_modifiers[key] += value;
		c.monument_applied = std::move(wanted[id]);
	}
}
// The Mandate's yearly change, a twelfth each month (Mandate of Heaven, the Emperor of China), from the NDiplomacy defines'
// own descriptions (eu4.exe's update is not traced):
// - CELESTIAL_EMPIRE_MANDATE_PER_STABILITY (0.4) for each point of positive stability;
// - _PER_HUNDRED_TRIBUTARY_DEV (0.15) for each hundred development of the emperor's tributaries;
// - _PER_HUNDRED_DEVASTATION (-12) for each hundred of the emperor's development, scaled by its devastation;
// - _PER_5_LOANS (-0.6) for every 5 loans;
// - the imperial_mandate modifier, whole each month: EU4's monthly tooltip lists the Forbidden City's 0.03 as +0.03
//   (Harbor #587), beside tributaries' +0.11 (corruption -1 a point, eunuch and church privileges likewise).
// - _PER_STATE_WITH_PROSPERITY (0.04) for each prosperous state.
// Not here: _PER_HUNDRED_NONTRIBUTARY_DEV (0 in vanilla, the
// neighbours not identified). Ming at the start: 907 tributary development (+0.113 a month) and the Forbidden City
// (+0.03) give EU4's +0.14 a month (80 -> 80.14 -> 80.28; Harbor #565, #587).
inline void preview_celestial_month(preview_catalog& catalog) {
	const unsigned emperor = catalog.celestial_emperor;
	if(!emperor || emperor >= catalog.countries.size() || !catalog.countries[emperor].owned) return;
	if(std::ranges::find(catalog.active_dlcs, "Mandate of Heaven") == catalog.active_dlcs.end()) return;
	auto const& e = catalog.countries[emperor];
	auto const& d = catalog.defines;
	double tributary_dev = 0;
	for(auto const& k : catalog.countries)
		if(k.owned && k.overlord == emperor && k.subject_type == "tributary_state"sv) tributary_dev += double(k.total_development);
	double devastated = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, emperor, catalog.province_profiles.size(), catalog.province_devastation.size()))
		if(catalog.owners[p] == emperor) {
			auto const& dev = catalog.province_profiles[p].development;
			devastated += double(dev[0] + dev[1] + dev[2]) * catalog.province_devastation[p] / 100.0;
		}
	const double yearly = d.get("NDiplomacy.CELESTIAL_EMPIRE_MANDATE_PER_STABILITY", 0.4) * std::max(0.0, e.stability) +
		d.get("NDiplomacy.CELESTIAL_EMPIRE_MANDATE_PER_HUNDRED_TRIBUTARY_DEV", 0.15) * tributary_dev / 100.0 +
		d.get("NDiplomacy.CELESTIAL_EMPIRE_MANDATE_PER_HUNDRED_DEVASTATION", -12.0) * devastated / 100.0 +
		d.get("NDiplomacy.CELESTIAL_EMPIRE_MANDATE_PER_5_LOANS", -0.6) * double(e.military.loans.size() / 5) +
		d.get("NDiplomacy.CELESTIAL_EMPIRE_MANDATE_PER_STATE_WITH_PROSPERITY", 0.04) * double(preview_prosperous_states(catalog, emperor));
	catalog.celestial_mandate = std::clamp(catalog.celestial_mandate + yearly / 12.0 + preview_country_modifier(e, "imperial_mandate"), 0.0, 100.0);
}
inline void preview_autonomy_month(preview_catalog& catalog) {
	std::vector<double> change(catalog.countries.size(), 0.0);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto const& k = catalog.countries[id];
		if(!k.owned) continue;
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end();
		});
		change[id] = preview_country_modifier(k, "global_autonomy") + (at_war ? 0.0 : catalog.peace_global_autonomy);
	}
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner >= change.size() || change[owner] == 0) continue;
		auto& profile = catalog.province_profiles[p];
		const double before = profile.local_autonomy;
		profile.local_autonomy = std::clamp(before + change[owner], 0.0, 100.0);
		if(catalog.countries[owner].capital != p && before < 100.0 && profile.local_autonomy != before) {
			const double ratio = (100.0 - profile.local_autonomy) / (100.0 - before);
			if(p < catalog.province_manpower.size()) catalog.province_manpower[p] *= ratio;
			if(p < catalog.province_sailors.size()) catalog.province_sailors[p] *= ratio;
		}
	}
}
inline void preview_war_exhaustion_month(preview_catalog& catalog) {
	const double peace = catalog.peace_war_exhaustion;
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned) continue;
		const bool at_war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, id) != w.attackers.end() || std::ranges::find(w.defenders, id) != w.defenders.end();
		});
		double change = preview_country_modifier(k, "war_exhaustion") + (at_war ? 0.0 : peace);
		// Call for peace (FUN_1402f36c0 with FUN_1403c5200): while at war, for each of the country's wars whose start
		// (no earlier than the game's start) lies more than TRUCE_YEARS (5) x 12 calendar months back and whose war score
		// for the country's side (leader against leader, FUN_140d91d70) is at least 2/3 of MAX_WARSCORE (100), the month
		// adds one to the count; otherwise the count goes back to 0 (unconditional surrender's +3 a month is not modelled).
		// The static modifier call_for_peace (war_exhaustion +0.005) applies scaled by the count (FUN_140936480).
		{
			const auto month_index = [&](int day) {
				static constexpr int lengths[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
				const int absolute = catalog.start_days + day;
				int year = absolute / 365, d = absolute % 365, m = 0;
				while(m < 11 && d >= lengths[m]) d -= lengths[m++];
				return year * 12 + m;
			};
			const int now = month_index(int(catalog.today));
			bool due = false;
			for(auto const& w : catalog.wars) {
				const bool attacking = std::ranges::find(w.attackers, id) != w.attackers.end();
				if(!attacking && std::ranges::find(w.defenders, id) == w.defenders.end()) continue;
				if(w.attackers.empty() || w.defenders.empty()) continue;
				if(now - 5 * 12 - month_index(int(std::min(w.start, catalog.today))) <= 0) continue;
				if(preview_war_score(catalog, w, attacking) * 1000.0 >= double(100000 * 2 / 3)) due = true;
			}
			k.call_for_peace = at_war && due ? k.call_for_peace + 1 : 0;
			change += catalog.call_for_peace_war_exhaustion * k.call_for_peace;
		}
		// Occupation (static modifier total_occupation, applied by FUN_140934590 while at war, the country flag +0x289b
		// read as at war): its war_exhaustion (+0.005) x the occupied percent (FUN_14036ed30): of the owned provinces on
		// the capital's continent, the share of their war score cost (FUN_140a19330) held by another country.
		if(at_war && k.capital && k.capital < catalog.province_profiles.size()) {
			const auto continent = catalog.province_profiles[k.capital].continent;
			double all = 0, held = 0;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
				if(catalog.owners[p] != id || catalog.province_profiles[p].continent != continent) continue;
				const double cost = preview_province_war_cost(catalog, uint16_t(p));
				all += cost;
				if(p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != id) held += cost;
			}
			if(all > 0) change += catalog.total_occupation_war_exhaustion * 100.0 * held / all;
		}
		// Blockades (static modifier total_blockaded, FUN_140932ea0 while at war): its war_exhaustion (+0.1) x the
		// blockaded share of the owned provinces' development x (1 - autonomy). A province counts when it is blockaded
		// (a province flag; naval blockades are not modelled) or held by another country and has the field +0x550 (read
		// as a port: coastal here; inferred).
		if(at_war) {
			double all = 0, cut = 0;
			for(const size_t p : preview_provinces_of(catalog.owners, id, catalog.province_profiles.size())) {
				auto const& profile = catalog.province_profiles[p];
				const double weight = double(profile.development[0] + profile.development[1] + profile.development[2]) *
					(1.0 - preview_effective_autonomy(catalog, p) / 100.0);
				all += weight;
				if((p < catalog.province_blockaded.size() && catalog.province_blockaded[p]) ||
						(profile.coastal && p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != id)) cut += weight;
			}
			if(all > 0) change += catalog.total_blockaded_war_exhaustion * cut / all;
		}
		k.war_exhaustion = std::clamp(k.war_exhaustion + change, 0.0, 20.0);
		// The static modifier `war_exhaustion` scaled by the value (global_unrest +1 per point ...; the scaling by the
		// value is taken from the modifier's purpose, its attachment is not traced). Applied as the change since last month.
		if(const double delta = k.war_exhaustion - k.war_exhaustion_applied; delta != 0) {
			for(auto const& [key, value] : catalog.war_exhaustion_modifiers) k.start_modifiers[key] += value * delta;
			k.war_exhaustion_applied = k.war_exhaustion;
		}
	}
}
// Monthly government reform progress (FUN_14040b430):
// - base: GOVERNMENT_REFORM_YEARLY_BASE_PROGRESS (10) / 12 x 100 / (100 + the average local autonomy of the owned
//   provinces, a plain average: FUN_14074a260 sums and divides by the province count);
// - times (1 + reform_progress_growth), plus monthly_reform_progress, all times (1 + monthly_reform_progress_modifier).
// The province building parts (reform_progress_growth_building, monthly_reform_progress_building: native buildings
// only in vanilla) are not counted.
inline double preview_reform_progress_month(preview_catalog const& catalog, unsigned id) {
	auto const& k = catalog.countries[id];
	double autonomy = 0;
	size_t count = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, id, catalog.province_profiles.size()))
		if(catalog.owners[p] == id) { autonomy += catalog.province_profiles[p].local_autonomy; ++count; }
	if(count) autonomy /= double(count);
	const double base = 10.0 / 12.0 * 100.0 / (100.0 + autonomy);
	return (base * (1.0 + preview_country_modifier(k, "reform_progress_growth")) + preview_country_modifier(k, "monthly_reform_progress")) *
		(1.0 + preview_country_modifier(k, "monthly_reform_progress_modifier"));
}
// The static modifier `republican_tradition` scaled by republican tradition / 100 (global_unrest -2,
// reform_progress_growth +1 ... at 100). The scaling is inferred: the France 1445 save's existing republics, all at 100
// tradition, gain twice the reform progress of other countries. Applied as the change since it was last applied.
inline void preview_apply_republican_tradition(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		const double delta = (k.republican_tradition - k.republican_tradition_applied) / 100.0;
		if(delta == 0) continue;
		for(auto const& [key, value] : catalog.republican_tradition_modifiers) k.start_modifiers[key] += preview_fixed_term(value, k.republican_tradition / 100.0) - preview_fixed_term(value, k.republican_tradition_applied / 100.0);
		k.republican_tradition_applied = k.republican_tradition;
	}
}
// The static modifiers prestige x prestige / 100 (its file comment: "+15/-15 total bonus from prestige"; the scaling
// is inferred from it) and num_of_marriages x the royal marriages (inferred from the name), applied as the change since
// they were last applied.
inline void preview_apply_prestige_and_marriages(preview_catalog& catalog) {
	for(auto& k : catalog.countries) {
		if(const double share = k.prestige / 100.0; share != k.prestige_applied) {
			// Each scaled term is held in eu4.exe's fixed point (1000 = 1.0), truncated toward zero: the 1445 save's trade
			// power factor (val / max_pow) has 0.15 x 4.9 / 100 = 0.00735 as 0.007 (156 countries at prestige 4.90; -4.90
			// gives -0.007).
			const auto term = [](double value, double scale) { const double x = value * scale * 1000.0; return std::trunc(x + (x < 0 ? -1e-6 : 1e-6)) / 1000.0; };
			for(auto const& [key, value] : catalog.prestige_static_modifiers) k.start_modifiers[key] += term(value, share) - term(value, k.prestige_applied);
			k.prestige_applied = share;
		}
		if(const double count = double(k.royal_marriages.size()); count != k.marriages_applied) {
			for(auto const& [key, value] : catalog.marriages_static_modifiers) k.start_modifiers[key] += value * (count - k.marriages_applied);
			k.marriages_applied = count;
		}
	}
}
// Legitimacy and horde unity each month (the monthly country update FUN_1402f36c0, after prestige):
//  - a government with horde unity (FUN_1407ac7f0; Mercator: the steppe_horde reform) gains the horde_unity modifier
//    (0x89) / 12 (FUN_140362ac0; EU4 keeps it in the legitimacy field +0x1090), within 0 and 100;
//  - otherwise a government with legitimacy (FUN_1407ac1a0; Mercator: a monarchy) takes its senior's legitimacy as a
//    personal union junior (FUN_1403d7b10), else gains the legitimacy modifier (0x88) / 12 (FUN_140362d50), within 0 and
//    100;
//  - any other government's legitimacy is set to 0 (FUN_140362c50).
// Republican tradition once a year (the yearly update FUN_1402f7e90): + the republican_tradition modifier (0x8a), within
// 0 and 100, for a republic (FUN_1407ac3e0 / FUN_1407ac230; Mercator: gov_republic) that is not a meritocracy or
// dictatorship (FUN_1407ac710 / the second FUN_1407ac3e0 test, read as such).
// The static modifiers scaled by a country value, applied as the change in scale since last applied. The file's
// comments give the scaling ("Multiplied by current Legitimacy - 50", "Multiplied by 50 - meritocracy ... 0.2 at 0");
// the divisor is inferred from EU4's values at the extremes (legitimacy 100: diplomatic reputation +1; army tradition
// 100: land morale +25%), not traced:
//  - legitimacy (a government with legitimacy), horde_unity (a horde), devotion (a theocracy), meritocracy (a
//    meritocracy): (value - 50) / 100;
//  - low_meritocracy: (50 - meritocracy) / 50 below 50 (0.2 yearly corruption at 0, as its comment says);
//  - army_tradition and navy_tradition: tradition / 100 (traced for army tradition: FUN_140933e90).
//  - maintained_forts (army_tradition +1, nobles_loyalty_modifier_forts +0.1; FUN_140933b90 / FUN_1403eca90): min(1,
//    FORT_PER_DEV_RATIO (50) x the sum over owned provinces with a fort, not mothballed, of min(1, fort level / the
//    country's highest fort level) / its total development). The highest level is taken from the country's own forts
//    (eu4.exe reads country +0x2020); Mercator does not mothball. The 1445 save's army tradition rises about 1 a year for
//    countries without other sources (Hungary 5 -> 5.29, Denmark 9 -> 9.23), where Mercator's only decayed.
inline void preview_apply_level_modifiers(preview_catalog& catalog) {
	std::vector<double> fort_sum(catalog.countries.size(), 0.0), development(catalog.countries.size(), 0.0), faithful(catalog.countries.size(), 0.0);
	std::vector<int> best_fort(catalog.countries.size(), 0);
	// The last religion asked about for each owner, and the answer: most of a country's provinces share one.
	std::vector<std::pair<std::string const*, bool>> asked(catalog.countries.size(), {nullptr, false});
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(!o || o >= catalog.countries.size()) continue;
		auto const& d = catalog.province_profiles[p].development;
		development[o] += double(d[0] + d[1] + d[2]);
		auto const& religion = catalog.province_profiles[p].religion_key;
		if(!asked[o].first || *asked[o].first != religion) asked[o] = {&religion, preview_counts_for_unity(catalog, catalog.countries[o], religion)};
		if(asked[o].second) faithful[o] += double(d[0] + d[1] + d[2]);
		if(p < catalog.fort_levels.size()) best_fort[o] = std::max(best_fort[o], int(catalog.fort_levels[p]));
	}
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.fort_levels.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(o && o < catalog.countries.size() && catalog.fort_levels[p] && best_fort[o] > 0 && !(p < catalog.fort_mothballed.size() && catalog.fort_mothballed[p]))
			fort_sum[o] += std::min(1.0, double(catalog.fort_levels[p]) / double(best_fort[o]));
	}
	const bool mandate_dlc = std::ranges::find(catalog.active_dlcs, "Mandate of Heaven") != catalog.active_dlcs.end();
	for(auto& k : catalog.countries) {
		if(!k.owned) continue;
		const size_t id = size_t(&k - catalog.countries.data());
		const bool horde = preview_uses_horde_unity(catalog, k);
		const auto scale = [&](std::string const& name) -> double {
			if(name == "legitimacy"sv) return !horde && (k.gov_monarchy || k.government_key == "tribal"sv) ? (k.legitimacy - 50.0) / 100.0 : 0.0;
			if(name == "horde_unity"sv) return horde ? (k.horde_unity - 50.0) / 100.0 : 0.0;
			if(name == "devotion"sv) return k.gov_religion ? (k.devotion - 50.0) / 100.0 : 0.0;
			if(name == "meritocracy"sv) return k.gov_meritocracy ? (k.meritocracy - 50.0) / 100.0 : 0.0;
			if(name == "low_meritocracy"sv) return k.gov_meritocracy && k.meritocracy < 50.0 ? (50.0 - k.meritocracy) / 50.0 : 0.0;
			if(name == "army_tradition"sv) return k.military.army_tradition / 100.0; // FUN_140933e90: field +0xe40 / 100
			if(name == "navy_tradition"sv) return k.navy_tradition / 100.0;
			// Piety (-1..1) scales positive_piety (legalism: global_tax_modifier +0.2 ...) above 0; 1445 save, Muslim tax within 2%
			// 60 of 92 (57 without). negative_piety (mysticism, piety_church_loyalty_modifier -0.1) is left out: the save's
			// mystic countries (QAR -0.65, MSY -0.9) hold clergy loyalty 30.5-30.7, as others do, where it gave 29.5.
			if(name == "positive_piety"sv) return std::max(0.0, k.piety);
			// inverse_religious_unity (global_unrest +3, yearly_corruption +0.1, stability_cost_modifier +1 ...) x (1 - religious
			// unity); unity = the share of development in the state religion + the religious_unity modifier, within 0 and 1.
			// The 1445 save's religious_unity: 610 of 651 countries match the share; Bengal, the Bahmanis and Delhi 0.5 (share 0
			// + the Indian sultanate's 0.5), the Ottomans 0.742 (0.512 + 0.25). Inferred from the saves; the engine code is not traced.
			if(name == "inverse_religious_unity"sv) return development[id] > 0 ? 1.0 - std::clamp(faithful[id] / development[id] + preview_country_modifier(k, "religious_unity"), 0.0, 1.0) : 0.0;
			if(name == "maintained_forts"sv) return development[id] > 0 ? std::min(1.0, 50.0 * fort_sum[id] / development[id]) : 0.0;
			// power_projection (prestige +0.5, legitimacy +0.5, global_trade_power +0.2 ... at 100): x the power projection / 100.
			if(name == "power_projection"sv) return preview_power_projection(k) / 100.0;
			// The Mandate (Mandate of Heaven, the Emperor of China): positive_mandate at full strength at 100 and none at the
			// threshold (CELESTIAL_EMPIRE_MODIFIER_THRESHOLD 50), negative_mandate at full strength at 0 (static modifier
			// comments: "100% strength at 100 mandate, 0% at 50 mandate"). Its global_manpower_modifier -0.5 is the cap drop
			// that EU4 shows when a save loses the celestial state (Harbor #560).
			if(name == "positive_mandate"sv || name == "negative_mandate"sv) {
				if(id != catalog.celestial_emperor || !mandate_dlc) return 0.0;
				const double threshold = catalog.defines.get("NDiplomacy.CELESTIAL_EMPIRE_MODIFIER_THRESHOLD", 50.0), m = catalog.celestial_mandate;
				if(name == "positive_mandate"sv) return m > threshold && threshold < 100.0 ? (m - threshold) / (100.0 - threshold) : 0.0;
				return m < threshold && threshold > 0.0 ? (threshold - m) / threshold : 0.0;
			}
			return 0.0;
		};
		for(auto const& [name, terms] : catalog.level_static_modifiers) {
			const double now = scale(name);
			double& applied = k.static_scale_applied[name];
			if(now == applied) continue;
			for(auto const& [key, value] : terms) k.start_modifiers[key] += preview_fixed_term(value, now) - preview_fixed_term(value, applied);
			applied = now;
		}
	}
}
// The legitimacy share of tolerance that unrest sees, refreshed at the year end from the current legitimacy (the same scale
// as the legitimacy static in preview_apply_level_modifiers).
inline void preview_refresh_tolerance_legitimacy(preview_catalog& catalog) {
	for(auto& k : catalog.countries) {
		if(!k.owned) continue;
		k.tolerance_legitimacy_scale = !preview_uses_horde_unity(catalog, k) && (k.gov_monarchy || k.government_key == "tribal"sv) ? (k.legitimacy - 50.0) / 100.0 : 0.0;
	}
}
// One month of army and navy tradition, in eu4.exe's fixed point (1000 = 1.0; FUN_1404103f0 through FUN_140357360 /
// FUN_140357390, set by FUN_1403571d0 / its navy twin):
//   decay = max(0, trunc(tradition x army_tradition_decay / 1000)); step = trunc((army_tradition - decay) x 1000 / 12000);
//   tradition = clamp(tradition + step, 0, 100000), each division truncating toward zero.
// Floating point drifted from the saves by up to 0.1 in three months; this gives Ulm 11 -> 10.775 and a start of 5 -> 4.900
// on 1445.2.2 exactly as saved. The modifier sums are read rounded to EU4's fixed point.
inline void preview_tradition_month(preview_country& k) {
	auto step = [](double& value, double gain, double decay_rate) {
		int64_t t = preview_fixed(value);
		const int64_t decay = std::max<int64_t>(0, t * preview_fixed(decay_rate) / 1000);
		t = std::clamp<int64_t>(t + (preview_fixed(gain) - decay) * 1000 / 12000, 0, 100000);
		value = double(t) / 1000.0;
	};
	step(k.military.army_tradition, preview_country_modifier(k, "army_tradition"), preview_country_modifier(k, "army_tradition_decay"));
	step(k.navy_tradition, preview_country_modifier(k, "navy_tradition"), preview_country_modifier(k, "navy_tradition_decay"));
}
// A native tribe's monthly development growth (eu4.exe FUN_140917610, from the monthly country update FUN_1402f36c0
// through FUN_140915a10; nativecountrydata.cpp). The development to grow is picked by two steps of the C runtime's
// generator (x 214013 + 2531011) seeded with the month of the year (gamestate +0x1dec, 0 = January: FUN_140758430) +
// the country's save index (Mercator's id - 1), taking ((r2 >> 16 & 0x7fff) x 0x8000 + (r1 >> 16 & 0x7fff)) % 3. It
// gains the tribal_development_growth modifier (0x1a8, at least 0), divided by that development once it is 1 or more
// (x 1000 / value), and FUN_140915e60 adds it.
inline void preview_tribe_growth_month(preview_catalog& catalog) {
	if(std::ranges::find(catalog.active_dlcs, std::string("Conquest of Paradise")) == catalog.active_dlcs.end()) return;
	static constexpr std::array<int, 12> month_days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	int day = (catalog.start_days + int(catalog.today)) % 365, month = 0;
	while(month < 11 && day >= month_days[size_t(month)]) day -= month_days[size_t(month++)];
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned || !k.gov_native) continue;
		uint32_t r1 = uint32_t(month + int(id) - 1) * 0x343fdu + 0x269ec3u;
		const uint32_t r2 = r1 * 0x343fdu + 0x269ec3u;
		const size_t pick = size_t((((r2 >> 16) & 0x7fffu) * 0x8000u + ((r1 >> 16) & 0x7fffu)) % 3u);
		int64_t gain = std::max<int64_t>(0, preview_fixed(preview_country_modifier(k, "tribal_development_growth")));
		if(k.tribe_development[pick] > 999) gain = gain * 1000 / k.tribe_development[pick];
		k.tribe_development[pick] += int32_t(gain);
	}
}
inline void preview_government_values_month(preview_catalog& catalog) {
	preview_tribe_growth_month(catalog);
	preview_apply_prestige_and_marriages(catalog);
	preview_apply_level_modifiers(catalog);
	// Papal influence, monthly for a Catholic country: (YEARLY_PAPAL_INFLUENCE_CATHOLIC (0.5) + YEARLY_PAPAL_INFLUENCE_PER_CARDINAL
	// (0.5) x its cardinals + the papal_influence modifier) / 12, within 0 and MAX_PAPAL_INFLUENCE (200). From the defines;
	// the monthly step is inferred.
	const auto cardinals_held = preview_cardinals_held(catalog);
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned || k.religion_key != "catholic"sv) continue;
		const double yearly = catalog.defines.get("NReligion.YEARLY_PAPAL_INFLUENCE_CATHOLIC", 0.5) + catalog.defines.get("NReligion.YEARLY_PAPAL_INFLUENCE_PER_CARDINAL", 0.5) * (id < cardinals_held.size() ? cardinals_held[id] : 0) + preview_country_modifier(k, "papal_influence");
		k.papal_influence = std::clamp(k.papal_influence + yearly / 12.0, 0.0, catalog.defines.get("NReligion.MAX_PAPAL_INFLUENCE", 200.0));
	}
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned || !k.government_attributes_known) continue;
		if(preview_uses_horde_unity(catalog, k))
			k.horde_unity = preview_fixed_month(k.horde_unity, preview_country_modifier(k, "horde_unity"), 100.0);
		else if(k.gov_monarchy || k.government_key == "tribal"sv) { // tribes use legitimacy as monarchies do (the 1444 save)
			if(k.overlord && k.subject_type == "personal_union"sv && k.overlord < catalog.countries.size() && catalog.countries[k.overlord].gov_monarchy)
				k.legitimacy = catalog.countries[k.overlord].legitimacy;
			else k.legitimacy = preview_fixed_month(k.legitimacy, preview_country_modifier(k, "legitimacy"), 100.0);
		} else k.legitimacy = 0;
		// MERCATOR_TRACE_TAG=TAG: the government values and the yearly legitimacy modifier each month, on stderr.
		static const char* const trace_tag = std::getenv("MERCATOR_TRACE_TAG");
		if(trace_tag && k.tag == trace_tag)
			std::fprintf(stderr, "trace %s day %d legitimacy %.3f (yearly %.3f) prestige %.2f stability %.0f mil %.0f ruler %s\n", k.tag.c_str(), int(catalog.today),
				k.legitimacy, preview_country_modifier(k, "legitimacy"), k.prestige, k.stability, k.military.power[2], simple_fs::native_to_utf8(k.ruler).c_str());
		// Devotion (FUN_1407ac600; Mercator: a theocracy, the reform flag religion) and meritocracy (FUN_1407ac710;
		// has_meritocracy): + the devotion (0x87) / meritocracy (0x128) modifier / 12 (FUN_140362e30 / FUN_14032a3c0),
		// within 0 and 100; set to 0 for other governments (FUN_140362e00 / FUN_14032a390).
		k.devotion = k.gov_religion ? preview_fixed_month(k.devotion, preview_country_modifier(k, "devotion"), 100.0) : 0.0;
		k.meritocracy = k.gov_meritocracy ? preview_fixed_month(k.meritocracy, preview_country_modifier(k, "meritocracy"), 100.0) : 0.0;
		// Army professionalism (the same update, FUN_140405840): + yearly_army_professionalism (0x132) / 12, within 0 and
		// MAX_ARMY_PROFESSIONALISM (1).
		// Army and navy tradition (FUN_1404103f0 through FUN_140357360 / FUN_140357390): + (the army_tradition /
		// navy_tradition modifier - max(0, tradition x army_tradition_decay / navy_tradition_decay)) / 12, within 0 and 100
		// (SetArmyTradition FUN_1403571d0).
		preview_tradition_month(k);
		k.army_professionalism = std::clamp(k.army_professionalism + preview_country_modifier(k, "yearly_army_professionalism") / 12.0, 0.0, 1.0);
	}
}
inline void preview_republican_tradition_year(preview_catalog& catalog) {
	for(auto& k : catalog.countries)
		if(k.owned && k.gov_republic && !k.gov_meritocracy && !k.gov_dictatorship)
			k.republican_tradition = std::clamp(k.republican_tradition + preview_country_modifier(k, "republican_tradition"), 0.0, 100.0);
	preview_apply_republican_tradition(catalog);
}
// Governing capacity (Leviathan): FUN_1403f2e10 is the capacity, the technologies' governing_capacity plus the
// governing_capacity modifier, times (1 + governing_capacity_modifier, at least 0).
inline double preview_governing_capacity(preview_country const& k) {
	return preview_country_modifier(k, "governing_capacity") * std::max(0.0, 1.0 + preview_country_modifier(k, "governing_capacity_modifier"));
}
// The capacity used (FUN_1403f2e10's +0xe2c, set by FUN_1403f31d0): over the country's states, each owned province's
// cost (FUN_140a2e6f0): its development x (1 + governing_cost + state_governing_cost, or territories_governing_cost for a
// territory, + the province's local_governing_cost) + local_governing_cost_increase, at least 0. The preview treats every
// owned area as a state (as institutions do); the capital's state gets in_capital_state (local_governing_cost -1).
// Trade companies and the state_governing_cost_increase of an area are not modelled.
// only_area: one area's part (the state view's governing_capacity_value, FUN_14088d5c0); only_province: one province's
// cost (the province view's capacity_value, FUN_140a2e6a0).
inline double preview_governing_used(preview_catalog const& catalog, unsigned id, std::string const* only_area = nullptr, size_t only_province = 0) {
	auto const& k = catalog.countries[id];
	// A merchant republic (a reform with is_merchant_republic = yes) has merchant_republic_mechanics_modifier
	// (state_governing_cost +0.25; inferred from the names, and from Venice's 139.75 in the France 1445 save).
	const bool merchant = std::ranges::any_of(k.reform_keys, [&](std::string const& r) {
		const auto found = catalog.reform_data_by_key.find(r);
		return found != catalog.reform_data_by_key.end() && (std::ranges::find(found->second.attributes, std::string("is_merchant_republic")) != found->second.attributes.end() ||
			std::ranges::find(found->second.attributes, std::string("can_form_trade_league")) != found->second.attributes.end());
	});
	const double state_part = 1.0 + preview_country_modifier(k, "governing_cost") + preview_country_modifier(k, "state_governing_cost") +
		(merchant ? catalog.merchant_republic_state_cost : 0.0);
	// A territory (an area taken after the start: catalog.states) has territories_governing_cost instead, and the static
	// modifier territory_core / territory_non_core (local_governing_cost -0.75 each).
	const double territory_part = 1.0 + preview_country_modifier(k, "governing_cost") + preview_country_modifier(k, "territories_governing_cost");
	const uint32_t capital_area = k.capital && k.capital < catalog.province_profiles.size() ? catalog.province_profiles[k.capital].area : 0u;
	double used = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, id, catalog.province_profiles.size())) {
		auto const& profile = catalog.province_profiles[p];
		if(only_area && profile.area_key != *only_area) continue;
		if(only_province && p != only_province) continue;
		const double development = double(profile.development[0] + profile.development[1] + profile.development[2]);
		double local = p < catalog.province_governing_local.size() ? catalog.province_governing_local[p] : 0.0;
		const bool state = catalog.states.contains(profile.area_key + "|" + std::to_string(id));
		if(state && capital_area && profile.area == capital_area) local += catalog.in_capital_state_governing;
		if(!state) local += catalog.territory_governing;
		const double country_part = state ? state_part : territory_part;
		const double increase = p < catalog.province_governing_increase.size() ? catalog.province_governing_increase[p] : 0.0;
		// The multiplier is at least 0.01: every capital state in the France 1445 save costs 1% of its development
		// (England's 286.52 = 338 - 0.99 x its capital state's 52); inferred, the code clamps at 0.
		used += std::max(0.0, development * std::max(0.01, country_part + local) + increase);
	}
	return used;
}
// Over capacity (FUN_1403f33f0): used / capacity - 1 when above, the share of over_governing_capacity_modifier applied
// (stability cost +100%, administrative efficiency -50% ... at 100% over). Applied monthly as the change since last time.
inline void preview_apply_governing_capacity(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& k = catalog.countries[id];
		if(!k.owned) continue;
		const double capacity = preview_governing_capacity(k), used = preview_governing_used(catalog, id);
		const double over = capacity > 0 && used > capacity ? used / capacity - 1.0 : 0.0;
		const double delta = over - k.over_capacity_applied;
		if(delta == 0) continue;
		for(auto const& [key, value] : catalog.over_governing_capacity_modifiers) k.start_modifiers[key] += value * delta;
		k.over_capacity_applied = over;
	}
}
// Every country starts at 0 (the 1444 save has no progress). The France 1445.2.2 save, three monthly ticks later,
// agrees with the formula: 983 countries at 2.496-2.499 (3 x 0.833), 100 at 1.5 (67% autonomy), 21 at 1.875 (33%).
// Its 26 countries at 4.998 are free cities and city republics: the `republican_tradition` static modifier
// (reform_progress_growth +1 at full republican tradition) is not modelled.
inline void preview_start_reform_progress(preview_catalog& catalog) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) catalog.countries[id].reform_progress = 0;
	preview_apply_republican_tradition(catalog);
}
inline void preview_reform_progress_monthly(preview_catalog& catalog) {
	preview_apply_republican_tradition(catalog);
	preview_apply_governing_capacity(catalog);
	for(unsigned id = 1; id < catalog.countries.size(); ++id)
		if(catalog.countries[id].owned) catalog.countries[id].reform_progress += preview_reform_progress_month(catalog, id);
}
// Personal deities at the start: every country without one whose religion has deities gets one. Inferred from the 1444
// save (each of the 71 hindu countries on the map has a deity, no history sets one; the engine code is not traced):
// the deities whose `potential` holds are drawn by their `ai_will_do` weight (factor x each holding modifier's factor).
// Forming a royal marriage (defines FORM_MARRIAGE_HIGHER_PRESTIGE -2, FORM_MARRIAGE_HIGHER_LEGITIMACY -3): each side
// loses 2 legitimacy if its prestige is above the other's and 3 if its legitimacy is, both read before the change. The
// 1445 save: of the 413 countries in no new royal marriage 404 hold their legitimacy; the losses of the others are sums
// of 2 and 3. Mercator's AI does not propose marriages (the foreign minister is not ported); comparison runs replay
// the save's (MERCATOR_ROLLS_FILE "marriage A B date") through this rule.
inline void preview_form_royal_marriage(preview_catalog& catalog, unsigned a, unsigned b) {
	if(!a || !b || a == b || a >= catalog.countries.size() || b >= catalog.countries.size()) return;
	auto& x = catalog.countries[a];
	auto& y = catalog.countries[b];
	if(!x.owned || !y.owned || std::ranges::find(x.royal_marriages, b) != x.royal_marriages.end()) return;
	const double px = x.prestige, py = y.prestige, lx = x.legitimacy, ly = y.legitimacy;
	// The values are fixed-point thousandths in EU4: compare above floating-point noise.
	constexpr double eps = 1e-6;
	if(px > py + eps) x.legitimacy -= 2.0;
	if(lx > ly + eps) x.legitimacy -= 3.0;
	if(py > px + eps) y.legitimacy -= 2.0;
	if(ly > lx + eps) y.legitimacy -= 3.0;
	x.legitimacy = std::max(0.0, x.legitimacy);
	y.legitimacy = std::max(0.0, y.legitimacy);
	x.royal_marriages.push_back(b);
	y.royal_marriages.push_back(a);
}
inline void preview_start_deities(preview_catalog& catalog, int year, std::mt19937& dice) {
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned || !c.personal_deity.empty()) continue;
		std::vector<std::pair<std::string const*, double>> weights;
		double total = 0;
		for(auto const& def : catalog.deity_defs) {
			auto const& doc = *catalog.event_documents[def.document];
			const preview_trigger_scope scope{&catalog, id, year, 0, 0, 0};
			bool potential = false;
			double weight = 1;
			for(auto part = doc.nodes[def.node].first_child; part; part = doc.nodes[part].next_sibling) {
				auto const& p = doc.nodes[part];
				if(p.block && p.key == "potential"sv) potential = preview_eval_trigger(doc, part, scope) == true;
				if(p.block && p.key == "ai_will_do"sv)
					for(auto f = p.first_child; f; f = doc.nodes[f].next_sibling) {
						auto const& fn = doc.nodes[f];
						if(!fn.block && fn.key == "factor"sv) weight *= std::atof(fn.value.c_str());
						else if(fn.block && fn.key == "modifier"sv) {
							double factor = 1;
							for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
								if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
							if(preview_eval_trigger(doc, f, scope) == true) weight *= factor;
						}
					}
			}
			if(potential && weight > 0) { weights.emplace_back(&def.key, weight); total += weight; }
		}
		if(weights.empty()) continue;
		double roll = std::uniform_real_distribution<double>(0, total)(dice);
		std::string const* chosen = weights.back().first;
		for(auto const& [key, w] : weights) { if(roll < w) { chosen = key; break; } roll -= w; }
		// Comparison runs: the save's deity (MERCATOR_ROLLS_FILE "deity TAG key"), after the roll so the dice stay in step.
		if(const auto rolled = catalog.rolled_deities.find(id); rolled != catalog.rolled_deities.end())
			for(auto const& [key, w] : weights) if(*key == rolled->second) chosen = key;
		if(const auto found = catalog.deity_modifiers.find(*chosen); found != catalog.deity_modifiers.end())
			for(auto const& [name, v] : found->second) c.start_modifiers[name] += v;
		c.personal_deity = *chosen;
	}
}
// The AI's option (eu4.exe FUN_1406f0180, called by TriggerEvent FUN_1406f4f40 for a country no human plays):
// - an option counts when its `trigger` holds (an undecided one does not);
// - its weight (FUN_1408becc0) is ai_chance's factor x each `modifier`'s factor whose conditions hold, capped at 300000.
//   An option without ai_chance weighs 1 (its default is not traced);
// - in thousandths, T = total / 100, and each counted option takes (weight x 1000 / T) / 1000 whole percent, in order;
//   the first option whose running sum reaches rand % 100 is chosen. When none is (no weight, or the truncated
//   percentages fall short), the first option (index 0).
inline size_t preview_ai_event_option(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, uint16_t province,
		unsigned from, int year, std::mt19937& dice) {
	if(const auto rolled = catalog.rolled_event_options.find({country, e.id}); rolled != catalog.rolled_event_options.end()) return rolled->second;
	auto const& doc = *catalog.event_documents[e.document];
	const preview_trigger_scope scope{&catalog, country, year, province, 0, from};
	std::vector<std::pair<size_t, long long>> options;
	size_t index = 0;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
		if(!doc.nodes[field].block || doc.nodes[field].key != "option"sv) continue;
		const size_t k = index++;
		bool valid = true;
		double weight = 1;
		for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
			auto const& p = doc.nodes[part];
			if(p.block && p.key == "trigger"sv && preview_eval_trigger(doc, part, scope) != true) valid = false;
			if(p.block && p.key == "ai_chance"sv) {
				weight = 1;
				for(auto f = p.first_child; f; f = doc.nodes[f].next_sibling) {
					auto const& fn = doc.nodes[f];
					if(!fn.block && fn.key == "factor"sv) weight = std::atof(fn.value.c_str());
					else if(fn.block && fn.key == "modifier"sv) {
						double factor = 1;
						for(auto m = fn.first_child; m; m = doc.nodes[m].next_sibling)
							if(doc.nodes[m].key == "factor"sv) factor = std::atof(doc.nodes[m].value.c_str());
						if(preview_eval_trigger(doc, f, scope) == true) weight *= factor;
					}
				}
			}
		}
		if(valid) options.emplace_back(k, std::llround(std::clamp(weight, -300000.0, 300000.0) * 1000.0));
	}
	long long total = 0;
	for(auto const& [k, w] : options) total += w;
	if(total <= 0) return 0;
	const long long t = total * 1000 / 100000;
	const int roll = int(dice() >> 1) % 100;
	long long sum = 0;
	for(auto const& [k, w] : options) {
		const long long share = t == 0 ? -1 : w * 1000 / t;
		sum += share / 1000;
		if(roll <= sum) return k;
	}
	return 0;
}
// The AI's events that are due run now, each as TriggerEvent does for an AI country: the immediate block, then the
// chosen option and `after` (preview_apply_event_option). Events the options fire join the queue and run in turn the same
// day when due.
inline void preview_run_ai_events(preview_catalog& catalog, int year, std::mt19937& dice) {
	// A day that runs more than 1000 AI events is a chain that keeps refiring: name its events on stderr (20 days at most).
	static int reported_days = 0;
	std::map<std::string, size_t> ran;
	for(size_t guard = 0; guard < 100000; ++guard) {
		const auto due = std::ranges::find_if(catalog.ai_events, [&](auto const& p) { return p.day <= catalog.today; });
		if(due == catalog.ai_events.end()) break;
		const auto event = *due;
		catalog.ai_events.erase(due);
		if(guard >= 1000 && reported_days < 20) ++ran[event.id + " " + std::to_string(event.country)];
		if(event.country >= catalog.countries.size() || (!catalog.countries[event.country].owned && !preview_special_startup_tag(catalog.countries[event.country].tag))) continue;
		const auto* e = preview_find_event(catalog, event.id);
		if(!e) continue;
		// A fire_only_once event that has fired meanwhile is dropped (FUN_1402ee280 at 0x1402ef15f: +0xa5f set and
		// FUN_14074b2d0 true skips it).
		if(e->once && std::ranges::find(catalog.fired_once, e->id) != catalog.fired_once.end()) continue;
		// A queued event happens only while its trigger holds (country.cpp "Queued event": FUN_1402ee280 calls TriggerEvent
		// only when FUN_1406ee2c0, the game-rule checks and then the event's trigger FUN_140b98200(event + 0x40), holds).
		// flavor_dan.1 refires itself between the owners of provinces 13 and 4141 until both are drowned: without this the
		// chain ran 100000 times a day from 1630. Undecided triggers still run.
		if(e->trigger && e->document < catalog.event_documents.size()) {
			const preview_trigger_scope scope{&catalog, event.country, year, 0, event.country, event.from};
			if(preview_eval_trigger(*catalog.event_documents[e->document], e->trigger, scope) == false) continue;
		}
		catalog.ai_events_unhandled += preview_apply_event_option(catalog, event.country, *e, 0, catalog.today, year, event.from, event.province,
			[&] { return preview_ai_event_option(catalog, *e, event.country, event.province, event.from, year, dice); });
		++catalog.ai_events_run;
	}
	size_t looped = 0;
	for(auto const& [k, n] : ran) looped += n;
	if(looped > 1000) {
		++reported_days;
		std::fprintf(stderr, "ai events: day %u ran %zu more than 1000 (queue %zu):", unsigned(catalog.today), looped, catalog.ai_events.size());
		std::vector<std::pair<size_t, std::string>> top;
		for(auto const& [k, n] : ran) top.push_back({n, k});
		std::ranges::sort(top, std::greater{});
		for(size_t i = 0; i < top.size() && i < 6; ++i) std::fprintf(stderr, " %s x%zu", top[i].second.c_str(), top[i].first);
		std::fprintf(stderr, "\n");
	}
}
// The tag an event's trigger requires at its top level (`tag = X` directly in the trigger block), empty when none.
inline std::string const& preview_event_required_tag(preview_catalog& catalog, size_t index) {
	if(catalog.event_required_tags.size() != catalog.country_events.size()) {
		catalog.event_required_tags.assign(catalog.country_events.size(), std::string{});
		for(size_t k = 0; k < catalog.country_events.size(); ++k) {
			auto const& e = catalog.country_events[k];
			if(!e.trigger) continue;
			auto const& doc = *catalog.event_documents[e.document];
			for(auto part = doc.nodes[e.trigger].first_child; part; part = doc.nodes[part].next_sibling)
				if(!doc.nodes[part].block && doc.nodes[part].key == "tag"sv) { catalog.event_required_tags[k] = doc.nodes[part].value; break; }
		}
	}
	return catalog.event_required_tags[index];
}
// The lowest months a random event's mean_time_to_happen can come to: its months x every modifier factor below 1 (all
// holding), at least 1. Cached per event.
inline double preview_event_min_months(preview_catalog& catalog, size_t index) {
	if(catalog.event_min_months.size() != catalog.country_events.size()) {
		catalog.event_min_months.assign(catalog.country_events.size(), 1.0);
		for(size_t k = 0; k < catalog.country_events.size(); ++k) {
			auto const& e = catalog.country_events[k];
			auto const& doc = *catalog.event_documents[e.document];
			double months = e.mtth_months;
			for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
				if(!doc.nodes[field].block || doc.nodes[field].key != "mean_time_to_happen"sv) continue;
				for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
					if(!doc.nodes[part].block || doc.nodes[part].key != "modifier"sv) continue;
					for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
						if(doc.nodes[f].key == "factor"sv) if(const double factor = std::atof(doc.nodes[f].value.c_str()); factor < 1.0) months *= std::max(0.0, factor);
				}
			}
			catalog.event_min_months[k] = std::max(1.0, months);
		}
	}
	return catalog.event_min_months[index];
}
// The months a random event takes on average for a country: mean_time_to_happen's months x each `modifier { factor }`
// whose trigger holds (undecided ones are ignored).
inline double preview_event_mtth(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, int year) {
	auto const& doc = *catalog.event_documents[e.document];
	double months = e.mtth_months;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
		if(!doc.nodes[field].block || doc.nodes[field].key != "mean_time_to_happen"sv) continue;
		for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
			if(!doc.nodes[part].block || doc.nodes[part].key != "modifier"sv) continue;
			double factor = 1;
			for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
				if(doc.nodes[f].key == "factor"sv) factor = std::atof(doc.nodes[f].value.c_str());
			if(preview_eval_trigger(doc, part, {&catalog, country, year}) == true) months *= factor;
		}
	}
	return months;
}
// Monthly: each random country event (mean_time_to_happen, not is_triggered_only) whose trigger holds for the country
// fires with chance 1 / its months (EU4's MTTH is the mean wait); fire_only_once events fire once. The fired ids go to
// the pending queue. Only the player's country rolls: other countries' options are chosen by the AI (not simulated).
template<class Random>
inline void preview_roll_events(preview_catalog& catalog, unsigned country, int year, Random& random) {
	std::uniform_real_distribution<double> roll(0.0, 1.0);
	for(size_t index = 0; index < catalog.country_events.size(); ++index) {
		auto const& e = catalog.country_events[index];
		if(e.triggered_only || e.mtth_months <= 0 || !e.trigger || e.province) continue; // province events: preview_roll_province_events
		// Rolled first: the roll fires the event when it is under 1 / its months, which are at least preview_event_min_months,
		// so a roll at or above that chance skips the tag, fired-once and trigger tests (the odds are unchanged).
		const double dice = roll(random);
		if(dice >= 1.0 / preview_event_min_months(catalog, index)) continue;
		if(auto const& tag = preview_event_required_tag(catalog, index); !tag.empty() && tag != catalog.countries[country].tag) continue;
		if(e.once && preview_event_spent(catalog, e.id)) continue;
		auto const& doc = *catalog.event_documents[e.document];
		if(preview_eval_trigger(doc, e.trigger, {&catalog, country, year}) != true) continue;
		const double months = std::max(1.0, preview_event_mtth(catalog, e, country, year));
		if(dice >= 1.0 / months) continue;
		preview_queue_event(catalog, country, e.id, 0, 0, catalog.today); // spent when it runs (preview_apply_event_option)
	}
}
// Monthly: each random province event whose trigger holds in one of the country's provinces fires there with chance
// 1 / its months (mean_time_to_happen modifiers are tested in the province).
template<class Random>
inline void preview_roll_province_events(preview_catalog& catalog, unsigned country, int year, Random& random) {
	std::uniform_real_distribution<double> roll(0.0, 1.0);
	std::vector<uint16_t> owned;
	for(const size_t p : preview_provinces_of(catalog.owners, country)) if(catalog.owners[p] == country) owned.push_back(uint16_t(p));
	if(owned.empty()) return;
	for(size_t index = 0; index < catalog.country_events.size(); ++index) {
		auto const& e = catalog.country_events[index];
		if(!e.province || e.triggered_only || e.mtth_months <= 0 || !e.trigger) continue;
		auto const& doc = *catalog.event_documents[e.document];
		const double best = 1.0 / preview_event_min_months(catalog, index);
		for(const auto p : owned) {
			const double dice = roll(random); // before the trigger, as for country events
			if(dice >= best) continue;
			if(preview_eval_trigger(doc, e.trigger, {&catalog, country, year, uint16_t(p)}) != true) continue;
			double months = e.mtth_months;
			for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
				if(!doc.nodes[field].block || doc.nodes[field].key != "mean_time_to_happen"sv) continue;
				for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
					if(!doc.nodes[part].block || doc.nodes[part].key != "modifier"sv) continue;
					double factor = 1;
					for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
						if(doc.nodes[f].key == "factor"sv) factor = std::atof(doc.nodes[f].value.c_str());
					if(preview_eval_trigger(doc, part, {&catalog, country, year, uint16_t(p)}) == true) months *= factor;
				}
			}
			if(dice < 1.0 / std::max(1.0, months)) preview_queue_event(catalog, country, e.id, 0, uint16_t(p), catalog.today);
		}
	}
}
// preview_roll_events then preview_roll_province_events for each of `countries` in order, with the same dice and the
// same results, the triggers tested on all cores: (1) in order, each country's dice are drawn as those two functions draw
// them (one per country event that can roll, one per province event and owned province, whatever the triggers say) and
// the rolls low enough to fire keep their event; (2) their triggers and mean times to happen are evaluated at once (they
// only read the game; queuing an event changes nothing a trigger reads); (3) in order, the fire-once checks and the
// queuing, as the plain loop does them. MERCATOR_SERIAL_AI=1 (or a trigger profile) runs the plain loop.
template<class Random>
inline void preview_roll_events_for(preview_catalog& catalog, std::vector<unsigned> const& countries, int year, Random& random) {
	static const bool serial_env = std::getenv("MERCATOR_SERIAL_AI") != nullptr;
	if(serial_env || preview_trigger_profile_on || preview_undecided_keys) {
		for(const auto id : countries) {
			preview_roll_events(catalog, id, year, random);
			preview_roll_province_events(catalog, id, year, random);
		}
		return;
	}
	struct roll { unsigned country = 0; size_t event = 0; uint16_t province = 0; double dice = 0; bool holds = false; double months = 0; };
	std::vector<roll> rolls;
	std::uniform_real_distribution<double> uniform(0.0, 1.0);
	for(const auto country : countries) {
		for(size_t index = 0; index < catalog.country_events.size(); ++index) {
			auto const& e = catalog.country_events[index];
			if(e.triggered_only || e.mtth_months <= 0 || !e.trigger || e.province) continue;
			const double dice = uniform(random);
			if(dice >= 1.0 / preview_event_min_months(catalog, index)) continue;
			if(auto const& tag = preview_event_required_tag(catalog, index); !tag.empty() && tag != catalog.countries[country].tag) continue;
			rolls.push_back({country, index, 0, dice});
		}
		std::vector<uint16_t> owned;
		for(const size_t p : preview_provinces_of(catalog.owners, country)) if(catalog.owners[p] == country) owned.push_back(uint16_t(p));
		if(!owned.empty()) {
			for(size_t index = 0; index < catalog.country_events.size(); ++index) {
				auto const& e = catalog.country_events[index];
				if(!e.province || e.triggered_only || e.mtth_months <= 0 || !e.trigger) continue;
				const double best = 1.0 / preview_event_min_months(catalog, index);
				for(const auto p : owned) {
					const double dice = uniform(random);
					if(dice < best) rolls.push_back({country, index, p, dice});
				}
			}
		}
	}
	std::for_each(std::execution::par, rolls.begin(), rolls.end(), [&](roll& r) {
		auto const& e = catalog.country_events[r.event];
		auto const& doc = *catalog.event_documents[e.document];
		if(!r.province) {
			r.holds = preview_eval_trigger(doc, e.trigger, {&catalog, r.country, year}) == true;
			if(r.holds) r.months = std::max(1.0, preview_event_mtth(catalog, e, r.country, year));
			return;
		}
		r.holds = preview_eval_trigger(doc, e.trigger, {&catalog, r.country, year, r.province}) == true;
		if(!r.holds) return;
		double months = e.mtth_months;
		for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
			if(!doc.nodes[field].block || doc.nodes[field].key != "mean_time_to_happen"sv) continue;
			for(auto part = doc.nodes[field].first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block || doc.nodes[part].key != "modifier"sv) continue;
				double factor = 1;
				for(auto f = doc.nodes[part].first_child; f; f = doc.nodes[f].next_sibling)
					if(doc.nodes[f].key == "factor"sv) factor = std::atof(doc.nodes[f].value.c_str());
				if(preview_eval_trigger(doc, part, {&catalog, r.country, year, r.province}) == true) months *= factor;
			}
		}
		r.months = std::max(1.0, months);
	});
	for(auto const& r : rolls) {
		auto const& e = catalog.country_events[r.event];
		if(!r.province) {
			if(e.once && preview_event_spent(catalog, e.id)) continue;
			if(!r.holds || r.dice >= 1.0 / r.months) continue;
			preview_queue_event(catalog, r.country, e.id, 0, 0, catalog.today); // spent when it runs (preview_apply_event_option)
		} else if(r.holds && r.dice < 1.0 / r.months) {
			preview_queue_event(catalog, r.country, e.id, 0, r.province, catalog.today);
		}
	}
}
// The on_actions pulses for a country in month `month` (counted from the start): a pulse of N months runs when month
// + the country's index is a multiple of N: EU4 spreads countries over the period; the phase by country index is an
// approximation of its spread, which is not traced. Its `events` fire when their
// trigger holds; one of its `random_events` is picked by weight among those whose trigger holds (the id 0, usually
// `1000 = 0`, is the weight of no event).
template<class Random>
inline void preview_run_pulses(preview_catalog& catalog, unsigned country, unsigned month, int year, Random& random) {
	const auto valid = [&](std::string const& id) {
		const auto* e = preview_find_event(catalog, id);
		if(!e) return false;
		if(!e->trigger) return true;
		return preview_eval_trigger(*catalog.event_documents[e->document], e->trigger, {&catalog, country, year}) == true;
	};
	for(auto const& pulse : catalog.pulses) {
		if(!month || pulse.months == 0 || (month + country) % pulse.months) continue;
		for(auto const& id : pulse.events) if(valid(id)) preview_queue_event(catalog, country, id, 0, 0, catalog.today);
		std::vector<std::pair<double, std::string>> choices;
		double total = 0;
		for(auto const& [weight, id] : pulse.random_events)
			if(weight > 0 && (id == "0"sv || valid(id))) { choices.emplace_back(weight, id); total += weight; } // 0: no event
		if(total <= 0) continue;
		double pick = std::uniform_real_distribution<double>(0.0, total)(random);
		for(auto const& [weight, id] : choices) {
			if((pick -= weight) <= 0) { if(id != "0"sv) preview_queue_event(catalog, country, id, 0, 0, catalog.today); break; }
		}
	}
}
// A court member's title (eu4.exe FUN_140315ad0 ruler, FUN_1403161a0 heir, FUN_140315f20 consort): the first
// common/government_names entry whose trigger holds names it by government rank, the female list first for a woman. An
// undecided trigger ends the search, and no entry gives no title.
enum class preview_court_member { ruler, heir, consort };
inline std::wstring preview_court_title(preview_catalog const& catalog, unsigned country, preview_court_member member, bool female) {
	if(!country || country >= catalog.countries.size()) return {};
	auto const& nation = catalog.countries[country];
	for(auto const& entry : catalog.government_names) {
		const auto holds = entry.trigger ? preview_eval_trigger(*catalog.event_documents[entry.document], entry.trigger, {&catalog, country, 1444}) : std::optional<bool>(true);
		if(!holds) return {};
		if(!*holds) continue;
		// An unset rank is a kingdom, as the diplomacy view shows it (England, Scotland, Norway: no government_rank in history).
		const auto rank = nation.rank ? std::clamp(nation.rank, 1u, 3u) : 2u;
		auto const& male_list = member == preview_court_member::ruler ? entry.ruler_male : member == preview_court_member::heir ? entry.heir_male : entry.consort_male;
		auto const& female_list = member == preview_court_member::ruler ? entry.ruler_female : member == preview_court_member::heir ? entry.heir_female : entry.consort_female;
		auto const& title_key = (female && !female_list[rank].empty() ? female_list : male_list)[rank];
		if(const auto label = catalog.event_texts.find(title_key); label != catalog.event_texts.end() && !label->second.empty()) return label->second;
		return {};
	}
	return {};
}
// The country's government name for its rank ("Kingdom"; eu4.exe FUN_140317a60, shown by the government view's
// government_name): the rank list of the first common/government_names entry whose trigger holds, entry rank - 1; a
// rank outside the list gives its first name. An undecided trigger ends the search, and no entry gives no name.
// National focus cooldown in days: NCountry.NAT_FOCUS_YEARS (25) less NAT_FOCUS_YEARS_RANK (5) per government rank above 1,
// plus the national_focus_years modifier (negative shortens it), as 365-day years.
inline int preview_focus_cooldown_days(preview_catalog const& catalog, preview_country const& nation) {
	double years = catalog.defines.get("NCountry.NAT_FOCUS_YEARS", 25.0) -
		catalog.defines.get("NCountry.NAT_FOCUS_YEARS_RANK", 5.0) * double(std::max(1u, unsigned(nation.rank)) - 1);
	if(const auto found = nation.start_modifiers.find("national_focus_years"); found != nation.start_modifiers.end()) years += found->second;
	return int(std::max(0.0, years) * 365.0);
}
// Days until the focus can change again (0: now). A focus set by history has no cooldown.
inline int preview_focus_wait_days(preview_catalog const& catalog, preview_country const& nation) {
	if(nation.focus_changed == INT_MIN) return 0;
	const int today = catalog.start_days + int(catalog.today);
	return std::max(0, nation.focus_changed + preview_focus_cooldown_days(catalog, nation) - today);
}
inline bool preview_set_focus(preview_catalog& catalog, preview_country& nation, int focus) {
	if(focus < 0 || focus > 2 || nation.military.focus == focus || preview_focus_wait_days(catalog, nation) > 0) return false;
	if(!preview_scripted_function_country(catalog, "can_change_national_focus", unsigned(&nation - catalog.countries.data()), nullptr)) return false;
	nation.military.focus = focus;
	nation.focus_changed = catalog.start_days + int(catalog.today);
	return true;
}
inline std::wstring preview_government_rank_name(preview_catalog const& catalog, unsigned country) {
	if(!country || country >= catalog.countries.size()) return {};
	auto const& nation = catalog.countries[country];
	for(auto const& entry : catalog.government_names) {
		const auto holds = entry.trigger ? preview_eval_trigger(*catalog.event_documents[entry.document], entry.trigger, {&catalog, country, 1444}) : std::optional<bool>(true);
		if(!holds) return {};
		if(!*holds) continue;
		const auto rank = nation.rank >= 1 && nation.rank <= 3 && !entry.rank[nation.rank].empty() ? nation.rank : 1u;
		if(const auto label = catalog.event_texts.find(entry.rank[rank]); label != catalog.event_texts.end() && !label->second.empty()) return label->second;
		return {};
	}
	return {};
}
// An event's text for the event window: its localisation with EU4's formatting removed (\n -> line break, the §X
// colour codes and £icon£ marks dropped) and the country names [Root.GetName] / [Root.GetAdjective] filled in. Other
// [..] and $..$ placeholders are left as written (not modelled). [Root.Monarch.GetTitle] is the government_names title. A missing key shows the key, as EU4 does.
inline std::wstring preview_event_text(preview_catalog const& catalog, std::string const& key, unsigned country) {
	const auto found = catalog.event_texts.find(key);
	std::wstring text = found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
	std::wstring out;
	for(size_t k = 0; k < text.size(); ++k) {
		const auto c = text[k];
		if(c == L'\\' && k + 1 < text.size() && text[k + 1] == L'n') { out += L'\n'; ++k; continue; }
		if(c == L'§') { ++k; continue; } // the section-sign colour codes: start and end (!)
		if(c == L'£') { const auto end = text.find(L'£', k + 1); if(end != text.npos) { k = end; continue; } }
		out += c;
	}
	if(country && country < catalog.countries.size() && out.find(L"[Root.Monarch.") != out.npos && !catalog.countries[country].ruler.empty()) {
		auto const& nation = catalog.countries[country];
		const bool female = nation.ruler_female;
		const std::wstring title = preview_court_title(catalog, country, preview_court_member::ruler, female);
		std::array<std::pair<std::wstring_view, std::wstring>, 5> monarch{{
			{L"[Root.Monarch.GetTitle]", title}, {L"[Root.Monarch.GetName]", nation.ruler},
			{L"[Root.Monarch.GetHerHis]", female ? L"her" : L"his"}, {L"[Root.Monarch.GetSheHe]", female ? L"she" : L"he"},
			{L"[Root.Monarch.GetHerHim]", female ? L"her" : L"him"}}};
		for(auto const& [from, to] : monarch)
			if(!to.empty()) for(size_t at; (at = out.find(from)) != out.npos;) out.replace(at, from.size(), to);
	}
	if(country && country < catalog.countries.size()) {
		auto const& nation = catalog.countries[country];
		for(auto const& [from, to] : {std::pair<std::wstring_view, std::wstring const*>{L"[Root.GetName]", &nation.name},
				{L"[This.GetName]", &nation.name}, {L"[Root.GetAdjective]", &nation.adjective}, {L"[This.GetAdjective]", &nation.adjective}})
			for(size_t at; (at = out.find(from)) != out.npos;) out.replace(at, from.size(), *to);
	}
	return out;
}
// The option tooltip: one line per effect the option has, as EU4 lists them (wording is Mercator's, values and modifier
// names and effects come from the game files). Effects whose `if` limit fails now are left out; hidden_effect is hidden,
// as in EU4; effects Mercator does not simulate are listed as such.
inline std::wstring preview_signed_number(double value) {
	wchar_t buffer[32];
	swprintf(buffer, 32, L"%+.2f", value);
	std::wstring text = buffer;
	while(text.back() == L'0') text.pop_back();
	if(text.back() == L'.') text.pop_back();
	return text;
}
inline void preview_describe_effects(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block,
		unsigned country, int year, uint16_t province, std::wstring& out, unsigned depth = 0);
inline void preview_describe_effect(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t index,
		unsigned country, int year, uint16_t province, std::wstring& out, bool& previous_branch_taken, unsigned depth) {
	auto const& node = doc.nodes[index];
	auto const& key = node.key;
	std::string value = node.value;
	std::erase(value, '"');
	const double number = std::atof(value.c_str());
	const auto line = [&](std::wstring const& text) { if(!out.empty()) out += L"\n"; out += text; };
	if(key == "if"sv || key == "else_if"sv || key == "else"sv) {
		if(key != "if"sv && previous_branch_taken) return;
		bool holds = true;
		if(key != "else"sv)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
				if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv)
					holds = preview_eval_trigger(doc, part, {&catalog, country, year, province}) == true;
		previous_branch_taken = key == "if"sv ? holds : previous_branch_taken || holds;
		if(holds) {
			bool inner = false; // shared by the children, as in preview_run_effect
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].block && doc.nodes[part].key == "limit"sv) continue;
				preview_describe_effect(catalog, doc, part, country, year, province, out, inner, depth);
			}
		}
		return;
	}
	previous_branch_taken = false;
	if(key == "hidden_effect"sv || key == "name"sv || key == "ai_chance"sv || key == "highlight"sv || key == "trigger"sv || key == "tooltip"sv ||
		key == "country_event"sv || key == "set_country_flag"sv || key == "clr_country_flag"sv || key == "set_ruler_flag"sv || key == "clr_ruler_flag"sv || key == "set_heir_flag"sv || key == "clr_heir_flag"sv || key == "goto"sv ||
		key == "province_event"sv || key == "set_global_flag"sv || key == "clr_global_flag"sv || key == "set_province_flag"sv || key == "clr_province_flag"sv ||
		key == "save_event_target_as"sv || key == "save_global_event_target_as"sv) return;
	if(key == "custom_tooltip"sv) {
		if(const auto found = catalog.event_texts.find(value); found != catalog.event_texts.end() && !found->second.empty())
			line(preview_event_text(catalog, value, country));
		return;
	}
	if(node.block && (key == "capital_scope"sv || key == "random_owned_province"sv || key == "every_owned_province"sv)) {
		std::wstring inner;
		const uint16_t scope = key == "capital_scope"sv && country < catalog.countries.size() ? uint16_t(catalog.countries[country].capital) : 0;
		bool branch = false; // shared by the children
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
			if(!(doc.nodes[part].block && doc.nodes[part].key == "limit"sv))
				preview_describe_effect(catalog, doc, part, country, year, scope, inner, branch, depth);
		if(inner.empty()) return;
		const std::wstring where = key == "capital_scope"sv ? (scope && scope < catalog.names.size() ? catalog.names[scope] : std::wstring(L"Capital")) :
			key == "random_owned_province"sv ? std::wstring(L"A random owned province") : std::wstring(L"Every owned province");
		line(where + L":");
		size_t from = 0;
		for(size_t at; (at = inner.find(L'\n', from)) != inner.npos || from < inner.size(); from = at + 1) {
			if(at == inner.npos) at = inner.size();
			out += L"\n   " + inner.substr(from, at - from);
		}
		return;
	}
	if(key == "add_base_tax"sv) { line(L"Base tax " + preview_signed_number(number)); return; }
	if(key == "add_mercantilism"sv) { line(L"Mercantilism " + preview_signed_number(number)); return; }
	if(key == "add_republican_tradition"sv) { line(L"Republican tradition " + preview_signed_number(number)); return; }
	if(key == "add_piety"sv) { line(L"Piety " + preview_signed_number(number * 100.0) + L"%"); return; }
	if(key == "add_devotion"sv) { line(L"Devotion " + preview_signed_number(number)); return; }
	if(key == "add_papal_influence"sv) { line(L"Papal influence " + preview_signed_number(number)); return; }
	if(key == "add_horde_unity"sv) { line(L"Horde unity " + preview_signed_number(number)); return; }
	if(key == "add_army_professionalism"sv) { line(L"Army professionalism " + preview_signed_number(number * 100.0) + L"%"); return; }
	if(key == "add_meritocracy"sv) { line(L"Meritocracy " + preview_signed_number(number)); return; }
	if(key == "add_church_power"sv) { line(L"Church power " + preview_signed_number(number)); return; }
	if(key == "add_local_autonomy"sv) { line(L"Local autonomy " + preview_signed_number(number) + L"%"); return; }
	if(key == "add_yearly_manpower"sv) { line(L"Manpower: " + preview_signed_number(number) + L" years of recovery"); return; }
	if(key == "add_core"sv || key == "add_claim"sv || key == "remove_core"sv || key == "remove_claim"sv) {
		line(std::wstring(key.starts_with("add") ? L"Gain " : L"Lose ") + (key.ends_with("core") ? L"core" : L"claim") + L" (" + preview_script_text(value) + L")");
		return;
	}
	if((key == "add_estate_loyalty"sv || key == "add_estate_influence_modifier"sv) && node.block) {
		std::string estate;
		double amount = 0;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "estate"sv) estate = doc.nodes[part].value;
			else if(doc.nodes[part].key == "loyalty"sv || doc.nodes[part].key == "influence"sv) amount = std::atof(doc.nodes[part].value.c_str());
		}
		const auto label = catalog.event_texts.find(estate);
		const std::wstring name = label != catalog.event_texts.end() && !label->second.empty() ? label->second : preview_script_text(estate);
		line(name + (key == "add_estate_loyalty"sv ? L" loyalty " : L" influence ") + preview_signed_number(amount));
		return;
	}
	if((key == "add_province_modifier"sv || key == "add_ruler_modifier"sv) && node.block) {
		std::string name;
		int days = -1;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "name"sv) { name = doc.nodes[part].value; std::erase(name, '"'); }
			else if(doc.nodes[part].key == "duration"sv) days = std::atoi(doc.nodes[part].value.c_str());
		}
		const auto found = catalog.modifier_texts.find(name);
		const std::wstring label = found != catalog.modifier_texts.end() ? found->second.first : preview_script_text(name);
		std::wstring how_long = days < 0 ? std::wstring(L"until removed") : days % 365 == 0 ? L"for " + std::to_wstring(days / 365) + L" years" : L"for " + std::to_wstring(days) + L" days";
		line(std::wstring(key == "add_province_modifier"sv ? L"Province gains '" : L"Ruler gains '") + label + L"' " + how_long);
		if(found != catalog.modifier_texts.end() && !found->second.second.empty()) {
			std::wstring effects = found->second.second;
			for(size_t at; (at = effects.find(L"\r\n")) != effects.npos;) effects.replace(at, 2, L"\n   ");
			out += L"\n   " + effects;
		}
		return;
	}
	if(key == "add_base_production"sv) { line(L"Base production " + preview_signed_number(number)); return; }
	if(key == "add_base_manpower"sv) { line(L"Base manpower " + preview_signed_number(number)); return; }
	if(key == "add_prestige"sv) { line(L"Prestige " + preview_signed_number(number)); return; }
	if(key == "add_treasury"sv) { line(L"Treasury " + preview_signed_number(number) + L" ducats"); return; }
	if(key == "add_stability"sv) { line(L"Stability " + preview_signed_number(number)); return; }
	if(key == "add_adm_power"sv) { line(L"Administrative power " + preview_signed_number(number)); return; }
	if(key == "adm_power_cost"sv) { line(L"Administrative power " + preview_signed_number(-number)); return; }
	if(key == "dip_power_cost"sv) { line(L"Diplomatic power " + preview_signed_number(-number)); return; }
	if(key == "mil_power_cost"sv) { line(L"Military power " + preview_signed_number(-number)); return; }
	if(key == "add_dip_power"sv) { line(L"Diplomatic power " + preview_signed_number(number)); return; }
	if(key == "add_mil_power"sv) { line(L"Military power " + preview_signed_number(number)); return; }
	if(key == "add_corruption"sv) { line(L"Corruption " + preview_signed_number(number)); return; }
	if(key == "add_legitimacy"sv) { line(L"Legitimacy " + preview_signed_number(number)); return; }
	if(key == "add_army_tradition"sv) { line(L"Army tradition " + preview_signed_number(number)); return; }
	if(key == "add_navy_tradition"sv) { line(L"Navy tradition " + preview_signed_number(number)); return; }
	if(key == "add_inflation"sv) { line(L"Inflation " + preview_signed_number(number)); return; }
	if(key == "add_manpower"sv) { line(L"Manpower " + preview_signed_number(number * 1000.0)); return; }
	if(key == "add_sailors"sv) { line(L"Sailors " + preview_signed_number(number)); return; }
	if(key == "add_years_of_income"sv) {
		double ducats = 0;
		if(country < catalog.countries.size()) { auto const& e = catalog.countries[country].economy; ducats = number * 12.0 * (e.monthly_tax + e.monthly_production + e.monthly_gold); }
		line(L"Treasury " + preview_signed_number(ducats) + L" ducats (" + preview_signed_number(number) + L" years of income)");
		return;
	}
	if(key == "add_country_modifier"sv || key == "remove_country_modifier"sv) {
		std::string name = value;
		int days = -1;
		if(node.block)
			for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
				if(doc.nodes[part].key == "name"sv) { name = doc.nodes[part].value; std::erase(name, '"'); }
				else if(doc.nodes[part].key == "duration"sv) days = std::atoi(doc.nodes[part].value.c_str());
			}
		const auto found = catalog.modifier_texts.find(name);
		const std::wstring label = found != catalog.modifier_texts.end() ? found->second.first : preview_script_text(name);
		if(key == "remove_country_modifier"sv) { line(L"Lose the modifier '" + label + L"'"); return; }
		std::wstring how_long = days < 0 ? std::wstring(L"until removed") : days % 365 == 0 ? L"for " + std::to_wstring(days / 365) + L" years" : L"for " + std::to_wstring(days) + L" days";
		line(L"Gain the modifier '" + label + L"' " + how_long + (found != catalog.modifier_texts.end() && !found->second.second.empty() ? L", giving:" : L""));
		if(found != catalog.modifier_texts.end()) {
			std::wstring effects = found->second.second;
			for(size_t at; (at = effects.find(L"\r\n")) != effects.npos;) effects.replace(at, 2, L"\n   ");
			if(!effects.empty()) out += L"\n   " + effects;
		}
		return;
	}
	if(key == "change_religion"sv && !node.block) {
		const auto name = catalog.religion_names.find(value);
		std::wstring religion = name != catalog.religion_names.end() ? name->second : preview_script_text(value);
		if(name == catalog.religion_names.end())
			if(const auto other = preview_scope_country({&catalog, country, year, province}, value); other && *other && *other < catalog.countries.size())
				religion = catalog.countries[*other].religion;
		line(std::wstring(province ? L"The province converts to " : L"Our state religion becomes ") + religion);
		return;
	}
	if(node.block && (key == "add_opinion"sv || key == "reverse_add_opinion"sv || key == "remove_opinion"sv || key == "reverse_remove_opinion"sv)) {
		std::string who, modifier;
		for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
			if(doc.nodes[part].key == "who"sv) who = doc.nodes[part].value;
			else if(doc.nodes[part].key == "modifier"sv) modifier = doc.nodes[part].value;
		}
		std::erase(who, '"');
		std::erase(modifier, '"');
		const auto label = catalog.event_texts.find(modifier);
		const std::wstring name = label != catalog.event_texts.end() && !label->second.empty() ? label->second : preview_script_text(modifier);
		const auto other = preview_scope_country({&catalog, country, year, province}, who);
		const std::wstring other_name = other && *other && *other < catalog.countries.size() ? catalog.countries[*other].name : preview_script_text(who);
		const auto found = catalog.opinion_modifiers.find(modifier);
		const std::wstring amount = found != catalog.opinion_modifiers.end() ? L" (" + std::wstring(found->second.opinion > 0 ? L"+" : L"") + std::to_wstring(found->second.opinion) + L")" : L"";
		const bool reverse = key.starts_with("reverse_");
		const bool add = key.ends_with("add_opinion");
		line((reverse ? other_name + L"'s opinion of us" : L"Our opinion of " + other_name) + (add ? L" gains '" : L" loses '") + name + L"'" + (add ? amount : L""));
		return;
	}
	if(const auto scripted = catalog.scripted_effects.find(key); scripted != catalog.scripted_effects.end() && !node.block && value == "yes"sv && depth < 8) {
		preview_describe_effects(catalog, *catalog.event_documents[scripted->second.first], scripted->second.second, country, year, province, out, depth + 1);
		return;
	}
	line(L"(not simulated: " + preview_script_text(key) + L")");
}
inline void preview_describe_effects(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block,
		unsigned country, int year, uint16_t province, std::wstring& out, unsigned depth) {
	bool previous = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling)
		preview_describe_effect(catalog, doc, child, country, year, province, out, previous, depth);
}
// What the event window shows for an event: title, description (the first `desc = { trigger desc }` whose trigger
// holds, else the plain desc), picture sprite, and the options whose `trigger` holds (undecided ones are shown).
struct preview_event_presentation {
	std::wstring title, desc;
	std::string picture;
	std::vector<size_t> options; // option indices (preview_event_option)
	std::vector<std::wstring> option_names;
	std::vector<std::wstring> option_tooltips; // the effects of each shown option
};
// Options whose trigger cannot be decided (a ruler personality, for example) are hidden unless no other option is left.
inline preview_event_presentation preview_present_event(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, int year, bool decided_only = true,
		unsigned from = 0, uint16_t province = 0) {
	auto const& doc = *catalog.event_documents[e.document];
	const preview_trigger_scope scope{&catalog, country, year, province, 0, from};
	preview_event_presentation shown;
	std::string title, plain_desc, chosen_desc;
	size_t option_index = 0;
	for(auto field = doc.nodes[e.node].first_child; field; field = doc.nodes[field].next_sibling) {
		auto const& f = doc.nodes[field];
		if(!f.block && f.key == "title"sv) title = f.value;
		else if(!f.block && f.key == "desc"sv) plain_desc = f.value;
		else if(!f.block && f.key == "picture"sv && shown.picture.empty()) shown.picture = f.value;
		else if(f.block && f.key == "desc"sv && chosen_desc.empty()) {
			std::string key;
			uint32_t trigger = 0;
			for(auto part = f.first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block && doc.nodes[part].key == "desc"sv) key = doc.nodes[part].value;
				if(doc.nodes[part].block && doc.nodes[part].key == "trigger"sv) trigger = part;
			}
			if(!key.empty() && (!trigger || preview_eval_trigger(doc, trigger, scope) != false)) chosen_desc = key;
		} else if(f.block && f.key == "option"sv) {
			std::string name;
			bool visible = true, decided = true;
			for(auto part = f.first_child; part; part = doc.nodes[part].next_sibling) {
				if(!doc.nodes[part].block && doc.nodes[part].key == "name"sv) name = doc.nodes[part].value;
				if(doc.nodes[part].block && doc.nodes[part].key == "trigger"sv) {
					const auto holds = preview_eval_trigger(doc, part, scope);
					visible = holds != false;
					decided = holds.has_value();
				}
			}
			if(visible) {
				if(decided_only && !decided) { ++option_index; continue; }
				shown.options.push_back(option_index);
				shown.option_names.push_back(preview_event_text(catalog, name, country));
				std::wstring tooltip;
				preview_describe_effects(catalog, doc, field, country, year, province, tooltip);
				shown.option_tooltips.push_back(std::move(tooltip));
			}
			++option_index;
		}
	}
	if(decided_only && shown.options.empty()) return preview_present_event(catalog, e, country, year, false, from, province);
	shown.title = preview_event_text(catalog, title, country);
	shown.desc = preview_event_text(catalog, chosen_desc.empty() ? plain_desc : chosen_desc, country);
	return shown;
}
}
// Another human seat's due event (multiplayer; the host's command for that seat). preview_seat_event_options gives the
// options its player may pick, as the player's event window offers them (preview_present_event: options whose trigger
// does not fail, in file order; an event without options offers 0, its OK). preview_answer_seat_event checks the choice
// before anything is consumed: it returns false, and keeps the event, when the index is not a due event of that country
// or the option is not offered. Otherwise the event leaves the queue and, unless preview_run_ai_events would drop it (the
// country gone, a fired fire_only_once event, a failing trigger), its immediate block and the option run.
inline std::vector<size_t> preview_seat_event_options(preview_catalog const& catalog, unsigned country, size_t index, int year) {
	if(index >= catalog.seat_events.size()) return {};
	auto const& event = catalog.seat_events[index];
	if(event.country != country) return {};
	const auto* e = preview_find_event(catalog, event.id);
	if(!e) return {};
	auto options = preview_present_event(catalog, *e, country, year, true, event.from, event.province).options;
	if(options.empty() && !preview_event_option(catalog, *e, 0)) options.push_back(0);
	return options;
}
inline bool preview_answer_seat_event(preview_catalog& catalog, unsigned country, size_t index, size_t option, int year) {
	if(index >= catalog.seat_events.size()) return false;
	const auto event = catalog.seat_events[index];
	if(event.country != country || event.day > catalog.today) return false;
	const auto* e = preview_find_event(catalog, event.id);
	const bool runnable = e && event.country < catalog.countries.size() && catalog.countries[event.country].owned &&
		!(e->once && std::ranges::find(catalog.fired_once, e->id) != catalog.fired_once.end()) &&
		!(e->trigger && e->document < catalog.event_documents.size() &&
			preview_eval_trigger(*catalog.event_documents[e->document], e->trigger, preview_trigger_scope{&catalog, event.country, year, 0, event.country, event.from}) == false);
	if(runnable) {
		const auto offered = preview_seat_event_options(catalog, country, index, year);
		if(std::ranges::find(offered, option) == offered.end()) return false;
	}
	catalog.seat_events.erase(catalog.seat_events.begin() + std::ptrdiff_t(index));
	if(runnable) preview_apply_event_option(catalog, event.country, *e, option, catalog.today, year, event.from, event.province);
	return true;
}
// A player's unanswered event is answered for them (eu4.exe): TriggerEvent (FUN_1406f4f40) enters every event with options
// in the pending list with a deadline of the firing date + NGui.AUTO_SELECT_EVENT_MONTHS months (FUN_140756f00); once the
// date is past it (`deadline < today`) the event window auto-selects (FUN_1410bbeb0 -> FUN_1410bc580, "Auto-selected event
// option") the first option it lists, the first whose trigger holds (FUN_1410ba1a0: +0x30 takes the first index that
// passes FUN_1406f6b30). Multiplayer holds it while waiting for players ("Attempted auto-select of event options while
// waiting for players"); Mercator's simulation does not wait. The firing date is the pending event's due day.
inline size_t preview_auto_select_option(preview_catalog const& catalog, preview_catalog::event_entry const& e, unsigned country, int year, unsigned from, uint16_t province) {
	const auto shown = preview_present_event(catalog, e, country, year, false, from, province);
	return shown.options.empty() ? 0 : shown.options.front();
}
inline size_t preview_auto_select_events(preview_catalog& catalog, int year) {
	const int months = int(catalog.defines.get("NGui.AUTO_SELECT_EVENT_MONTHS", 4.0));
	const auto expired = [&](preview_catalog::pending_event const& p) {
		return p.day <= catalog.today && preview_add_months(catalog, int(p.day), months) < int(catalog.today);
	};
	size_t answered = 0;
	for(size_t guard = 0; guard < 1000; ++guard) {
		const auto due = std::ranges::find_if(catalog.pending_events, expired);
		if(due == catalog.pending_events.end() || !catalog.player) break;
		const auto pending = *due;
		catalog.pending_events.erase(due);
		if(const auto* e = preview_find_event(catalog, pending.id)) {
			preview_apply_event_option(catalog, catalog.player, *e, preview_auto_select_option(catalog, *e, catalog.player, year, pending.from, pending.province),
				catalog.today, year, pending.from, pending.province);
			++answered;
		}
	}
	for(size_t guard = 0; guard < 1000; ++guard) {
		const auto due = std::ranges::find_if(catalog.seat_events, expired);
		if(due == catalog.seat_events.end()) break;
		const size_t index = size_t(due - catalog.seat_events.begin());
		const auto seat = due->country;
		const auto options = preview_seat_event_options(catalog, seat, index, year);
		if(!preview_answer_seat_event(catalog, seat, index, options.empty() ? 0 : options.front(), year))
			catalog.seat_events.erase(catalog.seat_events.begin() + std::ptrdiff_t(index));
		++answered;
	}
	return answered;
}
}
#include "eu4_preview_rebels.hpp"
