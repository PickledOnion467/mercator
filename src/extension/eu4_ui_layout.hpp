#pragma once
#include "../gui/gui_layout_runtime.hpp"
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

namespace extension {

enum class preview_widget_kind : uint8_t { window, sprite, button, text, list, scrollbar, unsupported };
using preview_ui_rect = ui::layout_rect;

// An EU4 maskedShieldType (interface/*.gfx): the flag is cut by the mask (textureFile2) and the overlay (textureFile1)
// drawn over it; paths are relative to the game or mod root.
struct preview_masked_shield {
	std::string overlay, mask;
};
// EU4's if_resolution block: on screens min_height to max_height tall (0: unbounded) the widget takes this position, size
// and sprite in place of its own (interface/countrygovernmentview.gui's culture lists: 102, 253 or 432 px tall).
struct preview_resolution_variant {
	int min_height = 0, max_height = 0;
	std::optional<std::pair<int, int>> position, size;
	std::string sprite;
};
// A sound effect from sound/*.asset (sound = { name file volume }); the file sits beside the asset.
struct preview_sound {
	std::filesystem::path path;
	double volume = 1.0;
};
struct preview_widget {
	std::string name, type, sprite, font, text, tooltip;
	std::vector<preview_resolution_variant> resolutions;
	std::string binding, action, argument, condition, style, backdrop;
	std::string clicksound;               // clicksound: the sound name the button plays (sound/*.asset)
	bool no_clicksound = false;           // no_clicksound = yes: a silent button
	std::string default_clicksound;       // mercator_default_clicksound: the sound of buttons below that name neither their own nor their sprite's
	uint32_t parent = 0, subtree_end = 0, line = 0;
	int x = 0, y = 0, width = 0, height = 0, frame = 1;
	float scale = 1.f;
	// Mercator extensions shared by every external layout.
	float subtree_scale = 1.f;           // mercator_scale: scales a widget and its descendants
	bool fit_parent = false;             // mercator_fit: shrink the subtree to stay inside its parent
	int fit_margin_x = 0, fit_margin_y = 0; // mercator_fit_margin: parent space the fitted subtree leaves free
	bool start_collapsed = false;        // mercator_collapsed = "yes": hidden until a `toggle` action shows it
	bool fit_offset_fixed = false;       // mercator_fit_offset = "fixed": fitting shrinks the widget, not its offset
	ui::layout_rect source{};            // mercator_source/_size: draw only this texel rectangle of the sprite
	int padding_x = 0, padding_y = 0;    // mercator_padding: text inset inside the widget
	bool valign_top = false;             // mercator_valign = "top": text starts at the top inset, as EU4's borderSize places it
	int border_x = -1, border_y = -1;    // borderSize (-1: none); an installed EU4 layout's text starts this far in from the top
	std::optional<uint32_t> color;       // mercator_color: "R G B" text ink, 0x00BBGGRR
	bool shadow = false;                 // mercator_shadow: soft drop shadow behind text
	int text_size = 0;                   // mercator_text_size: fallback-face pixel height in layout units
	std::string sprite_binding;          // mercator_sprite_binding: binding whose value names the sprite to draw
	std::string country_binding;         // mercator_country_binding: binding whose value is a country tag (shield art)
	std::string enabled_condition;       // mercator_enabled_when: condition for an enabled (not dimmed) widget
	std::string frame_binding;           // mercator_frame_binding: binding holding a 1-based sprite frame
	std::string progress_binding;        // mercator_progress: binding holding 0-1; the widget is drawn cropped to that share
	bool progress_vertical = false;
	std::string pie_binding;             // mercator_pie: binding holding "percent:r,g,b;..." slices, drawn clockwise from 12 o'clock      // mercator_progress_axis = "vertical": fills from the bottom (EU4's morale bars)
	float alpha = 1.f;                   // alpha: EU4's own widget opacity (0-1), multiplying the art's
	std::string tint_binding;            // mercator_tint_binding: "r,g,b" (0-255) multiplying the art, as EU4 colours a sprite
	std::string offset_binding;          // mercator_offset_binding: "x,y" layout units added to the position (EU4 moving a window in code)
	std::string repeat;                  // mercator_repeat: a list whose first child is a row template repeated per data row
	std::string scrollbar;               // scrollbartype: EU4's slider for this list ("standardlistbox_slider")
	bool smooth_list = false;            // smoothListboxType: its slider sits on the list's right edge
	bool repeat_across = false;          // mercator_repeat_across: rows side by side, centred in the list ("yes"), from its left ("left") or right ("right")
	bool repeat_from_left = false, repeat_from_right = false;
	bool slider_on_edge = false;
	bool slider_always = false;          // mercator_slider_always: the slider shows even when every row fits         // mercator_slider_on_edge: a listboxType whose slider sits on its right edge too
	std::string shield;                  // mercator_shield: the EU4 maskedShieldType the flag is drawn in (style masked_shield)
	std::optional<uint32_t> fill;        // mercator_fill: "R G B [A]" panel fill, 0x00BBGGRR
	uint8_t fill_alpha = 255;            //   its opacity; translucent fills keep the map visible beneath
	int min_viewport_x = 0, min_viewport_y = 0; // mercator_min_viewport: hidden on smaller viewports (layout units)
	int max_viewport_x = 0, max_viewport_y = 0; // mercator_max_viewport: hidden on larger viewports (EU4's if_resolution max)
	int flow = 0, flow_spacing = 0;      // mercator_flow: "left"/"right"/"down" packs visible children; mercator_flow_spacing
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

// The if_resolution block that applies on a screen `height` tall (layout units), or none.
inline preview_resolution_variant const* preview_resolution(preview_widget const& widget, int height) {
	for(auto const& variant : widget.resolutions)
		if((!variant.min_height || height >= variant.min_height) && (!variant.max_height || height <= variant.max_height)) return &variant;
	return nullptr;
}

using preview_layout_item = ui::layout_item;
using ui::place_widget;

} // namespace extension
