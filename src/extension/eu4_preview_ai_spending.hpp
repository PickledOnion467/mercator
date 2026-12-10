#pragma once
// The AI's monarch-power spending: technology and development (eu4.exe FUN_1400ba2b0, ai.cpp; docs/EU4_AI_TRACE.md
// "The AI's monarch-power spending tree").
#include "world_preview_catalog.hpp"
#include "eu4_preview_technology.hpp"
#include "eu4_preview_development.hpp"
#include <algorithm>
#include <array>
#include <random>
#include <cstdio>
#include <cstdlib>

namespace extension {
namespace {
// The most power a country can hold (FUN_14037f280): POWER_MAX (999) x (1 + two modifiers), and never less than the
// largest of its three current powers. The two modifiers (index 0x96 of the static list and the type's) are taken as 0.
inline double preview_ai_max_power(preview_country const& c) {
	return std::max({999.0, c.military.power[0], c.military.power[1], c.military.power[2]});
}
// The development pick (FUN_1400bde10 -> FUN_1400bcb50 with the country itself) for power type k with threshold t:
// the province with the highest value, or 0.
// - skipped above 50 autonomy, and with t > 0 when the development is at least cap x 1000 / t, cap =
//   max(DEVELOPMENT_CAP_BASE (10), DEVELOPMENT_CAP_MULT (2) x the original development);
// - s = PS_IMPROVE_PROVINCE_BASE (50) x 1000 / the cost (FUN_1403e9a20, preview_development_cost), x 0.5 (the x 1.25 of
//   the estate flag +0x22a0 / +0xd0 is taken as not holding), x 2/3 for another culture of the same group and x 0.5 for
//   another group, the same by religion; dropped below t;
// - value = (1000 - 10 x autonomy) x s x 10 (FUN_140a0d180 taken as 0, the building-table value as 1000);
// - the type's balance (k's part P against the other two A and B): skipped when P > 3A or P > 3B; x 0.25 unless
//   P <= 2A and P <= 2B; then x 0.75 when P is above both.
// Not ported (taken as neutral): the two building flags (x 1000 / 900, x 4/3, cost / 2), the capital's and the home
// trade node's factors, the gold-mine depletion term for diplomatic power, FUN_140a1d200 (x 0.75), FUN_1403e6ec0 beyond
// ownership.
inline uint16_t preview_ai_development_pick(preview_catalog& catalog, unsigned country, size_t k, int t) {
	auto& c = catalog.countries[country];
	if(catalog.original_development.size() != catalog.province_profiles.size()) {
		catalog.original_development.assign(catalog.province_profiles.size(), 0);
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
			auto const& d = catalog.province_profiles[p].development;
			catalog.original_development[p] = d[0] + d[1] + d[2];
		}
	}
	const auto culture_group = catalog.culture_group_of(c.culture_key);
	const auto religion_group = catalog.religion_group_of(c.religion_key);
	uint16_t best = 0;
	int64_t best_value = 0;
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
		if(catalog.owners[p] != country) continue;
		auto const& prof = catalog.province_profiles[p];
		if(prof.kind != preview_province_kind::land) continue;
		const int autonomy = int(std::lround(prof.local_autonomy * 1000.0));
		if(autonomy > 50000) continue;
		const auto& d = prof.development;
		const int dev = d[0] + d[1] + d[2];
		if(t > 0) {
			const int cap = std::max(10, 2 * catalog.original_development[p]);
			if(int64_t(cap) * 1000 / t <= dev) continue;
		}
		const int64_t cost = int64_t(std::lround(preview_development_cost(catalog, uint16_t(p), country) * 1000.0));
		if(cost <= 0) continue;
		int64_t s = int64_t(50) * 1000 * 1000 * 1000 / cost; // 50000 x 1000 / (cost x 1000)
		s = s * 1000 / 2000;
		if(!prof.culture_key.empty() && prof.culture_key != c.culture_key)
			s = catalog.culture_group_of(prof.culture_key) == culture_group ? s * 1000 / 1500 : s * 1000 / 2000;
		if(!prof.religion_key.empty() && prof.religion_key != c.religion_key)
			s = catalog.religion_group_of(prof.religion_key) == religion_group ? s * 1000 / 1500 : s * 1000 / 2000;
		if(s < t) continue;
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
// One AI's pass over its three powers, run on its 15-day slot. Per power, in the order of the tree's military block
// (devspend.txt lines 966-1110; the administrative and diplomatic blocks have the same technology and development steps
// around their own stability, coring and idea branches, which are not ported):
// - d = the tree's cost modifier x 1000 + TECH_AHEAD_OF_TIME (0.1) x 1000 per year the next level is ahead + half the
//   missing institutions' penalty x 1000; "may buy" is the technology balance (a tree more than 3 levels ahead of
//   another is held back, the military one at 5 unless at war); "war" is being at war (FUN_1403b4a60, inferred);
// - may not buy or d > -51: at war with d < 150, buy; may buy and d < 0, buy; at war with d < 250, buy; may buy and
//   (d < 50 or the level's year reached), buy; else develop with thresholds 2000, then 1000 / 660, then 330;
// - otherwise buy.
// Buying (FUN_1400b7000) needs the cost within the power, and power - reserve >= cost or power at the maximum unless at
// war; the reserve (AI +0x3c) is not found and is taken as 0. Developing (FUN_1400be860 / be950) needs power >= maximum
// / 2, no development yet this pass, and a draw of 1 in 3 (a hash of the date or the AI's random state, % 3 == 1).
// Ideas (FUN_1400b71c0) are not ported: Mercator's AIs pick no idea groups yet.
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
	const double max_power = preview_ai_max_power(c);
	for(size_t t = 0; t < 3; ++t) {
		int d = 0, ahead = 999;
		if(!last[t]) {
			auto const& next = catalog.technologies[t][c.tech[t] + 1];
			ahead = next.year - year;
			const auto terms = preview_technology_cost_multiplier(catalog, country, t, year);
			d = int(std::lround(preview_country_modifier(c, category[t]) * 1000.0));
			if(ahead > 0) d += ahead * 100;
			if(t != 0 || !adm_behind) d += int(std::lround(terms.institutions * 1000.0)) / 2;
		}
		const auto buy = [&](bool force) {
			if(last[t]) return false;
			const double cost = preview_technology_cost(catalog, country, t, year);
			if(cost <= 0 || c.military.power[t] < cost) return false;
			if(!force && c.military.power[t] - 0.0 < cost && c.military.power[t] < max_power) return false;
			if(!preview_research_technology(catalog, country, t, year)) return false;
			if(debug) std::fprintf(stderr, "ai spend %s tech %zu -> %u\n", c.tag.c_str(), t, c.tech[t]);
			changed = true;
			return true;
		};
		const auto develop = [&](int threshold) {
			if(c.military.power[t] < max_power / 2 || developed) return;
			if(dice() % 3 != 1) return;
			const auto p = preview_ai_development_pick(catalog, country, t, threshold);
			if(p && preview_buy_development(catalog, p, country, t)) {
				developed = true;
				changed = true;
				if(debug) std::fprintf(stderr, "ai spend %s develop %zu province %u\n", c.tag.c_str(), t, unsigned(catalog.province_profiles[p].original_id));
			}
		};
		if(may[t] && d <= -51) { buy(war); continue; }
		if(war && d < 150) { buy(war); continue; }
		if(may[t] && d < 0) { buy(war); continue; }
		if(war && d < 250) { buy(war); continue; }
		if(may[t] && (d < 50 || ahead < 1)) { buy(false); continue; }
		static constexpr std::array<std::array<int, 4>, 3> thresholds{{{2000, 1000, 660, 330}, {2000, 660, 330, 0}, {2000, 1000, 330, 0}}};
		for(const int threshold : thresholds[t]) {
			if(!threshold) break;
			if(!preview_ai_development_pick(catalog, country, t, threshold)) continue;
			develop(threshold);
			break;
		}
	}
	return changed;
}
}
}
