#pragma once
// Spy networks (the diplomatic action BUILD_SPY_NETWORK, token 0x3378, vtable 141c7cc48).
//
// - The network: a country's relation with another holds the network's size in hundredths (relation +0x18, 0 - 10000,
//   "out of a maximum of 100"), saved as active_relations spy_network, and whether a diplomat is building it (+0x46
//   bit 8, is_building_spy_network).
// - Growth (FUN_140af0880, the mission's monthly update): size += round(rate x 100 / 1000), the rate (FUN_1403f1dd0) in
//   thousandths: base = 1000 + spy_offence (modifier 0x64) - the target's global_spy_defence (0x63), + RIVAL_SPY_OFFENCE
//   when the target is a rival (+0x2248), + COUNTERESPIONAGE_NETWORK_IMPACT when the target runs counterespionage
//   against the builder (not modelled: no counterespionage), + the trade policy's spy offence (FUN_140b4e060, not
//   modelled); rate = (base x BUILD_SPY_NETWORK_SPEED) x 1000 / (d + 1000), d = (capital distance x 1000 / 1000000) x
//   SPY_NETWORK_DISTANCE_EFFECT, the distance (FUN_14088a1a0) in whole pixels. Checked against the study campaign: SCO's
//   network in its rival DAN, arriving 1445.1.31, holds 2147 on 1446.1.1 (eleven months of 188: 2068).
// - Decay (FUN_140a67550): a network nobody is building loses round(SPY_NETWORK_DECAY x 100) a month.
// - Starting one (FUN_1405856a0): not in another's subject (BUILDSPYNETWORK_NO_SUBJECTS), not while one is being built
//   there, not soon after being discovered (not modelled: no discovery).
// - The AI's score (FUN_140586450), in thousandths: the best fabricate claim score among the target's provinces the AI
//   wants (the +0x470 list, provinces the country holds no core or claim on, by FUN_140576a40 where fabricating is
//   valid), + DIPLOMATIC_ACTION_BUILD_SPY_NETWORK_RIVAL_FACTOR when the target is a rival it borders (the border
//   distance table +0x23b0 at 0); for the planned war's target (+0x5f0 with +0x5f3) 0 while the country builds a network
//   elsewhere, else + 1000000. (A subject's branch, building in its overlord at max liberty desire or for its overlord
//   below HIGH_LIBERTY_DESIRE, is left out: subjects do not run the diplomatic pass here.)
// - The executor (FUN_14012b1f0) keeps the record like the others (made at DIPLOMATIC_ACTION_PROPOSE_SCORE, dropped
//   when negative) and, in its first loop, recalls a diplomat whose record has fallen below DIPLOMATIC_ACTION_BREAK_SCORE
//   once the relation's cooldown has passed. Not modelled: its second loop, which recalls the lowest-scored mission
//   (support heir, annexation, integration, improve relation, spy network, counterespionage, curry favours) when every
//   envoy is out.
// A network pays for fabricated claims (eu4_preview_ai_claims.hpp). Not modelled yet: what else a network does (SPY_NETWORK_SIEGE_EFFECT, SPY_NETWORK_AE_EFFECT, the tech effect, the war
// plan's discovery SPY_NETWORK_DISCOVER_WAR, the spy actions that need a size).
#include "world_preview_catalog.hpp"
#include "eu4_preview_ai_threat.hpp"
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace extension {
namespace {

inline int preview_spy_network(preview_country const& k, unsigned t) {
	for(auto const& [b, v] : k.spy_networks) if(b == t) return v;
	return 0;
}
inline bool preview_spy_building(preview_country const& k, unsigned t) {
	return std::ranges::find(k.spying, t) != k.spying.end();
}
// The monthly rate of a's network in t, in thousandths of a point (FUN_1403f1dd0 without the discovery penalty).
inline int64_t preview_spy_network_rate(preview_catalog const& catalog, unsigned a, unsigned t) {
	auto const& ca = catalog.countries[a];
	auto const& ct = catalog.countries[t];
	auto const& d = catalog.defines;
	const auto permille = [&](char const* key, double fallback) { return int64_t(std::llround(d.get(key, fallback) * 1000.0)); };
	int64_t base = std::llround(preview_country_modifier(ca, "spy_offence") * 1000.0) - std::llround(preview_country_modifier(ct, "global_spy_defence") * 1000.0);
	if(std::ranges::any_of(ca.rivals, [&](auto const& r) { return r.first == t; })) base += permille("NDiplomacy.RIVAL_SPY_OFFENCE", 0.25);
	int64_t distance = 0;
	if(ca.capital && ct.capital && catalog.map_size.x > 0 && ca.capital < catalog.province_profiles.size() && ct.capital < catalog.province_profiles.size())
		distance = int64_t(preview_province_distance(catalog, ca.capital, ct.capital, catalog.map_size));
	const int64_t d_term = (distance * 1000 / 1000000) * permille("NDiplomacy.SPY_NETWORK_DISTANCE_EFFECT", 0.1) / 1000;
	return ((base + 1000) * permille("NDiplomacy.BUILD_SPY_NETWORK_SPEED", 1.5) / 1000) * 1000 / (d_term + 1000);
}
// a value in thousandths x 100 / 1000, rounded half away from zero (FUN_140af0880, FUN_140a67550).
inline int preview_spy_hundredths(int64_t thousandths) {
	int64_t v = thousandths * 100;
	v += v < 0 ? -500 : 500;
	return int(v / 1000);
}
// The month's networks: diplomats building add the month's growth (capped at 100), the others decay; a diplomat whose
// target is gone comes home.
inline void preview_spy_networks_month(preview_catalog& catalog) {
	const int decay = preview_spy_hundredths(std::llround(catalog.defines.get("NDiplomacy.SPY_NETWORK_DECAY", 1.0) * 1000.0));
	const size_t n = catalog.countries.size();
	for(unsigned a = 1; a < n; ++a) {
		auto& ca = catalog.countries[a];
		if(ca.spy_networks.empty() && ca.spying.empty()) continue;
		if(!ca.owned) { ca.spying.clear(); ca.spy_networks.clear(); continue; }
		std::erase_if(ca.spying, [&](unsigned t) { return t >= n || !catalog.countries[t].owned; });
		std::erase_if(ca.spy_networks, [&](auto const& e) { return e.first >= n || !catalog.countries[e.first].owned; });
		for(auto& [t, v] : ca.spy_networks) {
			if(preview_spy_building(ca, t)) v = std::clamp(v + preview_spy_hundredths(preview_spy_network_rate(catalog, a, t)), 0, 10000);
			else v = std::max(0, v - decay);
		}
		std::erase_if(ca.spy_networks, [&](auto const& e) { return e.second <= 0 && !preview_spy_building(ca, e.first); });
	}
}
inline void preview_spy_start(preview_catalog& catalog, unsigned a, unsigned t) {
	auto& ca = catalog.countries[a];
	if(preview_spy_building(ca, t)) return;
	ca.spying.push_back(t);
	if(std::ranges::none_of(ca.spy_networks, [&](auto const& e) { return e.first == t; })) ca.spy_networks.emplace_back(t, 0);
}
// The best fabricate score per owner from preview_ai_fabricate_scores.
inline std::unordered_map<unsigned, int> preview_ai_fabricate_best_by_owner(preview_catalog const& catalog, std::vector<std::pair<uint16_t, int>> const& scores) {
	std::unordered_map<unsigned, int> best;
	for(auto const& [q, s] : scores) {
		auto& b = best[catalog.owners[q]];
		b = std::max(b, s);
	}
	return best;
}
// The AI's spy network score of a for t in thousandths (FUN_140586450); bordering: whether a's border distance to t is 0.
inline int64_t preview_ai_spy_score(preview_catalog const& catalog, unsigned a, unsigned t, std::unordered_map<unsigned, int> const& fabricate_best, bool bordering) {
	auto const& ca = catalog.countries[a];
	const bool planned = ca.ai_war_plan == t;
	if(planned) {
		const size_t elsewhere = ca.spying.size() - (preview_spy_building(ca, t) ? 1 : 0);
		if(elsewhere > 0) return 0;
	}
	int64_t s = 0;
	if(const auto found = fabricate_best.find(t); found != fabricate_best.end()) s = found->second;
	if(bordering && std::ranges::any_of(ca.rivals, [&](auto const& r) { return r.first == t; }))
		s += std::llround(catalog.defines.get("NAI.DIPLOMATIC_ACTION_BUILD_SPY_NETWORK_RIVAL_FACTOR", 50.0) * 1000.0);
	if(planned) s += 1000000;
	return s;
}

}
}
