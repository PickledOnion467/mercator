#pragma once
#include "../gui/gui_layout_runtime.hpp"
#include <optional>
#include <stdexcept>
#include <string>

namespace extension {

enum class preview_widget_kind : uint8_t { window, sprite, button, text, list, scrollbar, unsupported };
using preview_ui_rect = ui::layout_rect;

struct preview_widget {
	std::string name, type, sprite, font, text, tooltip;
	std::string binding, action, argument, condition, style, backdrop;
	uint32_t parent = 0, subtree_end = 0, line = 0;
	int x = 0, y = 0, width = 0, height = 0, frame = 1;
	float scale = 1.f;
	// Mercator extensions shared by every external layout.
	float subtree_scale = 1.f;           // mercator_scale: scales a widget and its descendants
	bool fit_parent = false;             // mercator_fit: shrink the subtree to stay inside its parent
	ui::layout_rect source{};            // mercator_source/_size: draw only this texel rectangle of the sprite
	int padding_x = 0, padding_y = 0;    // mercator_padding: text inset inside the widget
	std::optional<uint32_t> color;       // mercator_color: "R G B" text ink, 0x00BBGGRR
	bool shadow = false;                 // mercator_shadow: soft drop shadow behind text
	int text_size = 0;                   // mercator_text_size: fallback-face pixel height in layout units
	ui::orientation anchor = ui::orientation::upper_left;
	ui::alignment alignment = ui::alignment::left;
	preview_widget_kind kind{};
	bool clip_children = false;
	bool anchor_known = true;
};

struct preview_ui_document {
	std::string source;
	std::vector<preview_widget> widgets{1};

	// Names are local to a container. An ambiguous query is an error; selection
	// of a repeated row or control can instead use its stable document index.
	uint32_t find(uint32_t root, std::string_view name) const {
		uint32_t found = 0;
		const auto end = root ? widgets.at(root).subtree_end : widgets.size();
		for(auto i = root + 1; i < end; ++i) {
			if(widgets[i].name != name) continue;
			if(found) throw std::runtime_error(source + ":" + std::to_string(widgets[i].line) +
				": ambiguous UI binding " + std::string(name));
			found = i;
		}
		return found;
	}
};

using preview_layout_item = ui::layout_item;
using ui::place_widget;

} // namespace extension
