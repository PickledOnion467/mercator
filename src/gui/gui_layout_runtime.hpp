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
	// Pixels per layout unit for this widget, including inherited subtree scale.
	float scale = 1.f;
};

struct widget_metrics {
	int width = 0, height = 0, scroll_y = 0;
	bool visible = true;
	// A position chosen for this layout pass (EU4's if_resolution) in place of the widget's own.
	std::optional<std::pair<int, int>> position;
};

template<class Widget>
layout_item place_widget_at(Widget const& node, layout_item parent, float scale, int x, int y, int width, int height) {
	const auto units = [scale](int n) { return int(std::lround(n * scale)); };
	const auto origin = anchored_origin(node.anchor, parent.bounds.width(), parent.bounds.height(), units(x), units(y));
	const int left = parent.bounds.left + origin.x, top = parent.bounds.top + origin.y;
	return {{left, top, left + int(std::lround(width * node.scale * scale)),
		top + int(std::lround(height * node.scale * scale))}, parent.clip, parent.visible, scale};
}
template<class Widget>
layout_item place_widget(Widget const& node, layout_item parent, float scale, int width, int height) {
	const auto units = [scale](int n) { return int(std::lround(n * scale)); };
	const auto origin = anchored_origin(node.anchor, parent.bounds.width(), parent.bounds.height(), units(node.x), units(node.y));
	const int left = parent.bounds.left + origin.x, top = parent.bounds.top + origin.y;
	return {{left, top, left + int(std::lround(width * node.scale * scale)),
		top + int(std::lround(height * node.scale * scale))}, parent.clip, parent.visible, scale};
}

// Optional widget properties. A subtree scale multiplies the positions and sizes of a
// widget and all descendants; fit_parent shrinks that scale so the widget, including its
// offset from the anchor, stays inside its parent at small resolutions.
template<class Widget>
float subtree_scale_of(Widget const& node) {
	if constexpr(requires { node.subtree_scale; }) return node.subtree_scale > 0.f ? node.subtree_scale : 1.f;
	else return 1.f;
}
template<class Widget>
bool fits_parent(Widget const& node) {
	if constexpr(requires { node.fit_parent; }) return node.fit_parent;
	else return false;
}
// A fit margin reserves parent space (in the parent's units, so at the unfitted scale) that the
// fitted subtree must leave free, e.g. a HUD strip along the opposite edge.
template<class Widget>
std::pair<int, int> fit_margin_of(Widget const& node) {
	if constexpr(requires { node.fit_margin_x; node.fit_margin_y; }) return {node.fit_margin_x, node.fit_margin_y};
	else return {0, 0};
}
template<class Widget>
bool fit_offset_fixed(Widget const& node) {
	if constexpr(requires { node.fit_offset_fixed; }) return node.fit_offset_fixed;
	else return false;
}
// With `fixed_offset`, the widget's own offset keeps its unfitted size and only the widget shrinks
// (a window below a HUD strip keeps its distance from the edge).
inline float fitted_scale(float scale, layout_rect parent, int x, int y, int width, int height, int margin_x = 0, int margin_y = 0,
		bool fixed_offset = false) {
	if(fixed_offset) {
		const auto room = [&](int available, int offset, int size, int margin) {
			const int used = int(std::lround((std::abs(offset) + margin) * scale));
			return size > 0 ? float(std::max(0, available - used)) / float(size) : 1e9f;
		};
		return std::min({scale, room(parent.width(), x < 0 ? std::max(0, -x - width) : x, width, margin_x),
			room(parent.height(), y < 0 ? std::max(0, -y - height) : y, height, margin_y)});
	}
	const auto limit = [](int available, int units) {
		return units > 0 ? float(std::max(0, available)) / float(units) : 1e9f;
	};
	// Extent measured from the anchored edge: a negative offset already includes the size.
	const auto extent = [](int offset, int size) { return offset >= 0 ? offset + size : std::max(-offset, size); };
	const int reserved_x = int(std::lround(margin_x * scale)), reserved_y = int(std::lround(margin_y * scale));
	return std::min({scale, limit(parent.width() - reserved_x, extent(x, width)),
		limit(parent.height() - reserved_y, extent(y, height))});
}

// Flow containers place their visible children one after another, `spacing` units apart: along x
// from the left edge (flow 1) or the right edge (flow 2), or down from the top (flow 3). Hidden
// children take no room.
template<class Widget>
std::pair<int, int> flow_of(Widget const& node) {
	if constexpr(requires { node.flow; node.flow_spacing; }) return {node.flow, node.flow_spacing};
	else return {0, 0};
}

// Widget indices are stable, in declaration order, with parents before children.
// Bindings supply measured content, visibility and scroll state independently.
template<class Widget, class Measure>
void layout_subtree(std::span<const Widget> widgets, size_t root, layout_item host, float scale,
		std::vector<layout_item>& result, Measure measure) {
	result.resize(widgets[root].subtree_end - root);
	result[0] = host;
	result[0].scale = scale;
	std::vector<int> flow_cursor(result.size(), 0);
	for(size_t i = root + 1; i < widgets[root].subtree_end; ++i) {
		const auto& node = widgets[i];
		auto parent = result[node.parent - root];
		if(widgets[node.parent].clip_children) parent.clip = intersect(parent.bounds, parent.clip);
		auto local = parent.scale * subtree_scale_of(node);
		parent.scale = local;
		const auto extent = measure(i, parent);
		if(fits_parent(node)) {
			const auto [margin_x, margin_y] = fit_margin_of(node);
			local = fitted_scale(local, parent.bounds, node.x, node.y, int(std::ceil(extent.width * node.scale)),
				int(std::ceil(extent.height * node.scale)), margin_x, margin_y, fit_offset_fixed(node));
		}
		parent.bounds.top -= extent.scroll_y;
		parent.bounds.bottom -= extent.scroll_y;
		auto& item = result[i - root];
		const auto [flow, spacing] = flow_of(widgets[node.parent]);
		if(flow && node.parent >= root) {
			auto& cursor = flow_cursor[node.parent - root];
			auto placed = node;
			const auto& container = widgets[node.parent];
			if(flow == 3) placed.y = cursor;
			else placed.x = flow == 2 ? std::max(0, container.width - cursor - extent.width) : cursor;
			item = place_widget(placed, parent, local, extent.width, extent.height);
			if(extent.visible) cursor += (flow == 3 ? extent.height : extent.width) + spacing;
		} else if(extent.position) {
			item = place_widget_at(node, parent, local, extent.position->first, extent.position->second, extent.width, extent.height);
		} else {
			item = place_widget(node, parent, local, extent.width, extent.height);
		}
		item.visible = item.visible && extent.visible;
	}
}

struct atlas_frame {
	int x = 0, width = 0;
	bool operator==(atlas_frame const&) const = default;
};
inline std::optional<atlas_frame> horizontal_atlas(int width, unsigned frames, unsigned index) {
	// Frames are width / frames wide; as in EU4, spare columns after the last frame are ignored.
	if(width <= 0 || !frames || frames > unsigned(width) || index >= frames)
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
