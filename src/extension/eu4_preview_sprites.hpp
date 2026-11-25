#pragma once

namespace extension {
inline std::filesystem::path find_development_sprite(mercator::eu4::DataFiles const& files) {
	const auto load = [&](std::filesystem::path const& key) {
		const auto path = files.resolve(key);
		std::ifstream input(path, std::ios::binary);
		if(!input) return mercator::eu4::script::Document{};
		const std::string source(std::istreambuf_iterator<char>{input}, {});
		return mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
	};
	const auto gui = load("interface/provinceview.gui");
	std::string_view sprite;
	for(uint32_t i = 1; i < gui.nodes.size(); ++i) {
		if(gui.nodes[i].key == "iconType" && gui.scalar(i, "name") == "development_icon") {
			sprite = gui.scalar(i, "spriteType");
			break;
		}
	}
	if(sprite.empty()) return {};
	const auto gfx = load("interface/provinceview.gfx");
	for(uint32_t i = 1; i < gfx.nodes.size(); ++i) {
		if(gfx.nodes[i].key != "spriteType" || gfx.scalar(i, "name") != sprite) continue;
		auto frames = gfx.scalar(i, "noOfFrames");
		if(!frames.empty() && frames != "1") return {};
		auto name = gfx.scalar(i, "texturefile");
		if(name.empty()) return {};
		auto path = std::filesystem::path(simple_fs::utf8_to_native(name)).lexically_normal();
		if(path.has_root_path() || path.begin() == path.end() || *path.begin() != L"gfx" ||
				std::find(path.begin(), path.end(), std::filesystem::path(L"..")) != path.end() ||
				path.extension() != L".dds")
			return {};
		return files.resolve(path);
	}
	return {};
}
}
