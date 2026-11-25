#pragma once
#include "mercator/eu4/trade.hpp"

namespace extension {
inline uint32_t mode_category(std::string_view value) {
	if(value.empty()) return rgb(133, 130, 116);
	uint32_t key = 2166136261u;
	for(const char c : value) key = (key ^ static_cast<unsigned char>(c)) * 16777619u;
	// Spread adjacent source identifiers across the palette before extracting channels.
	key ^= key >> 15;
	key *= 0x85ebca6bu;
	key ^= key >> 13;
	return rgb(65 + (key % 160), 65 + ((key >> 8) % 160), 65 + ((key >> 16) % 160));
}
inline void build_preview_palettes(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		std::vector<uint16_t> const& original_ids, std::vector<uint32_t> const& political, preview_catalog& catalog) {
	using mode = preview_map_mode;
	const auto trade = mercator::eu4::load_trade(files, unsigned(sdk.map.provinces.size() - 1));
	for(auto& palette : catalog.palettes) palette.resize(original_ids.size(), political.front());
	for(size_t compact = 1; compact < original_ids.size(); ++compact) {
		const unsigned id = original_ids[compact];
		const auto& p = sdk.map.provinces[id];
		const auto& history = sdk.provinces[id];
		const auto& geo = sdk.geography;
		if(p.sea || p.lake) {
			for(auto& palette : catalog.palettes) palette[compact] = political[compact];
			continue;
		}
		const auto set = [&](mode target, uint32_t color) { catalog.palettes[unsigned(target) - 2][compact] = color; };
		set(mode::province_ids, mode_category(std::to_string(id)));
		set(mode::countries, political[compact]);
		set(mode::cultures, mode_category(history.culture));
		set(mode::religions, mode_category(history.religion));
		const auto total = std::clamp<int64_t>(int64_t(history.base_tax) + history.base_production + history.base_manpower, 0, 40);
		const auto intensity = unsigned(total);
		set(mode::development, rgb(61 + intensity * 4, 76 + intensity * 3, 104 - intensity * 2));
		set(mode::goods, mode_category(history.trade_goods));
		set(mode::areas, mode_category(geo.areas.at(geo.area.at(id))));
		set(mode::regions, mode_category(geo.regions.at(geo.region.at(id))));
		set(mode::superregions, mode_category(geo.superregions.at(geo.superregion.at(id))));
		set(mode::continents, mode_category(geo.continents.at(geo.continent.at(id))));
		set(mode::trade, mode_category(trade.nodes.at(trade.province_node.at(id)).name));
		set(mode::impassable, p.wasteland ? rgb(172, 89, 56) : rgb(113, 139, 114));
	}
}
}
