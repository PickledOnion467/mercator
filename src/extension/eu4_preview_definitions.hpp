#pragma once
#include "eu4_modifier_order.hpp"
#include <unordered_set>
#include "mercator/eu4/data_files.hpp"
#include "eu4_preview_defines.hpp"
#include "mercator/eu4/script.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <climits>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace extension {

// Text from EU4 script and history files. Those files are Windows-1252 (only localisation is UTF-8), so a
// string that is not valid UTF-8 is decoded as Windows-1252 instead of turning accents into U+FFFD.
inline std::wstring preview_script_text(std::string_view text) {
	std::wstring out;
	out.reserve(text.size());
	bool utf8 = true;
	for(size_t i = 0; i < text.size() && utf8;) {
		const auto c = static_cast<unsigned char>(text[i]);
		const size_t length = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
		if(!length || i + length > text.size()) { utf8 = false; break; }
		char32_t code = length == 1 ? c : length == 2 ? c & 0x1F : length == 3 ? c & 0x0F : c & 0x07;
		for(size_t k = 1; k < length; ++k) {
			const auto next = static_cast<unsigned char>(text[i + k]);
			if((next & 0xC0) != 0x80) { utf8 = false; break; }
			code = (code << 6) | (next & 0x3F);
		}
		if(!utf8) break;
		if(code >= 0x10000) {
			code -= 0x10000;
			out += wchar_t(0xD800 + (code >> 10));
			out += wchar_t(0xDC00 + (code & 0x3FF));
		} else out += wchar_t(code);
		i += length;
	}
	if(utf8) return out;
	static constexpr char16_t high[32]{0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
		0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122,
		0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
	out.clear();
	for(const char raw : text) {
		const auto c = static_cast<unsigned char>(raw);
		out += c >= 0x80 && c < 0xA0 ? wchar_t(high[c - 0x80]) : wchar_t(c);
	}
	return out;
}

// Installed province rules the province window derives values from. Only modifiers whose meaning
// is a plain sum are read; anything needing a running economy stays out.
struct preview_modifier_effects {
	double fort_level = 0, building_slots = 0;
	std::string picture; // event modifiers: gfx/interface/ideas_EU4/<picture>.dds
	// Every numeric `key = value` of the block (buildings: of their `modifier` blocks), for the economy model.
	std::vector<std::pair<std::string, double>> modifiers;
	bool manufactory = false; // a building with a `manufactory = { goods }` list (inherits the `manufactory` building)
	double value(std::string_view key) const {
		double total = 0;
		for(auto const& [name, amount] : modifiers) if(name == key) total += amount;
		return total;
	}
};

struct preview_province_rules {
	std::unordered_map<std::string, preview_modifier_effects> buildings, static_modifiers, event_modifiers;
	std::unordered_map<std::string, double> base_prices;
	// common/tradegoods: each good's `province = { ... }` block (grain: land_forcelimit 0.5; naval supplies: naval_forcelimit 0.5).
	std::unordered_map<std::string, preview_modifier_effects> goods_province;
	double garrison_size = 0; // NMilitary.GARRISON_SIZE: garrison per fort level before modifiers
	double trade_company_strong_limit = 0.51; // NEconomy.TRADE_COMPANY_STRONG_LIMIT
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
		else if(!node.value.empty() && (std::isdigit(static_cast<unsigned char>(node.value.front())) || node.value.front() == '-' ||
				node.value.front() == '.'))
			effects.modifiers.emplace_back(node.key, preview_script_number(node.value));
		if(node.key == "picture") {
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
					effects.modifiers.insert(effects.modifiers.end(), inner.modifiers.begin(), inner.modifiers.end());
				} else if(doc.nodes[child].block && doc.nodes[child].key == "manufactory") effects.manufactory = true;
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
		} else if(folder == "common/tradegoods") {
			for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling)
				if(doc.nodes[child].block && doc.nodes[child].key == "province")
					rules.goods_province.insert_or_assign(node.key, read_preview_modifier(doc, child));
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

// The defines table and its text reader are in eu4_preview_defines.hpp; the files are read here, through the mod overlay.
inline preview_defines read_preview_defines(mercator::eu4::DataFiles const& files, std::string_view difficulty = {}) {
	preview_defines defines;
	const auto read = [&](std::filesystem::path const& relative) {
		std::ifstream stream(files.resolve(relative), std::ios::binary);
		if(!stream) return;
		const std::string text(std::istreambuf_iterator<char>{stream}, {});
		preview_apply_defines_text(defines, text);
	};
	read("common/defines.lua");
	for(auto const& entry : files.list("common/defines", ".lua")) {
		const auto stem = entry.stem().string();
		if(stem.starts_with("difficulty_") && stem.substr(11) != difficulty) continue;
		read(entry);
	}
	return defines;
}

// common/subject_types can_fight / can_rival / can_ally / can_marry through the mod overlay, copy_from applied in load
// order: Rules::mapped_type holds fight, rival, ally and marry, each { independent, same, other }.
template<typename Rules>
inline void read_preview_subject_relation_rules(mercator::eu4::DataFiles const& files, Rules& out) {
	for(auto const& entry : files.list("common/subject_types", ".txt")) {
		const auto path = files.resolve(entry);
		std::ifstream stream(path, std::ios::binary);
		if(!stream) continue;
		const std::string source(std::istreambuf_iterator<char>{stream}, {});
		const auto document = mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
		if(document.nodes.empty()) continue;
		for(auto top = document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
			if(!document.nodes[top].block || !document.nodes[top].first_child) continue;
			typename Rules::mapped_type rules{};
			for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
				auto const& f = document.nodes[field];
				if(!f.block && f.key == "copy_from")
					if(const auto base = out.find(f.value); base != out.end()) rules = base->second;
				if(!f.block || (f.key != "can_fight" && f.key != "can_rival" && f.key != "can_ally" && f.key != "can_marry")) continue;
				auto& rule = f.key == "can_fight" ? rules.fight : f.key == "can_rival" ? rules.rival : f.key == "can_ally" ? rules.ally : rules.marry;
				rule = {};
				for(auto part = f.first_child; part; part = document.nodes[part].next_sibling) {
					auto const& q = document.nodes[part];
					if(q.block) continue;
					if(q.key == "independent_nations") rule.independent = q.value == "yes";
					else if(q.key == "same_overlord") rule.same.push_back(q.value);
					else if(q.key == "other_overlord") rule.other.push_back(q.value);
				}
			}
			out.insert_or_assign(document.nodes[top].key, std::move(rules));
		}
	}
}

inline preview_province_rules read_preview_province_rules(mercator::eu4::DataFiles const& files) {
	preview_province_rules rules;
	{
		// Through the mod overlay: defines.lua, then the common/defines/ overrides.
		const auto defines = read_preview_defines(files);
		rules.garrison_size = defines.get("NMilitary.GARRISON_SIZE", 0.0);
		rules.trade_company_strong_limit = defines.get("NEconomy.TRADE_COMPANY_STRONG_LIMIT", .51);
		if(const auto width = defines.get("NMilitary.BASE_COMBAT_WIDTH", 0.0); width > 0) rules.country_base_values["combat_width"] = width;
	}
	for(auto const* folder : {"common/buildings", "common/static_modifiers", "common/event_modifiers", "common/prices", "common/tradegoods"}) {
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
		if((node.key == "tag" || node.key == "TAG" || node.key == "Tag") && tag.empty()) tag = node.value; // keys are case-insensitive (AIR_ideas: TAG = AIR)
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
		// may_explore = yes (Exploration's first idea and a few national ideas) is kept as 1: colonisation reads it.
		if(node.key == "may_explore" && node.value == "yes") { modifiers.emplace_back(node.key, 1.0); continue; }
		// enable_forced_march and force_march_free = yes (policies, ages, mission modifiers) are kept as 1: forced march
		// reads them (eu4_preview_military_sim.hpp).
		if((node.key == "enable_forced_march" || node.key == "force_march_free") && node.value == "yes") { modifiers.emplace_back(node.key, 1.0); continue; }
		if(c != '-' && c != '+' && c != '.' && !std::isdigit(static_cast<unsigned char>(c))) continue; // yes/no unlocks
		modifiers.emplace_back(node.key, preview_script_number(node.value));
	}
	return modifiers;
}

// One technology level (common/technologies/<adm|dip|mil>.txt): its year and its numeric modifiers.
struct preview_technology {
	int year = 0;
	preview_modifier_list modifiers;
	std::vector<std::string> enables; // units the level unlocks (`enable = <unit>`)
	preview_modifier_list expects_institution; // `expects_institution = { feudalism = 0.5 }`
	std::vector<std::string> unlocks; // `<building> = yes`: buildings the level allows
};
inline std::vector<preview_technology> read_preview_technologies(mercator::eu4::script::Document const& doc) {
	std::vector<preview_technology> levels;
	if(doc.nodes.empty()) return levels;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		if(!doc.nodes[top].block || doc.nodes[top].key != "technology") continue;
		auto& level = levels.emplace_back();
		for(auto child = doc.nodes[top].first_child; child; child = doc.nodes[child].next_sibling)
			if(!doc.nodes[child].block && doc.nodes[child].key == "enable") level.enables.emplace_back(doc.nodes[child].value);
			else if(doc.nodes[child].block && doc.nodes[child].key == "expects_institution") level.expects_institution = preview_modifiers_of(doc, child);
			else if(!doc.nodes[child].block && doc.nodes[child].value == "yes") level.unlocks.emplace_back(doc.nodes[child].key);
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
	bool personal_unions = false; // the group's can_form_personal_unions (only christian in vanilla)
	bool dated = false; // the religion has a `date` (protestant, reformed, anglican ...): it is not enabled from the start
	bool papacy = false; // the religion has a `papacy` block (catholic)
	bool misguided_heretic = false; // misguided_heretic = yes (opinion: other christians hate them less)
	std::vector<std::string> uses; // its `uses_X = yes` flags (uses_piety, uses_karma ...)
	unsigned order = 0; // position in the religion database (files, then groups, then religions, in order)
	unsigned icon = 0; // its frame in GFX_icon_religion
	bool schools = false; // a religious_schools block (the religion view's religious_school_window)
};
inline void read_preview_religions(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, preview_religion>& religions) {
	if(doc.nodes.empty()) return;
	for(auto group = doc.nodes[0].first_child; group; group = doc.nodes[group].next_sibling) {
		if(!doc.nodes[group].block) continue;
		bool personal_unions = false;
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling)
			if(!doc.nodes[child].block && doc.nodes[child].key == "can_form_personal_unions") personal_unions = doc.nodes[child].value == "yes";
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling) {
			if(!doc.nodes[child].block) continue;
			preview_religion religion{doc.nodes[group].key};
			religion.personal_unions = personal_unions;
			bool has_icon = false;
			for(auto field = doc.nodes[child].first_child; field; field = doc.nodes[field].next_sibling) {
				auto const& node = doc.nodes[field];
				if(!node.block && node.key == "icon") {
					has_icon = true;
					std::from_chars(node.value.data(), node.value.data() + node.value.size(), religion.icon);
				}
				else if(!node.block && node.key == "date") religion.dated = true;
				else if(node.block && node.key == "papacy") religion.papacy = true;
				else if(node.block && node.key == "religious_schools") religion.schools = true;
				else if(!node.block && node.key == "misguided_heretic") religion.misguided_heretic = node.value == "yes";
				else if(!node.block && (node.key.starts_with("uses_") || node.key == "has_patriarchs") && node.value == "yes") religion.uses.push_back(node.key);
				else if(node.block && node.key == "country") religion.country = preview_modifiers_of(doc, field);
			}
			if(!has_icon) continue;
			const auto known = religions.find(doc.nodes[child].key);
			religion.order = known != religions.end() ? known->second.order : unsigned(religions.size());
			religions.insert_or_assign(doc.nodes[child].key, std::move(religion));
		}
	}
}
// Government reforms (common/government_reforms): icon name and modifiers per reform.
struct preview_government_reform {
	std::string icon;
	preview_modifier_list modifiers;
	std::vector<std::string> attributes; // custom_attributes set to yes
	// `conditional = { allow = { has_dlc = X  NOT = { has_dlc = Y } } key = yes }`: in effect when every X is active
	// and no Y is.
	struct dlc_attribute { std::vector<std::string> required, forbidden; std::string attribute; };
	std::vector<dlc_attribute> dlc_attributes;
	bool nomad = false;
	bool free_city = false; // `free_city = yes`: an imperial free city
	// Top-level succession attributes (heir, monarchy, is_elective, has_harem = yes/no), in file order.
	std::vector<std::pair<std::string, bool>> flags;
	int duration = -1; // the term in years (duration), -1 when the reform does not set it
	int fixed_rank = 0; // fixed_rank: the government rank the reform holds (0: none)
};
inline void read_preview_government_reforms(mercator::eu4::script::Document const& doc,
		std::unordered_map<std::string, preview_government_reform>& reforms) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& node = doc.nodes[top];
		if(!node.block || node.key == "defaults_reform") continue;
		preview_government_reform reform;
		bool has_icon = false;
		for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& field = doc.nodes[child];
			if(!field.block && field.key == "icon") { reform.icon = field.value; has_icon = true; }
			else if(!field.block && field.key == "nomad") { reform.nomad = field.value == "yes"; reform.flags.emplace_back(field.key, reform.nomad); }
			else if(!field.block && field.key == "free_city") reform.free_city = field.value == "yes";
			else if(!field.block && (field.key == "heir" || field.key == "monarchy" || field.key == "is_elective" || field.key == "has_harem" ||
					field.key == "religion" || field.key == "republic" || field.key == "dictatorship" || field.key == "has_meritocracy" || field.key == "papacy" ||
					field.key == "maintain_dynasty" || field.key == "has_term_election" || field.key == "foreign_slave_rulers" ||
					field.key == "royal_marriage" || field.key == "native_mechanic" || field.key == "allow_migration" || field.key == "has_devotion" || field.key == "lock_level_when_selected"))
				reform.flags.emplace_back(field.key, field.value == "yes");
			else if(!field.block && field.key == "duration") reform.duration = std::atoi(field.value.c_str());
			else if(!field.block && field.key == "fixed_rank") reform.fixed_rank = std::atoi(field.value.c_str());
			else if(field.block && field.key == "modifiers") reform.modifiers = preview_modifiers_of(doc, child);
			else if(field.block && field.key == "factions") {
				for(auto a = field.first_child; a; a = doc.nodes[a].next_sibling)
					if(!doc.nodes[a].block) reform.attributes.push_back("faction:" + (doc.nodes[a].key.empty() ? doc.nodes[a].value : doc.nodes[a].key));
			} else if(field.block && field.key == "government_abilities") {
				for(auto a = field.first_child; a; a = doc.nodes[a].next_sibling)
					if(!doc.nodes[a].block) reform.attributes.push_back("mechanic:" + (doc.nodes[a].key.empty() ? doc.nodes[a].value : doc.nodes[a].key));
			} else if(field.block && field.key == "custom_attributes") {
				for(auto attribute = field.first_child; attribute; attribute = doc.nodes[attribute].next_sibling)
					if(!doc.nodes[attribute].block && doc.nodes[attribute].value == "yes") reform.attributes.push_back(doc.nodes[attribute].key);
			} else if(field.block && field.key == "conditional") {
				std::vector<std::string> required, forbidden;
				bool readable = false;
				for(auto part = field.first_child; part; part = doc.nodes[part].next_sibling) {
					if(!doc.nodes[part].block || doc.nodes[part].key != "allow") continue;
					readable = true;
					for(auto test = doc.nodes[part].first_child; test; test = doc.nodes[test].next_sibling) {
						auto const& t = doc.nodes[test];
						if(!t.block && t.key == "has_dlc") required.push_back(t.value); // as installed_dlcs holds it
						else if(t.block && preview_logic_key(t.key, "NOT") && t.first_child && !doc.nodes[t.first_child].next_sibling &&
								!doc.nodes[t.first_child].block && doc.nodes[t.first_child].key == "has_dlc")
							forbidden.push_back(doc.nodes[t.first_child].value);
						else readable = false;
					}
				}
				if(!readable) continue;
				for(auto part = field.first_child; part; part = doc.nodes[part].next_sibling) {
					if(!doc.nodes[part].block && doc.nodes[part].value == "yes") reform.dlc_attributes.push_back({required, forbidden, doc.nodes[part].key});
					// government_abilities inside the conditional: kept as attributes "mechanic:<name>" (has_government_mechanic).
					if(doc.nodes[part].block && doc.nodes[part].key == "government_abilities")
						for(auto a = doc.nodes[part].first_child; a; a = doc.nodes[a].next_sibling)
							if(!doc.nodes[a].block) reform.dlc_attributes.push_back({required, forbidden, "mechanic:" + (doc.nodes[a].key.empty() ? doc.nodes[a].value : doc.nodes[a].key)});
					// A custom_attributes block inside the conditional (ottoman_government: enables_estate_janissaries).
					if(doc.nodes[part].block && doc.nodes[part].key == "custom_attributes")
						for(auto attribute = doc.nodes[part].first_child; attribute; attribute = doc.nodes[attribute].next_sibling)
							if(!doc.nodes[attribute].block && doc.nodes[attribute].value == "yes")
								reform.dlc_attributes.push_back({required, forbidden, doc.nodes[attribute].key});
				}
			}
		}
		// Basic reforms (monarchy_mechanic, native_basic_reform ...) have no icon but carry modifiers every such country has.
		(void)has_icon;
		reforms.insert_or_assign(node.key, std::move(reform));
	}
}

// Culture -> culture group (common/cultures: group blocks holding culture blocks; name lists are not cultures).
inline void read_preview_culture_groups(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, std::string>& groups) {
	if(doc.nodes.empty()) return;
	for(auto group = doc.nodes[0].first_child; group; group = doc.nodes[group].next_sibling) {
		if(!doc.nodes[group].block) continue;
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(!node.block || node.key == "male_names" || node.key == "female_names" || node.key == "dynasty_names" ||
					node.key == "country" || node.key == "province") continue;
			groups.insert_or_assign(node.key, doc.nodes[group].key);
		}
	}
}
// Culture -> its `primary = TAG` (common/cultures), the culture's own nation (CalcNationalismTag FUN_140a91470).
inline void read_preview_culture_primaries(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, std::string>& primaries) {
	if(doc.nodes.empty()) return;
	for(auto group = doc.nodes[0].first_child; group; group = doc.nodes[group].next_sibling) {
		if(!doc.nodes[group].block) continue;
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(!node.block) continue;
			for(auto f = node.first_child; f; f = doc.nodes[f].next_sibling)
				if(!doc.nodes[f].block && doc.nodes[f].key == "primary") primaries.insert_or_assign(node.key, doc.nodes[f].value);
		}
	}
}
// The name lists of common/cultures (male_names, female_names, dynasty_names), per culture and per group, in file
// order (the order EU4 creates its dynasties in, which a random index picks from).
template<typename lists_t>
inline void read_preview_culture_names(mercator::eu4::script::Document const& doc, std::unordered_map<std::string, lists_t>& cultures,
		std::unordered_map<std::string, lists_t>& groups) {
	if(doc.nodes.empty()) return;
	const auto read = [&](uint32_t block, lists_t& lists) {
		for(auto field = doc.nodes[block].first_child; field; field = doc.nodes[field].next_sibling) {
			auto const& node = doc.nodes[field];
			if(!node.block) continue;
			auto* list = node.key == "male_names" ? &lists.male : node.key == "female_names" ? &lists.female : node.key == "dynasty_names" ? &lists.dynasty : nullptr;
			if(!list) continue;
			for(auto item = node.first_child; item; item = doc.nodes[item].next_sibling) {
				std::string_view name = doc.nodes[item].value.empty() ? std::string_view(doc.nodes[item].key) : std::string_view(doc.nodes[item].value);
				if(name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
				if(!name.empty()) list->push_back(preview_script_text(name));
			}
		}
	};
	for(auto group = doc.nodes[0].first_child; group; group = doc.nodes[group].next_sibling) {
		if(!doc.nodes[group].block) continue;
		read(group, groups[doc.nodes[group].key]);
		for(auto child = doc.nodes[group].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(!node.block || node.key == "male_names" || node.key == "female_names" || node.key == "dynasty_names" ||
					node.key == "country" || node.key == "province" || node.key == "graphical_culture") continue;
			read(child, cultures[node.key]);
		}
	}
}
inline double preview_modifier_sum(preview_modifier_list const& modifiers, std::string_view key) {
	double total = 0;
	for(auto const& [name, value] : modifiers)
		if(name == key) total += value;
	return total;
}

// A trigger reduced to what is known at a scenario start. Conditions Mercator cannot decide stay
// `unknown`, so callers can refuse to guess.
struct preview_start_condition {
	enum class kind : uint8_t { all, any, none, tag, dlc, constant, fact, capital, reform, attribute, nomad, estate, conditional, capital_id,
		owned_development, owned_center_of_trade, ruler_skill, ruler_modifier, country_flag, country_modifier, owns, owned_terrain, owned_any, accepted_culture, num_of_cities, owner, year, scripted,
		unknown } type = kind::all;
	std::string value, key; // fact: key = value; capital: children tested against the capital's location
	bool constant = false;
	std::vector<preview_start_condition> children;
};
// What is known about a country at the start date: its tag, the installed DLCs, country facts
// (primary_culture, culture_group, religion, religion_group, technology_group, government) and its
// capital's location (continent, superregion, region, area).
struct preview_start_context {
	std::string_view tag;
	std::vector<std::string> const* dlcs = nullptr;
	std::unordered_map<std::string, std::string> facts, capital;
	std::vector<std::string> const* reforms = nullptr; // starting government reforms (country history)
	std::vector<std::string> const* attributes = nullptr; // custom_attributes of those reforms
	std::optional<bool> nomad; // a starting reform has `nomad = yes`
	// Estates already decided for this country (has_estate); anything else is undecided.
	std::vector<std::string> const* estates_present = nullptr;
	std::vector<std::string> const* estates_absent = nullptr;
	// The capital's province id and the owned provinces' development and centre-of-trade level (0 when unknown).
	unsigned capital_id = 0;
	std::optional<std::array<int, 3>> ruler_skills; // adm, dip, mil of the ruler at the start date
	std::vector<std::pair<int, int>> const* owned_provinces = nullptr;
	std::vector<std::string> const* ruler_modifiers = nullptr; // add_ruler_modifier names of the start-date ruler
	// The country history's set_country_flag / add_country_modifier up to the start date (less clr_country_flag /
	// remove_country_modifier). Without them a flag counts as absent (a historical start sets none elsewhere) and a
	// modifier stays undecided.
	std::vector<std::string> const* country_flags = nullptr;
	std::vector<std::string> const* country_modifiers = nullptr;
	std::vector<unsigned> const* owned_ids = nullptr;          // original ids of the owned provinces
	std::vector<std::string> const* owned_terrains = nullptr;  // map/terrain.txt terrain of each owned province
	// religion, religion_group, culture and culture_group of each owned province (any_owned_province)
	std::vector<std::unordered_map<std::string, std::string>> const* owned_facts = nullptr;
	std::vector<std::string> const* accepted_cultures = nullptr; // the history's accepted cultures at the start date
	int year = 1444; // the start year (is_year)
	// common/scripted_triggers (resolved through the mod overlay), each read as a start condition: `name = yes / no` in a
	// potential is decided by its body (EU4 inlines a scripted trigger where it is used). Unknown names stay undecided.
	std::unordered_map<std::string, struct preview_start_condition> const* scripted = nullptr;
};
inline bool preview_is_country_fact(std::string_view key) {
	return key == "primary_culture" || key == "culture_group" || key == "religion" || key == "religion_group" ||
		key == "technology_group" || key == "government" || key == "dominant_religion" || key == "is_part_of_hre" || key == "unit_type" ||
		key == "is_emperor_of_china" || key == "is_emperor";
}
inline bool preview_is_capital_fact(std::string_view key) {
	return key == "continent" || key == "superregion" || key == "region" || key == "area" ||
		key == "religion" || key == "religion_group" || key == "culture" || key == "culture_group";
}
// Whether every test in a block is a province religion or culture test (with AND / OR / NOT).
inline bool preview_province_facts_only(mercator::eu4::script::Document const& doc, uint32_t block) {
	for(auto part = doc.nodes[block].first_child; part; part = doc.nodes[part].next_sibling) {
		auto const& node = doc.nodes[part];
		if(node.block) {
			if((!preview_logic_key(node.key, "AND") && !preview_logic_key(node.key, "OR") && !preview_logic_key(node.key, "NOT")) || !preview_province_facts_only(doc, part)) return false;
		} else if(node.key != "religion" && node.key != "religion_group" && node.key != "culture" && node.key != "culture_group") return false;
	}
	return doc.nodes[block].first_child != 0;
}
inline preview_start_condition read_preview_start_condition(mercator::eu4::script::Document const& doc, uint32_t block,
		preview_start_condition::kind type = preview_start_condition::kind::all, bool in_capital = false) {
	using kind = preview_start_condition::kind;
	preview_start_condition condition{type};
	for(auto child = doc.nodes[block].first_child; child; child = doc.nodes[child].next_sibling) {
		auto const& node = doc.nodes[child];
		if(node.block) {
			if(preview_logic_key(node.key, "AND")) condition.children.push_back(read_preview_start_condition(doc, child, kind::all, in_capital));
			else if(preview_logic_key(node.key, "OR")) condition.children.push_back(read_preview_start_condition(doc, child, kind::any, in_capital));
			else if(preview_logic_key(node.key, "NOT")) condition.children.push_back(read_preview_start_condition(doc, child, kind::none, in_capital));
			else if(node.key == "capital_scope" && !in_capital) {
				auto scope = read_preview_start_condition(doc, child, kind::all, true);
				scope.type = kind::capital;
				condition.children.push_back(std::move(scope));
			} else if(node.key == "if" && !in_capital) {
				// if = { limit = { ... } rest }: when the limit holds, the rest must hold too.
				preview_start_condition branch{kind::conditional};
				preview_start_condition limit{kind::all}, rest{kind::all};
				bool has_limit = false;
				for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling)
					if(doc.nodes[part].block && doc.nodes[part].key == "limit") { limit = read_preview_start_condition(doc, part); has_limit = true; }
				rest = read_preview_start_condition(doc, child);
				std::erase_if(rest.children, [](auto const& c) { return c.type == kind::unknown && c.value == "limit"; });
				if(has_limit) {
					branch.children.push_back(std::move(limit));
					branch.children.push_back(std::move(rest));
					condition.children.push_back(std::move(branch));
				} else condition.children.push_back({kind::unknown, node.key});
			} else if(node.key == "any_owned_province" && !in_capital) {
				// Only `development = N` and `province_has_center_of_trade_of_level = N` are read; anything else is unknown.
				std::vector<preview_start_condition> tests;
				bool readable = true;
				for(auto part = node.first_child; part; part = doc.nodes[part].next_sibling) {
					auto const& test = doc.nodes[part];
					if(!test.block && test.key == "development") tests.push_back({kind::owned_development, test.value});
					else if(!test.block && test.key == "province_has_center_of_trade_of_level") tests.push_back({kind::owned_center_of_trade, test.value});
					else if(!test.block && test.key == "has_terrain") tests.push_back({kind::owned_terrain, test.value});
					else readable = false;
				}
				if(readable && tests.size() == 1) condition.children.push_back(std::move(tests.front()));
				else if(preview_province_facts_only(doc, child)) {
					// Religion and culture tests, decided province by province.
					auto scope = read_preview_start_condition(doc, child, kind::all, true);
					scope.type = kind::owned_any;
					condition.children.push_back(std::move(scope));
				} else condition.children.push_back({kind::unknown, node.key});
			} else if(node.key == "owner" && in_capital) {
				// The province's owner: country tests again.
				auto scope = read_preview_start_condition(doc, child, kind::all, false);
				scope.type = kind::owner;
				condition.children.push_back(std::move(scope));
			} else if(node.key == "has_enabled_estate" || node.key == "has_disabled_estate" || node.key == "has_unlocked_estate")
				condition.children.push_back({kind::constant, {}, {}, false}); // no estate changes before the start date
			else condition.children.push_back({kind::unknown, node.key});
			continue;
		}
		const bool yes = node.value == "yes";
		if(node.key == "is_year") { condition.children.push_back({kind::year, node.value}); continue; }
		if(node.key == "is_playing_custom_nation" && (yes || node.value == "no")) { condition.children.push_back({kind::constant, {}, {}, !yes}); continue; }
		if(in_capital) {
			if(node.key == "province_id") condition.children.push_back({kind::capital_id, node.value});
			else if(preview_is_capital_fact(node.key)) condition.children.push_back({kind::fact, node.value, node.key});
			else condition.children.push_back({kind::unknown, node.key});
			continue;
		}
		if(node.key == "tag" || node.key == "TAG" || node.key == "Tag") condition.children.push_back({kind::tag, node.value});
		else if(node.key == "capital" && !node.value.empty() && std::isdigit(static_cast<unsigned char>(node.value.front())))
			condition.children.push_back({kind::capital_id, node.value});
		else if(node.key == "has_dlc") condition.children.push_back({kind::dlc, node.value});
		else if(node.key == "accepted_culture") condition.children.push_back({kind::accepted_culture, node.value});
		else if(node.key == "num_of_cities" && !node.value.empty() && std::isdigit(static_cast<unsigned char>(node.value.front())))
			condition.children.push_back({kind::num_of_cities, node.value});
		else if(node.key == "always" && (yes || node.value == "no")) condition.children.push_back({kind::constant, {}, {}, yes});
		// A historical start: no random map or New World, no country flags, no revolution and no tag changes yet.
		else if(node.key == "map_setup") condition.children.push_back({kind::constant, {}, {}, node.value != "map_setup_random"});
		else if(node.key == "is_random_new_world" && (yes || node.value == "no")) condition.children.push_back({kind::constant, {}, {}, !yes});
		else if(node.key == "has_country_flag") condition.children.push_back({kind::country_flag, node.value});
		else if(node.key == "has_country_modifier") condition.children.push_back({kind::country_modifier, node.value});
		else if(node.key == "was_tag") condition.children.push_back({kind::constant, {}, {}, false});
		// At the start date: no estate disaster runs, no global flag is set, trade has brought no income yet (so
		// trade_income_percentage = X is false for any X > 0), stability is 0 and the year is 1444.
		else if(node.key == "has_any_estate_disaster_active" && (yes || node.value == "no")) condition.children.push_back({kind::constant, {}, {}, !yes});
		else if(node.key == "has_not_own_estate_disaster_active" && (yes || node.value == "no")) condition.children.push_back({kind::constant, {}, {}, yes});
		else if(node.key == "has_global_flag") condition.children.push_back({kind::constant, {}, {}, false});
		else if(node.key == "trade_income_percentage") condition.children.push_back({kind::constant, {}, {}, std::atof(node.value.c_str()) <= 0.0});
		else if(node.key == "stability") condition.children.push_back({kind::constant, {}, {}, std::atof(node.value.c_str()) <= 0.0});
		// No janissary or qizilbash regiments exist at the start (none in the 1444 save), so any share or count above 0 is false.
		else if(node.key == "janissary_percentage" || node.key == "num_of_janissaries" || node.key == "num_of_qizilbash")
			condition.children.push_back({kind::constant, {}, {}, std::atof(node.value.c_str()) <= 0.0});
		else if(node.key == "is_year") condition.children.push_back({kind::constant, {}, {}, std::atoi(node.value.c_str()) <= 1444});
		else if((node.key == "adm" || node.key == "dip" || node.key == "mil") && !node.value.empty() && std::isdigit(static_cast<unsigned char>(node.value.front())))
			condition.children.push_back({kind::ruler_skill, node.value, node.key});
		else if((node.key == "is_revolutionary" || node.key == "is_revolution_target") && (yes || node.value == "no"))
			condition.children.push_back({kind::constant, {}, {}, !yes});
		else if(preview_is_country_fact(node.key)) condition.children.push_back({kind::fact, node.value, node.key});
		else if(node.key == "has_reform") condition.children.push_back({kind::reform, node.value});
		else if(node.key == "has_ruler_modifier") condition.children.push_back({kind::ruler_modifier, node.value});
		else if(node.key == "owns" && !node.value.empty() && std::isdigit(static_cast<unsigned char>(node.value.front())))
			condition.children.push_back({kind::owns, node.value});
		else if(node.key == "has_government_attribute") condition.children.push_back({kind::attribute, node.value});
		else if(node.key == "has_estate") condition.children.push_back({kind::estate, node.value});
		else if(node.key == "is_nomad" && (yes || node.value == "no")) condition.children.push_back({kind::nomad, {}, {}, yes});
		// No colonial nations or revolutionary republics exist at a historical start.
		else if((node.key == "is_colonial_nation" || node.key == "is_revolutionary_republic_trigger") && (yes || node.value == "no"))
			condition.children.push_back({kind::constant, {}, {}, !yes});
		// Possibly a scripted trigger: decided at evaluation through preview_start_context::scripted.
		else if(yes || node.value == "no") condition.children.push_back({kind::scripted, node.key, {}, yes});
		else condition.children.push_back({kind::unknown, node.key});
	}
	return condition;
}
inline std::optional<bool> preview_evaluate_start_condition(preview_start_condition const& condition, preview_start_context const& context,
		bool in_capital = false) {
	using kind = preview_start_condition::kind;
	switch(condition.type) {
	case kind::tag: return condition.value == context.tag;
	case kind::dlc: return context.dlcs && std::ranges::find(*context.dlcs, condition.value) != context.dlcs->end();
	case kind::constant: return condition.constant;
	case kind::year:
		if(!context.year) return std::nullopt;
		return context.year >= std::atoi(condition.value.c_str());
	case kind::unknown: return std::nullopt;
	case kind::scripted: {
		if(!context.scripted) return std::nullopt;
		const auto found = context.scripted->find(condition.value);
		static thread_local int depth = 0; // a scripted trigger that uses itself stays undecided
		if(found == context.scripted->end() || depth > 16) return std::nullopt;
		++depth;
		const auto value = preview_evaluate_start_condition(found->second, context, in_capital);
		--depth;
		if(!value) return std::nullopt;
		return *value == condition.constant;
	}
	case kind::reform:
		if(!context.reforms) return std::nullopt;
		return std::ranges::find(*context.reforms, condition.value) != context.reforms->end();
	case kind::attribute:
		if(!context.attributes) return std::nullopt;
		return std::ranges::find(*context.attributes, condition.value) != context.attributes->end();
	case kind::nomad:
		if(!context.nomad) return std::nullopt;
		return *context.nomad == condition.constant;
	case kind::estate:
		if(context.estates_present && std::ranges::find(*context.estates_present, condition.value) != context.estates_present->end()) return true;
		if(context.estates_absent && std::ranges::find(*context.estates_absent, condition.value) != context.estates_absent->end()) return false;
		return std::nullopt;
	case kind::ruler_skill: {
		if(!context.ruler_skills) return std::nullopt;
		const size_t k = condition.key == "adm" ? 0 : condition.key == "dip" ? 1 : 2;
		return (*context.ruler_skills)[k] >= std::atoi(condition.value.c_str());
	}
	case kind::capital_id:
		if(!context.capital_id) return std::nullopt;
		return std::to_string(context.capital_id) == condition.value;
	case kind::owned_any: {
		if(!context.owned_facts) return std::nullopt;
		auto province = context;
		bool unknown = false;
		for(auto const& facts : *context.owned_facts) {
			province.capital = facts;
			preview_start_condition all = condition;
			all.type = kind::all;
			const auto holds = preview_evaluate_start_condition(all, province, true);
			if(holds == true) return true;
			if(!holds) unknown = true;
		}
		return unknown ? std::nullopt : std::optional<bool>(false);
	}
	case kind::owned_development:
	case kind::owned_center_of_trade: {
		if(!context.owned_provinces) return std::nullopt;
		const int threshold = std::atoi(condition.value.c_str());
		return std::ranges::any_of(*context.owned_provinces, [&](auto const& p) {
			return (condition.type == kind::owned_development ? p.first : p.second) >= threshold;
		});
	}
	case kind::conditional: {
		if(condition.children.size() != 2) return std::nullopt;
		const auto limit = preview_evaluate_start_condition(condition.children[0], context, in_capital);
		const auto rest = preview_evaluate_start_condition(condition.children[1], context, in_capital);
		if(limit && !*limit) return true;
		if(limit) return rest;
		return rest && *rest ? std::optional<bool>(true) : std::nullopt;
	}
	case kind::country_flag:
		if(!context.country_flags) return false;
		return std::ranges::find(*context.country_flags, condition.value) != context.country_flags->end();
	case kind::country_modifier:
		if(!context.country_modifiers) return std::nullopt;
		return std::ranges::find(*context.country_modifiers, condition.value) != context.country_modifiers->end();
	case kind::ruler_modifier:
		if(!context.ruler_modifiers) return std::nullopt;
		return std::ranges::find(*context.ruler_modifiers, condition.value) != context.ruler_modifiers->end();
	case kind::owned_terrain:
		if(!context.owned_terrains) return std::nullopt;
		return std::ranges::find(*context.owned_terrains, condition.value) != context.owned_terrains->end();
	case kind::accepted_culture:
		if(!context.accepted_cultures) return std::nullopt;
		return std::ranges::find(*context.accepted_cultures, condition.value) != context.accepted_cultures->end();
	case kind::num_of_cities:
		if(!context.owned_ids) return std::nullopt;
		return double(context.owned_ids->size()) >= std::atof(condition.value.c_str());
	case kind::owns:
		if(!context.owned_ids) return std::nullopt;
		return std::ranges::find(*context.owned_ids, unsigned(std::atoi(condition.value.c_str()))) != context.owned_ids->end();
	case kind::fact: {
		auto const& facts = in_capital ? context.capital : context.facts;
		const auto found = facts.find(condition.key);
		if(found == facts.end() || found->second.empty()) return std::nullopt;
		if(condition.value == "ROOT" && in_capital) { // a province's religion or culture against the country's
			const auto own = context.facts.find(condition.key == "culture" ? "primary_culture" : condition.key);
			if(own == context.facts.end() || own->second.empty()) return std::nullopt;
			return found->second == own->second;
		}
		if(condition.value == "ROOT") { // dominant_religion = ROOT: the state religion
			if(condition.key != "dominant_religion") return std::nullopt;
			const auto own = facts.find("religion");
			if(own == facts.end() || own->second.empty()) return std::nullopt;
			return found->second == own->second;
		}
		return found->second == condition.value;
	}
	default: break;
	}
	const bool capital = condition.type != kind::owner && (in_capital || condition.type == kind::capital);
	bool any_true = false, any_false = false, any_unknown = false;
	for(auto const& child : condition.children) {
		const auto result = preview_evaluate_start_condition(child, context, capital);
		if(!result) any_unknown = true;
		else if(*result) any_true = true;
		else any_false = true;
	}
	if(condition.type == kind::all || condition.type == kind::capital || condition.type == kind::owner) {
		if(any_false) return false;
		return any_unknown ? std::nullopt : std::optional<bool>(true);
	}
	// any / none (Paradox NOT is "none of")
	if(any_true) return condition.type == kind::any;
	if(any_unknown) return std::nullopt;
	return condition.type == kind::none;
}
inline std::optional<bool> preview_evaluate_start_condition(preview_start_condition const& condition, std::string_view tag,
		std::vector<std::string> const& dlcs) {
	return preview_evaluate_start_condition(condition, preview_start_context{tag, &dlcs});
}

// Mission series (missions/*.txt): slot, generic flag, potential, and missions with their row
// (`position`, defaulting to the previous mission's row + 1) and prerequisites.
struct preview_mission {
	std::string key, icon;
	int position = 0;
	std::vector<std::string> required;
	uint32_t document = 0, trigger = 0, effect = 0, ai_weight = 0; // the trigger, effect and ai_weight blocks in catalog.event_documents[document]
};
struct preview_mission_series {
	std::string key;
	int slot = 0;
	bool generic = false, country_shield = false; // has_country_shield: EU4 marks each mission with the country's shield
	preview_start_condition potential;
	std::vector<preview_mission> missions;
};
inline void read_preview_mission_series(mercator::eu4::script::Document const& doc, std::vector<preview_mission_series>& series, uint32_t document = 0) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		if(!doc.nodes[top].block) continue;
		preview_mission_series entry{doc.nodes[top].key};
		bool has_potential = false;
		int row = 0;
		for(auto child = doc.nodes[top].first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(!node.block) {
				if(node.key == "slot") entry.slot = int(preview_script_number(node.value));
				else if(node.key == "generic") entry.generic = node.value == "yes";
				else if(node.key == "has_country_shield") entry.country_shield = node.value == "yes";
				continue;
			}
			if(node.key == "potential") { entry.potential = read_preview_start_condition(doc, child); has_potential = true; continue; }
			if(node.key == "potential_on_load" || node.key == "ai") continue;
			preview_mission mission{node.key};
			mission.document = document;
			int position = 0;
			for(auto field = node.first_child; field; field = doc.nodes[field].next_sibling) {
				auto const& item = doc.nodes[field];
				if(item.block && item.key == "trigger") mission.trigger = field;
				else if(item.block && item.key == "ai_weight") mission.ai_weight = field;
				else if(item.block && item.key == "effect") mission.effect = field;
				if(!item.block && item.key == "icon") mission.icon = item.value;
				else if(!item.block && item.key == "position") position = int(preview_script_number(item.value));
				else if(item.block && item.key == "required_missions")
					for(auto required = item.first_child; required; required = doc.nodes[required].next_sibling) {
						auto const& name = doc.nodes[required]; // bare list items: the name is the value (or the key)
						if(name.block) continue;
						if(!name.value.empty()) mission.required.push_back(name.value);
						else if(!name.key.empty()) mission.required.push_back(name.key);
					}
			}
			row = position > 0 ? position : row + 1;
			mission.position = row;
			entry.missions.push_back(std::move(mission));
		}
		if(entry.slot >= 1 && entry.slot <= 5 && has_potential && !entry.missions.empty()) series.push_back(std::move(entry));
	}
}
// The series a country starts with: every series whose potential is known to hold stacks in its slot
// (continuations occupy later rows); a slot without a national series takes the valid generic ones.
// Series with undecidable potentials are skipped.
inline std::array<std::vector<preview_mission_series const*>, 5> preview_select_missions(
		std::vector<preview_mission_series> const& series, preview_start_context const& context) {
	std::array<std::vector<preview_mission_series const*>, 5> chosen{};
	// The country's own series (generic = no) all stack in their slots. Generic series follow, the last loaded first
	// (a regional series overrides 00_Generic_missions.txt's), each only where its rows lie wholly outside the span of
	// the rows already filled in the slot. Checked against the study's 1445 save (living countries, every slot):
	// - France without Domination keeps administrative_missions (rows 1 - 5) above france_expand_south_2 (rows 6 - 7);
	// - the Cherokee's slot 2 holds new_world_natives_missions_modernization (row 1) and not military_missions (1 - 5);
	// - their slot 1 (cherokee_1 rows 1 - 4, the natives' slot 1 rows 6 and 9) has no room for the row-5 generic series.
	// Matching countries: 251 of 665 with file order and equal rows only, 635 of 665 with this rule, scripted triggers and
	// is_emperor (MERCATOR_MISSION_DUMP writes the choice per country).
	const auto collides = [&](std::vector<preview_mission_series const*> const& slot, preview_mission_series const& entry) {
		int low = INT_MAX, high = INT_MIN, first = INT_MAX, last = INT_MIN;
		for(auto const* other : slot)
			for(auto const& a : other->missions) { low = std::min(low, a.position); high = std::max(high, a.position); }
		for(auto const& b : entry.missions) { first = std::min(first, b.position); last = std::max(last, b.position); }
		return !slot.empty() && first <= high && last >= low;
	};
	for(const bool generic : {false, true})
		for(size_t n = 0; n < series.size(); ++n) {
			auto const& entry = series[generic ? series.size() - 1 - n : n];
			auto& slot = chosen[size_t(entry.slot - 1)];
			if(entry.generic != generic || (generic && collides(slot, entry))) continue;
			if(const auto valid = preview_evaluate_start_condition(entry.potential, context); valid && *valid) slot.push_back(&entry);
		}
	return chosen;
}
inline std::array<std::vector<preview_mission_series const*>, 5> preview_select_missions(
		std::vector<preview_mission_series> const& series, std::string_view tag, std::vector<std::string> const& dlcs) {
	return preview_select_missions(series, preview_start_context{tag, &dlcs});
}

// "1444.1.1" as yyyymmdd (14440101); 0 if unreadable.
// Days since year 0 of a yyyymmdd date in EU4's calendar (365-day years, no leap days).
inline int preview_calendar_days(uint32_t yyyymmdd) {
	static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const int year = int(yyyymmdd / 10000), month = int(yyyymmdd / 100 % 100), day = int(yyyymmdd % 100);
	return year * 365 + (month >= 1 && month <= 12 ? before[size_t(month - 1)] : 0) + std::max(0, day - 1);
}
inline uint32_t preview_history_date(std::string_view text) {
	int parts[3]{};
	size_t at = 0;
	for(int i = 0; i < 3; ++i) {
		const auto end = text.find('.', at);
		const auto field = text.substr(at, end == text.npos ? text.npos : end - at);
		if(field.empty() || std::from_chars(field.data(), field.data() + field.size(), parts[i]).ec != std::errc{}) return 0;
		if(end == text.npos) { if(i != 2) return 0; break; }
		at = end + 1;
	}
	return parts[0] > 0 && parts[1] >= 1 && parts[1] <= 12 && parts[2] >= 1 && parts[2] <= 31 ?
		uint32_t(parts[0]) * 10000 + uint32_t(parts[1]) * 100 + uint32_t(parts[2]) : 0;
}

// Subjects at a date from history/diplomacy: `dependency` blocks (with their `subject_type`) and `union`
// blocks (personal unions), active when start_date <= date < end_date.
struct preview_subject_relation {
	std::string overlord, subject, type;
	uint32_t start = 0; // the history's start_date
};
inline void read_preview_subject_relations(mercator::eu4::script::Document const& doc, uint32_t date,
		std::vector<preview_subject_relation>& relations) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& block = doc.nodes[top];
		// history/diplomacy: `vassal`, `march`, `union` (personal union) and `dependency` (with subject_type) blocks.
		if(!block.block || (block.key != "dependency" && block.key != "union" && block.key != "vassal" && block.key != "march")) continue;
		preview_subject_relation relation{{}, {}, block.key == "union" ? "personal_union" : block.key == "march" ? "march" : "vassal"};
		uint32_t start = 0, end = 0;
		for(auto child = block.first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			if(node.block) continue;
			if(node.key == "first") relation.overlord = node.value;
			else if(node.key == "second") relation.subject = node.value;
			else if(node.key == "subject_type") { relation.type = node.value; std::erase(relation.type, '"'); }
			else if(node.key == "start_date") start = preview_history_date(node.value);
			else if(node.key == "end_date") end = preview_history_date(node.value);
		}
		relation.start = start;
		if(!relation.overlord.empty() && !relation.subject.empty() && start && start <= date && (!end || date < end))
			relations.push_back(std::move(relation));
	}
}

// history/diplomacy pairs of one kind (`alliance`, `royal_marriage`, `guarantee`) in effect at the date: first, second.
inline void read_preview_diplomatic_pairs(mercator::eu4::script::Document const& doc, uint32_t date, std::string_view kind,
		std::vector<std::pair<std::string, std::string>>& pairs) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& block = doc.nodes[top];
		if(!block.block || block.key != (kind == "trade_league" ? std::string_view("alliance") : kind)) continue;
		std::string first, second;
		uint32_t start = 0, end = 0;
		bool league = false;
		for(auto child = block.first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& node = doc.nodes[child];
			// alliance = { trade_league = 1 }: a trade league membership (Hanseatic_League.txt), not an alliance (the 1444 save
			// lists the members as HSA's extended_allies, its allies empty). `kind` "trade_league" reads only those.
			if(node.key == "trade_league") league = node.value != "0" && node.value != "no";
			if(node.key == "first") first = node.value;
			else if(node.key == "second") second = node.value;
			else if(node.key == "start_date") start = preview_history_date(node.value);
			else if(node.key == "end_date") end = preview_history_date(node.value);
		}
		if(kind == "trade_league") { if(!league) continue; }
		else if(league) continue;
		if(!first.empty() && !second.empty() && start && start <= date && (!end || date < end)) pairs.emplace_back(first, second);
	}
}
// Whole years from a history birth date ("1403.2.22") to a yyyymmdd scenario date; -1 if unreadable.
inline int preview_age_at(std::string_view birth, uint32_t date) {
	int parts[3]{};
	size_t at = 0;
	for(int i = 0; i < 3; ++i) {
		const auto end = birth.find('.', at);
		const auto field = birth.substr(at, end == birth.npos ? birth.npos : end - at);
		if(field.empty() || std::from_chars(field.data(), field.data() + field.size(), parts[i]).ec != std::errc{}) return -1;
		if(end == birth.npos) { if(i != 2) return -1; break; }
		at = end + 1;
	}
	const int year = int(date / 10000), month = int(date / 100 % 100), day = int(date % 100);
	int age = year - parts[0];
	if(month < parts[1] || (month == parts[1] && day < parts[2])) --age;
	return age >= 0 && age < 150 ? age : -1;
}

// Arrow pieces of a mission-grid cell (one tier, one slot), as countrymissionsview_missions_entry places them.
enum preview_mission_arrow : uint16_t {
	mission_arrow_top = 1 << 0,          // arrow_half_top: stem below the cell's mission
	mission_arrow_skip_tier = 1 << 1,    // skip_tier: vertical through the next tier
	mission_arrow_end_center = 1 << 2,   // arrow_half_bottom_center: arrowhead into the mission below
	mission_arrow_end_left = 1 << 3,     // arrow_half_bottom_left: arrowhead arriving from the left
	mission_arrow_end_right = 1 << 4,    // arrow_half_bottom_right: arrowhead arriving from the right
	mission_arrow_out_left = 1 << 5,     // left_branch_out: stem turning left
	mission_arrow_out_right = 1 << 6,    // right_branch_out: stem turning right
	mission_arrow_in_left = 1 << 7,      // left_branch_in: line from the left turning down
	mission_arrow_in_right = 1 << 8,     // right_branch_in: line from the right turning down
	mission_arrow_skip_slot = 1 << 9,    // skip_slot: line across this slot
};
// Adds the pieces for one prerequisite: parent at (row, slot) above child at (child_row, child_slot), 1-based.
// The line drops in the parent's slot and turns in the gap above the child's tier.
inline void preview_add_mission_arrow(std::vector<std::array<uint16_t, 5>>& cells, unsigned row, unsigned slot,
		unsigned child_row, unsigned child_slot) {
	if(child_row <= row || !slot || !child_slot || slot > 5 || child_slot > 5) return;
	if(cells.size() < child_row) cells.resize(child_row);
	auto cell = [&](unsigned r, unsigned s) -> uint16_t& { return cells[r - 1][s - 1]; };
	// countrymissionsview.cpp (FUN_140fc32b0): a child in the same column gets arrow_half_top on its parent and
	// skip_tier down the rows between; one in another column gets only the parent's branch-out piece (its sprite
	// carries the downward stroke). Either way the cell above the child holds the end (and branch-in) pieces.
	const unsigned turn = child_row - 1;
	if(child_slot == slot) {
		cell(row, slot) |= mission_arrow_top;
		for(unsigned r = row; r + 1 < child_row; ++r) cell(r, slot) |= mission_arrow_skip_tier;
		cell(turn, slot) |= mission_arrow_end_center;
		return;
	}
	const bool right = child_slot > slot;
	cell(row, slot) |= right ? mission_arrow_out_right : mission_arrow_out_left;
	for(unsigned s = std::min(slot, child_slot) + 1; s < std::max(slot, child_slot); ++s) cell(turn, s) |= mission_arrow_skip_slot;
	cell(turn, child_slot) |= right ? (mission_arrow_in_left | mission_arrow_end_left) : (mission_arrow_in_right | mission_arrow_end_right);
}

// Estates (common/estates): icon frame in GFX_estates_icons and the trigger deciding whether a country has it.
struct preview_estate {
	std::string key;
	int icon = 0;
	preview_start_condition trigger;
	// Influence: base_influence plus each influence_modifier whose trigger holds.
	double base_influence = 0;
	std::vector<std::pair<preview_start_condition, double>> influence_modifiers;
	// Per influence_modifier: its trigger reads province_has_center_of_trade_of_level (burghers' and vaisyas' EST_VAL_COT).
	// Centres of trade are not yet set when the start's land is distributed, so these do not count toward it.
	std::vector<char> needs_center_of_trade;
	// custom_name = { desc trigger }: the name shown instead of the key's, the first whose trigger holds (eu4.exe
	// FUN_1407247d0 walks them in file order and stops at the first match).
	std::vector<std::pair<preview_start_condition, std::string>> custom_names;
	std::array<int, 3> color{}; // `color`: the estate's slice in the estates view's land pie
};
inline void read_preview_estates(mercator::eu4::script::Document const& doc, std::vector<preview_estate>& estates) {
	if(doc.nodes.empty()) return;
	for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& node = doc.nodes[top];
		if(!node.block || node.key == "estate_special") continue;
		preview_estate estate{node.key};
		bool has_trigger = false;
		for(auto child = node.first_child; child; child = doc.nodes[child].next_sibling) {
			auto const& field = doc.nodes[child];
			if(!field.block && field.key == "icon") estate.icon = int(preview_script_number(field.value));
			else if(field.block && field.key == "trigger") { estate.trigger = read_preview_start_condition(doc, child); has_trigger = true; }
			else if(!field.block && field.key == "base_influence") estate.base_influence = preview_script_number(field.value);
			else if(field.block && field.key == "color") {
				size_t k = 0;
				for(auto c = field.first_child; c && k < 3; c = doc.nodes[c].next_sibling) estate.color[k++] = int(preview_script_number(doc.nodes[c].value));
			}
			else if(field.block && field.key == "custom_name") {
				preview_start_condition condition{preview_start_condition::kind::unknown, "custom_name"};
				std::string desc;
				for(auto part = field.first_child; part; part = doc.nodes[part].next_sibling) {
					auto const& item = doc.nodes[part];
					if(item.block && item.key == "trigger") condition = read_preview_start_condition(doc, part);
					else if(!item.block && item.key == "desc") desc = item.value;
				}
				if(!desc.empty()) estate.custom_names.emplace_back(std::move(condition), std::move(desc));
			}
			else if(field.block && field.key == "influence_modifier") {
				preview_start_condition condition{preview_start_condition::kind::unknown, "influence_modifier"};
				double value = 0;
				bool center_of_trade = false;
				const auto scan = [&](auto&& self, uint32_t at) -> void {
					for(auto n = doc.nodes[at].first_child; n; n = doc.nodes[n].next_sibling) {
						if(doc.nodes[n].key == "province_has_center_of_trade_of_level") center_of_trade = true;
						if(doc.nodes[n].block) self(self, n);
					}
				};
				scan(scan, child);
				for(auto part = field.first_child; part; part = doc.nodes[part].next_sibling) {
					auto const& item = doc.nodes[part];
					if(item.block && item.key == "trigger") condition = read_preview_start_condition(doc, part);
					else if(!item.block && item.key == "influence") value = preview_script_number(item.value);
				}
				estate.influence_modifiers.emplace_back(std::move(condition), value);
				estate.needs_center_of_trade.push_back(center_of_trade ? 1 : 0);
			}
		}
		if(has_trigger) estates.push_back(std::move(estate));
	}
}

// Whether EU4 shows a modifier as a percentage. The installed definitions do not say; this follows
// the convention that whole-number values and the yearly/monthly accumulators are flat amounts.
inline bool preview_modifier_is_percent(std::string_view key, double value) {
	// eu4.exe's own flag where the modifier is one of its registered ones (eu4_modifier_flags); the rules below are the
	// fallback for modifiers made at load (estate influence and loyalty, ...).
	if(const auto flags = eu4_modifier_flags_of(key)) return (*flags & eu4_modifier_percent) != 0;
	static constexpr std::string_view flat[]{"navy_tradition", "army_tradition", "prestige", "legitimacy", "devotion",
		"horde_unity", "republican_tradition", "meritocracy", "inflation_reduction", "papal_influence", "max_absolutism",
		"land_morale", "naval_morale", "military_tactics", "supply_limit", "maneuver_value", "infantry_fire", "infantry_shock",
		"cavalry_fire", "cavalry_shock", "artillery_fire", "artillery_shock"};
	if(key.starts_with("yearly_") || key.starts_with("monthly_")) return false;
	if(std::ranges::find(flat, key) != std::end(flat)) return key == "land_morale" || key == "naval_morale" ? std::abs(value) < 1 : false;
	return value != std::floor(value);
}
// The colour code FUN_1408e6c70 opens a value with: yellow at zero or for neutral modifiers; otherwise green when the
// value is on the modifier's good side (eu4_modifier_good: above zero), red when not. Modifiers eu4.exe makes at load
// count as good when positive.
inline char const* preview_modifier_colour(std::string_view key, double value) {
	const auto flags = eu4_modifier_flags_of(key);
	if(value == 0 || (flags && (*flags & eu4_modifier_neutral))) return "\u00a7Y";
	const bool good_positive = !flags || (*flags & eu4_modifier_good);
	return (value > 0) == good_positive ? "\u00a7G" : "\u00a7R";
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
// EU4 lists a set of modifiers (a group's traditions, the icon an idea shows) in its engine's own modifier order,
// not the script's: French traditions show manpower before diplomatic reputation, and "Lessons of the Hundred
// Years' War" shows the land morale icon, not army tradition's. No script file records that order. The engine's
// modifier names sit in eu4.exe's string data in definition order, so each key's (last) offset there ranks it.
// The executable is only read. Keys it does not contain, or a missing executable, keep the script order.
inline std::unordered_map<std::string, size_t> preview_engine_modifier_order(std::filesystem::path const& executable,
		std::unordered_set<std::string> const& keys) {
	std::unordered_map<std::string, size_t> order;
	std::ifstream stream(executable, std::ios::binary);
	if(!stream || keys.empty()) return order;
	const std::string data(std::istreambuf_iterator<char>{stream}, {});
	size_t start = 0;
	for(size_t i = 0; i <= data.size(); ++i) {
		if(i < data.size() && data[i] != '\0') continue;
		if(i > start && i - start < 96) {
			const std::string_view token(data.data() + start, i - start);
			if(const auto found = keys.find(std::string(token)); found != keys.end()) order[*found] = start;
		}
		start = i + 1;
	}
	return order;
}
inline void preview_sort_modifiers(preview_modifier_list& modifiers, std::unordered_map<std::string, size_t> const& order) {
	std::ranges::stable_sort(modifiers, [&](auto const& a, auto const& b) {
		const auto x = order.find(a.first), y = order.find(b.first);
		if(x == order.end() || y == order.end()) return x != order.end() && y == order.end();
		return x->second < y->second;
	});
}
// A modifier's value as eu4.exe writes it (FUN_1408e6c70). The value is held in thousandths and its digits are cut,
// not rounded, except where eu4.exe first adds +-5 (two-decimal values). '+' only above zero.
//  - No value: has_banners, has_carolean and the local_has_<unit> modifiers (indexes 0x104-0x105, 0x1d0-0x1d1 and the
//    0x226 / 0x277 bitmask sets).
//  - yearly_innovativeness: three decimals below 1, else two. global/local_autonomy: two decimals, three when the
//    thousandths digit is set. army/navy_tradition: two decimals (rounded). tax_income / global_tax_income: two
//    decimals (rounded) and the ducat sign. local/global_manpower: x 1000 as a whole number (men). local/global_sailors
//    and the whole-number set below: whole numbers. liberty_desire and reduced_liberty_desire(_on_same/other_continent):
//    one decimal and '%'. monthly_piety, yearly_patriarch_authority, monthly_piety_accelerator: x 100, one decimal.
//  - Otherwise percentages (flag 0x01) x 100 with one decimal and '%', the rest two decimals (rounded).
inline std::string preview_tradition_value_text(std::string_view key, double value) {
	static constexpr std::array<std::string_view, 16> no_value{"has_banners", "local_has_banners", "has_carolean", "local_has_carolean",
		"local_has_tercio", "local_has_musketeers", "local_has_samurai", "local_has_geobukseon", "local_has_man_of_war", "local_has_galleon",
		"local_has_galleass", "local_has_caravel", "local_has_voc_indiamen", "local_has_streltsy", "local_has_qizilbash", "local_has_mamluks"};
	if(std::ranges::find(no_value, key) != no_value.end()) return {};
	// FUN_1408e6c70 writes these modifiers as whole numbers (value x 1000 / 1000, truncated), e.g. a reform's
	// governing_capacity "+50". Their indexes are picked by bitmasks there; the names are from the modifier table.
	static constexpr std::array<std::string_view, 38> whole{"fort_level", "advisor_pool", "free_leader_pool", "diplomatic_upkeep",
		"years_of_nationalism", "local_years_of_nationalism", "num_accepted_cultures", "allowed_num_of_buildings",
		"allowed_num_of_manufactories", "country_admin_power", "country_diplomatic_power", "country_military_power",
		"artillery_levels_available_vs_fort", "possible_policy", "free_policy", "possible_adm_policy", "possible_dip_policy",
		"possible_mil_policy", "free_adm_policy", "free_dip_policy", "free_mil_policy", "global_allowed_num_of_buildings",
		"relation_with_heretics", "governing_capacity", "local_governing_cost_increase", "state_governing_cost_increase",
		"relation_with_heathens", "relation_with_same_religion", "relation_with_same_culture", "relation_with_same_culture_group",
		"relation_with_accepted_culture", "relation_with_other_culture", "national_focus_years", "reasons_to_elect",
		"reverse_relation_with_same_religion", "global_allowed_num_of_manufactories", "reverse_relation_with_heretic_religion",
		"reverse_relation_with_heathen_religion"};
	const long long v = std::llround(value * 1000.0);
	const std::string sign = v > 0 ? "+" : "";
	// t thousandths with `decimals` digits after the point, cut.
	const auto fixed = [](long long t, int decimals) {
		std::string out = t < 0 ? "-" : "";
		const long long a = t < 0 ? -t : t;
		out += std::to_string(a / 1000);
		if(decimals > 0) {
			char frac[8];
			std::snprintf(frac, sizeof frac, "%03lld", a % 1000);
			out += '.';
			out.append(frac, size_t(decimals));
		}
		return out;
	};
	const auto rounded = [](long long t) { return t > 0 ? t + 5 : t < 0 ? t - 5 : t; };
	if(key == "yearly_innovativeness") return sign + fixed(v, (v < 0 ? -v : v) < 1000 ? 3 : 2);
	if(key == "global_autonomy" || key == "local_autonomy") return sign + fixed(v, v % 10 != 0 ? 3 : 2);
	if(key == "army_tradition" || key == "navy_tradition") return sign + fixed(rounded(v), 2);
	if(key == "tax_income" || key == "global_tax_income") return sign + fixed(rounded(v), 2) + "\xc2\xa4"; // U+00A4, drawn as the ducat icon
	if(key == "local_manpower" || key == "global_manpower") return sign + std::to_string(v);
	if(key == "local_sailors" || key == "global_sailors" || std::ranges::find(whole, key) != whole.end()) return sign + std::to_string(v / 1000);
	if(key == "liberty_desire" || key == "reduced_liberty_desire" || key == "reduced_liberty_desire_on_same_continent" ||
			key == "reduced_liberty_desire_on_other_continent")
		return sign + fixed(v, 1) + "%";
	if(key == "monthly_piety" || key == "yearly_patriarch_authority" || key == "monthly_piety_accelerator") return sign + fixed(v * 100, 1);
	if(preview_modifier_is_percent(key, value)) return sign + fixed(v * 100, 1) + "%";
	return sign + fixed(rounded(v), 2);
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
