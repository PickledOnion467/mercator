#pragma once

namespace extension {
inline preview_sprite find_preview_sprite(mercator::eu4::DataFiles const& files, char const* layout, char const* graphics,
		std::string_view control) {
	const auto load = [&](std::filesystem::path const& key) {
		const auto path = files.resolve(key);
		std::ifstream input(path, std::ios::binary);
		if(!input) return mercator::eu4::script::Document{};
		const std::string source(std::istreambuf_iterator<char>{input}, {});
		return mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
	};
	const auto gui = load(layout);
	std::string_view sprite;
	for(uint32_t i = 1; i < gui.nodes.size(); ++i) {
		const auto& kind = gui.nodes[i].key;
		if(gui.scalar(i, "name") != control) continue;
		if(kind == "iconType") sprite = gui.scalar(i, "spriteType");
		if(kind == "guiButtonType") sprite = gui.scalar(i, "quadTextureSprite");
		if(!sprite.empty()) break;
	}
	if(sprite.empty()) return {};
	const auto gfx = load(graphics);
	for(uint32_t i = 1; i < gfx.nodes.size(); ++i) {
		if(gfx.nodes[i].key != "spriteType" || gfx.scalar(i, "name") != sprite) continue;
		const auto frame_value = gfx.scalar(i, "noOfFrames");
		unsigned frames = 1;
		if(!frame_value.empty()) {
			const auto [after, ec] = std::from_chars(frame_value.data(), frame_value.data() + frame_value.size(), frames);
			if(ec != std::errc{} || after != frame_value.data() + frame_value.size() || frames < 1 || frames > 32) return {};
		}
		auto name = gfx.scalar(i, "texturefile");
		if(name.empty()) return {};
		auto path = std::filesystem::path(simple_fs::utf8_to_native(name)).lexically_normal();
		if(path.has_root_path() || path.begin() == path.end() || *path.begin() != L"gfx" ||
				std::find(path.begin(), path.end(), std::filesystem::path(L"..")) != path.end() ||
				(path.extension() != L".dds" && path.extension() != L".tga"))
			return {};
		auto resolved = files.resolve(path);
		std::error_code error;
		if(!std::filesystem::is_regular_file(resolved, error) && path.extension() == L".tga") {
			// Some legacy GUI references still name TGA files whose installed replacement is DDS.
			path.replace_extension(L".dds");
			resolved = files.resolve(path);
		}
		return {resolved, frames};
	}
	return {};
}
}
