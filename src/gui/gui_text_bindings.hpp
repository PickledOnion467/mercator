#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace ui {

// Replaces {name} references in authored text through `lookup`, which returns the bound
// value or nullopt. Unknown references and unbalanced braces are kept as written.
template<class Lookup>
std::wstring expand_bindings(std::wstring_view text, Lookup&& lookup) {
	std::wstring result;
	result.reserve(text.size());
	for(size_t at = 0; at < text.size();) {
		const auto open = text.find(L'{', at);
		const auto close = open == text.npos ? text.npos : text.find(L'}', open + 1);
		if(close == text.npos) {
			result.append(text.substr(at));
			break;
		}
		result.append(text.substr(at, open - at));
		const std::optional<std::wstring_view> value = lookup(text.substr(open + 1, close - open - 1));
		if(value) result.append(*value);
		else result.append(text.substr(open, close - open + 1));
		at = close + 1;
	}
	return result;
}

} // namespace ui
