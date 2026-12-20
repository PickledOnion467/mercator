#pragma once
#include "eu4_ui_layout.hpp"
#include "mercator/eu4/data_files.hpp"
#include "mercator/eu4/script.hpp"
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace extension {

inline mercator::eu4::script::Document read_ui_script(std::filesystem::path const& path) {
	if(path.empty()) return {};
	std::ifstream input(path, std::ios::binary);
	if(!input) return {};
	const std::string source(std::istreambuf_iterator<char>{input}, {});
	return mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
}

inline std::string preview_ui_fold(std::string_view s) {
	std::string lower(s);
	for(auto& c : lower) if(c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
	return lower;
}

// "R G B" (or "R G B A" when `alpha` is given) with components 0..255, returned in Windows
// COLORREF order (0x00BBGGRR). A missing alpha component reads as opaque.
inline std::optional<uint32_t> preview_ui_color(std::string_view text, uint8_t* alpha = nullptr) {
	std::array<int, 4> rgba{0, 0, 0, 255};
	size_t at = 0;
	const auto skip = [&] { while(at < text.size() && (text[at] == ' ' || text[at] == ',' || text[at] == '\t')) ++at; };
	for(size_t i = 0; i < rgba.size(); ++i) {
		skip();
		if(i == 3 && (!alpha || at == text.size())) break;
		const auto parsed = std::from_chars(text.data() + at, text.data() + text.size(), rgba[i]);
		if(parsed.ec != std::errc{} || rgba[i] < 0 || rgba[i] > 255) return std::nullopt;
		at = size_t(parsed.ptr - text.data());
	}
	skip();
	if(at != text.size()) return std::nullopt;
	if(alpha) *alpha = uint8_t(rgba[3]);
	return uint32_t(rgba[0]) | uint32_t(rgba[1]) << 8 | uint32_t(rgba[2]) << 16;
}

// A maskedShieldType block of an interface .gfx file (node i): its name and textures, keys matched without case as EU4
// reads them, backslashes and doubled slashes in paths normalised. Empty name when the node has none.
inline std::pair<std::string, preview_masked_shield> preview_read_masked_shield(mercator::eu4::script::Document const& gfx, uint32_t i) {
	std::pair<std::string, preview_masked_shield> result;
	for(uint32_t at = gfx.nodes[i].first_child; at; at = gfx.nodes[at].next_sibling) {
		if(gfx.nodes[at].block) continue;
		const auto key = preview_ui_fold(gfx.nodes[at].key);
		std::string value(gfx.nodes[at].value);
		std::ranges::replace(value, '\\', '/');
		for(size_t pos = value.find("//"); pos != value.npos; pos = value.find("//")) value.erase(pos, 1);
		if(key == "name") result.first = std::move(value);
		else if(key == "texturefile1") result.second.overlay = std::move(value);
		else if(key == "texturefile2") result.second.mask = std::move(value);
	}
	return result;
}
// A widget's mercator_argument as the command argument it sends: a number is that number (recruit 1 infantry, research_tech
// 1 adm, area_view 1 the state tab); anything else ("row", filled in per list row, or a widget name) sends 0.
inline unsigned preview_ui_command_argument(std::string_view text) {
	unsigned value = 0;
	if(text.empty() || text.size() > 9 || text.find_first_not_of("0123456789") != text.npos) return 0;
	for(const char c : text) value = value * 10 + unsigned(c - '0');
	return value;
}
inline preview_ui_document parse_preview_ui(mercator::eu4::script::Document const& script) {
	preview_ui_document layout;
	layout.source = script.source;
	if(script.nodes.empty()) return layout;
	std::vector<uint32_t> mapped(script.nodes.size());
	for(uint32_t i = 1; i < script.nodes.size(); ++i) {
		const auto& node = script.nodes[i];
		mapped[i] = mapped[node.parent];
		if(!node.block) continue;
		preview_widget widget;
		widget.type = node.key;
		const auto type = preview_ui_fold(widget.type);
		if(type == "guitypes") continue;
		const auto prop = [&](std::string_view key, uint32_t index) -> std::string_view {
			for(auto child = script.nodes[index].first_child; child; child = script.nodes[child].next_sibling)
				if(!script.nodes[child].block && preview_ui_fold(script.nodes[child].key) == key) return script.nodes[child].value;
			return {};
		};
		const auto read = [&](std::string_view key) { return prop(key, i); };
		widget.name = read("name");
		if(widget.name.empty()) continue;
		if(type == "windowtype" || type == "containerwindowtype") widget.kind = preview_widget_kind::window;
		else if(type == "icontype") widget.kind = preview_widget_kind::sprite;
		else if(type == "guibuttontype" || type == "buttontype" || type == "checkboxtype") widget.kind = preview_widget_kind::button;
		else if(type == "instanttextboxtype" || type == "textboxtype" || type == "editboxtype") widget.kind = preview_widget_kind::text;
		else if(type == "listboxtype" || type == "smoothlistboxtype" || type == "overlappingelementsboxtype") widget.kind = preview_widget_kind::list;
		else if(type == "scrollbartype" || type == "extendedscrollbartype") widget.kind = preview_widget_kind::scrollbar;
		else widget.kind = preview_widget_kind::unsupported;
		widget.parent = mapped[node.parent];
		widget.line = node.line;
		widget.sprite = read("quadtexturesprite");
		if(widget.sprite.empty()) widget.sprite = read("spritetype");
		widget.font = read("font");
		if(widget.font.empty()) widget.font = read("buttonfont");
		widget.binding = read("mercator_binding");
		widget.clicksound = read("clicksound");
		widget.no_clicksound = read("no_clicksound") == "yes";
		widget.default_clicksound = read("mercator_default_clicksound");
		widget.action = read("mercator_action");
		widget.argument = read("mercator_argument");
		widget.condition = read("mercator_when");
		widget.style = read("mercator_style");
		widget.backdrop = read("mercator_backdrop");
		widget.text = read("text");
		if(widget.text.empty()) widget.text = read("buttontext");
		widget.tooltip = read("mercator_tooltip");
		if(widget.tooltip.empty()) widget.tooltip = read("delayedtooltiptext");
		if(widget.tooltip.empty()) widget.tooltip = read("tooltiptext");
		if(widget.tooltip.empty()) widget.tooltip = read("tooltip");
		// Line breaks: the script lexer reads a backslash as an escape (\x gives x), so authored text writes \\n, which
		// arrives as a backslash and n; it becomes a line break here, as EU4 breaks lines at \n in its own text.
		for(size_t at = widget.tooltip.find("\\n"); at != std::string::npos; at = widget.tooltip.find("\\n", at + 1))
			widget.tooltip.replace(at, 2, "\n");
		const auto number = [](std::string_view value, int fallback) {
			if(value.empty()) return fallback;
			int v = 0;
			const auto result = std::from_chars(value.data(), value.data() + value.size(), v);
			return result.ec == std::errc{} && result.ptr == value.data() + value.size() && v >= -1'000'000 && v <= 1'000'000 ? v : fallback;
		};
		int source_w = 0, source_h = 0;
		for(auto child = node.first_child; child; child = script.nodes[child].next_sibling) {
			auto const& block = script.nodes[child];
			if(!block.block) continue;
			const auto key = preview_ui_fold(block.key);
			if(key == "if_resolution") {
				preview_resolution_variant variant;
				variant.min_height = std::max(0, number(prop("min_height", child), 0));
				variant.max_height = std::max(0, number(prop("max_height", child), 0));
				variant.sprite = prop("quadtexturesprite", child);
				if(variant.sprite.empty()) variant.sprite = prop("spritetype", child);
				for(auto inner = block.first_child; inner; inner = script.nodes[inner].next_sibling) {
					auto const& part = script.nodes[inner];
					if(!part.block) continue;
					const auto part_key = preview_ui_fold(part.key);
					const std::pair<int, int> value{number(prop("x", inner), 0), number(prop("y", inner), 0)};
					if(part_key == "position") variant.position = value;
					else if(part_key == "size") variant.size = std::pair{std::max(0, value.first), std::max(0, value.second)};
				}
				widget.resolutions.push_back(std::move(variant));
				continue;
			}
			if(key == "bordersize") { widget.border_x = std::max(0, number(prop("x", child), 0)); widget.border_y = std::max(0, number(prop("y", child), 0)); continue; }
			if(key != "position" && key != "size" && !key.starts_with("mercator_")) continue;
			const int x = number(prop("x", child), 0), y = number(prop("y", child), 0);
			if(key == "position") { widget.x = x; widget.y = y; }
			else if(key == "size") { widget.width = x; widget.height = y; }
			// Negative source origins count from the right or bottom edge of the sprite frame.
			else if(key == "mercator_source") { widget.source.left = x; widget.source.top = y; }
			else if(key == "mercator_source_size") { source_w = std::max(0, x); source_h = std::max(0, y); }
			else if(key == "mercator_padding") { widget.padding_x = std::max(0, x); widget.padding_y = std::max(0, y); }
			else if(key == "mercator_fit_margin") { widget.fit_margin_x = std::max(0, x); widget.fit_margin_y = std::max(0, y); }
			else if(key == "mercator_min_viewport") { widget.min_viewport_x = std::max(0, x); widget.min_viewport_y = std::max(0, y); }
			else if(key == "mercator_max_viewport") { widget.max_viewport_x = std::max(0, x); widget.max_viewport_y = std::max(0, y); }
		}
		widget.source.right = widget.source.left + source_w;
		widget.source.bottom = widget.source.top + source_h;
		if(widget.source.empty()) widget.source = {};
		widget.text_size = std::clamp(number(read("mercator_text_size"), 0), 0, 96);
		widget.width = std::max(0, widget.width ? widget.width : number(read("maxwidth"), 0));
		widget.height = std::max(0, widget.height ? widget.height : number(read("maxheight"), 0));
		widget.frame = std::max(1, number(read("frame"), 1));
		const auto scale_text = read("scale");
		if(!scale_text.empty()) {
			float s = 1.f;
			const auto parsed = std::from_chars(scale_text.data(), scale_text.data() + scale_text.size(), s);
			if(parsed.ec == std::errc{} && parsed.ptr == scale_text.data() + scale_text.size() && s > 0 && s <= 16) widget.scale = s;
		}
		const auto read_float = [](std::string_view value, float minimum, float maximum) -> std::optional<float> {
			float v = 0.f;
			const auto parsed = std::from_chars(value.data(), value.data() + value.size(), v);
			if(value.empty() || parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || v < minimum || v > maximum)
				return std::nullopt;
			return v;
		};
		if(const auto s = read_float(read("mercator_scale"), .05f, 8.f)) widget.subtree_scale = *s;
		if(const auto a = read_float(read("alpha"), 0.f, 1.f)) widget.alpha = *a;
		const auto fit = preview_ui_fold(read("mercator_fit"));
		widget.fit_parent = fit == "yes" || fit == "1";
		widget.fit_offset_fixed = preview_ui_fold(read("mercator_fit_offset")) == "fixed";
		widget.start_collapsed = preview_ui_fold(read("mercator_collapsed")) == "yes";
		widget.color = preview_ui_color(read("mercator_color"));
		widget.fill = preview_ui_color(read("mercator_fill"), &widget.fill_alpha);
		widget.sprite_binding = read("mercator_sprite_binding");
		widget.country_binding = read("mercator_country_binding");
		widget.enabled_condition = read("mercator_enabled_when");
		widget.frame_binding = read("mercator_frame_binding");
		widget.progress_binding = read("mercator_progress");
		widget.progress_vertical = preview_ui_fold(read("mercator_progress_axis")) == "vertical";
		widget.valign_top = preview_ui_fold(read("mercator_valign")) == "top";
		widget.pie_binding = read("mercator_pie");
		widget.tint_binding = read("mercator_tint_binding");
		widget.offset_binding = read("mercator_offset_binding");
		widget.repeat = read("mercator_repeat");
		widget.scrollbar = read("scrollbartype");
		widget.smooth_list = type == "smoothlistboxtype";
		widget.slider_on_edge = read("mercator_slider_on_edge") == "yes";
		widget.slider_always = read("mercator_slider_always") == "yes";
		widget.repeat_across = read("mercator_repeat_across") == "yes" || read("mercator_repeat_across") == "left" || read("mercator_repeat_across") == "right";
		widget.repeat_from_left = read("mercator_repeat_across") == "left";
		widget.repeat_from_right = read("mercator_repeat_across") == "right"; // OverlappingElementsBoxType format = right
		widget.shield = read("mercator_shield");
		const auto flow = preview_ui_fold(read("mercator_flow"));
		widget.flow = flow == "left" ? 1 : flow == "right" ? 2 : flow == "down" ? 3 : 0;
		widget.flow_spacing = std::clamp(number(read("mercator_flow_spacing"), 0), 0, 1000);
		const auto shadow = preview_ui_fold(read("mercator_shadow"));
		widget.shadow = shadow == "yes" || shadow == "1";
		const auto anchor = preview_ui_fold(read("orientation"));
		constexpr std::array anchors{std::pair{"upper_left", ui::orientation::upper_left},
			std::pair{"upper_right", ui::orientation::upper_right}, std::pair{"lower_left", ui::orientation::lower_left},
			std::pair{"lower_right", ui::orientation::lower_right}, std::pair{"upper_center", ui::orientation::upper_center},
			std::pair{"lower_center", ui::orientation::lower_center}, std::pair{"center", ui::orientation::center},
			std::pair{"centre", ui::orientation::center}, std::pair{"center_middle", ui::orientation::center},
			std::pair{"center_up", ui::orientation::upper_center}, std::pair{"center_down", ui::orientation::lower_center},
			std::pair{"bottom_right", ui::orientation::lower_right}};
		const auto position = std::ranges::find(anchors, anchor, &std::pair<char const*, ui::orientation>::first);
		if(position != anchors.end()) widget.anchor = position->second;
		else widget.anchor_known = anchor.empty();
		const auto alignment = preview_ui_fold(read("format"));
		if(alignment == "center" || alignment == "centre") widget.alignment = ui::alignment::centered;
		if(alignment == "right") widget.alignment = ui::alignment::right;
		// A button's text is centred unless it says otherwise (EU4: provinceview.gui's sort_state_province_name "Name" and
		// view_edicts_button "View Edicts" have no format and are drawn centred).
		if(alignment.empty() && widget.kind == preview_widget_kind::button) widget.alignment = ui::alignment::centered;
		const auto clipping = preview_ui_fold(read("clipping"));
		widget.clip_children = (widget.kind == preview_widget_kind::list && clipping != "no") || clipping == "yes" || clipping == "1";
		mapped[i] = uint32_t(layout.widgets.size());
		layout.widgets.push_back(std::move(widget));
	}
	for(auto i = uint32_t(layout.widgets.size()); i-- > 1;) {
		auto& node = layout.widgets[i];
		node.subtree_end = std::max(node.subtree_end, i + 1);
		auto& parent = layout.widgets[node.parent];
		parent.subtree_end = std::max(parent.subtree_end, node.subtree_end);
	}
	return layout;
}

inline void read_preview_sounds(mercator::eu4::DataFiles const& files, std::unordered_map<std::string, preview_sound>& sounds,
		std::vector<std::string>& diagnostics) {
	// Sound effects (sound/*.asset: sound = { name file volume }); a button's clicksound names one. The file is looked up
	// in sound/ through the same overlay, so a mod can replace either the asset or the wave. Subfolders (amb/, battle/)
	// hold the map's ambient and battle sounds, not the interface's.
	sounds.clear();
	for(auto const& path : files.list("sound", ".asset")) {
		try {
			const auto asset = read_ui_script(files.resolve(path));
			for(uint32_t i = 1; i < asset.nodes.size(); ++i) {
				if(preview_ui_fold(asset.nodes[i].key) != "sound" || !asset.nodes[i].block) continue;
				const auto name = asset.scalar(i, "name");
				// A repeated key overrides the earlier one (army_move lists old/army_move.wav, then give_army_move_order.wav).
				std::string_view file;
				for(const auto child : asset.children(i, "file"))
					if(!asset.nodes[child].block) file = asset.nodes[child].value;
				if(name.empty() || file.empty()) continue;
				const auto relative = std::filesystem::path(std::u8string(file.begin(), file.end())).lexically_normal();
				if(relative.has_root_path() || std::find(relative.begin(), relative.end(), std::filesystem::path(L"..")) != relative.end()) continue;
				preview_sound sound{files.resolve(std::filesystem::path(L"sound") / relative), 1.0};
				if(const auto volume = asset.scalar(i, "volume"); !volume.empty()) sound.volume = std::clamp(std::atof(std::string(volume).c_str()), 0.0, 1.0);
				sounds.insert_or_assign(std::string(name), std::move(sound));
			}
		} catch(std::runtime_error const& error) { diagnostics.emplace_back(error.what()); }
	}
}

} // namespace extension
