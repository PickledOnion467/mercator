#pragma once
// Colonisation (docs/EU4_AI_TRACE.md "Colonisation, mapped").
//
// - Range (FUN_1403518f0, DISTANCE_TO_COLONY): the distance from the country's nearest coastal province with a port
//   that it owns, controls and cores (+0x958 & 0x10, +0x550, core list +0x490; not blockaded, +0x958 & 0x40) must be
//   within its colonial range (FUN_140350150: the technology's range x (1 + the percentage range modifier)). The ports of colonial subjects (+0x1a18, flag
//   +0x145) also count (not modelled) and so does the capital's area case (+0x338, not identified).
// - The colonist (vtable 141c4b5f0, update FUN_140254df0) travels FUN_140352c10 days: COLONIST_TIME (0.3) x (distance
//   + 1) x max(0.1, 1 + envoy_travel_time (modifier 0xb9)) + 1, then founds the colony with INITIAL_REGULAR_COLONY (10) settlers.
// - Each month (FUN_1409f35c0, the province update): + a twelfth of the yearly colonial growth (FUN_1409f8720: global_colonial_growth,
//   which holds the technologies', + local_colonial_growth; taken at full colonial maintenance, the setting +0xe14 at
//   1000, so neither the split nor COLONIAL_GROWTH_PENALTY applies), and while the colonist works a roll (% 1000) below
//   the settler chance (colonist_placement_chance) adds REGULAR_COLONY_GROWTH (25). At 1,000 settlers the province is
//   the colonist's country's (FUN_140a09410), with its core and, by
//   USE_COLONIZER_RELIGION_ON_COLONY_COMPLETION_WITH_COLONIST, its religion.
// Not traced, each noted in the report: the AI's choice of target (taken: the nearest province in range), discovery
// beyond the history's discovered_by, the land next to owned provinces and the coast for countries with may_explore
// (explorers are not modelled), the natives (size,
// ferocity, uprisings), the colony's monthly cost, and ownership while the colony grows (Mercator hands the province
// over at completion).
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"
#include "eu4_preview_cores.hpp"
#include "eu4_preview_discovery.hpp"
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace extension {
namespace {
// A colonial nation's culture or religion (FUN_140485090, FUN_1404853c0): the commonest among its provinces of those
// that occur on the overlord's capital's continent (+0x560), ties to the later definition; else the overlord's own.
inline std::string preview_colonial_pick(preview_catalog const& catalog, unsigned overlord, std::vector<uint16_t> const& provinces, bool religion) {
	auto const& o = catalog.countries[overlord];
	const auto value = [&](uint16_t p) -> std::string const& {
		return religion ? catalog.province_profiles[p].religion_key : catalog.province_profiles[p].culture_key;
	};
	std::map<std::string, int> counts;
	for(const auto p : provinces) ++counts[value(p)];
	const uint32_t home = o.capital && o.capital < catalog.province_profiles.size() ? catalog.province_profiles[o.capital].continent : 0;
	std::string best = religion ? o.religion_key : o.culture_key;
	int best_count = 0;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
		if(!home || catalog.province_profiles[p].continent != home) continue;
		const auto found = counts.find(value(uint16_t(p)));
		if(found == counts.end() || found->second < 0 || found->first.empty()) continue;
		if(found->second > best_count) { best = found->first; best_count = found->second; }
		found->second = -found->second; // counted once
	}
	return best;
}
// A province a country holds in a colonial region (FUN_1403c8260): a city (a colony that has grown, +0x958 & 0x10)
// it owns and controls, overseas from its capital (FUN_1409fabe0: another continent; its landmass and
// OVERSEAS_DISTANCE parts are not modelled).
inline bool preview_crown_colony_province(preview_catalog const& catalog, unsigned c, uint16_t p) {
	return p < catalog.in_colonial_region.size() && catalog.in_colonial_region[p] && catalog.owners[p] == c &&
		p < catalog.controllers.size() && catalog.controllers[p] == c && preview_province_overseas(catalog, p, c);
}
// A new colonial nation's name (common/colonial_regions names): the first entry whose trigger holds for the overlord
// (its culture, tag, owned provinces) with [Root.GetName] / [Root.GetAdjective] the overlord's, e.g. "New France" or
// "French Canada". Empty when the region has none.
inline std::wstring preview_colonial_nation_name(preview_catalog const& catalog, unsigned overlord, std::string const& region) {
	const auto found = catalog.colonial_region_names.find(region);
	if(found == catalog.colonial_region_names.end()) return {};
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(auto const& entry : found->second) {
		if(entry.trigger && entry.document < catalog.event_documents.size() &&
				preview_eval_trigger(*catalog.event_documents[entry.document], entry.trigger, preview_trigger_scope{&catalog, overlord, year, 0, overlord}) != true)
			continue;
		return preview_event_text(catalog, entry.key, overlord);
	}
	return {};
}
// The overlord's modifiers for a subject type (modifier_overlord, e.g. crown_colony_overlord), added (sign 1) or taken away (-1).
inline void preview_apply_overlord_modifiers(preview_catalog& catalog, unsigned overlord, std::string const& type, double sign) {
	const auto names = catalog.subject_overlord_modifiers.find(type);
	if(names == catalog.subject_overlord_modifiers.end()) return;
	for(auto const& name : names->second)
		if(const auto found = catalog.named_modifiers.find(name); found != catalog.named_modifiers.end())
			for(auto const& [key, value] : found->second) catalog.countries[overlord].start_modifiers[key] += sign * value;
}
// A colonial nation's subject type changed (NewColonialCountryPopup's subject_types, change_colonial_type): the subject's
// and the overlord's modifiers for the old type go and the new type's come, and the overlord's subject list shows it.
inline bool preview_change_colonial_type(preview_catalog& catalog, unsigned nation, std::string const& type) {
	if(nation >= catalog.countries.size() || std::ranges::find(catalog.colonial_subject_types, type) == catalog.colonial_subject_types.end()) return false;
	auto& s = catalog.countries[nation];
	const unsigned overlord = s.overlord;
	if(!overlord || overlord >= catalog.countries.size() || s.subject_type == type) return false;
	if(const auto old = catalog.subject_types.find(s.subject_type); old != catalog.subject_types.end())
		for(auto const& [key, value] : old->second.modifiers) s.start_modifiers[key] -= value;
	preview_apply_overlord_modifiers(catalog, overlord, s.subject_type, -1.0);
	s.subject_type = type;
	const auto info = catalog.subject_types.find(type);
	if(info != catalog.subject_types.end())
		for(auto const& [key, value] : info->second.modifiers) s.start_modifiers[key] += value;
	preview_apply_overlord_modifiers(catalog, overlord, type, 1.0);
	auto& o = catalog.countries[overlord];
	for(size_t k = 0; k < o.subjects.size(); ++k)
		if(o.subjects[k].first == nation) {
			o.subjects[k].second = info == catalog.subject_types.end() ? preview_script_text(type) : info->second.title;
			if(k < o.subject_sprites.size()) o.subject_sprites[k] = info == catalog.subject_types.end() ? std::string{} : info->second.sprite;
		}
	return true;
}
// Colonial nations (FUN_1403c8260, for each country whose capital is not in a colonial region): its provinces in
// each colonial region go to its colonial nation there; with none, once it has more than MAX_CROWN_COLONIES (4) cored
// ones a colonial nation is made of them (FUN_140483c70 -> FUN_140481050, type 1): the first dormant tag, a
// republic with crown_colony_government, rank 1, colonial_ideas, the overlord's technology, the culture and religion
// above, the cores moved from the overlord, the capital its most developed province, a crown_colony subject.
// Returns the provinces that changed owner (owners set; the caller redraws them).
inline std::vector<uint16_t> preview_colonial_nations_month(preview_catalog& catalog) {
	static const bool debug = std::getenv("MERCATOR_AI_COLONY_DEBUG") != nullptr;
	std::vector<uint16_t> changed;
	if(catalog.colonial_nation_slots.empty()) return changed;
	const size_t n = std::min({catalog.owners.size(), catalog.province_profiles.size(), catalog.in_colonial_region.size()});
	const size_t countries = catalog.colonial_nation_slots.front();
	std::vector<std::map<std::string, std::vector<uint16_t>>> held(countries);
	for(size_t p = 1; p < n; ++p) {
		const unsigned c = catalog.owners[p];
		if(!c || c >= countries || !preview_crown_colony_province(catalog, c, uint16_t(p))) continue;
		held[c][catalog.colonial_region_key[p]].push_back(uint16_t(p));
	}
	const auto move = [&](uint16_t p, unsigned from, unsigned to) {
		catalog.owners[p] = to;
		catalog.controllers[p] = to;
		auto& cores = catalog.province_profiles[p].core_countries;
		if(const auto had = std::ranges::find(cores, from); had != cores.end()) {
			cores.erase(had);
			if(std::ranges::find(cores, to) == cores.end()) cores.push_back(to);
		}
		changed.push_back(p);
	};
	for(unsigned c = 1; c < countries; ++c) {
		if(held[c].empty()) continue;
		auto& o = catalog.countries[c];
		if(o.capital && o.capital < n && catalog.in_colonial_region[o.capital]) continue;
		for(auto const& [region, provinces] : held[c]) {
			unsigned nation = 0;
			for(const auto slot : catalog.colonial_nation_slots)
				if(catalog.countries[slot].owned && catalog.countries[slot].overlord == c && catalog.countries[slot].colonial_nation_region == region) { nation = slot; break; }
			if(nation) {
				for(const auto p : provinces) move(p, c, nation);
				continue;
			}
			const int cored = int(std::ranges::count_if(provinces, [&](uint16_t p) { return preview_has_core(catalog, p, c); }));
			if(cored <= catalog.defines.get("NCountry.MAX_CROWN_COLONIES", 4.0)) continue;
			for(const auto slot : catalog.colonial_nation_slots)
				if(!catalog.countries[slot].owned && std::ranges::none_of(changed, [&](uint16_t p) { return catalog.owners[p] == slot; })) { nation = slot; break; }
			if(!nation) continue;
			auto& k = catalog.countries[nation];
			preview_country fresh;
			fresh.tag = k.tag;
			fresh.start_tag = k.start_tag; // the slot's stable keys survive its reuse (Harbor #378)
			fresh.mission_start_tag = k.mission_start_tag;
			fresh.label = fresh.name = k.name;
			fresh.nation = k.nation;
			k = std::move(fresh);
			k.colonial_nation_region = region;
			k.color = o.color;
			k.technology_group_key = o.technology_group_key;
			k.technology_group = o.technology_group;
			k.technology_level = o.technology_level;
			k.tech = o.tech;
			k.culture_key = preview_colonial_pick(catalog, c, provinces, false);
			k.culture_group_key = catalog.culture_group_of(k.culture_key);
			k.religion_key = preview_colonial_pick(catalog, c, provinces, true);
			k.religion_group_key = catalog.religion_group_of(k.religion_key);
			k.government_key = "republic";
			k.gov_republic = true;
			k.rank = 1;
			for(auto const& [key, value] : catalog.country_base_values) k.start_modifiers[key] += value;
			for(size_t tree = 0; tree < 3; ++tree)
				for(size_t lvl = 0; lvl <= size_t(std::max(0, int(k.tech[tree]))) && lvl < catalog.technologies[tree].size(); ++lvl)
					for(auto const& [key, value] : catalog.technologies[tree][lvl].modifiers) k.start_modifiers[key] += value;
			for(auto const& [key, value] : catalog.colonial_nation_start) k.start_modifiers[key] += value;
			for(auto const& [key, value] : catalog.colonial_nation_traditions) k.start_modifiers[key] += value;
			k.national_idea_modifiers = catalog.colonial_nation_ideas;
			for(auto [field, key] : {std::pair{&k.diplomats, "diplomats"}, std::pair{&k.missionaries, "missionaries"},
					std::pair{&k.colonists, "colonists"}, std::pair{&k.merchants, "merchants"}})
				if(const auto found = k.start_modifiers.find(key); found != k.start_modifiers.end()) *field += found->second;
			// The capital: the most developed province, starting from the last (FUN_140a0d180).
			uint16_t capital = provinces.back();
			const auto development = [&](uint16_t p) { auto const& d = catalog.province_profiles[p].development; return d[0] + d[1] + d[2]; };
			for(const auto p : provinces) if(development(p) > development(capital)) capital = p;
			k.capital = capital;
			k.start_capital.clear();
			const std::string type = catalog.subject_types.contains("crown_colony") ? "crown_colony" : "colony";
			preview_make_subject(catalog, c, nation, type);
			if(catalog.subject_overlord_modifiers.contains(type)) preview_apply_overlord_modifiers(catalog, c, type, 1.0);
			else if(const auto found = catalog.named_modifiers.find("crown_colony_overlord"); found != catalog.named_modifiers.end())
				for(auto const& [key, value] : found->second) catalog.countries[c].start_modifiers[key] += value;
			if(const auto name = preview_colonial_nation_name(catalog, c, region); !name.empty()) k.name = k.label = k.adjective = name;
			if(preview_human(catalog, c, catalog.player)) catalog.new_colonial_popups.push_back(nation);
			for(const auto p : provinces) move(p, c, nation);
			if(debug) std::fprintf(stderr, "ai colonial nation %s of %s in %s: %zu provinces\n", k.tag.c_str(), o.tag.c_str(), region.c_str(), provinces.size());
		}
	}
	if(!changed.empty()) for(unsigned c = 1; c < countries; ++c) if(!held[c].empty()) preview_drop_stale_states(catalog, c);
	return changed;
}
// A colony's monthly upkeep (FUN_14034b7a0, COLONY_MAINTENANCE_COST; the expense line FUN_14036a540 [1] at full
// colonial maintenance): for the n-th colony in progress (settlers, not yet a city), COLONIAL_MAINTENANCE_FACTOR (8)
// x 3 x (1 + (n - colonists)^2 past the colonist count) x (1 + colony_cost_modifier (0x25f) +
// local_colony_cost_modifier (0x260)) / 12. Not modelled: the term for a colony with natives (country modifier 0x177)
// and the local modifier (no province source in Mercator).
inline double preview_colony_upkeep(preview_catalog const& catalog, preview_country const& k, int n) {
	const int colonists = int(std::floor(preview_country_modifier(k, "colonists") + 1e-9));
	const double over = n > colonists ? double(n - colonists) : 0.0;
	const double factor = std::max(0.0, 1.0 + over * over);
	return catalog.defines.get("NEconomy.COLONIAL_MAINTENANCE_FACTOR", 8.0) * 3.0 * factor * (1.0 + preview_country_modifier(k, "colony_cost_modifier")) / 12.0;
}
// The AI's colony budget line (FUN_140122180, line 2 of the monthly budget FUN_140122790), its maximum: min(colonists
// x COLONIAL_MAINTENANCE_FACTOR x 3 / 12 x 1.2, COLONY_BUDGET_FRACTION (0.4) x the income term), x 1.5 on the income
// side for a colonial nation. The income term (FUN_14011f0e0) is last month's income (tax, production, gold, trade
// here; tariffs, vassals and the other included slots are not in Mercator's monthly figures) less loan interest
// (FUN_14036a540 [6]); its other two subtracted lines (+0x810, +0x814) are not identified. The surplus distribution
// (FUN_140123ae0) is taken to fill the line to its maximum.
inline double preview_colony_budget(preview_catalog const& catalog, unsigned c) {
	auto const& k = catalog.countries[c];
	double income = k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold +
		(c < catalog.country_trade_income.size() ? catalog.country_trade_income[c] : 0.0);
	for(auto const& loan : k.military.loans) income -= loan.amount * loan.interest / 100.0 / 12.0;
	income = std::max(0.0, income);
	double share = catalog.defines.get("NAI.COLONY_BUDGET_FRACTION", 0.4) * income;
	if(!k.colonial_nation_region.empty()) share *= 1.5;
	const int colonists = int(std::floor(preview_country_modifier(k, "colonists") + 1e-9));
	return std::min(colonists * catalog.defines.get("NEconomy.COLONIAL_MAINTENANCE_FACTOR", 8.0) * 3.0 / 12.0 * 1.2, share);
}
// The month's colonisation. Returns the provinces that changed owner.
// The discovery dates of the colonisable provinces (unowned land), monthly: each technology group's and religion's first
// day, from the countries that know the province themselves (preview_knows_province without the spread), and the cross
// update of FUN_140a0b2c0 / FUN_1409d5450: a country reached through its group gives its religion that day, one
// reached through its religion gives its group that day.
inline void preview_discovery_month(preview_catalog& catalog) {
	const size_t n = std::min({catalog.owners.size(), catalog.province_profiles.size(), catalog.water_province.size(), catalog.impassable.size()});
	catalog.discovery_group_day.resize(n);
	catalog.discovery_religion_day.resize(n);
	const int today = int(catalog.today);
	std::vector<unsigned> living;
	for(unsigned c = 1; c < catalog.countries.size(); ++c) if(catalog.countries[c].owned) living.push_back(c);
	std::vector<char> explores(catalog.countries.size(), 0);
	for(const auto c : living) explores[c] = preview_country_modifier(catalog.countries[c], "may_explore") > 0;
	// The living countries' technology groups and religions, numbered: whether a province's tables hold each is looked up
	// once a province, then kept as they fill, instead of two string lookups for every country.
	std::vector<std::string const*> group_names, religion_names;
	std::vector<uint16_t> group_of(catalog.countries.size(), 0), religion_of(catalog.countries.size(), 0);
	const auto number_of = [](std::vector<std::string const*>& names, std::string const& name) {
		const auto at = std::ranges::find_if(names, [&](auto const* n) { return *n == name; });
		if(at != names.end()) return uint16_t(at - names.begin());
		names.push_back(&name);
		return uint16_t(names.size() - 1);
	};
	for(const auto c : living) {
		group_of[c] = number_of(group_names, catalog.countries[c].technology_group_key);
		religion_of[c] = number_of(religion_names, catalog.countries[c].religion_key);
	}
	std::vector<char> has_group(group_names.size()), has_religion(religion_names.size());
	for(size_t p = 1; p < n; ++p) {
		if(catalog.owners[p] || catalog.water_province[p] || catalog.impassable[p]) continue;
		auto& groups = catalog.discovery_group_day[p];
		auto& religions = catalog.discovery_religion_day[p];
		for(size_t i = 0; i < group_names.size(); ++i) has_group[i] = groups.contains(*group_names[i]);
		for(size_t i = 0; i < religion_names.size(); ++i) has_religion[i] = religions.contains(*religion_names[i]);
		for(const auto c : living) {
			auto const& k = catalog.countries[c];
			if(k.technology_group_key.empty()) continue;
			if(has_group[group_of[c]] && (k.religion_key.empty() || has_religion[religion_of[c]])) continue;
			const bool own = std::ranges::any_of(catalog.province_profiles[p].discovered_by, [&](auto const& who) { return who == k.tag || who == k.technology_group_key; }) ||
				(catalog.province_profiles[p].coastal && explores[c]) ||
				(p < catalog.neighbors.size() && std::ranges::any_of(catalog.neighbors[p], [&](uint16_t q) { return q < catalog.owners.size() && catalog.owners[q] == c; }));
			if(!own && !preview_discovery_spread(catalog, k, uint16_t(p))) continue;
			groups.try_emplace(k.technology_group_key, today);
			has_group[group_of[c]] = 1;
			if(!k.religion_key.empty()) { religions.try_emplace(k.religion_key, today); has_religion[religion_of[c]] = 1; }
		}
	}
}
// The ports a country's colonial range counts from (FUN_1403518f0): coastal provinces it owns, controls and cores, not
// blockaded, and those of its colonial subjects (+0x1a18 with the colonial flag +0x145).
inline std::vector<uint16_t> preview_colony_ports(preview_catalog const& catalog, unsigned c) {
	const size_t n = std::min({catalog.owners.size(), catalog.province_profiles.size(), catalog.water_province.size(), catalog.impassable.size()});
	std::vector<uint16_t> ports;
	for(size_t p = 1; p < n; ++p) {
		const unsigned o = catalog.owners[p];
		if(!o || o >= catalog.countries.size()) continue;
		auto const& owner = catalog.countries[o];
		const bool colonial_subject = owner.overlord == c && (owner.subject_type == "colony" || owner.subject_type == "crown_colony" ||
			owner.subject_type == "private_enterprise" || owner.subject_type == "self_governing_colony");
		if((o == c || colonial_subject) && p < catalog.controllers.size() && catalog.controllers[p] == o && catalog.province_profiles[p].coastal &&
				std::ranges::find(catalog.province_profiles[p].core_countries, o) != catalog.province_profiles[p].core_countries.end() &&
				!(p < catalog.province_blockaded.size() && catalog.province_blockaded[p]))
			ports.push_back(uint16_t(p));
	}
	return ports;
}
// FUN_140350150: the technology's range (the dip levels' `range`, which add up) x (1 + modifier 0x79, the percentage
// `range` of ideas and policies, which start_modifiers holds together with the technology's).
inline double preview_colonial_range(preview_catalog const& catalog, preview_country const& k) {
	double tech_range = 0;
	for(size_t i = 0; i <= size_t(k.tech[1]) && i < catalog.technologies[1].size(); ++i)
		for(auto const& [name, value] : catalog.technologies[1][i].modifiers) if(name == "range") tech_range += value;
	return int(tech_range) * (1000 + int(std::lround((preview_country_modifier(k, "range") - tech_range) * 1000.0))) / 1000;
}
inline int preview_free_colonists(preview_catalog const& catalog, unsigned c) {
	const int colonists = int(std::floor(preview_country_modifier(catalog.countries[c], "colonists") + 1e-9));
	return colonists - int(std::ranges::count_if(catalog.colonies, [&](auto const& col) { return col.owner == c; }));
}
// Why the country may not send a colonist to province p ("" when it may; EU4's key, or Mercator's text in brackets):
// an unowned land province with no colony under way, known to the country, a free colonist, and within the colonial
// range of its ports (the distance in `distance`). The rule that the province must be coastal or next to one of the
// country's own (NOCOLONISENONCITYADJACENT) is not applied, as in the AI's choice.
inline std::string preview_send_colonist_refusal(preview_catalog const& catalog, unsigned c, uint16_t p, glm::vec2 map_size, double* distance = nullptr) {
	if(!c || c >= catalog.countries.size() || !catalog.countries[c].owned) return "[no country]";
	if(p == 0 || p >= catalog.owners.size() || p >= catalog.water_province.size() || p >= catalog.impassable.size() || catalog.owners[p] ||
			catalog.water_province[p] || catalog.impassable[p])
		return "[not colonisable]";
	if(std::ranges::any_of(catalog.colonies, [&](auto const& col) { return col.province == p && col.owner; })) return "NOSF_ALREADY_COLONISED";
	if(!preview_knows_province(catalog, c, p)) return "[not discovered]";
	if(preview_free_colonists(catalog, c) < 1) return "NOCOLONISTS";
	const auto ports = preview_colony_ports(catalog, c);
	double d = 1e30;
	for(const auto q : ports) d = std::min(d, double(preview_province_distance(catalog, q, p, map_size)));
	if(distance) *distance = d;
	if(ports.empty() || d > preview_colonial_range(catalog, catalog.countries[c])) return "COLONIAL_RANGE";
	if(std::string const* failed = nullptr; !preview_scripted_function_province(catalog, "can_colonize_province", p, c, &failed))
		return failed && !failed->empty() ? *failed : "[can_colonize_province]";
	return {};
}
// The colonist's travel in days (FUN_140352c10: COLONIST_TIME (0.3) x (distance + 1) x max(0.1, 1 + envoy_travel_time) + 1).
// Colonists on their way arrive day by day (Harbor #351: EU4 settled a colonist sent 2 March with 12 days' travel on
// 14 March, so the 1 April tick found 10 settlers grown to 13.333): the colony starts with
// NCountry.INITIAL_REGULAR_COLONY settlers on its arrival day and grows from the next month tick.
inline void preview_colonists_day(preview_catalog& catalog) {
	for(auto& col : catalog.colonies)
		if(col.travel_days > 0 && --col.travel_days == 0)
			col.settlers = int(std::lround(catalog.defines.get("NCountry.INITIAL_REGULAR_COLONY", 10.0) * 1000.0));
}
inline int preview_colonist_travel_days(preview_catalog const& catalog, unsigned c, double distance) {
	const double speed = std::max(0.1, 1.0 + preview_country_modifier(catalog.countries[c], "envoy_travel_time"));
	return int(0.3 * (distance + 1.0) * speed) + 1;
}
// Sends a colonist (the colonist's travel, FUN_140352c10: COLONIST_TIME (0.3) x (distance + 1) x max(0.1, 1 +
// envoy_travel_time) + 1 days); the monthly update founds and grows the colony as the AI's.
inline bool preview_send_colonist(preview_catalog& catalog, unsigned c, uint16_t p, glm::vec2 map_size) {
	double distance = 0;
	if(!preview_send_colonist_refusal(catalog, c, p, map_size, &distance).empty()) return false;
	catalog.colonies.push_back({p, c, preview_colonist_travel_days(catalog, c, distance), 0});
	return true;
}
inline std::vector<uint16_t> preview_ai_colonies_month(preview_catalog& catalog, unsigned player, glm::vec2 map_size, std::mt19937& dice) {
	static const bool debug = std::getenv("MERCATOR_AI_COLONY_DEBUG") != nullptr;
	std::vector<uint16_t> changed;
	const size_t n = std::min({catalog.owners.size(), catalog.province_profiles.size(), catalog.water_province.size(), catalog.impassable.size()});
	preview_discovery_month(catalog);
	// Upkeep, paid monthly from the treasury (expense slot 9, colonists).
	{
		std::vector<int> nth(catalog.countries.size(), 0);
		for(auto const& col : catalog.colonies) {
			if(col.owner >= catalog.countries.size() || col.travel_days > 0 || col.settlers <= 0) continue;
			auto& k = catalog.countries[col.owner];
			const double cost = preview_colony_upkeep(catalog, k, ++nth[col.owner]);
			k.military.treasury -= cost;
			k.military.expense_book[9] += cost;
		}
	}
	// Colonies grow.
	for(auto& col : catalog.colonies) {
		if(col.owner >= catalog.countries.size() || !catalog.countries[col.owner].owned || catalog.owners[col.province]) { col.owner = 0; continue; }
		auto const& k = catalog.countries[col.owner];
		if(col.travel_days > 0) continue; // still on the way (preview_colonists_day)
		// The growth is yearly: FUN_1409f8720 returns total x 1000 / 12000 a month (Harbor #345: EU4 grew a colony
		// 54.583 -> 57.916 -> 61.249, a twelfth of 40 a month, where adding the whole year each month gave +25).
		col.settlers += int(std::lround(preview_country_modifier(k, "global_colonial_growth") * 1000.0)) / 12;
		const int chance = int(std::lround(preview_country_modifier(k, "colonist_placement_chance") * 1000.0));
		if(int(dice() % 1000) < chance) col.settlers += int(std::lround(catalog.defines.get("NCountry.REGULAR_COLONY_GROWTH", 25.0) * 1000.0));
		col.settlers = std::clamp(col.settlers, 0, 1000000);
		if(col.settlers >= 999999) {
			const uint16_t p = col.province;
			catalog.owners[p] = col.owner;
			if(p < catalog.controllers.size()) catalog.controllers[p] = col.owner;
			auto& profile = catalog.province_profiles[p];
			if(std::ranges::find(profile.core_countries, col.owner) == profile.core_countries.end()) profile.core_countries.push_back(col.owner);
			profile.religion_key = k.religion_key;
			if(profile.culture_key.empty()) profile.culture_key = k.culture_key;
			profile.native_size = 0;
			changed.push_back(p);
			if(debug) std::fprintf(stderr, "ai colony %s %u done\n", k.tag.c_str(), unsigned(p));
			col.owner = 0;
		}
	}
	std::erase_if(catalog.colonies, [](auto const& col) { return col.owner == 0; });
	// AI countries with a free colonist send it to the nearest province in range.
	std::vector<uint8_t> taken(n, 0);
	for(auto const& col : catalog.colonies) taken[col.province] = 1;
	for(unsigned c = 1; c < catalog.countries.size(); ++c) {
		auto const& k = catalog.countries[c];
		if(preview_human(catalog, c, player) || c == catalog.rolled_player || !k.owned) continue;
		const int colonists = int(std::floor(preview_country_modifier(k, "colonists") + 1e-9));
		if(colonists < 1) continue;
		const int busy = int(std::ranges::count_if(catalog.colonies, [&](auto const& col) { return col.owner == c; }));
		if(busy >= colonists) continue;
		// The plan (FUN_1401b44b0) sends a colonist only while the upkeep with one more colony stays below the colony
		// budget line (+0x438).
		{
			double upkeep = 0;
			for(int i = 1; i <= busy + 1; ++i) upkeep += preview_colony_upkeep(catalog, k, i);
			if(preview_colony_budget(catalog, c) <= upkeep) {
				if(debug && catalog.today % 365 < 30) std::fprintf(stderr, "ai colony budget %s budget %.2f upkeep %.2f busy %d\n", k.tag.c_str(), preview_colony_budget(catalog, c), upkeep, busy);
				continue;
			}
		}
		// The range counts from the country's ports and from its colonial subjects' (preview_colony_ports).
		const auto ports = preview_colony_ports(catalog, c);
		if(ports.empty()) continue;
		const double range = preview_colonial_range(catalog, k);
		uint16_t best = 0;
		double best_distance = 0;
		for(size_t p = 1; p < n; ++p) {
			if(catalog.owners[p] || taken[p] || catalog.water_province[p] || catalog.impassable[p]) continue;
			if(!preview_knows_province(catalog, c, uint16_t(p))) continue;
			double d = 1e30;
			for(const auto q : ports) d = std::min(d, double(preview_province_distance(catalog, q, uint16_t(p), map_size)));
			if(d > range) continue;
			if(!best || d < best_distance) { best = uint16_t(p); best_distance = d; }
		}
		if(!best) {
			if(debug && catalog.today % 365 < 30) {
				double known = 1e30, unknown = 1e30; unsigned unknown_id = 0;
				for(size_t p = 1; p < n; ++p) {
					if(catalog.owners[p] || taken[p] || catalog.water_province[p] || catalog.impassable[p]) continue;
					double d = 1e30;
					for(const auto q : ports) d = std::min(d, double(preview_province_distance(catalog, q, uint16_t(p), map_size)));
					if(preview_knows_province(catalog, c, uint16_t(p))) known = std::min(known, d);
					else if(d < unknown) { unknown = d; unknown_id = catalog.province_profiles[p].original_id; }
				}
				std::fprintf(stderr, "ai colony none %s ports %zu range %.0f nearest known %.0f unknown %.0f (%u) colonists %d explore %d\n", k.tag.c_str(), ports.size(), range, known, unknown, unknown_id, colonists, int(preview_country_modifier(k, "may_explore") > 0));
			}
			continue;
		}
		const double speed = std::max(0.1, 1.0 + preview_country_modifier(k, "envoy_travel_time"));
		catalog.colonies.push_back({best, c, int(0.3 * (best_distance + 1.0) * speed) + 1, 0});
		taken[best] = 1;
		if(debug) std::fprintf(stderr, "ai colony %s %u start distance %.0f range %.0f\n", k.tag.c_str(), unsigned(best), best_distance, range);
	}
	return changed;
}
}
}
