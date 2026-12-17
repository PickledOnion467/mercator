#pragma once
// Buying development in a province (eu4.exe FUN_1403e9a20, the cost behind IMP_PROV_COST_INFO).
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
// The development_scaled static modifier's scale for a development D (FUN_1409f9b60): with t = D / 10,
// 10 x t(t-1)/2 + t x (D mod 10 + 1). Each scale point is local_development_cost +0.03, so the cost rises 3% a point
// times the tens digit from 10 development on.
inline int preview_development_scale(int development) {
	const int t = development / 10;
	return 10 * (t * (t - 1) / 2) + t * (development % 10 + 1);
}
// Monarch power for one more point of development:
// PS_IMPROVE_PROVINCE_BASE (50) x (1 + development_cost_modifier + local_development_cost_modifier)
// x clamp(1 + development_cost + the province's local_development_cost (terrain, climate, development_scaled)
//   + development_cost_in_primary_culture for the primary culture - the capital discount + all_power_cost, 0.1, 100).
// The capital discount is PS_IMPROVE_PROVINCE_CAPITAL_DISCOUNT (5%) per 100 of the country's raw development, at most
// 50%. A cached country term (offset 0x70 of the cached data) is not identified and is taken as 0.
inline double preview_development_cost(preview_catalog const& catalog, uint16_t p, unsigned country) {
	if(p >= catalog.province_profiles.size() || country >= catalog.countries.size()) return 0;
	auto const& c = catalog.countries[country];
	auto const& profile = catalog.province_profiles[p];
	const int development = profile.development[0] + profile.development[1] + profile.development[2];
	double scale = 1.0 + preview_country_modifier(c, "development_cost") + profile.local_development_cost +
		0.03 * preview_development_scale(development) + preview_country_modifier(c, "all_power_cost");
	if(!profile.culture_key.empty() && profile.culture_key == c.culture_key) scale += preview_country_modifier(c, "development_cost_in_primary_culture");
	if(c.capital == p) {
		double raw = 0;
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q)
			if(catalog.owners[q] == country) {
				auto const& d = catalog.province_profiles[q].development;
				raw += d[0] + d[1] + d[2];
			}
		scale -= std::min(0.5, raw / 100.0 * catalog.defines.get("NCountry.PS_IMPROVE_PROVINCE_CAPITAL_DISCOUNT", 0.05));
	}
	scale = std::clamp(scale, 0.1, 100.0);
	const double base = catalog.defines.get("NCountry.PS_IMPROVE_PROVINCE_BASE", 50.0);
	return std::floor(base * (1.0 + preview_country_modifier(c, "development_cost_modifier") + profile.local_development_cost_modifier) * scale);
}
// Buys one point of base tax (part 0, administrative power), production (1, diplomatic) or manpower (2, military).
inline bool preview_buy_development(preview_catalog& catalog, uint16_t p, unsigned country, size_t part) {
	if(part > 2 || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	static const std::string improve[3] = {"can_improve_tax", "can_improve_production", "can_improve_manpower"};
	if(!preview_scripted_function_province(catalog, improve[part], p, country, nullptr)) return false;
	auto& c = catalog.countries[country];
	const double cost = preview_development_cost(catalog, p, country);
	if(cost <= 0 || c.military.power[part] < cost) return false;
	c.military.power[part] -= cost;
	preview_change_development(catalog, p, part, 1.0);
	return true;
}
}
}
