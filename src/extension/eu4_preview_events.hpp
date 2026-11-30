#pragma once
// Event state used by events and decisions: country flags and timed country modifiers (EU4 set_country_flag /
// clr_country_flag / has_country_flag, add_country_modifier / remove_country_modifier / has_country_modifier). The
// modifiers' effects come from common/event_modifiers (catalog.named_modifiers) and are added to the country's
// start_modifiers while they last.
#include "world_preview_catalog.hpp"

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
}
}
