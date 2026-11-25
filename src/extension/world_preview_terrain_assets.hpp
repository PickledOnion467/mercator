#pragma once

namespace extension {
namespace {
struct preview_terrain_classes {
	std::array<GLuint, 8> snow{}, water{};
};

#ifdef MERCATOR_EU4_PREVIEW
preview_terrain_classes terrain_classes_from(mercator::eu4::script::Document const& document) {
	preview_terrain_classes classes{};
	for(auto block : document.children(0, "terrain")) for(auto entry : document.children(block)) {
		const auto type = document.scalar(entry, "type");
		const bool snow = document.nodes[entry].key == "snow";
		const bool water = type == "ocean" || type == "inland_ocean";
		if(!snow && !water) continue;
		for(auto colors : document.children(entry, "color")) for(auto item : document.children(colors)) {
			const auto& token = document.nodes[item].value;
			unsigned id = 0;
			const auto result = std::from_chars(token.data(), token.data() + token.size(), id);
			if(result.ec != std::errc{} || result.ptr != token.data() + token.size() || id >= 256) continue;
			auto& bits = snow ? classes.snow : classes.water;
			bits[id / 32] |= GLuint(1) << (id % 32);
		}
	}
	return classes;
}
#endif
}
}
