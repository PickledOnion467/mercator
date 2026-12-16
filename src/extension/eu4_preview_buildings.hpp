#pragma once
// Constructing buildings in a province.
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
inline preview_catalog::building_def const* preview_building(preview_catalog const& catalog, std::string_view key) {
	for(auto const& def : catalog.building_defs) if(def.key == key) return &def;
	return nullptr;
}
// Whether a country may start a building in a province: it owns it; the technology allowing it is reached; it is not
// built, under way or superseded (a built building that makes it obsolete); a port where the building needs one; a
// manufactory only for the province's trade good and only one; and a free building slot unless it upgrades one.
inline bool preview_can_build(preview_catalog const& catalog, uint16_t p, unsigned country, size_t b) {
	if(b >= catalog.building_defs.size() || p >= catalog.owners.size() || catalog.owners[p] != country || country >= catalog.countries.size()) return false;
	if(preview_missionary_at(catalog, p)) return false; // one action at a time (FUN_140a1baf0: BUILDING_BLOCKED_BY_MISSIONARY)
	auto const& def = catalog.building_defs[b];
	auto const& c = catalog.countries[country];
	auto const& profile = catalog.province_profiles[p];
	if(def.unlock_tree < 0 || c.tech[size_t(def.unlock_tree)] < def.unlock_level || def.cost <= 0) return false;
	const auto built = [&](std::string_view key) { return std::ranges::find(profile.buildings, key) != profile.buildings.end(); };
	if(built(def.key)) return false;
	if(std::ranges::any_of(catalog.constructions, [&](auto const& k) { return k.province == p; })) return false; // one at a time
	for(auto const& key : profile.buildings)
		if(const auto* other = preview_building(catalog, key); other && other->make_obsolete == def.key) return false;
	if(def.needs_port && !profile.coastal) return false;
	if(def.build_trigger &&
		preview_eval_trigger(*catalog.event_documents[def.document], def.build_trigger, {&catalog, country, 1444, p}) != true) return false;
	if(!def.manufactory_goods.empty()) {
		if(std::ranges::find(def.manufactory_goods, profile.goods_key) == def.manufactory_goods.end()) return false;
		for(auto const& key : profile.buildings)
			if(const auto* other = preview_building(catalog, key); other && !other->manufactory_goods.empty()) return false;
	}
	const bool upgrade = !def.make_obsolete.empty() && built(def.make_obsolete);
	return upgrade || double(profile.buildings.size()) < double(profile.building_slots);
}
// Ducats to build: the building's cost x (1 + build_cost + the province's local_build_cost); months: its time x
// (1 + build_time + local_build_time). (Modifier indexes 6 to 9; the build command is not traced.)
inline double preview_building_cost(preview_catalog const& catalog, unsigned country, size_t b, uint16_t p = 0) {
	const double local = p && p < catalog.province_profiles.size() ? catalog.province_profiles[p].local_build_cost : 0.0;
	return std::floor(catalog.building_defs[b].cost * std::max(0.0, 1.0 + preview_country_modifier(catalog.countries[country], "build_cost") + local));
}
inline unsigned preview_building_months(preview_catalog const& catalog, unsigned country, size_t b, uint16_t p = 0) {
	const double local = p && p < catalog.province_profiles.size() ? catalog.province_profiles[p].local_build_time : 0.0;
	return unsigned(std::max(1.0, std::round(catalog.building_defs[b].months * (1.0 + preview_country_modifier(catalog.countries[country], "build_time") + local))));
}
inline bool preview_start_building(preview_catalog& catalog, uint16_t p, unsigned country, size_t b) {
	if(!preview_can_build(catalog, p, country, b)) return false;
	auto& c = catalog.countries[country];
	const double cost = preview_building_cost(catalog, country, b, p);
	if(c.military.treasury < cost) return false;
	c.military.treasury -= cost;
	// The ledger books a fort building (the fort flag +0x778, `influencing_fort`) as fort construction, slot 13, and
	// every other building in slot 14 (the saves' expense tables: docs/EU4_AI_TRACE.md "Where the AI builds forts").
	c.military.expense_book[catalog.building_defs[b].influencing_fort ? 13 : 14] += cost;
	catalog.constructions.push_back({p, uint16_t(b), uint16_t(preview_building_months(catalog, country, b, p)), country});
	return true;
}
// Adds or takes away a building's province modifiers in the per-province economy terms.
inline void preview_apply_building(preview_catalog& catalog, uint16_t p, preview_catalog::building_def const& def, double sign) {
	const auto value = [&](char const* key) {
		double total = 0;
		for(auto const& [name, amount] : def.modifiers) if(name == key) total += amount;
		return total * sign;
	};
	const auto old_manpower = [&] {
		double total = 0;
		for(auto const& key : catalog.province_profiles[p].buildings)
			if(const auto* other = preview_building(catalog, key))
				for(auto const& [name, amount] : other->modifiers) if(name == "local_manpower_modifier") total += amount;
		return total;
	};
	const double before = old_manpower();
	if(p < catalog.province_local_tax.size()) catalog.province_local_tax[p] += value("local_tax_modifier");
	if(p < catalog.province_local_manpower.size()) catalog.province_local_manpower[p] += value("local_manpower_modifier");
	if(p < catalog.province_local_efficiency.size()) catalog.province_local_efficiency[p] += value("local_production_efficiency");
	if(p < catalog.province_local_goods.size()) catalog.province_local_goods[p] += value("trade_goods_size_modifier");
	if(p < catalog.province_raw_goods.size()) catalog.province_raw_goods[p] += catalog.manufactory_goods_factor * value("trade_goods_size");
	if(p < catalog.province_land_forcelimit.size()) catalog.province_land_forcelimit[p] += value("land_forcelimit");
	if(p < catalog.province_naval_forcelimit.size()) catalog.province_naval_forcelimit[p] += value("naval_forcelimit");
	if(p < catalog.province_governing_local.size()) catalog.province_governing_local[p] += value("local_governing_cost");
	if(p < catalog.province_governing_increase.size()) catalog.province_governing_increase[p] += value("local_governing_cost_increase");
	// Forts: the province's fort level and garrison (GARRISON_SIZE 1000 men a level), the map's fort table (1-4 for
	// fort_15th-fort_18th) and the owner's fort count.
	if(const double fort = value("fort_level"); fort != 0.0 && p < catalog.province_profiles.size()) {
		auto& profile = catalog.province_profiles[p];
		const bool had = profile.fort_level > 0;
		profile.fort_buildings += fort;
		profile.fort_level += fort;
		profile.garrison = profile.fort_level * 1000.0;
		if(p < catalog.fort_levels.size() && def.key.starts_with("fort_1") && def.key.size() >= 7)
			catalog.fort_levels[p] = sign > 0 ? uint8_t(def.key[6] - '4') : uint8_t(0);
		const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
		if(owner && owner < catalog.countries.size() && had != (profile.fort_level > 0)) {
			auto& forts = catalog.countries[owner].forts;
			if(profile.fort_level > 0) ++forts; else if(forts) --forts;
		}
	}
	const double after = before + value("local_manpower_modifier");
	if(p < catalog.province_manpower.size() && 1.0 + before != 0.0) catalog.province_manpower[p] *= (1.0 + after) / (1.0 + before);
}
// A building's script block (common/buildings on_built / on_obsolete): province scope, FROM the building country.
// on_built's add_development_from_building gives most buildings +1 development of a kind; on_obsolete is empty in
// vanilla, so an upgrade keeps that point.
inline void preview_building_script(preview_catalog& catalog, uint16_t p, unsigned country, uint32_t document, uint32_t block) {
	if(!block || document >= catalog.event_documents.size()) return;
	preview_effect_context ctx;
	ctx.catalog = &catalog;
	ctx.country = country;
	ctx.province = p;
	ctx.from = country;
	ctx.today = catalog.today;
	ctx.year = (catalog.start_days + int(catalog.today)) / 365;
	preview_run_effects(*catalog.event_documents[document], block, ctx);
}
// Demolishing a building (EU4's building_slot demolish button, CONFIRM_BUILDING_DESTROY; the command itself is not
// traced): the owner, controlling the province, removes it at once and at no cost (inferred from the game); its
// modifiers go and its on_destroyed block runs (remove_development_from_building takes back its development point).
inline bool preview_can_demolish(preview_catalog const& catalog, unsigned country, uint16_t p, size_t index) {
	if(!country || p >= catalog.owners.size() || catalog.owners[p] != country || p >= catalog.province_profiles.size()) return false;
	if(p < catalog.controllers.size() && catalog.controllers[p] && catalog.controllers[p] != country) return false;
	return index < catalog.province_profiles[p].buildings.size();
}
inline bool preview_demolish_building(preview_catalog& catalog, unsigned country, uint16_t p, size_t index) {
	if(!preview_can_demolish(catalog, country, p, index)) return false;
	auto& profile = catalog.province_profiles[p];
	const std::string key = profile.buildings[index];
	if(const auto* def = preview_building(catalog, key)) {
		preview_apply_building(catalog, p, *def, -1.0);
		preview_building_script(catalog, p, country, def->document, def->on_destroyed);
	}
	profile.buildings.erase(profile.buildings.begin() + std::ptrdiff_t(index));
	if(index < profile.building_names.size()) profile.building_names.erase(profile.building_names.begin() + std::ptrdiff_t(index));
	return true;
}
// Monthly: buildings under way progress; a finished one replaces what it makes obsolete and its modifiers apply.
inline bool preview_advance_construction(preview_catalog& catalog) {
	bool changed = false;
	std::erase_if(catalog.constructions, [&](auto& k) {
		if(k.province >= catalog.owners.size() || catalog.owners[k.province] != k.country) return true; // lost: cancelled
		if(k.months_left > 1) { --k.months_left; return false; }
		auto const& def = catalog.building_defs[k.building];
		auto& profile = catalog.province_profiles[k.province];
		if(!def.make_obsolete.empty())
			if(const auto old = std::ranges::find(profile.buildings, def.make_obsolete); old != profile.buildings.end()) {
				if(const auto* old_def = preview_building(catalog, def.make_obsolete)) {
					preview_apply_building(catalog, k.province, *old_def, -1.0);
					preview_building_script(catalog, k.province, k.country, old_def->document, old_def->on_obsolete);
				}
				const auto at = size_t(old - profile.buildings.begin());
				profile.buildings.erase(old);
				if(at < profile.building_names.size()) profile.building_names.erase(profile.building_names.begin() + std::ptrdiff_t(at));
			}
		preview_apply_building(catalog, k.province, def, 1.0);
		preview_building_script(catalog, k.province, k.country, def.document, def.on_built);
		profile.buildings.push_back(def.key);
		auto& labels = catalog.province_labels;
		auto label = std::ranges::find(labels, def.name);
		if(label == labels.end()) { labels.push_back(def.name); label = labels.end() - 1; }
		profile.building_names.push_back(uint32_t(label - labels.begin()));
		changed = true;
		return true;
	});
	return changed;
}
}
}
