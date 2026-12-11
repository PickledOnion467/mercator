#pragma once
// The AI's rivals (eu4.exe; docs/EU4_AI_TRACE.md "Rivals"):
//  - Country::GetRelativeStrength (FUN_1403ae8f0): A's strength over B's, in thousandths, the mean of the manpower
//    strength ratio (+0x96c8, each side + 1.0) and the development ratio (+0xe28 + 1000 each side); A's allies count at
//    half (FUN_1403ae740 with 0.5 and 500) when asked.
//  - Rival validity (FUN_1403d1c30 / FUN_1403d1e00 / FUN_1403d2080 / FUN_1403d2220).
//  - Rival candidates (the rest of RebuildEnemyList FUN_14018b370, posted by FUN_14017eb30 into the strategy's list, the
//    save's ai `rival = { id value }`).
//  - The first rivals (FUN_1402eda50, once per country: the save's initialized_rivals) and the diplomat's tick
//    (FUN_14013f5e0 from FUN_14013d4c0: keep, add, replace or drop one rival, scored by FUN_14013f200).
// Defines: NUM_POSSIBLE_RIVALS, CHANGE_RIVAL_YEARS (with modifier 0x117 rival_change_cost), DIPLOMATIC_INTEREST_DISTANCE.
// The subject-type permission FUN_1402f1ae0 is the subject types' can_rival (preview_rival_allowed).
// Not identified, left out: the subject-type flags that count subjects in the strength (+0x121) and development (+0x149);
// leagues (+0x1948); the curia pair and strategy target (+0x360) x 0.66 distance; the +200000 continent term
// (FUN_1403c8bd0 / FUN_1407ac1a0); the relation flags (+0x50 list, +0x45 & 8); the +0x2160 list -200000; the A +0x738
// target x 2; the DLC-gated
// FUN_14040d2b0 and the Emperor-attribute exclusion (FUN_14040a790, taken as false); the +0x1548 list's floor of 100.
#include <cmath>
#include <random>
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_attitude.hpp"
#include "eu4_preview_colonies.hpp"

namespace extension {

// Country +0x96c8 (FUN_14093ca70 without the flag): military tactics without discipline x (max manpower in thousands
// + 2 x the land force limit), at least 1, in 17.15.
inline int64_t preview_ai_manpower_strength(preview_country const& k) {
	const double tactics = k.military.military_tactics / std::max(1e-9, k.military.discipline);
	return std::llround(std::max(1.0, tactics * (k.economy.max_manpower / 1000.0 + 2.0 * k.economy.land_force_limit)) * 32768.0);
}

struct preview_rival_context {
	preview_threat_map const* m = nullptr;                    // provinces (+0x1344), cored ports (+0x1c74)
	std::vector<std::vector<uint16_t>> const* borders = nullptr; // FUN_1402d0b30's province sets
	std::vector<std::vector<uint16_t>> const* owned = nullptr;   // provinces by owner (opinions)
	glm::vec2 map_size{};
	std::vector<int64_t> strength;    // +0x96c8, 17.15
	std::vector<int64_t> development; // +0xe28: autonomy-adjusted development (CalcPotentialDevelopment FUN_140338dd0), x 1000
	std::vector<std::vector<unsigned>> rivaled_by; // +0x2218: the countries that have this one as a rival
};

inline void preview_rival_context_fill(preview_catalog const& catalog, preview_rival_context& x) {
	const size_t n = catalog.countries.size();
	x.strength.assign(n, 0);
	x.development.assign(n, 0);
	x.rivaled_by.assign(n, {});
	for(unsigned c = 1; c < n; ++c) {
		auto const& k = catalog.countries[c];
		if(!k.owned) continue;
		x.strength[c] = preview_ai_manpower_strength(k);
		for(auto const& [r, day] : k.rivals) if(r < n) x.rivaled_by[r].push_back(c);
	}
	// FUN_140338dd0: development x (1000 - autonomy x 10) / 1000 per owned province (the subjects of the +0x149 types are
	// not identified and not added).
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(!o || o >= n) continue;
		auto const& profile = catalog.province_profiles[p];
		const int64_t dev = int64_t(profile.development[0] + profile.development[1] + profile.development[2]) * 1000;
		const int64_t autonomy = int64_t(std::llround(std::clamp(profile.local_autonomy, 0.0, 100.0) * 1000.0)); // 0..100000
		x.development[o] += (1000 - autonomy * 1000 / 100000) * dev / 1000;
	}
}

// FUN_1403ae8f0 with the manpower strength (p8), no navy, and A's allies (+0x19b8) at half when `a_allies` (p9 clear).
inline int preview_ai_relative_strength(preview_catalog const& catalog, preview_rival_context const& x, unsigned a, unsigned b, bool a_allies) {
	int64_t sa = 0x8000 + x.strength[a], sb = 0x8000 + x.strength[b];
	int64_t da = x.development[a] + 1000;
	const int64_t db = x.development[b] + 1000;
	if(a_allies)
		for(const unsigned ally : catalog.countries[a].allies) {
			if(ally == a || ally == b || ally >= x.strength.size()) continue;
			sa += (x.strength[ally] * 0x4000) >> 15;  // DAT_141fd3a98 = 0.5
			da += 500 * x.development[ally] / 1000;
		}
	const float f = float((sa << 15) / sb) * 3.0517578e-5f;
	float fx = f * 1000.0f + 0.5f;
	if(f < 0.0f) fx = std::floor(fx);
	const int64_t mil = int64_t(fx);
	const int64_t dev = da * 1000 / db;
	return int((mil + dev) * 1000 / 2000);
}

// Whether a subject's type lets it have `other` in a relation (the subject types' can_rival / can_fight / can_ally /
// can_marry; FUN_1402f1ae0 for rivals): every country may with any other unless one of them is a subject whose rule
// forbids the other. A subject and its own overlord are always allowed here (the callers decide).
template<typename Rule>
inline bool preview_subject_relation_allowed(preview_catalog const& catalog, unsigned a, unsigned b, Rule rule) {
	const auto side = [&](unsigned s, unsigned other) {
		auto const& cs = catalog.countries[s];
		if(!cs.overlord || other == cs.overlord) return true;
		const auto found = catalog.subject_relations_allowed.find(cs.subject_type);
		if(found == catalog.subject_relations_allowed.end()) return false;
		auto const& r = rule(found->second);
		auto const& co = catalog.countries[other];
		if(!co.overlord) return r.independent;
		const auto listed = [&](std::vector<std::string> const& list) {
			return std::ranges::any_of(list, [&](auto const& t) { return t == "all" || t == co.subject_type; });
		};
		return co.overlord == cs.overlord ? listed(r.same) : listed(r.other);
	};
	return side(a, b) && side(b, a);
}
inline bool preview_rival_allowed(preview_catalog const& catalog, unsigned a, unsigned b) {
	return preview_subject_relation_allowed(catalog, a, b, [](auto const& r) -> auto const& { return r.rival; });
}

inline bool preview_rival_has(std::vector<std::pair<unsigned, int>> const& list, unsigned c) {
	return std::ranges::any_of(list, [&](auto const& e) { return e.first == c; });
}

// FUN_1403d1c30(A, B, allow_back, from_list).
inline bool preview_ai_rival_valid(preview_catalog const& catalog, preview_rival_context const& x, unsigned a, unsigned b, bool allow_back, bool from_list) {
	const size_t n = catalog.countries.size();
	if(!a || !b || a == b || a >= n || b >= n) return false;
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	if(!cb.owned || !ca.owned || x.m->provinces[b] == 0) return false;
	// With from_list: B is one of A's candidates (+0x698) or rivals A (+0x2218).
	if(from_list && !preview_rival_has(ca.ai_rival_candidates, b) && std::ranges::find(x.rivaled_by[a], b) == x.rivaled_by[a].end()) return false;
	// FUN_1403d1e00: an AI does not rival a historical friend (+0x2148) unless the friend rivals it.
	if(a != catalog.player && std::ranges::find(ca.historical_friends, cb.tag) != ca.historical_friends.end() && !preview_rival_has(cb.rivals, a))
		return false;
	if(ca.overlord == b || cb.overlord == a || !preview_rival_allowed(catalog, a, b)) return false;
	// Each knows the other's capital (the +0x5e0 discovery bitmap of the capital province).
	if(!cb.capital || !ca.capital || !preview_knows_province(catalog, a, cb.capital) || !preview_knows_province(catalog, b, ca.capital)) return false;
	// A may rival back a country that rivals it (FUN_140385d00) when that rivalry is valid from B's side.
	if(allow_back && preview_rival_has(cb.rivals, a) && preview_ai_rival_valid(catalog, x, b, a, false, true)) return true;
	// FUN_1403d2080: the relative strength x 1.5^(A's embraced institutions - B's) (+0xc68, FUN_141706370 / FUN_141706490).
	const int d = int(ca.institutions.size()) - int(cb.institutions.size());
	const int64_t factor = std::llround(std::pow(1.5, double(d)) * 1000.0);
	const int64_t power = factor * preview_ai_relative_strength(catalog, x, a, b, false) / 1000;
	// FUN_1403d2220: 330 - 3000 for a neighbour (FUN_140129340, the +0x1b10 bitset), 400 - 2500 for capitals on the same
	// continent (+0x14b0 -> +0x560), else 500 - 2000.
	int lo = 500, hi = 2000;
	if(preview_border_distance(catalog, (*x.borders)[a], (*x.borders)[b], x.map_size, true) == 0) { lo = 330; hi = 3000; }
	else if(catalog.province_profiles[ca.capital].continent && catalog.province_profiles[ca.capital].continent == catalog.province_profiles[cb.capital].continent) { lo = 400; hi = 2500; }
	return power >= lo && power <= hi;
}

inline int preview_ai_rival_opinion(preview_catalog const& catalog, preview_rival_context const& x, unsigned a, unsigned b) {
	if(const auto range = preview_opinion_range(catalog, a, b, x.owned)) return int((range->first + range->second) / 2.0);
	return 0;
}

// Country +0x1fc8 in the candidate distance, read as the number of cities (num_of_cities). The triggers num_of_revolts
// and revolt_percentage read it (docs/EU4_DECOMPILED_RULES.md), and revolt_percentage needs the city count as its
// divisor; the earlier reading as the revolt count gives every country the same x 3 stretch at the start. Against the
// England1444_11_13 save's candidate values, the city count matches 914 within 10% (668 as revolts) and in every size
// class (inferred, not traced to the field's writer).
inline int preview_ai_rival_size_field(preview_rival_context const& x, unsigned a) { return x.m->provinces[a]; }

// RebuildEnemyList's rival candidate value of B for A in thousandths, or a negative value when B is no candidate; `why`
// (diagnosis) gets the rule that dropped B.
inline int64_t preview_ai_rival_candidate_value(preview_catalog const& catalog, preview_rival_context const& x, unsigned a, unsigned b,
		std::string* why = nullptr) {
	const auto drop = [&](std::string const& reason) { if(why) *why = reason; return int64_t(-1); };
	auto const& ca = catalog.countries[a];
	auto const& cb = catalog.countries[b];
	if(b == a || !cb.owned || x.m->provinces[b] == 0) return drop("gone");
	if(!cb.capital || !preview_knows_province(catalog, a, cb.capital)) return drop("unknown");
	if(!preview_ai_rival_valid(catalog, x, a, b, true, false)) {
		if(why) {
			const int d = int(ca.institutions.size()) - int(cb.institutions.size());
			*why = "invalid rs " + std::to_string(preview_ai_relative_strength(catalog, x, a, b, false)) + " inst " + std::to_string(d) +
				" touch " + std::to_string(preview_border_distance(catalog, (*x.borders)[a], (*x.borders)[b], x.map_size, true) == 0);
		}
		return -1;
	}
	const int64_t reach = int64_t(std::llround(catalog.defines.get("NAI.DIPLOMATIC_INTEREST_DISTANCE", 150.0) * 1000.0));
	// vBorderDist: the border distance x 1000, stretched by (1 + (10 - s) / 5) below s = 10, shrunk by (1 - (s - 20)
	// x 0.02) above 20 for s = min(50, +0x1fc8); halved when both have cored ports.
	int64_t d = int64_t(preview_border_distance(catalog, (*x.borders)[a], (*x.borders)[b], x.map_size)) * 1000;
	const int s = std::min(50, preview_ai_rival_size_field(x, a));
	if(s < 10) d = d * ((10 - s) * 1000 * 1000 / 5000 + 1000) / 1000;
	else if(s > 20) d = d * (1000 - (int64_t(s) * 1000 - 20000) * 20 / 1000) / 1000;
	if(x.m->ports[a] > 0 && x.m->ports[b] > 0) d = d * 1000 / 2000;
	if(d > reach) return drop("far " + std::to_string(d / 1000));
	// vRivalScore: (DIPLOMATIC_INTEREST_DISTANCE - d) x 1.33, - opinion x 250, + 400000 for a historical rival (+0x2178).
	int64_t v = (reach - d) * 1330 / 1000;
	if(v <= 0) return drop("edge");
	v += int64_t(preview_ai_rival_opinion(catalog, x, a, b)) * -1000 * 250 / 1000;
	if(std::ranges::find(ca.historical_rivals, cb.tag) != ca.historical_rivals.end()) v += 400000;
	// Scaled by the relative strength with A's allies, k = clamp(330, 3000): x k below 1000, / k above.
	const int rs = preview_ai_relative_strength(catalog, x, a, b, true);
	const int64_t k = std::max<int64_t>(330, std::min(3000, rs));
	v = rs < 1000 ? k * v / 1000 : v * 1000 / k;
	// A rival already: x 1.25 for an AI (x 1.75 for a human).
	if(preview_rival_has(ca.rivals, b)) v = v * (a == catalog.player ? 1750 : 1250) / 1000;
	if(v < 50000) return drop("low " + std::to_string(v) + " d " + std::to_string(d / 1000) + " rs " + std::to_string(rs));
	if(why) *why = "ok";
	return v;
}

// RebuildEnemyList's rival candidates for A: (B, value) where the value is (v + 500) / 1000 for v >= 50000.
inline std::vector<std::pair<unsigned, int>> preview_ai_rival_candidates(preview_catalog const& catalog, preview_rival_context const& x, unsigned a) {
	std::vector<std::pair<unsigned, int>> out;
	const size_t n = catalog.countries.size();
	auto const& ca = catalog.countries[a];
	if(!ca.owned || x.m->provinces[a] == 0) return out;
	for(unsigned b = 1; b < n; ++b)
		if(const int64_t v = preview_ai_rival_candidate_value(catalog, x, a, b); v >= 50000) out.emplace_back(b, int((v + 500) / 1000));
	// CalcObjectives (FUN_140184360) rescales the list with FUN_14017fc00 after the rebuild, as the threat list: a top above
	// 400 becomes 400 and every other value v round(v x 1e6 / k) / 1000 (truncated), k = top x 1e6 / 400000.
	if(!out.empty()) {
		const auto top = std::ranges::max_element(out, {}, &std::pair<unsigned, int>::second);
		if(const int64_t top_value = top->second; top_value > 400) {
			const int64_t k = top_value * 1000000 / 400000;
			for(auto& e : out) {
				if(&e == &*top) { e.second = 400; continue; }
				e.second = int((int64_t(e.second) * 1000000 / k + 500) / 1000);
			}
		}
	}
	return out;
}

// FUN_14013f200: how much A wants T as a rival; -1 when it may not.
inline int preview_ai_rival_score(preview_catalog const& catalog, preview_rival_context const& x, unsigned a, unsigned t) {
	const size_t n = catalog.countries.size();
	if(!t || t >= n || !catalog.countries[t].owned || x.m->provinces[t] == 0) return -1;
	auto const& ca = catalog.countries[a];
	auto const& ct = catalog.countries[t];
	if(ca.overlord == t || ct.overlord == a) return -1;
	if(!preview_ai_rival_valid(catalog, x, a, t, true, false)) return -1;
	int v = 0;
	for(auto const& [b, value] : ca.ai_rival_candidates) if(b == t) { v = value; break; }
	// Trust (relation +0x1e) below 80: v + (50 - trust) x 2, else 0.
	const int trust = int(preview_start_trust(catalog, a, t));
	int s = trust < 80 ? v + (50 - trust) * 2 : 0;
	const int opinion = preview_ai_rival_opinion(catalog, x, a, t);
	// x 1.5 (DAT_141dc1718) when T rivals A or A's opinion of T is below -50; / 1.5 above 49 and again above 99.
	if(std::ranges::find(x.rivaled_by[a], t) != x.rivaled_by[a].end() || opinion < -50) s = int(double(s) * 1.5);
	if(opinion > 49) s = int(double(s) / 1.5);
	if(opinion > 99) s = int(double(s) / 1.5);
	// Halved for an ally (FUN_140a68d50 on the relation; 0 instead with the A +0x2458 flag, not identified).
	if(std::ranges::find(ca.allies, t) != ca.allies.end()) s /= 2;
	// FUN_1403c8bd0 taken as equal for both: T rivalled by 3 or more: / that number, then x 2.
	if(const int rivals_of_t = int(x.rivaled_by[t].size()); rivals_of_t >= 3) s = s / rivals_of_t * 2;
	return s < 1 ? -1 : s;
}

// The number of rivals an AI keeps: half its candidates, at least 1 when it has a candidate or is rivalled, at most
// NUM_POSSIBLE_RIVALS.
inline int preview_ai_rival_slots(preview_catalog const& catalog, preview_rival_context const& x, unsigned a) {
	auto const& ca = catalog.countries[a];
	int slots = int(ca.ai_rival_candidates.size()) / 2;
	if(slots < 1 && (!ca.ai_rival_candidates.empty() || !x.rivaled_by[a].empty())) slots = 1;
	return std::min(slots, catalog.defines.get_int("NDiplomacy.NUM_POSSIBLE_RIVALS", 3));
}

inline int preview_rival_roll(std::mt19937& dice) { return int(dice() >> 1); }

inline void preview_ai_rival_add(preview_catalog& catalog, preview_rival_context& x, unsigned a, unsigned b) {
	catalog.countries[a].rivals.emplace_back(b, int(catalog.today));
	x.rivaled_by[b].push_back(a);
}
inline void preview_ai_rival_remove(preview_catalog& catalog, preview_rival_context& x, unsigned a, unsigned b) {
	std::erase_if(catalog.countries[a].rivals, [&](auto const& e) { return e.first == b; });
	std::erase(x.rivaled_by[b], a);
}

// FUN_1402eda50: an AI's first rivals, once (initialized_rivals). The trust drop of 10 (relation +0x1e) is the rival cap
// of 40 in preview_start_trust.
inline void preview_ai_rivals_initial(preview_catalog& catalog, preview_rival_context& x, unsigned a, std::mt19937& dice) {
	auto& ca = catalog.countries[a];
	ca.rivals_initialized = true;
	if(a == catalog.player) return;
	const int slots = preview_ai_rival_slots(catalog, x, a);
	int picked = 0;
	for(int attempt = 0; attempt < slots && picked < slots; ++attempt) {
		unsigned best = 0;
		int best_roll = -1;
		for(auto const& [b, value] : ca.ai_rival_candidates) {
			int v = value;
			// n: the countries rivalling B, and B's human rivals.
			int count = int(x.rivaled_by[b].size());
			for(auto const& [r, day] : catalog.countries[b].rivals) if(r == catalog.player) ++count;
			if(std::ranges::find(x.rivaled_by[a], b) != x.rivaled_by[a].end()) v *= 3;
			if(b == catalog.player && count < 3) v *= 2;
			if(std::ranges::find(ca.allies, b) != ca.allies.end()) v /= 10; // an ally (FUN_140a68d50)
			if(count >= 5) v /= 10;
			else if(count == 4) v /= 5;
			else if(count == 3) v /= 2;
			else if(count < 2) v *= 2;
			if(v <= 0) continue;
			const int roll = preview_rival_roll(dice) % (v * 5) + v;
			if(roll > best_roll && !preview_rival_has(ca.rivals, b)) { best = b; best_roll = roll; }
		}
		if(best && !preview_rival_has(ca.rivals, best)) { preview_ai_rival_add(catalog, x, a, best); ++picked; }
	}
}

// FUN_1403d2970: a rival can be dropped CHANGE_RIVAL_YEARS x (1 + rival_change_cost) whole years after it was chosen.
inline bool preview_ai_rival_removable(preview_catalog const& catalog, unsigned a, int since) {
	const double years = catalog.defines.get("NDiplomacy.CHANGE_RIVAL_YEARS", 5.0);
	const int64_t m = std::llround(preview_country_modifier(catalog.countries[a], "rival_change_cost") * 1000.0);
	const int64_t whole = (m + 1000) * int64_t(std::llround(years * 1000.0)) / 1000 / 1000;
	return int(catalog.today) >= since + int(whole * 365);
}

// FUN_14013f5e0, on the diplomat's tick: drop the weakest rival, add the best candidate, or swap them.
inline void preview_ai_rival_tick(preview_catalog& catalog, preview_rival_context& x, unsigned a, std::mt19937& dice) {
	auto& ca = catalog.countries[a];
	if(a == catalog.player) return;
	const int slots = preview_ai_rival_slots(catalog, x, a);
	if(slots < 1) return;
	unsigned worst = 0;
	int worst_score = -1, worst_roll = -1;
	if(slots <= int(ca.rivals.size())) {
		for(auto const& [r, since] : ca.rivals) {
			if(r >= catalog.countries.size() || !preview_ai_rival_removable(catalog, a, since)) continue;
			const int s = preview_ai_rival_score(catalog, x, a, r);
			if(worst && worst_score <= s) continue;
			worst_roll = s < 1 ? s : s + preview_rival_roll(dice) % s;
			worst = r;
			worst_score = s;
		}
	}
	unsigned best = 0;
	int best_score = -1, best_roll = -1;
	const auto consider = [&](unsigned b) {
		if(!b || b >= catalog.countries.size() || !catalog.countries[b].owned) return;
		const uint16_t capital = catalog.countries[b].capital;
		if(!capital || !preview_knows_province(catalog, a, capital)) return;
		if(preview_rival_has(ca.rivals, b)) return;
		const int s = preview_ai_rival_score(catalog, x, a, b);
		if(s < 1) return;
		const int roll = s + (preview_rival_roll(dice) % s) * 2;
		if(roll <= best_roll) return;
		best = b;
		best_score = s;
		best_roll = roll;
	};
	for(auto const& [b, value] : ca.ai_rival_candidates) consider(b);
	if(int(ca.ai_rival_candidates.size()) < slots) {
		const auto rivaled_by = x.rivaled_by[a];
		for(const unsigned b : rivaled_by) consider(b);
	}
	if(!best) {
		if(worst && worst_score <= 0) preview_ai_rival_remove(catalog, x, a, worst);
		return;
	}
	if(!worst) {
		if(int(ca.rivals.size()) < slots) preview_ai_rival_add(catalog, x, a, best);
		return;
	}
	// Replace only for a newcomer worth more than 4 x the weakest rival (1 x with the +0x288e flag, not identified).
	if(4 * worst_score < best_score && worst_roll < best_roll) {
		preview_ai_rival_remove(catalog, x, a, worst);
		preview_ai_rival_add(catalog, x, a, best);
	}
}

} // namespace extension
