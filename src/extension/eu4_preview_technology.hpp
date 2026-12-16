#pragma once
// Researching technology (eu4.exe FUN_140b6dc60, the cost multiplier behind the technology view's tooltip).
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include <cmath>
#include <algorithm>
#include <array>

namespace extension {
namespace {
// Whether an institution has appeared in the world: it has spawned (eu4_preview_institutions.hpp; the game's flag at
// gamestate +0x22a0), or, before the institutions are started, some country has embraced it.
inline bool preview_institution_present(preview_catalog const& catalog, std::string const& key) {
	if(catalog.institutions_started)
		if(const auto at = std::ranges::find(catalog.institution_keys, key); at != catalog.institution_keys.end()) {
			const auto k = size_t(at - catalog.institution_keys.begin());
			return k < catalog.institution_spawned.size() && catalog.institution_spawned[k];
		}
	for(auto const& c : catalog.countries)
		if(c.owned && std::ranges::find(c.institutions, key) != c.institutions.end()) return true;
	return false;
}
// The cost multiplier of a country's next level in a tree (0 adm, 1 dip, 2 mil), as FUN_140b6dc60 sums it (1000 = 1.0):
// 1 + the tree's cost modifier (adm/dip/mil_tech_cost_modifier) + technology_cost (modifier 0x76) + all_power_cost (0x96)
// + each `expects_institution` of the next level whose institution is present but not embraced (FUN_140b6d970)
// + TECH_TIME_COST (0.3) x (level year - START_DATE year) / (END_DATE year - START_DATE year)
// + TECH_AHEAD_OF_TIME (0.1) per year the level's year is still ahead
// + the spy-network bonus of a neighbour ahead in the tree (down to SPY_NETWORK_TECH_EFFECT_MAX -0.3; no spy networks in
//   Mercator, so 0); at least 0.05.
struct preview_technology_cost_terms { double total = 0, institutions = 0, time = 0, ahead = 0, modifiers = 0; };
inline preview_technology_cost_terms preview_technology_cost_multiplier(preview_catalog const& catalog, unsigned country, size_t tree, int year) {
	preview_technology_cost_terms terms;
	if(country >= catalog.countries.size() || tree > 2) return terms;
	auto const& c = catalog.countries[country];
	auto const& levels = catalog.technologies[tree];
	const unsigned next = c.tech[tree] + 1;
	if(next >= levels.size()) return terms;
	static constexpr std::array<char const*, 3> category{"adm_tech_cost_modifier", "dip_tech_cost_modifier", "mil_tech_cost_modifier"};
	terms.modifiers = preview_country_modifier(c, category[tree]) + preview_country_modifier(c, "technology_cost") +
		preview_country_modifier(c, "all_power_cost");
	for(auto const& [institution, penalty] : levels[next].expects_institution)
		if(std::ranges::find(c.institutions, institution) == c.institutions.end() && preview_institution_present(catalog, institution))
			terms.institutions += penalty;
	constexpr int start_year = 1444, end_year = 1821; // START_DATE 1444.11.11, END_DATE 1821.1.2
	terms.time = 0.3 * double(levels[next].year - start_year) / double(end_year - start_year);
	terms.ahead = levels[next].year > year ? 0.1 * double(levels[next].year - year) : 0.0;
	terms.total = std::max(0.05, 1.0 + terms.modifiers + terms.institutions + terms.time + terms.ahead);
	return terms;
}
// Monarch power for the next level: PS_ADVANCE_TECH (600) x the multiplier, whole points.
inline double preview_technology_cost(preview_catalog const& catalog, unsigned country, size_t tree, int year) {
	const auto terms = preview_technology_cost_multiplier(catalog, country, tree, year);
	return terms.total > 0 ? std::floor(catalog.defines.get("NCountry.PS_ADVANCE_TECH", 600.0) * terms.total) : 0.0;
}
// The neighbour technology bonus (eu4.exe). FUN_14093ba00 builds, for each technology category (the list FUN_14009b240:
// adm, dip, mil), the greatest number of levels another country is ahead (a byte per category, starting at 0) over
// - every country in the game's country list (gamestate +0x1d08, no existence test) of the same technology group
//   (+0x2448), and
// - the countries listed by the capital province's +0x338 group (+0x20 list) of another technology group: not ported,
//   since what that group is (a landmass-like object, compared for "same" in FUN_1402d2520) is not identified.
// FUN_14093d130 (the country's modifier refresh) rebuilds it once two months have passed since it last did (its stamp
// +0x6e2c). FUN_1409373e0 -> FUN_140936f40 then sets, in the country's neighbour-bonus modifier source (+0x3508), each
// category's cost modifier (category +0x58: adm/dip/mil_tech_cost_modifier) to max(lead x NEIGHBOURBONUS,
// NEIGHBOURBONUS_CAP), and yearly_corruption (0xb1) to NEIGHBOURBONUS_CORRUPTION when some lead is 2 or more, else 0.
// Applied here as the change since the last time, like the other monthly modifier terms.
inline void preview_neighbor_tech_month(preview_catalog& catalog) {
	static constexpr std::array<char const*, 3> category{"adm_tech_cost_modifier", "dip_tech_cost_modifier", "mil_tech_cost_modifier"};
	const double bonus = catalog.defines.get("NCountry.NEIGHBOURBONUS", -0.05);
	const double cap = catalog.defines.get("NCountry.NEIGHBOURBONUS_CAP", -0.75);
	const double corruption = catalog.defines.get("NCountry.NEIGHBOURBONUS_CORRUPTION", 0.0);
	for(auto& c : catalog.countries) {
		if(!c.owned) continue;
		if(c.neighbor_tech_months >= 0 && ++c.neighbor_tech_months < 2) continue;
		c.neighbor_tech_months = 0;
		std::array<int, 3> lead{};
		for(auto const& other : catalog.countries) {
			if(&other == &c || other.technology_group_key != c.technology_group_key) continue;
			for(size_t k = 0; k < 3; ++k) lead[k] = std::max(lead[k], int(other.tech[k]) - int(c.tech[k]));
		}
		bool lagging = false;
		for(size_t k = 0; k < 3; ++k) {
			c.neighbor_tech_lead[k] = uint8_t(std::min(lead[k], 255));
			lagging = lagging || c.neighbor_tech_lead[k] > 1;
			const double value = std::max(double(c.neighbor_tech_lead[k]) * bonus, cap);
			if(value != c.neighbor_tech_applied[k]) c.start_modifiers[category[k]] += value - c.neighbor_tech_applied[k];
			c.neighbor_tech_applied[k] = value;
		}
		const double yearly = lagging ? corruption : 0.0;
		if(yearly != c.neighbor_corruption_applied) c.start_modifiers["yearly_corruption"] += yearly - c.neighbor_corruption_applied;
		c.neighbor_corruption_applied = yearly;
	}
}
// A country's land unit of a kind (0 infantry, 1 cavalry, 2 artillery) changes (eu4.exe FUN_140341fd0): its regiments of
// that kind become the new unit, their morale at most NMilitary.UNIT_TYPE_CHANGE_MAX_MORALE (0.51: "Changing a unit type
// will reduce morale to min(UNIT_TYPE_CHANGE_MAX_MORALE, current morale)"), and its queued regiments of the kind are
// built as the new unit.
inline void preview_set_land_unit(preview_catalog& catalog, unsigned country, size_t kind, uint16_t type) {
	if(country >= catalog.countries.size() || kind > 2 || type >= catalog.unit_types.size()) return;
	auto& c = catalog.countries[country];
	if(c.unit_keys[kind] == catalog.unit_types[type].key) return;
	c.unit_keys[kind] = catalog.unit_types[type].key;
	c.units[kind] = catalog.unit_types[type].name;
	auto const& kind_name = catalog.unit_types[type].kind;
	const float cap = float(catalog.defines.get("NMilitary.UNIT_TYPE_CHANGE_MAX_MORALE", 0.51));
	for(auto& army : catalog.armies) {
		if(army.owner != country || army.navy) continue;
		for(auto& unit : army.units)
			if(unit.type < catalog.unit_types.size() && catalog.unit_types[unit.type].kind == kind_name) {
				unit.type = type;
				unit.morale = std::min(unit.morale, cap);
			}
	}
	for(auto& r : catalog.recruitments)
		if(r.owner == country && r.type < catalog.unit_types.size() && catalog.unit_types[r.type].kind == kind_name) r.type = type;
}
// The land units a country fields (eu4.exe FUN_1402e4690): for each kind, among the units its military levels have
// enabled (level by level, in file order) whose unit_type is the country's or none, the one with the highest score
// (FUN_140adafc0: the six morale, fire and shock pips) + 2 when it is one of the country's historical_units (the list at
// country +0xd80); of equal scores the first is kept. Not ported: the units' trigger blocks (+0x88) and the ship kinds
// (scored by hull, cannons and speed; Mercator's AI builds no ships).
// EU4 runs it when the unit type changes (FUN_14032bd80) and with technology copied from an overlord (FUN_1403c7360);
// that the AI also takes it on each military level is inferred from the saves: in the observer run's 1650 save the AI's
// infantry is this pick for 279 of 284 countries, cavalry 259 of 283 and artillery 274 of 279 (the others are units with
// triggers, mostly African cavalry).
inline void preview_ai_pick_units(preview_catalog& catalog, unsigned country) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	static constexpr std::array<std::string_view, 3> kinds{"infantry", "cavalry", "artillery"};
	for(size_t kind = 0; kind < kinds.size(); ++kind) {
		int best_score = -1;
		uint16_t best = uint16_t(catalog.unit_types.size());
		for(unsigned level = 0; level <= c.tech[2] && level < catalog.technologies[2].size(); ++level)
			for(auto const& key : catalog.technologies[2][level].enables) {
				const auto at = std::ranges::lower_bound(catalog.unit_types, key, {}, &preview_unit_type::key);
				if(at == catalog.unit_types.end() || at->key != key || at->kind != kinds[kind]) continue;
				if(!at->unit_type.empty() && at->unit_type != c.unit_type_key) continue;
				int score = 0;
				for(size_t pip = 1; pip < at->pips.size(); ++pip) score += int(at->pips[pip]); // pips[0] is maneuver
				if(std::ranges::find(c.historical_units, key) != c.historical_units.end()) score += 2;
				if(score > best_score) { best_score = score; best = uint16_t(at - catalog.unit_types.begin()); }
			}
		if(best < catalog.unit_types.size()) preview_set_land_unit(catalog, country, kind, best);
	}
}
// A military level's newly enabled units are taken for any kind the country has no unit of yet (FUN_140b6bcf0: a unit of
// the country's unit_type or none, when the current unit of its kind is not valid; land units are otherwise kept). This
// is how the first artillery arrives for a country that chooses its own units.
inline void preview_adopt_new_units(preview_catalog& catalog, unsigned country) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	if(c.tech[2] >= catalog.technologies[2].size()) return;
	for(auto const& key : catalog.technologies[2][c.tech[2]].enables) {
		const auto at = std::ranges::lower_bound(catalog.unit_types, key, {}, &preview_unit_type::key);
		if(at == catalog.unit_types.end() || at->key != key || !at->land()) continue;
		if(!at->unit_type.empty() && at->unit_type != c.unit_type_key) continue;
		const size_t kind = at->kind == "infantry" ? 0 : at->kind == "cavalry" ? 1 : 2;
		if(c.unit_keys[kind].empty()) preview_set_land_unit(catalog, country, kind, uint16_t(at - catalog.unit_types.begin()));
	}
}
// Researches the next level when the country has the power: pays it and adds the level's modifiers. The military level
// is also the country's technology_level (unit choice and maintenance read it).
inline bool preview_research_technology(preview_catalog& catalog, unsigned country, size_t tree, int year) {
	if(country >= catalog.countries.size() || tree > 2) return false;
	auto& c = catalog.countries[country];
	const double cost = preview_technology_cost(catalog, country, tree, year);
	if(cost <= 0 || c.military.power[tree] < cost) return false;
	c.military.power[tree] -= cost;
	const unsigned next = ++c.tech[tree];
	for(auto const& [key, value] : catalog.technologies[tree][next].modifiers) c.start_modifiers[key] += value;
	if(tree == 2) {
		c.technology_level = next;
		preview_adopt_new_units(catalog, country);
	}
	return true;
}
}
}
