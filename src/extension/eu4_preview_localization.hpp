#pragma once
#include "mercator/eu4/data_files.hpp"

namespace extension {
// Narrow presentation adapter. The pinned SDK has no province-name table.
inline std::vector<std::wstring> read_province_names(std::filesystem::path const& root, size_t count) {
	const mercator::eu4::DataFiles files(root);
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
