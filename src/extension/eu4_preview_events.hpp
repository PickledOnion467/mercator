#pragma once
// Event state used by events and decisions: country flags and timed country modifiers (EU4 set_country_flag /
// clr_country_flag / has_country_flag, add_country_modifier / remove_country_modifier / has_country_modifier). The
// modifiers' effects come from common/event_modifiers (catalog.named_modifiers) and are added to the country's
// start_modifiers while they last.
#include "world_preview_catalog.hpp"
#include "mercator/eu4/script.hpp"
#include <optional>

namespace extension {
namespace {
inline bool preview_has_country_flag(preview_country const& c, std::string_view flag) {
	return std::ranges::find(c.flags, flag) != c.flags.end();
}
inline void preview_set_country_flag(preview_country& c, std::string_view flag) {
	if(!preview_has_country_flag(c, flag)) c.flags.emplace_back(flag);
}
inline void preview_clear_country_flag(preview_country& c, std::string_view flag) {
	std::erase(c.flags, std::string(flag));
}
inline bool preview_has_country_modifier(preview_country const& c, std::string_view name) {
	return std::ranges::any_of(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
}
// Adds a modifier for `days` days from `today` (a sys::date value; days < 0 is permanent). Re-adding one the country
// has extends it, as EU4 does.
inline bool preview_add_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name, uint16_t today, int days) {
	if(country >= catalog.countries.size()) return false;
	const auto definition = catalog.named_modifiers.find(std::string(name));
	if(definition == catalog.named_modifiers.end()) return false;
	auto& c = catalog.countries[country];
	const uint16_t until = days < 0 ? 0 : uint16_t(std::min<int>(0xffff, today + days));
	for(auto& m : c.timed_modifiers)
		if(m.name == name) { if(m.until && (!until || until > m.until)) m.until = until; return true; }
	c.timed_modifiers.push_back({std::string(name), until});
	for(auto const& [key, value] : definition->second) c.start_modifiers[key] += value;
	return true;
}
inline void preview_remove_country_modifier(preview_catalog& catalog, unsigned country, std::string_view name) {
	if(country >= catalog.countries.size()) return;
	auto& c = catalog.countries[country];
	const auto found = std::ranges::find_if(c.timed_modifiers, [&](auto const& m) { return m.name == name; });
	if(found == c.timed_modifiers.end()) return;
	if(const auto definition = catalog.named_modifiers.find(found->name); definition != catalog.named_modifiers.end())
		for(auto const& [key, value] : definition->second) c.start_modifiers[key] -= value;
	c.timed_modifiers.erase(found);
}
// Daily: modifiers whose time is up are removed.
inline void preview_expire_country_modifiers(preview_catalog& catalog, uint16_t today) {
	for(size_t id = 1; id < catalog.countries.size(); ++id) {
		std::vector<std::string> done;
		for(auto const& m : catalog.countries[id].timed_modifiers) if(m.until && m.until <= today) done.push_back(m.name);
		for(auto const& name : done) preview_remove_country_modifier(catalog, unsigned(id), name);
	}
}
// Triggers evaluated during play (events, decisions): the script node's children are ANDed, with the country as
// scope. Handled: AND / OR / NOT, tag, has_country_flag, has_global_flag (none are set), has_dlc, is_year, religion,
// religion_group, primary_culture, culture_group, government, technology_group, has_country_modifier, has_reform,
// exists, is_at_war, owns, capital, any_owned_province (with development, base_tax/production/manpower,
// province_id, is_capital). Anything else is undecided (nullopt), and an undecided trigger never fires an event.
struct preview_trigger_scope {
	preview_catalog const* catalog = nullptr;
	unsigned country = 0;
	int year = 1444;
	uint16_t province = 0; // a province scope (any_owned_province), 0 for the country
};
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any = false);
inline std::optional<bool> preview_eval_trigger_node(mercator::eu4::script::Document const& doc, uint32_t index, preview_trigger_scope const& scope) {
	auto const& node = doc.nodes[index];
	auto const& catalog = *scope.catalog;
	auto const& c = catalog.countries[scope.country];
	std::string value = node.value;
	std::erase(value, '"');
	const bool yes = value == "yes", no = value == "no";
	const auto number = [&] { return std::atof(value.c_str()); };
	if(node.block) {
		if(node.key == "AND") return preview_eval_trigger(doc, index, scope);
		if(node.key == "OR") return preview_eval_trigger(doc, index, scope, true);
		if(node.key == "NOT") {
			const auto inner = preview_eval_trigger(doc, index, scope, true);
			return inner ? std::optional<bool>(!*inner) : std::nullopt;
		}
		if(node.key == "any_owned_province" && !scope.province) {
			bool undecided = false;
			for(size_t p = 1; p < catalog.owners.size(); ++p) {
				if(catalog.owners[p] != scope.country) continue;
				auto inner = scope;
				inner.province = uint16_t(p);
				const auto holds = preview_eval_trigger(doc, index, inner);
				if(holds == true) return true;
				if(!holds) undecided = true;
			}
			return undecided ? std::nullopt : std::optional<bool>(false);
		}
		return std::nullopt;
	}
	if(scope.province) {
		auto const& profile = catalog.province_profiles[scope.province];
		const double development = profile.development[0] + profile.development[1] + profile.development[2];
		if(node.key == "development") return development >= number();
		if(node.key == "base_tax") return profile.development[0] >= number();
		if(node.key == "base_production") return profile.development[1] >= number();
		if(node.key == "base_manpower") return profile.development[2] >= number();
		if(node.key == "province_id") return profile.original_id == unsigned(number());
		if(node.key == "is_capital" && (yes || no)) return (c.capital == scope.province) == yes;
		return std::nullopt;
	}
	if(node.key == "tag") return c.tag == value;
	if(node.key == "has_country_flag") return preview_has_country_flag(c, value);
	if(node.key == "has_global_flag") return false;
	if(node.key == "has_dlc") return std::ranges::find(catalog.active_dlcs, value) != catalog.active_dlcs.end();
	if(node.key == "is_year") return scope.year >= int(number());
	if(value == "ROOT" || value == "FROM" || value == "PREV" || value == "THIS") return std::nullopt; // scope comparisons
	if(node.key == "religion") return c.religion_key == value;
	if(node.key == "religion_group") return c.religion_group_key == value;
	if(node.key == "primary_culture") return c.culture_key == value;
	if(node.key == "culture_group") return c.culture_group_key == value;
	if(node.key == "government") return c.government_key == value;
	if(node.key == "technology_group") return c.technology_group_key == value;
	if(node.key == "has_country_modifier") return preview_has_country_modifier(c, value);
	if(node.key == "has_reform") return std::ranges::find(c.reform_keys, value) != c.reform_keys.end();
	if(node.key == "exists") {
		if(yes || no) return (c.owned > 0) == yes;
		for(auto const& other : catalog.countries) if(other.tag == value) return other.owned > 0;
		return false;
	}
	if(node.key == "is_at_war" && (yes || no))
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, scope.country) != w.attackers.end() || std::ranges::find(w.defenders, scope.country) != w.defenders.end(); }) == yes;
	if(node.key == "owns" || node.key == "capital") {
		const auto id = unsigned(number());
		if(node.key == "capital") return c.capital < catalog.province_profiles.size() && catalog.province_profiles[c.capital].original_id == id;
		for(size_t p = 1; p < catalog.owners.size(); ++p)
			if(catalog.province_profiles[p].original_id == id) return catalog.owners[p] == scope.country;
		return false;
	}
	return std::nullopt;
}
inline std::optional<bool> preview_eval_trigger(mercator::eu4::script::Document const& doc, uint32_t block, preview_trigger_scope const& scope, bool any) {
	bool undecided = false;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		const auto holds = preview_eval_trigger_node(doc, child, scope);
		if(!holds) { undecided = true; continue; }
		if(any && *holds) return true;
		if(!any && !*holds) return false;
	}
	if(undecided) return std::nullopt;
	return !any;
}
}
}
