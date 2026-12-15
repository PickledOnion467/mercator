#pragma once
// Rebels (common/rebel_types, eu4.exe rebelfaction.cpp, gamestate.cpp, effectimplementation.cpp).
//
// - spawn_rebels (province scope; execute FUN_1406158a0, tooltip FUN_140616970). Its size, in regiments, is
//   FUN_140a86f50 (thousandths, rounded up):
//     s = REVOLT_SIZE_DEVELOPMENT_MULTIPLIER x the province's development;
//     without as_if_faction: s += REVOLT_SIZE_BASE, s x= 1 + military tech x REVOLT_TECH_IMPACT;
//     s x= 1 + clamp(overextension - OVEREXTENSION_THRESHOLD, 0, 2); s x= `size` (x (1 + the estate's influence / 100)
//     with an `estate`);
//     without as_if_faction: at most the whole part of min(land force limit (FUN_140347b60) x the same overextension
//     factor, the province's supply limit (FUN_1409fbce0)); at least max(the men its siege needs (FUN_140a1edf0) + 1,
//     2 x SIEGE_FORCE_NEEDED_MULTIPLIER).
//   Two halvings in FUN_140a86f50 (a flag of the province's static data, +0x28 -> +0x22a, and a virtual test on
//   province +0x8a0) are not identified and not applied.
//   A faction of the type is made (FUN_140a944c0 through FUN_14076c1a0), its army raised in the province
//   (FUN_140a9c530), with `unrest` added to the faction; `win = yes` hands the province to REB (FUN_140a015c0).
// - The army (FUN_140a9c530): the rebel type's infantry / cavalry / artillery shares of the regiments, rounded, the rest
//   infantry, artillery raised by REBEL_ARTILLERY_INCREASE_LEVEL_1/2_SIZE at military tech
//   REBEL_ARTILLERY_INCREASE_LEVEL_1/2_TECH (taken evenly from infantry and cavalry here; the exe's split is not
//   decoded), of the country's own unit types (+0xd48 / +0xd50 / +0xd58).
//
// Mercator's own stand-ins, not traced from eu4.exe:
// - Rebels are hostile to the country they rise in only (preview_armies_hostile), and it is not a war.
// - An idle rebel army in a province it does not hold stays there (the siege runs as any siege); otherwise it moves to
//   the neighbouring province of that country with the highest movement_evaluation (the type's script, a product of
//   its holding modifiers' factors), keeping to the country (area = nation).
// - A rebel army whose type is not resilient disbands when it retreats ("Disbands on retreat").
// - A faction ends when it has no army left. A won siege runs the type's siege_won_effect when siege_won_trigger holds.
// Not here: rebel factions rising from unrest (progress), demands enforced, negotiation, leaders, rebel morale and
// discipline in battle (the REB country's own values are used), relocation, rebels breaking a country.
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string_view>

namespace extension {
using namespace std::string_view_literals;
namespace {

inline bool preview_rebel_trace() { static const bool on = std::getenv("MERCATOR_TRACE_REBELS") != nullptr; return on; }

inline void preview_read_rebel_type(mercator::eu4::script::Document const& doc, uint32_t t, preview_catalog::rebel_type_entry& type) {
	for(auto f = doc.nodes[t].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(n.block) {
			if(n.key == "movement_evaluation") type.movement_evaluation = f;
			else if(n.key == "siege_won_trigger") type.siege_won_trigger = f;
			else if(n.key == "siege_won_effect") type.siege_won_effect = f;
			else if(n.key == "demands_enforced_effect") type.demands_enforced_effect = f;
			else if(n.key == "can_enforce_trigger") type.can_enforce_trigger = f;
			continue;
		}
		if(n.key == "infantry") type.infantry = std::atof(n.value.c_str());
		else if(n.key == "cavalry") type.cavalry = std::atof(n.value.c_str());
		else if(n.key == "artillery") type.artillery = std::atof(n.value.c_str());
		else if(n.key == "morale") type.morale = std::atof(n.value.c_str());
		else if(n.key == "area") type.area = n.value;
		else if(n.key == "resilient") type.resilient = n.value == "yes";
		else if(n.key == "general") type.general = n.value == "yes";
		else if(n.key == "will_relocate") type.will_relocate = n.value == "yes";
	}
}

// The REB country (common/country_tags' REB), found on first use.
inline unsigned preview_find_rebel_country(preview_catalog& catalog) {
	if(!catalog.rebel_country)
		for(size_t id = 1; id < catalog.countries.size(); ++id) if(catalog.countries[id].tag == "REB") { catalog.rebel_country = unsigned(id); break; }
	return catalog.rebel_country;
}
inline int preview_rebel_type_index(preview_catalog const& catalog, std::string_view key) {
	for(size_t k = 0; k < catalog.rebel_types.size(); ++k) if(catalog.rebel_types[k].key == key) return int(k);
	return -1;
}
inline preview_catalog::rebel_faction_entry const* preview_rebel_faction(preview_catalog const& catalog, int id) {
	for(auto const& f : catalog.rebel_factions) if(f.id == id && f.alive) return &f;
	return nullptr;
}

// FUN_140a86f50: the regiments of a spawn in province p, `size` in thousandths.
inline int preview_rebel_size(preview_catalog const& catalog, uint16_t p, int size, bool as_if_faction) {
	if(!p || p >= catalog.province_profiles.size() || p >= catalog.owners.size()) return 0;
	auto const& d = catalog.defines;
	const unsigned owner = catalog.owners[p];
	auto const& profile = catalog.province_profiles[p];
	const auto milli = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const int64_t development = milli(profile.development[0]) + milli(profile.development[1]) + milli(profile.development[2]);
	int64_t s = milli(d.get("NMilitary.REVOLT_SIZE_DEVELOPMENT_MULTIPLIER", .1)) * development / 1000;
	preview_country const* c = owner && owner < catalog.countries.size() ? &catalog.countries[owner] : nullptr;
	if(!as_if_faction) {
		s += milli(d.get("NMilitary.REVOLT_SIZE_BASE", 5.0));
		const int64_t tech = c ? int64_t(c->tech[2]) : 0;
		s = s * (tech * 1000 * milli(d.get("NMilitary.REVOLT_TECH_IMPACT", .03)) / 1000 + 1000) / 1000;
	}
	int64_t over = c ? milli(c->overextension) - milli(d.get("NCountry.OVEREXTENSION_THRESHOLD", 1.0)) : 0;
	over = std::clamp<int64_t>(over, 0, 2000);
	if(over > 0) s = s * (over + 1000) / 1000;
	s = s * size / 1000;
	if(!as_if_faction && c) {
		const int64_t limit = milli(c->economy.land_force_limit);
		const int64_t force = over > 0 ? (over + 1000) * limit / 1000 : limit;
		const int64_t supply = milli(preview_supply_limit(catalog, p, owner));
		const int64_t cap = std::min(force / 1000, supply / 1000);
		if(cap * 1000 < s) s = cap * 1000;
		const int64_t need = std::max<int64_t>(int64_t(preview_siege_force_thousands(catalog, catalog.sim_rules, p)) + 1,
			int64_t(d.get("NMilitary.SIEGE_FORCE_NEEDED_MULTIPLIER", 3.0)) * 2);
		if(s < need * 1000) s = need * 1000;
	}
	return int(s / 1000 + (s % 1000 > 0 ? 1 : 0));
}

// The countries rebels rise in (preview_catalog::rebel_target): a living faction's country, or the owner of a province
// REB holds.
inline void preview_rebel_targets(preview_catalog& catalog) {
	catalog.rebel_target.assign(catalog.countries.size(), 0);
	if(!catalog.rebel_country) return;
	for(auto const& f : catalog.rebel_factions) if(f.alive && f.country < catalog.rebel_target.size()) catalog.rebel_target[f.country] = 1;
	for(size_t p = 1; p < catalog.controllers.size() && p < catalog.owners.size(); ++p)
		if(catalog.controllers[p] == catalog.rebel_country && catalog.owners[p] < catalog.rebel_target.size()) catalog.rebel_target[catalog.owners[p]] = 1;
}

// Raises a faction of `type` in province p with `regiments`; returns its army's index (SIZE_MAX when none).
inline size_t preview_raise_rebels(preview_catalog& catalog, uint16_t p, int type, int regiments, std::string culture, std::string religion, bool win) {
	if(!preview_find_rebel_country(catalog) || type < 0 || regiments <= 0 || p >= catalog.owners.size() || !catalog.owners[p]) return SIZE_MAX;
	const unsigned country = catalog.owners[p];
	auto const& c = catalog.countries[country];
	auto const& t = catalog.rebel_types[size_t(type)];
	preview_catalog::rebel_faction_entry faction;
	faction.id = catalog.next_rebel_faction++;
	faction.type = uint16_t(type);
	faction.country = country;
	faction.province = p;
	faction.culture = culture.empty() ? catalog.province_profiles[p].culture_key : std::move(culture);
	faction.religion = religion.empty() ? catalog.province_profiles[p].religion_key : std::move(religion);
	catalog.rebel_factions.push_back(faction);
	// The unit mix (FUN_140a9c530).
	auto const& d = catalog.defines;
	double infantry = t.infantry, cavalry = t.cavalry, artillery = t.artillery;
	const double tech = double(c.tech[2]);
	double raise = 0;
	if(tech >= d.get("NMilitary.REBEL_ARTILLERY_INCREASE_LEVEL_2_TECH", 16.0)) raise = d.get("NMilitary.REBEL_ARTILLERY_INCREASE_LEVEL_2_SIZE", .15);
	else if(tech >= d.get("NMilitary.REBEL_ARTILLERY_INCREASE_LEVEL_1_TECH", 11.0)) raise = d.get("NMilitary.REBEL_ARTILLERY_INCREASE_LEVEL_1_SIZE", .1);
	if(raise > 0) {
		const double share = infantry + cavalry > 0 ? infantry / (infantry + cavalry) : 1.0;
		infantry -= raise * share;
		cavalry -= raise * (1.0 - share);
		artillery += raise;
	}
	std::array<int, 3> count{int(std::lround(regiments * std::max(0.0, infantry))), int(std::lround(regiments * std::max(0.0, cavalry))),
		int(std::lround(regiments * std::max(0.0, artillery)))};
	while(count[0] + count[1] + count[2] < regiments) ++count[0];
	while(count[0] + count[1] + count[2] > regiments) {
		if(count[0] > 0) --count[0]; else if(count[1] > 0) --count[1]; else --count[2];
	}
	preview_army army;
	army.owner = catalog.rebel_country;
	army.location = p;
	army.rebel_faction = faction.id;
	const auto named = [&](std::string const& key) -> std::wstring {
		const auto f = catalog.event_texts.find(key);
		return f == catalog.event_texts.end() ? std::wstring{} : f->second;
	};
	army.name = named(t.key + "_army");
	if(army.name.empty()) army.name = named(t.key + "_title");
	if(army.name.empty()) army.name = std::wstring(t.key.begin(), t.key.end());
	const float morale = float(c.military.land_morale * t.morale);
	uint8_t number = 0;
	for(size_t kind = 0; kind < 3; ++kind) {
		if(!count[kind]) continue;
		auto unit = std::ranges::find(catalog.unit_types, c.unit_keys[kind], &preview_unit_type::key);
		if(unit == catalog.unit_types.end()) unit = std::ranges::find(catalog.unit_types, c.unit_keys[0], &preview_unit_type::key);
		if(unit == catalog.unit_types.end()) continue;
		for(int r = 0; r < count[kind]; ++r)
			army.units.push_back({uint16_t(unit - catalog.unit_types.begin()), 1.f, morale, p, ++number});
	}
	if(army.units.empty()) { catalog.rebel_factions.back().alive = false; return SIZE_MAX; }
	catalog.armies.push_back(std::move(army));
	if(win && p < catalog.controllers.size()) {
		catalog.controllers[p] = catalog.rebel_country;
		std::erase_if(catalog.sieges, [&](auto const& s) { return s.province == p; });
	}
	preview_rebel_targets(catalog);
	if(preview_rebel_trace())
		std::fprintf(stderr, "rebels spawn day=%d %s %s province=%u regiments=%d win=%d\n", int(catalog.today), c.tag.c_str(), t.key.c_str(),
			unsigned(catalog.province_profiles[p].original_id), regiments, int(win));
	return catalog.armies.size() - 1;
}

// spawn_rebels = { type size culture religion unrest win estate as_if_faction ... } in province scope.
inline void preview_spawn_rebels(preview_effect_context& ctx, mercator::eu4::script::Document const& doc, uint32_t node) {
	auto& catalog = *ctx.catalog;
	const uint16_t p = ctx.province;
	if(!p || p >= catalog.owners.size() || !catalog.owners[p]) return; // eu4.exe logs "Scope.GetProvince()" and does nothing
	std::string type_key, culture, religion, estate;
	double size = 1;
	bool win = false, as_if_faction = false;
	const preview_trigger_scope scope{&catalog, catalog.owners[p], ctx.year, p, ctx.root ? ctx.root : ctx.country, ctx.from};
	const auto word = [&](std::string const& v, bool culture_word) -> std::string {
		if(const auto who = preview_scope_country(scope, v); who && *who && *who < catalog.countries.size())
			return culture_word ? catalog.countries[*who].culture_key : catalog.countries[*who].religion_key;
		return v;
	};
	for(auto f = doc.nodes[node].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(n.block) continue;
		std::string v = n.value;
		std::erase(v, '"');
		if(n.key == "type") type_key = v;
		else if(n.key == "size") size = std::atof(v.c_str());
		else if(n.key == "culture") culture = word(v, true);
		else if(n.key == "religion") religion = word(v, false);
		else if(n.key == "win") win = v == "yes";
		else if(n.key == "as_if_faction") as_if_faction = v == "yes";
		else if(n.key == "estate") estate = v;
	}
	int size_milli = int(std::lround(size * 1000.0));
	if(!estate.empty()) {
		auto const& c = catalog.countries[catalog.owners[p]];
		if(const auto e = std::ranges::find(c.estate_keys, estate); e != c.estate_keys.end() && size_t(e - c.estate_keys.begin()) < c.estate_influence.size())
			size_milli = int(int64_t(size_milli) * (int64_t(std::llround(c.estate_influence[size_t(e - c.estate_keys.begin())] * 10.0)) + 1000) / 1000);
	}
	const int type = preview_rebel_type_index(catalog, type_key);
	if(type < 0) return;
	preview_raise_rebels(catalog, p, type, preview_rebel_size(catalog, p, size_milli, as_if_faction), culture, religion, win);
}

// A province's score for a rebel army of type t moving in: the type's movement_evaluation (its `factor` times the
// factors of the modifiers whose triggers hold, province scope).
inline double preview_rebel_move_score(preview_catalog const& catalog, preview_catalog::rebel_type_entry const& t, uint16_t q) {
	if(!t.movement_evaluation) return 1.0;
	auto const& doc = *catalog.event_documents[t.document];
	const unsigned owner = q < catalog.owners.size() ? catalog.owners[q] : 0u;
	const preview_trigger_scope scope{&catalog, owner, int((catalog.start_days + int(catalog.today)) / 365), q, owner};
	double score = 1.0;
	for(auto f = doc.nodes[t.movement_evaluation].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(!n.block && n.key == "factor") score *= std::atof(n.value.c_str());
		else if(n.block && n.key == "modifier") {
			double factor = 1.0;
			for(auto m = n.first_child; m; m = doc.nodes[m].next_sibling)
				if(!doc.nodes[m].block && doc.nodes[m].key == "factor") factor = std::atof(doc.nodes[m].value.c_str());
			if(preview_eval_trigger(doc, f, scope) == true) score *= factor;
		}
	}
	return score;
}

// Daily: factions without an army end, non-resilient rebels that retreat disband, the hostile countries are refreshed,
// and idle rebel armies move.
inline void preview_rebels_day(preview_catalog& catalog, glm::vec2 map_size) {
	if(!catalog.rebel_country) return;
	if(catalog.rebel_factions.empty() && catalog.rebel_target.empty()) return;
	for(auto& army : catalog.armies) {
		if(!army.rebel_faction || army.units.empty()) continue;
		auto const* f = preview_rebel_faction(catalog, army.rebel_faction);
		if(f && army.state == preview_army::activity::retreating && !catalog.rebel_types[f->type].resilient) {
			if(preview_rebel_trace()) std::fprintf(stderr, "rebels disband day=%d %s on retreat\n", int(catalog.today), catalog.rebel_types[f->type].key.c_str());
			army.units.clear();
			army.path.clear();
			army.state = preview_army::activity::idle;
		}
	}
	for(auto& f : catalog.rebel_factions) {
		if(!f.alive) continue;
		const bool armed = std::ranges::any_of(catalog.armies, [&](auto const& a) { return a.rebel_faction == f.id && !a.units.empty(); });
		if(!armed) {
			f.alive = false;
			if(preview_rebel_trace()) std::fprintf(stderr, "rebels end day=%d %s %s\n", int(catalog.today), catalog.countries[f.country].tag.c_str(), catalog.rebel_types[f.type].key.c_str());
		}
	}
	std::erase_if(catalog.rebel_factions, [](auto const& f) { return !f.alive; });
	preview_rebel_targets(catalog);
	if(preview_rebel_trace() && catalog.today % 90 == 0)
		for(size_t id = 1; id < catalog.rebel_target.size(); ++id) {
			if(!catalog.rebel_target[id]) continue;
			double own = 0, reb = 0;
			int armies = 0, idle = 0, held = 0;
			for(auto const& a : catalog.armies) {
				if(a.navy || a.units.empty()) continue;
				double men = 0;
				for(auto const& u : a.units) men += u.strength * 1000.0;
				if(a.owner == id) { own += men; ++armies; idle += a.state == preview_army::activity::idle; }
				else if(auto const* f = a.rebel_faction ? preview_rebel_faction(catalog, a.rebel_faction) : nullptr; f && f->country == id) reb += men;
			}
			for(size_t p = 1; p < catalog.owners.size(); ++p) held += catalog.owners[p] == id && catalog.controllers[p] == catalog.rebel_country;
			std::fprintf(stderr, "rebels status day=%d %s armies=%d idle=%d men=%.0f rebels=%.0f held=%d war=%d\n", int(catalog.today), catalog.countries[id].tag.c_str(),
				armies, idle, own, reb, held, int(std::ranges::any_of(catalog.wars, [&](auto const& w) { return std::ranges::find(w.attackers, unsigned(id)) != w.attackers.end() || std::ranges::find(w.defenders, unsigned(id)) != w.defenders.end(); })));
		}
	// A rebel army sharing a province with a hostile army (it rose on top of it, or hostility began with both there) is
	// attacked: battles otherwise start only when an army arrives (preview_advance_military_day).
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto const& army = catalog.armies[i];
		if(!army.rebel_faction || army.units.empty() || army.navy || army.state == preview_army::activity::fighting || army.state == preview_army::activity::retreating) continue;
		if(std::ranges::any_of(catalog.battles, [&](auto const& b) { return !b.over && b.province == army.location && !b.naval; })) continue;
		std::vector<unsigned> attackers;
		for(size_t j = 0; j < catalog.armies.size(); ++j) {
			auto const& other = catalog.armies[j];
			if(j != i && !other.navy && !other.units.empty() && other.location == army.location && other.state != preview_army::activity::fighting &&
					other.state != preview_army::activity::retreating && preview_armies_hostile(catalog, other.owner, army.owner)) attackers.push_back(unsigned(j));
		}
		const auto able = [&](preview_army const& a) { return std::ranges::any_of(a.units, [](auto const& u) { return u.strength >= .001f && u.morale >= .01f; }); };
		// Only broken armies of the country here: the rebels attack them, if they can fight.
		if(std::ranges::none_of(attackers, [&](unsigned a) { return able(catalog.armies[a]); })) {
			if(!able(army)) continue;
			preview_catalog::battle b;
			b.province = army.location;
			b.attacker.armies.push_back(unsigned(i));
			b.defender.armies = attackers;
			const unsigned index = unsigned(catalog.battles.size());
			for(const auto a : b.attacker.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
			for(const auto a : b.defender.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
			catalog.battles.push_back(std::move(b));
			continue;
		}
		std::erase_if(attackers, [&](unsigned a) { return !able(catalog.armies[a]); });
		// Broken rebels (no regiment with morale) caught by a fit army are overrun (Mercator's stand-in).
		if(!able(army)) {
			if(preview_rebel_trace()) std::fprintf(stderr, "rebels overrun day=%d army %zu at %u\n", int(catalog.today), i, unsigned(army.location));
			catalog.armies[i].units.clear();
			catalog.armies[i].path.clear();
			catalog.armies[i].state = preview_army::activity::idle;
			continue;
		}
		preview_catalog::battle b;
		b.province = army.location;
		b.attacker.armies = attackers;
		b.defender.armies.push_back(unsigned(i));
		const unsigned index = unsigned(catalog.battles.size());
		for(const auto a : b.attacker.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		for(const auto a : b.defender.armies) { catalog.armies[a].state = preview_army::activity::fighting; catalog.armies[a].battle = index; catalog.armies[a].path.clear(); }
		catalog.battles.push_back(std::move(b));
	}
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto& army = catalog.armies[i];
		if(!army.rebel_faction || army.units.empty() || army.state != preview_army::activity::idle) continue;
		auto const* f = preview_rebel_faction(catalog, army.rebel_faction);
		if(!f || army.location >= catalog.controllers.size()) continue;
		const uint16_t here = army.location;
		if(catalog.controllers[here] != catalog.rebel_country && catalog.owners[here] == f->country) continue; // besieging
		auto const& t = catalog.rebel_types[f->type];
		uint16_t best = 0;
		double score = 0;
		for(const auto q : catalog.neighbors[here]) {
			if(q >= catalog.owners.size() || catalog.water_province[q] || catalog.impassable[q] || catalog.owners[q] != f->country) continue;
			const double s = preview_rebel_move_score(catalog, t, q);
			if(s > score) { score = s; best = q; }
		}
		// Outside its country with no way in next door: back toward the province it rose in.
		if(!best && catalog.owners[here] != f->country && f->province < catalog.owners.size() && catalog.owners[f->province] == f->country) best = f->province;
		if(best) preview_order_move(catalog, unsigned(i), best, map_size);
	}
}

// A siege won by rebels: the faction's siege_won_effect runs on the province when siege_won_trigger holds.
inline void preview_rebels_siege_won(preview_catalog& catalog, uint16_t p, std::mt19937* dice) {
	for(auto const& army : catalog.armies) {
		if(!army.rebel_faction || army.location != p || army.units.empty()) continue;
		auto const* f = preview_rebel_faction(catalog, army.rebel_faction);
		if(!f) continue;
		auto const& t = catalog.rebel_types[f->type];
		if(preview_rebel_trace()) std::fprintf(stderr, "rebels take day=%d %s province=%u\n", int(catalog.today), t.key.c_str(), unsigned(catalog.province_profiles[p].original_id));
		if(!t.siege_won_effect) return;
		auto const& doc = *catalog.event_documents[t.document];
		const unsigned owner = catalog.owners[p];
		const int year = int((catalog.start_days + int(catalog.today)) / 365);
		if(t.siege_won_trigger && preview_eval_trigger(doc, t.siege_won_trigger, {&catalog, owner, year, p, owner}) != true) return;
		const auto keep = catalog.event_documents[t.document];
		preview_effect_context ctx{&catalog, owner, catalog.today, year, &catalog.pending_events};
		ctx.province = p;
		ctx.random = dice;
		ctx.root = owner;
		preview_run_effects(*keep, t.siege_won_effect, ctx);
		return;
	}
}

} // namespace
} // namespace extension
