#pragma once
#include "gui_layout_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace ui {

struct layout_rect {
	int left = 0, top = 0, right = 0, bottom = 0;
	int width() const { return right - left; }
	int height() const { return bottom - top; }
	bool empty() const { return right <= left || bottom <= top; }
	bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
	bool operator==(layout_rect const&) const = default;
};
inline layout_rect intersect(layout_rect a, layout_rect b) {
	return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
}

struct layout_item {
	layout_rect bounds, clip;
	bool visible = true;
};

struct widget_metrics {
	int width = 0, height = 0, scroll_y = 0;
	bool visible = true;
};

template<class Widget>
layout_item place_widget(Widget const& node, layout_item parent, float scale, int width, int height) {
	const auto units = [scale](int n) { return int(std::lround(n * scale)); };
	const auto origin = anchored_origin(node.anchor, parent.bounds.width(), parent.bounds.height(), units(node.x), units(node.y));
	const int left = parent.bounds.left + origin.x, top = parent.bounds.top + origin.y;
	return {{left, top, left + int(std::lround(width * node.scale * scale)),
		top + int(std::lround(height * node.scale * scale))}, parent.clip, parent.visible};
}

// Widget indices are stable, in declaration order, with parents before children.
// Bindings supply measured content, visibility and scroll state independently.
template<class Widget, class Measure>
void layout_subtree(std::span<const Widget> widgets, size_t root, layout_item host, float scale,
		std::vector<layout_item>& result, Measure measure) {
	result.resize(widgets[root].subtree_end - root);
	result[0] = host;
	for(size_t i = root + 1; i < widgets[root].subtree_end; ++i) {
		const auto& node = widgets[i];
		auto parent = result[node.parent - root];
		if(widgets[node.parent].clip_children) parent.clip = intersect(parent.bounds, parent.clip);
		const auto extent = measure(i, parent);
		parent.bounds.top -= extent.scroll_y;
		parent.bounds.bottom -= extent.scroll_y;
		auto& item = result[i - root];
		item = place_widget(node, parent, scale, extent.width, extent.height);
		item.visible = item.visible && extent.visible;
	}
}

struct atlas_frame {
	int x = 0, width = 0;
	bool operator==(atlas_frame const&) const = default;
};
inline std::optional<atlas_frame> horizontal_atlas(int width, unsigned frames, unsigned index) {
	if(width <= 0 || !frames || frames > unsigned(width) || unsigned(width) % frames || index >= frames)
		return std::nullopt;
	const auto stride = width / int(frames);
	return atlas_frame{int(index) * stride, stride};
}

// Map a destination pixel to a stretched slice, preserving the source caps.
inline int sliced_axis(int offset, int destination, int source, int source_border, int destination_border) {
	source_border = std::clamp(source_border, 0, (source - 1) / 2);
	destination_border = std::clamp(destination_border, 0, (destination - 1) / 2);
	if(source_border == 0 || destination_border == 0) return offset * source / destination;
	if(offset < destination_border) return offset * source_border / destination_border;
	if(offset >= destination - destination_border)
		return source - 1 - (destination - 1 - offset) * source_border / destination_border;
	return source_border + (offset - destination_border) * (source - 2 * source_border) /
		(destination - 2 * destination_border);
}

template<class Token>
struct target_region {
	layout_rect area;
	Token token;
	bool enabled = true;
};
template<class Token>
Token hit_test(std::span<const target_region<Token>> regions, int x, int y, bool include_disabled = false) {
	for(auto it = regions.rbegin(); it != regions.rend(); ++it)
		if((it->enabled || include_disabled) && it->area.contains(x, y)) return it->token;
	return {};
}
template<class Token>
Token next_focus(std::span<const target_region<Token>> regions, Token current, bool backwards) {
	if(regions.empty()) return {};
	const size_t size = regions.size();
	size_t start = backwards ? 0 : size - 1;
	for(size_t i = 0; i < size; ++i)
		if(regions[i].token == current) { start = i; break; }
	for(size_t step = 1; step <= size; ++step) {
		const auto& candidate = regions[(start + (backwards ? size - step : step)) % size];
		if(candidate.enabled && !candidate.area.empty()) return candidate.token;
	}
	return {};
}
inline int scroll_origin(int current, int rows, int visible, int delta) {
	return int(std::clamp<long long>(static_cast<long long>(current) + delta, 0, std::max(0, rows - visible)));
}

} // namespace ui
