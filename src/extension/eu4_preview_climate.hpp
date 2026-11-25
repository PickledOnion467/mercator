#pragma once

namespace extension {
inline constexpr std::array<std::string_view, 3> climate_groups{"tropical", "arid", "arctic"};
inline constexpr std::array<std::string_view, 3> winter_groups{"mild_winter", "normal_winter", "severe_winter"};
inline constexpr std::array<std::string_view, 3> monsoon_groups{"mild_monsoon", "normal_monsoon", "severe_monsoon"};

inline std::vector<uint8_t> read_preview_climate_group(mercator::eu4::script::Document const& doc, size_t count,
		std::array<std::string_view, 3> const& groups) {
	std::vector<uint8_t> result(count);
	for(unsigned zone = 0; zone < groups.size(); ++zone) {
		for(const auto block : doc.children(0, groups[zone])) for(const auto child : doc.children(block)) {
			const auto& node = doc.nodes[child];
			if(node.block || !node.key.empty()) continue;
			const auto& token = node.value;
			unsigned original = 0;
			const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), original);
			if(error == std::errc{} && end == token.data() + token.size() && original && original < count)
				result[original] = uint8_t(zone + 1);
		}
	}
	return result;
}
}
