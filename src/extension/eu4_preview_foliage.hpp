#pragma once

namespace extension {
inline void collect_preview_foliage(mercator::eu4::DataFiles const& files, mercator::eu4::Map const& map, preview_catalog& catalog) {
	const auto bitmap = read_pdx_asset(files.resolve("map/trees.bmp"), 8 * 1024 * 1024);
	const auto models = read_pdx_asset(files.resolve("interface/assets/mapitems.gfx"));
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
	const auto definitions = mercator::eu4::script::parse(models);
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
			[&](auto const& asset) { return asset.cutout && asset.path == source; });
		variants[index] = unsigned(known - catalog.models.begin());
		if(known == catalog.models.end()) catalog.models.push_back({source, 1.f, true});
	}
	for(unsigned y = 0; y < height; ++y) {
		const auto row = offset + size_t(stride) * (signed_height < 0 ? y : height - 1 - y);
		for(unsigned x = 0; x < width; ++x) {
			const auto model = variants[static_cast<unsigned char>(bitmap[row + x])];
			if(model == UINT_MAX) continue;
			const glm::vec2 point{(x + .5f) / width, (y + .5f) / height};
			const auto id = map.at(unsigned(point.x * map.width), unsigned(point.y * map.height));
			if(!id || map.provinces[id].sea || map.provinces[id].lake) continue;
			const auto hash = (x * 347u + y * 101u) & 511u;
			catalog.foliage.push_back({point, model, hash * (6.2831853f / 512.f)});
		}
	}
}
}
