#pragma once
// Upgrading great projects (common/great_projects), all from the definitions and defines, so mods' projects behave as
// vanilla's.
//
// As eu4.exe has it:
//  - Cost (FUN_1407d7430): the next tier's cost_to_upgrade value times FUN_1407d3910's multiplier, 1 + the owner's
//    great_project_upgrade_cost (modifier 0x1ab) + the province's local_great_project_upgrade_cost (0x1ac), at least 0.
//    FUN_1407d7b80 prices build_cost with the same multiplier.
//  - Time (FUN_1407d6a50, through FUN_1407d1730 for the tier after the current one, at most 3): the next tier's
//    upgrade_time months times 1 + great_project_upgrade_time (0x1f2) + local_great_project_upgrade_time (0x1f3).
//  - Finishing raises the tier by one (FUN_1407d1810 -> FUN_1407d2cf0), which refreshes the modifiers (FUN_1407da360:
//    the province, its area's provinces, the owner) and runs the new tier's on_upgraded (FUN_1407da480, province scope).
//  - The GREAT_PROJECT_*REPAIR* and *DEGRADATION* defines are registered (FUN_14048c940) but nothing reads them, so
//    projects never decay.
// Not traced, and Mercator's choices: the upgrade is paid when started and runs as a construction counting down whole
// months (as buildings do here); the owner must hold the province, and an upgrade ends if the province changes hands.
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
inline int preview_great_project_tier(preview_catalog const& catalog, uint16_t p, std::string_view key) {
	if(p >= catalog.province_profiles.size()) return -1;
	for(auto const& [k, tier] : catalog.province_profiles[p].great_projects) if(k == key) return tier;
	return -1;
}
inline preview_catalog::great_project_upgrade const* preview_great_project_upgrading(preview_catalog const& catalog, uint16_t p, std::string_view key) {
	for(auto const& u : catalog.great_project_upgrades) if(u.province == p && u.key == key) return &u;
	return nullptr;
}
// FUN_1407d3910: 1 + great_project_upgrade_cost + local_great_project_upgrade_cost, at least 0.
inline double preview_great_project_cost_factor(preview_catalog const& catalog, unsigned country, uint16_t p) {
	const double local = p < catalog.province_profiles.size() ? catalog.province_profiles[p].local_great_project_upgrade_cost : 0.0;
	const double global = country < catalog.countries.size() ? preview_country_modifier(catalog.countries[country], "great_project_upgrade_cost") : 0.0;
	return std::max(0.0, 1.0 + global + local);
}
inline double preview_great_project_upgrade_cost(preview_catalog const& catalog, unsigned country, uint16_t p, std::string_view key, int to_tier) {
	const auto def = catalog.great_project_defs.find(std::string(key));
	if(def == catalog.great_project_defs.end() || to_tier < 1 || to_tier > 3) return 0.0;
	return std::floor(def->second.upgrade_cost[size_t(to_tier)] * preview_great_project_cost_factor(catalog, country, p));
}
inline unsigned preview_great_project_upgrade_months(preview_catalog const& catalog, unsigned country, uint16_t p, std::string_view key, int to_tier) {
	const auto def = catalog.great_project_defs.find(std::string(key));
	if(def == catalog.great_project_defs.end() || to_tier < 1 || to_tier > 3) return 0;
	const double local = p < catalog.province_profiles.size() ? catalog.province_profiles[p].local_great_project_upgrade_time : 0.0;
	const double global = country < catalog.countries.size() ? preview_country_modifier(catalog.countries[country], "great_project_upgrade_time") : 0.0;
	return unsigned(std::max(1.0, std::round(def->second.upgrade_months[size_t(to_tier)] * std::max(0.0, 1.0 + global + local))));
}
inline int preview_great_project_year(preview_catalog const& catalog) { return (catalog.start_days + int(catalog.today)) / 365; }
// Whether a country may start the next tier now: it owns and controls the province, the project is there below tier 3
// and not already being upgraded, can_upgrade_trigger holds there, and the treasury covers the price.
inline bool preview_can_upgrade_great_project(preview_catalog const& catalog, unsigned country, uint16_t p, std::string_view key) {
	if(!country || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	if(p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != country) return false;
	const int tier = preview_great_project_tier(catalog, p, key);
	if(tier < 0 || tier >= 3 || preview_great_project_upgrading(catalog, p, key)) return false;
	const auto def = catalog.great_project_defs.find(std::string(key));
	if(def == catalog.great_project_defs.end()) return false;
	auto const& d = def->second;
	if(d.can_upgrade && (d.document >= catalog.event_documents.size() ||
			preview_eval_trigger(*catalog.event_documents[d.document], d.can_upgrade, {&catalog, country, preview_great_project_year(catalog), p}) != true))
		return false;
	return country < catalog.countries.size() &&
		catalog.countries[country].military.treasury >= preview_great_project_upgrade_cost(catalog, country, p, key, tier + 1);
}
inline bool preview_start_great_project_upgrade(preview_catalog& catalog, unsigned country, uint16_t p, std::string_view key) {
	if(!preview_can_upgrade_great_project(catalog, country, p, key)) return false;
	const int to_tier = preview_great_project_tier(catalog, p, key) + 1;
	const double cost = preview_great_project_upgrade_cost(catalog, country, p, key, to_tier);
	auto& c = catalog.countries[country];
	c.military.treasury -= cost;
	// The ledger line EU4 books this under is not traced; it is not booked.
	const unsigned months = preview_great_project_upgrade_months(catalog, country, p, key, to_tier);
	catalog.great_project_upgrades.push_back({p, std::string(key), to_tier, uint16_t(std::min(months, 65535u)), country});
	return true;
}
// Monthly: upgrades under way count down; a finished one raises its project's tier. An upgrade whose province changed
// hands ends without a refund.
inline bool preview_advance_great_projects(preview_catalog& catalog) {
	bool changed = false;
	std::vector<preview_catalog::great_project_upgrade> finished;
	std::erase_if(catalog.great_project_upgrades, [&](auto& u) {
		if(u.province >= catalog.owners.size() || catalog.owners[u.province] != u.country) return true;
		if(u.months_left > 1) { --u.months_left; return false; }
		finished.push_back(u);
		return true;
	});
	for(auto const& u : finished) {
		preview_set_great_project_tier(catalog, u.province, u.key, u.to_tier);
		changed = true;
	}
	return changed;
}
}
}
