#pragma once

namespace extension {
inline preview_foliage_calendar read_foliage_seasons(mercator::eu4::script::Document const& document) {
	constexpr std::array<std::string_view, 8> columns{"tree_winter", "tree_winter2", "tree_spring", "tree_spring2",
		"tree_summer", "tree_summer2", "tree_autumn", "tree_autumn2"};
	preview_foliage_calendar calendar;
	calendar.loaded = read_preview_season_windows(document, columns, calendar.dates);
	return calendar;
}

inline void collect_preview_foliage(mercator::eu4::DataFiles const& files, mercator::eu4::Map const& map,
		std::span<const uint32_t> owners, preview_catalog& catalog) {
	const auto config = mercator::eu4::script::parse(read_pdx_asset(files.resolve("map/default.map")));
	const auto declared = config.scalar(0, "tree_definition");
	const auto tree = declared.empty() ? std::filesystem::path(L"trees.bmp") :
		std::filesystem::path(simple_fs::utf8_to_native(declared));
	if(tree.has_root_path() || std::find(tree.begin(), tree.end(), std::filesystem::path(L"..")) != tree.end()) return;
	const auto bitmap = read_pdx_asset(files.resolve(std::filesystem::path(L"map") / tree), 8 * 1024 * 1024);
	auto models = read_pdx_asset(files.resolve("interface/assets/mapitems.gfx"));
	if(bitmap.size() < 54 || models.empty() || !bitmap.starts_with("BM")) return;
	const auto offset = pdx_binary::word(bitmap, 10);
	const auto width = pdx_binary::word(bitmap, 18);
	const auto signed_height = std::bit_cast<int32_t>(pdx_binary::word(bitmap, 22));
	if(!width || width > 10'000 || !signed_height || signed_height < -10'000 || signed_height > 10'000 ||
			pdx_binary::word(bitmap, 14) < 40 || pdx_binary::word(bitmap, 26) != 0x80001 || pdx_binary::word(bitmap, 30) != 0)
		return;
	const auto height = unsigned(std::abs(signed_height)), stride = (width + 3) & ~3u;
	if(offset > bitmap.size() || size_t(stride) * height > bitmap.size() - offset) return;

	std::array<unsigned, 256> variants;
	variants.fill(UINT_MAX);
	const auto definitions = mercator::eu4::script::parse(normalize_preview_graphics_paths(std::move(models)));
	constexpr std::string_view prefix = "mapobject_";
	for(uint32_t node = 1; node < definitions.nodes.size(); ++node) {
		if(definitions.nodes[node].key != "pdxmesh") continue;
		auto name = definitions.scalar(node, "name");
		if(!name.starts_with(prefix)) continue;
		name.remove_prefix(prefix.size());
		unsigned index = 0;
		const auto [last, ec] = std::from_chars(name.data(), name.data() + name.size(), index);
		if(ec != std::errc{} || last != name.data() + name.size() || !index || index >= variants.size()) continue;
		const auto path = std::filesystem::path(simple_fs::utf8_to_native(definitions.scalar(node, "file"))).lexically_normal();
		if(path.empty() || path.has_root_path() || *path.begin() != L"gfx" || path.extension() != L".mesh" ||
				std::find(path.begin(), path.end(), std::filesystem::path(L"..")) != path.end())
			continue;
		const auto source = files.resolve(path);
		if(source.empty()) continue;
		const auto known = std::find_if(catalog.models.begin(), catalog.models.end(),
			[&](auto const& asset) { return asset.cutout && asset.path == source && asset.asset_path == path; });
		variants[index] = unsigned(known - catalog.models.begin());
		if(known == catalog.models.end()) catalog.models.push_back({source, path, 1.f, true});
	}
	for(unsigned y = 0; y < height; ++y) {
		const auto row = offset + size_t(stride) * (signed_height < 0 ? y : height - 1 - y);
		for(unsigned x = 0; x < width; ++x) {
			const auto species = static_cast<uint8_t>(bitmap[row + x]);
			const auto model = variants[species];
			if(model == UINT_MAX) continue;
			const glm::vec2 point{(x + .5f) / width, (y + .5f) / height};
			const auto id = map.at(unsigned(point.x * map.width), unsigned(point.y * map.height));
			if(!id || map.provinces[id].sea || map.provinces[id].lake) continue;
			uint32_t noise = (x + 1) * 0x9e3779b9u ^ (y + 1) * 0x85ebca6bu;
			noise ^= noise >> 16;
			noise *= 0x7feb352du;
			noise ^= noise >> 15;
			const auto angle = float(noise & 0xffffu) * (6.2831853f / 65536.f);
			catalog.foliage.push_back({point, model, angle, id, species, !owners[id] || map.provinces[id].wasteland});
		}
	}
	catalog.foliage_tiles.partition(catalog.foliage);
}
}
