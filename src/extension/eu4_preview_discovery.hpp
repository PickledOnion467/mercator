#pragma once
// Discovery: whether a country knows a province (the province's discovered-by bits, +0x5e0), shared by colonisation,
// the diplomatic AI and the aggressive expansion of a peace (eu4_preview_war.hpp).
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include <string>

namespace extension {
namespace {
// Discovery spread (FUN_1409d56a0, per province): a country that has not discovered the province does once
// PROVINCE_DISCOVERY_YEARS_TECHNOLOGY (50) years have passed since a country of its technology group did (province
// +0x5a8 by group), or PROVINCE_DISCOVERY_YEARS_RELIGION (100) since a country of its religion did (+0x5c0 by
// religion; skipped when FUN_14040d2b0 holds, a full-DLC government case taken as false). Rebels, natives and pirates
// are left out. Days stand for eu4.exe's hours (x 0x2238 = 8,760 a year).
inline bool preview_discovery_spread(preview_catalog const& catalog, preview_country const& k, uint16_t p) {
	const int today = int(catalog.today);
	// The defines are read only once a date is found: most provinces have none.
	if(p < catalog.discovery_group_day.size() && !catalog.discovery_group_day[p].empty())
		if(auto it = catalog.discovery_group_day[p].find(k.technology_group_key); it != catalog.discovery_group_day[p].end() &&
				it->second + int(std::min(1e9, catalog.defines.get("NCountry.PROVINCE_DISCOVERY_YEARS_TECHNOLOGY", 50.0) * 365.0)) <= today) return true;
	if(p < catalog.discovery_religion_day.size() && !catalog.discovery_religion_day[p].empty())
		if(auto it = catalog.discovery_religion_day[p].find(k.religion_key); it != catalog.discovery_religion_day[p].end() &&
				it->second + int(std::min(1e9, catalog.defines.get("NCountry.PROVINCE_DISCOVERY_YEARS_RELIGION", 100.0) * 365.0)) <= today) return true;
	return false;
}
inline bool preview_knows_province(preview_catalog const& catalog, unsigned c, uint16_t p) {
	auto const& k = catalog.countries[c];
	auto const& profile = catalog.province_profiles[p];
	for(auto const& who : profile.discovered_by)
		if(who == k.tag || who == k.technology_group_key) return true;
	if(preview_discovery_spread(catalog, k, p)) return true;
	// A country that may explore (may_explore) knows the coast: it stands in for the explorers, whose AI is not traced
	// (the colonial range check that follows keeps it to the coast within reach).
	if(profile.coastal && preview_country_modifier(k, "may_explore") > 0) return true;
	if(p < catalog.neighbors.size())
		for(const auto q : catalog.neighbors[p])
			if(q < catalog.owners.size() && catalog.owners[q] == c) return true;
	return false;
}
}
}
