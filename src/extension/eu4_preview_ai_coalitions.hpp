#pragma once
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

// Coalitions as eu4.exe forms them (docs/EU4_AI_TRACE.md "Coalitions").
// - Membership (FUN_140373880 join, FUN_1402c6300 leave): a member's +0x18f8 names the target; the target keeps its
//   members in joining order (+0x1910, count +0x1920), the first leading (leads_coalition, FUN_140cbf020). Leaving a
//   coalition that keeps one member makes that member leave too.
// - The AI's preferred target (FUN_1403e3940, the save's preferred_coalition_target / _score), the join score
//   (FUN_14058aa00), the join and leave rules (FUN_14058a1d0) and the strength test (FUN_1403b0220) are below; the
//   diplomatic pass (eu4_preview_ai_alliances.hpp) sends the action (token 0x2de0 form_coalition, FUN_14013afb0).
// Not modelled: the attitude flags +0x38 / +0x60 that skip a candidate in the pick, the relation list +0x2248 and
// +0x80 exclusions of the outraged score, the x 10000000 case of the outraged score (FUN_1403b9120), coalition_date
// (+0x1940, the join date + 2 years; its reader is not traced) and COALITION_YEARS.
namespace extension {
// a's aggressive expansion opinion of b (the aggressive_expansion opinion modifier, FUN_140383db0 with the static
// modifier at DAT_14233ff08 + 400), whole points towards zero as the exe's short.
inline int preview_ae_opinion(preview_catalog const& catalog, unsigned a, unsigned b) {
	double ae = 0;
	for(auto const& o : catalog.countries[a].opinions) if(o.target == b && o.modifier == "aggressive_expansion") ae += o.value;
	return int(ae);
}
inline int preview_opinion_points(preview_catalog const& catalog, unsigned a, unsigned b, std::vector<std::vector<uint16_t>> const* owned) {
	if(const auto range = preview_opinion_range(catalog, a, b, owned)) return int((range->first + range->second) / 2.0);
	return 0;
}
// FUN_1402f1590 (inferred: an overlord-subject tie, either country the other's overlord).
inline bool preview_subject_tie(preview_catalog const& catalog, unsigned a, unsigned b) {
	return catalog.countries[a].overlord == b || catalog.countries[b].overlord == a;
}
inline void preview_coalition_leave(preview_catalog& catalog, unsigned c) {
	while(c && c < catalog.countries.size()) {
		const unsigned t = catalog.countries[c].coalition_target;
		if(!t) return;
		catalog.countries[c].coalition_target = 0;
		if(t >= catalog.countries.size()) return;
		auto& members = catalog.countries[t].coalition_members;
		std::erase(members, c);
		if(members.size() != 1) return;
		c = members.front();
	}
}
inline void preview_coalition_join(preview_catalog& catalog, unsigned c, unsigned t) {
	auto& k = catalog.countries[c];
	if(k.coalition_target && k.coalition_target < catalog.countries.size()) std::erase(catalog.countries[k.coalition_target].coalition_members, c);
	k.coalition_target = t;
	auto& members = catalog.countries[t].coalition_members;
	if(std::ranges::find(members, c) == members.end()) members.push_back(c);
}
// Countries gone: their coalitions and memberships end.
inline void preview_coalitions_tidy(preview_catalog& catalog) {
	for(unsigned c = 1; c < catalog.countries.size(); ++c) {
		auto& k = catalog.countries[c];
		if(k.owned) continue;
		if(k.coalition_target) preview_coalition_leave(catalog, c);
		for(const auto m : std::vector<unsigned>(k.coalition_members)) if(m < catalog.countries.size()) catalog.countries[m].coalition_target = 0;
		k.coalition_members.clear();
		k.preferred_coalition_target = 0;
	}
}
// The outraged attitude's score (vtable 141c3b928, FUN_1400e6c00): a's aggressive expansion opinion of b at most
// AE_COALITION_THRESHOLD and its opinion of b below 0; towards its current coalition target, AE below 0 and opinion
// below 50. Not between overlord and subject.
inline bool preview_ai_outraged(preview_catalog const& catalog, unsigned a, unsigned b, std::vector<std::vector<uint16_t>> const* owned) {
	if(preview_subject_tie(catalog, a, b)) return false;
	const bool current = catalog.countries[a].coalition_target == b;
	const int ae = preview_ae_opinion(catalog, a, b);
	if(current ? ae >= 0 : ae > int(catalog.defines.get("NDiplomacy.AE_COALITION_THRESHOLD", -50.0))) return false;
	return preview_opinion_points(catalog, a, b, owned) < (current ? 50 : 0);
}
struct preview_coalition_context {
	preview_threat_map const* m = nullptr;
	std::vector<std::vector<uint16_t>> const* borders = nullptr;
	std::vector<std::vector<uint16_t>> const* owned = nullptr;
	glm::vec2 map_size{};
	std::vector<std::vector<preview_threat_entry>> const* threats = nullptr; // each country's threat list (the +0x4c0 map)
	std::vector<int> home_ports;                                             // +0x1c70: ports on the capital's continent
};
inline void preview_coalition_context_fill(preview_catalog const& catalog, preview_coalition_context& x) {
	x.home_ports.assign(catalog.countries.size(), 0);
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(!o || o >= catalog.countries.size() || !catalog.province_profiles[p].coastal) continue;
		const uint16_t cap = catalog.countries[o].capital;
		if(cap && cap < catalog.province_profiles.size() && catalog.province_profiles[p].continent == catalog.province_profiles[cap].continent) ++x.home_ports[o];
	}
}
// The AI's preferred coalition target (FUN_1403e3940), in thousandths. A candidate is a country a is outraged at (the
// attitude's +0x50 flag), or one whose opinion is at most -100 (0 for the current target) with an aggressive
// expansion opinion below AE_COALITION_THRESHOLD (-10 for the current target); not an overlord or subject either way.
// Score: 200 (100 when they do not border and either has no port on its capital's continent) - (opinion + 100) x
// DIPLOMATIC_ACTION_COALITION_RELATIONS_FACTOR + b's threat score x _THREAT_FACTOR, at least
// DIPLOMATIC_ACTION_PROPOSE_SCORE; + max(0, _DISTANCE_FACTOR - border distance); + min(a's cities x _SIZE_FACTOR,
// _SIZE_FACTOR_MAX); x 1.5 for the target already preferred. The best is kept.
inline void preview_ai_coalition_pick(preview_catalog& catalog, preview_coalition_context const& x, unsigned a) {
	auto& ca = catalog.countries[a];
	const auto per_mille = [&](char const* key, double fallback) { return int64_t(std::llround(catalog.defines.get(key, fallback) * 1000.0)); };
	const int64_t relations = per_mille("NAI.DIPLOMATIC_ACTION_COALITION_RELATIONS_FACTOR", 0.5), threat_factor = per_mille("NAI.DIPLOMATIC_ACTION_COALITION_THREAT_FACTOR", 0.5);
	const int64_t distance_factor = per_mille("NAI.DIPLOMATIC_ACTION_COALITION_DISTANCE_FACTOR", 100.0), size_factor = per_mille("NAI.DIPLOMATIC_ACTION_COALITION_SIZE_FACTOR", 1.0);
	const int64_t size_max = per_mille("NAI.DIPLOMATIC_ACTION_COALITION_SIZE_FACTOR_MAX", 50.0), propose = per_mille("NAI.DIPLOMATIC_ACTION_PROPOSE_SCORE", 50.0);
	const int threshold = int(catalog.defines.get("NDiplomacy.AE_COALITION_THRESHOLD", -50.0));
	const unsigned before = ca.preferred_coalition_target;
	unsigned best = 0;
	int64_t best_score = 0;
	if(x.m && a < x.m->provinces.size() && x.m->provinces[a])
		for(unsigned b = 1; b < catalog.countries.size(); ++b) {
			auto const& cb = catalog.countries[b];
			if(b == a || !cb.owned || b >= x.m->provinces.size() || !x.m->provinces[b]) continue;
			const int opinion = preview_opinion_points(catalog, a, b, x.owned);
			bool candidate = preview_ai_outraged(catalog, a, b, x.owned);
			if(!candidate) {
				const bool current = ca.coalition_target == b;
				const int ae = preview_ae_opinion(catalog, a, b);
				candidate = opinion <= (current ? 0 : -100) && ae != 0 && ae < (current ? -10 : threshold);
			}
			if(!candidate || preview_subject_tie(catalog, a, b)) continue;
			int64_t base = 200000;
			const int distance = x.borders ? preview_border_distance(catalog, (*x.borders)[b], (*x.borders)[a], x.map_size) : 0;
			if(distance != 0 && (x.home_ports[a] < 1 || x.home_ports[b] < 1)) base = 100000;
			int threat = 0;
			if(x.threats) for(auto const& e : (*x.threats)[a]) if(e.b == b) { threat = e.value; break; }
			int64_t s = base - (int64_t(opinion) * 1000 + 100000) * relations / 1000 + int64_t(threat) * 1000 * threat_factor / 1000;
			s = std::max(s, propose);
			s += std::max<int64_t>(0, distance_factor - int64_t(distance) * 1000);
			s += std::min<int64_t>(int64_t(x.m->provinces[a]) * 1000 * size_factor / 1000, size_max);
			if(b == before) s = s * 1500 / 1000;
			if(s > best_score) { best = b; best_score = s; }
		}
	ca.preferred_coalition_target = best;
	ca.preferred_coalition_score = int(best_score);
}
// FUN_1403b0220: the would-be coalition's strength against b's, in thousandths, and the countries counted with a.
// a's side: a's land strength (+0x96c0) + 1.0 and its subjects that join wars, b's coalition members and the countries
// preferring a coalition against b (each counted, a member at truce with b left out) with their subjects, and b's
// enemies at war; b's side: b's strength + 1.0, its subjects, a's enemies at war, and b's allies at half strength
// (DAT_141fd3a98 0.5). The lists +0x1b88 (enemies at war) and +0x19b8 (allies) are inferred.
inline std::pair<int64_t, int> preview_coalition_strength(preview_catalog const& catalog, preview_coalition_context const& x, unsigned a, unsigned b) {
	const size_t n = catalog.countries.size();
	std::vector<char> seen(n, 0);
	seen[a] = seen[b] = 1;
	const auto strength = [&](unsigned c) { return c < x.m->strength.size() ? x.m->strength[c] : int64_t(0); };
	int64_t ours = strength(a) + 32768, theirs = strength(b) + 32768;
	int count = 0;
	const auto subjects = [&](unsigned leader, int64_t& side) {
		for(unsigned s = 1; s < n; ++s) {
			auto const& k = catalog.countries[s];
			if(k.overlord != leader || !k.owned || seen[s]) continue;
			const auto joins = catalog.subject_joins_overlord_wars.find(k.subject_type);
			if(joins == catalog.subject_joins_overlord_wars.end() || !joins->second) continue;
			seen[s] = 1;
			side += strength(s);
		}
	};
	subjects(b, theirs);
	subjects(a, ours);
	const auto enemies = [&](unsigned c, int64_t& side) {
		for(auto const& w : catalog.wars) {
			const bool att = std::ranges::find(w.attackers, c) != w.attackers.end(), def = std::ranges::find(w.defenders, c) != w.defenders.end();
			if(!att && !def) continue;
			for(const auto e : att ? w.defenders : w.attackers) if(e < n && !seen[e]) { seen[e] = 1; side += strength(e); }
		}
	};
	enemies(a, theirs);
	enemies(b, ours);
	const auto truce = [&](unsigned p) {
		return std::ranges::any_of(catalog.truces, [&](auto const& t) {
			return ((t.first == p && t.second == b) || (t.first == b && t.second == p)) && t.until > catalog.today; });
	};
	const auto add = [&](unsigned p) {
		if(p >= n || seen[p] || !catalog.countries[p].owned || truce(p)) return;
		seen[p] = 1;
		ours += strength(p);
		++count;
		subjects(p, ours);
	};
	for(unsigned p = 1; p < n; ++p) if(catalog.countries[p].preferred_coalition_target == b) add(p);
	for(const auto p : catalog.countries[b].coalition_members) add(p);
	for(const auto p : catalog.countries[b].allies) if(p < n && !seen[p] && catalog.countries[p].owned) { seen[p] = 1; theirs += strength(p) * 16384 / 32768; }
	return {theirs > 0 ? ours * 1000 / theirs : 0, count};
}
// The join score (FUN_14058aa00), in points: 1000 (1,000,000 thousandths) when b is a's preferred target, a is not at
// war (+0x289b) unless b is its current coalition target, a's
// aggressive expansion opinion of b is at most half of AE_COALITION_THRESHOLD, and the would-be coalition is above
// 0.749 of b's strength with more than 2 others counted; else 0.
inline int preview_ai_coalition_score(preview_catalog const& catalog, preview_coalition_context const& x, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	if(ca.preferred_coalition_target != b) return 0;
	// At war (country +0x289b), only the coalition it is already in scores.
	if(ca.coalition_target != b && std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, a) != w.attackers.end() || std::ranges::find(w.defenders, a) != w.defenders.end(); }))
		return 0;
	if(int64_t(preview_ae_opinion(catalog, a, b)) * 1000 > int64_t(catalog.defines.get("NDiplomacy.AE_COALITION_THRESHOLD", -50.0) * 1000.0) * 500 / 1000) return 0;
	const auto [ratio, count] = preview_coalition_strength(catalog, x, a, b);
	return ratio > 749 && count > 2 ? 1000 : 0;
}
// The join rule (FUN_14058a1d0 with +0x38 set): both have provinces, no overlord-subject tie either way, not allied,
// a not in a coalition that has members, not at war with b, no truce with b.
inline bool preview_coalition_join_allowed(preview_catalog const& catalog, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	if(preview_subject_tie(catalog, a, b) || std::ranges::find(ca.allies, b) != ca.allies.end()) return false;
	if(ca.coalition_target && ca.coalition_target < catalog.countries.size() && !catalog.countries[ca.coalition_target].coalition_members.empty()) return false;
	if(preview_at_war_with(catalog, a, b)) return false;
	return !std::ranges::any_of(catalog.truces, [&](auto const& t) {
		return ((t.first == a && t.second == b) || (t.first == b && t.second == a)) && t.until > catalog.today; });
}
}
