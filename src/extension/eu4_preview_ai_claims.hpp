#pragma once
// The AI fabricates claims (eu4.exe's fabricate-claim diplomatic action, vtable 141c7dfe0; docs/EU4_AI_TRACE.md
// "Fabricating claims").
//
// The AI's score for a province (FUN_140576a40, vtable +0xc0), in thousandths:
//  - 0 when the actor already claims it (province +0x4c0) or holds a core (FUN_140098840), when the owner is the actor's
//    overlord (+0x18f0) or an ally (FUN_140a68d50 on the relation);
//  - v = the province's value in the actor's conquest list (+0x470, the save's conquer_prov: here ai_wanted + ai_scored);
//    0 below PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD (1, read by the whole-number define loader FUN_1414a7650);
//  - (DIPLOMATIC_ACTION_FABRICATE_CLAIM_BASE_FACTOR 25 + v x _STRATEGY_FACTOR 0.5), x _OTHER_CB_FACTOR (0) when the
//    actor already has another casus belli usable there (FUN_140d9c8d0; Mercator: any casus belli on the owner),
//    x _NOT_ADJACENT_FACTOR (0.5) when the province does not border the actor (FUN_140a1def0), x _HRE_EMPEROR_FACTOR
//    (0.5) for an HRE province when the actor is emperor, else x _HRE_FACTOR (0.75) when both are in the HRE.
//  - the attitude (FUN_140a67200): an independent actor's attitude towards the owner must have predicate +0x18 (rival,
//    hostile, outraged or domineering: preview_ai_plus18_attitude), else 0; a domineering attitude (+0x28 and +0x18)
//    gives 0 when the actor already claims one of the owner's provinces (province +0x4c0), else sets v to 400 (so its
//    provinces are candidates even off the conquest list);
//  - x (100 + the antagonism towards the owner (the +0x4e8 map, ai_antagonism)) / 100.
// Not ported: DIPLOMATIC_ACTION_PERSONALITY_MULT for the personality test at +0x3d8,
// the divisor FUN_140aefd80 and the +0x13a0 count above 5, the difficulty multipliers for a human target, and the
// subject's path (VASSAL_FABRICATE_CLAIMS with the overlord's provinces: subjects do not fabricate here).
//
// The cost (FUN_140577350, vtable +0x110): FABRICATE_CLAIM_COST (20) x (1 + modifier 0xa2 fabricate_claims_cost,
// + 0.5 when both countries are in the HRE, + FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM (0.25) x the actor's claims on the
// target's provinces), at least 0.1 x, rounded to whole points, at most 90 diplomatic power. Validity (FUN_140576250):
// not at war with the target, not natives (primitives: NATIVES_CANT_FABRICATE), not the target's subject.
// On arrival (FUN_140575490, vtable +0x40) the cost is paid and FUN_140a069c0 adds the claim at once; a claim is lost
// after CLAIM_LOSE (25) years (defines.lua).
//
// Choices (noted in docs/UNATTENDED_REPORT_2026-12-09.md): the AI's choice among its diplomatic actions is not ported, so
// an AI with a free diplomat (diplomats less those travelling) and the diplomatic power fabricates on its best-scored
// province once a month (DIPLOMAT_COOLDOWN_TIME 1 month); the cost is taken when the diplomat leaves; the diplomat's
// travel time is the capital's distance to the province / DIPLOMAT_SPEED (20) days, rounded up (the travel formula is
// inferred).
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_coalitions.hpp"
#include <unordered_map>

namespace extension {
namespace {
inline bool preview_borders_country(preview_catalog const& catalog, uint16_t p, unsigned c) {
	if(p >= catalog.neighbors.size()) return false;
	for(const auto q : catalog.neighbors[p])
		if(q < catalog.owners.size() && catalog.owners[q] == c) return true;
	return false;
}
inline int preview_fabricate_cost(preview_catalog const& catalog, unsigned actor, unsigned target) {
	auto const& a = catalog.countries[actor];
	const auto in_hre = [&](unsigned c) {
		const auto cap = catalog.countries[c].capital;
		return cap && cap < catalog.province_profiles.size() && catalog.province_profiles[cap].hre;
	};
	int claims = 0;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
		if(catalog.owners[p] == target && std::ranges::find(catalog.province_profiles[p].claim_countries, actor) != catalog.province_profiles[p].claim_countries.end())
			++claims;
	int factor = 1000 + int(std::lround(preview_country_modifier(a, "fabricate_claims_cost") * 1000.0));
	if(in_hre(actor) && in_hre(target)) factor += 500;
	factor += claims * int(std::lround(catalog.defines.get("NDiplomacy.FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM", 0.25) * 1000.0));
	factor = std::max(factor, 100);
	const int base = catalog.defines.get_int("NDiplomacy.FABRICATE_CLAIM_COST", 20);
	const int cost = (factor * base + 500) / 1000 * 1000; // FABRICATE_CLAIM_COST x factor, rounded half up
	return std::min(90000, cost) / 1000;
}
// Whether a's attitude towards b has predicate +0x18 (docs/EU4_AI_TRACE.md "Attitude predicates": rivalry, hostile,
// outraged, domineering; the rebellious subject's is left out as subjects take another path).
inline bool preview_ai_plus18_attitude(preview_catalog const& catalog, unsigned a, unsigned b) {
	auto const& ca = catalog.countries[a];
	if(std::ranges::any_of(ca.rivals, [&](auto const& r) { return r.first == b; })) return true;
	if(std::ranges::find(ca.ai_hostile, b) != ca.ai_hostile.end() || std::ranges::find(ca.ai_domineering, b) != ca.ai_domineering.end()) return true;
	return preview_ai_outraged(catalog, a, b, nullptr);
}
inline int preview_fabricate_score(preview_catalog const& catalog, unsigned actor, uint16_t p, int value) {
	if(p >= catalog.owners.size() || p >= catalog.province_profiles.size()) return 0;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner == actor || owner >= catalog.countries.size()) return 0;
	auto const& a = catalog.countries[actor];
	auto const& prof = catalog.province_profiles[p];
	if(std::ranges::find(prof.claim_countries, actor) != prof.claim_countries.end()) return 0;
	if(std::ranges::find(prof.core_countries, actor) != prof.core_countries.end()) return 0;
	if(a.overlord == owner || catalog.countries[owner].overlord == actor) return 0;
	if(std::ranges::find(a.allies, owner) != a.allies.end()) return 0;
	if(!preview_ai_plus18_attitude(catalog, actor, owner)) return 0;
	if(std::ranges::find(a.ai_domineering, owner) != a.ai_domineering.end()) {
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] == owner && std::ranges::find(catalog.province_profiles[q].claim_countries, actor) != catalog.province_profiles[q].claim_countries.end()) return 0;
		value = 400;
	}
	auto const& d = catalog.defines;
	const auto permille = [&](char const* key, double fallback) { return int(std::lround(d.get(key, fallback) * 1000.0)); };
	if(value < d.get_int("NAI.PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD", 1)) return 0;
	int score = permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_BASE_FACTOR", 25.0) + value * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_STRATEGY_FACTOR", 0.5);
	int antagonism = 0;
	for(auto const& [t, v] : a.ai_antagonism) if(t == owner) { antagonism = v; break; }
	score = int(int64_t(score) * ((int64_t(antagonism) + 100) * 10) / 1000);
	if(preview_any_casus_belli(catalog, actor, owner)) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_OTHER_CB_FACTOR", 0.0) / 1000);
	if(score <= 0) return 0;
	if(!preview_borders_country(catalog, p, actor)) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_NOT_ADJACENT_FACTOR", 0.5) / 1000);
	const auto cap = a.capital;
	const bool actor_hre = cap && cap < catalog.province_profiles.size() && catalog.province_profiles[cap].hre;
	if(prof.hre && a.is_emperor) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_HRE_EMPEROR_FACTOR", 0.5) / 1000);
	else if(prof.hre && actor_hre) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_HRE_FACTOR", 0.75) / 1000);
	return score;
}
// The month's fabrications: diplomats arriving add their claims, claims older than CLAIM_LOSE are lost, and each AI
// country with a free diplomat sends one to its best-scored province.
inline void preview_ai_fabricate_month(preview_catalog& catalog, unsigned player) {
	static const bool debug = std::getenv("MERCATOR_AI_CLAIM_DEBUG") != nullptr;
	const uint32_t today = uint32_t(catalog.today);
	for(size_t i = 0; i < catalog.fabrications.size();) {
		auto const f = catalog.fabrications[i];
		if(f.day > today) { ++i; continue; }
		catalog.fabrications.erase(catalog.fabrications.begin() + std::ptrdiff_t(i));
		if(f.province >= catalog.province_profiles.size() || f.country >= catalog.countries.size() || !catalog.countries[f.country].owned) continue;
		auto& claims = catalog.province_profiles[f.province].claim_countries;
		if(catalog.owners[f.province] == f.country || std::ranges::find(claims, f.country) != claims.end()) continue;
		claims.push_back(f.country);
		catalog.fabricated_claims.push_back({f.province, f.country, today});
		if(debug) std::fprintf(stderr, "ai claim %s on %u\n", catalog.countries[f.country].tag.c_str(), unsigned(catalog.province_profiles[f.province].original_id));
	}
	for(size_t i = 0; i < catalog.fabricated_claims.size();) {
		auto const f = catalog.fabricated_claims[i];
		if(today < f.day + uint32_t(std::max(0, catalog.defines.get_int("NCountry.CLAIM_LOSE", 25))) * 365u) { ++i; continue; }
		catalog.fabricated_claims.erase(catalog.fabricated_claims.begin() + std::ptrdiff_t(i));
		if(f.province >= catalog.province_profiles.size()) continue;
		auto& prof = catalog.province_profiles[f.province];
		if(std::ranges::find(prof.permanent_claim_countries, f.country) == prof.permanent_claim_countries.end()) std::erase(prof.claim_countries, f.country);
	}
	std::vector<int> busy(catalog.countries.size(), 0);
	for(auto const& f : catalog.fabrications) if(f.country < busy.size()) ++busy[f.country];
	const glm::vec2 map_size = catalog.map_size;
	for(unsigned c = 1; c < catalog.countries.size(); ++c) {
		auto& k = catalog.countries[c];
		if(!k.owned || c == player || c == catalog.rolled_player || k.overlord) continue;
		if(catalog.primitive_tech_groups.contains(k.technology_group_key)) continue;
		if(busy[c] >= k.diplomats) continue;
		std::unordered_map<uint16_t, int> value;
		for(auto const& [q, v] : k.ai_wanted) value[q] += v;
		for(auto const& [q, v] : k.ai_scored) value[q] += v;
		if(!k.ai_domineering.empty()) // a domineering target's provinces are scored at 400 (preview_fabricate_score)
			for(size_t q = 1; q < catalog.owners.size(); ++q)
				if(std::ranges::find(k.ai_domineering, catalog.owners[q]) != k.ai_domineering.end()) value.try_emplace(uint16_t(q), 0);
		uint16_t best = 0;
		int best_score = 0;
		for(auto const& [q, v] : value) {
			const unsigned owner = q < catalog.owners.size() ? catalog.owners[q] : 0u;
			if(!owner || preview_at_war(catalog, c, owner)) continue;
			const int s = preview_fabricate_score(catalog, c, q, v);
			if(s > best_score || (s == best_score && s > 0 && q < best)) { best = q; best_score = s; }
		}
		if(!best) continue;
		const unsigned owner = catalog.owners[best];
		const int cost = preview_fabricate_cost(catalog, c, owner);
		if(k.military.power[1] < cost) continue;
		k.military.power[1] -= cost;
		double distance = 0;
		if(map_size.x > 0 && k.capital) distance = preview_province_distance(catalog, k.capital, best, map_size);
		const double speed = std::max(0.001, catalog.defines.get("NDiplomacy.DIPLOMAT_SPEED", 20.0));
		catalog.fabrications.push_back({best, c, today + uint32_t(std::ceil(distance / speed))});
		++busy[c];
		if(debug) std::fprintf(stderr, "ai fabricate %s on %u (%s) score %d cost %d\n", k.tag.c_str(), unsigned(catalog.province_profiles[best].original_id),
			catalog.countries[owner].tag.c_str(), best_score, cost);
	}
}
}
}
