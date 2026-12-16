#pragma once
#include "mercator/eu4/data_files.hpp"
#include "mercator/eu4/scenario.hpp"
#include "mercator/eu4/script.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

// Dated province history the pinned SDK leaves unevaluated (forts, buildings, capital city,
// centres of trade, parliament seats), replayed to the scenario start date.
namespace extension {
// Calls `assign(node, index)` for every assignment in effect at `date` (scalars and effect blocks
// such as add_permanent_province_modifier): undated ones first, then the contents of dated blocks up
// to and including `date` in chronological order. Dated blocks themselves are never passed.
template<class Assign>
void replay_province_history(mercator::eu4::script::Document const& document, uint32_t date, Assign assign) {
	if(document.nodes.empty()) return;
	const auto apply = [&](uint32_t parent) {
		for(auto key = document.nodes[parent].first_child; key; key = document.nodes[key].next_sibling)
			if(!document.nodes[key].block || !mercator::eu4::script::date_key(document.nodes[key].key)) assign(document.nodes[key], key);
	};
	apply(0);
	std::vector<std::pair<uint32_t, uint32_t>> dated;
	for(auto child = document.nodes[0].first_child; child; child = document.nodes[child].next_sibling) {
		const auto& node = document.nodes[child];
		const auto when = mercator::eu4::script::date_key(node.key);
		if(node.block && when && when <= date) dated.emplace_back(when, child);
	}
	std::stable_sort(dated.begin(), dated.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
	for(const auto& event : dated) apply(event.second);
}

// Country facts the SDK snapshot leaves out, replayed to the start date: government reforms (a new
// `government` clears them) and accepted cultures.
struct preview_country_record {
	std::vector<std::string> reforms, accepted_cultures;
	std::vector<std::string> privileges; // set_estate_privilege before the date
	// Effects the record does not read itself, run at load through the event effects (add_prestige, add_army_tradition,
	// change_estate_land_share and its scripted forms, add_truce_with, if blocks): node indices in history order.
	std::vector<uint32_t> effects;
	std::vector<std::string> historical_friends, historical_rivals; // historical_friend / historical_rival tags (country+0x7f8 / +0x820)
	std::string secondary_religion; // secondary_religion (Tengri syncretism)
	std::string national_focus; // national_focus = ADM / DIP / MIL (ten 1444 histories: France DIP, Castile MIL, ...)
	std::vector<std::string> ruler_modifiers; // add_ruler_modifier names since the last `monarch`
	// set_country_flag / add_country_modifier up to the date, less clr_country_flag / remove_country_modifier (also run
	// as effects at load, through `effects`).
	std::vector<std::string> country_flags, country_modifiers;
	bool ruler_female = false; // the last `monarch` has female = yes
	// The last `monarch`'s adm / dip / mil read without regard to case (-1 when not given): 900 histories write ADM = / MIL =,
	// which the SDK's record misses (Orissa's MIL = 6 gave army tradition 5 instead of the save's 17).
	std::array<int, 3> ruler_skills_any_case{-1, -1, -1};
	std::string ruler_culture; // the last `monarch`'s culture = X (empty: the country's primary culture)
	std::string ruler_religion, heir_culture, heir_religion; // the last monarch's religion, the last heir's culture and religion
	std::vector<std::string> ruler_personalities; // add_ruler_personality since the last `monarch`
	std::vector<std::string> ruler_flags; // set_ruler_flag since the last `monarch`
	std::vector<uint32_t> ruler_flag_dates; // each one's date (YYYYMMDD; 0 unknown)
	// set_heir_flag with its date: the heir of the start has them unless a later-dated `heir` replaced it (the 1444 save
	// gives Aragon's heir Joan joan_trastamara_flag, set on the same date just before her heir block).
	std::vector<std::pair<std::string, uint32_t>> heir_flags;
	bool ruler_leader = false; // the last `monarch` has a leader block (the ruler is a general)
	bool elector = false; // `elector = yes` (a Holy Roman Empire elector)
	bool ruler_regent = false; // the last `monarch` has regent = yes (a regency council)
	double mercantilism = 10; // `mercantilism = N` (the game's start value is 10)
	// The last heir block (female, claim) and the consort (queen block) since the last monarch.
	bool heir_female = false;
	double heir_claim = 0;
	// The last heir block's death_date is on or before the start: no heir (the 1444 save has none for 14 of the 16
	// histories like this, Granada's Muhammad of 1411 among them; Brabant and Holland have one).
	bool heir_dead = false;
	struct person { std::string name, dynasty, birth, country; std::array<int, 3> skills{}; bool female = true; bool present = false; };
	person consort;
	std::string heir_birth; // the last heir's birth_date (any case: some files write birth_Date)
	double piety = 0, army_professionalism = 0; // add_piety / add_army_professionalism sums
	uint32_t ruler_inauguration = 0; // the date (YYYYMMDD) of the last `monarch` entry; 0 when undated
	// The last `monarch`'s name, dynasty and skills (keys in any case), for rulers the scenario leaves out.
	std::string ruler_name, ruler_dynasty;
	std::array<int, 3> ruler_skills{};
	bool ruler_present = false;
};
inline preview_country_record historical_country_record(mercator::eu4::script::Document const& document, uint32_t date) {
	preview_country_record record;
	std::unordered_map<uint32_t, uint32_t> entry_dates; // node index -> the date of the block holding it
	if(!document.nodes.empty())
		for(auto child = document.nodes[0].first_child; child; child = document.nodes[child].next_sibling)
			if(const auto when = mercator::eu4::script::date_key(document.nodes[child].key); when && document.nodes[child].block)
				for(auto inner = document.nodes[child].first_child; inner; inner = document.nodes[inner].next_sibling) entry_dates[inner] = when;
	replay_province_history(document, date, [&](mercator::eu4::script::Node const& node, uint32_t index) {
		if(node.key == "set_country_flag" && !node.value.empty()) { if(std::ranges::find(record.country_flags, node.value) == record.country_flags.end()) record.country_flags.push_back(node.value); }
		else if(node.key == "clr_country_flag") std::erase(record.country_flags, node.value);
		else if(node.key == "remove_country_modifier") std::erase(record.country_modifiers, node.value);
		else if(node.key == "add_country_modifier" && node.block)
			for(auto child = node.first_child; child; child = document.nodes[child].next_sibling)
				if(!document.nodes[child].block && document.nodes[child].key == "name" &&
						std::ranges::find(record.country_modifiers, document.nodes[child].value) == record.country_modifiers.end())
					record.country_modifiers.push_back(document.nodes[child].value);
		if(node.key == "add_prestige" || node.key == "add_army_tradition" || node.key == "change_estate_land_share" || node.key == "add_truce_with" ||
				node.key == "set_country_flag" || node.key == "clr_country_flag" || node.key == "add_country_modifier" || node.key == "remove_country_modifier" ||
				// Event targets (Anbennar's R51 raj_raja_global_target, R52 raj_vizier_global_target, P22 mangrove_leader):
				// on_startup and the missions read them (Harbor #505).
				node.key == "save_event_target_as" || node.key == "save_global_event_target_as" ||
				(node.key == "if" && node.block) || (node.block && node.key.ends_with("_land_share_effect")) ||
				// Area and region scopes (Aragon's 1443 catalonia_area = { add_local_autonomy = 90 }: the 1444 save has 91-92
				// in Girona, Barcelona, Urgell, Rosello and Tarragona).
				(node.block && (node.key.ends_with("_area") || node.key.ends_with("_region"))))
			record.effects.push_back(index);
		if(node.block) {
			if(node.key == "monarch") {
				record.ruler_modifiers.clear();
				record.ruler_personalities.clear();
				record.ruler_flags.clear();
				record.ruler_flag_dates.clear();
				record.ruler_female = false;
				record.ruler_regent = false;
				record.ruler_leader = false;
				record.ruler_culture.clear();
				record.ruler_religion.clear();
				record.ruler_skills_any_case = {-1, -1, -1};
				record.consort = {};
				if(const auto when = entry_dates.find(index); when != entry_dates.end()) record.ruler_inauguration = when->second; else record.ruler_inauguration = 0;
				record.ruler_present = true;
				record.ruler_name.clear(); record.ruler_dynasty.clear(); record.ruler_skills = {};
				for(auto child = node.first_child; child; child = document.nodes[child].next_sibling) {
					std::string key = document.nodes[child].key;
					for(auto& ch : key) ch = char(std::tolower(static_cast<unsigned char>(ch)));
					if(key == "name") record.ruler_name = document.nodes[child].value;
					else if(key == "dynasty") record.ruler_dynasty = document.nodes[child].value;
					else if(key == "adm") record.ruler_skills[0] = std::atoi(document.nodes[child].value.c_str());
					else if(key == "dip") record.ruler_skills[1] = std::atoi(document.nodes[child].value.c_str());
					else if(key == "mil") record.ruler_skills[2] = std::atoi(document.nodes[child].value.c_str());
				}
				for(auto child = node.first_child; child; child = document.nodes[child].next_sibling)
					if(document.nodes[child].key == "female") record.ruler_female = document.nodes[child].value == "yes";
					else if(document.nodes[child].key == "culture") record.ruler_culture = document.nodes[child].value;
					else if(document.nodes[child].key == "religion") record.ruler_religion = document.nodes[child].value;
					else if(document.nodes[child].key == "regent") record.ruler_regent = document.nodes[child].value == "yes";
					else if(document.nodes[child].key == "leader" && document.nodes[child].block) record.ruler_leader = true;
					else if(!document.nodes[child].block) {
						std::string key = document.nodes[child].key;
						for(auto& ch : key) ch = char(std::tolower(static_cast<unsigned char>(ch)));
						if(key == "adm") record.ruler_skills_any_case[0] = std::atoi(document.nodes[child].value.c_str());
						else if(key == "dip") record.ruler_skills_any_case[1] = std::atoi(document.nodes[child].value.c_str());
						else if(key == "mil") record.ruler_skills_any_case[2] = std::atoi(document.nodes[child].value.c_str());
					}
			}
			else if(node.key == "heir" || node.key == "queen") {
				preview_country_record::person p;
				p.present = true;
				std::string person_culture, person_religion;
				p.female = node.key == "queen";
				for(auto child = node.first_child; child; child = document.nodes[child].next_sibling) {
					auto const& f = document.nodes[child];
					// Keys are case-insensitive in the game's scripts (126 heirs are written birth_Date).
					std::string key = f.key;
					for(auto& ch : key) ch = char(std::tolower(static_cast<unsigned char>(ch)));
					if(key == "name") p.name = f.value;
					else if(f.key == "dynasty") p.dynasty = f.value;
					else if(key == "birth_date") p.birth = f.value;
					else if(f.key == "country_of_origin") p.country = f.value;
					else if(f.key == "culture") person_culture = f.value;
					else if(f.key == "religion") person_religion = f.value;
					else if(f.key == "female") p.female = f.value == "yes";
					else if(key == "adm") p.skills[0] = std::atoi(f.value.c_str());
					else if(key == "dip") p.skills[1] = std::atoi(f.value.c_str());
					else if(key == "mil") p.skills[2] = std::atoi(f.value.c_str());
					else if(f.key == "claim" && node.key == "heir") record.heir_claim = std::atof(f.value.c_str());
					else if(key == "death_date" && mercator::eu4::script::date_key(f.value) && mercator::eu4::script::date_key(f.value) <= date) p.present = false;
				}
				if(node.key == "heir") {
					record.heir_female = p.female; record.heir_birth = p.birth;
					record.heir_dead = !p.present;
					record.heir_culture = person_culture; record.heir_religion = person_religion;
					const auto when = entry_dates.find(index);
					const uint32_t at = when == entry_dates.end() ? 0 : when->second;
					std::erase_if(record.heir_flags, [&](auto const& f) { return f.second < at; });
				}
				else record.consort = std::move(p);
			}
			else if(node.key == "add_ruler_modifier")
				for(auto child = node.first_child; child; child = document.nodes[child].next_sibling)
					if(!document.nodes[child].block && document.nodes[child].key == "name") record.ruler_modifiers.push_back(document.nodes[child].value);
			return;
		}
		if(node.key == "add_ruler_personality" && !node.value.empty()) record.ruler_personalities.push_back(node.value);
		else if(node.key == "set_ruler_flag" && !node.value.empty()) { // repeats kept, as before (Anbennar's I29 starts with one)
			const auto when = entry_dates.find(index);
			record.ruler_flags.push_back(node.value);
			record.ruler_flag_dates.push_back(when == entry_dates.end() ? 0u : when->second);
		}
		else if(node.key == "set_heir_flag" && !node.value.empty()) {
			const auto when = entry_dates.find(index);
			record.heir_flags.emplace_back(node.value, when == entry_dates.end() ? 0u : when->second);
		}
		else if(node.key == "clr_heir_flag") std::erase_if(record.heir_flags, [&](auto const& f) { return f.first == node.value; });
		else if(node.key == "elector") record.elector = node.value == "yes";
		else if(node.key == "mercantilism") record.mercantilism = std::atof(node.value.c_str());
		else if(node.key == "add_piety") record.piety += std::atof(node.value.c_str());
		else if(node.key == "add_army_professionalism") record.army_professionalism += std::atof(node.value.c_str());
		else if(node.key == "clr_ruler_flag") {
			if(const auto at = std::ranges::find(record.ruler_flags, node.value); at != record.ruler_flags.end()) {
				record.ruler_flag_dates.erase(record.ruler_flag_dates.begin() + (at - record.ruler_flags.begin()));
				record.ruler_flags.erase(at);
			}
		}
		else if(node.key == "remove_ruler_personality") std::erase(record.ruler_personalities, node.value);
		else if(node.key == "clear_scripted_personalities") record.ruler_personalities.clear();
		else if(node.key == "government") record.reforms.clear();
		else if(node.key == "secondary_religion") record.secondary_religion = node.value;
		else if(node.key == "national_focus") record.national_focus = node.value;
		else if((node.key == "historical_friend" || node.key == "add_historical_friend") && !node.value.empty()) record.historical_friends.push_back(node.value);
		else if((node.key == "historical_rival" || node.key == "add_historical_rival") && !node.value.empty()) record.historical_rivals.push_back(node.value);
		else if(node.key == "add_government_reform" && !node.value.empty() &&
				std::find(record.reforms.begin(), record.reforms.end(), node.value) == record.reforms.end())
			record.reforms.push_back(node.value);
		else if(node.key == "add_accepted_culture" && !node.value.empty() &&
				std::find(record.accepted_cultures.begin(), record.accepted_cultures.end(), node.value) == record.accepted_cultures.end())
			record.accepted_cultures.push_back(node.value);
		else if(node.key == "remove_accepted_culture")
			std::erase(record.accepted_cultures, node.value);
		else if(node.key == "set_estate_privilege" && !node.value.empty()) {
			std::string privilege(node.value);
			std::erase(privilege, '"');
			if(std::find(record.privileges.begin(), record.privileges.end(), privilege) == record.privileges.end()) record.privileges.push_back(privilege);
		}
	});
	return record;
}

inline unsigned historical_fort_level(mercator::eu4::script::Document const& document, uint32_t date) {
	constexpr std::array<std::string_view, 4> names{"fort_15th", "fort_16th", "fort_17th", "fort_18th"};
	std::array<bool, names.size()> active{};
	replay_province_history(document, date, [&](mercator::eu4::script::Node const& node, uint32_t) {
		const auto match = std::find(names.begin(), names.end(), node.key);
		if(match != names.end() && (node.value == "yes" || node.value == "no"))
			active[size_t(match - names.begin())] = node.value == "yes";
	});
	for(auto level = unsigned(active.size()); level; --level)
		if(active[level - 1]) return level;
	return 0;
}

// Province facts the pinned SDK leaves in `unhandled_history_keys`.
struct preview_province_record {
	std::string capital;
	std::vector<std::string> buildings; // in `building_keys` order
	std::vector<std::string> modifiers; // permanent province modifiers, in application order
	std::vector<std::string> triggered_modifiers; // add_province_triggered_modifier names
	unsigned center_of_trade = 0;
	std::vector<std::string> latent_goods; // latent_trade_goods = { ... }: goods the province can later reveal
	double local_autonomy = 0; // add_local_autonomy up to the start date
	bool parliament = false, city = false, hre = false;
	std::vector<std::string> discovered_by; // technology groups or tags (`discovered_by`) up to the start date
	int native_size = 0, native_ferocity = 0, native_hostileness = 0; // natives of an uncolonised province (history)
	// save_event_target_as / save_global_event_target_as names up to the start date, in history order (Anbennar's 20
	// holohana_target_* provinces; set at import, before on_startup reads them).
	std::vector<std::string> event_targets;
};

inline preview_province_record historical_province_record(mercator::eu4::script::Document const& document, uint32_t date,
		std::vector<std::string> const& building_keys) {
	preview_province_record record;
	std::vector<bool> built(building_keys.size());
	replay_province_history(document, date, [&](mercator::eu4::script::Node const& node, uint32_t index) {
		const bool yes = node.value == "yes", no = node.value == "no";
		if(node.block && node.key == "latent_trade_goods") {
			record.latent_goods.clear();
			for(auto child = node.first_child; child; child = document.nodes[child].next_sibling) {
				auto const& item = document.nodes[child];
				record.latent_goods.push_back(item.key.empty() ? item.value : item.key);
			}
			return;
		}
		if(node.block) {
			if(node.key != "add_permanent_province_modifier") return;
			for(auto child = node.first_child; child; child = document.nodes[child].next_sibling)
				if(!document.nodes[child].block && document.nodes[child].key == "name" &&
						std::ranges::find(record.modifiers, document.nodes[child].value) == record.modifiers.end())
					record.modifiers.push_back(document.nodes[child].value);
			(void)index;
		} else if(node.key == "remove_province_modifier") {
			std::erase(record.modifiers, node.value);
		} else if(node.key == "add_province_triggered_modifier") {
			if(std::ranges::find(record.triggered_modifiers, node.value) == record.triggered_modifiers.end()) record.triggered_modifiers.push_back(node.value);
		} else if(node.key == "remove_province_triggered_modifier") {
			std::erase(record.triggered_modifiers, node.value);
		} else if(node.key == "is_city" && (yes || no)) {
			record.city = yes;
		} else if(node.key == "capital") {
			std::string_view name = node.value;
			if(name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
			record.capital = name;
		} else if(node.key == "center_of_trade") {
			unsigned level = 0;
			const auto parsed = std::from_chars(node.value.data(), node.value.data() + node.value.size(), level);
			if(parsed.ec == std::errc{} && level <= 3) record.center_of_trade = level;
		} else if(node.key == "hre" && (yes || no)) {
			record.hre = yes;
		} else if(node.key == "add_local_autonomy") {
			record.local_autonomy = std::clamp(record.local_autonomy + std::atof(node.value.c_str()), 0.0, 100.0);
		} else if(node.key == "discovered_by") {
			if(std::ranges::find(record.discovered_by, node.value) == record.discovered_by.end()) record.discovered_by.push_back(node.value);
		} else if(node.key == "native_size") {
			record.native_size = std::atoi(node.value.c_str());
		} else if(node.key == "native_ferocity") {
			record.native_ferocity = std::atoi(node.value.c_str());
		} else if(node.key == "native_hostileness") {
			record.native_hostileness = std::atoi(node.value.c_str());
		} else if((node.key == "save_event_target_as" || node.key == "save_global_event_target_as") && !node.value.empty()) {
			record.event_targets.push_back(node.value);
		} else if(node.key == "seat_in_parliament" && (yes || no)) {
			record.parliament = yes;
		} else if(yes || no) {
			const auto match = std::ranges::find(building_keys, node.key);
			if(match != building_keys.end()) built[size_t(match - building_keys.begin())] = yes;
		}
	});
	for(size_t i = 0; i < built.size(); ++i)
		if(built[i]) record.buildings.push_back(building_keys[i]);
	return record;
}

// Top-level definitions of common/buildings in load order.
inline std::vector<std::string> read_preview_building_keys(mercator::eu4::DataFiles const& files) {
	std::vector<std::string> keys;
	for(auto const& entry : files.list("common/buildings", ".txt")) {
		const auto path = files.resolve(entry);
		std::ifstream stream(path, std::ios::binary);
		if(!stream) continue;
		const std::string source(std::istreambuf_iterator<char>{stream}, {});
		const auto document = mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
		if(document.nodes.empty()) continue;
		for(auto child = document.nodes[0].first_child; child; child = document.nodes[child].next_sibling) {
			auto const& node = document.nodes[child];
			if(node.block && !node.key.empty() && std::ranges::find(keys, node.key) == keys.end()) keys.push_back(node.key);
		}
	}
	return keys;
}

inline std::vector<std::filesystem::path> preview_province_history_paths(mercator::eu4::DataFiles const& files, size_t count) {
	std::vector<std::filesystem::path> history(count);
	for(auto const& path : files.list("history/provinces", ".txt")) {
		const auto filename = path.filename().native();
		const auto prefix_end = filename.find_first_not_of(L"0123456789");
		if(prefix_end == 0 || prefix_end == filename.npos || (filename[prefix_end] != L' ' && filename[prefix_end] != L'-'))
			continue;
		unsigned id = 0;
		for(size_t i = 0; i < prefix_end && id < history.size(); ++i)
			id = id * 10 + unsigned(filename[i] - L'0');
		if(id < history.size()) history[id] = path;
	}
	return history;
}

inline std::vector<preview_province_record> read_preview_province_records(mercator::eu4::DataFiles const& files,
		mercator::eu4::Scenario const& sdk, std::vector<std::string> const& building_keys) {
	std::vector<preview_province_record> records(sdk.map.provinces.size());
	const auto history = preview_province_history_paths(files, records.size());
	for(size_t id = 1; id < records.size(); ++id) {
		// Unowned provinces are read too, for their natives and discovered_by (colonisation).
		if(history[id].empty() || id >= sdk.provinces.size() ||
				(sdk.provinces[id].unhandled_history_keys.empty() && id < sdk.owner.size() && sdk.owner[id])) continue;
		const auto path = files.resolve(history[id]);
		std::ifstream stream(path, std::ios::binary);
		if(!stream) continue;
		const std::string source(std::istreambuf_iterator<char>{stream}, {});
		records[id] = historical_province_record(mercator::eu4::script::parse(source, mercator::eu4::display_path(path)),
			sdk.date, building_keys);
	}
	return records;
}

}
