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
// ally penalty, the threatened-by-rival +20 (Mercator picks no rivals in play), the difficulty and human-player terms, the emperor's unlawful territory, the Muslim
// schools, leagues, dishonoured alliances. Schedule: each AI country's diplomacy tick (preview_ai_diplomacy_schedule), candidates its
// befriend list and its land neighbours; the poster's random term (DIPLOMATIC_ACTION_RANDOM_FACTOR) is in the pick; breaking:
// preview_ai_alliance_day.
#include <string_view>
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_attitude.hpp"
#include "world_preview_clock.hpp"
#include "eu4_preview_ai_rivals.hpp"
#include "eu4_preview_ai_coalitions.hpp"
#include "eu4_preview_ai_vassalize.hpp"
#include "eu4_preview_war.hpp"
#include "eu4_preview_colonies.hpp"
#include "eu4_preview_ai_claims.hpp"
#include "eu4_preview_spy_networks.hpp"
#include <atomic>
#include <random>
#include <numeric>
#include <algorithm>
#include <climits>
#include <execution>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>

namespace extension {
using namespace std::string_view_literals;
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
	std::vector<std::vector<uint16_t>> const* owned = nullptr; // provinces by owner (preview_opinion_range), the day's
	std::vector<int64_t> const* navy = nullptr;                // naval strength +0x9968 in 17.15, the day's
	std::vector<int> const* used = nullptr;                    // diplomatic relations in use (preview_relations_used), kept current
};
// The attitude object's terms (FUN_140a67200 on A's relation to B; vtable slots read 2026-12-10, FUN_14008f440 = true,
// FUN_14008f450 = false): +0x30 +50 (friendly, threatened, defensive, protective, allied), +0x18 -1000 (hostile,
// rivalry, outraged, domineering), +0x20 -30 (rivalry, threatened, outraged), +0x48 -20 (neutral), +0x8 false -50 (none
// of those read), at least -1000. Attitude: rivalry from preview_ai_attitude, friendly for B in A's befriend list (1,492
// of the 1,508 friendly pairs in the 1445 save, but only 1,219 of the 4,237 befriend entries are friendly) when the
// friendly score (preview_ai_friendly_score) beats neutral's 750, allied for a current ally, else neutral; threatened,
// defensive and hostile are not decided.
// The friendly attitude's score (FUN_1400e7310): 0 for a rival; it needs the befriend value (strategy +0x138,
// FUN_14017d6d0) above 24, trust (relation +0x1e) above 29 and opinion (+0x2380) not below -25 (the maps +0x188 below
// 100 and +0x1b0 below 200 are not modelled, taken as 0). Base 500 / 1000 / 2000 / 4000 / 8000 for befriend below 100 /
// 200 / 300 / 400 / more; trust below 40 halves it, 60 - 69 x 1.5, 70 - 79 x 2, 80 - 89 x 2.5, 90 and up x 3; opinion
// below 0 halves it, 100 - 199 x 2, 200 and up x 4. CalcAttitudes (FUN_140a67390) keeps the highest positive score over
// neutral's 750 (FUN_1400e66c0), the current attitude's score counted x 1.5: from neutral the friendly score must pass
// 1,125, an attitude already friendly stays while it passes 500. (1444 save, befriend 100 - 199: 405 friendly, 505
// neutral; 200 - 299: 499 friendly, 76 neutral.) The attitudes are recalculated with the befriend lists (every 30 days).
inline int preview_ai_friendly_score(int befriend, int trust, int opinion) {
	if(befriend <= 24 || trust <= 29 || opinion < -25) return 0;
	int64_t v = befriend < 100 ? 500 : befriend < 200 ? 1000 : befriend < 300 ? 2000 : befriend < 400 ? 4000 : 8000;
	if(trust < 40) v = v * 1000 / 2000;
	else if(trust >= 60) v = trust < 70 ? v * 1500 / 1000 : trust < 80 ? v * 2 : trust < 90 ? v * 2500 / 1000 : v * 3;
	if(opinion < 0) v = v * 1000 / 2000;
	else if(opinion >= 200) v *= 4;
	else if(opinion >= 100) v *= 2;
	return int(v);
}
inline bool preview_ai_friendly(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	if(!x.befriend || a >= x.befriend->size()) return false;
	const auto found = std::ranges::find_if((*x.befriend)[a], [&](auto const& e) { return e.first == b; });
	if(found == (*x.befriend)[a].end()) return false;
	double opinion = 0;
	if(const auto range = preview_opinion_range(catalog, a, b, x.owned)) opinion = (range->first + range->second) / 2.0;
	auto const& current = catalog.countries[a].ai_friendly;
	const bool was = std::ranges::find(current, b) != current.end();
	return preview_ai_friendly_score(found->second, int(preview_start_trust(catalog, a, b)), int(opinion)) * (was ? 1500 : 1000) > 750 * (was ? 1000 : 1500);
}
inline int preview_ai_alliance_attitude_term(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	const auto attitude = preview_ai_attitude(catalog, a, b);
	if(attitude == "attitude_rivalry"sv) return -1000;
	// An ally's attitude is allied (att_allied, +0x30): +50.
	if(std::ranges::find(catalog.countries[a].allies, b) != catalog.countries[a].allies.end()) return 50;
	if(attitude.empty() && std::ranges::find(catalog.countries[a].ai_friendly, b) != catalog.countries[a].ai_friendly.end()) return 50;
	if(attitude.empty()) return -20;
	return 0;
}
inline int preview_ai_alliance_acceptance(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b, std::string* trace = nullptr) {
	const auto note = [&](char const* what, int value) { if(trace) *trace += std::string(" ") + what + "=" + std::to_string(value); };
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	int v = 0;
	if(cb.last_bankruptcy != INT_MIN && int(catalog.today) - cb.last_bankruptcy < int(catalog.defines.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0)) v -= 50;
	note("bankrupt", v);
	if(std::ranges::find(ca.historical_rivals, cb.tag) != ca.historical_rivals.end()) return v - 1000;
	if(ca.overlord) return v - 1000;
	// Strength (FUN_14039d260, both AI): r = ((B1 + 1) / (A1 + 1) + (B2 + 1) / (A2 + 1)) / 2 in 17.15 (the +1.0 is
	// DAT_141fd3b38, the / 2 DAT_141fd36a8), with cache 1 the army strength (+0x96c0, FUN_14093c790) and cache 2 the
	// manpower strength (+0x96c8, FUN_14093ca70: military tactics without discipline x (max manpower in thousands + 2 x
	// the land force limit), at least 1). army = min(20, floor(10 r - 10)). navy = min(10, floor(5 n - 5)) with
	// n = (B + 1) / (A + 1) of the naval strength (+0x9968, FUN_14036e7a0). Both are doubled when negative under an
	// attitude with +0x48 (neutral) or without +0x8 (allied, overlord and the subject attitudes).
	const auto manpower_strength = [](preview_country const& k) { return preview_ai_manpower_strength(k); };

	const int64_t a1 = std::max<int64_t>(0, x.m->strength[a]) + 0x8000, b1 = std::max<int64_t>(0, x.m->strength[b]) + 0x8000;
	const int64_t a2 = manpower_strength(ca) + 0x8000, b2 = manpower_strength(cb) + 0x8000;
	const int64_t ratio = ((b1 << 15) / a1 + (b2 << 15) / a2) * 0x8000 / 65536;
	int army = int(std::min<int64_t>(20, ((ratio * 0xa0000 >> 15) - 0xa0000) >> 15));
	const auto navy_of = [&](unsigned c) { return x.navy ? (*x.navy)[c] : std::llround(preview_navy_strength(catalog, c) * 32768.0); };
	const int64_t an = navy_of(a) + 0x8000, bn = navy_of(b) + 0x8000;
	int navy = int(std::min<int64_t>(10, ((((bn << 15) / an) * 0x50000 >> 15) - 0x50000) >> 15));
	{
		const auto attitude = preview_ai_attitude(catalog, a, b);
		const bool friendly = attitude.empty() && std::ranges::find(ca.allies, b) == ca.allies.end() && std::ranges::find(ca.ai_friendly, b) != ca.ai_friendly.end();
		const bool doubled = attitude != "attitude_rivalry"sv && !friendly; // neutral (+0x48) or allied / overlord / subject (no +0x8)
		if(doubled && army < 0) army *= 2;
		if(doubled && navy < 0) navy *= 2;
	}
	v += army + navy;
	note("army", army);
	note("navy", navy);
	// Allies of rivals and enemies, both ways.
	const int rival_penalty = int(catalog.defines.get("NAI.RIVAL_ALLIANCE_PENALTY", 50.0)), enemy_penalty = int(catalog.defines.get("NAI.ENEMY_ALLIANCE_PENALTY", 25.0));
	const auto rival_of = [&](unsigned p, unsigned q) {
		return std::ranges::any_of(catalog.countries[p].rivals, [&](auto const& rv) { return rv.first == q; });
	};
	for(const auto ally : cb.allies)
		if(ally != a) {
			if(rival_of(a, ally)) v -= rival_penalty;
			else if(rival_of(ally, a)) v -= enemy_penalty;
		}
	for(const auto ally : ca.allies)
		if(ally != b) {
			if(rival_of(b, ally)) v -= rival_penalty;
			else if(rival_of(ally, b)) v -= enemy_penalty;
		}
	// No allies yet (FUN_14039d260 after the threatened-by-rival term): when the gamestate's per-country table (+0x1d48,
	// non-zero for a human player) marks both as AI, +20 when A has no alliance and +10 when B has none. The count is
	// country +0x1fe4, which FUN_14093fe30 raises once per country in the alliance relation list (+0x1578, the same pass
	// that fills the allies list +0x19b8). Towards a human B a game rule gives +10 or -20 instead (not ported: Mercator's
	// AI does not offer alliances to the player). EU4's HRE minors ally in the first days with one side's attitude
	// neutral (1444 save: 44 of the 104 directions of the 52 HRE alliance pairs of 1445), which the term explains.
	if(!preview_human(catalog, a, catalog.player) && !preview_human(catalog, b, catalog.player)) {
		int lonely = 0;
		if(ca.allies.empty()) lonely += 20;
		if(cb.allies.empty()) lonely += 10;
		v += lonely;
		note("no_allies", lonely);
	}
	// Opinion.
	double opinion = 0;
	if(const auto range = preview_opinion_range(catalog, a, b, x.owned)) opinion = (range->first + range->second) / 2.0;
	const int op = int(opinion);
	note("opinion", op);
	if(op < int(catalog.defines.get("NDiplomacy.MIN_RELATIONS_TO_ALLY", -25.0))) return v - 1000;
	v += op / 4;
	// Religion.
	const bool accepted = ca.religion_key == cb.religion_key || (!ca.secondary_religion_key.empty() && ca.secondary_religion_key == cb.religion_key);
	if(!accepted) v -= 10;
	if(std::ranges::find(ca.royal_marriages, b) != ca.royal_marriages.end()) v += 10;
	// DIPLO_AT_WAR (FUN_14039d260): B attacking in a war A is not in, the war begun after the game start (the war's date
	// against gamestate +0x1df4; Mercator's history wars carry day 0) - but only when A and B are not allied
	// (local_420 = FUN_140a68d50, the relation's alliance test, gates this term, the powerful-allies penalty and the
	// distance divisor). An ally's offensive war without A therefore does not cancel the alliance.
	const bool allied = std::ranges::find(ca.allies, b) != ca.allies.end();
	if(!allied)
		for(auto const& w : catalog.wars)
			if(w.start > 0 && std::ranges::find(w.attackers, b) != w.attackers.end() && std::ranges::find(w.attackers, a) == w.attackers.end() &&
					std::ranges::find(w.defenders, a) == w.defenders.end())
				return v - 1000;
	note("before_attitude", v);
	v += preview_ai_alliance_attitude_term(catalog, x, a, b);
	note("attitude", preview_ai_alliance_attitude_term(catalog, x, a, b));
	// Trust.
	const int trust = int(preview_start_trust(catalog, a, b));
	note("trust", trust);
	if(trust < 31) return v - 1000;
	v += trust < 50 ? trust * 2 - 100 : trust - 50;
	// Common rivals.
	int common = 0;
	for(auto const& [rival, day] : ca.rivals)
		if(rival_of(b, rival)) common = std::max(common, std::min(10, (int(catalog.today) - day) / 30 / 2));
	v += common;
	// Too many relations.
	const int limit = int(preview_country_modifier(ca, "diplomatic_upkeep"));
	const int used = x.used ? (*x.used)[a] : preview_relations_used(catalog, a);
	// FUN_1404ebb70 returns 0 when A already has a relation with B (FUN_140a752b0 on A's relation to B): an ally or a
	// royal marriage, or a guarantee either way.
	const bool related = std::ranges::find(ca.allies, b) != ca.allies.end() || std::ranges::find(ca.royal_marriages, b) != ca.royal_marriages.end() ||
		std::ranges::find(cb.guaranteed_by, a) != cb.guaranteed_by.end() || std::ranges::find(ca.guaranteed_by, b) != ca.guaranteed_by.end();
	if(!related && used >= limit) v += int(catalog.defines.get("NAI.ALLIANCE_DESIRE_TOO_MANY_RELATIONS", -20.0)) * (used - limit + 1);
	note("relations_over", used - limit + 1);
	v += int(preview_country_modifier(cb, "diplomatic_reputation") * 5.0);
	// Distance.
	if(x.borders) {
		const int distance = preview_border_distance(catalog, (*x.borders)[a], (*x.borders)[b], x.map_size);
		// DIPLO_BORDER_DISTANCE: (distance - DIPLOMATIC_INTEREST_DISTANCE) / 5 when positive, / 10 for an ally.
		const int beyond = distance - int(catalog.defines.get("NAI.DIPLOMATIC_INTEREST_DISTANCE", 150.0));
		if(beyond / 5 > 0) v -= allied ? beyond / 10 : beyond / 5;
		note("distance", distance);
	}
	note("total", v);
	return v;
}
inline int preview_ai_alliance_offer(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	if(preview_ai_attitude(catalog, a, b) == "attitude_rivalry"sv) return 0; // the attitude's +0x18 test
	const int mult = int(std::lround(catalog.defines.get("NAI.DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT", 3.0) * 1000.0));
	int s = int(int64_t(preview_ai_alliance_acceptance(catalog, x, a, b)) * 1000 * mult / 1000 / 1000);
	if(const int floor = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_BREAK_SCORE", 30.0)); s > 0 && s < floor) s = floor;
	if(catalog.countries[a].ai_personality == "ai_diplomat"sv) s = int(int64_t(s) * std::lround(catalog.defines.get("NAI.DIPLOMATIC_ACTION_PERSONALITY_MULT", 1.5) * 1000.0) / 1000);
	return s;
}
// Whether p already has a relation with q that costs a relation slot (FUN_140a752b0): an alliance, a royal marriage or a
// guarantee either way.
inline bool preview_ai_relation_held(preview_catalog const& catalog, unsigned p, unsigned q) {
	auto const& kp = catalog.countries[p];
	auto const& kq = catalog.countries[q];
	return std::ranges::find(kp.allies, q) != kp.allies.end() || std::ranges::find(kp.royal_marriages, q) != kp.royal_marriages.end() ||
		std::ranges::find(kq.guaranteed_by, p) != kq.guaranteed_by.end() || std::ranges::find(kp.guaranteed_by, q) != kp.guaranteed_by.end();
}
inline int preview_ai_opinion_of(preview_catalog const& catalog, preview_alliance_context const& x, unsigned holder, unsigned other) {
	if(const auto range = preview_opinion_range(catalog, holder, other, x.owned)) return int((range->first + range->second) / 2.0);
	return 0;
}
// The royal marriage's acceptance (FUN_1404f0bf0) of evaluator e for asker o: -1000 when either government cannot marry
// (FUN_1407abed0, the government's royal_marriage); e's opinion of o / 4; the attitude (rivalry -1000, ally or friendly
// +20 (+0x30), neutral -20 (+0x48), disloyal or rebellious towards the overlord -1000 (+0x20; -30 elsewhere, not
// modelled), at least -1000); same culture group +20; same religion +5; neighbours (FUN_1401292e0) +5; e's ruler's
// personalities' royal_marriage_acceptance; MARRIAGE_DESIRE_TOO_MANY_RELATIONS per relation over the limit
// (FUN_1404ebb70, as the alliance's); o's diplomatic reputation (modifier 0x85) x 5; e's border distance to o / 10.
// Not ported: the Muslim school terms (SAME_MUSLIM_SCHOOL_ALLIANCE_ACCEPTANCE, NOT_SAME_..._ROYAL_MARRIAGE_ACCEPTANCE),
// the +0x38 attitude's +20, and the 99999 of the gamestate +0x23a1 case.
inline int preview_ai_marriage_acceptance(preview_catalog const& catalog, preview_alliance_context const& x, unsigned e, unsigned o) {
	auto const& ce = catalog.countries[e];
	auto const& co = catalog.countries[o];
	if(!ce.gov_royal_marriage || !co.gov_royal_marriage) return -1000;
	int v = preview_ai_opinion_of(catalog, x, e, o) / 4;
	int attitude = 0;
	const auto kind = preview_ai_attitude(catalog, e, o);
	if(kind == "attitude_rivalry"sv) attitude -= 1000;
	else if(std::ranges::find(ce.allies, o) != ce.allies.end() || (kind.empty() && std::ranges::find(ce.ai_friendly, o) != ce.ai_friendly.end())) attitude += 20;
	else if(kind == "attitude_disloyal"sv || kind == "attitude_rebellious"sv) attitude -= 1000;
	else if(kind.empty()) attitude -= 20;
	v += std::max(-1000, attitude);
	if(!ce.culture_group_key.empty() && ce.culture_group_key == co.culture_group_key) v += 20;
	if(ce.religion_key == co.religion_key) v += 5;
	if(x.borders && preview_borders_touch(catalog, (*x.borders)[e], (*x.borders)[o])) v += 5;
	for(auto const& key : ce.ruler_personalities)
		for(auto const& def : catalog.personality_defs)
			if(def.key == key) v += def.royal_marriage_acceptance;
	const int limit = int(preview_country_modifier(ce, "diplomatic_upkeep"));
	const int used = x.used ? (*x.used)[e] : preview_relations_used(catalog, e);
	if(!preview_ai_relation_held(catalog, e, o) && used >= limit) v += int(catalog.defines.get("NAI.MARRIAGE_DESIRE_TOO_MANY_RELATIONS", -50.0)) * (used - limit + 1);
	v += int(preview_country_modifier(co, "diplomatic_reputation") * 5.0);
	if(x.borders) v -= preview_border_distance(catalog, (*x.borders)[e], (*x.borders)[o], x.map_size) / 10;
	return v;
}
// The AI's royal marriage score (FUN_1404f0920) of A for B: 0 unless both governments can marry and the subject types'
// can_marry allow it (FUN_1402f1a30); B's acceptance x DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT, x
// _NO_POWER_COST_RELATION_MULT when A holds no relation with B (FUN_140a752b0), x DIPLOMATIC_ACTION_PERSONALITY_MULT for
// ai_diplomat, at least DIPLOMATIC_ACTION_BREAK_SCORE unless the acceptance is very low. The vassalize attitude's
// + DIPLOMATIC_ACTION_IMPROVE_RELATIONS_VASSALIZE_FACTOR is not modelled (no vassalize attitude).
inline int preview_ai_marriage_score(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	if(!ca.gov_royal_marriage || !catalog.countries[b].gov_royal_marriage) return 0;
	if(!preview_subject_relation_allowed(catalog, a, b, [](auto const& r) -> auto const& { return r.marry; })) return 0;
	const int acceptance = preview_ai_marriage_acceptance(catalog, x, b, a);
	const auto mult = [&](char const* key, double fallback) { return int64_t(std::llround(catalog.defines.get(key, fallback) * 1000.0)); };
	int64_t s = int64_t(acceptance) * 1000 * mult("NAI.DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT", 2.0) / 1000;
	if(!preview_ai_relation_held(catalog, a, b)) s = mult("NAI.DIPLOMATIC_ACTION_ROYAL_MARRIAGE_NO_POWER_COST_RELATION_MULT", 0.25) * s / 1000;
	if(ca.ai_personality == "ai_diplomat"sv) s = mult("NAI.DIPLOMATIC_ACTION_PERSONALITY_MULT", 1.5) * s / 1000;
	s /= 1000;
	if(const int floor = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_BREAK_SCORE", 30.0)); acceptance * 1000 > -25000 && s < floor) s = floor;
	return int(s);
}
// The improved_relation opinion o holds of a (o's opinion modifier from a's diplomat), and its cap: the modifier's max,
// max_vassal when a is o's overlord (FUN_140a737f0 reads +0x60 / +0x64).
inline double preview_improved_relation(preview_catalog const& catalog, unsigned o, unsigned a) {
	for(auto const& op : catalog.countries[o].opinions) if(op.target == a && op.modifier == "improved_relation"sv) return op.value;
	return 0;
}
inline double preview_improved_relation_cap(preview_catalog const& catalog, unsigned o, unsigned a) {
	const auto found = catalog.opinion_modifiers.find("improved_relation");
	if(found == catalog.opinion_modifiers.end()) return 0;
	return catalog.countries[o].overlord == a && found->second.max_vassal ? found->second.max_vassal : found->second.max;
}
// The rate of a's diplomat improving relations with t (FUN_140a73ec0), in thousandths of an opinion point a month: with
// p = t's opinion of a, k = min(5000, 200000 / (|p| + 1)) / 2; the rate is (1000 + improve_relation_modifier x 1000) x
// (k + a's diplomatic reputation x 50 + 500) / 1000 (3000 at opinion 0). The diplomats' own improve_relation_modifier
// (the +0x1480 list's type-2 entries) is not modelled.
inline int64_t preview_improve_relation_rate(preview_catalog const& catalog, unsigned a, int opinion) {
	const int64_t k = std::min<int64_t>(5000, 200000 / (std::abs(opinion) + 1)) / 2;
	const int64_t reputation = std::llround(preview_country_modifier(catalog.countries[a], "diplomatic_reputation") * 1000.0);
	const int64_t modifier = std::llround(preview_country_modifier(catalog.countries[a], "improve_relation_modifier") * 1000.0);
	return std::max<int64_t>(0, (modifier + 1000) * (reputation * 50 / 1000 + k + 500) / 1000);
}
// One step of a's diplomat improving relations with t (FUN_140a73ad0): the gain is the rate rounded up to a whole point;
// t's improved_relation of a gains it up to the modifier's max (max_vassal when a is t's overlord), and a's of t gains
// half of it up to max_in_other_direction. On the mission's first step (FUN_140a73540, start: both entries are made,
// with delayed decay) there is no gain when t's entry already holds the gain or more. Returns whether t's entry has
// reached its max, which ends the mission (STOPIMPROVERELATIONSMAXOPINION).
inline bool preview_improve_relation_step(preview_catalog& catalog, unsigned a, unsigned t, bool start) {
	const auto found = catalog.opinion_modifiers.find("improved_relation");
	if(found == catalog.opinion_modifiers.end()) return true;
	const auto entry = [&](unsigned holder, unsigned other) -> preview_country::opinion& {
		auto& ops = catalog.countries[holder].opinions;
		auto e = std::ranges::find_if(ops, [&](auto const& op) { return op.target == other && op.modifier == "improved_relation"sv; });
		if(e != ops.end()) return *e;
		return ops.emplace_back(preview_country::opinion{other, "improved_relation", 0.0, INT_MAX});
	};
	int opinion = 0;
	if(const auto range = preview_opinion_range(catalog, t, a)) opinion = int((range->first + range->second) / 2.0);
	const int64_t rate = preview_improve_relation_rate(catalog, a, opinion);
	int64_t gain = rate / 1000 + (rate % 1000 != 0 ? 1 : 0);
	auto& theirs = entry(t, a);
	auto& ours = entry(a, t);
	if(start && gain - 1 < int64_t(theirs.value)) gain = 0;
	const double cap = preview_improved_relation_cap(catalog, t, a);
	theirs.value = std::min(cap, theirs.value + double(gain));
	ours.value = std::min(double(found->second.max_in_other_direction), ours.value + double(gain) / 2.0);
	return theirs.value >= cap;
}
// A diplomat sent to improve relations: it starts on arrival (envoy travel is not modelled) with its first step.
inline void preview_improve_relation_start(preview_catalog& catalog, unsigned a, unsigned t) {
	if(!preview_improve_relation_step(catalog, a, t, true)) catalog.countries[a].improving.push_back(t);
}
// The AI's improve relation score (FUN_140574c50) of A for B: 0 when B is another's subject, B's opinion of A is 200 or
// more, A's attitude is rivalry, or B already holds 75 improved_relation of A (175 towards A's subject). Then: for an ally,
// 3 / 2 / 1 x DIPLOMATIC_ACTION_IMPROVE_RELATIONS_ALLY_FACTOR by B's opinion of A (below 25, below 50, below 100); for a
// friendly attitude without an alliance (+0x30) the ally factor, twice when B dislikes A while A likes B; x
// DIPLOMATIC_ACTION_PERSONALITY_MULT for ai_diplomat. Not modelled: the befriend (+0x38), vassalize (+0x28), annex,
// join-the-HRE and supporting-heir terms, and a subject's liberty-desire branch.
inline int preview_ai_improve_score(preview_catalog const& catalog, preview_alliance_context const& x, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	if(cb.overlord && cb.overlord != a) return 0;
	const int their = preview_ai_opinion_of(catalog, x, b, a);
	if(their >= 200) return 0;
	if(preview_ai_attitude(catalog, a, b) == "attitude_rivalry"sv) return 0;
	if(preview_improved_relation(catalog, b, a) >= (cb.overlord == a ? 175.0 : 75.0)) return 0;
	const int ally = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_IMPROVE_RELATIONS_ALLY_FACTOR", 50.0));
	int s = 0;
	if(std::ranges::find(ca.allies, b) != ca.allies.end()) s += their < 25 ? 3 * ally : their < 50 ? 2 * ally : their < 100 ? ally : 0;
	else if(std::ranges::find(ca.ai_friendly, b) != ca.ai_friendly.end())
		s += their < 0 && preview_ai_opinion_of(catalog, x, a, b) > 0 ? 2 * ally : ally;
	if(ca.ai_personality == "ai_diplomat"sv) s = int(int64_t(s) * std::llround(catalog.defines.get("NAI.DIPLOMATIC_ACTION_PERSONALITY_MULT", 1.5) * 1000.0) / 1000);
	return s;
}
// The diplomats a country has (envoys: base values, religion, traditions; the AI's ai_nation extra) and those free.
inline int preview_free_diplomats(preview_catalog const& catalog, unsigned c, unsigned player) {
	auto const& k = catalog.countries[c];
	const int total = int(k.diplomats + (preview_human(catalog, c, player) ? 0.0 : catalog.ai_nation_diplomats));
	return std::max(0, total - int(k.improving.size()) - int(k.spying.size()));
}
// The month's improvement (FUN_140a73ad0 from the mission's monthly update): every improving diplomat takes a step; one
// whose target's entry has reached its max is free again, as is one whose target is gone. (eu4.exe staggers the
// countries' monthly updates over the month; here they all run on the 1st.)
inline void preview_improve_relations_month(preview_catalog& catalog) {
	for(unsigned a = 1; a < catalog.countries.size(); ++a) {
		auto& ca = catalog.countries[a];
		if(ca.improving.empty()) continue;
		if(!ca.owned) { ca.improving.clear(); continue; }
		auto targets = ca.improving;
		std::erase_if(targets, [&](unsigned t) {
			return t >= catalog.countries.size() || !catalog.countries[t].owned || preview_improve_relation_step(catalog, a, t, false);
		});
		catalog.countries[a].improving = std::move(targets);
	}
}
// The strategy's threat and befriend lists, rebuilt every 30 days by the AI's pass (eu4.exe keeps them in the AI
// strategy, +0x3d8). Player actions read them but never rebuild them, so a click cannot move the AI's dice.
// Kept in the catalog (catalog.ai_lists), so it is saved and resumed with the campaign.
struct preview_alliance_cache { int day = INT_MIN; preview_threat_map inputs;
	std::vector<std::vector<uint16_t>> borders; std::vector<std::vector<std::pair<unsigned, int>>> befriend;
	std::vector<std::vector<preview_threat_entry>> threats; };
// The lists as text, by content (borders sorted by country), for comparing a resumed campaign with the original
// (MERCATOR_CAMPAIGN_DUMP_AFTER_REPLACE). Empty when the lists were never built.
inline std::string preview_alliance_cache_text(preview_catalog const& catalog) {
	auto const* c = catalog.ai_lists.find<preview_alliance_cache>();
	if(!c) return "\nai_lists none";
	std::string out = "\nai_lists day " + std::to_string(c->day);
	const auto tag = [&](unsigned k) { return k < catalog.countries.size() ? catalog.countries[k].tag : std::to_string(k); };
	for(size_t k = 1; k < catalog.countries.size(); ++k) {
		const auto at = [&](auto const& v) { return k < v.size(); };
		out += "\nai_country " + tag(unsigned(k));
		if(at(c->inputs.provinces)) out += " provinces " + std::to_string(c->inputs.provinces[k]);
		if(at(c->inputs.ports)) out += " ports " + std::to_string(c->inputs.ports[k]);
		if(at(c->inputs.strength)) out += " strength " + std::to_string(c->inputs.strength[k]);
		if(at(c->inputs.borders)) {
			std::vector<std::pair<unsigned, int>> b(c->inputs.borders[k].begin(), c->inputs.borders[k].end());
			std::ranges::sort(b);
			out += " borders";
			for(auto const& [o, v] : b) out += " " + tag(o) + ":" + std::to_string(v);
		}
		if(at(c->borders)) out += " border_provinces " + std::to_string(c->borders[k].size());
		if(at(c->befriend)) { out += " befriend"; for(auto const& [o, v] : c->befriend[k]) out += " " + tag(o) + ":" + std::to_string(v); }
		if(at(c->threats)) {
			out += " threats";
			for(auto const& e : c->threats[k]) {
				out += " " + tag(e.b) + ":" + std::to_string(e.value);
				for(const auto t : e.terms) out += "," + std::to_string(t);
			}
		}
	}
	return out;
}
inline preview_alliance_cache& preview_alliance_lists(preview_catalog& catalog) { return catalog.ai_lists.get<preview_alliance_cache>(); }
// The day's alliance offers; returns the number of alliances formed.
// Sets catalog.owner_index for a scope that never changes ownership, and restores the previous one after.
struct preview_owner_index {
	preview_catalog& catalog;
	std::vector<std::vector<uint16_t>> const* previous;
	std::vector<std::vector<uint16_t>> index;
	explicit preview_owner_index(preview_catalog& c) : catalog(c), previous(c.owner_index), index(c.countries.size()) {
		for(size_t p = 1; p < c.owners.size() && p < c.province_profiles.size(); ++p)
			if(c.owners[p] && c.owners[p] < index.size()) index[c.owners[p]].push_back(uint16_t(p));
		c.owner_index = &index;
	}
	~preview_owner_index() { catalog.owner_index = previous; }
	preview_owner_index(preview_owner_index const&) = delete;
	preview_owner_index& operator=(preview_owner_index const&) = delete;
};
inline int preview_ai_alliance_day(preview_catalog& catalog, unsigned player, glm::vec2 map_size, std::mt19937& dice, std::mt19937& rival_dice) {
	const preview_owner_index owner_index(catalog); // the pass changes alliances, claims and networks, never ownership
	const size_t n = catalog.countries.size();
	std::vector<unsigned> due;
	for(unsigned a = 1; a < n; ++a)
		if(!preview_human(catalog, a, player) && a != catalog.rolled_player && catalog.countries[a].owned && catalog.countries[a].ai_diplomacy_due) due.push_back(a);
	if(due.empty()) return 0;
	auto& cache = preview_alliance_lists(catalog);
	if(cache.day == INT_MIN || int(catalog.today) - cache.day >= 30 || cache.befriend.size() != n) {
		const preview_clock_profile _p("ai_alliance_lists");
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
		auto& threats = cache.threats;
		threats.assign(n, {});
		// Each list only reads the game: on all cores (serial with MERCATOR_SERIAL_AI or a trigger profile, as
		// preview_parallel_picks); the lists do not depend on the order.
		std::vector<unsigned> ids;
		for(unsigned c = 1; c < n; ++c) if(cache.inputs.provinces[c]) ids.push_back(c);
		static const bool serial = std::getenv("MERCATOR_SERIAL_AI") != nullptr;
		const auto each = [&](auto&& f) {
			if(serial || preview_trigger_profile_on || preview_undecided_keys) for(const auto c : ids) f(c);
			else std::for_each(std::execution::par, ids.begin(), ids.end(), f);
		};
		// Each country's own share of the casus belli checks first, instead of once per pair of countries.
		const auto cacheable = preview_cb_self_cacheable(catalog);
		std::vector<preview_cb_self_cache> cb_self(n);
		each([&](unsigned c) { preview_fill_cb_self_cache(catalog, c, cb_self[c], cacheable); });
		each([&](unsigned c) { threats[c] = preview_ai_threat_list(catalog, cache.inputs, owned, c, map_size, &cache.borders, &cb_self); });
		cache.befriend.assign(n, {});
		each([&](unsigned c) { cache.befriend[c] = preview_ai_befriend_list(catalog, cache.inputs, cache.borders, threats, c, map_size, &owned_all); });
		// The friendly attitudes (CalcAttitudes, FUN_140184180), each country's own list from the previous one.
		const preview_alliance_context fresh{&cache.inputs, &cache.borders, map_size, &cache.befriend, &owned_all};
		const preview_clock_profile _f("ai_alliance_lists: friendly");
		std::vector<std::vector<unsigned>> friendly(n);
		each([&](unsigned c) { for(auto const& [b, v] : cache.befriend[c]) if(preview_ai_friendly(catalog, fresh, c, b)) friendly[c].push_back(b); });
		for(unsigned c = 1; c < n; ++c) catalog.countries[c].ai_friendly = std::move(friendly[c]);
		// The rival candidates (RebuildEnemyList's rival part, eu4_preview_ai_rivals.hpp), then the first rivals of the
		// countries that have none chosen yet (FUN_1402eda50, in country order).
		const preview_clock_profile _r("ai_alliance_lists: rivals");
		preview_rival_context rx{&cache.inputs, &cache.borders, &owned_all, map_size};
		preview_rival_context_fill(catalog, rx);
		std::vector<std::vector<std::pair<unsigned, int>>> candidates(n);
		each([&](unsigned c) { candidates[c] = preview_ai_rival_candidates(catalog, rx, c); });
		for(unsigned c = 1; c < n; ++c) catalog.countries[c].ai_rival_candidates = std::move(candidates[c]);
		for(unsigned c = 1; c < n; ++c)
			if(catalog.countries[c].owned && !catalog.countries[c].rivals_initialized && c != catalog.rolled_player)
				preview_ai_rivals_initial(catalog, rx, c, rival_dice);
		// The vassal scores and domineering attitudes (eu4_preview_ai_vassalize.hpp; the befriend builder's part). Each
		// writes only its own country's fields.
		{
			const preview_clock_profile _v("ai_alliance_lists: vassals");
			each([&](unsigned c) { if(!preview_human(catalog, c, player) && c != catalog.rolled_player) preview_ai_vassal_scores(catalog, rx, c); });
		}
		{
			// The antagonism lists and hostile attitudes, after the vassal scores (whose conquest route adds antagonize).
			const preview_clock_profile _h("ai_alliance_lists: hostile");
			each([&](unsigned c) { if(!preview_human(catalog, c, player) && c != catalog.rolled_player) preview_ai_hostile_attitudes(catalog, rx, c); });
			each([&](unsigned c) {
				auto& list = catalog.countries[c].ai_threats;
				list.clear();
				for(auto const& e : cache.threats[c]) if(e.value > 0) list.push_back(e.b);
			});
			if(std::getenv("MERCATOR_AI_VASSAL_DEBUG") && catalog.today % 360 < 30) {
				auto& g = preview_vassal_gate_counts();
				std::fprintf(stderr, "ai vassal gates day %d", int(catalog.today));
				for(auto& x : g) std::fprintf(stderr, " %lld", x.exchange(0));
				std::fprintf(stderr, "\n");
			}
		}
		// The preferred coalition targets (FUN_1403e3940, called from FUN_1402ee280; here with the 30-day lists, the
		// frequency not traced). Each pick writes only its own country's fields.
		const preview_clock_profile _c("ai_alliance_lists: coalitions");
		preview_coalitions_tidy(catalog);
		preview_coalition_context cx{&cache.inputs, &cache.borders, &owned_all, map_size, &cache.threats};
		preview_coalition_context_fill(catalog, cx);
		each([&](unsigned c) { if(!preview_human(catalog, c, player) && c != catalog.rolled_player) preview_ai_coalition_pick(catalog, cx, c); });
	}
	auto const& inputs = cache.inputs;
	// The day's ownership and naval strengths, read by every acceptance below.
	std::vector<std::vector<uint16_t>> owned_today(n);
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] < n) owned_today[catalog.owners[p]].push_back(uint16_t(p));
	const std::vector<int64_t> navy = preview_navy_strengths(catalog);
	std::vector<int> used(n, 0);
	for(unsigned c = 1; c < n; ++c) {
		auto const& k = catalog.countries[c];
		used[c] += int(k.allies.size() + k.royal_marriages.size());
		for(const auto g : k.guaranteed_by) if(g < n) ++used[g];
	}
	// The rival choice comes first on the diplomat's tick (FUN_14013d4c0 calls FUN_14013f5e0 before the alliance pass).
	{
		const preview_clock_profile _r("ai_alliance_day: rivals");
		preview_rival_context rx{&inputs, &cache.borders, &owned_today, map_size};
		preview_rival_context_fill(catalog, rx);
		for(const unsigned a : due) preview_ai_rival_tick(catalog, rx, a, rival_dice);
	}
	const preview_alliance_context x{&inputs, &cache.borders, map_size, &cache.befriend, &owned_today, &navy, &used};
	preview_coalition_context cx{&inputs, &cache.borders, &owned_today, map_size, &cache.threats};
	preview_coalition_context_fill(catalog, cx);
	static const bool debug = std::getenv("MERCATOR_AI_ALLIANCE_DEBUG") != nullptr;
	// MERCATOR_ALLIANCE_PAIRS=<file of "A B" tag lines>: each pair's acceptance, term by term, at the first offers (diagnosis).
	static bool pairs_done = false;
	if(static const char* pairs = std::getenv("MERCATOR_ALLIANCE_PAIRS"); pairs && !pairs_done) {
		pairs_done = true;
		std::unordered_map<std::string, unsigned> by_tag;
		for(unsigned c = 1; c < n; ++c) if(catalog.countries[c].owned) by_tag[catalog.countries[c].tag] = c;
		std::FILE* in = std::fopen(pairs, "r");
		char ta[8], tb[8];
		while(in && std::fscanf(in, "%7s %7s", ta, tb) == 2) {
			if(!by_tag.contains(ta) || !by_tag.contains(tb)) continue;
			const auto a = by_tag[ta], b = by_tag[tb];
			std::string ab, ba;
			const int vab = preview_ai_alliance_acceptance(catalog, x, a, b, &ab), vba = preview_ai_alliance_acceptance(catalog, x, b, a, &ba);
			const bool listed = std::ranges::any_of(cache.befriend[a], [&](auto const& e) { return e.first == b; });
			std::fprintf(stderr, "pair %s %s offer %d accept %d befriend %d |%s |%s\n", ta, tb, preview_ai_alliance_offer(catalog, x, a, b), vba, int(listed), ab.c_str(), ba.c_str());
		}
		if(in) std::fclose(in);
	}
	int formed = 0;
	// The pass (FUN_14013b810) and the executor (FUN_14012b1f0), per due country A:
	// - candidates: every country of the gamestate's list whose capital A has discovered (the capital's discovery bits,
	//   capital +0x5e0), not A; during the first 6 months after the start date (gamestate +0x1df4 plus 6 months,
	//   FUN_1414c8030) every one is scored, afterwards each with a 1-in-5 roll; A's allies are always scored (the record
	//   that keeps or cancels the alliance). Nothing for a country in a league or coalition (+0x1948, not modelled).
	// - FUN_14012a7f0 keeps the alliance record's score (FUN_1405132b0): a new record needs DIPLOMATIC_ACTION_PROPOSE_SCORE
	//   (50); a negative score drops a record whose alliance does not exist.
	// - The executor's last loop offers every record whose relation cooldown (A's relation +0x30) has passed, unless the
	//   slot rule below holds it back; the poster keeps the tick's best (below), and sending it sets the cooldown to
	//   DIPLOMAT_COOLDOWN_TIME (1) months later (the 1445 save: 550 last_send_diplomat dates on 1444.12.12 - 16, a month
	//   after the first ticks). The target accepts when its acceptance (FUN_14039d260) is positive. Left out: the poster's
	//   per-action-type factor (1 - uses / (country +0x2750 x k))^2 from the country's map +0x2758, the +0xae0 pending
	//   list, and the other diplomatic actions that compete for the tick's one action (royal marriages, access, ...).
	// - The slot rule (both AI): A with at most one free relation slot (+0x98c8, the slots left; +0x98c4 the relations over
	//   the limit, as FUN_1404ebb70 reads them) and no relation with B (FUN_140a752b0) holds the offer back unless it has no
	//   ally yet (+0x1fe4 < 1) or has a free slot and B has fewer than 2 allies; the same with A and B swapped.
	const int propose = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_PROPOSE_SCORE", 50.0));
	const int cooldown_months = std::max(0, int(catalog.defines.get("NDiplomacy.DIPLOMAT_COOLDOWN_TIME", 1.0)));
	const bool first_months = int(catalog.today) < preview_add_months(catalog, 0, 6);
	const auto free_slots = [&](unsigned c) {
		return std::max(0, int(preview_country_modifier(catalog.countries[c], "diplomatic_upkeep")) - used[c]);
	};
	const auto related = [&](unsigned p, unsigned q) {
		auto const& kp = catalog.countries[p];
		auto const& kq = catalog.countries[q];
		return std::ranges::find(kp.allies, q) != kp.allies.end() || std::ranges::find(kp.royal_marriages, q) != kp.royal_marriages.end() ||
			std::ranges::find(kq.guaranteed_by, p) != kq.guaranteed_by.end() || std::ranges::find(kp.guaranteed_by, q) != kp.guaranteed_by.end();
	};
	const auto held_back = [&](unsigned p, unsigned q) {
		const int slots = free_slots(p);
		if(slots > 1 || related(p, q)) return false;
		if(catalog.countries[p].allies.empty()) return false;
		if(slots > 0 && catalog.countries[q].allies.size() < 2) return false;
		return true;
	};
	for(const auto a : due) {
		auto& ca = catalog.countries[a];
		if(ca.overlord || !inputs.provinces[a]) continue;
		// At war the pass offers nothing but a claim (fabricating needs only peace with the province's owner, and pays from
		// the spy network without a diplomat).
		if(preview_in_war(catalog, a)) {
			const auto fab = preview_ai_fabricate_pick(catalog, a);
			const int score = preview_ai_fabricate_post_score(catalog, a, fab);
			if(score < propose) continue; // alone in the pick, the poster's random term changes nothing
			preview_ai_fabricate_send(catalog, a, fab.province);
			continue;
		}
		// Cancelling (FUN_14012b1f0's first loop: a relation whose score is below DIPLOMATIC_ACTION_BREAK_SCORE (30) goes
		// to FUN_14012b860 with the cancel flag, the alliance action's +0x38 = 0). The score is the offer's
		// (FUN_1405132b0), where a country in the relation's +0x170 list (taken as the current allies, inferred) with
		// acceptance above -10 keeps at least 30. Only at peace (the offers' own gate; breaking in a war costs
		// STABHIT_FOR_BREAKING_ALLIANCE_IN_WAR).
		const int break_score = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_BREAK_SCORE", 30.0));
		for(size_t i = 0; i < ca.allies.size();) {
			const unsigned b = ca.allies[i];
			if(preview_human(catalog, b, player) || b >= n || !catalog.countries[b].owned) { ++i; continue; }
			int s = preview_ai_alliance_offer(catalog, x, a, b);
			if(s < break_score && preview_ai_alliance_acceptance(catalog, x, a, b) > -10) s = break_score;
			if(s >= break_score) { ++i; continue; }
			ca.allies.erase(ca.allies.begin() + i);
			std::erase(catalog.countries[b].allies, a);
			--used[a];
			--used[b];
			if(debug) {
				std::string why;
				preview_ai_alliance_acceptance(catalog, x, a, b, &why);
				std::fprintf(stderr, "ai alliance broken %s %s score %d |%s\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), s, why.c_str());
			}
			if(std::FILE* log = preview_war_log())
				std::fprintf(log, "unally %d %s %s %d\n", int((catalog.start_days + catalog.today) / 365), ca.tag.c_str(), catalog.countries[b].tag.c_str(), s);
		}
		// The pass's candidates (FUN_14013b810), in order with their rolls: every country whose capital A has discovered;
		// after the first six months only on rand % 4 == 0; then by distance: with q = B's border distance to A /
		// FOREIGN_MINISTER_IGNORE_DISTANCE_BASE, q >= 1 needs rand % q^2 <= (B's provinces + FOREIGN_MINISTER_BASE_PROVINCE_COUNT)
		// x (A's + the same). Each scores a royal marriage (FUN_1404f0920) and an improve relation (FUN_140574c50); the
		// alliance (FUN_1405132b0) only for a non-ally on rand % 5 == 0 or in the first six months (allies are kept or
		// cancelled above).
		const preview_clock_profile _p("ai_alliance_scoring");
		const int ignore_base = std::max(1, int(catalog.defines.get("NAI.FOREIGN_MINISTER_IGNORE_DISTANCE_BASE", 8.0)));
		const int base_count = int(catalog.defines.get("NAI.FOREIGN_MINISTER_BASE_PROVINCE_COUNT", 2.0));
		struct candidate { unsigned b; bool alliance; int alliance_score = 0, marriage = 0, improve = 0; int64_t spy = 0; };
		std::vector<candidate> candidates;
		std::optional<preview_clock_profile> _c(std::in_place, "ai_alliance_scoring: candidates");
		for(unsigned b = 1; b < n; ++b) {
			if(b == a || preview_human(catalog, b, player) || !catalog.countries[b].owned || catalog.countries[b].overlord || !inputs.provinces[b]) continue;
			const uint16_t capital = catalog.countries[b].capital;
			if(!capital || capital >= catalog.province_profiles.size() || !preview_knows_province(catalog, a, capital)) continue;
			if(!first_months && dice() % 4 != 0) continue;
			if(const int q = preview_border_distance(catalog, cache.borders[b], cache.borders[a], map_size) / ignore_base; q >= 1) {
				const int64_t roll = int64_t(dice() >> 1) % (int64_t(q) * q);
				if(roll > int64_t(inputs.provinces[b] + base_count) * (inputs.provinces[a] + base_count)) continue;
			}
			const bool allied = std::ranges::find(ca.allies, b) != ca.allies.end();
			candidates.push_back({b, !allied && (first_months || dice() % 5 == 0)});
		}
		_c.reset();
		std::optional<preview_clock_profile> _f(std::in_place, "ai_alliance_scoring: fabricate and rivals");
		// The fabricate claim scores feed both the claim and the spy network scores (FUN_140586450).
		const bool may_send = preview_free_diplomats(catalog, a, player) >= 1;
		std::vector<std::pair<uint16_t, int>> fab_scores;
		if(may_send || !candidates.empty()) fab_scores = preview_ai_fabricate_scores(catalog, a);
		const auto fab_best = preview_ai_fabricate_best_by_owner(catalog, fab_scores);
		std::vector<unsigned> bordering_rivals;
		for(auto const& [r, day] : ca.rivals)
			if(r < n && catalog.countries[r].owned && preview_border_distance(catalog, cache.borders[a], cache.borders[r], map_size, true) == 0) bordering_rivals.push_back(r);
		_f.reset();
		{
			const preview_clock_profile _q("ai_alliance_scoring: offers");
			const auto score = [&](candidate& c) {
				c.spy = preview_ai_spy_score(catalog, a, c.b, fab_best, std::ranges::find(bordering_rivals, c.b) != bordering_rivals.end());
				if(c.alliance) c.alliance_score = preview_ai_alliance_offer(catalog, x, a, c.b);
				if(std::ranges::find(ca.royal_marriages, c.b) == ca.royal_marriages.end()) c.marriage = preview_ai_marriage_score(catalog, x, a, c.b);
				if(std::ranges::find(ca.improving, c.b) == ca.improving.end()) c.improve = preview_ai_improve_score(catalog, x, a, c.b);
			};
			static const bool serial = std::getenv("MERCATOR_SERIAL_AI") != nullptr;
			if(serial || preview_trigger_profile_on || preview_undecided_keys) for(auto& c : candidates) score(c);
			else std::for_each(std::execution::par, candidates.begin(), candidates.end(), score);
		}
		// FUN_14012a7f0: a record is made at DIPLOMATIC_ACTION_PROPOSE_SCORE or more, updated afterwards, dropped when negative.
		const auto record = [&](std::vector<std::pair<unsigned, int>>& wishes, unsigned b, int s) {
			auto found = std::ranges::find_if(wishes, [&](auto const& w) { return w.first == b; });
			if(found != wishes.end()) {
				if(s < 0) wishes.erase(found);
				else found->second = s;
			} else if(s >= propose) wishes.emplace_back(b, s);
		};
		for(auto const& c : candidates) {
			if(c.alliance) record(ca.ai_alliance_wishes, c.b, c.alliance_score);
			record(ca.ai_marriage_wishes, c.b, c.marriage);
			record(ca.ai_improve_wishes, c.b, c.improve);
			record(ca.ai_spy_wishes, c.b, int(c.spy / 1000));
		}
		const auto cooling = [&](unsigned b) {
			const auto cool = std::ranges::find_if(ca.diplomat_cooldowns, [&](auto const& c) { return c.first == b; });
			return cool != ca.diplomat_cooldowns.end() && cool->second >= int(catalog.today);
		};
		// The executor's first loop: a spy network whose record has fallen below DIPLOMATIC_ACTION_BREAK_SCORE is given up
		// once the relation's cooldown has passed (the network then decays).
		{
			const int give_up = int(catalog.defines.get("NAI.DIPLOMATIC_ACTION_BREAK_SCORE", 30.0));
			std::erase_if(ca.spying, [&](unsigned t) {
				const auto w = std::ranges::find_if(ca.ai_spy_wishes, [&](auto const& e) { return e.first == t; });
				const bool stop = w != ca.ai_spy_wishes.end() && w->second < give_up && !cooling(t);
				if(stop && debug) std::fprintf(stderr, "ai spy network recalled %s %s score %d size %d\n", ca.tag.c_str(), catalog.countries[t].tag.c_str(), w->second, preview_spy_network(ca, t));
				return stop;
			});
		}
		// The executor sends every record that may go (FUN_14012b860), but the poster (FUN_140129b60) keeps only the best
		// action of the tick (minister +0xa70), so one action goes out, and only with a diplomat at home. Alliance offers and
		// marriages wait for the relation's cooldown and the slot rule; improving needs the target not already improved.
		// Not modelled: envoy travel.
		// Without a diplomat at home only a claim can go (it needs none: eu4_preview_ai_claims.hpp).
		const bool envoy = preview_free_diplomats(catalog, a, player) >= 1; // after the recalls above
		const auto usable = [&](unsigned b) { return b < n && catalog.countries[b].owned && !catalog.countries[b].overlord; };
		enum class act { none, alliance, marriage, improve, coalition, leave, fabricate, spy };
		act best = act::none;
		unsigned target = 0;
		int best_score = 0;
		// The poster (FUN_140129b60): below DIPLOMATIC_ACTION_PROPOSE_SCORE nothing; then the random term adds
		// rand % (score x DIPLOMATIC_ACTION_RANDOM_FACTOR) (in thousandths: rand % (s x f / 1000 / 1000) x 1000, the defines
		// being stored x 1000, PROPOSE_SCORE as 50000), so the score becomes s + [0, s): "1.0 = half random". The usage
		// factor (1 - uses / (4 x types used))^2 counts only actions with a power cost (FUN_1404ea820 adds 1 to the
		// action's uses and scales every count by 4n / (4n + 1)), which alliances, marriages and improving are not.
		const int64_t random_factor = std::llround(catalog.defines.get("NAI.DIPLOMATIC_ACTION_RANDOM_FACTOR", 1.0) * 1000.0);
		const auto offer = [&](act kind, unsigned b, int score) {
			if(score < propose) return;
			if(const int64_t span = int64_t(score) * random_factor / 1000; span > 0) score += int(int64_t(dice() >> 1) % span);
			if(score > best_score) { best = kind; target = b; best_score = score; }
		};
		for(auto const& [b, score] : ca.ai_alliance_wishes)
			if(envoy && usable(b) && std::ranges::find(ca.allies, b) == ca.allies.end() && !cooling(b) && !held_back(a, b) && !held_back(b, a)) offer(act::alliance, b, score);
		// A comparison run replays the save's marriages (rolled_marriages), so its AI proposes none of its own.
		for(auto const& [b, score] : ca.ai_marriage_wishes)
			if(envoy && catalog.rolled_marriages.empty() && usable(b) && std::ranges::find(ca.royal_marriages, b) == ca.royal_marriages.end() && !cooling(b) && !held_back(a, b) && !held_back(b, a)) offer(act::marriage, b, score);
		for(auto const& [b, score] : ca.ai_improve_wishes)
			if(envoy && usable(b) && std::ranges::find(ca.improving, b) == ca.improving.end()) offer(act::improve, b, score);
		// A claim (eu4_preview_ai_claims.hpp): the best province's score in points times the poster's usage factor
		// (FUN_140129b60), unless the spy network with the owner is full.
		// A spy network (eu4_preview_spy_networks.hpp): no power cost, so no usage factor.
		for(auto const& [b, score] : ca.ai_spy_wishes)
			if(envoy && usable(b) && !preview_spy_building(ca, b) && !cooling(b)) offer(act::spy, b, score);
		// MERCATOR_AI_POSTER_DEBUG: yearly counts of the poster's turns, fabrication candidates (any score, an affordable
		// pick, a pick at the propose score) and each kind of action sent.
		static const bool poster_debug = std::getenv("MERCATOR_AI_POSTER_DEBUG") != nullptr;
		static std::array<std::atomic<long>, 12> tally{};
		const auto fab = preview_ai_fabricate_pick(catalog, a, fab_scores);
		if(fab.province) offer(act::fabricate, fab.province, preview_ai_fabricate_post_score(catalog, a, fab));
		if(poster_debug) {
			++tally[0];
			if(!fab_scores.empty()) ++tally[1];
			if(fab.province) ++tally[2];
			if(fab.province && preview_ai_fabricate_post_score(catalog, a, fab) >= propose) ++tally[3];
		}
		// Coalitions (FUN_14013afb0 for each candidate): joining the preferred target's coalition when allowed scores
		// 1000 (FUN_14058aa00). A member whose own coalition no longer scores (x (1 + DIPLOMATIC_ACTION_RANDOM_FACTOR)
		// below the new target's score, at least 1) leaves it, unless at war with its target.
		if(envoy && !candidates.empty() && ca.coalition_target && ca.coalition_target < n && !preview_at_war_with(catalog, a, ca.coalition_target) &&
				preview_ai_coalition_score(catalog, cx, a, ca.coalition_target) == 0)
			offer(act::leave, ca.coalition_target, 1000);
		for(auto const& c : candidates)
			if(envoy && c.b == ca.preferred_coalition_target && preview_coalition_join_allowed(catalog, a, c.b) && preview_ai_coalition_score(catalog, cx, a, c.b) > 0)
				offer(act::coalition, c.b, 1000);
		if(poster_debug) {
			++tally[4 + std::min(7, int(best))];
			static int printed_year = -1;
			if(int(catalog.today / 365) != printed_year && (printed_year = int(catalog.today / 365), true))
				std::fprintf(stderr, "poster day %d turns %ld fab-scores %ld fab-affordable %ld fab-propose %ld sent none %ld alliance %ld marriage %ld improve %ld coalition %ld leave %ld fabricate %ld spy %ld\n",
					int(catalog.today), tally[0].load(), tally[1].load(), tally[2].load(), tally[3].load(), tally[4].load(), tally[5].load(), tally[6].load(), tally[7].load(),
					tally[8].load(), tally[9].load(), tally[10].load(), tally[11].load());
		}
		if(best == act::coalition) {
			preview_coalition_join(catalog, a, target);
			if(debug) std::fprintf(stderr, "ai coalition %s against %s members %zu day %d\n", ca.tag.c_str(), catalog.countries[target].tag.c_str(), catalog.countries[target].coalition_members.size(), int(catalog.today));
		} else if(best == act::leave) {
			if(debug) {
				const auto [ratio, count] = preview_coalition_strength(catalog, cx, a, target);
				std::fprintf(stderr, "ai coalition left %s against %s day %d preferred %s ae %d ratio %lld count %d\n", ca.tag.c_str(), catalog.countries[target].tag.c_str(),
					int(catalog.today), ca.preferred_coalition_target < catalog.countries.size() ? catalog.countries[ca.preferred_coalition_target].tag.c_str() : "-",
					preview_ae_opinion(catalog, a, target), (long long)ratio, count);
			}
			preview_coalition_leave(catalog, a);
		} else if(best == act::fabricate) {
			preview_ai_fabricate_send(catalog, a, uint16_t(target));
		} else if(best == act::improve) {
			preview_improve_relation_start(catalog, a, target);
			if(debug) std::fprintf(stderr, "ai improve %s %s score %d\n", ca.tag.c_str(), catalog.countries[target].tag.c_str(), best_score);
		} else if(best != act::none) {
			const unsigned b = target;
			const int until = preview_add_months(catalog, int(catalog.today), cooldown_months);
			if(auto cool = std::ranges::find_if(ca.diplomat_cooldowns, [&](auto const& c) { return c.first == b; }); cool != ca.diplomat_cooldowns.end()) cool->second = until;
			else ca.diplomat_cooldowns.emplace_back(b, until);
			if(best == act::spy) {
				preview_spy_start(catalog, a, b);
				if(debug) std::fprintf(stderr, "ai spy network %s %s score %d\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), best_score);
			} else if(best == act::marriage) {
				if(const int accept = preview_ai_marriage_acceptance(catalog, x, b, a); accept > 0) {
					preview_form_royal_marriage(catalog, a, b);
					++used[a];
					++used[b];
					if(debug) std::fprintf(stderr, "ai marriage %s %s score %d accept %d\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), best_score, accept);
				} else if(debug) std::fprintf(stderr, "ai marriage refused %s %s score %d accept %d\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), best_score, accept);
			} else {
				std::string why;
				if(const int accept = preview_ai_alliance_acceptance(catalog, x, b, a, debug ? &why : nullptr); accept <= 0) {
					if(debug) std::fprintf(stderr, "ai alliance refused %s %s score %d accept %d\n", ca.tag.c_str(), catalog.countries[b].tag.c_str(), best_score, accept);
				} else {
					auto& cb = catalog.countries[b];
					ca.allies.push_back(b);
					cb.allies.push_back(a);
					++used[a];
					++used[b];
					++formed;
					if(debug) std::fprintf(stderr, "ai alliance %s %s score %d allies %zu %zu |%s\n", ca.tag.c_str(), cb.tag.c_str(), best_score, ca.allies.size() - 1, cb.allies.size() - 1, why.c_str());
					if(std::FILE* log = preview_war_log())
						std::fprintf(log, "ally %d %s %s %d\n", int((catalog.start_days + catalog.today) / 365), ca.tag.c_str(), cb.tag.c_str(), best_score);
				}
			}
		}
		std::erase_if(ca.diplomat_cooldowns, [&](auto const& c) { return c.second < int(catalog.today); });
	}
	return formed;
}
// A diplomatic action the player sends from the diplomacy view, answered by the target's own AI rules. Returns the
// message the view shows. Envoy actions need a free diplomat and respect the relation's diplomat cooldown
// (DIPLOMAT_COOLDOWN_TIME months), as the AI's do (eu4_preview_ai_alliances.hpp's executor); the envoy's travel is not
// modelled, so the answer comes at once. Simulated: alliance (acceptance FUN_14039d260, preview_ai_alliance_acceptance),
// breaking an alliance, improve relations, royal marriage (preview_ai_marriage_acceptance), breaking one, and a spy
// network. Anything else answers that it is not simulated yet.
inline std::wstring preview_player_diplomatic_action(preview_catalog& catalog, unsigned player, unsigned target, std::string_view key, glm::vec2 map_size) {
	const size_t n = catalog.countries.size();
	if(!player || !target || player == target || player >= n || target >= n || !catalog.countries[target].owned) return L"No country to address.";
	auto& a = catalog.countries[player];
	auto& b = catalog.countries[target];
	const auto& name = b.name;
	const bool allied = std::ranges::find(a.allies, target) != a.allies.end();
	const bool married = std::ranges::find(a.royal_marriages, target) != a.royal_marriages.end();
	const int until = preview_add_months(catalog, int(catalog.today), std::max(0, int(catalog.defines.get("NDiplomacy.DIPLOMAT_COOLDOWN_TIME", 1.0))));
	const auto cooling = [&] {
		const auto cool = std::ranges::find_if(a.diplomat_cooldowns, [&](auto const& c) { return c.first == target; });
		return cool != a.diplomat_cooldowns.end() && cool->second >= int(catalog.today);
	};
	const auto cool_down = [&] {
		if(auto cool = std::ranges::find_if(a.diplomat_cooldowns, [&](auto const& c) { return c.first == target; }); cool != a.diplomat_cooldowns.end()) cool->second = until;
		else a.diplomat_cooldowns.emplace_back(target, until);
	};
	// The acceptance context: the AI's cached lists (never rebuilt here), the day's ownership, navies and relations.
	static const preview_alliance_cache none;
	auto const* held = catalog.ai_lists.find<preview_alliance_cache>();
	auto const& cache = held ? *held : none;
	const bool cached = held && cache.day != INT_MIN && cache.befriend.size() == n && cache.borders.size() == n;
	preview_threat_map fallback_inputs;
	std::vector<std::vector<uint16_t>> fallback_borders;
	std::vector<std::vector<std::pair<unsigned, int>>> fallback_befriend;
	std::vector<std::vector<uint16_t>> owned_today(n);
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] < n) owned_today[catalog.owners[p]].push_back(uint16_t(p));
	if(!cached) {
		fallback_inputs = preview_threat_inputs(catalog);
		std::vector<std::vector<uint16_t>> owned(n);
		for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
			if(catalog.owners[p] && catalog.owners[p] < n && catalog.province_profiles[p].kind == preview_province_kind::land) owned[catalog.owners[p]].push_back(uint16_t(p));
		fallback_borders.assign(n, {});
		for(const unsigned c : {player, target}) { fallback_borders[c] = preview_border_provinces(catalog, owned, c); std::ranges::sort(fallback_borders[c]); }
		fallback_befriend.assign(n, {});
	}
	const std::vector<int64_t> navy = preview_navy_strengths(catalog);
	std::vector<int> used(n, 0);
	for(unsigned c = 1; c < n; ++c) {
		auto const& k = catalog.countries[c];
		used[c] += int(k.allies.size() + k.royal_marriages.size());
		for(const auto g : k.guaranteed_by) if(g < n) ++used[g];
	}
	const preview_alliance_context x{cached ? &cache.inputs : &fallback_inputs, cached ? &cache.borders : &fallback_borders, map_size,
		cached ? &cache.befriend : &fallback_befriend, &owned_today, &navy, &used};
	const bool envoy = preview_free_diplomats(catalog, player, player) >= 1;
	const bool b_subject = b.overlord != 0;
	// The outcome also goes to the player's message log (localisation <TYPE>_LOG; $RECIPIENT$ the target, $WHO$ the player).
	const auto log = [&](char const* type) {
		std::wstring text = preview_localised(catalog, std::string(type) + "_LOG");
		preview_log_message(catalog, player, type, std::move(text), 0, {{L"$RECIPIENT$", name}, {L"$WHO$", a.name}}, target);
	};
	if(key == "ALLIANCETITLE"sv) {
		if(allied) return L"You are already allied with " + name + L".";
		if(b_subject) return name + L" is a subject and cannot ally.";
		if(preview_at_war(catalog, player, target)) return L"You are at war with " + name + L".";
		if(!envoy) return L"No diplomat is free.";
		if(cooling()) return L"A diplomat was sent to " + name + L" too recently.";
		cool_down();
		if(const int accept = preview_ai_alliance_acceptance(catalog, x, target, player); accept <= 0) {
			log("MILALLREJECT");
			return name + L" refuses the alliance (" + std::to_wstring(accept) + L").";
		}
		a.allies.push_back(target);
		b.allies.push_back(player);
		log("MILALLACCEPT");
		return name + L" accepts the alliance.";
	}
	if(key == "BREAKALLIANCETITLE"sv) {
		if(!allied) return L"You are not allied with " + name + L".";
		std::erase(a.allies, target);
		std::erase(b.allies, player);
		log("MILALLWEBAN");
		return L"The alliance with " + name + L" is broken.";
	}
	if(key == "HINT_IMPROVERELATIONS_TITLE"sv) {
		if(std::ranges::find(a.improving, target) != a.improving.end()) return L"A diplomat is already improving relations with " + name + L".";
		if(!envoy) return L"No diplomat is free.";
		preview_improve_relation_start(catalog, player, target);
		log("IMPROVERELATIONS");
		return L"A diplomat goes to improve relations with " + name + L".";
	}
	if(key == "ROYALMARRIAGETITLE"sv) {
		if(married) return L"You already have a royal marriage with " + name + L".";
		if(!envoy) return L"No diplomat is free.";
		if(cooling()) return L"A diplomat was sent to " + name + L" too recently.";
		cool_down();
		if(const int accept = preview_ai_marriage_acceptance(catalog, x, target, player); accept <= 0) {
			log("ROYMARREJECT");
			return name + L" refuses the royal marriage (" + std::to_wstring(accept) + L").";
		}
		preview_form_royal_marriage(catalog, player, target);
		log("ROYMARACCEPT");
		return name + L" accepts the royal marriage.";
	}
	if(key == "BREAKRMTITLE"sv) {
		if(!married) return L"You have no royal marriage with " + name + L".";
		std::erase(a.royal_marriages, target);
		std::erase(b.royal_marriages, player);
		log("ROYMARWEBREAK");
		return L"The royal marriage with " + name + L" is broken.";
	}
	if(key == "BUILDSPYNETWORKTITLE"sv) {
		if(preview_spy_building(a, target)) return L"A spy network is already being built in " + name + L".";
		if(!envoy) return L"No diplomat is free.";
		preview_spy_start(catalog, player, target);
		return L"A diplomat starts building a spy network in " + name + L".";
	}
	return L"This diplomatic action is not simulated yet.";
}
}
}
