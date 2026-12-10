#pragma once
// The AI's alliances (eu4.exe ai_foreignminister.cpp; docs/EU4_AI_TRACE.md "Alliance acceptance", "The foreign minister",
// "The alliance AI ported").
//
// Offer (FUN_1405132b0, the allianceaction's score): the actor's own acceptance of the target (FUN_14039d260) x
// DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT (3), a positive result raised to at least DIPLOMATIC_ACTION_BREAK_SCORE (30),
// x DIPLOMATIC_ACTION_PERSONALITY_MULT (1.5) for ai_diplomat. The executor (FUN_14012b1f0 / FUN_140129b60) sends the best
// record scoring at least DIPLOMATIC_ACTION_PROPOSE_SCORE (50); the target accepts when its own acceptance is positive.
//
// Acceptance of A for an alliance with B (FUN_14039d260), terms ported:
//  - B bankrupt within BANKRUPTCY_DURATION (5) years: -50;
//  - B in A's historical rivals (+0x2178, FUN_1403c4e40): -1000;
//  - A a subject (the vassal tests around FUN_1402f1620): -1000;
//  - the strength terms: r = the mean of B's strength over A's for the two caches (+0x96c0 army, +0x96c8 the strength
//    with manpower, both taken as Mercator's land strength), army term min(20, 10 r - 10), doubled when negative;
//  - allies of rivals (RIVAL_ALLIANCE_PENALTY 50) and of enemies (ENEMY_ALLIANCE_PENALTY 25), both ways;
//  - opinion (A's of B, country +0x2380): below MIN_RELATIONS_TO_ALLY (-25) -1000, else + opinion / 4;
//  - a religion A does not accept: -10 (the government religion attributes FUN_1407ad6b0 / FUN_1407ad740 default to -10
//    under the game rule +0x2420 +0xe9);
//  - royal marriage (FUN_140a68ba0): +10;
//  - B attacking in a war A is not part of (the war test around FUN_140d894f0): -1000;
//  - trust (relation +0x1e): below 31 -1000, below 50 2 x trust - 100, else trust - 50;
//  - a common rival: + min(10, months since A chose it / 2);
//  - too many relations (FUN_1404ebb70): unless A already has a relation with B, with no free relation slot, ALLIANCE_DESIRE_TOO_MANY_RELATIONS (-20) x (relations
//    over the limit + 1);
//  - B's diplomatic_reputation x 5 (truncated);
//  - border distance beyond DIPLOMATIC_INTEREST_DISTANCE (150): - (distance - 150) / 5.
// The attitude terms: preview_ai_alliance_attitude_term. Left out (not in Mercator or unidentified): ruler
// personalities' field [0x8f], trade city, hegemon, vital provinces, blocked offensive calls, the navy term, the powerful
// ally penalty, the common-threat +20, the difficulty and human-player terms, the emperor's unlawful territory, the Muslim
// schools, leagues, dishonoured alliances. Schedule (not traced): each AI country every 28 days (country index mod 28), candidates its
// befriend list and its land neighbours; the random factor (DIPLOMATIC_ACTION_RANDOM_FACTOR) is not ported; breaking:
// preview_ai_alliance_day.
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_attitude.hpp"
#include "eu4_preview_war.hpp"
#include <algorithm>
#include <climits>
#include <execution>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace extension {
namespace {
inline int preview_relations_used(preview_catalog const& catalog, unsigned c) {
	auto const& k = catalog.countries[c];
	int used = int(k.allies.size() + k.royal_marriages.size());
	for(unsigned x = 1; x < catalog.countries.size(); ++x)
		if(std::ranges::find(catalog.countries[x].guaranteed_by, c) != catalog.countries[x].guaranteed_by.end()) ++used;
	return used;
}
inline bool preview_in_war(preview_catalog const& catalog, unsigned c) {
	return std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, c) != w.attackers.end() || std::ranges::find(w.defenders, c) != w.defenders.end();
	});
}
struct preview_alliance_context {
	preview_threat_map const* m = nullptr;
	std::vector<std::vector<uint16_t>> const* borders = nullptr;
	glm::vec2 map_size{};
	std::vector<std::vector<std::pair<unsigned, int>>> const* befriend = nullptr;
};
// The attitude object's terms (FUN_140a67200 on A's relation to B; vtable slots read 2026-12-10, FUN_14008f440 = true,
// FUN_14008f450 = false): +0x30 +50 (friendly, threatened, defensive, protective, allied), +0x18 -1000 (hostile,
// rivalry, outraged, domineering), +0x20 -30 (rivalry, threatened, outraged), +0x48 -20 (neutral), +0x8 false -50 (none
// of those read), at least -1000. Attitude: rivalry from preview_ai_attitude, friendly for B in A's befriend list (1,492
// of the 1,508 friendly pairs in the 1445 save), allied for a current ally, else neutral; threatened, defensive and hostile are not decided.
inline int preview_ai_alliance_attitude_term(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	const auto attitude = preview_ai_attitude(catalog, a, b);
	if(attitude == "rivalry") return -1000;
	// An ally's attitude is allied (att_allied, +0x30): +50.
	if(std::ranges::find(catalog.countries[a].allies, b) != catalog.countries[a].allies.end()) return 50;
	if(x.befriend && std::ranges::any_of((*x.befriend)[a], [&](auto const& e) { return e.first == b; })) return 50;
	if(attitude.empty()) return -20;
	return 0;
}
inline int preview_ai_alliance_acceptance(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	int v = 0;
	if(cb.last_bankruptcy != INT_MIN && int(catalog.today) - cb.last_bankruptcy < 5 * 365) v -= 50;
	if(std::ranges::find(ca.historical_rivals, cb.tag) != ca.historical_rivals.end()) return v - 1000;
	if(ca.overlord) return v - 1000;
	// Strength.
	// lVar17 = ((B << 15) / A + (B << 15) / A) x 0x8000 / 65536 (17.15), army = (lVar17 x 10 - 10) >> 15 (floor).
	const int64_t sa = std::max<int64_t>(1, x.m->strength[a]), sb = x.m->strength[b];
	const int64_t ratio = ((sb << 15) / sa + (sb << 15) / sa) * 0x8000 / 65536;
	int army = int(std::min<int64_t>(20, ((ratio * 0xa0000 >> 15) - 0xa0000) >> 15));
	if(army < 0) army *= 2;
	v += army;
	// Allies of rivals and enemies, both ways.
	const auto rival_of = [&](unsigned p, unsigned q) {
		return std::ranges::any_of(catalog.countries[p].rivals, [&](auto const& rv) { return rv.first == q; });
	};
	for(const auto ally : cb.allies)
		if(ally != a) {
			if(rival_of(a, ally)) v -= 50;
			else if(rival_of(ally, a)) v -= 25;
		}
	for(const auto ally : ca.allies)
		if(ally != b) {
			if(rival_of(b, ally)) v -= 50;
			else if(rival_of(ally, b)) v -= 25;
		}
	// Opinion.
	double opinion = 0;
	if(const auto range = preview_opinion_range(catalog, a, b)) opinion = (range->first + range->second) / 2.0;
	const int op = int(opinion);
	if(op < -25) return v - 1000;
	v += op / 4;
	// Religion.
	const bool accepted = ca.religion_key == cb.religion_key || (!ca.secondary_religion_key.empty() && ca.secondary_religion_key == cb.religion_key);
	if(!accepted) v -= 10;
	if(std::ranges::find(ca.royal_marriages, b) != ca.royal_marriages.end()) v += 10;
	// B attacking in a war A is not in.
	for(auto const& w : catalog.wars)
		if(std::ranges::find(w.attackers, b) != w.attackers.end() && std::ranges::find(w.attackers, a) == w.attackers.end() &&
				std::ranges::find(w.defenders, a) == w.defenders.end())
			return v - 1000;
	v += preview_ai_alliance_attitude_term(catalog, x, a, b);
	// Trust.
	const int trust = int(preview_start_trust(catalog, a, b));
	if(trust < 31) return v - 1000;
	v += trust < 50 ? trust * 2 - 100 : trust - 50;
	// Common rivals.
	int common = 0;
	for(auto const& [rival, day] : ca.rivals)
		if(rival_of(b, rival)) common = std::max(common, std::min(10, (int(catalog.today) - day) / 30 / 2));
	v += common;
	// Too many relations.
	const int limit = int(preview_country_modifier(ca, "diplomatic_upkeep"));
	const int used = preview_relations_used(catalog, a);
	// FUN_1404ebb70 returns 0 when A already has a relation with B (FUN_140a752b0 on A's relation to B): an ally or a
	// royal marriage, or a guarantee either way.
	const bool related = std::ranges::find(ca.allies, b) != ca.allies.end() || std::ranges::find(ca.royal_marriages, b) != ca.royal_marriages.end() ||
		std::ranges::find(cb.guaranteed_by, a) != cb.guaranteed_by.end() || std::ranges::find(ca.guaranteed_by, b) != ca.guaranteed_by.end();
	if(!related && used >= limit) v += -20 * (used - limit + 1);
	v += int(preview_country_modifier(cb, "diplomatic_reputation") * 5.0);
	// Distance.
	if(x.borders) {
		const int distance = preview_border_distance(catalog, (*x.borders)[a], (*x.borders)[b], x.map_size);
		const int over = (distance - 150) / 5;
		if(over > 0) v -= over;
	}
	return v;
}
inline int preview_ai_alliance_offer(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	if(preview_ai_attitude(catalog, a, b) == "rivalry") return 0; // the attitude's +0x18 test
	int s = preview_ai_alliance_acceptance(catalog, x, a, b) * 3;
	if(s > 0 && s < 30) s = 30;
	if(catalog.countries[a].ai_personality == "ai_diplomat") s = s * 1500 / 1000;
	return s;
}
// The day's alliance offers; returns the number of alliances formed.
inline int preview_ai_alliance_day(preview_catalog& catalog, unsigned player, glm::vec2 map_size) {
	const size_t n = catalog.countries.size();
	std::vector<unsigned> due;
	for(unsigned a = 1; a < n; ++a)
		if(a != player && a != catalog.rolled_player && catalog.countries[a].owned && a % 28 == catalog.today % 28) due.push_back(a);
	if(due.empty()) return 0;
	// The strategy's threat and befriend lists, rebuilt every 30 days (eu4.exe keeps them in the AI strategy, +0x3d8).
	struct cache_t { preview_catalog const* catalog = nullptr; int day = INT_MIN; preview_threat_map inputs;
		std::vector<std::vector<uint16_t>> borders; std::vector<std::vector<std::pair<unsigned, int>>> befriend; };
	static cache_t cache;
	if(cache.catalog != &catalog || int(catalog.today) - cache.day >= 30 || cache.befriend.size() != n) {
		cache.catalog = &catalog;
		cache.day = int(catalog.today);
		cache.inputs = preview_threat_inputs(catalog);
		std::vector<std::vector<uint16_t>> owned(n);
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
			if(catalog.owners[p] && catalog.owners[p] < n && catalog.province_profiles[p].kind == preview_province_kind::land) owned[catalog.owners[p]].push_back(uint16_t(p));
		std::vector<std::vector<uint16_t>> owned_all(n);
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
			if(catalog.owners[p] < n) owned_all[catalog.owners[p]].push_back(uint16_t(p));
		cache.borders.assign(n, {});
		for(unsigned c = 1; c < n; ++c) if(cache.inputs.provinces[c]) { cache.borders[c] = preview_border_provinces(catalog, owned, c); std::ranges::sort(cache.borders[c]); }
		std::vector<std::vector<preview_threat_entry>> threats(n);
		// Each list only reads the game: on all cores (serial with MERCATOR_SERIAL_AI or a trigger profile, as
		// preview_parallel_picks); the lists do not depend on the order.
		std::vector<unsigned> ids;
		for(unsigned c = 1; c < n; ++c) if(cache.inputs.provinces[c]) ids.push_back(c);
		static const bool serial = std::getenv("MERCATOR_SERIAL_AI") != nullptr;
		const auto each = [&](auto&& f) {
			if(serial || preview_trigger_profile_on || preview_undecided_keys) for(const auto c : ids) f(c);
			else std::for_each(std::execution::par, ids.begin(), ids.end(), f);
		};
		each([&](unsigned c) { threats[c] = preview_ai_threat_list(catalog, cache.inputs, owned, c, map_size, &cache.borders); });
		cache.befriend.assign(n, {});
		each([&](unsigned c) { cache.befriend[c] = preview_ai_befriend_list(catalog, cache.inputs, cache.borders, threats, c, map_size, &owned_all); });
	}
	auto const& inputs = cache.inputs;
	const preview_alliance_context x{&inputs, &cache.borders, map_size, &cache.befriend};
	static const bool debug = std::getenv("MERCATOR_AI_ALLIANCE_DEBUG") != nullptr;
	int formed = 0;
	for(const auto a : due) {
		auto& ca = catalog.countries[a];
		if(ca.overlord || !inputs.provinces[a] || preview_in_war(catalog, a)) continue;
		std::vector<unsigned> candidates;
		for(auto const& [b, v] : cache.befriend[a]) candidates.push_back(b);
		for(auto const& [b, count] : inputs.borders[a]) if(std::ranges::find(candidates, b) == candidates.end()) candidates.push_back(b);
		// Cancelling (FUN_14012b1f0's first loop: a relation whose score is below DIPLOMATIC_ACTION_BREAK_SCORE (30) goes
		// to FUN_14012b860 with the cancel flag, the alliance action's +0x38 = 0). The score is the offer's
		// (FUN_1405132b0), where a country in the relation's +0x170 list (taken as the current allies, inferred) with
		// acceptance above -10 keeps at least 30. Only at peace (the offers' own gate; breaking in a war costs
		// STABHIT_FOR_BREAKING_ALLIANCE_IN_WAR).
		for(size_t i = 0; i < ca.allies.size();) {
			const unsigned b = ca.allies[i];
			// Only relations in the wish list (+0xab0) are scored; Mercator's wish list is the candidates (inferred).
			if(b == player || b >= n || !catalog.countries[b].owned || std::ranges::find(candidates, b) == candidates.end()) { ++i; continue; }
			int s = preview_ai_alliance_offer(catalog, x, a, b);
			if(s < 30 && preview_ai_alliance_acceptance(catalog, x, a, b) > -10) s = 30;
			if(s >= 30) { ++i; continue; }
			ca.allies.erase(ca.allies.begin() + i);
			std::erase(catalog.countries[b].allies, a);
			if(debug) std::fprintf(stderr, "ai alliance broken %s %s score %d\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), s);
		}
		unsigned best = 0;
		int best_score = 49;
		for(const auto b : candidates) {
			if(b == a || b >= n || b == player || !catalog.countries[b].owned || catalog.countries[b].overlord || !inputs.provinces[b]) continue;
			if(std::ranges::find(ca.allies, b) != ca.allies.end()) continue;
			const int s = preview_ai_alliance_offer(catalog, x, a, b);
			if(s > best_score) { best_score = s; best = b; }
		}
		if(!best) continue;
		if(preview_ai_alliance_acceptance(catalog, x, best, a) <= 0) continue;
		auto& cb = catalog.countries[best];
		ca.allies.push_back(best);
		cb.allies.push_back(a);
		++formed;
		if(debug) std::fprintf(stderr, "ai alliance %s %s score %d\n", ca.tag.c_str(), cb.tag.c_str(), best_score);
	}
	return formed;
}
}
}
