#pragma once
#include "mercator/eu4/data_files.hpp"
#include "mercator/eu4/script.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace extension {

// Installed province rules the province window derives values from. Only modifiers whose meaning
// is a plain sum are read; anything needing a running economy stays out.
struct preview_modifier_effects {
	double fort_level = 0, building_slots = 0;
	std::string picture; // event modifiers: gfx/interface/ideas_EU4/<picture>.dds
};

struct preview_province_rules {
	std::unordered_map<std::string, preview_modifier_effects> buildings, static_modifiers, event_modifiers;
	std::unordered_map<std::string, double> base_prices;
	double garrison_size = 0; // NMilitary.GARRISON_SIZE: garrison per fort level before modifiers
	// Country-wide starting values: the `base_values` static modifier and NMilitary.BASE_COMBAT_WIDTH.
	std::unordered_map<std::string, double> country_base_values;

	preview_modifier_effects const* static_modifier(std::string const& key) const {
		const auto found = static_modifiers.find(key);
		return found == static_modifiers.end() ? nullptr : &found->second;
	}
};

inline double preview_script_number(std::string_view text, double fallback = 0) {
	double value = fallback;
	const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
	return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() ? value : fallback;
}

// Reads the additive effects of one modifier block (its scalar children).
inline preview_modifier_effects read_preview_modifier(mercator::eu4::script::Document const& doc, uint32_t block) {
	preview_modifier_effects effects;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		auto const& node = doc.nodes[child];
		if(node.block) continue;
		if(node.key == "fort_level") effects.fort_level += preview_script_number(node.value);
		else if(node.key == "allowed_num_of_buildings") effects.building_slots += preview_script_number(node.value);
		else if(node.key == "picture") {
			std::string_view name = node.value;
			if(name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
			effects.picture = name;
		}
	}
	return effects;
}

// Buildings keep their effects in a nested `modifier = { }`; static and event modifiers are flat.
inline void read_preview_rules_document(mercator::eu4::script::Document const& doc, std::string_view folder,
		preview_province_rules& rules) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& node = doc.nodes[top];
		if(!node.block || node.key.empty()) continue;
		if(folder == "common/buildings") {
			preview_modifier_effects effects;
			for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling)
				if(doc.nodes[child].block && doc.nodes[child].key == "modifier") {
					const auto inner = read_preview_modifier(doc, child);
					effects.fort_level += inner.fort_level;
					effects.building_slots += inner.building_slots;
				}
			rules.buildings.insert_or_assign(node.key, effects);
		} else if(folder == "common/static_modifiers") {
			rules.static_modifiers.insert_or_assign(node.key, read_preview_modifier(doc, top));
			if(node.key == "base_values")
				for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling)
					if(auto const& entry = doc.nodes[child]; !entry.block && !entry.value.empty() &&
							(std::isdigit(static_cast<unsigned char>(entry.value.front())) || entry.value.front() == '-' || entry.value.front() == '.'))
						rules.country_base_values.insert_or_assign(doc.nodes[child].key, preview_script_number(doc.nodes[child].value));
		} else if(folder == "common/event_modifiers") {
			rules.event_modifiers.insert_or_assign(node.key, read_preview_modifier(doc, top));
		} else if(folder == "common/prices") {
			for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling)
				if(!doc.nodes[child].block && doc.nodes[child].key == "base_price")
					rules.base_prices.insert_or_assign(node.key, preview_script_number(doc.nodes[child].value));
		}
	}
}

// Reads `NAME = number` from defines.lua text; the first assignment wins.
inline double preview_define(std::string_view defines, std::string_view name, double fallback = 0) {
	for(size_t at = defines.find(name); at != defines.npos; at = defines.find(name, at + 1)) {
		const bool starts = at == 0 || !(std::isalnum((unsigned char)defines[at - 1]) || defines[at - 1] == '_');
		size_t cursor = at + name.size();
		if(!starts || (cursor < defines.size() && (std::isalnum((unsigned char)defines[cursor]) || defines[cursor] == '_'))) continue;
		const auto blank = [&](size_t i) { return defines[i] == ' ' || defines[i] == '\t'; };
		while(cursor < defines.size() && blank(cursor)) ++cursor;
		if(cursor >= defines.size() || defines[cursor] != '=') continue;
		++cursor;
		while(cursor < defines.size() && blank(cursor)) ++cursor;
		size_t end = cursor;
		while(end < defines.size() && (std::isdigit((unsigned char)defines[end]) || defines[end] == '.' || defines[end] == '-')) ++end;
		return preview_script_number(defines.substr(cursor, end - cursor), fallback);
	}
	return fallback;
}

inline preview_province_rules read_preview_province_rules(mercator::eu4::DataFiles const& files) {
	preview_province_rules rules;
	{
		std::ifstream stream(files.resolve("common/defines.lua"), std::ios::binary);
		const std::string defines(std::istreambuf_iterator<char>{stream}, {});
		rules.garrison_size = preview_define(defines, "GARRISON_SIZE");
		if(const auto width = preview_define(defines, "BASE_COMBAT_WIDTH"); width > 0) rules.country_base_values["combat_width"] = width;
	}
	for(auto const* folder : {"common/buildings", "common/static_modifiers", "common/event_modifiers", "common/prices"}) {
		for(auto const& entry : files.list(folder, ".txt")) {
			const auto path = files.resolve(entry);
			std::ifstream stream(path, std::ios::binary);
			if(!stream) continue;
			const std::string source(std::istreambuf_iterator<char>{stream}, {});
			read_preview_rules_document(mercator::eu4::script::parse(source, mercator::eu4::display_path(path)), folder, rules);
		}
	}
	return rules;
}

// Ages in definition order with their start years; the current age is the last one started.
struct preview_age { std::string key; int start = 0; };
inline std::vector<preview_age> read_preview_ages(mercator::eu4::script::Document const& doc) {
	std::vector<preview_age> ages;
	if(doc.nodes.empty()) return ages;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& node = doc.nodes[top];
		if(!node.block || node.key.empty()) continue;
		for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling)
			if(!doc.nodes[child].block && doc.nodes[child].key == "start")
				ages.push_back({node.key, int(preview_script_number(doc.nodes[child].value))});
	}
	return ages;
}
// Returns the 1-based index of the age in effect in `year`, or 0 before the first.
inline unsigned preview_current_age(std::vector<preview_age> const& ages, int year) {
	unsigned current = 0;
	int best = std::numeric_limits<int>::min();
	for(size_t i = 0; i < ages.size(); ++i)
		if(ages[i].start <= year && ages[i].start >= best) { best = ages[i].start; current = unsigned(i + 1); }
	return current;
}

// Starting technology level per technology group (common/technology.txt `groups`).
inline std::unordered_map<std::string, unsigned> read_preview_tech_start_levels(mercator::eu4::script::Document const& doc) {
	std::unordered_map<std::string, unsigned> levels;
	if(doc.nodes.empty()) return levels;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		if(!doc.nodes[top].block || doc.nodes[top].key != "groups") continue;
		for(auto group = doc.nodes[top].first_child; group; group = doc.nodes[group].next_sibling) {
			if(!doc.nodes[group].block) continue;
			for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling)
				if(!doc.nodes[child].block && doc.nodes[child].key == "start_level")
					levels.insert_or_assign(doc.nodes[group].key, unsigned(preview_script_number(doc.nodes[child].value)));
		}
	}
	return levels;
}

// The tag a national idea group is for: its trigger is `tag = XXX`, optionally with conditions that hold
// for every nation at a scenario start (no revolution has happened yet). Anything else returns "".
inline std::string preview_national_idea_tag(mercator::eu4::script::Document const& doc, uint32_t trigger) {
	std::string tag;
	for(auto rule = doc.nodes[trigger].first_child; rule; rule = doc.nodes[rule].next_sibling) {
		auto const& node = doc.nodes[rule];
		if(node.block) return {};
		if(node.key == "tag" && tag.empty()) tag = node.value;
		else if(!((node.key == "is_revolutionary" || node.key == "is_revolution_target") && node.value == "no")) return {};
	}
	return tag;
}
// A modifier list in script order (`key = number` children of a block); nested blocks are skipped.
using preview_modifier_list = std::vector<std::pair<std::string, double>>;
inline preview_modifier_list preview_modifiers_of(mercator::eu4::script::Document const& doc, uint32_t block) {
	preview_modifier_list modifiers;
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		auto const& node = doc.nodes[child];
		if(node.block || node.key.empty() || node.value.empty()) continue;
		const char c = node.value.front();
		if(c != '-' && c != '+' && c != '.' && !std::isdigit(static_cast<unsigned char>(c))) continue; // yes/no unlocks
		modifiers.emplace_back(node.key, preview_script_number(node.value));
	}
	return modifiers;
}

// One technology level (common/technologies/<adm|dip|mil>.txt): its year and its numeric modifiers.
struct preview_technology {
	int year = 0;
	preview_modifier_list modifiers;
};
inline std::vector<preview_technology> read_preview_technologies(mercator::eu4::script::Document const& doc) {
	std::vector<preview_technology> levels;
	if(doc.nodes.empty()) return levels;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		if(!doc.nodes[top].block || doc.nodes[top].key != "technology") continue;
		auto& level = levels.emplace_back();
		for(auto& modifier : preview_modifiers_of(doc, top)) {
			if(modifier.first == "year") level.year = int(modifier.second);
			else level.modifiers.push_back(std::move(modifier));
		}
	}
	return levels;
}
// Sum of a modifier over technology levels 0..level (technology bonuses are cumulative).
inline double preview_technology_total(std::vector<preview_technology> const& levels, unsigned level, std::string_view key) {
	double total = 0;
	for(size_t i = 0; i <= level && i < levels.size(); ++i)
		for(auto const& [name, value] : levels[i].modifiers)
			if(name == key) total += value;
	return total;
}

// A national idea group: traditions (`start`), seven ideas in order, and the ambition (`bonus`).
struct preview_idea_group {
	std::string key;
	preview_modifier_list traditions, ambition;
	std::vector<std::pair<std::string, preview_modifier_list>> ideas;
};
// National idea groups keyed by tag (see preview_national_idea_tag).
inline void read_preview_idea_groups(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, preview_idea_group>& by_tag) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& group = doc.nodes[top];
		if(!group.block) continue;
		std::string tag;
		preview_idea_group parsed{group.key};
		for(auto child = group.first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(!node.block) continue;
			if(node.key == "trigger") tag = preview_national_idea_tag(doc, child);
			else if(node.key == "start") parsed.traditions = preview_modifiers_of(doc, child);
			else if(node.key == "bonus") parsed.ambition = preview_modifiers_of(doc, child);
			else if(node.key != "ai_will_do") parsed.ideas.emplace_back(node.key, preview_modifiers_of(doc, child));
		}
		if(!tag.empty()) by_tag.try_emplace(tag, std::move(parsed));
	}
}

// Religions (common/religions): group and the `country` modifiers a state religion grants. A religion is
// a block inside a group block that names an `icon`.
struct preview_religion {
	std::string group;
	preview_modifier_list country;
};
inline void read_preview_religions(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, preview_religion>& religions) {
	if(doc.nodes.empty()) return;
	for(auto group = doc.nodes[0].first_child; group; group = doc.nodes[group].next_sibling) {
		if(!doc.nodes[group].block) continue;
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling) {
			if(!doc.nodes[child].block) continue;
			preview_religion religion{doc.nodes[group].key};
			bool has_icon = false;
			for(auto field = doc.nodes[child].first_child; field; field = doc.nodes[field].next_sibling) {
				auto const& node = doc.nodes[field];
				if(!node.block && node.key == "icon") has_icon = true;
				else if(node.block && node.key == "country") religion.country = preview_modifiers_of(doc, field);
			}
			if(has_icon) religions.insert_or_assign(doc.nodes[child].key, std::move(religion));
		}
	}
}
inline double preview_modifier_sum(preview_modifier_list const& modifiers, std::string_view key) {
	double total = 0;
	for(auto const& [name, value] : modifiers)
		if(name == key) total += value;
	return total;
}

// Whether EU4 shows a modifier as a percentage. The installed definitions do not say; this follows
// the convention that whole-number values and the yearly/monthly accumulators are flat amounts.
inline bool preview_modifier_is_percent(std::string_view key, double value) {
	static constexpr std::string_view flat[]{"navy_tradition", "army_tradition", "prestige", "legitimacy", "devotion",
		"horde_unity", "republican_tradition", "meritocracy", "inflation_reduction", "papal_influence", "max_absolutism",
		"land_morale", "naval_morale", "military_tactics", "supply_limit", "maneuver_value", "infantry_fire", "infantry_shock",
		"cavalry_fire", "cavalry_shock", "artillery_fire", "artillery_shock"};
	if(key.starts_with("yearly_") || key.starts_with("monthly_")) return false;
	if(std::ranges::find(flat, key) != std::end(flat)) return key == "land_morale" || key == "naval_morale" ? std::abs(value) < 1 : false;
	return value != std::floor(value);
}
// "+10%", "-1", "+0.25": sign always shown, two decimals at most.
inline std::string preview_modifier_value_text(std::string_view key, double value) {
	const bool percent = preview_modifier_is_percent(key, value);
	double shown = percent ? value * 100 : value;
	char buffer[32];
	std::snprintf(buffer, sizeof buffer, "%+.2f", shown);
	std::string text = buffer;
	while(text.back() == '0') text.pop_back();
	if(text.back() == '.') text.pop_back();
	if(percent) text += '%';
	return text;
}
// Localisation keys EU4 uses for a modifier's display name, most specific first.
inline std::array<std::string, 3> preview_modifier_name_keys(std::string const& key) {
	std::string upper = key;
	for(auto& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
	return {"MODIFIER_" + upper, upper, key};
}

// Effective fort level: building contributions, the capital static modifier, and permanent province modifiers.
struct preview_fort_breakdown {
	double buildings = 0, capital = 0, modifiers = 0;
	double total() const { return buildings + capital + modifiers; }
};

inline preview_fort_breakdown preview_fort_level(preview_province_rules const& rules, std::vector<std::string> const& buildings,
		std::vector<std::string> const& modifiers, bool capital) {
	preview_fort_breakdown fort;
	for(auto const& key : buildings)
		if(const auto found = rules.buildings.find(key); found != rules.buildings.end()) fort.buildings += found->second.fort_level;
	if(capital) if(const auto* city = rules.static_modifier("capital_city")) fort.capital = city->fort_level;
	for(auto const& key : modifiers)
		if(const auto found = rules.event_modifiers.find(key); found != rules.event_modifiers.end()) fort.modifiers += found->second.fort_level;
	return fort;
}

// Building slots: the engine's own base slot (not in any definition; observed in the installed game),
// the `city` and per-development static modifiers, and building and province modifier contributions.
// `next_development` is the development at which the per-development modifier adds the next slot.
inline constexpr int preview_engine_base_building_slots = 1;
struct preview_building_slots {
	int allowed = 0, next_development = 0;
};

inline preview_building_slots preview_building_slot_count(preview_province_rules const& rules, int development, bool city,
		std::vector<std::string> const& buildings, std::vector<std::string> const& modifiers, int maximum = 12) {
	double slots = preview_engine_base_building_slots;
	if(city) if(const auto* found = rules.static_modifier("city")) slots += found->building_slots;
	double per_development = 0;
	if(const auto* found = rules.static_modifier("development")) per_development = found->building_slots;
	slots += std::floor(per_development * development + 1e-9);
	for(auto const& key : buildings)
		if(const auto found = rules.buildings.find(key); found != rules.buildings.end()) slots += found->second.building_slots;
	for(auto const& key : modifiers)
		if(const auto found = rules.event_modifiers.find(key); found != rules.event_modifiers.end()) slots += found->second.building_slots;
	preview_building_slots result;
	result.allowed = std::clamp(int(std::floor(slots + 1e-9)), 0, maximum);
	if(per_development > 0 && result.allowed < maximum)
		result.next_development = int(std::ceil((std::floor(per_development * development + 1e-9) + 1) / per_development - 1e-9));
	return result;
}

} // namespace extension
