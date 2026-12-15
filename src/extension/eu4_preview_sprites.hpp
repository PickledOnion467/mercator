#pragma once
#include "eu4_ui_parse.hpp"

namespace extension {

inline mercator::eu4::script::Document read_preview_gui(mercator::eu4::DataFiles const& files,
		std::filesystem::path const& key) {
	return read_ui_script(files.resolve(key));
}

inline std::string_view preview_control_sprite(mercator::eu4::script::Document const& gui, std::string_view control,
		std::string_view container = {}) {
	std::string_view result;
	for(uint32_t i = 1; i < gui.nodes.size(); ++i) {
		if(gui.scalar(i, "name") != control) continue;
		if(!container.empty()) {
			auto parent = gui.nodes[i].parent;
			while(parent && gui.scalar(parent, "name") != container)
				parent = gui.nodes[parent].parent;
			if(!parent) continue;
		}
		const auto& kind = gui.nodes[i].key;
		auto reference = kind == "iconType" ? gui.scalar(i, "spriteType") :
			kind == "guiButtonType" ? gui.scalar(i, "quadTextureSprite") : std::string_view{};
		if(reference.empty()) continue;
		if(container.empty()) return reference;
		if(!result.empty()) throw std::runtime_error(gui.source + ":" + std::to_string(gui.nodes[i].line) +
			": ambiguous UI control " + std::string(control));
		result = reference;
	}
	return result;
}

inline preview_sprite read_preview_sprite(mercator::eu4::DataFiles const& files,
		mercator::eu4::script::Document const& gfx, uint32_t i) {
		const auto field = [&](uint32_t parent, std::string_view key) {
			uint32_t at = gfx.nodes[parent].first_child;
			while(at && preview_ui_fold(gfx.nodes[at].key) != key) at = gfx.nodes[at].next_sibling;
			return at;
		};
		const auto scalar = [&](uint32_t parent, std::string_view key) -> std::string_view {
			const auto at = field(parent, key);
			return at && !gfx.nodes[at].block ? gfx.nodes[at].value : std::string_view{};
		};
		const auto frame_value = scalar(i, "noofframes");
		unsigned frames = 1;
		if(!frame_value.empty()) {
			const auto [after, ec] = std::from_chars(frame_value.data(), frame_value.data() + frame_value.size(), frames);
			if(ec != std::errc{} || after != frame_value.data() + frame_value.size() || frames < 1 || frames > 4096) return {}; // GFX_alerticons has 114
		}
		const auto name = scalar(i, "texturefile");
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
		const auto border = field(i, "bordersize");
		const auto dimension = [&](char const* axis) {
			const auto value = scalar(border, axis);
			if(value.empty()) return 0;
			int extent = 0;
			const auto result = std::from_chars(value.data(), value.data() + value.size(), extent);
			return result.ec == std::errc{} && result.ptr == value.data() + value.size() ? std::clamp(extent, 0, 4096) : 0;
		};
		return {resolved, frames, border ? dimension("x") : 0, border ? dimension("y") : 0, std::string(scalar(i, "clicksound"))};
}

inline preview_sprite resolve_preview_sprite(mercator::eu4::DataFiles const& files,
		mercator::eu4::script::Document const& gfx, std::string_view sprite) {
	if(sprite.empty()) return {};
	for(uint32_t i = 1; i < gfx.nodes.size(); ++i) {
		const auto& node = gfx.nodes[i];
		if((node.key == "spriteType" || node.key == "textSpriteType") && gfx.scalar(i, "name") == sprite)
			return read_preview_sprite(files, gfx, i);
	}
	return {};
}

inline preview_sprite find_preview_sprite(mercator::eu4::DataFiles const& files, char const* layout, char const* graphics,
		std::string_view control) {
	const auto gui = read_preview_gui(files, layout);
	const auto sprite = preview_control_sprite(gui, control);
	return sprite.empty() ? preview_sprite{} : resolve_preview_sprite(files, read_preview_gui(files, graphics), sprite);
}

inline void read_preview_frontend_sprites(mercator::eu4::DataFiles const& files, preview_catalog& catalog) {
	auto& diagnostics = catalog.interface_diagnostics;
	for(auto const& path : files.list("interface", ".gfx")) {
		try {
			const auto gfx = read_preview_gui(files, path);
			for(uint32_t i = 1; i < gfx.nodes.size(); ++i) {
				const auto kind = preview_ui_fold(gfx.nodes[i].key);
				if(kind == "maskedshieldtype") {
					// Country shields (GFX_shield_small, _medium, _thin, _fancy...): later declarations win, as for sprites.
					if(auto [name, shield] = preview_read_masked_shield(gfx, i); !name.empty())
						catalog.interface_shields.insert_or_assign(std::move(name), std::move(shield));
					continue;
				}
				if(kind != "spritetype" && kind != "textspritetype" && kind != "corneredtilespritetype" &&
						kind != "frameanimatedspritetype") continue;
				const auto name = gfx.scalar(i, "name");
				if(name.empty()) continue;
				auto material = read_preview_sprite(files, gfx, i);
				// Retain the highest-priority declaration, including unresolved
				// textures. Falling back here would hide an invalid override.
				catalog.interface_sprites.insert_or_assign(std::string(name), std::move(material));
			}
		} catch(std::runtime_error const& error) { diagnostics.emplace_back(error.what()); }
	}
	read_preview_sounds(files, catalog.sounds, catalog.interface_diagnostics);
	for(auto name : {"frontend", "speed_controls", "topbar", "provinceview", "countryview", "menubar", "minimappanel"}) {
		const auto path = std::filesystem::path("interface") / (std::string(name) + ".gui");
		try {
			auto definition = read_preview_gui(files, path);
			if(definition.nodes.empty()) diagnostics.push_back("Missing UI layout " + mercator::eu4::display_path(path));
			auto layout = parse_preview_ui(definition);
			// EU4 draws a text box's text from its top, borderSize in (speed_controls' DateText: y 13 + 4, 01_map_hud), not
			// centred down the box; Mercator's own layout bakes the border into its positions instead.
			for(auto& widget : layout.widgets)
				if(widget.kind == preview_widget_kind::text && widget.border_y >= 0) {
					widget.valign_top = true;
					widget.padding_x = widget.border_x;
					widget.padding_y = widget.border_y;
				}
			catalog.interface_layouts.emplace(name, std::move(layout));
		} catch(std::runtime_error const& error) { diagnostics.emplace_back(error.what()); }
	}
	const auto file = catalog.interface_layouts.find("frontend");
	if(file == catalog.interface_layouts.end()) return;
	const auto& gui = file->second;
	const auto datewidget = gui.find(0, "datewidget");
	const auto lobby = gui.find(0, "lobby");
	auto sprite_for = [&](uint32_t i) {
		const auto sprite = catalog.interface_sprites.find(gui.widgets.at(i).sprite);
		return sprite == catalog.interface_sprites.end() ? preview_sprite{} : sprite->second;
	};
	if(datewidget) {
		const auto& font = gui.widgets[gui.find(datewidget, "startdatelabel")].font;
		if(!font.empty() && font.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == font.npos)
			catalog.ui_date_font = std::filesystem::path(L"gfx/fonts") / (simple_fs::utf8_to_native(font) + L".fnt");
	}
	if(lobby) catalog.ui_campaign_button = sprite_for(gui.find(lobby, "play_button"));
}
}
