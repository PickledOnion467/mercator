#pragma once
// Upgrading great projects (common/great_projects), all from the definitions and defines, so mods' projects behave as
// vanilla's.
//
// As eu4.exe has it:
//  - An upgrade is a construction of kind 1 (constructioncommands.cpp: FUN_14026a420 starts it, FUN_14025ebe0 makes
//    it, FUN_14025eca0 dates and prices it, FUN_14025f440 finishes it): it ends on today + the upgrade days, and its
//    price is booked as expense 0x23 (EXPENSEGREATPROJECTS) when it starts.
//  - Cost (FUN_1407d7430): the next tier's cost_to_upgrade value times FUN_1407d3910's multiplier, 1 + the owner's
//    great_project_upgrade_cost (modifier 0x1ab) + the province's local_great_project_upgrade_cost (0x1ac), at least 0.
//    FUN_1407d7b80 prices build_cost with the same multiplier.
//  - Days (FUN_1407d6a50, for the tier after the current one): the next tier's upgrade_time (months stored as 30 days
//    by FUN_1408be8c0) times 1 + great_project_upgrade_time (0x1f2) + local_great_project_upgrade_time (0x1f3), whole.
//  - Boosts (FUN_14026b8e0; refused by FUN_14025faf0 / FUN_14025fbf0 without the means or once finished): spend
//    NCountry.GREAT_PROJECT_MANPOWER_REQUIRED_FOR_CONSTRUCTION_BOOST men (an integer define) or
//    GREAT_PROJECT_MONEY_REQUIRED_FOR_CONSTRUCTION_BOOST ducats (expense 0x23) to bring the end forward by the matching
//    *_BOOST_AMOUNT_IN_DAYS; shift-click repeats it up to 5 times while affordable and unfinished.
//  - Finishing raises the tier by one (vtable +0x78 -> FUN_1407d1810 -> FUN_1407d2cf0), which refreshes the modifiers
//    and runs the new tier's on_upgraded (FUN_1407da480, province scope).
//  - The GREAT_PROJECT_*REPAIR* and *DEGRADATION* defines are registered (FUN_14048c940) but nothing reads them, so
//    projects never decay.
// Not done: an overlord upgrading in its subject (the *_IN_SUBJECT texts), sieges pausing constructions
// (SIEGE_PAUSING_CONSTRUCTION), cancelling (CANCEL_GREAT_PROJECT_UPGRADE; its refund is not traced). Mercator's choice:
// an upgrade ends without refund when the province changes hands.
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
	// Fixed point: the product in thousandths of a ducat, truncated.
	return std::floor(def->second.upgrade_cost[size_t(to_tier)] * preview_great_project_cost_factor(catalog, country, p) * 1000.0 + 1e-6) / 1000.0;
}
inline unsigned preview_great_project_upgrade_days(preview_catalog const& catalog, unsigned country, uint16_t p, std::string_view key, int to_tier) {
	const auto def = catalog.great_project_defs.find(std::string(key));
	if(def == catalog.great_project_defs.end() || to_tier < 1 || to_tier > 3) return 0;
	const double local = p < catalog.province_profiles.size() ? catalog.province_profiles[p].local_great_project_upgrade_time : 0.0;
	const double global = country < catalog.countries.size() ? preview_country_modifier(catalog.countries[country], "great_project_upgrade_time") : 0.0;
	return unsigned(std::max(0.0, std::floor(def->second.upgrade_days[size_t(to_tier)] * std::max(0.0, 1.0 + global + local) + 1e-9)));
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
	c.military.expense_book[35] += cost; // 0x23, EXPENSEGREATPROJECTS
	const int today = int(catalog.today);
	catalog.great_project_upgrades.push_back({p, std::string(key), to_tier, today,
		today + int(preview_great_project_upgrade_days(catalog, country, p, key, to_tier)), country, cost});
	return true;
}
// Cancelling an upgrade (the progress bar's cancel button; confirm dialog FUN_141398460, CANCEL_GREAT_PROJECT_UPGRADE):
// the share of the price returned is 1000 thousandths while the construction's progress (its vtable +0xb8) is at most
// NEconomy.REGAIN_COST_BEFORE_PROGRESS (DAT_14233da5c, loaded at 0x1404b18c7), 500 past it ("$PERCENTAGE_RETURNED$ of
// the investment will be returned"). Progress here is the share of the upgrade's days gone (start and end, which boosts
// move). Only the owner's own upgrade can be cancelled (CANT_CANCEL_CONSTRUCTION_BECAUSE_OTHERS). Not traced: where the
// refund is booked (Mercator adds it to the treasury and takes it off the month's great project expense).
inline double preview_great_project_cancel_share(preview_catalog const& catalog, preview_catalog::great_project_upgrade const& u) {
	const double progress = u.end > u.start ? double(int(catalog.today) - u.start) / double(u.end - u.start) : 1.0;
	return progress <= catalog.defines.get("NEconomy.REGAIN_COST_BEFORE_PROGRESS", 0.1) ? 1.0 : 0.5;
}
inline bool preview_cancel_great_project_upgrade(preview_catalog& catalog, unsigned country, uint16_t p, std::string_view key) {
	for(size_t i = 0; i < catalog.great_project_upgrades.size(); ++i) {
		auto const& u = catalog.great_project_upgrades[i];
		if(u.province != p || u.key != key || u.country != country) continue;
		const double refund = u.paid * preview_great_project_cancel_share(catalog, u);
		auto& c = catalog.countries[country];
		c.military.treasury += refund;
		c.military.expense_book[35] -= refund;
		catalog.great_project_upgrades.erase(catalog.great_project_upgrades.begin() + std::ptrdiff_t(i));
		return true;
	}
	return false;
}
// The boosts: what one costs and how many days it gains, from the defines.
struct preview_great_project_boost { double cost = 0; int days = 0; };
inline preview_great_project_boost preview_great_project_boost_terms(preview_catalog const& catalog, bool manpower) {
	return manpower
		? preview_great_project_boost{std::floor(catalog.defines.get("NCountry.GREAT_PROJECT_MANPOWER_REQUIRED_FOR_CONSTRUCTION_BOOST", 10000.0)),
			int(catalog.defines.get("NCountry.GREAT_PROJECT_MANPOWER_CONSTRUCTION_BOOST_AMOUNT_IN_DAYS", 730.0))}
		: preview_great_project_boost{catalog.defines.get("NCountry.GREAT_PROJECT_MONEY_REQUIRED_FOR_CONSTRUCTION_BOOST", 250.0),
			int(catalog.defines.get("NCountry.GREAT_PROJECT_MONEY_CONSTRUCTION_BOOST_AMOUNT_IN_DAYS", 730.0))};
}
// Why a boost is refused (the localisation key EU4 shows), or empty when it may go ahead.
inline std::string_view preview_great_project_boost_refusal(preview_catalog const& catalog, unsigned country, uint16_t p, std::string_view key, bool manpower) {
	const auto* u = preview_great_project_upgrading(catalog, p, key);
	if(!u || u->country != country) return "CANNOT_BOOST_PROGRESS_NO_CONSTRUCTION";
	auto const& m = catalog.countries[country].military;
	const auto terms = preview_great_project_boost_terms(catalog, manpower);
	if(manpower ? m.manpower < terms.cost : m.treasury < terms.cost)
		return manpower ? "CANNOT_SPEND_MANPOWER_TO_BOOST_PROGRESS_NOT_ENOUGH_MANPOWER" : "CANNOT_SPEND_MONEY_TO_BOOST_PROGRESS_NOT_ENOUGH_CASH";
	if(u->end <= int(catalog.today)) return "CANNOT_BOOST_PROGRESS_FINISHED";
	return {};
}
// Spends one boost (`times` up to 5 with shift held, stopping when no longer allowed); returns how many were spent.
inline int preview_boost_great_project(preview_catalog& catalog, unsigned country, uint16_t p, std::string_view key, bool manpower, int times = 1) {
	int spent = 0;
	const auto terms = preview_great_project_boost_terms(catalog, manpower);
	for(; spent < std::clamp(times, 1, 5) && preview_great_project_boost_refusal(catalog, country, p, key, manpower).empty(); ++spent) {
		auto& m = catalog.countries[country].military;
		if(manpower) m.manpower -= terms.cost;
		else { m.treasury -= terms.cost; m.expense_book[35] += terms.cost; }
		for(auto& u : catalog.great_project_upgrades)
			if(u.province == p && u.key == key) {
				u.end -= terms.days;
				u.start -= terms.days;
			}
	}
	return spent;
}
// Daily: an upgrade whose end has come raises its project's tier. One whose province changed hands ends.
inline bool preview_advance_great_projects(preview_catalog& catalog) {
	if(catalog.great_project_upgrades.empty()) return false;
	bool changed = false;
	std::vector<preview_catalog::great_project_upgrade> finished;
	std::erase_if(catalog.great_project_upgrades, [&](auto& u) {
		if(u.province >= catalog.owners.size() || catalog.owners[u.province] != u.country) return true;
		if(u.end > int(catalog.today)) return false;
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
