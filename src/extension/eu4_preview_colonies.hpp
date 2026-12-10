#pragma once
// Colonisation (docs/EU4_AI_TRACE.md "Colonisation, mapped").
//
// - Range (FUN_1403518f0, DISTANCE_TO_COLONY): the distance from the country's nearest coastal province with a port
//   that it owns, controls and cores (+0x958 & 0x10, +0x550, core list +0x490; not blockaded, +0x958 & 0x40) must be
//   within its colonial range (FUN_140350150: the technology's range x (1 + the percentage range modifier)). The ports of colonial subjects (+0x1a18, flag
//   +0x145) also count (not modelled) and so does the capital's area case (+0x338, not identified).
// - The colonist (vtable 141c4b5f0, update FUN_140254df0) travels FUN_140352c10 days: COLONIST_TIME (0.3) x (distance
//   + 1) x max(0.1, 1 + envoy_travel_time (modifier 0xb9)) + 1, then founds the colony with INITIAL_REGULAR_COLONY (10) settlers.
// - Each month (FUN_1409f35c0, the province update): + the colonial growth (FUN_1409f8720: global_colonial_growth,
//   which holds the technologies', + local_colonial_growth; taken at full colonial maintenance, the setting +0xe14 at
//   1000, so neither the split nor COLONIAL_GROWTH_PENALTY applies), and while the colonist works a roll (% 1000) below
//   the settler chance (colonist_placement_chance) adds REGULAR_COLONY_GROWTH (25). At 1,000 settlers the province is
//   the colonist's country's (FUN_140a09410), with its core and, by
//   USE_COLONIZER_RELIGION_ON_COLONY_COMPLETION_WITH_COLONIST, its religion.
// Not traced, each noted in the report: the AI's choice of target (taken: the nearest province in range), discovery
// beyond the history's discovered_by, the land next to owned provinces and the coast for countries with may_explore
// (explorers are not modelled), the natives (size,
// ferocity, uprisings), the colony's monthly cost, and ownership while the colony grows (Mercator hands the province
// over at completion).
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace extension {
namespace {
inline bool preview_knows_province(preview_catalog const& catalog, unsigned c, uint16_t p) {
	auto const& k = catalog.countries[c];
	auto const& profile = catalog.province_profiles[p];
	for(auto const& who : profile.discovered_by)
		if(who == k.tag || who == k.technology_group_key) return true;
	// A country that may explore (may_explore) knows the coast: it stands in for the explorers, whose AI is not traced
	// (the colonial range check that follows keeps it to the coast within reach).
	if(profile.coastal && preview_country_modifier(k, "may_explore") > 0) return true;
	if(p < catalog.neighbors.size())
		for(const auto q : catalog.neighbors[p])
			if(q < catalog.owners.size() && catalog.owners[q] == c) return true;
	return false;
}
// The month's colonisation. Returns the provinces that changed owner.
inline std::vector<uint16_t> preview_ai_colonies_month(preview_catalog& catalog, unsigned player, glm::vec2 map_size, std::mt19937& dice) {
	static const bool debug = std::getenv("MERCATOR_AI_COLONY_DEBUG") != nullptr;
	std::vector<uint16_t> changed;
	const size_t n = std::min({catalog.owners.size(), catalog.province_profiles.size(), catalog.water_province.size(), catalog.impassable.size()});
	// Colonies grow.
	for(auto& col : catalog.colonies) {
		if(col.owner >= catalog.countries.size() || !catalog.countries[col.owner].owned || catalog.owners[col.province]) { col.owner = 0; continue; }
		auto const& k = catalog.countries[col.owner];
		if(col.travel_days > 0) {
			col.travel_days -= 30;
			if(col.travel_days <= 0) col.settlers = 10 * 1000; // INITIAL_REGULAR_COLONY
			continue;
		}
		col.settlers += int(std::lround((preview_country_modifier(k, "global_colonial_growth")) * 1000.0));
		const int chance = int(std::lround(preview_country_modifier(k, "colonist_placement_chance") * 1000.0));
		if(int(dice() % 1000) < chance) col.settlers += 25 * 1000; // REGULAR_COLONY_GROWTH
		col.settlers = std::clamp(col.settlers, 0, 1000000);
		if(col.settlers >= 999999) {
			const uint16_t p = col.province;
			catalog.owners[p] = col.owner;
			if(p < catalog.controllers.size()) catalog.controllers[p] = col.owner;
			auto& profile = catalog.province_profiles[p];
			if(std::ranges::find(profile.core_countries, col.owner) == profile.core_countries.end()) profile.core_countries.push_back(col.owner);
			profile.religion_key = k.religion_key;
			if(profile.culture_key.empty()) profile.culture_key = k.culture_key;
			profile.native_size = 0;
			changed.push_back(p);
			if(debug) std::fprintf(stderr, "ai colony %s %u done\n", k.tag.c_str(), unsigned(p));
			col.owner = 0;
		}
	}
	std::erase_if(catalog.colonies, [](auto const& col) { return col.owner == 0; });
	// AI countries with a free colonist send it to the nearest province in range.
	std::vector<uint8_t> taken(n, 0);
	for(auto const& col : catalog.colonies) taken[col.province] = 1;
	for(unsigned c = 1; c < catalog.countries.size(); ++c) {
		auto const& k = catalog.countries[c];
		if(c == player || c == catalog.rolled_player || !k.owned) continue;
		const int colonists = int(std::floor(preview_country_modifier(k, "colonists") + 1e-9));
		if(colonists < 1) continue;
		const int busy = int(std::ranges::count_if(catalog.colonies, [&](auto const& col) { return col.owner == c; }));
		if(busy >= colonists) continue;
		std::vector<uint16_t> ports;
		for(size_t p = 1; p < n; ++p)
			if(catalog.owners[p] == c && p < catalog.controllers.size() && catalog.controllers[p] == c && catalog.province_profiles[p].coastal &&
					std::ranges::find(catalog.province_profiles[p].core_countries, c) != catalog.province_profiles[p].core_countries.end() &&
					!(p < catalog.province_blockaded.size() && catalog.province_blockaded[p]))
				ports.push_back(uint16_t(p));
		if(ports.empty()) continue;
		// FUN_140350150: the technology's range (the dip levels' `range`, which add up) x (1 + modifier 0x79, the
		// percentage `range` of ideas and policies, which start_modifiers holds together with the technology's).
		double tech_range = 0;
		for(size_t i = 0; i <= size_t(k.tech[1]) && i < catalog.technologies[1].size(); ++i)
			for(auto const& [name, value] : catalog.technologies[1][i].modifiers) if(name == "range") tech_range += value;
		const double range = int(tech_range) * (1000 + int(std::lround((preview_country_modifier(k, "range") - tech_range) * 1000.0))) / 1000;
		uint16_t best = 0;
		double best_distance = 0;
		for(size_t p = 1; p < n; ++p) {
			if(catalog.owners[p] || taken[p] || catalog.water_province[p] || catalog.impassable[p]) continue;
			if(!preview_knows_province(catalog, c, uint16_t(p))) continue;
			double d = 1e30;
			for(const auto q : ports) d = std::min(d, double(preview_province_distance(catalog, q, uint16_t(p), map_size)));
			if(d > range) continue;
			if(!best || d < best_distance) { best = uint16_t(p); best_distance = d; }
		}
		if(!best) continue;
		const double speed = std::max(0.1, 1.0 + preview_country_modifier(k, "envoy_travel_time"));
		catalog.colonies.push_back({best, c, int(0.3 * (best_distance + 1.0) * speed) + 1, 0});
		taken[best] = 1;
		if(debug) std::fprintf(stderr, "ai colony %s %u start distance %.0f range %.0f\n", k.tag.c_str(), unsigned(best), best_distance, range);
	}
	return changed;
}
}
}
