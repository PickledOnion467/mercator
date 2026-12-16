#pragma once
// The AI embraces institutions (eu4.exe FUN_14009d370, run monthly for each AI country from FUN_14009c0a0 in the monthly
// update FUN_14075d690). For each institution in definition order that has spawned (game +0x22a0), is not embraced
// (country +0xc68) and passes the embrace test without the treasury check (FUN_1403f6340(country, institution, 0, 0)):
// - C = the cost (FUN_1403f6b50), T = the treasury (+0xbb0), short = max(0, C - T);
// - loans = ceil(short / loan size) (+0x1105 x +0xe3c, at least 1; preview_loan_size);
// - W = the institution's ai_will_do (factor x the factors of the modifiers whose conditions all hold; 0 stops; FUN_14009d370's
//   loop over +0x398 / +0x3a0), I = last month's regular income (+0x770 .. +0x780, the ledger's first five income slots:
//   tax, production, trade, gold, tariffs; here the monthly tax, production, gold and trade income);
// - q = (T + short x 0.25) / (T + short) (0xfa / 1000), 1 when nothing is short;
// - the country embraces when C <= q x W x I (the game file's own comment: "Cost of embracing institution must be lower
//   than this factor * last month's regular income, and higher if loans are needed"), after taking the loans when
//   loans <= FUN_14033eb70 / 2 - its loans (+0xdf8), FUN_14033eb70 = max(3, floor(income / one loan's monthly interest) +
//   1). The first institution embraced ends the pass.
// Not ported: the other way to pass, net cash (treasury minus loans) >= country +0x5e8, whose writer is not identified
// (no store to +0x5e8 in the country code); vanilla's ai_will_do uses neighbors_tech_discount
// (eu4_preview_events.hpp, from the neighbour technology bonus in eu4_preview_technology.hpp).
#include "world_preview_catalog.hpp"
#include "eu4_preview_institutions.hpp"
#include "eu4_preview_ai_buildings.hpp"
#include "eu4_preview_war.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace extension {
namespace {
inline bool preview_ai_embrace_month(preview_catalog& catalog, unsigned id, std::mt19937* dice) {
	if(!id || id >= catalog.countries.size() || !catalog.countries[id].owned) return false;
	const int year = preview_calendar_year(catalog);
	for(size_t k = 0; k < catalog.institutions.size(); ++k) {
		if(!preview_can_embrace(catalog, id, k, false)) continue;
		auto& c = catalog.countries[id];
		const double cost = preview_embrace_cost(catalog, id, k), treasury = c.military.treasury;
		const double shortfall = std::max(0.0, cost - treasury);
		const double loan = std::max(1.0, std::floor(preview_loan_size(catalog, id)));
		const int loans = int(std::ceil(shortfall / loan));
		auto const& def = catalog.institutions[k];
		const double will = def.ai_will_do ? std::max(0.0, preview_ai_will_do(*catalog.event_documents[def.document], def.ai_will_do, {&catalog, id, year})) : 0.0;
		const double income = preview_ai_monthly_income(catalog, id);
		const double q = treasury + shortfall > 0 ? (treasury + shortfall * 0.25) / (treasury + shortfall) : 1.0;
		if(cost > q * will * income) continue;
		if(loans > 0) {
			const double monthly_interest = loan * preview_interest_rate(catalog, c) / 100.0 / 12.0;
			const double limit = monthly_interest > 0 ? std::max(3.0, std::floor(income / monthly_interest) + 1.0) : 3.0;
			if(loans > int(limit) / 2 - int(c.military.loans.size())) continue;
			for(int i = 0; i < loans; ++i) preview_take_loan(catalog, id);
		}
		if(preview_embrace_institution(catalog, id, k, dice)) return true;
	}
	return false;
}
} // namespace
} // namespace extension
