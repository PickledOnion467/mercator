#pragma once
// The AI's wish to vassalize (docs/EU4_AI_TRACE.md "Vassalization in peace"):
//  - the vassal score (AddVassalScore FUN_14017f220 into the AI strategy's +0x188 map, written by the befriend builder
//    FUN_14018c8f0), kept in preview_country::ai_vassal_score;
//  - the domineering attitude (FUN_1400e7cd0) it feeds, kept in preview_country::ai_domineering, which lets the AI's
//    peace demand vassalization (preview_ai_vassal_term_value, eu4_preview_ai_threat.hpp).
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_rivals.hpp"
#include "eu4_preview_ai_coalitions.hpp"
#include <algorithm>
#include <optional>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace extension {
namespace {

// FUN_14017fa80 on the +0x188 map with the +0x168 log: adds n to b's entry (moving it to the log's end), drops it below
// 1, inserts only a positive n; then the log keeps the last `limit` entries (FUN_14017f220: 1 for ai_capitalist, 3 for
// ai_diplomat, else 2; its + 2 in a +0x2440 case is not identified).
// MERCATOR_AI_VASSAL_DEBUG: how many pairs pass each test (known, a_ok, bordering + group + not allied, opinion,
// worth, strength, bVar5, scored), printed yearly by the AI cache.
inline std::array<std::atomic<long long>, 8>& preview_vassal_gate_counts() {
	static std::array<std::atomic<long long>, 8> counts{};
	return counts;
}
inline void preview_add_vassal_score(std::vector<std::pair<unsigned, int>>& log, unsigned b, int n, int limit) {
	if(n == 0) return;
	auto it = std::ranges::find_if(log, [&](auto const& e) { return e.first == b; });
	if(it != log.end()) {
		const int value = it->second + n;
		log.erase(it);
		if(value >= 1) log.emplace_back(b, value);
	} else if(n > 0) {
		log.emplace_back(b, n);
	}
	while(int(log.size()) > limit) log.erase(log.begin());
}

// The vassal-score part of FUN_14018c8f0 for AI a, then its domineering targets (FUN_1400e7cd0). For each country b
// that a knows (b's capital discovered), that has provinces, is not a, not a subject (of a or another; FUN_1402f1620 not
// identified), not a historical rival of a, and of the same nomad status:
//  - -1000 (removing the entry) when a has an overlord, b's opinion of a is below -24, a has more than 2 subjects counted
//    (preview_ai_annexable_subjects), a's government is neither a royal-marriage nor a monarchy government
//    (FUN_1407abed0 / FUN_1407ac1a0), or the conquest route fails;
//  - the conquest route (bVar7): bordering (FUN_1401292e0 read as the borders touching), the same religion group, b's
//    provinces worth at most 100 war score twice over for a (FUN_1403dd0c0: the sum of 2 x each province's demand cost),
//    a at least 3x b (GetRelativeStrength >= 3000), not allied, and not bVar5 (b within DIPLOMATIC_INTEREST_DISTANCE / 2
//    with ports on both sides, else bordering, a's antagonism towards b above 200 and b owning a province a wants);
//  - else ((b's provinces + 2) x 50 - the border distance) x 2, kept only when a draw % (2 x log size + 5) is 0 or a is
//    already domineering towards b.
// Not ported: the diplomatic route (bVar6, FUN_14038e6e0: b would accept vassalization), the province-flag case (entry
// 0x1a, + 1000), the relation flag 8, the FUN_1403dd0c0 test on a and the +0x1b0 map. The draw is a hash of the day and
// the pair (eu4.exe's generator is global).
// Domineering: an entry of at least 100 towards a country that is not a's rival, overlord or subject, and that a is not
// outraged with (the outraged attitude scores 100000 against domineering's 50000; the other attitudes' order is not
// ported).
inline void preview_ai_vassal_scores(preview_catalog& catalog, preview_rival_context const& rx, unsigned a) {
	auto& ca = catalog.countries[a];
	const size_t n = catalog.countries.size();
	auto const& m = *rx.m;
	auto const& borders = *rx.borders;
	if(!a || a >= n || !ca.owned || m.provinces[a] == 0) return;
	const int limit = ca.ai_personality == "ai_capitalist" ? 1 : ca.ai_personality == "ai_diplomat" ? 3 : 2;
	const bool a_ok = !ca.overlord && preview_ai_annexable_subjects(catalog, a) <= 2 && (ca.gov_royal_marriage || ca.gov_monarchy);
	std::optional<std::vector<std::pair<unsigned, int>>> antagonism; // read for the first candidate
	const auto antagonism_of = [&](unsigned t) {
		if(!antagonism) antagonism.emplace(preview_ai_enemy_antagonism(catalog, m.provinces, a, false));
		for(auto const& [k, v] : *antagonism) if(k == t) return v;
		return 0;
	};
	const double demand = catalog.defines.get("NDiplomacy.PEACE_COST_DEMAND_PROVINCE", 0.8);
	std::vector<std::pair<unsigned, int>> next_antagonize;
	const auto domineering_now = [&](unsigned b) { return std::ranges::find(ca.ai_domineering, b) != ca.ai_domineering.end(); };
	for(unsigned b = 1; b < n; ++b) {
		auto const& cb = catalog.countries[b];
		if(b == a || !cb.owned || m.provinces[b] == 0 || cb.tag == "REB" || cb.tag == "PIR" || cb.tag == "NAT") continue;
		if(cb.overlord) continue;
		if(!cb.capital || cb.capital >= catalog.province_profiles.size() || !preview_knows_province(catalog, a, cb.capital)) continue;
		if(std::ranges::find(ca.historical_rivals, cb.tag) != ca.historical_rivals.end()) continue;
		if(ca.gov_nomad != cb.gov_nomad) continue;
		// Every failing case removes the entry (a no-op without one), so the cheap tests come first and the opinion is
		// read only for a candidate; the order does not change the result.
		const auto remove = [&]() { preview_add_vassal_score(ca.ai_vassal_score, b, -1000, limit); };
		static const bool debug = std::getenv("MERCATOR_AI_VASSAL_DEBUG") != nullptr;
		auto& gates = preview_vassal_gate_counts();
		const auto pass = [&](int i) { if(debug) ++gates[size_t(i)]; };
		pass(0);
		if(!a_ok) { remove(); continue; }
		pass(1);
		const bool same_group = !ca.religion_group_key.empty() && ca.religion_group_key == cb.religion_group_key;
		bool conquest = same_group && std::ranges::find(ca.allies, b) == ca.allies.end() && preview_borders_touch(catalog, borders[a], borders[b]);
		const int distance = 0; // bordering
		if(conquest) pass(2);
		if(conquest)
			if(const auto r = preview_opinion_range(catalog, b, a, rx.owned); r && (r->first + r->second) / 2.0 < -24.0) conquest = false;
		if(conquest) {
			pass(3);
			double worth = 0;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size() && worth <= 100.0; ++p)
				if(catalog.owners[p] == b) worth += 2.0 * std::clamp(preview_province_war_cost(catalog, uint16_t(p)), 1.0, 100.0) * demand;
			if(worth <= 100.0) pass(4);
			conquest = worth <= 100.0 && preview_ai_relative_strength(catalog, rx, a, b, false) >= 3000;
			if(conquest) pass(5);
		}
		if(conquest) {
			const auto wants = [&](std::vector<std::pair<uint16_t, int>> const& list) {
				return std::ranges::any_of(list, [&](auto const& e) { return e.first < catalog.owners.size() && catalog.owners[e.first] == b; });
			};
			// bVar5's distance test (within DIPLOMATIC_INTEREST_DISTANCE / 2, 0 without ports) holds for a bordering b.
			if(antagonism_of(b) > 200 && (wants(ca.ai_wanted) || wants(ca.ai_scored))) conquest = false;
		}
		if(!conquest) { remove(); continue; }
		pass(6);
		int value = ((m.provinces[b] + 2) * 50 - distance) * 2;
		uint64_t h = (uint64_t(catalog.today) << 32) ^ (uint64_t(a) << 16) ^ uint64_t(b) ^ 0x9e3779b97f4a7c15ull;
		h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; h ^= h >> 33;
		if(int(h % uint64_t(2 * ca.ai_vassal_score.size() + 5)) > 0 && !domineering_now(b)) value = 0;
		preview_add_vassal_score(ca.ai_vassal_score, b, value, limit);
		// A positive value on this route is also antagonize (the capital-flag 0x20 exception with FUN_140180f70 is not
		// identified).
		if(value > 0) next_antagonize.emplace_back(b, value);
		if(value > 0) pass(7);
	}
	ca.ai_vassal_antagonize = std::move(next_antagonize);
	ca.ai_domineering.clear();
	for(auto const& [t, v] : ca.ai_vassal_score) {
		if(v < 100 || t >= n || !catalog.countries[t].owned) continue;
		if(catalog.countries[t].overlord == a || ca.overlord == t) continue;
		if(std::ranges::any_of(ca.rivals, [&](auto const& r) { return r.first == t; })) continue;
		if(preview_ai_outraged(catalog, a, t, rx.owned)) continue;
		ca.ai_domineering.push_back(t);
		static const bool debug = std::getenv("MERCATOR_AI_VASSAL_DEBUG") != nullptr;
		if(debug) {
			bool at_war = false;
			for(auto const& w : catalog.wars) {
				const bool a_att = std::ranges::find(w.attackers, a) != w.attackers.end(), a_def = std::ranges::find(w.defenders, a) != w.defenders.end();
				const bool t_att = std::ranges::find(w.attackers, t) != w.attackers.end(), t_def = std::ranges::find(w.defenders, t) != w.defenders.end();
				at_war |= (a_att && t_def) || (a_def && t_att);
			}
			if(catalog.today % 360 < 30) std::fprintf(stderr, "ai domineering %s %s score %d at_war %d\n", ca.tag.c_str(), catalog.countries[t].tag.c_str(), v, int(at_war));
		}
	}
}

// The hostile attitude's score (FUN_1400e6850) of a towards b with antagonism `antagonism` (the +0x4e8 entry): 0 for a
// rival, overlord or subject, without an entry above 24, with a vassal score of b at 100 or more (FUN_14017d790; the
// +0x1b0 value is not ported), or with a's opinion of b at 100 or more; else 1000 (2000 when b's relation towards a
// has flag 2, not ported), / 2 below 100 antagonism, x 2 / x 4 / x 8 from 200 / 300 / 400; x 2 / 4 / 6 / 8 / 10 for
// opinion below 0 / -50 / -100 / -150 / -200, / 2 from 50; x min(3000, GetRelativeStrength of a over b) / 1000 (read
// with a's allies, the call's p9 clear). Relation flag 2 (20,000,000) and FUN_1403b9120 (1,000,000) are not ported.
inline int preview_ai_hostile_score(preview_catalog const& catalog, preview_rival_context const& rx, unsigned a, unsigned b, int antagonism) {
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	if(std::ranges::any_of(ca.rivals, [&](auto const& r) { return r.first == b; })) return 0;
	if(ca.overlord == b || cb.overlord == a) return 0;
	if(antagonism <= 24) return 0;
	for(auto const& [t, v] : ca.ai_vassal_score) if(t == b && v >= 100) return 0;
	const auto range = preview_opinion_range(catalog, a, b, rx.owned);
	const int opinion = range ? int((range->first + range->second) / 2.0) : 0;
	if(opinion > 99) return 0;
	int64_t s = 1000;
	if(antagonism < 100) s = 500;
	else if(antagonism >= 400) s *= 8;
	else if(antagonism >= 300) s *= 4;
	else if(antagonism >= 200) s *= 2;
	if(opinion < 50) s *= opinion < -199 ? 10 : opinion < -149 ? 8 : opinion < -99 ? 6 : opinion < -49 ? 4 : opinion < 0 ? 2 : 1;
	else s /= 2;
	const int64_t strength = std::min<int64_t>(3000, preview_ai_relative_strength(catalog, rx, a, b, true));
	return int(strength * s / 1000);
}
// The 30-day antagonism list and hostile attitudes of AI a: hostile when the score beats neutral's 750 with the current
// attitude's x 1.5 (from neutral above 1,125; an attitude already hostile stays above 500), unless friendly.
inline void preview_ai_hostile_attitudes(preview_catalog& catalog, preview_rival_context const& rx, unsigned a) {
	auto& ca = catalog.countries[a];
	if(!a || a >= catalog.countries.size() || !ca.owned) return;
	ca.ai_antagonism = preview_ai_enemy_antagonism(catalog, rx.m->provinces, a);
	std::vector<unsigned> hostile;
	for(auto const& [b, v] : ca.ai_antagonism) {
		if(!b || b >= catalog.countries.size() || !catalog.countries[b].owned) continue;
		if(std::ranges::find(ca.ai_friendly, b) != ca.ai_friendly.end()) continue;
		const bool was = std::ranges::find(ca.ai_hostile, b) != ca.ai_hostile.end();
		if(int64_t(preview_ai_hostile_score(catalog, rx, a, b, v)) * (was ? 1500 : 1000) > 750LL * (was ? 1000 : 1500)) hostile.push_back(b);
	}
	ca.ai_hostile = std::move(hostile);
}
}
}
