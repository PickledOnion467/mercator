#pragma once
// The AI's monarch-power spending: technology and development (eu4.exe FUN_1400ba2b0, ai.cpp; docs/EU4_AI_TRACE.md
// "The AI's monarch-power spending tree").
#include "world_preview_catalog.hpp"
#include "eu4_preview_technology.hpp"
#include "eu4_preview_development.hpp"
#include "eu4_preview_ideas.hpp"
#include "eu4_preview_cores.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <array>
#include <random>
#include <cstdio>
#include <cstdlib>

namespace extension {
namespace {
// The most power a country can hold (FUN_14037f280): POWER_MAX (999) x (1 + two modifiers), and never less than the
// largest of its three current powers. The two modifiers (index 0x96 of the static list and the type's) are taken as 0.
inline double preview_ai_max_power(preview_catalog const& catalog, preview_country const& c) {
	return std::max({catalog.defines.get("NCountry.POWER_MAX", 999.0), c.military.power[0], c.military.power[1], c.military.power[2]});
}
// The development pick (FUN_1400bde10 -> FUN_1400bcb50 with the country itself) for power type k with threshold t:
// the province with the highest value, or 0.
// - skipped above 50 autonomy, and with t > 0 when the development is at least cap x 1000 / t, cap =
//   max(DEVELOPMENT_CAP_BASE (10), DEVELOPMENT_CAP_MULT (2) x the original development);
// - s = PS_IMPROVE_PROVINCE_BASE (50) x 1000 / the cost (FUN_1403e9a20, preview_development_cost), x 0.5 (the x 1.25 of
//   the estate flag +0x22a0 / +0xd0 is taken as not holding), x 2/3 for another culture of the same group and x 0.5 for
//   another group, the same by religion; dropped below t. s is fixed point: 1000 when the cost equals the base, so the
//   tree's thresholds 2000 / 1000 / 660 / 330 ask for a cost of 1/4, 1/2, 3/4 and 1.5 x the base after the x 0.5;
// - value = (1000 - 10 x autonomy) x s x 10 (FUN_140a0d180 taken as 0, the building-table value as 1000);
// - the type's balance (k's part P against the other two A and B): skipped when P > 3A or P > 3B; x 0.25 unless
//   P <= 2A and P <= 2B; then x 0.75 when P is above both.
// Not ported (taken as neutral): the two building flags (x 1000 / 900, x 4/3, cost / 2), the capital's and the home
// trade node's factors, the gold-mine depletion term for diplomatic power, FUN_140a1d200 (x 0.75), FUN_1403e6ec0 beyond
// ownership.
// options: what does not depend on k or t (s before its threshold, the autonomy) for the country's provinces, worked out on
// the first call and kept by the caller while nothing the cost depends on changes.
struct preview_development_options {
	struct entry { uint16_t province; int autonomy; int64_t s; };
	bool ready = false;
	std::vector<entry> list;
};
// The development each province started with, recorded the first time the AI considers developing.
inline void preview_note_original_development(preview_catalog& catalog) {
	if(catalog.original_development.size() == catalog.province_profiles.size()) return;
	catalog.original_development.assign(catalog.province_profiles.size(), 0);
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		auto const& d = catalog.province_profiles[p].development;
		catalog.original_development[p] = d[0] + d[1] + d[2];
	}
}
inline void preview_fill_development_options(preview_catalog const& catalog, unsigned country, preview_development_options& options) {
	options.ready = true;
	options.list.clear();
	auto const& c = catalog.countries[country];
	const auto culture_group = catalog.culture_group_of(c.culture_key);
	const auto religion_group = catalog.religion_group_of(c.religion_key);
	const int64_t base = std::max<int64_t>(1, catalog.defines.get_int("NCountry.PS_IMPROVE_PROVINCE_BASE", 50));
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size())) {
		auto const& prof = catalog.province_profiles[p];
		if(prof.kind != preview_province_kind::land) continue;
		const int autonomy = int(std::lround(prof.local_autonomy * 1000.0));
		if(autonomy > 50000) continue;
		const int64_t cost = int64_t(std::lround(preview_development_cost(catalog, uint16_t(p), country) * 1000.0));
		if(cost <= 0) continue;
		int64_t s = base * 1000 * 1000 / cost; // (base x 1000) x 1000 / (cost x 1000): 1000 at a cost of the base
		s = s * 1000 / 2000;
		if(!prof.culture_key.empty() && prof.culture_key != c.culture_key)
			s = catalog.culture_group_of(prof.culture_key) == culture_group ? s * 1000 / 1500 : s * 1000 / 2000;
		if(!prof.religion_key.empty() && prof.religion_key != c.religion_key)
			s = catalog.religion_group_of(prof.religion_key) == religion_group ? s * 1000 / 1500 : s * 1000 / 2000;
		options.list.push_back({uint16_t(p), autonomy, s});
	}
}
inline uint16_t preview_ai_development_pick(preview_catalog const& catalog, unsigned country, size_t k, int t, preview_development_options& options) {
	if(!options.ready) preview_fill_development_options(catalog, country, options);
	const int cap_base = catalog.defines.get_int("NAI.DEVELOPMENT_CAP_BASE", 10), cap_mult = catalog.defines.get_int("NAI.DEVELOPMENT_CAP_MULT", 2);
	uint16_t best = 0;
	int64_t best_value = 0;
	for(auto const& [p, autonomy, s] : options.list) {
		if(s < t) continue;
		const auto& d = catalog.province_profiles[p].development;
		const int dev = d[0] + d[1] + d[2];
		if(t > 0) {
			const int cap = std::max(cap_base, cap_mult * catalog.original_development[p]);
			if(int64_t(cap) * 1000 / t <= dev) continue;
		}
		int64_t value = (1000 - autonomy / 100) * ((int64_t(10000) * 1000 / 1000) * s / 1000) / 1000;
		const int P = d[k], A = d[(k + 1) % 3], B = d[(k + 2) % 3];
		if(P > 3 * A || P > 3 * B) continue;
		if(P <= 2 * A && P <= 2 * B) {
			if(A < P && B < P) value = value * 750 / 1000;
		} else value = value * 250 / 1000;
		if(value > best_value || !best) { best_value = value; best = uint16_t(p); }
	}
	return best;
}
inline uint16_t preview_ai_development_pick(preview_catalog& catalog, unsigned country, size_t k, int t) {
	preview_note_original_development(catalog);
	preview_development_options options;
	return preview_ai_development_pick(catalog, country, k, t, options);
}
// The AI makes states (FUN_1400a63c0, every day in the AI pass FUN_1400b0fa0). While the governing capacity used
// (+0xe2c) is below the capacity (FUN_1403f2e10), each area the country owns land in but that is not its state
// (FUN_1403f1cd0) is scored by FUN_1400a0e40: the owned provinces' development (FUN_1403f12e0), when making it a state
// keeps the used capacity within the capacity (the cost as a state less the cost as a territory, FUN_140a2e6f0),
// CanMakeState holds (FUN_1403f34f0: preview_can_make_state) and the country owns the whole area or its development is
// above the autonomy-adjusted development (+0xe20) / 250. The best (first of equals) becomes a state through its first
// owned province (command 0x165). Not ported: the trade-company preference (FUN_14009b7e0, an area of eligible trade
// company provinces) and the province flag +0x958 bit 4 that vetoes an area; areas are taken in province order, not the
// country's area list (+0x98a0). Returns whether a state was made.
inline bool preview_ai_make_states(preview_catalog& catalog, unsigned player) {
	// One pass: the AI countries' territory areas, with their first owned province, owned count and development.
	struct candidate { unsigned country; std::string const* area; uint16_t first; unsigned owned; double development; };
	std::vector<candidate> list;
	std::unordered_map<std::string, size_t> index;
	std::unordered_map<std::string, unsigned> area_size;
	if(catalog.states.empty()) return false;
	std::string state_key; // "area|owner", in one buffer for all provinces
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		auto const& profile = catalog.province_profiles[p];
		if(profile.kind != preview_province_kind::land || profile.area_key.empty()) continue;
		++area_size[profile.area_key];
		const unsigned o = catalog.owners[p];
		if(!o || preview_human(catalog, o, player) || o >= catalog.countries.size()) continue;
		state_key.assign(profile.area_key);
		state_key += '|';
		state_key += std::to_string(o);
		if(catalog.states.contains(state_key)) continue;
		const double development = double(profile.development[0] + profile.development[1] + profile.development[2]);
		const auto [at, made] = index.try_emplace(state_key, list.size());
		if(made) list.push_back({o, &profile.area_key, uint16_t(p), 0, 0.0});
		list[at->second].owned += 1;
		list[at->second].development += development;
	}
	bool any = false;
	std::map<unsigned, std::vector<size_t>> by_country; // in country order
	for(size_t j = 0; j < list.size(); ++j) by_country[list[j].country].push_back(j);
	for(auto const& [country, mine] : by_country) {
		auto& k = catalog.countries[country];
		if(!k.owned) continue;
		const double capacity = preview_governing_capacity(k), used = preview_governing_used(catalog, country);
		if(!(used < capacity)) continue;
		const double threshold = preview_autonomy_adjusted_development(catalog, country) / 250.0;
		double best_score = 0;
		size_t best = SIZE_MAX;
		for(const auto j : mine) {
			auto const& c = list[j];
			const auto size = area_size.find(*c.area);
			if(!(c.owned >= (size == area_size.end() ? 0u : size->second) || c.development > threshold)) continue;
			if(!preview_can_make_state(catalog, country, c.first)) continue;
			const double as_territory = preview_governing_used(catalog, country, c.area);
			const std::string key = *c.area + "|" + std::to_string(country);
			catalog.states.insert_or_assign(key, true);
			const double as_state = preview_governing_used(catalog, country, c.area);
			catalog.states.erase(key);
			if(used + (as_state - as_territory) > capacity) continue;
			if(c.development > best_score) { best_score = c.development; best = j; }
		}
		if(best != SIZE_MAX && preview_make_state(catalog, country, list[best].first)) {
			any = true;
			if(static const bool debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr; debug)
				std::fprintf(stderr, "ai state %s %s\n", k.tag.c_str(), list[best].area->c_str());
		}
	}
	return any;
}
// The AI's idea-group choice (FUN_14009dcf0, ai.cpp, called by the daily AI pass FUN_1400b0fa0 every day; it returns
// at once while every slot is taken). AI_USES_HISTORICAL_IDEA_GROUPS is 0, so the historical branch is skipped and
// every allowed group (preview_idea_group_allowed: a free slot, not chosen, its trigger, the same-category cap of
// FUN_14084f430) gets, in 17.15 fixed point:
// - v = ai_will_do (FUN_14084f0d0, x 1000) / 10;
// - x 0.1 when the group's category already has more groups chosen than another category, unless the category's
//   technology leads by 2 or more (for military, also when no administrative or diplomatic group is chosen);
// - in the leading technology's category: x (0.8 + 0.4 x the lead), and x (lead - 1) beyond a lead of 3;
// - x 2 for the country's historical_idea_groups (outside custom and random setups);
// - then a draw rand % int(v) when int(v) > 0; the highest wins (ties: the first in file order).
// The group flag at +8 (counted per category) and the predicate of vtable +0x18 are taken as holding for every group.
inline bool preview_ai_choose_idea_group(preview_catalog& catalog, unsigned country, int year, std::mt19937& dice) {
	auto& c = catalog.countries[country];
	if(!c.owned || c.idea_choices.size() >= preview_idea_slots(catalog, c)) return false;
	const int adm = int(c.tech[0]), dip = int(c.tech[1]), mil = int(c.tech[2]);
	int lead = 3, gap = 0;
	if(adm < mil && dip < mil) { lead = 2; gap = mil - std::max(adm, dip); }
	else if(adm < dip && mil < dip) { lead = 1; gap = dip - std::max(adm, mil); }
	else if(dip < adm && mil < adm) { lead = 0; gap = adm - std::max(dip, mil); }
	std::array<int, 3> chosen{};
	for(auto const& choice : c.idea_choices) ++chosen[std::min(2u, catalog.idea_groups[choice.group].category)];
	const auto [n_adm, n_dip, n_mil] = chosen;
	int64_t best_value = -0x8000;
	size_t best = catalog.idea_groups.size();
	const preview_trigger_scope scope{&catalog, country, year, 0, country};
	for(size_t g = 0; g < catalog.idea_groups.size(); ++g) {
		if(!preview_idea_group_allowed(catalog, country, g, year)) continue;
		auto const& def = catalog.idea_groups[g];
		int64_t w = 1000;
		if(def.ai_will_do) w = std::llround(preview_ai_will_do(*catalog.event_documents[def.document], def.ai_will_do, scope) * 1000.0);
		if(w > 1000000000 || w < -300000) w = 300000000; // FUN_14084f0d0's bound
		int64_t v = ((w << 30) / 32768000) * 3276800 >> 15;
		const auto tenth = [&] { v = ((v << 15) / 5) >> 16; };
		const unsigned k = std::min(2u, def.category);
		if(k == 0) {
			if((n_dip < n_adm || n_mil < n_adm) && (gap < 2 || lead != 0)) tenth();
		} else if(k == 1) {
			if((n_adm < n_dip || n_mil < n_dip) && !(gap > 1 && lead == 1)) tenth();
		} else {
			if((n_dip < n_mil || n_adm < n_mil || (n_adm == 0 && n_dip == 0)) && !(gap > 1 && lead == 2)) tenth();
		}
		if(int(k) == lead) {
			v = v * ((int64_t(gap * 400 + 800) << 30) / 32768000) >> 15;
			if(gap > 3) v = v * (gap - 1);
		}
		if(std::ranges::find(c.historical_idea_groups, def.key) != c.historical_idea_groups.end()) v *= 2;
		if(const int64_t whole = v >> 15; whole > 0) v = int64_t(dice() % uint64_t(whole)) << 15;
		if(v > best_value) { best_value = v; best = g; }
	}
	if(best >= catalog.idea_groups.size()) return false;
	static const bool debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr;
	if(debug) std::fprintf(stderr, "ai spend %s group %s\n", c.tag.c_str(), catalog.idea_groups[best].key.c_str());
	return preview_choose_idea_group(catalog, country, best, year);
}
// The AI buys an idea of category t (FUN_1400b71c0): among its chosen groups of that category with ideas left, the
// one with the highest (k + 1) x 1000, k = the ideas taken when finishing (the third argument) or else a draw rand % 5
// per group; ties keep the first. Bought when PS_BUY_IDEA's cost (FUN_1409526d0) is within the power less the AI's
// short-term pool.
inline bool preview_ai_buy_idea(preview_catalog& catalog, unsigned country, size_t t, bool finish, std::mt19937& dice) {
	auto& c = catalog.countries[country];
	size_t slot = c.idea_choices.size();
	int best = 0;
	for(size_t s = 0; s < c.idea_choices.size(); ++s) {
		auto const& choice = c.idea_choices[s];
		auto const& def = catalog.idea_groups[choice.group];
		if(std::min(2u, def.category) != t || choice.taken >= def.idea_modifiers.size()) continue;
		const int k = finish ? int(choice.taken) : int(dice() % 5);
		if(best < k * 1000 + 1000) { best = k * 1000 + 1000; slot = s; }
	}
	const double cost = preview_idea_cost(catalog, c);
	if(slot >= c.idea_choices.size() || cost > c.military.power[t] - c.ai_pool[t]) return false;
	if(!preview_buy_idea(catalog, country, slot)) return false;
	preview_ai_pool_add(catalog.defines, c, t, -int(cost)); // the executor's pool update (FUN_14094fad0)
	return true;
}
// FUN_1400bea40: the military block's test for strengthening the government.
inline bool preview_ai_wants_strengthen_government(preview_catalog const& catalog, preview_country const& c) {
	if(preview_uses_horde_unity(catalog, c)) return c.horde_unity < 80.0;
	if(c.gov_monarchy) return c.legitimacy < 80.0;
	if(!c.gov_meritocracy && (c.gov_republic || c.gov_dictatorship)) return c.republican_tradition < 90.0;
	return c.gov_devotion && !c.gov_meritocracy && c.devotion < 80.0;
}
// One AI's pass over its three powers (FUN_1400ba2b0, devspend.txt), run on its 15-day slot. Per power:
// - d = the tree's cost modifier x 1000 + TECH_AHEAD_OF_TIME (0.1) x 1000 per year the next level is ahead + half the
//   missing institutions' penalty x 1000 (administrative and diplomatic: unless that tree is behind); "may buy" is the
//   technology balance (a tree more than 3 levels ahead of another is held back, the military one at 5 unless at war);
//   "behind" is the tree 3 or more levels behind military and not ahead of the third; "war" is being at war;
// - the idea flags of the category: a chosen group with fewer than 2 ideas, one with one idea left, or an unfinished
//   group of any category chosen after the first unfinished one of this category (the group flag +0x5b0 is taken as
//   unset); "left" is the ideas left in the category's groups;
// - each block runs only when the power less the pool is above 10 + a country value (+0x3e8 / +0x3ec / +0x3f0,
//   taken as 0; the pool is AI +0x3c, FUN_14009bc20 / FUN_1400bcae0), and stops at the first step that applies, whether
//   or not the purchase goes through:
//   administrative (after its opening: coring at 25% overextension, stability below 0, coring, stability below 1): may & d <= -101 tech; behind & d <= 99 tech; flags idea (finishing); inflation at least
//     10 reduce inflation; may & d <= -51 tech; behind & d <= 199 tech; left idea (drawn); inflation above 2 reduce
//     inflation; may & d <= 199 tech; develop 2000; may & level's year reached tech;
//     develop 1000; stability below 2 & power >= max / 2 stability; may & level within 5 years & power >= max / 2 tech;
//     develop 660; stability below 3 & power >= max / 2 stability; may & (level within 10 years or power at the
//     maximum) tech; develop 330;
//   diplomatic: may & d < -100 tech; flags idea; may & d < 0 tech; may & behind & d < 250 tech; left > 4 idea;
//     may & behind & d < 500 tech; left idea; may & d < 100 tech; may & d < 300 tech; develop 2000; develop 1000;
//     may & level within 5 years & power >= max / 2 tech; develop 660; may & (level within 10 years or power at the
//     maximum) tech; develop 330;
//   military: may & d <= -51 tech; war & d < 150 tech; flags idea (finishing); may & d < 0 tech; war & d < 250 tech;
//     left idea (drawn); may & (d < 50 or the level's year reached) tech; develop 2000; then 1000 and 330.
// "develop t" ends the block when a province qualifies at threshold t (FUN_1400bde10), and develops it when the power is
// at least half the maximum, nothing was developed this pass and a draw % 3 == 1.
// Not ported, taken as not applying: the stability step for a finished administrative group (its predicate
// FUN_1407ac310 is not identified), the
// capital move, the diplomatic block's overextension, culture conversion, aggressive-expansion and claim steps
// (FUN_1400b7c90, FUN_1400b7ea0, FUN_1402a7270, FUN_1400a60b0, FUN_1400a5480), FUN_1400b8490 / FUN_1400b8850. The
// diplomatic idea calls' third argument is not visible in the decompile and is taken as finishing.
inline bool preview_ai_spend_power(preview_catalog& catalog, unsigned country, int year, std::mt19937& dice) {
	auto& c = catalog.countries[country];
	if(!c.owned) return false;
	bool changed = false;
	std::array<int, 3> level{};
	std::array<bool, 3> last{};
	for(size_t t = 0; t < 3; ++t) {
		level[t] = int(c.tech[t]);
		last[t] = c.tech[t] + 1 >= catalog.technologies[t].size();
	}
	const bool war = std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, country) != w.attackers.end() || std::ranges::find(w.defenders, country) != w.defenders.end();
	});
	const int adm = level[0], dip = level[1], mil = level[2];
	const bool dip_behind = mil - dip >= 3 && adm >= dip; // cVar4
	const bool adm_behind = mil - adm >= 3 && dip >= adm; // cVar5
	std::array<bool, 3> may{};
	may[0] = !(!adm_behind && (adm - dip > 3 || adm - mil > 3));
	may[1] = !(!dip_behind && (dip - mil > 3 || dip - adm > 3));
	may[2] = war || (mil - dip < 5 && mil - adm < 5);
	for(size_t t = 0; t < 3; ++t) if(last[t]) may[t] = false;
	static constexpr std::array<char const*, 3> category{"adm_tech_cost_modifier", "dip_tech_cost_modifier", "mil_tech_cost_modifier"};
	bool developed = false; // the AI's +0x82
	static const bool debug = std::getenv("MERCATOR_AI_SPEND_DEBUG") != nullptr; // stderr: each purchase
	if(debug && country == 1) std::fprintf(stderr, "ai spend day %d\n", int(catalog.today));
	const double max_power = preview_ai_max_power(catalog, c);
	// FUN_1400b6d00: +1 stability when PS_BOOST_STABILITY's cost is within the administrative power above the pool.
	// can_increase_stability (FUN_140382970; empty in vanilla common/scripted_functions, read for mods) and below 3. Comparison runs replay the
	// save's stability buys instead (MERCATOR_ROLLS_FILE "stability"), so there the step ends the block without buying.
	static const bool comparison = std::getenv("MERCATOR_ROLLS_FILE") != nullptr;
	const bool can_stab = c.stability < 3.0 && preview_scripted_function(catalog, "can_increase_stability", preview_trigger_scope{&catalog, country, preview_scripted_function_year(catalog)});
	const auto stability = [&] {
		const double cost = preview_stability_cost(catalog.defines, c);
		if(comparison || cost > c.military.power[0] - c.ai_pool[0]) return;
		c.military.power[0] -= cost;
		preview_ai_pool_add(catalog.defines, c, 0, -int(cost));
		preview_set_stability(catalog, country, c.stability + 1.0);
		preview_absolutism_action(catalog, country, "stability");
		if(debug) std::fprintf(stderr, "ai spend %s stability -> %d\n", c.tag.c_str(), int(c.stability));
		changed = true;
	};
	// Reducing inflation (FUN_1400b6e60, the precondition FUN_14038d5a0): inflation above 0, no may_not_reduce_inflation
	// (modifier 0xf0), the cost (FUN_1409526d0 case 0xf: PS_REDUCE_INFLATION 75 x (1 + inflation_action_cost, modifier
	// 0xa9), finished by FUN_1409524d0 with all_power_cost) within the administrative power above the pool; the executor
	// (FUN_14094fcb0 case 0xf) takes INFLATION_ACTION_REDUCTION (2) off, not below 0. The precondition's script check
	// (FUN_140accac0) is taken as passing.
	const double inflation_step = catalog.defines.get("NEconomy.INFLATION_ACTION_REDUCTION", 2.0);
	const auto reduce_inflation = [&] {
		if(c.military.inflation <= 0.0 || preview_country_modifier(c, "may_not_reduce_inflation") > 0.0) return;
		if(!preview_scripted_function_country(catalog, "can_reduce_inflation", country, nullptr)) return;
		const double cost = std::floor(catalog.defines.get("NCountry.PS_REDUCE_INFLATION", 75.0) * (1.0 + preview_country_modifier(c, "inflation_action_cost")) *
			std::max(0.1, 1.0 + preview_country_modifier(c, "all_power_cost")));
		if(cost > c.military.power[0] - c.ai_pool[0]) return;
		c.military.power[0] -= cost;
		preview_ai_pool_add(catalog.defines, c, 0, -int(cost));
		const double change = std::max(0.0, c.military.inflation - inflation_step) - c.military.inflation;
		c.military.inflation += change;
		for(auto const& [modifier, amount] : catalog.inflation_terms) c.start_modifiers[modifier] += change * amount;
		if(debug) std::fprintf(stderr, "ai spend %s inflation -> %.2f\n", c.tag.c_str(), c.military.inflation);
		changed = true;
	};
	// Coring (FUN_1400b67d0 / FUN_1400b6430 variant 0, FUN_1400b6880): an owned, controlled province without the core,
	// not being cored and without a missionary (FUN_1403819f0 through preview_start_core's rules). The candidates are
	// ordered by the cost x 1000, x 2 for a province of the primary culture's group (ascending, the first first); each
	// is cored when its cost is within the administrative power above the pool. Not ported: the colonial-subject region
	// test, the trade-company test (FUN_14009b7e0), FUN_14009fdf0 and the halving by FUN_1409fabe0 (taken as not
	// applying), and variant 1 (FUN_140a284e0).
	const auto coreable = [&](uint16_t p) {
		if(catalog.owners[p] != country || preview_has_core(catalog, p, country) || preview_coring(c, p)) return false;
		if(p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != country) return false;
		return !std::ranges::any_of(catalog.missionaries, [&](auto const& m) { return m.province == p; });
	};
	bool any_coreable = false;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size())) {
		any_coreable = coreable(uint16_t(p));
		if(any_coreable) break;
	}
	const auto core = [&] {
		const auto group = catalog.culture_group_of(c.culture_key);
		std::vector<std::pair<int64_t, uint16_t>> list;
		for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size())) {
			if(!coreable(uint16_t(p))) continue;
			int64_t v = int64_t(preview_core_cost(catalog, uint16_t(p), country)) * 1000;
			auto const& culture = catalog.province_profiles[p].culture_key;
			if(!culture.empty() && catalog.culture_group_of(culture) == group) v *= 2;
			list.emplace_back(v, uint16_t(p));
		}
		std::ranges::stable_sort(list, {}, &std::pair<int64_t, uint16_t>::first);
		for(auto const& [v, p] : list) {
			const double cost = preview_core_cost(catalog, p, country);
			if(cost > c.military.power[0] - c.ai_pool[0] || !preview_start_core(catalog, p, country)) continue;
			preview_ai_pool_add(catalog.defines, c, 0, -int(cost));
			if(debug) std::fprintf(stderr, "ai spend %s core province %u\n", c.tag.c_str(), unsigned(catalog.province_profiles[p].original_id));
			changed = true;
		}
	};
	preview_development_options options;
	for(size_t t = 0; t < 3; ++t) {
		if(changed) options.ready = false; // a purchase may have changed what development costs
		// The administrative opening: coring first at 25% overextension (country +0xe48 >= 250), stability below 0,
		// coring, stability below 1 (the capital move, FUN_14009e830, is not ported).
		if(t == 0) {
			if(any_coreable && c.overextension * 1000.0 >= 250.0) { core(); continue; }
			if(can_stab && c.stability < 0.0) { stability(); continue; }
			if(any_coreable) { core(); continue; }
			if(can_stab && c.stability < 1.0) { stability(); continue; }
		}
		if(c.military.power[t] - c.ai_pool[t] <= 0.0 + 10.0) continue;
		const bool behind = t == 0 ? adm_behind : t == 1 ? dip_behind : false;
		int d = 0, ahead = 999;
		if(!last[t]) {
			auto const& next = catalog.technologies[t][c.tech[t] + 1];
			ahead = next.year - year;
			const auto terms = preview_technology_cost_multiplier(catalog, country, t, year);
			d = int(std::lround(preview_country_modifier(c, category[t]) * 1000.0));
			if(ahead > 0) d += ahead * 100;
			if(t == 2 || !behind) d += int(std::lround(terms.institutions * 1000.0)) / 2;
		}
		// The category's idea flags (the loops over country +0x1438).
		int left = 0, after = 0;
		bool few = false, one_left = false, seen = false;
		for(auto const& choice : c.idea_choices) {
			auto const& def = catalog.idea_groups[choice.group];
			const int size = int(def.idea_modifiers.size()), rest = size - int(choice.taken);
			if(rest > 0 && seen) ++after;
			if(std::min(2u, def.category) != t) continue;
			if(rest > 0) seen = true;
			left += rest;
			if(choice.taken < 2) few = true;
			if(int(choice.taken) == size - 1) one_left = true;
		}
		const bool flags = after > 0 || few || one_left;
		// FUN_1400b7000: the cost within the power, and (unless forced: administrative when behind, military at war)
		// within the power above the pool or the power at the maximum.
		const bool force = t == 0 ? adm_behind : t == 2 ? war : false;
		const auto tech = [&] {
			if(last[t]) return;
			const double cost = preview_technology_cost(catalog, country, t, year);
			if(cost <= 0 || c.military.power[t] < cost) return;
			if(!force && c.military.power[t] - c.ai_pool[t] < cost && c.military.power[t] < max_power) return;
			if(!preview_research_technology(catalog, country, t, year)) return;
			if(t == 2) preview_ai_pick_units(catalog, country);
			preview_ai_pool_add(catalog.defines, c, t, -int(cost));
			if(debug) std::fprintf(stderr, "ai spend %s tech %zu -> %u\n", c.tag.c_str(), t, c.tech[t]);
			changed = true;
		};
		const auto idea = [&](bool finish) {
			if(!preview_ai_buy_idea(catalog, country, t, finish, dice)) return;
			if(debug) std::fprintf(stderr, "ai spend %s idea %zu\n", c.tag.c_str(), t);
			changed = true;
		};
		// FUN_1400bde10 + FUN_1400be370: true when a province qualifies (the block ends there).
		const auto develop = [&](int threshold) {
			preview_note_original_development(catalog);
			if(developed) return false;
			if(war && threshold > 330) return false; // the at-war flag (country +0x289b) skips every call above 330
			if(!preview_ai_development_pick(catalog, country, t, threshold, options)) return false;
			if(c.military.power[t] < max_power / 2) return true;
			if(dice() % 3 != 1) return true;
			const auto p = preview_ai_development_pick(catalog, country, t, threshold, options);
			const double before = c.military.power[t];
			if(p && preview_buy_development(catalog, p, country, t)) {
				preview_ai_pool_add(catalog.defines, c, t, -int(before - c.military.power[t]));
				developed = true;
				changed = true;
				if(debug) std::fprintf(stderr, "ai spend %s develop %zu province %u\n", c.tag.c_str(), t, unsigned(catalog.province_profiles[p].original_id));
			}
			return true;
		};
		const bool half = c.military.power[t] >= max_power / 2;
		if(t == 0) {
			if(may[0] && d <= -101) { tech(); continue; }
			if(behind && d <= 99) { tech(); continue; }
			if(flags) { idea(true); continue; }
			if(c.military.inflation * 1000.0 >= inflation_step * 5000.0) { reduce_inflation(); continue; } // INFLATION_ACTION_REDUCTION x 5000
			if(may[0] && d <= -51) { tech(); continue; }
			if(behind && d <= 199) { tech(); continue; }
			if(left > 0) { idea(false); continue; }
			if(c.military.inflation * 1000.0 > inflation_step * 1000.0) { reduce_inflation(); continue; } // INFLATION_ACTION_REDUCTION x 1000
			if(may[0] && d <= 199) { tech(); continue; }
			if(develop(2000)) continue;
			if(may[0] && ahead <= 0) { tech(); continue; }
			if(develop(1000)) continue;
			if(can_stab && c.stability < 2.0 && half) { stability(); continue; }
			if(may[0] && ahead <= 5 && half) { tech(); continue; }
			if(develop(660)) continue;
			if(can_stab && c.stability < 3.0 && half) { stability(); continue; }
			if(may[0] && (ahead < 11 || c.military.power[t] >= max_power)) { tech(); continue; }
			develop(330);
		} else if(t == 1) {
			if(may[1] && d < -100) { tech(); continue; }
			if(flags) { idea(true); continue; }
			if(may[1] && d < 0) { tech(); continue; }
			if(may[1] && behind && d < 250) { tech(); continue; }
			if(left > 4) { idea(true); continue; }
			if(may[1] && behind && d < 500) { tech(); continue; }
			if(left > 0) { idea(true); continue; }
			if(may[1] && d < 100) { tech(); continue; }
			if(may[1] && d < 300) { tech(); continue; }
			if(develop(2000)) continue;
			if(develop(1000)) continue;
			// FUN_1400ba2b0 at 0x1400bc2f0: diplomatic technology more than one level ahead of both others ends the block,
			// with Promote Mercantilism when FUN_1403f47a0 allows it (below 100, the cost within the diplomatic power, no
			// pool test; command 0x165 type 0x1a).
			if(dip > adm + 1 && dip > mil + 1) {
				const double before = c.military.power[1];
				if(preview_promote_mercantilism(catalog, c)) {
					preview_ai_pool_add(catalog.defines, c, 1, -int(before - c.military.power[1]));
					changed = true;
					if(debug) std::fprintf(stderr, "ai spend %s promote_mercantilism -> %.0f\n", c.tag.c_str(), c.mercantilism);
				}
				continue;
			}
			if(may[1] && ahead <= 5 && half) { tech(); continue; }
			if(develop(660)) continue;
			if(may[1] && !(ahead > 10 && c.military.power[t] < max_power)) { tech(); continue; }
			develop(330);
		} else {
			if(may[2] && d <= -51) { tech(); continue; }
			if(war && d < 150) { tech(); continue; }
			if(flags) { idea(true); continue; }
			if(may[2] && d < 0) { tech(); continue; }
			if(war && d < 250) { tech(); continue; }
			if(left > 0) { idea(false); continue; }
			if(may[2] && (d < 50 || ahead < 1)) { tech(); continue; }
			if(develop(2000)) continue;
			// FUN_1400ba2b0 at 0x1400bb6xx (outside war; the at-war branch, bVar33 from FUN_1403b4a60 and the manpower, posts
			// another command, not ported): tech allowed and its year at most 5 years away buys technology; otherwise
			// (FUN_1400a5480's claim step not ported) develop 1000 at half power or more, then, unless tech is allowed with
			// d <= 250 and half power (technology), the government step below or develop 330. Harbor #308: EU4 1.37 AIs
			// below 80 legitimacy with 100+ military power did not strengthen in 1444-1447.
			if(may[2] && ahead <= 5) { tech(); continue; }
			if(half && develop(1000)) continue;
			if(may[2] && d <= 250 && half) { tech(); continue; }
			// FUN_1400bea40, in place of the last development step: the government's value is low (horde unity below 80;
			// a monarchy's legitimacy below 80; without meritocracy, republican tradition below 90 or devotion below 80;
			// never for meritocracy alone), and PS_STRENGTHEN_GOVERNMENT's cost is within the military power (+0x268,
			// no pool test): Strengthen Government (command 0x165 type 0x23).
			if(preview_ai_wants_strengthen_government(catalog, c)) {
				const double before = c.military.power[2];
				if(preview_strengthen_government_cost(catalog, c) <= before && preview_strengthen_government(catalog, c)) {
					preview_ai_pool_add(catalog.defines, c, 2, -int(before - c.military.power[2]));
					changed = true;
					if(debug) std::fprintf(stderr, "ai spend %s strengthen_government may %d ahead %d d %d half %d power %.0f legit %.1f mil %d adm %d dip %d\n", c.tag.c_str(), int(may[2]), ahead, d, int(half), before, c.legitimacy, mil, adm, dip);
				}
				continue;
			}
			develop(330);
		}
	}
	return changed;
}
}
}
