#pragma once
// Choosing idea groups and buying ideas.
#include "world_preview_catalog.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>

namespace extension {
namespace {
// Power for one idea (eu4.exe FUN_1409526d0 case 0, finished by FUN_1409524d0 like every power cost):
// PS_BUY_IDEA (400) x max(0.1, 1 + idea_cost (modifier 0x9a) + all_power_cost (0x96)), whole points.
inline double preview_idea_cost(preview_catalog const& catalog, preview_country const& c) {
	return std::floor(catalog.defines.get("NCountry.PS_BUY_IDEA", 400.0) * std::max(0.1, 1.0 + preview_country_modifier(c, "idea_cost") + preview_country_modifier(c, "all_power_cost")));
}
// Idea-group slots open at the administrative level: the highest allowed_idea_groups any level up to it states
// (each technology level states the running total, as the ideas page reads it).
inline unsigned preview_idea_slots(preview_catalog const& catalog, preview_country const& c) {
	double allowed = 0;
	auto const& adm = catalog.technologies[0];
	for(size_t level = 0; level <= c.tech[0] && level < adm.size(); ++level)
		for(auto const& [name, value] : adm[level].modifiers)
			if(name == "allowed_idea_groups") allowed = std::max(allowed, value);
	return unsigned(std::min(8.0, std::floor(allowed + 1e-9)));
}
// Whether a country may pick a group: a free slot, not already chosen, and its trigger holds (undecided counts as no).
inline bool preview_idea_group_allowed(preview_catalog const& catalog, unsigned country, size_t group, int year) {
	if(group >= catalog.idea_groups.size() || country >= catalog.countries.size()) return false;
	auto const& c = catalog.countries[country];
	if(c.idea_choices.size() >= preview_idea_slots(catalog, c)) return false;
	if(std::ranges::any_of(c.idea_choices, [&](auto const& choice) { return choice.group == group; })) return false;
	auto const& def = catalog.idea_groups[group];
	// FUN_14084f430 (CANT_PICK_IDEA_GROUP_TOO_MANY_IN_SAME): the groups already chosen of this category, x 1000 / all
	// chosen, above MAX_IDEA_GROUPS_FROM_SAME_CATEGORY (0.5 -> 500) blocks it (no groups chosen: allowed).
	if(!c.idea_choices.empty()) {
		int same = 0;
		for(auto const& choice : c.idea_choices) same += catalog.idea_groups[choice.group].category == def.category ? 1000 : 0;
		if(same * 1000 / (int(c.idea_choices.size()) * 1000) > 500) return false;
	}
	return !def.trigger || preview_eval_trigger(*catalog.event_documents[def.document], def.trigger, {&catalog, country, year}) == true;
}
inline bool preview_choose_idea_group(preview_catalog& catalog, unsigned country, size_t group, int year) {
	if(!preview_idea_group_allowed(catalog, country, group, year)) return false;
	catalog.countries[country].idea_choices.push_back({uint16_t(group), 0});
	return true;
}
// IDEA_TO_TECH (FUN_1409309b0, the country modifier update): each idea taken in a (non-national) group lowers the
// technology cost of the group's category by 2%.
inline std::string preview_idea_tech_cost_key(unsigned category) {
	static constexpr std::array<char const*, 3> keys{"adm_tech_cost_modifier", "dip_tech_cost_modifier", "mil_tech_cost_modifier"};
	return keys[std::min(2u, category)];
}
// Buys the next idea of the group in a slot with the group's category of power. The 7th adds the group's bonus. Every
// 3 ideas taken unlock the next national idea, and all 7 national ideas add the national ambition.
inline bool preview_buy_idea(preview_catalog& catalog, unsigned country, size_t slot) {
	if(country >= catalog.countries.size()) return false;
	auto& c = catalog.countries[country];
	if(slot >= c.idea_choices.size()) return false;
	auto& choice = c.idea_choices[slot];
	auto const& def = catalog.idea_groups[choice.group];
	if(choice.taken >= def.idea_modifiers.size()) return false;
	const double cost = preview_idea_cost(catalog, c);
	if(c.military.power[def.category] < cost) return false;
	c.military.power[def.category] -= cost;
	for(auto const& [key, value] : def.idea_modifiers[choice.taken]) c.start_modifiers[key] += value;
	c.start_modifiers[preview_idea_tech_cost_key(def.category)] += catalog.defines.get("NCountry.IDEA_TO_TECH", -0.02); // FUN_1409309b0
	if(++choice.taken == def.idea_modifiers.size())
		for(auto const& [key, value] : def.bonus) c.start_modifiers[key] += value;
	unsigned taken = 0;
	for(auto const& other : c.idea_choices) taken += other.taken;
	const unsigned unlocked = std::min<unsigned>(unsigned(c.national_idea_modifiers.size()), taken / 3);
	while(c.national_ideas_unlocked < unlocked) {
		for(auto const& [key, value] : c.national_idea_modifiers[c.national_ideas_unlocked]) c.start_modifiers[key] += value;
		if(++c.national_ideas_unlocked == c.national_idea_modifiers.size())
			for(auto const& [key, value] : c.national_ambition) c.start_modifiers[key] += value;
	}
	return true;
}
// Abandoning a group (countrycommands.cpp FUN_1402a7f60): ABANDON_IDEAGROUP_REFUND (10%) of PS_BUY_IDEA (400) for
// each idea taken comes back as the group's category of power, and the group leaves its slot (later groups move up).
// Its ideas, its bonus and their IDEA_TO_TECH discount go; national ideas re-lock down to one per 3 ideas still taken
// (the national ambition with the 7th), which the command's follow-up checks (FUN_1402a8210) are taken to do.
inline bool preview_abandon_idea_group(preview_catalog& catalog, unsigned country, size_t slot) {
	if(country >= catalog.countries.size()) return false;
	auto& c = catalog.countries[country];
	if(slot >= c.idea_choices.size()) return false;
	const auto choice = c.idea_choices[slot];
	auto const& def = catalog.idea_groups[choice.group];
	c.military.power[def.category] += std::floor(catalog.defines.get("NCountry.ABANDON_IDEAGROUP_REFUND", 0.10) * catalog.defines.get("NCountry.PS_BUY_IDEA", 400.0) * choice.taken);
	for(size_t i = 0; i < choice.taken && i < def.idea_modifiers.size(); ++i)
		for(auto const& [key, value] : def.idea_modifiers[i]) c.start_modifiers[key] -= value;
	if(choice.taken == def.idea_modifiers.size())
		for(auto const& [key, value] : def.bonus) c.start_modifiers[key] -= value;
	c.start_modifiers[preview_idea_tech_cost_key(def.category)] -= -.02 * choice.taken;
	c.idea_choices.erase(c.idea_choices.begin() + std::ptrdiff_t(slot));
	unsigned taken = 0;
	for(auto const& other : c.idea_choices) taken += other.taken;
	const unsigned unlocked = std::min<unsigned>(unsigned(c.national_idea_modifiers.size()), taken / 3);
	while(c.national_ideas_unlocked > unlocked) {
		if(c.national_ideas_unlocked == c.national_idea_modifiers.size())
			for(auto const& [key, value] : c.national_ambition) c.start_modifiers[key] -= value;
		--c.national_ideas_unlocked;
		for(auto const& [key, value] : c.national_idea_modifiers[c.national_ideas_unlocked]) c.start_modifiers[key] -= value;
	}
	return true;
}
}
}
