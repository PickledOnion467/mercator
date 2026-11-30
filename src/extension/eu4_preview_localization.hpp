#pragma once
#include "mercator/eu4/data_files.hpp"

namespace extension {

// Fills `names` (keys already present) with their English localisation; keys not found stay empty.
inline void fill_preview_localisation(mercator::eu4::DataFiles const& files, std::unordered_map<std::string, std::wstring>& names) {
	auto paths = files.list("localisation", ".yml");
	const auto overrides = files.list("localisation/replace", ".yml");
	paths.insert(paths.end(), overrides.begin(), overrides.end());
	for(auto const& path : paths) {
		if(!path.stem().native().ends_with(L"_l_english")) continue;
		std::ifstream input(files.resolve(path), std::ios::binary);
		for(std::string line; std::getline(input, line);) {
			const auto start = line.find_first_not_of(" \t");
			const auto colon = start == line.npos ? line.npos : line.find(':', start);
			if(colon == line.npos || colon - start > 90 || line[start] == '#') continue;
			const auto entry = names.find(line.substr(start, colon - start));
			if(entry == names.end()) continue;
			auto pos = line.find('"', colon + 1);
			if(pos == line.npos) continue;
			const auto last = line.rfind('"');
			if(last <= pos) continue;
			std::string label;
			while(++pos < last) {
				const auto c = line[pos];
				if(c == '\\' && pos + 1 < last && (line[pos + 1] == '\\' || line[pos + 1] == '"'))
					label += line[++pos];
				else label += c;
			}
			if(!label.empty()) entry->second = simple_fs::utf8_to_native(label);
		}
	}
}

inline std::unordered_map<std::string, std::wstring> read_preview_ui_terms(mercator::eu4::DataFiles const& files,
		mercator::eu4::Scenario const& scenario, std::vector<std::string> const& extra_keys = {}) {
	std::unordered_map<std::string, std::wstring> names;
	for(auto const& key : extra_keys) if(!key.empty()) names.try_emplace(key);
	for(auto const& country : scenario.countries) {
		for(auto const* key : {&country.government, &country.technology_group, &country.culture, &country.religion})
			if(!key->empty()) names.try_emplace(*key);
		if(!country.government.empty()) names.try_emplace(country.government + "_name");
	}
	for(auto const& province : scenario.provinces)
		for(auto const* key : {&province.culture, &province.religion, &province.trade_goods})
			if(!key->empty()) names.try_emplace(*key);
	for(auto const* group : {&scenario.geography.terrains, &scenario.geography.areas, &scenario.geography.regions})
		for(auto const& key : *group) if(!key.empty()) names.try_emplace(key);
	auto paths = files.list("localisation", ".yml");
	const auto overrides = files.list("localisation/replace", ".yml");
	paths.insert(paths.end(), overrides.begin(), overrides.end());
	for(auto const& path : paths) {
		if(!path.stem().native().ends_with(L"_l_english")) continue;
		std::ifstream input(files.resolve(path), std::ios::binary);
		for(std::string line; std::getline(input, line);) {
			const auto start = line.find_first_not_of(" \t");
			const auto colon = start == line.npos ? line.npos : line.find(':', start);
			if(colon == line.npos || colon - start > 70 || line[start] == '#') continue;
			const auto entry = names.find(line.substr(start, colon - start));
			if(entry == names.end()) continue;
			auto pos = line.find('"', colon + 1);
			if(pos == line.npos) continue;
			std::string label;
			while(++pos < line.size()) {
				const auto c = line[pos];
				if(c == '"') {
					if(!label.empty()) entry->second = simple_fs::utf8_to_native(label);
					break;
				}
				if(c == '\\' && pos + 1 < line.size() && (line[pos + 1] == '\\' || line[pos + 1] == '"'))
					label += line[++pos];
				else label += c;
			}
		}
	}
	return names;
}
// Narrow presentation adapter. The pinned SDK has no province-name table.
inline std::vector<std::wstring> read_province_names(mercator::eu4::DataFiles const& files, size_t count) {
	auto paths = files.list("localisation", ".yml");
	const auto overrides = files.list("localisation/replace", ".yml");
	paths.insert(paths.end(), overrides.begin(), overrides.end());
	std::vector<std::wstring> names(count);
	for(const auto& path : paths) {
		if(!path.stem().native().ends_with(L"_l_english")) continue;
		std::ifstream input(files.resolve(path), std::ios::binary);
		std::string line;
		while(std::getline(input, line)) {
			const auto start = line.find_first_not_of(" \t");
			if(start == line.npos || line.compare(start, 4, "PROV") != 0) continue;
			unsigned id = 0;
			const auto [end, ec] = std::from_chars(line.data() + start + 4, line.data() + line.size(), id);
			if(ec != std::errc{} || end == line.data() + line.size() || *end != ':' || !id || id >= count)
				continue;
			size_t i = size_t(end - line.data()) + 1;
			while(i < line.size() && line[i] >= '0' && line[i] <= '9') ++i;
			i = line.find_first_not_of(" \t", i);
			if(i == line.npos || line[i] != '"') continue;
			std::string decoded;
			for(++i; i < line.size(); ++i) {
				const char c = line[i];
				if(c == '"') {
					if(!decoded.empty()) names[id] = simple_fs::utf8_to_native(decoded);
					break;
				}
				if(c == '\\' && i + 1 < line.size() && (line[i + 1] == '\\' || line[i + 1] == '"'))
					decoded += line[++i];
				else decoded += c;
			}
		}
	}
	return names;
}
}
