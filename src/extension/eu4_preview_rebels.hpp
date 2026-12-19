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
// Rebel factions rising from unrest (progress and uprisings) are at the end of this file.
// Not here: demands enforced, negotiation, leaders, rebel morale and discipline in battle (the REB country's own values
// are used), relocation, rebels breaking a country.
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"
#include <algorithm>
#include <climits>
#include <cmath>
#include <execution>
#include <numeric>
#include <unordered_map>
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
			else if(n.key == "spawn_chance") type.spawn_chance = f;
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
		else if(n.key == "defection") type.defection = n.value == "nation_rebel_tag" ? 1 : n.value == "religion" ? 2 : 0;
		else if(n.key == "independence") type.nationalist = n.value == "nation_rebel_tag";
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

// FUN_140a86f50: the size of a spawn in province p in thousandths of a regiment, `size` in thousandths.
inline int64_t preview_rebel_size_milli(preview_catalog const& catalog, uint16_t p, int size, bool as_if_faction) {
	if(!p || p >= catalog.province_profiles.size() || p >= catalog.owners.size()) return 0;
	auto const& d = catalog.defines;
	const unsigned owner = catalog.owners[p];
	auto const& profile = catalog.province_profiles[p];
	const auto milli = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const int64_t development = milli(profile.development[0]) + milli(profile.development[1]) + milli(profile.development[2]);
	int64_t s = milli(d.get("NCountry.REVOLT_SIZE_DEVELOPMENT_MULTIPLIER", .1)) * development / 1000;
	preview_country const* c = owner && owner < catalog.countries.size() ? &catalog.countries[owner] : nullptr;
	if(!as_if_faction) {
		s += milli(d.get("NCountry.REVOLT_SIZE_BASE", 5.0));
		const int64_t tech = c ? int64_t(c->tech[2]) : 0;
		s = s * (tech * 1000 * milli(d.get("NCountry.REVOLT_TECH_IMPACT", .03)) / 1000 + 1000) / 1000;
	}
	int64_t over = c ? milli(c->overextension) - milli(d.get("NDiplomacy.OVEREXTENSION_THRESHOLD", 1.0)) : 0;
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
	return s;
}
// The same in whole regiments, rounded up.
inline int preview_rebel_size(preview_catalog const& catalog, uint16_t p, int size, bool as_if_faction) {
	const int64_t s = preview_rebel_size_milli(catalog, p, size, as_if_faction);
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

// Raises a faction of `type` in province p with `regiments`; returns its army's index (SIZE_MAX when none). With
// `faction_id`, the army joins that living faction (an uprising's armies are one faction) instead of a new one.
inline size_t preview_raise_rebels(preview_catalog& catalog, uint16_t p, int type, int regiments, std::string culture, std::string religion, bool win, int faction_id = 0) {
	if(!preview_find_rebel_country(catalog) || type < 0 || regiments <= 0 || p >= catalog.owners.size() || !catalog.owners[p]) return SIZE_MAX;
	const unsigned country = catalog.owners[p];
	auto const& c = catalog.countries[country];
	auto const& t = catalog.rebel_types[size_t(type)];
	size_t faction_at = SIZE_MAX;
	for(size_t i = 0; faction_id && i < catalog.rebel_factions.size(); ++i)
		if(catalog.rebel_factions[i].id == faction_id && catalog.rebel_factions[i].alive) faction_at = i;
	if(faction_at == SIZE_MAX) {
		preview_catalog::rebel_faction_entry made;
		made.id = catalog.next_rebel_faction++;
		made.type = uint16_t(type);
		made.country = country;
		made.province = p;
		made.culture = culture.empty() ? catalog.province_profiles[p].culture_key : std::move(culture);
		made.religion = religion.empty() ? catalog.province_profiles[p].religion_key : std::move(religion);
		catalog.rebel_factions.push_back(made);
		faction_at = catalog.rebel_factions.size() - 1;
	}
	const auto faction = catalog.rebel_factions[faction_at];
	// The unit mix (FUN_140a9c530).
	auto const& d = catalog.defines;
	double infantry = t.infantry, cavalry = t.cavalry, artillery = t.artillery;
	const double tech = double(c.tech[2]);
	double raise = 0;
	if(tech >= d.get("NCountry.REBEL_ARTILLERY_INCREASE_LEVEL_2_TECH", 16.0)) raise = d.get("NCountry.REBEL_ARTILLERY_INCREASE_LEVEL_2_SIZE", .15);
	else if(tech >= d.get("NCountry.REBEL_ARTILLERY_INCREASE_LEVEL_1_TECH", 11.0)) raise = d.get("NCountry.REBEL_ARTILLERY_INCREASE_LEVEL_1_SIZE", .1);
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
	if(army.units.empty()) {
		if(faction.id != faction_id) catalog.rebel_factions[faction_at].alive = false;
		return SIZE_MAX;
	}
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
	// The provinces with a land battle going on, listed once: catalog.battles keeps every finished battle (armies hold its
	// indices), so reading all of it for each rebel army slowed long campaigns down more every year.
	std::vector<uint16_t> fought;
	for(auto const& b : catalog.battles) if(!b.over && !b.naval) fought.push_back(b.province);
	for(size_t i = 0; i < catalog.armies.size(); ++i) {
		auto const& army = catalog.armies[i];
		if(!army.rebel_faction || army.units.empty() || army.navy || army.state == preview_army::activity::fighting || army.state == preview_army::activity::retreating) continue;
		if(std::ranges::find(fought, army.location) != fought.end()) continue;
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
			fought.push_back(army.location);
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
		fought.push_back(army.location);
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

// Rebel factions from unrest (eu4.exe rebelfaction.cpp, province.cpp, revolts.cpp; docs/EU4_DECOMPILED_RULES.md "Rebel
// factions: progress and uprisings"). Fixed point as eu4.exe holds it: 1000 = 1.0.
// Mercator's own stand-ins, not traced:
// - Every province's faction is worked out at the month tick (eu4.exe: in each province's monthly update).
// - A faction left with no provinces ends, with its progress.
// - CalcNationalismTag's choice among several tags is not decoded: the first by country index.
// Not here: the per-country block of the rise (gamestate +0x1d48 with BANKRUPTCY_DURATION), foreign support
// (SUPPORT_REBELS_EFFECT, rebel_support_efficiency), provoking a revolt, the player's REVOLT message and "revolt" sound.

// A province's unrest in thousandths (FUN_140a07320; preview_province_unrest).
inline int64_t preview_unrest_milli(preview_catalog const& catalog, uint16_t p) {
	return std::llround(preview_province_unrest(catalog, p).total * 1000.0);
}

// CalcNationalismTag (FUN_140a91470): the country nationalists of province p fight for, 0 when none. The candidates,
// never the owner, its overlord or REB:
// - when the province's culture is not the owner's primary culture, the existing countries of that culture (the
//   gamestate's per-culture list +0x2628) whose capital is on the province's continent (+0x560);
// - the countries with a core on the province.
// Each must have a primary culture in the province culture's group: 10,000, +50,000 for the culture's own `primary` tag,
// +10,000 when it exists, +100,000 for the province's culture (else +50,000 for its group), +100,000 for the province's
// religion (else +50,000 for its group), +200,000 for a core on it, +99,000 when it is its capital. The highest wins,
// the first on a tie, and only when the candidate's revolt trigger (common/revolt_triggers, country +0x2190) holds for
// the province (undecided counts as not holding).
inline unsigned preview_nationalism_tag(preview_catalog const& catalog, uint16_t p) {
	auto const& profile = catalog.province_profiles[p];
	auto const& culture = profile.culture_key;
	if(culture.empty()) return 0;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner >= catalog.countries.size()) return 0;
	const unsigned overlord = catalog.countries[owner].overlord;
	std::vector<unsigned> candidates;
	const auto add = [&](unsigned id) {
		if(!id || id >= catalog.countries.size() || id == owner || id == overlord || id == catalog.rebel_country) return;
		if(std::ranges::find(candidates, id) == candidates.end()) candidates.push_back(id);
	};
	if(culture != catalog.countries[owner].culture_key)
		for(unsigned id = 1; id < catalog.countries.size(); ++id) {
			auto const& k = catalog.countries[id];
			if(k.owned && k.culture_key == culture && k.capital && k.capital < catalog.province_profiles.size() &&
					catalog.province_profiles[k.capital].continent_key == profile.continent_key) add(id);
		}
	for(const auto id : profile.core_countries) add(id);
	const auto group = catalog.culture_group_of(culture);
	const auto religion_group = catalog.religion_group_of(profile.religion_key);
	const auto primary = catalog.culture_primary_tags.find(culture);
	unsigned best = 0;
	int64_t best_score = 0;
	for(const auto id : candidates) {
		auto const& k = catalog.countries[id];
		if(group.empty() || catalog.culture_group_of(k.culture_key) != group) continue;
		int64_t score = 10000;
		if(primary != catalog.culture_primary_tags.end() && primary->second == k.tag) score += 50000;
		if(k.owned) score += 10000;
		score += k.culture_key == culture ? 100000 : 50000;
		if(k.religion_key == profile.religion_key) score += 100000;
		else if(!religion_group.empty() && catalog.religion_group_of(k.religion_key) == religion_group) score += 50000;
		if(std::ranges::find(profile.core_countries, id) != profile.core_countries.end()) score += 200000;
		if(k.capital == p) score += 99000;
		if(score <= best_score) continue;
		if(const auto trigger = catalog.revolt_triggers.find(k.tag); trigger != catalog.revolt_triggers.end() && trigger->second.first < catalog.event_documents.size()) {
			const preview_trigger_scope scope{&catalog, owner, int((catalog.start_days + int(catalog.today)) / 365), p, owner};
			if(preview_eval_trigger(*catalog.event_documents[trigger->second.first], trigger->second.second, scope) != true) continue;
		}
		best_score = score;
		best = id;
	}
	return best;
}

// GetMostLikelyRebel's weight for type t (FUN_140a93950): spawn_chance's `factor` times the factor of each modifier
// whose triggers all hold, in order, in thousandths; a product of 0 ends it, and past 1,000,000 it is 300,000.
inline int64_t preview_rebel_spawn_weight(preview_catalog const& catalog, preview_catalog::rebel_type_entry const& t, preview_trigger_scope const& scope) {
	if(!t.spawn_chance || t.document >= catalog.event_documents.size()) return 0;
	auto const& doc = *catalog.event_documents[t.document];
	const auto milli = [](std::string const& v) { return int64_t(std::llround(std::atof(v.c_str()) * 1000.0)); };
	int64_t w = 0;
	for(auto f = doc.nodes[t.spawn_chance].first_child; f; f = doc.nodes[f].next_sibling)
		if(!doc.nodes[f].block && doc.nodes[f].key == "factor") w = milli(doc.nodes[f].value);
	for(auto f = doc.nodes[t.spawn_chance].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(!n.block || n.key != "modifier") continue;
		int64_t factor = 1000;
		for(auto m = n.first_child; m; m = doc.nodes[m].next_sibling)
			if(!doc.nodes[m].block && doc.nodes[m].key == "factor") factor = milli(doc.nodes[m].value);
		if(preview_eval_trigger(doc, f, scope) == true) w = factor * w / 1000;
		if(w == 0) return 0;
		if(w > 1000000000 || w < -300000) return 300000000;
	}
	return w;
}

// The rebel type province p's unrest feeds (GetMostLikelyRebel) and its faction key: the target tag for
// defection = nation_rebel_tag, the province's religion for defection = religion, else empty. Type -1 for none.
struct preview_revolt_pick { int type = -1; std::string key; };
inline preview_revolt_pick preview_most_likely_rebel(preview_catalog const& catalog, uint16_t p) {
	preview_revolt_pick best;
	const unsigned owner = catalog.owners[p];
	const preview_trigger_scope scope{&catalog, owner, int((catalog.start_days + int(catalog.today)) / 365), p, owner, 0, 0, p};
	int64_t best_weight = 0;
	unsigned tag = 0;
	bool tag_known = false;
	for(size_t k = 0; k < catalog.rebel_types.size(); ++k) {
		auto const& t = catalog.rebel_types[k];
		if(t.nationalist || t.defection == 1) {
			if(!tag_known) { tag = preview_nationalism_tag(catalog, p); tag_known = true; }
			if(!tag) continue; // "Will not spawn at all if there is no suitable tag"
		}
		const int64_t w = preview_rebel_spawn_weight(catalog, t, scope);
		if(w <= best_weight) continue; // the earlier type keeps a tie
		best_weight = w;
		best.type = int(k);
		best.key = t.defection == 1 ? catalog.countries[tag].tag : t.defection == 2 ? catalog.province_profiles[p].religion_key : std::string{};
	}
	return best;
}

// The monthly chance, per mille, that a faction's progress rises (FUN_140aa6f60).
inline int preview_revolt_chance(preview_catalog const& catalog, preview_catalog::revolt_faction_entry const& f, std::vector<int64_t> const& unrest) {
	if(!f.country || f.country >= catalog.countries.size()) return 0;
	auto const& c = catalog.countries[f.country];
	const auto milli = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	const int64_t factor = milli(catalog.defines.get("NCountry.UNREST_REVOLT_FACTOR", 0.5));
	int64_t sum = 0;
	for(const auto p : f.provinces)
		if(p < unrest.size() && catalog.owners[p] == f.country && unrest[p] > 0) sum += factor * unrest[p] / 1000;
	int64_t g = std::max<int64_t>(500, 2000 - sum * 1000 / 25000) * sum / 1000;
	if(const int64_t over = milli(c.overextension); over > 1000) g = (over * 2 + 1000) * g / 1000;
	g = std::max<int64_t>(0, g);
	return int(std::min<int64_t>(750, g * 1000 / 100000));
}

// The regiments of a faction's uprising and the provinces it rises in (FUN_140a85120), sorted by unrest.
inline int preview_uprising_size(preview_catalog const& catalog, size_t faction, std::vector<uint16_t>& provinces) {
	auto const& f = catalog.revolt_factions[faction];
	auto const& c = catalog.countries[f.country];
	const auto milli = [](double v) { return int64_t(std::llround(v * 1000.0)); };
	int64_t total = milli(catalog.defines.get("NCountry.REVOLT_SIZE_BASE", 5.0)) / 1000 * 1000;
	std::vector<std::pair<int64_t, uint16_t>> by_unrest;
	for(const auto p : f.provinces) {
		if(catalog.owners[p] != f.country) continue;
		if(std::ranges::any_of(catalog.sieges, [&](auto const& s) { return s.province == p; })) continue;
		const int64_t u = preview_unrest_milli(catalog, p);
		if(u <= 0) continue;
		by_unrest.push_back({u, p});
		total += preview_rebel_size_milli(catalog, p, 1000, true);
	}
	std::ranges::stable_sort(by_unrest, {}, &std::pair<int64_t, uint16_t>::first);
	provinces.clear();
	for(auto const& [u, p] : by_unrest) provinces.push_back(p);
	total = total * (int64_t(c.tech[2]) * milli(catalog.defines.get("NCountry.REVOLT_TECH_IMPACT", .03)) + 1000) / 1000;
	return int(total / 1000 + (total % 1000 > 0 ? 1 : 0));
}

// An uprising (FUN_140a85650): the recent_uprising modifier on its provinces, then armies in the most developed of them
// (with a random part) until the regiments are spent; progress goes back to 0.
// The humans' messages from changes in their state (interface/messagetypes.txt, localisation <TYPE>_LOG):
// - DECLWAR "$AGRESSOR$ started the $WAR$ against us!" for a new war the human defends as its leader;
// - WEDECLWAR "We started the $WAR$ against $DEFENDER$." for one it leads as attacker;
// - WEMILALLHONOUR "We joined $ACTOR$ in a war against $TARGETLIST$." for a war it joins not as a leader (ACTOR its
//   side's leader, TARGETLIST the other side's); MILALLHONOUR "$RECIPIENT$ joined our war against $TARGETLIST$." for a
//   country joining its side of a war it leads;
// - ENDOFWARPOPUP "$RECIPIENT$ is now at peace with $ACTOR$." when a war it was in has ended (RECIPIENT the human,
//   ACTOR the other side's leader);
// - STABINCREASE / STABDROP when its stability rises or falls.
// EU4 writes these where each change happens; Mercator compares each day with the day before, so a change undone the
// same day is not logged.
inline void preview_log_state_messages(preview_catalog& catalog) {
	const auto name = [&](unsigned id) { return id && id < catalog.countries.size() ? catalog.countries[id].name : std::wstring{}; };
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		if(!preview_human(catalog, id, catalog.player)) {
			if(!catalog.message_memory.empty()) catalog.message_memory.erase(id);
			continue;
		}
		auto& memory = catalog.message_memory[id];
		std::vector<preview_catalog::log_war> wars;
		for(auto const& war : catalog.wars) {
			const bool attacker = std::ranges::find(war.attackers, id) != war.attackers.end();
			if(!attacker && std::ranges::find(war.defenders, id) == war.defenders.end()) continue;
			auto const& other = attacker ? war.defenders : war.attackers;
			auto const& side = attacker ? war.attackers : war.defenders;
			const unsigned enemy = other.empty() ? 0u : other.front();
			wars.push_back({war.name, enemy, side});
			if(!memory.known) continue;
			const auto before = std::ranges::find(memory.wars, war.name, &preview_catalog::log_war::name);
			if(before != memory.wars.end()) {
				// Joiners on the side the human leads.
				if(!side.empty() && side.front() == id)
					for(const auto joined : side)
						if(joined != id && std::ranges::find(before->side, joined) == before->side.end()) {
							std::wstring text = preview_localised(catalog, "MILALLHONOUR_LOG");
							preview_log_message(catalog, id, "MILALLHONOUR", std::move(text), 0, {{L"$RECIPIENT$", name(joined)}, {L"$TARGETLIST$", name(enemy)}, {L"$VERSUS$", name(enemy)}}, joined);
						}
				continue;
			}
			if(!side.empty() && side.front() != id) {
				std::wstring text = preview_localised(catalog, "WEMILALLHONOUR_LOG");
				preview_log_message(catalog, id, "WEMILALLHONOUR", std::move(text), 0, {{L"$ACTOR$", name(side.front())}, {L"$TARGETLIST$", name(enemy)}, {L"$VERSUS$", name(enemy)}}, side.front());
			} else if(!war.attackers.empty() && war.attackers.front() == id) {
				std::wstring text = preview_localised(catalog, "WEDECLWAR_LOG");
				preview_log_message(catalog, id, "WEDECLWAR", std::move(text), 0, {{L"$WAR$", war.name}, {L"$DEFENDER$", name(war.defenders.empty() ? 0u : war.defenders.front())}}, war.defenders.empty() ? 0u : war.defenders.front());
			} else if(!war.defenders.empty() && war.defenders.front() == id) {
				std::wstring text = preview_localised(catalog, "DECLWAR_LOG");
				preview_log_message(catalog, id, "DECLWAR", std::move(text), 0, {{L"$WAR$", war.name}, {L"$AGRESSOR$", name(war.attackers.empty() ? 0u : war.attackers.front())}}, war.attackers.empty() ? 0u : war.attackers.front());
			}
		}
		const double stability = catalog.countries[id].stability;
		if(memory.known) {
			for(auto const& war : memory.wars)
				if(std::ranges::find(wars, war.name, &preview_catalog::log_war::name) == wars.end()) {
					std::wstring text = preview_localised(catalog, "ENDOFWARPOPUP_LOG");
					preview_log_message(catalog, id, "ENDOFWARPOPUP", std::move(text), 0, {{L"$RECIPIENT$", name(id)}, {L"$ACTOR$", name(war.other)}}, war.other);
				}
			if(stability > memory.stability) preview_log_message(catalog, id, "STABINCREASE", preview_localised(catalog, "STABINCREASE_LOG"), 0);
			else if(stability < memory.stability) preview_log_message(catalog, id, "STABDROP", preview_localised(catalog, "STABDROP_LOG"), 0);
		}
		memory = {true, stability, std::move(wars)};
	}
}
// A faction's name (<type>_name, "$COUNTRY$ Noble Rebels"): $COUNTRY$ the country's adjective, $INDEP$ the target
// tag's (nationalists), $RELIGION$ and $HERETIC$ the faction's religion (its key, else the country's), $CULTURE$ the
// country's culture. Falls back to <type>_title, then the key.
inline std::wstring preview_rebel_faction_name(preview_catalog const& catalog, uint16_t type, unsigned country, std::string const& key) {
	if(type >= catalog.rebel_types.size()) return {};
	auto const& t = catalog.rebel_types[type];
	std::wstring text = preview_localised(catalog, t.key + "_name");
	if(text.empty()) text = preview_localised(catalog, t.key + "_title");
	if(text.empty()) return std::wstring(t.key.begin(), t.key.end());
	auto const* c = country < catalog.countries.size() ? &catalog.countries[country] : nullptr;
	preview_replace_token(text, L"$COUNTRY$", c ? c->adjective : std::wstring{});
	if(text.find(L"$INDEP$") != std::wstring::npos) {
		const auto target = catalog.tag_index.find(key);
		preview_replace_token(text, L"$INDEP$", target != catalog.tag_index.end() && target->second < catalog.countries.size() ? catalog.countries[target->second].adjective : std::wstring{});
	}
	const std::string religion = t.defection == 2 && !key.empty() ? key : c ? c->religion_key : std::string{};
	const auto faith = catalog.religion_names.find(religion);
	const std::wstring faith_name = faith == catalog.religion_names.end() ? std::wstring(religion.begin(), religion.end()) : faith->second;
	preview_replace_token(text, L"$RELIGION$", faith_name);
	preview_replace_token(text, L"$HERETIC$", faith_name);
	if(c) {
		const auto culture = catalog.culture_labels.find(c->culture_key);
		preview_replace_token(text, L"$CULTURE$", culture == catalog.culture_labels.end() ? std::wstring{} : culture->second);
	}
	return text;
}
inline void preview_uprising(preview_catalog& catalog, size_t faction, std::mt19937& dice) {
	std::vector<uint16_t> provinces;
	int remaining = preview_uprising_size(catalog, faction, provinces);
	auto const f = catalog.revolt_factions[faction];
	uint16_t first_province = 0;
	const int months = int(catalog.defines.get("NCountry.RECENT_UPRISING_IN_MONTHS", 120.0));
	if(const auto found = catalog.named_modifiers.find("recent_uprising"); found != catalog.named_modifiers.end())
		for(const auto p : provinces) {
			auto& profile = catalog.province_profiles[p];
			const preview_day until = preview_day(std::min<int64_t>(INT_MAX, int64_t(catalog.today) + int64_t(months) * 30));
			if(const auto existing = std::ranges::find(profile.event_modifiers, std::string("recent_uprising"), &preview_province_profile::timed_modifier::name); existing != profile.event_modifiers.end())
				existing->until = until;
			else {
				profile.event_modifiers.push_back({"recent_uprising", until});
				preview_apply_province_modifiers(catalog, p, found->second, 1.0);
			}
		}
	const int64_t base = std::llround(catalog.defines.get("NCountry.REVOLT_SIZE_BASE", 5.0) * 1000.0);
	int faction_id = 0;
	while(remaining > 0 && !provinces.empty()) {
		size_t pick = SIZE_MAX;
		int64_t best = 0;
		for(size_t i = 0; i < provinces.size(); ++i) {
			auto const& d = catalog.province_profiles[provinces[i]].development;
			int64_t score = std::llround(d[0] * 1000.0) + std::llround(d[1] * 1000.0) + std::llround(d[2] * 1000.0);
			if(const int64_t half = score / 2000; half > 0) score += int64_t(dice() % uint32_t(half)) * 1000; // revolts.cpp line 0x95
			if(pick == SIZE_MAX || best < score) { best = score; pick = i; }
		}
		const uint16_t p = provinces[pick];
		if(!first_province) first_province = p;
		provinces.erase(provinces.begin() + ptrdiff_t(pick));
		int size = preview_rebel_size(catalog, p, 3000, false);
		if(provinces.empty() || int64_t(remaining - size) * 1000 < base) size = remaining;
		const size_t army = preview_raise_rebels(catalog, p, f.type, size, std::string{}, std::string{}, false, faction_id);
		if(army != SIZE_MAX && !faction_id) faction_id = catalog.armies[army].rebel_faction;
		remaining -= size;
	}
	if(preview_rebel_trace())
		std::fprintf(stderr, "rebels rise day=%d %s %s key=%s\n", int(catalog.today), catalog.countries[f.country].tag.c_str(),
			catalog.rebel_types[f.type].key.c_str(), f.key.c_str());
	catalog.revolt_factions[faction].progress = 0;
	// The player is told (REVOLT message, "revolt" sound): counted here, heard through preview_state_sound; the message
	// (REVOLT_LOG, "$REBELS$ are revolting in $PROV$!") goes to the log, the province the first army's.
	if(catalog.uprisings.size() < catalog.countries.size()) catalog.uprisings.resize(catalog.countries.size());
	if(f.country < catalog.uprisings.size()) ++catalog.uprisings[f.country];
	if(preview_human(catalog, f.country, catalog.player)) {
		const uint16_t at = first_province;
		std::wstring text = preview_localised(catalog, "REVOLT_LOG");
		preview_log_message(catalog, f.country, "REVOLT", std::move(text), at, {{L"$REBELS$", preview_rebel_faction_name(catalog, f.type, f.country, f.key)}, {L"$PROV$", at < catalog.province_labels.size() ? catalog.province_labels[at] : std::wstring{}}});
	}
}

// Monthly: each province's faction (CalculateRevoltRebelFaction FUN_140a255d0), then each faction's progress
// (FUN_140a9afa0, from the country update FUN_1402f36c0), countries in order and their factions in order.
inline void preview_revolts_month(preview_catalog& catalog, std::mt19937& dice) {
	if(catalog.rebel_types.empty()) return;
	preview_find_rebel_country(catalog);
	const size_t provinces = std::min(catalog.owners.size(), catalog.province_profiles.size());
	catalog.province_revolt_faction.resize(provinces, 0);
	std::vector<int64_t> unrest(provinces, 0);
	std::vector<unsigned> anew;
	for(size_t p = 1; p < provinces; ++p) {
		const unsigned owner = catalog.owners[p];
		if(!owner || owner == catalog.rebel_country) { catalog.province_revolt_faction[p] = 0; continue; }
		unrest[p] = preview_unrest_milli(catalog, uint16_t(p));
		const uint32_t cur = catalog.province_revolt_faction[p];
		// A province stays in a faction past 20% while its unrest is not negative; REB-held provinces keep theirs.
		if(cur && cur <= catalog.revolt_factions.size() && catalog.revolt_factions[cur - 1].country == owner &&
				((unrest[p] >= 0 && catalog.revolt_factions[cur - 1].progress > 20000) ||
				(p < catalog.controllers.size() && catalog.controllers[p] == catalog.rebel_country)))
			continue;
		anew.push_back(unsigned(p));
	}
	// MERCATOR_TRACE_REBELS: once, the triggers spawn_chance leaves undecided over all provinces and types.
	if(static bool audited = false; preview_rebel_trace() && !audited) {
		audited = true;
		std::unordered_map<std::string, size_t> undecided;
		preview_undecided_keys = &undecided;
		for(const auto p : anew) {
			const preview_trigger_scope scope{&catalog, catalog.owners[p], int((catalog.start_days + int(catalog.today)) / 365), uint16_t(p), catalog.owners[p], 0, 0, uint16_t(p)};
			for(auto const& t : catalog.rebel_types) preview_rebel_spawn_weight(catalog, t, scope);
		}
		preview_undecided_keys = nullptr;
		std::vector<std::pair<size_t, std::string>> rows;
		for(auto const& [k, n] : undecided) rows.push_back({n, k});
		std::ranges::sort(rows, std::greater<>{});
		for(auto const& [n, k] : rows) std::fprintf(stderr, "revolts undecided %s %zu\n", k.c_str(), n);
	}
	// The picks only read the game, so they run on all cores; they are applied in province order.
	std::vector<preview_revolt_pick> picks(anew.size());
	std::vector<size_t> slots(anew.size());
	std::iota(slots.begin(), slots.end(), size_t(0));
	std::for_each(std::execution::par, slots.begin(), slots.end(), [&](size_t i) { picks[i] = preview_most_likely_rebel(catalog, uint16_t(anew[i])); });
	std::unordered_map<std::string, uint32_t> index;
	const auto name = [](unsigned country, int type, std::string const& key) { return std::to_string(country) + '|' + std::to_string(type) + '|' + key; };
	for(size_t i = 0; i < catalog.revolt_factions.size(); ++i) {
		auto const& f = catalog.revolt_factions[i];
		index.emplace(name(f.country, f.type, f.key), uint32_t(i + 1));
	}
	for(size_t i = 0; i < anew.size(); ++i) {
		const auto p = anew[i];
		if(picks[i].type < 0) { catalog.province_revolt_faction[p] = 0; continue; }
		const auto [at, made] = index.emplace(name(catalog.owners[p], picks[i].type, picks[i].key), uint32_t(catalog.revolt_factions.size() + 1));
		if(made) catalog.revolt_factions.push_back({uint16_t(picks[i].type), catalog.owners[p], picks[i].key, 0, {}});
		catalog.province_revolt_faction[p] = at->second;
	}
	// The factions' province lists; a faction with none ends. Ordered by country, then by age.
	for(auto& f : catalog.revolt_factions) f.provinces.clear();
	for(size_t p = 1; p < provinces; ++p)
		if(const auto at = catalog.province_revolt_faction[p]; at) catalog.revolt_factions[at - 1].provinces.push_back(uint16_t(p));
	std::vector<uint32_t> order(catalog.revolt_factions.size());
	std::iota(order.begin(), order.end(), uint32_t(0));
	std::ranges::stable_sort(order, {}, [&](uint32_t i) { return catalog.revolt_factions[i].country; });
	std::vector<uint32_t> renumber(catalog.revolt_factions.size(), 0);
	std::vector<preview_catalog::revolt_faction_entry> kept;
	for(const auto i : order) {
		if(catalog.revolt_factions[i].provinces.empty()) continue;
		kept.push_back(std::move(catalog.revolt_factions[i]));
		renumber[i] = uint32_t(kept.size());
	}
	catalog.revolt_factions = std::move(kept);
	for(auto& at : catalog.province_revolt_faction) at = at ? renumber[at - 1] : 0;
	// Progress (FUN_140a9afa0): not on the start date.
	if(catalog.today == 0) return;
	const int step = int(std::llround(catalog.defines.get("NCountry.UPRISING_INCREASE", 10.0))) * 1000;
	// No progress for an AI country within NEconomy.BANKRUPTCY_DURATION years of its last bankruptcy (country +0xe00),
	// when the game has a human player: the gamestate's per-country table +0x1d48 (non-zero for players) is non-empty
	// and the country's entry is 0. Falling progress still applies.
	const bool any_human = catalog.player || std::ranges::any_of(catalog.humans, [](auto h) { return h != 0; });
	const int bankrupt_days = int(catalog.defines.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0);
	for(auto& f : catalog.revolt_factions) {
		if(f.country >= catalog.countries.size() || !catalog.countries[f.country].owned) continue;
		const int chance = preview_revolt_chance(catalog, f, unrest);
		const int r = int(dice() % 1000u); // rebelfaction.cpp line 0x611
		auto const& k = catalog.countries[f.country];
		const bool blocked = any_human && !preview_human(catalog, f.country, catalog.player) && k.last_bankruptcy != INT_MIN &&
			int(catalog.today) - k.last_bankruptcy <= bankrupt_days;
		if(chance > r && !blocked) f.progress = std::min(100000, f.progress + step);
		else if(chance < 1) f.progress = std::max(0, f.progress - step);
	}
	if(preview_rebel_trace()) {
		size_t best = SIZE_MAX;
		int best_chance = -1, positive = 0;
		for(size_t i = 0; i < catalog.revolt_factions.size(); ++i) {
			const int chance = preview_revolt_chance(catalog, catalog.revolt_factions[i], unrest);
			positive += chance > 0;
			if(chance > best_chance) { best_chance = chance; best = i; }
		}
		int top = 0;
		for(auto const& f : catalog.revolt_factions) top = std::max(top, f.progress);
		std::fprintf(stderr, "revolts month day=%d factions=%zu with_chance=%d top_progress=%d", int(catalog.today), catalog.revolt_factions.size(), positive, top / 1000);
		if(best != SIZE_MAX) {
			auto const& f = catalog.revolt_factions[best];
			std::fprintf(stderr, " best=%s %s %d/1000 provinces=%zu progress=%d", catalog.countries[f.country].tag.c_str(), catalog.rebel_types[f.type].key.c_str(),
				best_chance, f.provinces.size(), f.progress / 1000);
		}
		std::fputc('\n', stderr);
	}
}

// Daily (FUN_140a86000, from the country day update FUN_1402ee280): a faction at 100% with unrest in its provinces
// (FUN_140aa7230) rises.
inline void preview_revolts_day(preview_catalog& catalog, std::mt19937& dice) {
	for(size_t i = 0; i < catalog.revolt_factions.size(); ++i) {
		auto const& f = catalog.revolt_factions[i];
		if(f.progress < 100000 || f.country >= catalog.countries.size() || f.country == catalog.rebel_country || !catalog.countries[f.country].owned) continue;
		int64_t unrest = 0;
		for(const auto p : f.provinces)
			if(catalog.owners[p] == f.country) unrest += std::max<int64_t>(0, preview_unrest_milli(catalog, p) * 1000 / 100000);
		if(unrest > 0) preview_uprising(catalog, i, dice);
	}
}

} // namespace
} // namespace extension
