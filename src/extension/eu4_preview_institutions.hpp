#pragma once
// Institutions: presence in provinces, spawning and spread (eu4.exe). See docs/EU4_DECOMPILED_RULES.md, "Institutions".
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <random>

namespace extension {
namespace {
inline int preview_calendar_year(preview_catalog const& catalog) {
	const int days = catalog.start_days + int(catalog.today);
	return days >= 0 ? days / 365 : -((-days + 364) / 365);
}
inline bool preview_owned_land(preview_catalog const& catalog, size_t p) {
	return p < catalog.owners.size() && catalog.owners[p] && p < catalog.province_profiles.size() &&
		catalog.province_profiles[p].kind == preview_province_kind::land;
}
// The start's states: every owned area is a state of its owner (the 1444 save's map_area_data lists a state for nearly
// every country and area it owns). EU4 has them from the setup, so the paused start screen's state view already reads
// CAPITAL_STATE_OF / STATE_OF (FUN_141350e10); the preview registers them when the player takes a country, and again
// (idempotently) with the start's institutions.
inline void preview_start_states(preview_catalog& catalog) {
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		if(!preview_owned_land(catalog, p)) continue;
		catalog.states.insert_or_assign(catalog.province_profiles[p].area_key + "|" + std::to_string(catalog.owners[p]), true);
	}
}
// The start: each institution's `history` trigger in every owned province's scope; where it holds the institution is
// present at 100 and counts as spawned. Every owned area is a state of its owner (the 1444 save's map_area_data lists a
// state for nearly every country and area it owns).
inline void preview_start_institutions(preview_catalog& catalog) {
	if(catalog.institutions_started) return;
	catalog.institutions_started = true;
	const size_t count = catalog.institutions.size();
	catalog.province_institutions.assign(catalog.province_profiles.size(), std::vector<float>(count, 0.f));
	catalog.institution_spawned.assign(count, 0);
	catalog.institution_origin.assign(count, 0);
	const int year = preview_calendar_year(catalog);
	preview_start_states(catalog);
	// The countries' embraced institutions (from the history at the import) give their bonus modifiers.
	for(auto& c : catalog.countries)
		for(auto const& key : c.institutions)
			if(const auto at = std::ranges::find(catalog.institution_keys, key); at != catalog.institution_keys.end())
				for(auto const& [name, value] : catalog.institutions[size_t(at - catalog.institution_keys.begin())].bonus) c.start_modifiers[name] += value;
	// At the game's setup (FUN_14074c320), an institution has spawned when (the months from its historical_start_date to
	// the start date) / 12, truncated towards zero, is 0 or more: from 11 months before that date on. Its origin is
	// historical_start_province. (In 1444 none has: renaissance's date is 1450.1.1.)
	const auto month_of = [](int days) {
		static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
		const int year = days / 365, of_year = days % 365;
		int month = 0;
		while(month < 11 && of_year >= before[size_t(month + 1)]) ++month;
		return year * 12 + month;
	};
	for(size_t k = 0; k < count; ++k) {
		auto const& def = catalog.institutions[k];
		if(def.historical_start_days == INT_MAX || (month_of(catalog.start_days) - month_of(def.historical_start_days)) / 12 < 0) continue;
		catalog.institution_spawned[k] = 1;
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
			if(catalog.province_profiles[p].original_id == def.historical_start_province) { catalog.institution_origin[k] = uint16_t(p); break; }
	}
	for(size_t k = 0; k < count; ++k) {
		auto const& def = catalog.institutions[k];
		if(!def.history) continue;
		auto const& doc = *catalog.event_documents[def.document];
		for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
			if(!preview_owned_land(catalog, p)) continue;
			if(preview_eval_trigger(doc, def.history, {&catalog, catalog.owners[p], year, uint16_t(p)}) == true) {
				catalog.province_institutions[p][k] = 100.f;
				catalog.institution_spawned[k] = 1;
			}
		}
	}
}
// The modifiers of an embracement_speed `modifier` block: its conditions (factor, scale and potential aside) all hold.
inline std::optional<bool> preview_speed_conditions(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope) {
	bool undecided = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		auto const& key = doc.nodes[child].key;
		if(key == "factor" || key == "scale" || key == "potential") continue;
		const auto holds = preview_eval_trigger_node(doc, child, scope);
		if(holds == false) return false;
		if(!holds) undecided = true;
	}
	return undecided ? std::nullopt : std::optional<bool>(true);
}
// The yearly speed of an institution in a province (FUN_140854740): the sum of the embracement_speed modifiers whose
// potential (when given) and conditions hold, each `factor` times the province's development when `scale = yes`
// (a value under 0.01 is dropped), times 1 + local_institution_spread + global_institution_spread (+ institution_spread_from_true_faith when the
// province has its owner's religion). An undecided condition does not count.
inline double preview_institution_speed(preview_catalog const& catalog, size_t k, uint16_t p, int year) {
	auto const& def = catalog.institutions[k];
	auto const& doc = *catalog.event_documents[def.document];
	const unsigned owner = catalog.owners[p];
	const preview_trigger_scope scope{&catalog, owner, year, p};
	auto const& profile = catalog.province_profiles[p];
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	double sum = 0;
	for(auto const& m : def.speed) {
		if(m.potential && preview_eval_trigger(doc, m.potential, scope) != true) continue;
		const double value = m.scale ? m.factor * development : m.factor;
		if(std::abs(value) < 0.01) continue;
		if(preview_speed_conditions(doc, m.block, scope) == true) sum += value;
	}
	auto const& c = catalog.countries[owner];
	double growth = preview_country_modifier(c, "global_institution_spread");
	if(profile.religion_key == c.religion_key) growth += preview_country_modifier(c, "institution_spread_from_true_faith");
	// local_institution_spread (modifier 0xd1, read from the province's modifiers at +0x998 and added to the global one):
	// here only the in_trade_company static modifier's term.
	if(p < catalog.in_trade_company.size() && catalog.in_trade_company[p])
		for(auto const& [key, value] : catalog.in_trade_company_modifiers)
			if(key == "local_institution_spread") growth += value;
	return sum * (1.0 + growth);
}
// The monthly province update (FUN_1409f35c0): every spawned institution below 100 in an owned province where its
// can_embrace holds grows by a twelfth of its yearly speed (FUN_140a28670 clamps to 0..100).
inline void preview_institutions_month(preview_catalog& catalog) {
	preview_start_institutions(catalog);
	const int year = preview_calendar_year(catalog);
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		if(!preview_owned_land(catalog, p)) continue;
		for(size_t k = 0; k < catalog.institutions.size(); ++k) {
			if(!catalog.institution_spawned[k] || catalog.province_institutions[p][k] >= 100.f) continue;
			auto const& def = catalog.institutions[k];
			if(def.can_embrace && preview_eval_trigger(*catalog.event_documents[def.document], def.can_embrace,
					{&catalog, catalog.owners[p], year, uint16_t(p)}) != true) continue;
			const double add = preview_institution_speed(catalog, k, uint16_t(p), year) / 12.0;
			catalog.province_institutions[p][k] = float(std::clamp(double(catalog.province_institutions[p][k]) + add, 0.0, 100.0));
		}
	}
}
// A province's development with its autonomy taken off, as the embrace rules count it (FUN_1402c71f0: autonomy is the
// larger of the local autonomy and the minimum, at most the maximum; min/max autonomy are not modelled).
inline double preview_embrace_development(preview_catalog const& catalog, size_t p) {
	auto const& profile = catalog.province_profiles[p];
	const double development = profile.development[0] + profile.development[1] + profile.development[2];
	return development * (1.0 - preview_effective_autonomy(catalog, p) / 100.0);
}
// The share of a country's development (autonomy taken off) in provinces where the institution is at 100 (FUN_1403f5510).
inline double preview_institution_share(preview_catalog const& catalog, unsigned country, size_t k) {
	double with = 0, total = 0;
	for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.province_institutions.size(); ++p) {
		if(catalog.owners[p] != country || !preview_owned_land(catalog, p)) continue;
		const double d = preview_embrace_development(catalog, p);
		total += d;
		if(catalog.province_institutions[p][k] >= 100.f) with += d;
	}
	return total > 0 ? with / total : 0.0;
}
// The cost of embracing (FUN_1403f6b50): EMBRACE_INSTITUTION_COST (2.5) x the development (autonomy taken off) of each
// owned province where the institution is below 100, x (1 + ADVISOR_COST_INCREASE_PER_YEAR (0.005, the define the game
// reads here) x the years since the start date's year), x (1 + embracement_cost); at least 1.
inline double preview_embrace_cost(preview_catalog const& catalog, unsigned country, size_t k) {
	double sum = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, country, catalog.province_profiles.size(), catalog.province_institutions.size()))
		if(catalog.owners[p] == country && preview_owned_land(catalog, p) && catalog.province_institutions[p][k] < 100.f)
			sum += catalog.defines.get("NCountry.EMBRACE_INSTITUTION_COST", 2.5) * preview_embrace_development(catalog, p);
	const int years = preview_calendar_year(catalog) - catalog.start_days / 365;
	const double cost = sum * (1.0 + catalog.defines.get("NCountry.ADVISOR_COST_INCREASE_PER_YEAR", 0.005) * years) * (1.0 + preview_country_modifier(catalog.countries[country], "embracement_cost"));
	return std::max(1.0, cost);
}
// Whether a country can embrace (FUN_1403f6340): the institution has spawned (INSTI_NOT_ACTIVE), at least 10% of its
// development has it at 100 (INSTI_NOT_ENOUGH_HOLD), and the treasury covers the cost (EMBRACE_INSTI_COST). The AI's
// embrace decision (FUN_14009d370) calls it with the treasury test off, since it may borrow the difference.
inline bool preview_can_embrace(preview_catalog const& catalog, unsigned country, size_t k, bool treasury = true) {
	if(!catalog.institutions_started || k >= catalog.institutions.size() || !catalog.institution_spawned[k]) return false;
	auto const& c = catalog.countries[country];
	if(std::ranges::find(c.institutions, catalog.institution_keys[k]) != c.institutions.end()) return false;
	if(preview_institution_share(catalog, country, k) < 0.1) return false;
	return !treasury || preview_embrace_cost(catalog, country, k) <= c.military.treasury;
}
// Embracing: the cost is paid, the institution joins the country's, its bonus modifiers apply and its `effect` runs.
inline bool preview_embrace_institution(preview_catalog& catalog, unsigned country, size_t k, std::mt19937* dice) {
	if(!preview_can_embrace(catalog, country, k)) return false;
	auto& c = catalog.countries[country];
	{ const double cost = preview_embrace_cost(catalog, country, k); c.military.treasury -= cost; c.military.expense_book[28] += cost; }
	c.institutions.push_back(catalog.institution_keys[k]);
	auto const& def = catalog.institutions[k];
	for(auto const& [name, value] : def.bonus) c.start_modifiers[name] += value;
	if(def.effect) {
		preview_effect_context ctx{&catalog, country, catalog.today, preview_calendar_year(catalog), &catalog.pending_events};
		ctx.random = dice;
		preview_run_effects(*catalog.event_documents[def.document], def.effect, ctx);
	}
	return true;
}
// The year tick (FUN_14075e260): each institution not yet spawned tries the owned provinces in a random order; the
// first whose can_start holds and that passes rand % 100 < start_chance (FUN_140852b30) gets it at 100. Its on_start
// event fires for the province's owner. Not ported: a spawn at historical_start_province
// on historical_start_date.
inline void preview_institutions_year(preview_catalog& catalog, std::mt19937& dice) {
	preview_start_institutions(catalog);
	const int year = preview_calendar_year(catalog);
	std::vector<uint16_t> provinces;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) if(preview_owned_land(catalog, p)) provinces.push_back(uint16_t(p));
	for(size_t k = 0; k < catalog.institutions.size(); ++k) {
		auto const& def = catalog.institutions[k];
		if(catalog.institution_spawned[k] || !def.can_start) continue;
		std::ranges::shuffle(provinces, dice);
		auto const& doc = *catalog.event_documents[def.document];
		for(const auto p : provinces) {
			if(preview_eval_trigger(doc, def.can_start, {&catalog, catalog.owners[p], year, p}) != true) continue;
			if(int(dice() >> 1) % 100 >= def.start_chance) continue;
			catalog.province_institutions[p][k] = 100.f;
			catalog.institution_spawned[k] = 1;
			catalog.institution_origin[k] = p;
			if(!def.on_start.empty()) preview_queue_event(catalog, catalog.owners[p], def.on_start, 0, p, catalog.today);
			break;
		}
	}
}
}
}
