#pragma once
// Favours and the trust they buy between allies (eu4.exe; docs/EU4_AI_TRACE.md "Favours and trust").
//
// Monthly gain (FUN_1402f8900, the tooltip lines FAVOR_ALLIANCE_TT, FAVOR_ALLIANCE_BLOCKED_TT, FAVOR_LACK_OF_ALLIANCE_TT;
// favours kept in thousandths at relation +0x20 of country A's table about B):
// - allied, not blocked: + (1000 + r) / 12 (the multiply by -0x513cc1e098ead65b and >> 13 divides by 12000), with
//   r = round(1000 x strength(B) / strength(A)), the strength being the cache +0x96c8 (FUN_14093ca70, the manpower
//   strength: current manpower x a military technology value, plus a force-limit term not read). Mercator takes the
//   current manpower for it (the technology factor nearly cancels between neighbours; noted as an approximation);
// - allied but blocked (FUN_140411bf0: B refused A's offensive calls; Mercator keeps no refusals) or not allied: - 83
//   (0.083 a month, about 1 a year). The floor at 0 is an assumption.
// The currying-favours terms (diplomatic reputation, opinion) apply only with a diplomat sent to curry favours, which
// the AI's diplomat choice (not ported) would decide; left out.
//
// Spending (the increase-trust action, defines INCREASE_TRUST_COST 10 favours for INCREASE_TRUST_AMOUNT 5 trust, trust
// at most 100): the AI tick FUN_14013d4c0 issues it for a relation whose favours reach a threshold. The tick's test reads
// MIN_FAVOURS_FOR_ADDING_TRUST (100, DAT_14233db84 x 1000), but the study's yearly saves show every allied pair
// spending as soon as it holds the action's cost: e.g. Castile-Austria 9.5 favours on 1448.1.1, then trust 50 -> 55 and
// 2.6 favours on 1449.1.1; Hungary-Ragusa 9.5 -> 0.8 with +5 in 1452; Portugal-England +5 every 2-3 years to 100 by 1475
// (tools/eu4_parity: 31 saves, 1445-1475). So the purchase is made at the cost (10), the define's 100 being read in a
// scale not identified. Allied pairs only (no save shows a purchase towards a non-ally).
#include "world_preview_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace extension {
namespace {
inline preview_country::favor_relation& preview_favor_relation(preview_country& c, unsigned target) {
	for(auto& r : c.favor_relations) if(r.target == target) return r;
	c.favor_relations.push_back({target, 0, 0});
	return c.favor_relations.back();
}
inline void preview_favors_month(preview_catalog& catalog, unsigned player) {
	const size_t n = catalog.countries.size();
	// MERCATOR_AI_FAVOR_DEBUG: each January, the allied pairs' favours (as the EU4 study's yearly saves give them).
	if(static const bool debug = std::getenv("MERCATOR_AI_FAVOR_DEBUG") != nullptr; debug && (catalog.start_days + catalog.today) % 365 < 31) {
		std::vector<int> all;
		for(unsigned a = 1; a < n; ++a)
			for(const auto b : catalog.countries[a].allies) {
				int f = 0;
				for(auto const& r : catalog.countries[a].favor_relations) if(r.target == b) f = r.favors;
				all.push_back(f);
			}
		std::ranges::sort(all);
		if(!all.empty())
			std::fprintf(stderr, "favors day %d pairs %zu median %.3f at-least-10 %zd at-least-5 %zd\n", int(catalog.today), all.size(), all[all.size() / 2] / 1000.0,
				std::ranges::count_if(all, [](int f) { return f >= 10000; }), std::ranges::count_if(all, [](int f) { return f >= 5000; }));
	}
	for(unsigned a = 1; a < n; ++a) {
		auto& ca = catalog.countries[a];
		if(!ca.owned) continue;
		// Gain for allies.
		for(const auto b : ca.allies) {
			if(!b || b >= n || !catalog.countries[b].owned) continue;
			const double sa = std::max(0.0, ca.military.manpower), sb = std::max(0.0, catalog.countries[b].military.manpower);
			const int64_t r = sa > 0 ? std::llround(sb * 1000.0 / sa) : 0;
			auto& rel = preview_favor_relation(ca, b);
			rel.favors += int((1000 + r) * 1000 / 12000);
		}
		// Decay for the rest (records whose alliance has ended).
		for(auto& rel : ca.favor_relations)
			if(std::ranges::find(ca.allies, rel.target) == ca.allies.end()) rel.favors = std::max(0, rel.favors - 83);
		// The AI buys trust (defines NDiplomacy.INCREASE_TRUST_COST and INCREASE_TRUST_AMOUNT, through the mod overlay).
		if(preview_human(catalog, a, player) || a == catalog.rolled_player) continue;
		const int cost = std::max(1, int(std::lround(catalog.defines.get("NDiplomacy.INCREASE_TRUST_COST", 10.0) * 1000.0)));
		const int amount = catalog.defines.get_int("NDiplomacy.INCREASE_TRUST_AMOUNT", 5);
		for(auto& rel : ca.favor_relations) {
			if(std::ranges::find(ca.allies, rel.target) == ca.allies.end()) continue;
			if(rel.favors >= cost && rel.trust_bought < 100) { rel.favors -= cost; rel.trust_bought += amount; }
		}
	}
}
} // namespace
} // namespace extension
