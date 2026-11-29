#pragma once
// War score, as recovered from eu4.exe (docs/EU4_DECOMPILED_RULES.md, "War score").
#include "eu4_preview_trade.hpp"

namespace extension {
namespace {
// A province's war score cost before the owner-wide scaling (eu4.exe FUN_140a19330), in development points:
//  - WARSCORE_COST_BASE 5, plus development (at most AE_PROVINCE_CAP, 30);
//  - x PEACE_COST_DEMAND_CAPITAL_MULT (1.2) for the owner's capital;
//  - + the province's trade power / 5;
//  - + 20% per building;
//  - + GREAT_PROJECT_WARSCORE_COST_MODIFIER (33%) per great project (Mercator has none);
//  - - autonomy x AUTONOMY_WARSCORE_COST_MODIFIER (0.33) (Mercator's autonomy is 0 at the start);
//  - -75% for a colony (none at the start).
// The game then scales every province of one owner by the same factor (0.1, or more for owners of under 10 provinces),
// which cancels in the shares below. The game counts only buildings with one flag set (offset 0x6b, not identified):
// Mercator counts every building.
inline double preview_province_war_cost(preview_catalog const& catalog, uint16_t p) {
	if(p >= catalog.province_profiles.size() || p >= catalog.owners.size()) return 0;
	auto const& profile = catalog.province_profiles[p];
	if(profile.kind != preview_province_kind::land || !catalog.owners[p]) return 0;
	double cost = 5.0 + std::min(30.0, double(profile.development[0] + profile.development[1] + profile.development[2]));
	const auto owner = catalog.owners[p];
	if(owner < catalog.countries.size() && catalog.countries[owner].capital == p) cost *= 1.2;
	cost += preview_province_trade_power(catalog, p) / 5.0;
	cost += cost * double(profile.buildings.size()) / 5.0;
	return cost;
}
// A country's total war score value (eu4.exe FUN_14036ed30): the costs of its provinces. The game sums only provinces
// sharing one field with the capital (offset 0x560, not identified; Mercator sums all owned provinces).
inline double preview_country_war_value(preview_catalog const& catalog, unsigned country) {
	double total = 0;
	for(size_t p = 1; p < catalog.owners.size(); ++p)
		if(catalog.owners[p] == country) total += preview_province_war_cost(catalog, uint16_t(p));
	return total;
}
// A province's war score, in percent: its cost / its owner's total x 100 (eu4.exe FUN_140a192c0).
inline double preview_province_war_score(preview_catalog const& catalog, uint16_t p) {
	if(p >= catalog.owners.size() || !catalog.owners[p]) return 0;
	const double total = preview_country_war_value(catalog, catalog.owners[p]);
	return total > 0 ? 100.0 * preview_province_war_cost(catalog, p) / total : 0;
}
// War score from occupation, in percent, of `against`'s provinces held by `by` or its side (eu4.exe FUN_14036ed30:
// occupied cost / total cost x 100).
inline double preview_occupation_war_score(preview_catalog const& catalog, unsigned against, std::vector<unsigned> const& by) {
	const double total = preview_country_war_value(catalog, against);
	if(total <= 0) return 0;
	double held = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p)
		if(catalog.owners[p] == against && std::ranges::find(by, catalog.controllers[p]) != by.end())
			held += preview_province_war_cost(catalog, uint16_t(p));
	return 100.0 * held / total;
}
}
}
