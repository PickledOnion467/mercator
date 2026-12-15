#pragma once
// EU4 defines (common/defines.lua and the common/defines/ overrides) as a table; read through the mod overlay by
// read_preview_defines (eu4_preview_definitions.hpp).
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <cmath>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace extension {
// EU4 reads its logical operators in any case: vanilla writes `not = { ... }` 212 times and `or` 92 times besides NOT and
// OR (FlavorGEO.txt's flavor_geo.1 trigger, which original EU4 fires on_startup). `op` is the upper-case name.
inline bool preview_logic_key(std::string_view key, std::string_view op) {
	if(key.size() != op.size()) return false;
	for(size_t i = 0; i < key.size(); ++i)
		if((key[i] >= 'a' && key[i] <= 'z' ? char(key[i] - 32) : key[i]) != op[i]) return false;
	return true;
}
// String-keyed tables looked up with string_view keys, without building a string. preview_string_hash gives the same
// values as std::hash<std::string> (the standard requires it), so a table keeps its buckets and iteration order;
// preview_fast_hash reads only the length and up to 24 bytes, for tables that are never iterated where order matters.
struct preview_string_hash {
	using is_transparent = void;
	size_t operator()(std::string_view key) const noexcept { return std::hash<std::string_view>{}(key); }
};
struct preview_fast_hash {
	using is_transparent = void;
	size_t operator()(std::string_view key) const noexcept {
		const auto load = [&](size_t at) {
			uint64_t v = 0;
			std::memcpy(&v, key.data() + at, std::min<size_t>(8, key.size() - at));
			return v;
		};
		constexpr uint64_t k = 0x9E3779B97F4A7C15ull;
		uint64_t h = (uint64_t(key.size()) + 1) * k;
		if(!key.empty()) h = (h ^ load(0)) * k;
		if(key.size() > 8) h = (h ^ load(key.size() - 8)) * k;
		if(key.size() > 16) h = (h ^ load(key.size() / 2 - 4)) * k;
		h ^= h >> 32;
		h *= 0xff51afd7ed558ccdull;
		return size_t(h ^ (h >> 29));
	}
};
// The game's defines, as eu4.exe reads them: common/defines.lua (`NDefines = { NAI = { NAME = value, ... }, ... }`),
// then every file of common/defines/ (`NDefines.NAI.NAME = value` overrides) in the data files' layer order (the SDK's
// DataFiles::list: base game first, each mod after it in load order, replace_path and same-name files honoured; within a
// layer by file name). The difficulty_<level>.lua files apply only for that difficulty (Mercator plays normal unless
// `difficulty` names one). Keys are "NAMESPACE.NAME" (NAI.AGGRESSIVENESS); only numeric values (and yes/no, true/false)
// are kept. Callers pass the base game's value as the fallback for a define the files do not hold.
struct preview_defines {
	// Looked up with string_view keys without building a string (the AI reads defines inside its loops).
	using key_hash = preview_fast_hash;
	std::unordered_map<std::string, double, key_hash, std::equal_to<>> values;
	double get(std::string_view key, double fallback) const {
		const auto found = values.find(key);
		return found == values.end() ? fallback : found->second;
	}
	int get_int(std::string_view key, int fallback) const { return int(std::lround(get(key, double(fallback)))); }
};
inline void preview_apply_defines_text(preview_defines& defines, std::string_view text) {
	size_t i = 0;
	std::vector<std::string> scope; // open table names below NDefines
	const auto skip_space = [&] {
		for(;;) {
			while(i < text.size() && (std::isspace((unsigned char)text[i]) || text[i] == ',' || text[i] == ';')) ++i;
			if(i + 1 < text.size() && text[i] == '-' && text[i + 1] == '-') {
				if(i + 3 < text.size() && text[i + 2] == '[' && text[i + 3] == '[') {
					const auto end = text.find("]]", i + 4);
					i = end == text.npos ? text.size() : end + 2;
				} else {
					while(i < text.size() && text[i] != '\n') ++i;
				}
				continue;
			}
			return;
		}
	};
	const auto identifier = [&] {
		const size_t start = i;
		while(i < text.size() && (std::isalnum((unsigned char)text[i]) || text[i] == '_' || text[i] == '.')) ++i;
		return std::string(text.substr(start, i - start));
	};
	const auto skip_value = [&] { // a string or a bare token
		if(i < text.size() && (text[i] == '"' || text[i] == '\'')) {
			const char quote = text[i++];
			while(i < text.size() && text[i] != quote) i += text[i] == '\\' ? 2 : 1;
			++i;
		} else {
			while(i < text.size() && !std::isspace((unsigned char)text[i]) && text[i] != ',' && text[i] != '}' && text[i] != ';') ++i;
		}
	};
	while(i < text.size()) {
		skip_space();
		if(i >= text.size()) break;
		if(text[i] == '}') { if(!scope.empty()) scope.pop_back(); ++i; continue; }
		if(text[i] == '{') { scope.push_back({}); ++i; continue; } // an unnamed table (list entry)
		if(!(std::isalpha((unsigned char)text[i]) || text[i] == '_')) { skip_value(); continue; }
		std::string name = identifier();
		skip_space();
		if(i >= text.size() || text[i] != '=') continue;
		++i;
		skip_space();
		if(i < text.size() && text[i] == '{') { // a table: NDefines, a namespace, or a list value
			++i;
			scope.push_back(name);
			continue;
		}
		// The full key: the open tables' names (NDefines dropped) and the dotted name (NDefines.NAI.X in an override).
		std::string key;
		for(auto const& part : scope) if(!part.empty() && part != "NDefines") key += part + ".";
		if(name.starts_with("NDefines.")) name.erase(0, 9);
		key += name;
		const size_t start = i;
		skip_value();
		const auto token = text.substr(start, i - start);
		double value = 0;
		if(token == "yes" || token == "true") value = 1;
		else if(token == "no" || token == "false") value = 0;
		else if(const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value); parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size())
			continue; // a string or an expression: not kept
		defines.values.insert_or_assign(std::move(key), value);
	}
}
}
