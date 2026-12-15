#pragma once
#include "mercator/eu4/trade.hpp"
#include <map>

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

inline uint32_t mode_development(int64_t value, int limit) {
	const auto intensity = unsigned(std::clamp<int64_t>(value, 0, limit)) * 40u / unsigned(limit);
	return rgb(61 + intensity * 4, 76 + intensity * 3, 104 - intensity * 2);
}

using preview_mode_colors = std::map<std::string, uint32_t, std::less<>>;

inline std::optional<uint32_t> preview_definition_color(mercator::eu4::script::Document const& doc, uint32_t item,
		float channel_range) {
	const auto blocks = doc.children(item, "color");
	if(blocks.empty()) return std::nullopt;
	const auto& color = doc.nodes[blocks.back()];
	if(!color.block) return std::nullopt;
	std::array<unsigned, 3> channels{};
	auto part = color.first_child;
	for(auto& channel : channels) {
		if(!part || doc.nodes[part].block || !doc.nodes[part].key.empty()) return std::nullopt;
		const auto parsed = preview_asset_number(doc.nodes[part].value);
		if(!parsed || *parsed < 0.f || *parsed > channel_range) return std::nullopt;
		channel = unsigned(std::lround(*parsed * (255.f / channel_range)));
		part = doc.nodes[part].next_sibling;
	}
	if(part) return std::nullopt;
	return rgb(channels[0], channels[1], channels[2]);
}

inline void append_preview_colors(preview_mode_colors& colors, mercator::eu4::script::Document const& doc, float channel_range,
		bool grouped = false, std::string_view group_name = {}) {
	const auto append = [&](uint32_t item) {
		if(!doc.nodes[item].block || doc.nodes[item].key.empty()) return;
		if(const auto color = preview_definition_color(doc, item, channel_range))
			colors.insert_or_assign(doc.nodes[item].key, *color);
	};
	for(const auto item : doc.children(0, group_name)) {
		if(!grouped) append(item);
		else if(doc.nodes[item].block)
			for(const auto entry : doc.children(item)) append(entry);
	}
}

inline preview_mode_colors read_preview_common_colors(mercator::eu4::DataFiles const& files,
		std::filesystem::path const& directory, float channel_range, bool grouped = false) {
	preview_mode_colors colors;
	for(auto const& entry : files.list(directory, ".txt")) {
		const auto path = files.resolve(entry);
		append_preview_colors(colors, mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)),
			channel_range, grouped);
	}
	return colors;
}

inline uint32_t mode_authored_color(preview_mode_colors const& colors, std::string_view name) {
	const auto value = colors.find(name);
	return value != colors.end() ? value->second : mode_category(name);
}

inline constexpr std::array climate_colors{rgb(155, 165, 129), rgb(45, 151, 89), rgb(211, 159, 79), rgb(186, 214, 221)};
inline constexpr std::array winter_colors{rgb(164, 160, 142), rgb(134, 172, 191), rgb(89, 132, 182), rgb(55, 77, 144)};
inline constexpr std::array monsoon_colors{rgb(164, 160, 142), rgb(113, 177, 168), rgb(54, 143, 144), rgb(31, 92, 116)};

inline void build_preview_palettes(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		std::vector<uint16_t> const& original_ids, std::vector<uint32_t> const& political, preview_catalog& catalog) {
	using mode = preview_map_mode;
	const auto trade = mercator::eu4::load_trade(files, unsigned(sdk.map.provinces.size() - 1));
	const auto religions = read_preview_common_colors(files, "common/religions", 255.f, true);
	for(auto const& [name, color] : religions) catalog.religion_colors.emplace(name, color);
	const auto goods = read_preview_common_colors(files, "common/tradegoods", 1.f);
	for(auto const& [name, color] : goods) catalog.goods_colors.emplace(name, color);
	const auto nodes = read_preview_common_colors(files, "common/tradenodes", 255.f);
	const auto geography_colors = [&](std::filesystem::path const& relative, std::string_view group = {}) {
		preview_mode_colors colors;
		const auto path = files.resolve(relative);
		append_preview_colors(colors, mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)),
			255.f, !group.empty(), group);
		return colors;
	};
	const auto areas = geography_colors("map/area.txt");
	const auto regions = geography_colors("map/region.txt");
	const auto superregions = geography_colors("map/superregion.txt");
	const auto continents = geography_colors("map/continent.txt");
	const auto terrain = geography_colors("map/terrain.txt", "categories");
	for(auto& palette : catalog.palettes) palette = political;
	// Culture groups for the culture mode, from the resolved common/cultures (the catalog has them only with the front end).
	auto culture_groups = catalog.culture_groups;
	if(culture_groups.empty())
		for(auto const& entry : files.list("common/cultures", ".txt")) {
			const auto path = files.resolve(entry);
			read_preview_culture_groups(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)), culture_groups);
		}
	const auto& geo = sdk.geography;
	catalog.areas.assign(original_ids.size(), 0);
	for(size_t compact = 1; compact < original_ids.size(); ++compact) {
		const unsigned id = original_ids[compact];
		const auto& p = sdk.map.provinces[id];
		const auto& history = sdk.provinces[id];
		const auto set = [&](mode target, uint32_t color) { catalog.palettes[unsigned(target) - 2][compact] = color; };
		const bool water = p.sea || p.lake;
		const auto category = [&](mode target, preview_mode_colors const& colors, std::string_view name) {
			if(!water || !name.empty()) set(target, mode_authored_color(colors, name));
		};
		set(mode::province_ids, mode_category(std::to_string(id)));
		category(mode::areas, areas, geo.areas.at(geo.area.at(id)));
		if(!water && !geo.areas.at(geo.area.at(id)).empty()) catalog.areas[compact] = uint16_t(geo.area.at(id));
		category(mode::regions, regions, geo.regions.at(geo.region.at(id)));
		category(mode::superregions, superregions, geo.superregions.at(geo.superregion.at(id)));
		category(mode::continents, continents, geo.continents.at(geo.continent.at(id)));
		// EU4's trade mode (case 4 of FUN_1412f0b40) paints sea provinces (land bit 0x228 & 8 clear) with the fixed sea
		// colour, not their node's, so the water keeps its own look.
		if(!water) category(mode::trade, nodes, trade.nodes.at(trade.province_node.at(id)).name);
		if(water) continue;
		// EU4's culture mode (case 0xb of FUN_1412f0b40) colours a province by its culture's group (culture +0x88) when no
		// culture group is picked. common/cultures defines no colours and the group colour's generator is not yet traced,
		// so the group keeps Mercator's own category colour.
		{
			const auto group = culture_groups.find(history.culture);
			set(mode::cultures, mode_category(group == culture_groups.end() ? history.culture : group->second));
		}
		set(mode::religions, mode_authored_color(religions, history.religion));
		set(mode::development, mode_development(int64_t(history.base_tax) + history.base_production + history.base_manpower, 40));
		set(mode::administrative, mode_development(history.base_tax, 20));
		set(mode::diplomatic, mode_development(history.base_production, 20));
		set(mode::military, mode_development(history.base_manpower, 20));
		set(mode::goods, mode_authored_color(goods, history.trade_goods));
		set(mode::terrain_types, mode_authored_color(terrain, geo.terrains.at(geo.terrain.at(id))));
		set(mode::climate, climate_colors.at(catalog.climate_zones.at(compact)));
		set(mode::winter, winter_colors.at(catalog.winter_zones.at(compact)));
		set(mode::monsoon, monsoon_colors.at(catalog.monsoon_zones.at(compact)));
		set(mode::impassable, p.wasteland ? rgb(172, 89, 56) : rgb(113, 139, 114));
	}
}
}
