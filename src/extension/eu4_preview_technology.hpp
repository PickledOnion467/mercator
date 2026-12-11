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
	if(tree == 2) c.technology_level = next;
	return true;
}
}
}
