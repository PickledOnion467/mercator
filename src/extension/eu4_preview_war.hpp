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
// Ticking war score (eu4.exe FUN_14075d690, monthly): for a province war goal (FUN_140d9b8e0), the side whose members
// control the goal province gains DEFAULT_WARGOAL_TICKINGWARSCORE_BONUS (0.4) x the goal's factor (1.0) a month, up to
// WARGOAL_MAX_BONUS (25), and the other side's ticking score falls by as much, not below 0. Nobody ticks when a third
// country holds it. Wars without a goal province (Mercator's declared wars have no casus belli yet) do not tick.
inline void preview_tick_war_goals(preview_catalog& catalog) {
	std::unordered_map<uint16_t, uint16_t> compact;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
	for(auto& war : catalog.wars) {
		if(war.superiority) {
			// Superiority goals (FUN_140da09d0): the attacker ticks while the war's battle score is above
			// SUPERIORITY_WARGOAL_WARSCORE_THRESHOLD (10), the defender while it is below -10.
			// FUN_140d91550 sums the battles' scores (positive when the attacker won) and truncates to whole points.
			const double whole = std::trunc(war.battle_score);
			double* gaining = whole > 10.0 ? &war.attacker_ticking : whole < -10.0 ? &war.defender_ticking : nullptr;
			if(!gaining) continue;
			double* losing = gaining == &war.attacker_ticking ? &war.defender_ticking : &war.attacker_ticking;
			*gaining = std::min(25.0, *gaining + .4);
			*losing = std::max(0.0, *losing - .4);
			continue;
		}
		const auto found = compact.find(war.goal_province);
		if(!war.goal_province || found == compact.end() || found->second >= catalog.controllers.size()) continue;
		auto controller = catalog.controllers[found->second];
		if(!controller && found->second < catalog.owners.size()) controller = catalog.owners[found->second];
		const auto on = [&](std::vector<unsigned> const& side) { return std::ranges::find(side, controller) != side.end(); };
		double* gaining = on(war.attackers) ? &war.attacker_ticking : on(war.defenders) ? &war.defender_ticking : nullptr;
		if(!gaining) continue;
		double* losing = gaining == &war.attacker_ticking ? &war.defender_ticking : &war.attacker_ticking;
		*gaining = std::min(25.0, *gaining + .4);
		*losing = std::max(0.0, *losing - .4);
	}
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
// A war's score from one side, in percent (-100 to 100): the war leaders' occupation (the enemy leader's land held by
// this side, less this side's leader's land held by the enemy), plus battles and the war goal's ticking score, from
// that side.
inline double preview_war_score(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking) {
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	if(ours.empty() || theirs.empty()) return 0;
	const double score = preview_occupation_war_score(catalog, theirs.front(), ours) - preview_occupation_war_score(catalog, ours.front(), theirs) +
		(attacking ? 1.0 : -1.0) * (war.battle_score + war.attacker_ticking - war.defender_ticking);
	return std::clamp(score, -100.0, 100.0);
}
// A truce's length in months (eu4.exe FUN_140a6fd50): (TRUCE_YEARS 5 + the war score taken in the peace x
// SCALED_TRUCE_YEARS 10 / 100) x 12 + 1, rounded up.
inline int preview_truce_months(double score_taken) {
	return int(std::ceil((5.0 + std::floor(score_taken) * 10.0 / 100.0) * 12.0 + 1.0 - 1e-9));
}
// The war score a peace treaty charges for demanding a province (eu4.exe FUN_1409a83f0 over FUN_140a18540):
//  - the province's base cost (FUN_140a19330 without the owner-wide scaling: preview_province_war_cost);
//  - less WARSCORE_COST_ENEMY_SIZE: the owner's total development (its overlord's for a subject) / 1500, at most 33%;
//  - x (1 + the WARSCORE_COST_MODIFIER and WARSCORE_COST_ADM_EFF terms; not modelled, 0 at the start);
//  - clamped to 1-100;
//  - x PEACE_COST_DEMAND_PROVINCE (0.8) x the war goal's peace_cost_factor (1.0 for Mercator's goals' province
//    demands) x WARGOAL_PEACE_FRACTION (0.66) for the war goal province itself (FUN_14099d210).
// Not modelled: ALLY_PEACE_COST_MULT (a condition not identified), coalition size, and a second x0.8 that
// FUN_14040d2b0 gates on DLCs and a country condition not identified.
inline double preview_peace_province_cost(preview_catalog const& catalog, uint16_t p, preview_catalog::war const& war) {
	if(p >= catalog.owners.size() || !catalog.owners[p]) return 100.0;
	unsigned owner = catalog.owners[p];
	for(size_t c = 1; c < catalog.countries.size(); ++c)
		if(std::ranges::any_of(catalog.countries[c].subjects, [&](auto const& s) { return s.first == owner; })) { owner = unsigned(c); break; }
	double development = 0;
	for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
		if(catalog.owners[q] == owner) {
			auto const& d = catalog.province_profiles[q].development;
			development += d[0] + d[1] + d[2];
		}
	double cost = preview_province_war_cost(catalog, p) * (1.0 - std::min(.33, development / 1500.0));
	cost = std::clamp(cost, 1.0, 100.0) * .8;
	if(war.goal_province && p < catalog.province_profiles.size() && catalog.province_profiles[p].original_id == war.goal_province) cost *= .66;
	return cost;
}
// Aggressive expansion of demanding a province (FUN_1409a72e0, called from the peace treaty's FUN_1409a74e0):
// m x min(development, AE_PROVINCE_CAP 30) x PO_DEMAND_PROVINCES_AE (0.6), or PO_RETURN_CORES_AE (0.4) when a subject of
// the demanding country has a core there, capped at MAX_PEACE_TREATY_AE (50). m (FUN_14099b7b0) is the war goal's
// badboy_factor when the war goal's peace options cover the demand, DEFENDER_AE_MULT (0.75) for a defender when they do
// not, else 1. Mercator's wars use fallback_wargoal: its defender may demand provinces (badboy_factor 1), its attacker
// may not (m = 1). ALLY_AE_MULT (x1.5, allies not fully called in) does not arise in Mercator's two-country wars.
// Observers' AE (FUN_140385d40: culture, religion, distance ...) and the opinion it costs are not modelled.
inline double preview_peace_province_ae(preview_catalog const& catalog, uint16_t p, unsigned demander) {
	if(p >= catalog.province_profiles.size()) return 0.0;
	auto const& profile = catalog.province_profiles[p];
	const double development = std::min(30.0, double(profile.development[0] + profile.development[1] + profile.development[2]));
	bool subject_core = false;
	if(demander < catalog.countries.size())
		for(auto const& [subject, type] : catalog.countries[demander].subjects)
			if(std::ranges::find(profile.core_countries, subject) != profile.core_countries.end()) subject_core = true;
	return std::min(50.0, development * (subject_core ? 0.4 : 0.6));
}
// Overextension a demanded province adds, in percent (FUN_1409a76d0, the peace view's column): for a province the
// demander has no core on, min(development, AE_PROVINCE_CAP 30) x OVEREXTENSION_FACTOR (0.8) x (1 - X), where X is a
// cached country value plus administrative_efficiency (modifier 0x111), at most 0.9 (FUN_1403fa4b0). X is 0 for every
// country in the 1444 save, whose overextension_percentage is exactly 0.8% per uncored development for all 18 overextended
// countries. (The country's own overextension, FUN_1403cf2e0, has no development cap and x0.5 overseas.)
inline double preview_peace_province_overextension(preview_catalog const& catalog, uint16_t p, unsigned demander) {
	if(p >= catalog.province_profiles.size()) return 0.0;
	auto const& profile = catalog.province_profiles[p];
	if(std::ranges::find(profile.core_countries, demander) != profile.core_countries.end()) return 0.0;
	return std::min(30.0, double(profile.development[0] + profile.development[1] + profile.development[2])) * 0.8;
}
// A country's loan in ducats: the save's loan_size (6, the byte at country offset 0x1105, set in the constructor
// FUN_1402e1a30) x estimated_loan (0.085 x raw development in every country of the 1444 save; the value at offset
// 0xe3c that the take-loan text FUN_140ec4c50 multiplies by it, inferred from the save's key order).
inline double preview_loan_size(preview_catalog const& catalog, unsigned country) {
	double development = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] == country) {
			auto const& d = catalog.province_profiles[p].development;
			development += d[0] + d[1] + d[2];
		}
	return std::max(1.0, 6.0 * 0.085 * development);
}
// The war score of demanding gold: PEACE_COST_GOLD_STEP (5) per loan of the loser's gold, at most PEACE_COST_GOLD_MAX
// (5) loans, x the war goal's peace_cost_factor where it lists po_gold (fallback_wargoal's attacker: 0.75).
inline double preview_peace_gold_cost(preview_catalog::war const& war, bool attacking, unsigned steps) {
	return 5.0 * double(std::min(steps, 5u)) * (war.superiority && attacking ? .75 : 1.0);
}
// Bank loans. The yearly interest is BASE_INTERESTS (4) + the country's `interest` modifier, at least
// MINIMUM_INTERESTS (1); a loan runs BANK_LOAN_DURATION (60) months and adds INFLATION_FROM_LOAN (0.1) inflation.
inline double preview_interest_rate(preview_country const& country) {
	const auto found = country.start_modifiers.find("interest");
	return std::max(1.0, 4.0 + (found == country.start_modifiers.end() ? 0.0 : found->second));
}
inline void preview_take_loan(preview_catalog& catalog, unsigned country) {
	auto& c = catalog.countries[country];
	const double amount = preview_loan_size(catalog, country);
	c.military.loans.push_back({amount, preview_interest_rate(c), 60});
	c.military.treasury += amount;
	// Inflation: the static `inflation` modifier once per point (1% on unit and building costs, fort and state upkeep ...).
	c.military.inflation += .1;
	for(auto const& [key, value] : catalog.inflation_terms) c.start_modifiers[key] += .1 * value;
}
inline double preview_monthly_interest(preview_country const& country) {
	double interest = 0;
	for(auto const& l : country.military.loans) interest += l.amount * l.interest / 100.0 / 12.0;
	return interest;
}
// Monthly: interest is paid, loans that come due are repaid when the treasury covers them and otherwise extended for
// another 60 months (EU4 asks the player; the AI extends), and a treasury below zero takes loans until it is not.
inline void preview_advance_loans(preview_catalog& catalog) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned) continue;
		c.military.treasury -= preview_monthly_interest(c);
		for(size_t k = 0; k < c.military.loans.size();) {
			auto& l = c.military.loans[k];
			if(l.months && --l.months) { ++k; continue; }
			if(c.military.treasury >= l.amount) { c.military.treasury -= l.amount; c.military.loans.erase(c.military.loans.begin() + std::ptrdiff_t(k)); }
			else { l.months = 60; ++k; }
		}
		for(int guard = 0; c.military.treasury < 0.0 && guard < 50; ++guard) preview_take_loan(catalog, unsigned(id));
	}
}
// Enforced peace at 100% war score: this side takes the enemy war leader's provinces it occupies, the dearest first,
// while their peace cost (preview_peace_province_cost) fits in 100; then
// the war ends. Returns the provinces whose owner or controller changed. Peace below 100% needs the AI to accept, which is not
// simulated. Aggressive expansion and the diplomatic power cost are not modelled; the caller records the truce.
// The provinces an enforced peace would take (the enemy leader's provinces this side occupies, the dearest first, while
// their peace cost fits in 100), with their total cost and the part outside the war goal.
struct preview_peace_terms { std::vector<uint16_t> provinces; double cost = 0, non_goal_cost = 0; };
inline preview_peace_terms preview_peace_demands(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking) {
	preview_peace_terms terms;
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	if(ours.empty() || theirs.empty()) return terms;
	std::vector<std::pair<double, uint16_t>> held;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p)
		if(catalog.owners[p] == theirs.front() && std::ranges::find(ours, catalog.controllers[p]) != ours.end())
			held.emplace_back(preview_peace_province_cost(catalog, uint16_t(p), war), uint16_t(p));
	std::ranges::sort(held, std::greater<>{});
	for(auto const& [cost, p] : held)
		if(terms.cost + cost <= 100.0) {
			terms.cost += cost;
			terms.provinces.push_back(p);
			if(!war.goal_province || catalog.province_profiles[p].original_id != war.goal_province) terms.non_goal_cost += cost;
		}
	return terms;
}
// The diplomatic power a peace costs (eu4.exe FUN_1409526d0, case 0xe): the war score demanded outside the war goal
// (whole points) x PS_DEMAND_NON_WARGOAL_PEACE (2.5) x (1 + two country modifiers, - RIVAL_PEACE_COST_REDUCTION 0.33
// against a rival; the multiplier at least 0.01), at most MAX_PEACE_TREATY_COST (200). Rivals and those modifiers are
// not modelled (0 at the start); demands on primitives (PS_DEMAND_NON_WARGOAL_PEACE_PRIMITIVES, 0) are not separated.
inline double preview_peace_dip_cost(preview_peace_terms const& terms) {
	return std::min(200.0, std::floor(terms.non_goal_cost) * 2.5);
}
// The cost of a chosen set of demands (the peace window's selection), split like preview_peace_demands.
inline preview_peace_terms preview_peace_terms_of(preview_catalog const& catalog, preview_catalog::war const& war, std::vector<uint16_t> const& chosen) {
	preview_peace_terms terms;
	for(const auto p : chosen) {
		const double cost = preview_peace_province_cost(catalog, p, war);
		terms.cost += cost;
		terms.provinces.push_back(p);
		if(!war.goal_province || catalog.province_profiles[p].original_id != war.goal_province) terms.non_goal_cost += cost;
	}
	return terms;
}
inline std::vector<uint16_t> preview_enforce_peace(preview_catalog& catalog, size_t war_index, bool attacking, double* score_taken = nullptr,
		std::vector<uint16_t> const* chosen = nullptr) {
	std::vector<uint16_t> taken;
	if(war_index >= catalog.wars.size()) return taken;
	auto const& war = catalog.wars[war_index];
	if(preview_war_score(catalog, war, attacking) < 100.0) return taken;
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	const unsigned winner = ours.front(), loser = theirs.front();
	const auto terms = chosen ? preview_peace_terms_of(catalog, war, *chosen) : preview_peace_demands(catalog, war, attacking);
	if(terms.cost > 100.0) return taken;
	const double spent = terms.cost;
	taken = terms.provinces;
	// Prestige (eu4.exe FUN_1409a6e10), per province: min(development, AE_PROVINCE_CAP 30) x PO_DEMAND_PROVINCES_PRESTIGE
	// (0.25) x the war goal's prestige_factor (1), at most MAX_PEACE_TREATY_PRESTIGE (100); the winner gains it and the
	// loser loses it. Not modelled: a /10 under a condition not identified (FUN_1409fabe0) and a x(1 - a country value).
	for(const auto p : taken) {
		auto const& d = catalog.province_profiles[p].development;
		const double prestige = std::min(100.0, std::min(30.0, double(d[0] + d[1] + d[2])) * .25);
		catalog.countries[winner].prestige = std::clamp(catalog.countries[winner].prestige + prestige, -100.0, 100.0);
		catalog.countries[loser].prestige = std::clamp(catalog.countries[loser].prestige - prestige, -100.0, 100.0);
	}
	for(const auto p : taken) { catalog.owners[p] = winner; catalog.controllers[p] = winner; }
	if(!taken.empty()) catalog.conquerors.insert(winner);
	for(const auto side : {&ours, &theirs}) for(const auto id : *side) catalog.war_veterans.insert(id);
	if(score_taken) *score_taken = spent;
	// Everything else the two sides hold of each other goes back to its owner.
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p) {
		const bool ours_held = std::ranges::find(ours, catalog.owners[p]) != ours.end() && std::ranges::find(theirs, catalog.controllers[p]) != theirs.end();
		const bool theirs_held = std::ranges::find(theirs, catalog.owners[p]) != theirs.end() && std::ranges::find(ours, catalog.controllers[p]) != ours.end();
		if(ours_held || theirs_held) { catalog.controllers[p] = catalog.owners[p]; taken.push_back(uint16_t(p)); }
	}
	catalog.wars.erase(catalog.wars.begin() + std::ptrdiff_t(war_index));
	return taken;
}
}
}
