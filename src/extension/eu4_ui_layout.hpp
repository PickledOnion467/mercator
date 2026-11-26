#pragma once
#include "gui_graphics.hpp"

namespace extension {

enum class preview_widget_kind : uint8_t { window, sprite, button, text, list, scrollbar, unsupported };
struct preview_ui_rect {
	int left = 0, top = 0, right = 0, bottom = 0;
	int width() const { return right - left; }
	int height() const { return bottom - top; }
	bool empty() const { return right <= left || bottom <= top; }
	bool operator==(preview_ui_rect const&) const = default;
};
inline preview_ui_rect intersect(preview_ui_rect a, preview_ui_rect b) {
	return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
}

struct preview_widget {
	std::string name, type, sprite, font, text, tooltip;
	uint32_t parent = 0, subtree_end = 0, line = 0;
	int x = 0, y = 0, width = 0, height = 0, frame = 1;
	float scale = 1.f;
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

struct preview_layout_item {
	preview_ui_rect bounds, clip;
};

// Alice anchors offset a widget's origin from the parent's edge or center.
// Negative right/bottom offsets in the installed files already include the
// intended inset. Subtracting widget dimensions here would shift those twice.
inline preview_layout_item place_preview_widget(preview_widget const& node, preview_layout_item parent,
		float scale, int width, int height) {
	const auto units = [scale](int n) { return int(std::lround(n * scale)); };
	const auto anchor = node.anchor;
	const int x = anchor == ui::orientation::upper_right || anchor == ui::orientation::lower_right ? parent.bounds.right :
		anchor == ui::orientation::upper_center || anchor == ui::orientation::lower_center || anchor == ui::orientation::center ?
			parent.bounds.left + parent.bounds.width() / 2 : parent.bounds.left;
	const int y = anchor == ui::orientation::lower_left || anchor == ui::orientation::lower_right ||
		anchor == ui::orientation::lower_center ? parent.bounds.bottom :
		anchor == ui::orientation::center ? parent.bounds.top + parent.bounds.height() / 2 : parent.bounds.top;
	const int left = x + units(node.x), top = y + units(node.y);
	return {{left, top, left + int(std::lround(width * node.scale * scale)),
		top + int(std::lround(height * node.scale * scale))}, parent.clip};
}

} // namespace extension
