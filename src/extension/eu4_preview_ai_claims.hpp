#pragma once
// The AI fabricates claims (eu4.exe's fabricate-claim diplomatic action, vtable 141c7dfd8 - the object FUN_140586450
// builds; docs/EU4_AI_TRACE.md "Fabricating claims").
//
// The AI's score for a province (FUN_140576a40, vtable +0xc8), in thousandths:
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
// The cost (FUN_140577350, vtable +0x118): FABRICATE_CLAIM_COST (20) x (1 + modifier 0xa2 fabricate_claims_cost,
// + 0.5 when both countries are in the HRE, + FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM (0.25) x the actor's claims on the
// target's provinces), at least 0.1 x, rounded to whole points, at most 90 (FABRICATE_CLAIM_CAPPED). It is paid in spy
// network, not power: the action's +0x108 returns 1 (mov al,1) and its +0x100 0 (xor al,al), so the common check
// FUN_1404e9d00 requires the actor's network in the owner (relation +0x18 x 10, thousandths) to hold the cost
// (SPYNETWORKTOOSMALL) and asks for no diplomat (NODIPLOMATS / ENROUTE come from +0x100), and the send FUN_1404ea820 takes
// round(cost x 100 / 1000) hundredths off that network ("Fabricate Claim will reduce the size of our Spy Network by $COST$
// and give us a claim", FABRICATE_CLAIM_SELECT_DESC). The network is the owner's, or its overlord's when the owner is a
// subject (FUN_1403b9fa0; taken as the top overlord). Validity (FUN_140576250): not at war with the target, not natives
// (primitives: NATIVES_CANT_FABRICATE), not the target's subject. The send's +0x40 (FUN_140575490) adds the claim at
// once (FUN_140a069c0); EU4's saves hold no fabrication in progress. A claim is lost after CLAIM_LOSE (25) years.
//
// The AI's choice (2026-12-11): fabricating is one of the actions the diplomacy tick's poster (FUN_140129b60) weighs, and
// the tick sends only its best (preview_ai_alliance_day). The score, in points, is the province's score / 1000 times
// the poster's usage factor: (1 - uses / (4 n))^2 (141dc17d8 = 4, 141dc1604 = 1; x 1000 + 0.5, whole thousandths), n the
// number of action types in the country's usage map (+0x2748, size +0x2750) and uses the action's count (+0x14); none
// when the map is empty. Sending an action that spends spy network (+0x108) adds 1 to its count and scales every count
// by 4n / (4n + 1). Fabricating is the only such action Mercator's AI sends, so its count alone sets the factor. The
// poster applies the factor only when the action is not paid in spy network, costs under 1, or the actor's network with
// the action's target (relation +0x18) is below 10000 hundredths: with a full network the claim is not held back.
// The AI builds the networks first (eu4_preview_spy_networks.hpp), scored by these same province scores.
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_coalitions.hpp"
#include "eu4_preview_spy_networks.hpp"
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
	for(const size_t p : preview_provinces_of(catalog.owners, target, catalog.province_profiles.size()))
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
// What preview_fabricate_score asks about the actor and a province's owner, the same for every province of that owner
// (worked out once per owner when a whole list is scored).
// any_cb (whether the actor has any casus belli on the owner) is costly (it evaluates the CB triggers) and is read only
// after the score's cheaper checks, so it is worked out on first use: -1 until then.
struct preview_fabricate_owner_facts { bool attitude = false, domineering = false, domineering_claimed = false; mutable int8_t any_cb = -1; };
inline preview_fabricate_owner_facts preview_fabricate_owner(preview_catalog const& catalog, unsigned actor, unsigned owner) {
	auto const& a = catalog.countries[actor];
	preview_fabricate_owner_facts f;
	f.attitude = preview_ai_plus18_attitude(catalog, actor, owner);
	if(!f.attitude) return f;
	f.domineering = std::ranges::find(a.ai_domineering, owner) != a.ai_domineering.end();
	if(f.domineering)
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] == owner && std::ranges::find(catalog.province_profiles[q].claim_countries, actor) != catalog.province_profiles[q].claim_countries.end()) {
				f.domineering_claimed = true;
				break;
			}
	return f;
}
inline int preview_fabricate_score(preview_catalog const& catalog, unsigned actor, uint16_t p, int value,
		preview_fabricate_owner_facts const* known = nullptr, preview_cb_self_cache* cb_cache = nullptr) {
	if(p >= catalog.owners.size() || p >= catalog.province_profiles.size()) return 0;
	const unsigned owner = catalog.owners[p];
	if(!owner || owner == actor || owner >= catalog.countries.size()) return 0;
	auto const& a = catalog.countries[actor];
	auto const& prof = catalog.province_profiles[p];
	if(std::ranges::find(prof.claim_countries, actor) != prof.claim_countries.end()) return 0;
	if(std::ranges::find(prof.core_countries, actor) != prof.core_countries.end()) return 0;
	if(a.overlord == owner || catalog.countries[owner].overlord == actor) return 0;
	if(std::ranges::find(a.allies, owner) != a.allies.end()) return 0;
	preview_fabricate_owner_facts own_facts;
	if(!known) own_facts = preview_fabricate_owner(catalog, actor, owner);
	auto const& facts = known ? *known : own_facts;
	if(!facts.attitude) return 0;
	if(facts.domineering) {
		if(facts.domineering_claimed) return 0;
		value = 400;
	}
	auto const& d = catalog.defines;
	const auto permille = [&](char const* key, double fallback) { return int(std::lround(d.get(key, fallback) * 1000.0)); };
	if(value < d.get_int("NAI.PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD", 1)) return 0;
	int score = permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_BASE_FACTOR", 25.0) + value * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_STRATEGY_FACTOR", 0.5);
	int antagonism = 0;
	for(auto const& [t, v] : a.ai_antagonism) if(t == owner) { antagonism = v; break; }
	score = int(int64_t(score) * ((int64_t(antagonism) + 100) * 10) / 1000);
	if(facts.any_cb < 0) facts.any_cb = preview_any_casus_belli(catalog, actor, owner, cb_cache) ? 1 : 0;
	if(facts.any_cb) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_OTHER_CB_FACTOR", 0.0) / 1000);
	if(score <= 0) return 0;
	if(!preview_borders_country(catalog, p, actor)) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_NOT_ADJACENT_FACTOR", 0.5) / 1000);
	const auto cap = a.capital;
	const bool actor_hre = cap && cap < catalog.province_profiles.size() && catalog.province_profiles[cap].hre;
	if(prof.hre && a.is_emperor) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_HRE_EMPEROR_FACTOR", 0.5) / 1000);
	else if(prof.hre && actor_hre) score = int(int64_t(score) * permille("NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_HRE_FACTOR", 0.75) / 1000);
	return score;
}
// The month's fabricated claims: those older than CLAIM_LOSE are lost.
inline void preview_ai_fabricate_month(preview_catalog& catalog, unsigned) {
	const uint32_t today = uint32_t(catalog.today);
	for(size_t i = 0; i < catalog.fabricated_claims.size();) {
		auto const f = catalog.fabricated_claims[i];
		if(today < f.day + uint32_t(std::max(0, catalog.defines.get_int("NCountry.CLAIM_LOSE", 25))) * 365u) { ++i; continue; }
		catalog.fabricated_claims.erase(catalog.fabricated_claims.begin() + std::ptrdiff_t(i));
		if(f.province >= catalog.province_profiles.size()) continue;
		auto& prof = catalog.province_profiles[f.province];
		if(std::ranges::find(prof.permanent_claim_countries, f.country) == prof.permanent_claim_countries.end()) std::erase(prof.claim_countries, f.country);
	}
}
// The poster's usage factor for an action (FUN_140129b60), in thousandths.
inline int preview_ai_action_usage_factor(preview_country const& k, std::string_view action) {
	if(k.ai_action_uses.empty()) return 1000;
	float uses = 0;
	for(auto const& [key, u] : k.ai_action_uses) if(key == action) uses = u;
	const float share = 1.0f - uses / (4.0f * float(k.ai_action_uses.size()));
	return int(share * share * 1000.0f + 0.5f);
}
// An action with a power cost was sent (FUN_1404ea820).
inline void preview_ai_action_used(preview_country& k, std::string_view action) {
	auto found = std::ranges::find_if(k.ai_action_uses, [&](auto const& e) { return e.first == action; });
	if(found == k.ai_action_uses.end()) { k.ai_action_uses.emplace_back(std::string(action), 0.0f); found = k.ai_action_uses.end() - 1; }
	found->second += 1.0f;
	const float n4 = 4.0f * float(k.ai_action_uses.size());
	for(auto& e : k.ai_action_uses) e.second = e.second * n4 / (n4 + 1.0f);
}
// The fabricate claim scores (thousandths, above 0) of the provinces the country's AI wants, as FUN_140576a40 values
// them: its wanted and scored provinces (country +0x470) and a domineering target's land, owned by a country it is not
// at war with (FABRICATECLAIMDESC_AT_WAR). The fabricate pick and the spy network score (FUN_140586450) both read them.
inline std::vector<std::pair<uint16_t, int>> preview_ai_fabricate_scores(preview_catalog const& catalog, unsigned c) {
	auto const& k = catalog.countries[c];
	if(!k.owned || k.overlord || catalog.primitive_tech_groups.contains(k.technology_group_key)) return {};
	std::unordered_map<uint16_t, int> value;
	for(auto const& [q, v] : k.ai_wanted) value[q] += v;
	for(auto const& [q, v] : k.ai_scored) value[q] += v;
	if(!k.ai_domineering.empty()) // a domineering target's provinces are scored at 400 (preview_fabricate_score)
		for(size_t q = 1; q < catalog.owners.size(); ++q)
			if(std::ranges::find(k.ai_domineering, catalog.owners[q]) != k.ai_domineering.end()) value.try_emplace(uint16_t(q), 0);
	std::vector<std::pair<uint16_t, int>> out;
	std::unordered_map<unsigned, preview_fabricate_owner_facts> owners;
	preview_cb_self_cache cb_cache; // the actor's prerequisites_self, unchanged while this list is scored
	for(auto const& [q, v] : value) {
		const unsigned owner = q < catalog.owners.size() ? catalog.owners[q] : 0u;
		if(!owner || owner == c || owner >= catalog.countries.size() || preview_at_war(catalog, c, owner)) continue;
		auto facts = owners.find(owner);
		if(facts == owners.end()) facts = owners.emplace(owner, preview_fabricate_owner(catalog, c, owner)).first;
		if(const int s = preview_fabricate_score(catalog, c, q, v, &facts->second, &cb_cache); s > 0) out.emplace_back(q, s);
	}
	std::ranges::sort(out);
	return out;
}
// The country whose network pays for a claim on owner's land: the owner, or its top overlord (FUN_1403b9fa0).
inline unsigned preview_fabricate_network_country(preview_catalog const& catalog, unsigned owner) {
	for(int guard = 0; guard < 8 && owner < catalog.countries.size() && catalog.countries[owner].overlord; ++guard) owner = catalog.countries[owner].overlord;
	return owner;
}
inline bool preview_fabricate_affordable(preview_catalog const& catalog, unsigned c, uint16_t province) {
	const unsigned owner = catalog.owners[province];
	return preview_spy_network(catalog.countries[c], preview_fabricate_network_country(catalog, owner)) * 10 >= preview_fabricate_cost(catalog, c, owner) * 1000;
}
// The country's best province to fabricate a claim on that its spy network can pay for, and its score in thousandths.
struct preview_fabricate_choice { uint16_t province = 0; int score = 0; };
inline preview_fabricate_choice preview_ai_fabricate_pick(preview_catalog const& catalog, unsigned c, std::vector<std::pair<uint16_t, int>> const& scores) {
	preview_fabricate_choice best;
	for(auto const& [q, s] : scores)
		if(s > best.score && preview_fabricate_affordable(catalog, c, q)) best = {q, s}; // sorted by province: ties keep the lowest
	return best;
}
inline preview_fabricate_choice preview_ai_fabricate_pick(preview_catalog const& catalog, unsigned c) {
	return preview_ai_fabricate_pick(catalog, c, preview_ai_fabricate_scores(catalog, c));
}
// The poster's score of a fabrication (FUN_140129b60), in points: the province's score / 1000 times the usage factor,
// which the poster skips for an action paid in spy network (+0x108) costing 1 or more when the actor's network with the
// action's target (+0x20, the province's owner; relation +0x18) is full (10000 hundredths).
inline int preview_ai_fabricate_post_score(preview_catalog const& catalog, unsigned c, preview_fabricate_choice const& fab) {
	if(!fab.province || c >= catalog.countries.size()) return 0;
	auto const& k = catalog.countries[c];
	const unsigned owner = fab.province < catalog.owners.size() ? catalog.owners[fab.province] : 0u;
	if(owner && preview_spy_network(k, owner) >= 10000) return fab.score / 1000;
	return int(int64_t(fab.score / 1000) * preview_ai_action_usage_factor(k, "fabricate_claim") / 1000);
}
// Fabricate: the network pays the cost, the action is counted and the claim is made at once.
inline void preview_ai_fabricate_send(preview_catalog& catalog, unsigned c, uint16_t province) {
	static const bool debug = std::getenv("MERCATOR_AI_CLAIM_DEBUG") != nullptr;
	auto& k = catalog.countries[c];
	const unsigned owner = catalog.owners[province];
	const int cost = preview_fabricate_cost(catalog, c, owner);
	const unsigned holder = preview_fabricate_network_country(catalog, owner);
	for(auto& [t, v] : k.spy_networks)
		if(t == holder) v = std::clamp(v - preview_spy_hundredths(int64_t(cost) * 1000), 0, 10000);
	preview_ai_action_used(k, "fabricate_claim");
	auto& claims = catalog.province_profiles[province].claim_countries;
	if(std::ranges::find(claims, c) == claims.end()) {
		claims.push_back(c);
		catalog.fabricated_claims.push_back({province, c, uint32_t(catalog.today)});
	}
	if(debug) std::fprintf(stderr, "ai fabricate %s on %u (%s) cost %d network %d uses %.2f day %d\n", k.tag.c_str(), unsigned(catalog.province_profiles[province].original_id),
		catalog.countries[owner].tag.c_str(), cost, preview_spy_network(k, holder), k.ai_action_uses.empty() ? 0.0 : double(k.ai_action_uses.front().second), int(catalog.today));
}
}
}
