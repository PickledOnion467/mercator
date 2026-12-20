#pragma once
// Making a province a core (eu4.exe FUN_1409526d0 case 0x11 for the cost, FUN_1403817b0 for the time).
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_scripted_functions.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
inline bool preview_has_core(preview_catalog const& catalog, uint16_t p, unsigned country) {
	return p < catalog.province_profiles.size() &&
		std::ranges::find(catalog.province_profiles[p].core_countries, country) != catalog.province_profiles[p].core_countries.end();
}
inline bool preview_has_claim(preview_catalog const& catalog, uint16_t p, unsigned country) {
	return p < catalog.province_profiles.size() &&
		std::ranges::find(catalog.province_profiles[p].claim_countries, country) != catalog.province_profiles[p].claim_countries.end();
}
inline bool preview_province_overseas(preview_catalog const& catalog, uint16_t p, unsigned country) {
	auto const& c = catalog.countries[country];
	if(!c.capital || c.capital >= catalog.province_profiles.size() || p >= catalog.province_profiles.size()) return false;
	const auto a = catalog.province_profiles[p].continent, b = catalog.province_profiles[c.capital].continent;
	return a && b && a != b;
}
// EU4's overseas test FUN_1409facc0(province, country, 1): false without a capital (+0x14b0), on the capital's continent
// (+0x560) or, not modelled, its landmass (+0x340 and its linked list); otherwise true when the squared distance between the
// provinces' map positions (FUN_140a14870 on the flat map: x wrapping at the map width) is at least OVERSEAS_DISTANCE (150)
// squared. Mercator measures from province centroids, where EU4 uses a stored position (+0x7c of the map record).
inline bool preview_province_far_overseas(preview_catalog const& catalog, uint16_t p, unsigned country) {
	if(!preview_province_overseas(catalog, p, country)) return false;
	const auto capital = catalog.countries[country].capital;
	if(p >= catalog.province_centroids.size() || capital >= catalog.province_centroids.size()) return false;
	const auto a = catalog.province_centroids[p], b = catalog.province_centroids[capital];
	if(a.x < 0 || b.x < 0) return false;
	double dx = std::abs(double(a.x) - double(b.x));
	if(catalog.province_map_width && dx > catalog.province_map_width / 2.0) dx = catalog.province_map_width - dx;
	const double dy = double(a.y) - double(b.y), limit = catalog.defines.get("NCountry.OVERSEAS_DISTANCE", 150.0);
	return dx * dx + dy * dy >= limit * limit;
}
// Administrative power to core: PS_MAKE_PROVINCE_CORE (10) x min(development, AE_PROVINCE_CAP 30)
// x (1 - administrative efficiency) x CORE_OVERSEAS (0.5) off the capital's continent
// x (1 + core_creation (modifier 0x97) - CORE_HAD_CLAIM 0.1 with a claim), whole points, at least 1.
// Colonial terms (CORE_COLONY, CORE_SAME_REGION) and province core-creation modifiers are not modelled.
inline double preview_core_cost(preview_catalog const& catalog, uint16_t p, unsigned country) {
	if(p >= catalog.province_profiles.size() || country >= catalog.countries.size()) return 0;
	auto const& c = catalog.countries[country];
	auto const& d = catalog.province_profiles[p].development;
	auto const& defines = catalog.defines;
	double cost = defines.get("NCountry.PS_MAKE_PROVINCE_CORE", 10.0) * std::min(defines.get("NDiplomacy.AE_PROVINCE_CAP", 30.0), double(d[0] + d[1] + d[2]));
	cost *= 1.0 - std::min(0.9, preview_country_modifier(c, "administrative_efficiency"));
	if(preview_province_overseas(catalog, p, country)) cost *= defines.get("NCountry.CORE_OVERSEAS", 0.5);
	cost *= std::max(0.0, 1.0 + preview_country_modifier(c, "core_creation") + catalog.province_profiles[p].local_core_creation -
		(preview_has_claim(catalog, p, country) ? defines.get("NCountry.CORE_HAD_CLAIM", 0.1) : 0.0));
	return std::max(1.0, std::floor(cost));
}
// Months to core: MONTHS_TO_CORE (36) x 0.5 for a province of the primary culture, else x 0.75 for an accepted
// culture (FUN_1402fc3e0; province offset 0x440 is its culture, the same test as development_cost_in_primary_culture),
// x (1 + core_creation) x 0.9 with a claim, between MONTHS_TO_CORE_MINIMUM (6) and MONTHS_TO_CORE_MAXIMUM (240).
// FUN_1403817b0 also halves it for a province whose field at offset 0x460 is the country; that field is not identified
// and the term is not applied. FUN_1402fc3e0 also accepts a culture group via a country value not modelled here.
inline unsigned preview_core_months(preview_catalog const& catalog, uint16_t p, unsigned country) {
	auto const& c = catalog.countries[country];
	double months = catalog.defines.get("NCountry.MONTHS_TO_CORE", 36.0);
	auto const& culture = catalog.province_profiles[p].culture_key;
	if(!culture.empty() && culture == c.culture_key) months *= 0.5;
	else if(!culture.empty() && std::ranges::find(c.accepted_culture_keys, culture) != c.accepted_culture_keys.end()) months *= 0.75;
	months *= 1.0 + preview_country_modifier(c, "core_creation");
	if(preview_has_claim(catalog, p, country)) months *= 0.9;
	const double lo = catalog.defines.get("NCountry.MONTHS_TO_CORE_MINIMUM", 6.0), hi = catalog.defines.get("NCountry.MONTHS_TO_CORE_MAXIMUM", 240.0);
	return unsigned(std::clamp(std::floor(months), lo, std::max(lo, hi)));
}
inline bool preview_coring(preview_country const& c, uint16_t p) {
	return std::ranges::any_of(c.coring, [&](auto const& entry) { return entry.province == p; });
}
// Starts coring an owned province without a core: pays the power. Returns false when it cannot.
inline bool preview_start_core(preview_catalog& catalog, uint16_t p, unsigned country) {
	if(p >= catalog.owners.size() || catalog.owners[p] != country || preview_has_core(catalog, p, country)) return false;
	auto& c = catalog.countries[country];
	if(preview_coring(c, p)) return false;
	if(!preview_scripted_function_province(catalog, "can_make_core", p, country, nullptr)) return false;
	if(std::ranges::any_of(catalog.missionaries, [&](auto const& m) { return m.province == p; })) return false; // one action at a time (FUN_140a1baf0)
	const double cost = preview_core_cost(catalog, p, country);
	if(c.military.power[0] < cost) return false;
	c.military.power[0] -= cost;
	c.coring.push_back({p, uint16_t(preview_core_months(catalog, p, country))});
	return true;
}
// Monthly: coring progresses; a province that changed owner stops; a finished one becomes a core.
inline bool preview_advance_coring(preview_catalog& catalog) {
	bool changed = false;
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		auto& c = catalog.countries[id];
		std::erase_if(c.coring, [&](auto& entry) {
			if(entry.province >= catalog.owners.size() || catalog.owners[entry.province] != id) return true;
			if(entry.months_left > 1) { --entry.months_left; return false; }
			auto& cores = catalog.province_profiles[entry.province].core_countries;
			if(std::ranges::find(cores, unsigned(id)) == cores.end()) cores.push_back(unsigned(id));
			changed = true;
			return true;
		});
	}
	return changed;
}
// Making a state (FUN_1403f34f0, CanMakeState): the area is not a state of the country yet, the province is the
// country's, and every province of the area the country owns is its core (MAKESTATE_NOT_CORE; a province counter at
// +0x3f8 that lets some provinces through is not identified); the can_make_state scripted function is empty in vanilla.
// No cost is taken in this code. Abandoning (FUN_141349f40's abandon_state button): a state of the country that is not
// its capital's, can_abandon_state (empty in vanilla).
inline bool preview_can_make_state(preview_catalog const& catalog, unsigned country, uint16_t p) {
	if(!country || p >= catalog.province_profiles.size() || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	auto const& area = catalog.province_profiles[p].area_key;
	if(area.empty() || catalog.states.contains(area + "|" + std::to_string(country))) return false;
	if(!preview_scripted_function_province(catalog, "can_make_state", p, country, nullptr)) return false;
	for(size_t q = 1; q < catalog.province_profiles.size() && q < catalog.owners.size(); ++q)
		if(catalog.owners[q] == country && catalog.province_profiles[q].area_key == area && !preview_has_core(catalog, uint16_t(q), country)) return false;
	return true;
}
inline bool preview_make_state(preview_catalog& catalog, unsigned country, uint16_t p) {
	if(!preview_can_make_state(catalog, country, p)) return false;
	catalog.states.insert_or_assign(catalog.province_profiles[p].area_key + "|" + std::to_string(country), true);
	return true;
}
inline bool preview_can_abandon_state(preview_catalog const& catalog, unsigned country, uint16_t p) {
	if(!country || country >= catalog.countries.size() || p >= catalog.province_profiles.size() || p >= catalog.owners.size() || catalog.owners[p] != country) return false;
	auto const& area = catalog.province_profiles[p].area_key;
	if(!catalog.states.contains(area + "|" + std::to_string(country))) return false;
	const auto capital = catalog.countries[country].capital;
	if(capital && capital < catalog.province_profiles.size() && catalog.province_profiles[capital].area_key == area) return false;
	return preview_scripted_function_province(catalog, "can_abandon_state", p, country, nullptr);
}
inline bool preview_abandon_state(preview_catalog& catalog, unsigned country, uint16_t p) {
	if(!preview_can_abandon_state(catalog, country, p)) return false;
	catalog.states.erase(catalog.province_profiles[p].area_key + "|" + std::to_string(country));
	return true;
}
}
}
