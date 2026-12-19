#pragma once
// War score, as recovered from eu4.exe (docs/EU4_DECOMPILED_RULES.md, "War score").
#include "eu4_preview_trade.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_scripted_functions.hpp"
#include "eu4_preview_discovery.hpp"

namespace extension {
namespace {
// MERCATOR_WAR_LOG=<file>: one line per war ending and per country that disappears, for the campaign statistics
// (tools/eu4_parity/war_stats.py). Lines:
//   war YEAR ATTACKER DEFENDER ATTACKERS DEFENDERS CASUS_BELLI   (a declaration, with each side's size)
//   peace YEAR AGE_DAYS ATTACKER DEFENDER WAR_SCORE PROVINCES_MOVED LOSER_PROVINCES_LEFT white|provinces
//     [occupied N cap K cost C enthusiasm WINNER LOSER] (the AI peace: the losing side's provinces the winners hold, the
//     winner's demand cap, the deal's cost, both enthusiasms before the peace)
//   annex YEAR OVERLORD SUBJECT PROVINCES   (diplomatic annexation)
//   gone YEAR TAG                           (owned land last year, none now; the yearly sweep)
inline std::FILE* preview_war_log() {
	static std::FILE* const file = [] { const char* path = std::getenv("MERCATOR_WAR_LOG"); return path ? std::fopen(path, "w") : nullptr; }();
	return file;
}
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
// The war score inputs of one moment: every province's preview_province_war_cost, each country's total and its owned
// provinces with their controllers, in province order. Set (preview_war_cache_scope) while many war scores are read
// with no change of owner, controller, building or trade between them (the AI's peace pass); the sums run in the order
// of the uncached loops, so every result is the same to the bit. Not a rule: a cache.
struct preview_war_cost_cache {
	std::vector<double> cost, total;
	std::vector<std::vector<std::pair<uint16_t, unsigned>>> owned; // country -> (province, controller)
	std::vector<unsigned> overlord; // the first country (by id) listing it as a subject, else itself
	std::vector<double> development; // each country's raw development, summed in province order
};
inline preview_war_cost_cache const*& preview_war_cache() {
	static thread_local preview_war_cost_cache const* cache = nullptr;
	return cache;
}
inline double preview_province_war_cost(preview_catalog const& catalog, uint16_t p);
inline void preview_build_war_cache(preview_catalog const& catalog, preview_war_cost_cache& cache) {
	cache.overlord.resize(catalog.countries.size());
	for(size_t c = 0; c < catalog.countries.size(); ++c) cache.overlord[c] = unsigned(c);
	for(size_t c = catalog.countries.size(); c-- > 1;)
		for(auto const& sub : catalog.countries[c].subjects) if(sub.first < cache.overlord.size()) cache.overlord[sub.first] = unsigned(c);
	cache.development.assign(catalog.countries.size(), 0.0);
	for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
		if(catalog.owners[q] < catalog.countries.size()) {
			auto const& d = catalog.province_profiles[q].development;
			cache.development[catalog.owners[q]] += d[0] + d[1] + d[2];
		}
	cache.cost.assign(catalog.owners.size(), 0.0);
	cache.total.assign(catalog.countries.size(), 0.0);
	cache.owned.assign(catalog.countries.size(), {});
	for(size_t p = 1; p < catalog.owners.size(); ++p) {
		cache.cost[p] = preview_province_war_cost(catalog, uint16_t(p));
		const unsigned owner = catalog.owners[p];
		if(owner >= catalog.countries.size()) continue;
		cache.total[owner] += cache.cost[p];
		cache.owned[owner].emplace_back(uint16_t(p), p < catalog.controllers.size() ? catalog.controllers[p] : 0u);
	}
}
struct preview_war_cache_scope {
	preview_war_cost_cache cache;
	preview_war_cache_scope(preview_catalog const& catalog) { preview_build_war_cache(catalog, cache); preview_war_cache() = &cache; }
	void rebuild(preview_catalog const& catalog) { preview_build_war_cache(catalog, cache); }
	~preview_war_cache_scope() { preview_war_cache() = nullptr; }
	preview_war_cache_scope(preview_war_cache_scope const&) = delete;
	preview_war_cache_scope& operator=(preview_war_cache_scope const&) = delete;
};
// A country's total war score value (eu4.exe FUN_14036ed30): the costs of its provinces. The game sums only provinces
// sharing one field with the capital (offset 0x560, not identified; Mercator sums all owned provinces).
inline double preview_country_war_value(preview_catalog const& catalog, unsigned country) {
	if(auto const* cache = preview_war_cache(); cache && country < cache->total.size()) return cache->total[country];
	double total = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, country))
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
			const double threshold = catalog.defines.get("NMilitary.SUPERIORITY_WARGOAL_WARSCORE_THRESHOLD", 10.0);
			double* gaining = whole > threshold ? &war.attacker_ticking : whole < -threshold ? &war.defender_ticking : nullptr;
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
	if(auto const* cache = preview_war_cache(); cache && against < cache->owned.size()) {
		for(auto const& [p, controller] : cache->owned[against])
			if(std::ranges::find(by, controller) != by.end()) held += cache->cost[p];
		return 100.0 * held / total;
	}
	for(const size_t p : preview_provinces_of(catalog.owners, against, catalog.controllers.size()))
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
inline int preview_add_months(preview_catalog const& catalog, int day, int months);
// War direction (eu4.exe FUN_140d91a10, run for every war from the game's tick FUN_14075bbe0; daily here). With s the
// leaders' war score for the attacker (FUN_140d91d70, whole points): when the next quarter update's day has passed, the
// quarter's direction becomes s - the score at the last quarter update, which becomes s, and the next update is 3
// calendar months on; a change of more than PEACE_STALLED_WAR_THRESHOLD (3) since the last year update ends a stall;
// when the next year update's day has passed, the year's direction becomes s - the score at the last year update, which
// becomes s, the next is 12 months on, and a year's change of at most the threshold adds a stalled year. A new war sets
// both scores to s, the directions and stalled years to 0 and the updates 3 and 12 months on (FUN_140d89cd0); here
// that happens at a war's first update. stalled_years is kept for the save's sake: its readers are not traced, and
// PEACE_STALLED_WAR_TIME_FACTOR is read by no code in eu4.exe (only its loader FUN_14048c940 refers to it).
inline void preview_war_direction_day(preview_catalog& catalog) {
	const int today = int(catalog.today);
	const int threshold = catalog.defines.get_int("NAI.PEACE_STALLED_WAR_THRESHOLD", 3);
	for(auto& war : catalog.wars) {
		if(war.attackers.empty() || war.defenders.empty()) continue;
		const int s = int(std::lround(preview_war_score(catalog, war, true)));
		if(war.next_quarter == INT_MIN) {
			war.direction_quarter = war.direction_year = war.stalled_years = 0;
			war.score_quarter = war.score_year = s;
			war.next_quarter = preview_add_months(catalog, today, 3);
			war.next_year = preview_add_months(catalog, today, 12);
			continue;
		}
		if(war.next_quarter < today) {
			war.direction_quarter = s - war.score_quarter;
			war.score_quarter = s;
			war.next_quarter = preview_add_months(catalog, today, 3);
		}
		const int year_change = s - war.score_year;
		if(std::abs(year_change) > threshold && war.stalled_years > 0) war.stalled_years = 0;
		if(war.next_year < today) {
			war.direction_year = year_change;
			war.score_year = s;
			war.next_year = preview_add_months(catalog, today, 12);
			if(std::abs(war.direction_year) <= threshold) ++war.stalled_years;
		}
	}
}
// A truce's length in months (eu4.exe FUN_140a6fd50): (TRUCE_YEARS 5 + the war score taken in the peace x
// SCALED_TRUCE_YEARS 10 / 100) x 12 + 1, rounded up.
inline int preview_truce_months(preview_catalog const& catalog, double score_taken) {
	const double base = catalog.defines.get("NDiplomacy.TRUCE_YEARS", 5.0), scaled = catalog.defines.get("NDiplomacy.SCALED_TRUCE_YEARS", 10.0);
	return int(std::ceil((base + std::floor(score_taken) * scaled / 100.0) * 12.0 + 1.0 - 1e-9));
}
// The war score a peace treaty charges for demanding a province (eu4.exe FUN_1409a83f0 over FUN_140a18540):
//  - the province's base cost (FUN_140a19330 without the owner-wide scaling: preview_province_war_cost);
//  - less WARSCORE_COST_ENEMY_SIZE: the owner's total development (its overlord's for a subject) / 1500, at most 33%;
//  - when the demanding side's leader does not own the province (FUN_140a18540; param_1 the province, param_3 the
//    demander): x (1 + the demander's province_warscore_cost (modifier 0xbe) + warscore_cost_vs_other_religion (0x12f)
//    when its religion is not the province's (country +0xf30 against province +0x448) + the province's
//    local_warscore_cost_modifier (0x1a6; not modelled: event modifiers are not reachable here)), the
//    WARSCORE_COST_MODIFIER tooltip line; then x (1 - the demander's administrative efficiency, at most 0.9:
//    FUN_1403fa4b0), WARSCORE_COST_ADM_EFF;
//  - clamped to 1-100;
//  - x PEACE_COST_DEMAND_PROVINCE (0.8) x the war goal's peace_cost_factor for the provinces its allowed_provinces
//    holds (preview_declare_war; 1 otherwise) x WARGOAL_PEACE_FRACTION (0.66) for the war goal province itself
//    (FUN_14099d210).
// Not modelled: ALLY_PEACE_COST_MULT (a condition not identified), coalition size, and a second x0.8 that
// FUN_14040d2b0 gates on DLCs and a country condition not identified.
// FUN_140a18540 itself, for `demander` (0: none), clamped to 1-100: the peace cost below before its peace factors, and
// the province view's war score cost (warscore_value, FUN_141371220, with the player as the demander).
inline double preview_province_demand_cost(preview_catalog const& catalog, uint16_t p, unsigned demander) {
	if(p >= catalog.owners.size() || !catalog.owners[p]) return 100.0;
	unsigned owner = catalog.owners[p];
	double development = 0;
	if(auto const* cache = preview_war_cache(); cache && owner < cache->overlord.size()) {
		owner = cache->overlord[owner];
		development = owner < cache->development.size() ? cache->development[owner] : 0.0;
	} else {
		for(size_t c = 1; c < catalog.countries.size(); ++c)
			if(std::ranges::any_of(catalog.countries[c].subjects, [&](auto const& s) { return s.first == owner; })) { owner = unsigned(c); break; }
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] == owner) {
				auto const& d = catalog.province_profiles[q].development;
				development += d[0] + d[1] + d[2];
			}
	}
	double cost = preview_province_war_cost(catalog, p) * (1.0 - std::min(.33, development / 1500.0));
	if(demander && demander < catalog.countries.size() && demander != catalog.owners[p]) {
		auto const& d = catalog.countries[demander];
		double m = preview_country_modifier(d, "province_warscore_cost");
		if(p < catalog.province_profiles.size() && d.religion_key != catalog.province_profiles[p].religion_key)
			m += preview_country_modifier(d, "warscore_cost_vs_other_religion");
		cost *= 1.0 + m;
		cost *= 1.0 - std::min(.9, preview_country_modifier(d, "administrative_efficiency"));
	}
	return std::clamp(cost, 1.0, 100.0);
}
inline double preview_peace_province_cost(preview_catalog const& catalog, uint16_t p, preview_catalog::war const& war) {
	if(p >= catalog.owners.size() || !catalog.owners[p]) return 100.0;
	unsigned owner = catalog.owners[p];
	if(auto const* cache = preview_war_cache(); cache && owner < cache->overlord.size()) owner = cache->overlord[owner];
	else
		for(size_t c = 1; c < catalog.countries.size(); ++c)
			if(std::ranges::any_of(catalog.countries[c].subjects, [&](auto const& s) { return s.first == owner; })) { owner = unsigned(c); break; }
	const bool defending_owner = std::ranges::find(war.defenders, owner) != war.defenders.end() ||
		std::ranges::find(war.defenders, catalog.owners[p]) != war.defenders.end();
	auto const& side = defending_owner ? war.attackers : war.defenders;
	const unsigned demander = side.empty() ? 0u : side.front();
	double cost = preview_province_demand_cost(catalog, p, demander) * catalog.defines.get("NDiplomacy.PEACE_COST_DEMAND_PROVINCE", 0.8);
	// The attacker's demand of a province its war goal allows (the defender's: fallback / the defender side, factor 1).
	if(std::ranges::find(war.defenders, catalog.owners[p]) != war.defenders.end() && std::ranges::binary_search(war.goal_provinces, p))
		cost *= war.goal_peace_cost;
	if(war.goal_province && p < catalog.province_profiles.size() && catalog.province_profiles[p].original_id == war.goal_province) cost *= .66;
	return cost;
}
// The prestige of demanding a province (FUN_1409a6e10): min(development, AE_PROVINCE_CAP 30) x
// PO_DEMAND_PROVINCES_PRESTIGE (0.25) x the attacker's war goal prestige_factor for its goal provinces, at most 100.
inline double preview_peace_province_prestige(preview_catalog const& catalog, uint16_t p, preview_catalog::war const& war, bool attacking) {
	if(p >= catalog.province_profiles.size()) return 0.0;
	auto const& d = catalog.province_profiles[p].development;
	const double factor = attacking && std::ranges::binary_search(war.goal_provinces, p) ? war.goal_prestige : 1.0;
	return std::min(catalog.defines.get("NDiplomacy.MAX_PEACE_TREATY_PRESTIGE", 100.0), std::min(catalog.defines.get("NDiplomacy.AE_PROVINCE_CAP", 30.0), double(d[0] + d[1] + d[2])) *
		catalog.defines.get("NDiplomacy.PO_DEMAND_PROVINCES_PRESTIGE", 0.25) * factor);
}
// Aggressive expansion of demanding a province (FUN_1409a72e0, called from the peace treaty's FUN_1409a74e0):
// m x min(development, AE_PROVINCE_CAP 30) x PO_DEMAND_PROVINCES_AE (0.6), or PO_RETURN_CORES_AE (0.4) when a subject of
// the demanding country has a core there, capped at MAX_PEACE_TREATY_AE (50). m (FUN_14099b7b0) is the war goal's
// badboy_factor when the war goal's peace options cover the demand, DEFENDER_AE_MULT (0.75) for a defender when they do
// not, else 1. With `war`, the attacker's goal provinces take its badboy_factor (preview_declare_war); fallback_wargoal's
// defender may demand provinces (badboy_factor 1). ALLY_AE_MULT (x1.5, allies not fully called in) does not arise in Mercator's two-country wars.
// Observers' AE: preview_observer_ae below.
inline double preview_peace_province_ae(preview_catalog const& catalog, uint16_t p, unsigned demander,
	preview_catalog::war const* war = nullptr) {
	if(p >= catalog.province_profiles.size()) return 0.0;
	// m: the attacker's war goal's badboy_factor for a province its allowed_provinces holds.
	const double m = war && std::ranges::find(war->attackers, demander) != war->attackers.end() &&
		std::ranges::binary_search(war->goal_provinces, p) ? war->goal_badboy : 1.0;
	auto const& profile = catalog.province_profiles[p];
	const double development = std::min(30.0, double(profile.development[0] + profile.development[1] + profile.development[2]));
	bool subject_core = false;
	if(demander < catalog.countries.size())
		for(auto const& [subject, type] : catalog.countries[demander].subjects)
			if(std::ranges::find(profile.core_countries, subject) != profile.core_countries.end()) subject_core = true;
	return std::min(50.0, m * development * (subject_core ? 0.4 : 0.6));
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
	return std::min(catalog.defines.get("NDiplomacy.AE_PROVINCE_CAP", 30.0), double(profile.development[0] + profile.development[1] + profile.development[2])) *
		catalog.defines.get("NCountry.OVEREXTENSION_FACTOR", 0.8);
}
// A country's loan in ducats: the save's loan_size (6, the byte at country offset 0x1105, set in the constructor
// FUN_1402e1a30) x estimated_loan (0.085 x raw development in every country of the 1444 save; the value at offset
// 0xe3c that the take-loan text FUN_140ec4c50 multiplies by it, inferred from the save's key order).
inline double preview_loan_size(preview_catalog const& catalog, unsigned country) {
	double development = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size()))
		if(catalog.owners[p] == country) {
			auto const& d = catalog.province_profiles[p].development;
			development += d[0] + d[1] + d[2];
		}
	return std::max(1.0, 6.0 * 0.085 * development);
}
// The war score of demanding gold: PEACE_COST_GOLD_STEP (5) per loan of the loser's gold, at most PEACE_COST_GOLD_MAX
// (5) loans, x the war goal's peace_cost_factor where it lists po_gold (fallback_wargoal's attacker: 0.75).
inline double preview_peace_gold_cost(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking, unsigned steps) {
	const unsigned most = unsigned(std::max(0, catalog.defines.get_int("NDiplomacy.PEACE_COST_GOLD_MAX", 5)));
	return catalog.defines.get("NDiplomacy.PEACE_COST_GOLD_STEP", 5.0) * double(std::min(steps, most)) * (war.superiority && attacking ? .75 : 1.0);
}
// Bank loans. The yearly interest is BASE_INTERESTS (4) + the country's `interest` modifier, at least
// MINIMUM_INTERESTS (1); a loan runs BANK_LOAN_DURATION (60) months and adds INFLATION_FROM_LOAN (0.1) inflation.
inline double preview_interest_rate(preview_catalog const& catalog, preview_country const& country) {
	const auto found = country.start_modifiers.find("interest");
	return std::max(catalog.defines.get("NEconomy.MINIMUM_INTERESTS", 1.0),
		catalog.defines.get("NEconomy.BASE_INTERESTS", 4.0) + (found == country.start_modifiers.end() ? 0.0 : found->second));
}
inline void preview_take_loan(preview_catalog& catalog, unsigned country) {
	auto& c = catalog.countries[country];
	const double amount = preview_loan_size(catalog, country);
	c.military.loans.push_back({amount, preview_interest_rate(catalog, c), unsigned(std::max(1, catalog.defines.get_int("NEconomy.BANK_LOAN_DURATION", 60)))});
	c.military.treasury += amount;
	c.military.income_book[9] += amount;
	// Inflation: the static `inflation` modifier once per point (1% on unit and building costs, fort and state upkeep ...).
	c.military.inflation += .1;
	for(auto const& [key, value] : catalog.inflation_terms) c.start_modifiers[key] += .1 * value;
}
inline double preview_monthly_interest(preview_country const& country) {
	double interest = 0;
	for(auto const& l : country.military.loans) interest += l.amount * l.interest / 100.0 / 12.0;
	return interest;
}
// Debasing the currency (the debase_currency command, eu4.exe FUN_1405d4900): n charges (at most the stored ones,
// FUN_1403f6e60: one per DEBASE_MONTHS_PER_CHARGE (12) months, up to DEBASE_MAX_STORED_MONTHS (60)) give n x the loan size
// (estimated loan +0xe3c x 6) in ducats and n x DEBASE_ADDED_CORRUPTION (2) corruption.
// The AI (FUN_1400b0fa0, the AI tick, on 4 days in 5: when the country's index mod 5 differs from the day's) debases one
// charge when no ruler personality has wants_avoid_debase (+0x4c0), its treasury is below DEBASE_THRESHOLD (10,000
// ducats: the define's comment says "more gold than this"), its corruption is below 0.1 (+0xed0 < 100) and
// DEBASE_MONTHS_PER_CHARGE months have passed since its last debase (+0x109c). Unless a ruler personality has
// wants_debase (+0x4bd, the embezzler), it also needs A - B < floor(-7.833) x DAT_14233dabc / 1000, where A and B are
// yearly_corruption (modifier 0xb1) read from the two modifier sets of CCountryModifiers (+0x8 and +0xc8, not
// identified); reading it as the total yearly_corruption below -0.016 made 112 countries debase (26 of the save's 38),
// since most AIs have negative yearly corruption, so it is read as the personalities' and stability's share (below).
// It also needs +0xbd8 >= 0 (stability) and +0xe48 == 0, not identified: taken as no loans and not at war (inferred).
// 1445 save: 38 countries debased (debase_recharge_need), 24 of them with an embezzler ruler.
inline bool preview_ai_debase(preview_catalog& catalog, unsigned country, int today) {
	if(!country || country >= catalog.countries.size()) return false;
	auto& c = catalog.countries[country];
	if(!c.owned || c.military.treasury >= 10000.0 || c.corruption >= 0.1 || !c.military.loans.empty()) return false;
	bool wants = false;
	double yearly = 0; // yearly_corruption from the ruler's personalities and the stability statics (A - B, inferred)
	for(auto const& key : c.ruler_personalities)
		for(auto const& def : catalog.personality_defs)
			if(def.key == key) {
				if(def.wants_avoid_debase) return false;
				wants = wants || def.wants_debase;
				for(auto const& [name, value] : def.modifiers) if(name == "yearly_corruption") yearly += value;
			}
	for(auto const& [name, value] : c.stability > 0 ? catalog.positive_stability : catalog.negative_stability)
		if(name == "yearly_corruption") yearly += value * c.stability;
	// Without wants_debase: A - B below -0.016 and +0xbd8 (stability, x 1000) not negative. A - B read as the yearly
	// corruption of the ruler's personalities and the stability statics (inferred: the 1445 save's 13 debasers without an
	// embezzler are 11 of its 15 countries at stability +1, positive_stability's yearly_corruption -0.02; the other 4 at +1,
	// Moscow, Syria, Gujarat and Albania-before-January, are open).
	// Comparison mode: the save's debasers stand in for the A - B test, which is not identified (inferred replay).
	if(!catalog.rolled_debasers.empty()) {
		if(!catalog.rolled_debasers.contains(country)) return false;
	} else if(!wants && (yearly >= -0.016 || c.stability < 0)) return false;
	if(c.last_debase != INT_MIN && today - c.last_debase < 12 * 30) return false;
	if(std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, country) != w.attackers.end() || std::ranges::find(w.defenders, country) != w.defenders.end(); }))
		return false;
	c.military.income_book[9] += preview_loan_size(catalog, country);
	c.military.treasury += preview_loan_size(catalog, country);
	c.corruption = std::min(100.0, c.corruption + 2.0);
	preview_absolutism_action(catalog, country, "debase_currency"); // the debase command's execute, FUN_1405d4900
	c.last_debase = today;
	c.debase_months += catalog.defines.get_int("NEconomy.DEBASE_MONTHS_PER_CHARGE", 12);
	return true;
}
// The player's debase_currency (the economy view's button; FUN_1405d4900, the command's count 1, or the most with Shift).
//  - Stored charges: (DEBASE_MAX_STORED_MONTHS - debase_months) / DEBASE_MONTHS_PER_CHARGE. Recharging is a month off
//    debase_months each month (preview_advance_military_month; the rate from DEBASE_CURRENCY_EXPLAIN, "takes $MONTHS$
//    months to recharge", inferred).
//  - Allowed (FUN_14033e360) with a whole charge stored and corruption at most DEBASE_MAX_CORRUPTION.
//  - At most (FUN_1403f6e60) ceil((DEBASE_MAX_CORRUPTION - corruption) / DEBASE_ADDED_CORRUPTION) + 1 charges, and the
//    stored ones.
//  - n charges give n x the whole loan size in ducats (+0xe3c x 6, truncated; income kind 9 as loans, FUN_140338540)
//    and n x DEBASE_ADDED_CORRUPTION corruption (clamped to 0..100), and use n charges.
// Not ported: the multiplayer nation-ruining rule's block (FUN_1403ed490) and a modifier 0x346b term (FUN_1402a0a20).
inline int preview_debase_charges(preview_catalog const& catalog, preview_country const& c) {
	const int per = std::max(1, catalog.defines.get_int("NEconomy.DEBASE_MONTHS_PER_CHARGE", 12));
	return std::max(0, catalog.defines.get_int("NEconomy.DEBASE_MAX_STORED_MONTHS", 60) - c.debase_months) / per;
}
inline bool preview_can_debase(preview_catalog const& catalog, preview_country const& c) {
	return preview_debase_charges(catalog, c) >= 1 && c.corruption <= catalog.defines.get("NEconomy.DEBASE_MAX_CORRUPTION", 90.0);
}
inline int preview_debase_most(preview_catalog const& catalog, preview_country const& c) {
	const long long room = std::llround((catalog.defines.get("NEconomy.DEBASE_MAX_CORRUPTION", 90.0) - c.corruption) * 1000.0);
	const long long added = std::llround(catalog.defines.get("NEconomy.DEBASE_ADDED_CORRUPTION", 2.0) * 1000.0);
	int most = -1;
	if(added != 0) {
		const long long q = room * 1000 / added;
		most = int(q / 1000) + (q % 1000 != 0 && q > 0 ? 1 : 0);
	}
	return std::min(most + 1, preview_debase_charges(catalog, c));
}
inline double preview_debase_amount(preview_catalog const& catalog, unsigned country) {
	return std::floor(preview_loan_size(catalog, country));
}
inline bool preview_debase_currency(preview_catalog& catalog, unsigned country, int requested) {
	if(!country || country >= catalog.countries.size()) return false;
	auto& c = catalog.countries[country];
	if(!preview_can_debase(catalog, c)) return false;
	const int n = std::min(requested, preview_debase_most(catalog, c));
	if(n <= 0) return false;
	const double amount = preview_debase_amount(catalog, country) * n;
	c.military.treasury += amount;
	c.military.income_book[9] += amount;
	c.corruption = std::clamp(c.corruption + n * catalog.defines.get("NEconomy.DEBASE_ADDED_CORRUPTION", 2.0), 0.0, 100.0);
	c.debase_months += n * catalog.defines.get_int("NEconomy.DEBASE_MONTHS_PER_CHARGE", 12);
	preview_absolutism_action(catalog, country, "debase_currency", 0, int64_t(n) * 1000); // FUN_1405d4900: x charges
	c.last_debase = int(catalog.today);
	return true;
}
// GoBankrupt (eu4.exe FUN_14033b770): the date is kept (+0xe00), the `bankruptcy` static modifier is added (FUN_140337a40
// with its token; for BANKRUPTCY_DURATION 5 years, inferred from the define's use in the tests), each of the three
// monarch powers (+0x260 / +0x264 / +0x268) falls to at most -100, and the loans (+0xde8) are erased (FUN_1400e6080).
// Not modelled: a field at +0x1094 that loses 25 (0 - 100, not identified), the advisors dismissed (FUN_140356c00),
// buildings of the last BANKRUPTCY_BUILDING_DESTRUCTION_THRESHOLD years destroyed, BANKRUPTCY_PROVINCE_DEVASTATION_GAIN
// devastation, and the units disbanded; when the last bankruptcy is over 5 years old, +0xbd4 also loses a quarter
// (not identified).
// Whether the player may declare bankruptcy (the economy view's go_bankrupt button; FUN_14033b600): not within
// NEconomy.BANKRUPTCY_DURATION years of the last one (+0xe00; VOLUNTEER_BANKRUPT_IN_BANKRUPT) and with a loan (+0xdf8;
// VOLUNTEER_BANKRUPT_NO_LOANS). Returns the refusal key, or VOLUNTEER_BANKRUPT when allowed. A scripted trigger it also
// evaluates (FUN_140acd3a0 +0x88, not identified) is taken as passing.
inline std::string_view preview_bankruptcy_check(preview_catalog const& catalog, unsigned country) {
	auto const& c = catalog.countries[country];
	if(c.last_bankruptcy != INT_MIN && !(c.last_bankruptcy + catalog.defines.get_int("NEconomy.BANKRUPTCY_DURATION", 5) * 365 < int(catalog.today)))
		return "VOLUNTEER_BANKRUPT_IN_BANKRUPT";
	if(c.military.loans.empty()) return "VOLUNTEER_BANKRUPT_NO_LOANS";
	// can_declare_bankruptcy (common/scripted_functions): a failing condition's tooltip replaces the confirmation.
	if(std::string const* failed = nullptr; !preview_scripted_function_country(catalog, "can_declare_bankruptcy", country, &failed))
		return failed && !failed->empty() ? std::string_view(*failed) : std::string_view("[can_declare_bankruptcy]");
	return "VOLUNTEER_BANKRUPT";
}
inline void preview_go_bankrupt(preview_catalog& catalog, unsigned country) {
	auto& c = catalog.countries[country];
	c.last_bankruptcy = int(catalog.today);
	// As preview_add_country_modifier does (declared later, in eu4_preview_events.hpp).
	if(const auto definition = catalog.named_modifiers.find("bankruptcy"); definition != catalog.named_modifiers.end()) {
		const preview_day until = preview_day(catalog.today + catalog.defines.get_int("NEconomy.BANKRUPTCY_DURATION", 5) * 365);
		const auto held = std::ranges::find_if(c.timed_modifiers, [](auto const& m) { return m.name == "bankruptcy"; });
		if(held != c.timed_modifiers.end()) held->until = std::max(held->until, until);
		else {
			c.timed_modifiers.push_back({"bankruptcy", until});
			for(auto const& [key, value] : definition->second) c.start_modifiers[key] += value;
		}
	}
	for(auto& p : c.military.power) p = std::min(p, -100.0);
	c.military.loans.clear();
}
// Monthly: interest is paid, loans that come due are repaid when the treasury covers them and otherwise extended for
// another 60 months (EU4 asks the player; the AI extends), and a treasury below zero takes loans until it is not.
inline void preview_advance_loans(preview_catalog& catalog) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		if(!c.owned) continue;
		c.military.expense_book[1] += preview_monthly_interest(c);
		c.military.treasury -= preview_monthly_interest(c);
		// The AI goes bankrupt (eu4.exe FUN_1400bebd0, the AI's bankruptcy test) when it has more than 4 loans (+0xdf8), did
		// not go bankrupt in the last BANKRUPTCY_DURATION (5) years (+0xe00), and its interest (expense slot 1, +0x7c0) is
		// above ACCEPTABLE_FRACTION_OF_INTEREST_PAYMENTS (0.3) of its income (the +0x770 slots less the one-off ones, at
		// least 1); _VASSAL (0.5) for a subject (eu4.exe also needs the subject's AI personality +0x11b unset and the
		// overlord's government attribute FUN_1407ae260 not to hold; not identified, so every subject takes 0.5).
		// Mercator's regular income: tax, production, gold and trade (the slots it books).
		if(!preview_human(catalog, id, catalog.player) && c.military.loans.size() > 4 && (c.last_bankruptcy == INT_MIN || int(catalog.today) - c.last_bankruptcy >= catalog.defines.get_int("NEconomy.BANKRUPTCY_DURATION", 5) * 365)) {
			const double trade = id < catalog.country_trade_income.size() ? catalog.country_trade_income[id] : 0.0;
			const double income = std::max(1.0, c.economy.monthly_tax + c.economy.monthly_production + c.economy.monthly_gold + trade);
			const double acceptable = c.overlord ? catalog.defines.get("NAI.ACCEPTABLE_FRACTION_OF_INTEREST_PAYMENTS_VASSAL", 0.5) :
				catalog.defines.get("NAI.ACCEPTABLE_FRACTION_OF_INTEREST_PAYMENTS", 0.3);
			if(preview_monthly_interest(c) > acceptable * income) preview_go_bankrupt(catalog, unsigned(id));
		}
		for(size_t k = 0; k < c.military.loans.size();) {
			auto& l = c.military.loans[k];
			if(l.months && --l.months) { ++k; continue; }
			if(c.military.treasury >= l.amount) { c.military.treasury -= l.amount; c.military.expense_book[16] += l.amount; c.military.loans.erase(c.military.loans.begin() + std::ptrdiff_t(k)); }
			else { l.months = 60; ++k; }
		}
		for(int guard = 0; c.military.treasury < 0.0 && guard < 50; ++guard) preview_take_loan(catalog, unsigned(id));
	}
}
// Enforced peace at 100% war score: this side takes the enemy war leader's provinces it occupies, the dearest first,
// while their peace cost (preview_peace_province_cost) fits in 100; then
// the war ends. Returns the provinces whose owner or controller changed. Below 100% the other side must have accepted first
// (preview_ai_deal_acceptance_of). Aggressive expansion and the diplomatic power cost are not modelled; the caller records the truce.
// The provinces an enforced peace would take (the enemy leader's provinces this side occupies, the dearest first, while
// their peace cost fits in 100), with their total cost and the part outside the war goal.
// A deal: provinces taken and countries made vassals (po_become_vassal), its war score cost and the cost outside the war goal.
struct preview_peace_terms { std::vector<uint16_t> provinces; std::vector<unsigned> vassals; double cost = 0, non_goal_cost = 0, gold = 0; };
// Whether gold is the war goal's own option (po_gold in the attacker's war goal's peace_options), for the attacker's demand.
inline bool preview_gold_is_war_goal(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking) {
	if(!attacking) return false;
	const auto g = catalog.wargoal_types.find(war.war_goal);
	return g != catalog.wargoal_types.end() && g->second.gold;
}
// The war score cost of demanding `gold` ducats from `giver` (the gold item's cost FUN_1409b41b0): with the giver's loan
// in whole ducats (preview_loan_size, at least 1), ceil(PEACE_COST_GOLD_STEP x gold / loan) points, x the war goal's
// peace_cost_factor when gold is its option (+0x184; 1 otherwise), rounded up.
inline double preview_peace_gold_amount_cost(preview_catalog const& catalog, preview_catalog::war const& war, unsigned giver, double gold, bool attacking) {
	if(gold <= 0) return 0;
	const double loan = std::max(1.0, std::floor(preview_loan_size(catalog, giver)));
	const double points = std::ceil(catalog.defines.get("NDiplomacy.PEACE_COST_GOLD_STEP", 5.0) * gold / loan - 1e-9);
	return std::ceil(points * (preview_gold_is_war_goal(catalog, war, attacking) ? war.goal_peace_cost : 1.0) - 1e-9);
}
// Whether vassalization is the war goal's own option (vtable +0x140 of the option, FUN_1409ac680): po_become_vassal in
// the attacker's war goal's peace_options, for the attacker's demand.
inline bool preview_vassal_is_war_goal(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking) {
	if(!attacking) return false;
	const auto g = catalog.wargoal_types.find(war.war_goal);
	return g != catalog.wargoal_types.end() && g->second.become_vassal;
}
// The war score cost of making `t` a vassal (FUN_1409af770): PEACE_COST_BECOME_VASSAL x the country's whole value (+0x188,
// read as the sum of its provinces' war score values before the demand factor, preview_peace_province_cost / its
// PEACE_COST_DEMAND_PROVINCE), x the war goal's peace_cost_factor when it is the war goal's option (+0x184).
inline double preview_peace_vassal_cost(preview_catalog const& catalog, preview_catalog::war const& war, unsigned t, bool attacking) {
	const double demand = std::max(1e-9, catalog.defines.get("NDiplomacy.PEACE_COST_DEMAND_PROVINCE", 0.8));
	preview_catalog::war plain = war;
	plain.goal_provinces.clear();
	plain.goal_province = 0;
	double value = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, t, catalog.province_profiles.size()))
		if(catalog.owners[p] == t) value += preview_peace_province_cost(catalog, uint16_t(p), plain) / demand;
	double cost = catalog.defines.get("NDiplomacy.PEACE_COST_BECOME_VASSAL", 0.8) * value;
	if(preview_vassal_is_war_goal(catalog, war, attacking)) cost *= war.goal_peace_cost;
	return cost;
}
inline preview_peace_terms preview_peace_demands(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking, double cap = 100.0) {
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
		if(terms.cost + cost <= cap) {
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
inline double preview_peace_dip_cost(preview_catalog const& catalog, preview_peace_terms const& terms) {
	return std::min(catalog.defines.get("NDiplomacy.MAX_PEACE_TREATY_COST", 200.0), std::floor(terms.non_goal_cost) * catalog.defines.get("NCountry.PS_DEMAND_NON_WARGOAL_PEACE", 2.5));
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
// Aggressive expansion as each other country takes it (FUN_140385d40; the peace treaty adds it through FUN_140383ef0 as
// the opinion modifier aggressive_expansion, -1 a point). From the province's AE A (preview_peace_province_ae):
// - A is cut 90% for the conqueror's own subject, 50% for its ally or a country at war on its side (FUN_140388210; a
//   33% case under a war condition is not identified);
// - A x (1 + AE_ATTACKER_DEVELOPMENT x 10 x the conqueror's development, at most 0.5 - the same for the loser's
//   development with AE_DEFENDER_DEVELOPMENT): as traced, 0.01 x 10 per point of raw development, so the 0.5 cap is
//   reached at 5 development (the define's comment says 1000; the code is followed);
// - A x (1 + AE_PRIMITIVES) for a primitive observer; A x 0.67 when the conqueror already has a core there and the
//   observer has none;
// - divided by 1 + AE_DISTANCE_BASE x (d - 50) / 100 when the observer has no core there, d being the shortest
//   great-circle distance in map pixels from the observer's provinces (FUN_1402d2250);
// - times f = 1 + AE_SAME_CULTURE (province culture = the observer's) or AE_SAME_CULTURE_GROUP, + AE_SAME_RELIGION (the
//   loser's religion = the observer's; + AE_INFIDEL_CONQUEST when the conqueror is of another religion group),
//   AE_SAME_RELIGION_GROUP or AE_DIFFERENT_RELIGION, + AE_HRE_INTERNAL (an HRE province, observer's capital in the HRE),
//   + AE_SAME_OVERLORD (the observer's overlord is the loser's; the conqueror's and loser's overlord observing: f = 1.5);
// - times 1 + ae_impact (at least -0.9) and max(0.01, 1 - administrative efficiency), at least 0.
// Not ported: spy networks (no espionage in the preview) and the emperor's reform that blocks AE inside the HRE. The
// observers are the countries whose capital the conqueror knows (preview_spread_ae).
inline double preview_observer_ae(preview_catalog const& catalog, unsigned actor, unsigned observer, uint16_t p, double base) {
	if(!actor || !observer || actor == observer || observer >= catalog.countries.size() || actor >= catalog.countries.size() ||
			p >= catalog.province_profiles.size() || base <= 0) return 0.0;
	auto const& profile = catalog.province_profiles[p];
	auto const& a = catalog.countries[actor];
	auto const& o = catalog.countries[observer];
	const unsigned owner_id = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	static preview_country const nobody{};
	auto const& owner = owner_id && owner_id < catalog.countries.size() ? catalog.countries[owner_id] : nobody;
	double f = 1.0;
	if(a.overlord == observer && owner.overlord == observer) f = 1.5;
	if(o.overlord && owner.overlord == o.overlord) f += .5;
	if(!profile.culture_key.empty() && profile.culture_key == o.culture_key) f += .5;
	else if(!profile.culture_key.empty() && catalog.culture_group_of(profile.culture_key) == o.culture_group_key) f += .25;
	if(!owner.religion_key.empty() && owner.religion_key == o.religion_key) {
		f += .5;
		if(a.religion_group_key != owner.religion_group_key) f += .25;
	} else if(owner.religion_group_key == o.religion_group_key) f += 0.0;
	else f += -.5;
	const bool observer_hre = o.capital && o.capital < catalog.province_profiles.size() && catalog.province_profiles[o.capital].hre;
	if(profile.hre && observer_hre) f += .5;
	double amount = base;
	const bool at_war_together = std::ranges::any_of(catalog.wars, [&](auto const& w) {
		const auto on = [&](std::vector<unsigned> const& side) { return std::ranges::find(side, actor) != side.end() && std::ranges::find(side, observer) != side.end(); };
		return on(w.attackers) || on(w.defenders);
	});
	if(o.overlord == actor) amount -= .9 * amount;
	else if(at_war_together || std::ranges::find(o.allies, actor) != o.allies.end()) amount -= .5 * amount;
	const auto development_of = [&](unsigned id) {
		double total = 0;
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] == id) total += catalog.province_profiles[q].development[0] + catalog.province_profiles[q].development[1] + catalog.province_profiles[q].development[2];
		return total;
	};
	const double attacker = std::min(.5, .01 * 10.0 * development_of(actor)), defender = owner_id ? std::min(.5, .01 * 10.0 * development_of(owner_id)) : 0.0;
	amount += amount * attacker - amount * defender;
	if(catalog.primitive_tech_groups.contains(o.technology_group_key)) amount += amount * -.75;
	const auto core_of = [&](unsigned id) { return std::ranges::find(profile.core_countries, id) != profile.core_countries.end(); };
	if(core_of(actor) && !core_of(observer)) amount -= amount * .33;
	if(amount > 0 && !core_of(observer)) {
		const auto where = [&](size_t q) {
			const auto at = q < catalog.army_positions.size() ? catalog.army_positions[q] : glm::vec2(-1.f);
			return glm::vec2(glm::radians(72.f - at.y * 132.f), glm::radians(at.x * 360.f - 180.f));
		};
		const auto target = where(p);
		double distance = 64000.0;
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q) {
			if(catalog.owners[q] != observer) continue;
			if(q == p) { distance = 0; break; }
			const auto at = where(q);
			const double h = std::pow(std::sin((at.x - target.x) / 2.0), 2.0) + std::cos(at.x) * std::cos(target.x) * std::pow(std::sin((at.y - target.y) / 2.0), 2.0);
			distance = std::min(distance, 2.0 * std::asin(std::sqrt(std::clamp(h, 0.0, 1.0))) * 5632.0 / (2.0 * 3.14159265358979323846));
		}
		const double divisor = 1.0 + .75 * std::max(0.0, distance - 50.0) / 100.0;
		if(divisor > 1.0) amount /= divisor;
	}
	amount *= f;
	amount *= 1.0 + std::max(-.9, preview_country_modifier(a, "ae_impact"));
	amount *= std::max(.01, 1.0 - preview_country_modifier(a, "administrative_efficiency"));
	return std::max(0.0, amount);
}
// Adds `amount` points of aggressive expansion to every other country's opinion of the conqueror (opinion -1 a point,
// min -1000, yearly_decay 2: common/opinion_modifiers aggressive_expansion).
inline void preview_make_subject(preview_catalog& catalog, unsigned overlord, unsigned subject, std::string const& type); // eu4_preview_events.hpp
// Spreads `base` points of aggressive expansion for province p (the observers' factors from p) to the observers.
inline void preview_spread_ae_amount(preview_catalog& catalog, unsigned actor, uint16_t p, double base) {
	const auto found = catalog.opinion_modifiers.find("aggressive_expansion");
	if(found == catalog.opinion_modifiers.end() || base <= 0) return;
	auto const& d = found->second;
	for(unsigned observer = 1; observer < catalog.countries.size(); ++observer) {
		if(observer == actor || !catalog.countries[observer].owned) continue;
		// Only a country whose capital the conqueror has discovered takes it (FUN_1409cbeb0: the observer's capital's
		// discovered-by bits +0x5e0 hold the conqueror, for a capital that tracks discovery, +0x959 & 0x10).
		const uint16_t capital = uint16_t(catalog.countries[observer].capital);
		if(capital && capital < catalog.province_profiles.size() && !preview_knows_province(catalog, actor, capital)) continue;
		const double amount = preview_observer_ae(catalog, actor, observer, p, base);
		if(amount <= 0) continue;
		auto& c = catalog.countries[observer];
		auto existing = std::ranges::find_if(c.opinions, [&](auto const& o) { return o.target == actor && o.modifier == "aggressive_expansion"; });
		if(existing == c.opinions.end()) { c.opinions.push_back({actor, "aggressive_expansion", 0.0, INT_MAX}); existing = std::prev(c.opinions.end()); }
		existing->value = std::clamp(existing->value + d.opinion * amount, double(d.min), double(std::max(d.min, d.max)));
	}
}
inline void preview_spread_ae(preview_catalog& catalog, unsigned actor, uint16_t p, preview_catalog::war const* war = nullptr) {
	preview_spread_ae_amount(catalog, actor, p, preview_peace_province_ae(catalog, p, actor, war));
}
inline std::vector<uint16_t> preview_enforce_peace(preview_catalog& catalog, size_t war_index, bool attacking, double* score_taken = nullptr,
		std::vector<uint16_t> const* chosen = nullptr, double accepted_cap = -1.0, std::vector<unsigned> const* vassals = nullptr) {
	std::vector<uint16_t> taken;
	if(war_index >= catalog.wars.size()) return taken;
	auto const& war = catalog.wars[war_index];
	// accepted_cap >= 0: a deal the other side accepted (preview_ai_peace_day), worth at most that much war score.
	if(accepted_cap < 0 && preview_war_score(catalog, war, attacking) < 100.0) return taken;
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	const unsigned winner = ours.front(), loser = theirs.front();
	auto terms = chosen ? preview_peace_terms_of(catalog, war, *chosen) : preview_peace_demands(catalog, war, attacking, accepted_cap >= 0 ? accepted_cap : 100.0);
	if(vassals)
		for(const auto t : *vassals) {
			terms.vassals.push_back(t);
			const double c = preview_peace_vassal_cost(catalog, war, t, attacking);
			terms.cost += c;
			if(!preview_vassal_is_war_goal(catalog, war, attacking)) terms.non_goal_cost += c;
		}
	if(terms.cost > 100.0) return taken;
	const double spent = terms.cost;
	taken = terms.provinces;
	// Prestige (eu4.exe FUN_1409a6e10), per province: min(development, AE_PROVINCE_CAP 30) x PO_DEMAND_PROVINCES_PRESTIGE
	// (0.25) x the war goal's prestige_factor (the attacker's goal provinces; 1 otherwise), at most MAX_PEACE_TREATY_PRESTIGE (100); the winner gains it and the
	// loser loses it. Not modelled: a /10 under a condition not identified (FUN_1409fabe0) and a x(1 - a country value).
	// The province's owner loses it (the enemy leader, or another country of its side when the deal takes from it).
	const auto from = [&](uint16_t p) { const unsigned o = catalog.owners[p]; return o && o < catalog.countries.size() ? o : loser; };
	for(const auto p : taken) {
		const double prestige = preview_peace_province_prestige(catalog, p, war, attacking);
		catalog.countries[winner].prestige = std::clamp(catalog.countries[winner].prestige + prestige, -100.0, 100.0);
		catalog.countries[from(p)].prestige = std::clamp(catalog.countries[from(p)].prestige - prestige, -100.0, 100.0);
	}
	for(const auto p : taken) preview_spread_ae(catalog, winner, p, &war); // before the owner changes (FUN_140385d40 reads it)
	// Vassalization (po_become_vassal): prestige FUN_1409aed40 = PO_BECOME_VASSAL_PRESTIGE x the vassal's development
	// (+0xe24) x the war goal's prestige_factor as its option, at most MAX_PEACE_TREATY_PRESTIGE (its x (1 - a strength
	// ratio) is not identified); aggressive expansion FUN_1409aef20 = PO_BECOME_VASSAL_AE x the development x the war
	// goal's badboy_factor as its option (DEFENDER_AE_MULT for a defender's demand), at most MAX_PEACE_TREATY_AE, spread
	// to the observers as a province's is (preview_spread_ae, from the vassal's capital); the vassal becomes the
	// winner's subject of the vassal type (preview_make_subject).
	for(const auto t : terms.vassals) {
		if(t >= catalog.countries.size() || !catalog.countries[t].owned || catalog.countries[t].overlord) continue;
		double development = 0;
		for(const size_t p : preview_provinces_of(catalog.owners, t, catalog.province_profiles.size()))
			if(catalog.owners[p] == t) { auto const& d = catalog.province_profiles[p].development; development += d[0] + d[1] + d[2]; }
		auto const& d = catalog.defines;
		const bool goal = preview_vassal_is_war_goal(catalog, war, attacking);
		const double prestige = std::min(d.get("NDiplomacy.MAX_PEACE_TREATY_PRESTIGE", 100.0),
			d.get("NDiplomacy.PO_BECOME_VASSAL_PRESTIGE", 0.25) * development * (goal ? war.goal_prestige : 1.0));
		catalog.countries[winner].prestige = std::clamp(catalog.countries[winner].prestige + prestige, -100.0, 100.0);
		catalog.countries[t].prestige = std::clamp(catalog.countries[t].prestige - prestige, -100.0, 100.0);
		const double ae = std::min(d.get("NDiplomacy.MAX_PEACE_TREATY_AE", 100.0), d.get("NDiplomacy.PO_BECOME_VASSAL_AE", 0.5) * development *
			(goal ? war.goal_badboy : attacking ? 1.0 : d.get("NDiplomacy.DEFENDER_AE_MULT", 0.75)));
		if(const auto capital = catalog.countries[t].capital; capital && capital < catalog.province_profiles.size())
			preview_spread_ae_amount(catalog, winner, capital, ae);
		if(std::FILE* log = preview_war_log())
			std::fprintf(log, "vassalize %d %s %s %.0f\n", int((catalog.start_days + catalog.today) / 365), catalog.countries[winner].tag.c_str(), catalog.countries[t].tag.c_str(), development);
	}
	// Revanchism (CPeaceOffer::Execute_UpdateWarScoreImpact FUN_140990770): the loser gains the war score cost of the
	// ceded provinces that were its cores, at most 100 (a factor from FUN_140d959b0 is taken as 1).
	{
		std::unordered_map<unsigned, double> gained;
		for(const auto p : taken)
			if(std::ranges::find(catalog.province_profiles[p].core_countries, from(p)) != catalog.province_profiles[p].core_countries.end())
				gained[from(p)] += preview_peace_province_cost(catalog, p, war);
		for(auto const& [who, amount] : gained)
			catalog.countries[who].revanchism = std::clamp(catalog.countries[who].revanchism + amount, 0.0, 100.0);
	}
	// Conquest autonomy (the province's SetOwner FUN_140a020f0, with the conquest flags a peace cession passes,
	// peacetreatyimplementation.cpp:824/856): local autonomy rises to NEconomy.AUTONOMY_AT_CONQUEST (50), or
	// AUTONOMY_AT_CONQUEST_CLAIM (40) with the new owner's claim, AUTONOMY_AT_CONQUEST_CORE (0) with its core; never lowered
	// (FUN_140a1a630 adds the difference). Manpower and sailors, computed with (1 - autonomy), are rescaled as
	// add_local_autonomy does.
	for(const auto p : taken) {
		auto& profile = catalog.province_profiles[p];
		const bool core = std::ranges::find(profile.core_countries, winner) != profile.core_countries.end();
		const bool claim = std::ranges::find(profile.claim_countries, winner) != profile.claim_countries.end();
		const double target = core ? catalog.defines.get("NEconomy.AUTONOMY_AT_CONQUEST_CORE", 0.0) :
			claim ? catalog.defines.get("NEconomy.AUTONOMY_AT_CONQUEST_CLAIM", 40.0) : catalog.defines.get("NEconomy.AUTONOMY_AT_CONQUEST", 50.0);
		const double before = profile.local_autonomy;
		if(before >= target) continue;
		profile.local_autonomy = std::clamp(target, 0.0, 100.0);
		if(before < 100.0) {
			const double ratio = (100.0 - profile.local_autonomy) / (100.0 - before);
			if(p < catalog.province_manpower.size()) catalog.province_manpower[p] *= ratio;
			if(p < catalog.province_sailors.size()) catalog.province_sailors[p] *= ratio;
		}
	}
	{
		std::vector<unsigned> ceders;
		for(const auto p : taken) if(std::ranges::find(ceders, catalog.owners[p]) == ceders.end()) ceders.push_back(catalog.owners[p]);
		for(const auto p : taken) { catalog.owners[p] = winner; catalog.controllers[p] = winner; }
		for(const auto ceder : ceders) preview_drop_stale_states(catalog, ceder);
	}
	for(const auto t : terms.vassals)
		if(t < catalog.countries.size() && catalog.countries[t].owned && !catalog.countries[t].overlord) {
			const auto& types = catalog.subject_types;
			preview_make_subject(catalog, winner, t, types.contains("vassal") || types.empty() ? "vassal" : types.begin()->first);
		}
	// Separatism starts with the new owner (eu4_preview_events.hpp preview_separatism_years).
	if(catalog.province_conquered_year.size() < catalog.owners.size()) catalog.province_conquered_year.resize(catalog.owners.size(), INT_MIN);
	for(const auto p : taken) catalog.province_conquered_year[p] = (catalog.start_days + int(catalog.today)) / 365;
	if(!taken.empty()) catalog.conquerors.insert(winner);
	for(const auto side : {&ours, &theirs}) for(const auto id : *side) catalog.war_veterans.insert(id);
	for(const auto side : {&ours, &theirs}) for(const auto id : *side) if(id < catalog.countries.size()) {
		catalog.countries[id].last_war_ended = catalog.start_days + int(catalog.today); catalog.countries[id].last_war_known = true; }
	if(score_taken) *score_taken = spent;
	// Everything else the two sides hold of each other goes back to its owner.
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p) {
		const bool ours_held = std::ranges::find(ours, catalog.owners[p]) != ours.end() && std::ranges::find(theirs, catalog.controllers[p]) != theirs.end();
		const bool theirs_held = std::ranges::find(theirs, catalog.owners[p]) != theirs.end() && std::ranges::find(ours, catalog.controllers[p]) != ours.end();
		if(ours_held || theirs_held) { catalog.controllers[p] = catalog.owners[p]; taken.push_back(uint16_t(p)); }
	}
	catalog.wars.erase(catalog.wars.begin() + std::ptrdiff_t(war_index));
	// Sieges between countries no longer at war end with the peace (the next day's siege pass would only lift them after
	// the day's earlier steps had read them; Harbor #232: PRM's siege of 1077, ceded to KAZ, outlived the peace).
	std::erase_if(catalog.sieges, [&](auto const& s) {
		const unsigned holder = s.province < catalog.controllers.size() ? catalog.controllers[s.province] : 0u;
		if(!holder || !s.besieger || holder == s.besieger) return true;
		return !std::ranges::any_of(catalog.wars, [&](auto const& w) {
			const bool a_att = std::ranges::find(w.attackers, s.besieger) != w.attackers.end(), a_def = std::ranges::find(w.defenders, s.besieger) != w.defenders.end();
			const bool b_att = std::ranges::find(w.attackers, holder) != w.attackers.end(), b_def = std::ranges::find(w.defenders, holder) != w.defenders.end();
			return (a_att && b_def) || (a_def && b_att);
		});
	});
	return taken;
}
}
}
