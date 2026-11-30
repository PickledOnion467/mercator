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
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		if(!preview_owned_land(catalog, p)) continue;
		catalog.states.insert_or_assign(catalog.province_profiles[p].area_key + "|" + std::to_string(catalog.owners[p]), true);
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
// (a value under 0.01 is dropped), times 1 + global_institution_spread (+ institution_spread_from_true_faith when the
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
// The year tick (FUN_14075e260): each institution not yet spawned tries the owned provinces in a random order; the
// first whose can_start holds and that passes rand % 100 < start_chance (FUN_140852b30) gets it at 100. Its on_start
// event fires for the province's owner (queued when that is the player). Not ported: a spawn at historical_start_province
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
			if(!def.on_start.empty() && catalog.owners[p] == catalog.player)
				catalog.pending_events.push_back({def.on_start, 0, p, catalog.today});
			break;
		}
	}
}
}
}
