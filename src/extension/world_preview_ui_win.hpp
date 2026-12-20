#pragma once
#include "../gui/gui_bitmap_font.hpp"
#include "original_fonts_win.hpp"
#include "eu4_preview_definitions.hpp"
#include "eu4_ui_parse.hpp"
#include "eu4_preview_trade.hpp"
#include "eu4_preview_war.hpp"
#include "eu4_preview_alerts.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_technology.hpp"
#include "eu4_preview_institutions.hpp"
#include "eu4_preview_cores.hpp"
#include "eu4_preview_development.hpp"
#include "eu4_preview_ideas.hpp"
#include "eu4_preview_buildings.hpp"
#include "eu4_preview_great_projects.hpp"
#include "eu4_preview_ai_threat.hpp" // preview_ai_war_enthusiasm (the war icons)
#include "eu4_preview_advisors.hpp"
#include "eu4_preview_colonies.hpp"
#include "eu4_preview_parliament.hpp"
#include "eu4_modifier_order.hpp"
#include <set>
#include "../gui/gui_text_bindings.hpp"
#include <deque>
#include <functional>
#include <map>
#include <unordered_set>

namespace extension {
// A localisation key's text (catalog.event_texts, the keys registered in eu4_preview_import.hpp), else `fallback`.
inline std::wstring preview_loc_or(preview_catalog const& catalog, std::string const& key, std::wstring const& fallback) {
	const auto found = catalog.event_texts.find(key);
	return found != catalog.event_texts.end() && !found->second.empty() ? found->second : fallback;
}

// Font audit (MERCATOR_FONT_AUDIT=<file>): every text that leaves the installed EU4 fonts ("fallback") or is cut
// to fit its box ("truncated") is appended once, tab-separated with where it was drawn.
inline std::wstring const& font_audit_path() {
	static const std::wstring path = [] {
		wchar_t buffer[MAX_PATH]{};
		const auto length = GetEnvironmentVariableW(L"MERCATOR_FONT_AUDIT", buffer, MAX_PATH);
		return length && length < MAX_PATH ? std::wstring(buffer, length) : std::wstring{};
	}();
	return path;
}
inline bool font_audit_enabled() { return !font_audit_path().empty(); }
inline void font_audit_note(std::string_view kind, std::string_view where, std::wstring_view text) {
	auto const& path = font_audit_path();
	if(path.empty() || text.empty()) return;
	static std::set<std::string> seen;
	auto line = std::string(kind) + "\t" + std::string(where) + "\t" + simple_fs::native_to_utf8(std::wstring(text));
	for(auto& c : line) if(c == '\r' || c == '\n') c = ' ';
	if(!seen.insert(line).second) return;
	std::ofstream(std::filesystem::path(path), std::ios::app | std::ios::binary) << line << '\n';
}

enum class preview_ui_action { none, single_player, main_menu, random_country, country, fit, terrain, calendar, slower, faster, campaign, back, inspect, map_modes, map_mode, minimap, zoom_in, zoom_out, management, inspect_owner, close, tooltip, toggle, quit, diplomacy_category, recruit, army_close, assault, declare_war, boost_stability, merchant, protect_trade, peace_send, peace_close, peace_toggle, peace_clear, peace_suggest, peace_gold_more, peace_gold_less, take_loan, repay_loan, repay_all_loans, event_choose, research_tech, embrace_institution, make_core, buy_development, idea_slot, idea_choose, idea_select_close, build_open, build_choose, build_close, advisor_hire, advisor_fire, reform_open, reform_choose, reform_close, add_trade_company, area_view, invest, make_state, abandon_state, send_missionary, change_autonomy, state_sort, idea_abandon, building_demolish, great_project_upgrade, great_project_boost, great_project_cancel, war_icon, advisor_promote, root_out, maintenance, diplomacy_sort, set_focus, diplomacy_tab,
	map_mode_slot, map_mode_category, map_mode_pick, map_mode_remove, map_mode_add, map_mode_list_close, diplomatic_action, toggle_shadows,
	merchant_collect, merchant_transfer, merchant_recall, merchant_cancel, take_decision, reduce_war_exhaustion, army_goto, army_next, army_prev, army_disband, army_split, army_detach_siege, recruit_general, policy_slot, policy_choose, policy_close, leader_open, leader_choose, leader_none, leader_close, leader_dismiss, leader_detach, army_force_march, army_consolidate, religion_send, army_scorch, recruit_leader, culture_promote, culture_demote, culture_select, army_attach, army_allow_attach, army_merge, reorg_open, reorg_close, reorg_move, reorg_kind, reorg_select, army_detach_damaged, monarch_general, war_taxes, debase_currency, go_bankrupt, siege_view_close, siege_view_toggle, mothball_all_forts, activate_all_forts, promote_mercantilism, strengthen_government, upgrade_rank, complete_mission, send_colonist, colonial_ok, colonial_type, steer_trade, alert, message_popup_ok, message_popup_goto, message_settings_open, message_settings_toggle, message_settings_ok, message_settings_cancel, great_powers_open, great_powers_close, war_overview_close, war_overview_peace, declare_war_cb, declare_war_confirm, declare_war_cancel, parliament_open, parliament_close, parliament_start, parliament_issue, parliament_back, parliament_reset, parliament_bribe };

struct preview_ui_target {
	preview_ui_action action{};
	unsigned argument = 0;
	bool operator==(preview_ui_target const&) const = default;
};

// The lobby rail and floating campaign window share a cached OpenGL surface.
// EU4's percent text (FUN_1414be1a0 with no decimals): the value in thousandths cut toward zero, "%" after it; 0 in
// yellow (textcolors Y), below 0 in green (G), above in red (R), as colour codes the text painter reads.
inline std::wstring preview_eu4_percent(double value) {
	const long long fixed = std::llround(value * 1000.0);
	if(fixed == 0) return L"\u00a7Y0%\u00a7!";
	return std::wstring(fixed < 0 ? L"\u00a7G-" : L"\u00a7R") + std::to_wstring(std::llabs(fixed) / 1000) + L"%\u00a7!";
}
class preview_world_interface {
	struct image {
		int width = 0, height = 0;
		std::vector<unsigned char> rgba;
		unsigned frames = 1;
		int border_x = 0, border_y = 0;
		int frame_width() const { return ui::horizontal_atlas(width, frames, 0).value_or(ui::atlas_frame{}).width; }
	};
	struct canvas {
		HDC dc = CreateCompatibleDC(nullptr);
		HBITMAP bitmap = nullptr;
		HGDIOBJ previous = nullptr;
		unsigned char* pixels = nullptr;
		int width, height;
		bool transparent;
		// EU4 draws a disabled button's art in greyscale at full opacity (its luma: a locked idea slot's blue
		// 34 44 58 becomes 43 43 43 in the live view); blits use it while set.
		mutable bool greyscale = false;
		// A colour multiplying blitted art while set (EU4's sprite colour, e.g. a decision banner's DECISION_COLOR).
		mutable std::optional<COLORREF> art_tint;

		canvas(int w, int h, bool alpha = false) : width(w), height(h), transparent(alpha) {
			BITMAPINFO info{};
			info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			info.bmiHeader.biWidth = w;
			info.bmiHeader.biHeight = -h;
			info.bmiHeader.biPlanes = 1;
			info.bmiHeader.biBitCount = 32;
			info.bmiHeader.biCompression = BI_RGB;
			void* storage = nullptr;
			if(dc) bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
			if(bitmap) previous = SelectObject(dc, bitmap);
			pixels = static_cast<unsigned char*>(storage);
			if(transparent && pixels) std::fill_n(pixels, size_t(w) * h * 4, 0);
		}
		~canvas() {
			if(previous) SelectObject(dc, previous);
			if(bitmap) DeleteObject(bitmap);
			if(dc) DeleteDC(dc);
		}
		canvas(canvas const&) = delete;
		canvas& operator=(canvas const&) = delete;
		// The overlay is composited premultiplied (ONE, ONE_MINUS_SRC_ALPHA). GDI leaves alpha at
		// zero, which would add the fill colour onto the map, so transparent surfaces blend here.
		void fill(RECT rect, COLORREF color) const {
			if(transparent) {
				tint(rect, color, 255);
				return;
			}
			SetDCBrushColor(dc, color);
			FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		// Source-over blend of a flat colour at `alpha`, keeping the surface premultiplied.
		void tint(RECT rect, COLORREF color, unsigned alpha) const {
			if(!pixels || !alpha) return;
			GdiFlush();
			const unsigned bgr[3]{GetBValue(color), GetGValue(color), GetRValue(color)};
			for(int y = std::max(0L, rect.top); y < std::min(long(height), rect.bottom); ++y)
				for(int x = std::max(0L, rect.left); x < std::min(long(width), rect.right); ++x) {
					auto* out = pixels + 4 * (size_t(y) * width + x);
					for(int c = 0; c < 3; ++c)
						out[c] = static_cast<unsigned char>((bgr[c] * alpha + out[c] * (255 - alpha) + 127) / 255);
					out[3] = transparent ? static_cast<unsigned char>(alpha + (out[3] * (255 - alpha) + 127) / 255) : 255;
				}
		}
		// A pie chart filling the circle inscribed in `rect` (EU4's pieChartType sprites), slices in percent clockwise from
		// `start` turns past 12 o'clock; edge pixels are covered by 4x4 samples.
		void pie(RECT rect, RECT clip, std::vector<std::pair<double, COLORREF>> const& slices, double start = 0) const {
			if(!pixels || slices.empty()) return;
			GdiFlush();
			const double cx = (rect.left + rect.right) / 2.0, cy = (rect.top + rect.bottom) / 2.0;
			const double radius = std::min(rect.right - rect.left, rect.bottom - rect.top) / 2.0;
			if(radius <= 0) return;
			double total = 0;
			for(auto const& [share, color] : slices) total += std::max(0.0, share);
			if(total <= 0) return;
			constexpr double tau = 6.283185307179586;
			const auto slice_at = [&](double x, double y) -> COLORREF {
				double turn = std::atan2(x - cx, cy - y) / tau - start;
				turn -= std::floor(turn);
				double edge = 0;
				for(auto const& [share, color] : slices) {
					edge += std::max(0.0, share) / total;
					if(turn < edge) return color;
				}
				return slices.back().second;
			};
			for(long y = std::max({0L, rect.top, clip.top}); y < std::min({long(height), rect.bottom, clip.bottom}); ++y)
				for(long x = std::max({0L, rect.left, clip.left}); x < std::min({long(width), rect.right, clip.right}); ++x) {
					unsigned sum[3]{}, covered = 0;
					for(int sy = 0; sy < 4; ++sy)
						for(int sx = 0; sx < 4; ++sx) {
							const double px = x + (sx + .5) / 4.0, py = y + (sy + .5) / 4.0;
							if((px - cx) * (px - cx) + (py - cy) * (py - cy) > radius * radius) continue;
							const auto color = slice_at(px, py);
							sum[0] += GetBValue(color);
							sum[1] += GetGValue(color);
							sum[2] += GetRValue(color);
							++covered;
						}
					if(!covered) continue;
					const unsigned alpha = covered * 255 / 16;
					auto* out = pixels + 4 * (size_t(y) * width + x);
					for(int c = 0; c < 3; ++c)
						out[c] = static_cast<unsigned char>((sum[c] / covered * alpha + out[c] * (255 - alpha) + 127) / 255);
					out[3] = transparent ? static_cast<unsigned char>(alpha + (out[3] * (255 - alpha) + 127) / 255) : 255;
				}
		}
		void contain(image const& source, RECT rect, unsigned opacity, unsigned frame = 0) const {
			if(source.rgba.empty()) return;
			const auto w = rect.right - rect.left, h = rect.bottom - rect.top;
			const auto span = std::min(w, long(MulDiv(h, source.frame_width(), source.height)));
			const auto rise = std::min(h, long(MulDiv(w, source.height, source.frame_width())));
			const auto x = rect.left + (w - span) / 2, y = rect.top + (h - rise) / 2;
			blit(source, {x, y, x + span, y + rise}, opacity, nullptr, frame);
		}
		// `region` optionally selects a texel rectangle inside the chosen frame. Corner
		// borders are only preserved when the region spans the whole frame.
		void blit(image const& source, RECT rect, unsigned opacity = 255, RECT const* clip = nullptr, unsigned frame = 0,
				float border_scale = 0.f, image const* mask = nullptr, ui::layout_rect const* region = nullptr) const {
			const int w = rect.right - rect.left, h = rect.bottom - rect.top;
			if(source.rgba.empty() || w <= 0 || h <= 0) return;
			const auto visible = clip ? *clip : rect;
			if(IsRectEmpty(&visible)) return;
			GdiFlush();
			const int frame_width = source.frame_width();
			int frame_left = int(std::min(frame, source.frames - 1)) * frame_width, frame_top = 0;
			int span_x = frame_width, span_y = source.height;
			int edge_x = source.border_x, edge_y = source.border_y;
			if(region && !region->empty()) {
				const auto inside = ui::intersect(*region, {0, 0, frame_width, source.height});
				if(inside.empty()) return;
				frame_left += inside.left;
				frame_top = inside.top;
				span_x = inside.width();
				span_y = inside.height();
				if(span_x != frame_width) edge_x = 0;
				if(span_y != source.height) edge_y = 0;
			}
			const int border_x = std::lround(edge_x * border_scale), border_y = std::lround(edge_y * border_scale);
			// A plain sprite drawn smaller than its art (scale below 1, no 9-slice edges): EU4's GPU filters it, so a thin bright
			// edge blends into its neighbours (the technology items' 0.6 buildings lose their gold frame's glare). Each output
			// pixel averages the source pixels it covers, weighted by overlap, in premultiplied alpha.
			if(!edge_x && !edge_y && !mask && !greyscale && !art_tint && (w < span_x || h < span_y)) {
				const double fx = double(span_x) / w, fy = double(span_y) / h;
				for(int y = std::max(0L, visible.top); y < std::min(long(height), visible.bottom); ++y) {
					const double sy0 = (y - rect.top) * fy, sy1 = sy0 + fy;
					for(int x = std::max(0L, visible.left); x < std::min(long(width), visible.right); ++x) {
						const double sx0 = (x - rect.left) * fx, sx1 = sx0 + fx;
						double sum[4]{}, weight = 0;
						for(int sy = int(sy0); sy < int(std::ceil(sy1)) && sy < span_y; ++sy) {
							const double wy = std::min(sy1, sy + 1.0) - std::max(sy0, double(sy));
							for(int sx = int(sx0); sx < int(std::ceil(sx1)) && sx < span_x; ++sx) {
								const double wgt = wy * (std::min(sx1, sx + 1.0) - std::max(sx0, double(sx)));
								const auto i = 4 * (size_t(frame_top + sy) * source.width + frame_left + sx);
								const double alpha = source.rgba[i + 3] / 255.0;
								for(int c = 0; c < 3; ++c) sum[c] += wgt * alpha * source.rgba[i + 2 - c];
								sum[3] += wgt * alpha;
								weight += wgt;
							}
						}
						if(weight <= 0 || sum[3] <= 0) continue;
						const unsigned a = unsigned(std::lround(sum[3] / weight * 255.0)) * opacity / 255;
						auto* out = pixels + 4 * (size_t(y) * width + x);
						if(transparent) out[3] = static_cast<unsigned char>(a + (out[3] * (255 - a) + 127) / 255);
						for(int c = 0; c < 3; ++c) {
							const double colour = sum[c] / sum[3]; // un-premultiplied
							out[c] = static_cast<unsigned char>((unsigned(std::lround(colour)) * a + out[c] * (255 - a) + 127) / 255);
						}
					}
				}
				return;
			}
			for(int y = std::max(0L, visible.top); y < std::min(long(height), visible.bottom); ++y) {
				const auto row = frame_top + ui::sliced_axis(y - rect.top, h, span_y, edge_y, border_y);
				for(int x = std::max(0L, visible.left); x < std::min(long(width), visible.right); ++x) {
					const auto column = ui::sliced_axis(x - rect.left, w, span_x, edge_x, border_x);
					const auto i = 4 * (size_t(row) * source.width + frame_left + column);
					auto a = unsigned(source.rgba[i + 3]) * opacity / 255;
					if(mask) {
						const auto m = size_t(y - rect.top) * mask->height / h * mask->width + size_t(x - rect.left) * mask->width / w;
						a = a * mask->rgba[4 * m + 3] / 255;
					}
					auto* out = pixels + 4 * (size_t(y) * width + x);
					if(transparent) out[3] = static_cast<unsigned char>(a + (out[3] * (255 - a) + 127) / 255);
					if(greyscale) {
						// gfx/FX/buttonstate*.shader PixelShaderDisable: dot(rgb, (0.212671, 0.715160, 0.072169)).
						const unsigned luma = (212671u * source.rgba[i] + 715160u * source.rgba[i + 1] + 72169u * source.rgba[i + 2] + 500000u) / 1000000u;
						for(int c = 0; c < 3; ++c) out[c] = static_cast<unsigned char>((luma * a + out[c] * (255 - a) + 127) / 255);
					} else if(art_tint) {
						const unsigned factor[3] = {GetBValue(*art_tint), GetGValue(*art_tint), GetRValue(*art_tint)};
						for(int c = 0; c < 3; ++c)
							out[c] = static_cast<unsigned char>((source.rgba[i + 2 - c] * factor[c] / 255 * a + out[c] * (255 - a) + 127) / 255);
					} else
					for(int c = 0; c < 3; ++c)
						out[c] = static_cast<unsigned char>((source.rgba[i + 2 - c] * a + out[c] * (255 - a) + 127) / 255);
				}
			}
		}
		void make_opaque(RECT rect) const {
			GdiFlush();
			for(int y = rect.top; y < rect.bottom; ++y)
				for(int x = rect.left; x < rect.right; ++x)
					pixels[4 * (size_t(y) * width + x) + 3] = 255;
		}
	};

	GLuint program = 0, vao = 0, texture = 0, navigation_texture = 0, marker_texture = 0, clock_texture = 0;
	bool clock_transparent = false;
	GLint panel_extent = -1, panel_alpha = -1;
	int panel_width = 0, panel_height = 0, window_width = 0;
	int uploaded_width = 0, uploaded_height = 0;
	UINT layout_dpi = 96;
	bool dirty = true;
	int first_row = 0, wheel_remainder = 0;
	std::vector<unsigned> rows;
	using hit_regions = std::vector<ui::target_region<preview_ui_target>>;
	struct scroll_region { preview_ui_rect bounds; uint32_t widget; int limit; };
	std::vector<scroll_region> campaign_scroll_regions;
	std::unordered_map<uint32_t, int> campaign_scroll;
	preview_ui_target focused{};
	hit_regions targets, navigation_hits, clock_hits;
	hit_regions map_icon_hits; // the trade map mode's node panels and steer buttons, drawn over the map each frame
	hit_regions alert_hits;    // the alert banners (draw_alerts), argument = alert id
	preview_ui_target hovered{};
	bool tooltip = false;
	std::chrono::steady_clock::time_point hover_since{};
	image campaign_button, development_icon, flag;
	// EU4's maskedShieldType definitions by sprite name (GFX_shield_small...), from the game and mod interface files.
	std::unordered_map<std::string, preview_masked_shield> shield_types;
	unsigned flag_country = 0;
	unsigned inspected_country = 0, secondary_flag_country = 0;
	// The country the diplomacy page describes: another country after a right-click on its land, else the player's.
	unsigned diplomacy_target = 0;
	// The diplomacy view's three sub-tabs (show_diploactions, show_opinions, show_diplofeedback): 0 actions, 1 opinions,
	// 2 feedback; UINT_MAX until one is clicked, when EU4 opens opinions for the player's own country and actions for another.
	// A chosen tab stays chosen for every country viewed after (as EU4 keeps it), except actions, which the player's own
	// country does not have (show_diploactions does nothing there): opinions shows instead.
	unsigned diplomacy_tab = UINT_MAX;
	std::vector<std::wstring> peace_rows; // province name, peace cost, diplomatic power, prestige
	std::array<std::wstring, 9> peace_texts; // owned storage for the peace window's values (values holds views)
	// The event window (EU4's EventWindow): the player's first pending event; options are the visible ones.
	std::array<std::wstring, 3> event_window_texts; // title, description, picture sprite
	std::vector<std::wstring> event_option_rows, event_option_tooltips;
	std::vector<uint16_t> trade_row_nodes; // the trade page's rows: their node indices
	std::vector<std::wstring> diplomacy_texts, diplomacy_enemy_tags, diplomacy_rival_tags;
	std::vector<preview_diplomacy_row> diplomacy_rows_live; // the relation rows, rebuilt with the values
	// The action list: Declare War, then each category, its actions listed under it while it is open, as in EU4.
	std::array<bool, 9> diplomacy_open_categories{};
	struct diplomacy_action_row { int category = -1; bool action = false; std::wstring label; std::string sprite; int index = -1; }; // index: catalog.diplomatic_actions
	std::vector<diplomacy_action_row> diplomacy_action_rows;
	// The opinion list (diploopinion_list, countryactionentry rows filled by FUN_140ef3d70): every other country the
	// player knows, by name; first that country's opinion of the viewed one (country_opinion), then the viewed one's of it
	// (country_opinion_2). Rebuilt when the viewed country or the day changes.
	struct diplomacy_opinion_row { unsigned country = 0; int theirs = 0, ours = 0; };
	std::vector<diplomacy_opinion_row> diplomacy_opinion_rows;
	unsigned diplomacy_opinion_country = 0;
	uint32_t diplomacy_opinion_day = UINT32_MAX;
	unsigned diplomacy_sorted_column = 0; bool diplomacy_sorted_descending = false; // the order the list was last sorted in
	image secondary_flag;

	struct authored_control {
		uint32_t widget = 0;
		preview_ui_target target{};
		authored_control() = default;
		authored_control(uint32_t id, preview_ui_action action, unsigned argument = 0) : widget(id), target{action, argument} {}
	};
	struct authored_presentation {
		std::wstring_view text;
		image const* replacement = nullptr;
		bool enabled = true;
		bool selected = false;
		bool visible = true;
		std::optional<unsigned> frame;
		std::optional<float> progress; // mercator_progress: the share of the widget drawn
		std::vector<std::pair<double, COLORREF>> pie; // mercator_pie: slices in percent
		double pie_start = 0; // where the first slice starts, in turns clockwise from 12 o'clock ("@0.5;" in the binding)
		std::optional<COLORREF> tint; // mercator_tint_binding: the art's colour multiplied by this
		std::optional<std::pair<int, int>> offset; // mercator_offset_binding: added to the widget's position
	};
	preview_ui_document const* dashboard_layout = nullptr;
	uint32_t dashboard_root = 0;
	preview_ui_document const* lobby_layout = nullptr;
	// speed_controls.gui widgets in file order; speed_indicator stays last (painted with the speed frame). The first five
	// are what the installed clock needs; the rest are drawn when the install has them.
	std::array<authored_control, 13> dashboard_controls{};
	static constexpr size_t dashboard_required = 5;
	std::unordered_map<std::string, image> authored_images;
	// Button sounds: each painted button's sound by its target (clicksound, else its sprite's, else the nearest
	// mercator_default_clicksound above it; none for no_clicksound), played when a click lands (play_click).
	preview_catalog const* sound_catalog = nullptr;
	std::map<std::pair<unsigned, unsigned>, std::string> click_sounds;
	unsigned campaign_country = 0;
	glm::vec2 map_texels{}; // the map's size in texels, for distances (set by the window before each draw)
	bool inspect_province = false;
	preview_management_page management_page = preview_management_page::inspector;
	preview_ui_document const* menubar_layout = nullptr;
	preview_ui_document const* navigation_layout = nullptr;
	uint32_t navigation_root = 0;
	std::array<authored_control, 2> minimap_controls{}, zoom_controls{};
	// The installed minimap bar's ledger and menu buttons; they toggle the authored `ledger` / `ingame_menu`.
	std::array<authored_control, 2> menu_bar_controls{};
	static constexpr std::array<std::pair<char const*, char const*>, 2> menu_bar_windows{
		std::pair{"ledger_button", "ledger"}, std::pair{"menu_button", "ingame_menu"}};
	std::array<authored_control, 10> map_mode_controls{};
	// minimappanel.gui buttons Mercator has no screen for yet: drawn as EU4 draws them, without an action.
	static constexpr std::array<char const*, 5> inert_navigation_names{"history_button", "menubar_modifiers_button", "button_goto",
		"button_pick_shortcut", "OPENbutton"};
	std::array<authored_control, 5> inert_navigation_controls{};
public:
	// EU4's map modes (eu4.exe): the id, its button sprite (FUN_1412459c0 maps id -> GFX_mapmode_*), its name key
	// (FUN_140822580) and the Mercator mode that draws it (count: Mercator has no such map, so it shows art without action).
	struct eu4_map_mode { unsigned id; char const* sprite; char const* key; preview_map_mode mode; };
	static constexpr std::array<eu4_map_mode, 54> eu4_map_modes{{
		{0, "GFX_mapmode_terrain", "MAPMODE_TERRAIN", preview_map_mode::terrain},
		{1, "GFX_mapmode_political", "MAPMODE_POLITICAL", preview_map_mode::political},
		{2, "GFX_mapmode_religion", "MAPMODE_RELIGION", preview_map_mode::religions},
		{3, "GFX_mapmode_empire", "MAPMODE_EMPIRE", preview_map_mode::empire},
		{4, "GFX_mapmode_trade", "MAPMODE_TRADE", preview_map_mode::trade},
		{5, "GFX_mapmode_diplomatic", "MAPMODE_DIPLOMACY", preview_map_mode::relations},
		{6, "GFX_mapmode_military_access", "MAPMODE_MILITARY_ACCESS", preview_map_mode::military_access},
		{7, "GFX_mapmode_opinion", "MAPMODE_OPINION", preview_map_mode::opinion},
		{8, "GFX_mapmode_coalition", "MAPMODE_COALITION", preview_map_mode::coalition},
		{9, "GFX_mapmode_truce", "MAPMODE_TRUCE", preview_map_mode::truce},
		{10, "GFX_mapmode_region", "MAPMODE_REGION", preview_map_mode::regions},
		{11, "GFX_mapmode_culture", "MAPMODE_CULTURE", preview_map_mode::cultures},
		{12, "GFX_mapmode_rebel", "MAPMODE_UNREST", preview_map_mode::unrest},
		{14, "GFX_mapmode_colonial", "MAPMODE_COLONIAL", preview_map_mode::count},
		{15, "GFX_mapmode_tech", "MAPMODE_TECH_COST", preview_map_mode::count},
		{16, "GFX_mapmode_supplylimit", "MAPMODE_SUPPLY_LIMIT", preview_map_mode::supply_limit},
		{17, "GFX_mapmode_buildings", "MAPMODE_BUILDINGS", preview_map_mode::count},
		{18, "GFX_mapmode_players_small", "MAPMODE_PLAYERS", preview_map_mode::count},
		{19, "GFX_mapmode_acceptedculture", "MAPMODE_ACCEPTEDCULTURES", preview_map_mode::accepted_cultures},
		{20, "GFX_mapmode_weather", "MAPMODE_WEATHER", preview_map_mode::count},
		{21, "GFX_mapmode_climate", "MAPMODE_CLIMATE", preview_map_mode::climate},
		{22, "GFX_mapmode_colonial_regions", "MAPMODE_COLONIALANDTRADECOMPANYREGIONS", preview_map_mode::count},
		{23, "GFX_mapmode_trade_goods", "MAPMODE_TRADE_GOODS", preview_map_mode::goods},
		{24, "GFX_mapmode_local_autonomy", "MAPMODE_LOCAL_AUTONOMY", preview_map_mode::local_autonomy},
		{25, "GFX_mapmode_fortlevel", "MAPMODE_FORTLEVEL", preview_map_mode::fort_level},
		{26, "GFX_mapmode_simple_terrain", "MAPMODE_SIMPLE_TERRAIN", preview_map_mode::terrain_types},
		{27, "GFX_mapmode_areas", "MAPMODE_AREAS", preview_map_mode::areas},
		{28, "GFX_mapmode_victorycards", "MAPMODE_VICTORYCARDS", preview_map_mode::count},
		{29, "GFX_mapmode_institutions", "MAPMODE_INSTITUTIONS", preview_map_mode::institutions},
		{30, "GFX_mapmode_overseas", "MAPMODE_OVERSEAS", preview_map_mode::overseas},
		{31, "GFX_mapmode_government", "MAPMODE_GOVERNMENT", preview_map_mode::government},
		{32, "GFX_mapmode_rebeltypes", "MAPMODE_REBELTYPES", preview_map_mode::count},
		{33, "GFX_mapmode_dynasty", "MAPMODE_DYNASTY", preview_map_mode::dynasty},
		{34, "GFX_mapmode_loot", "MAPMODE_LOOT", preview_map_mode::count},
		{35, "GFX_mapmode_states_territories", "MAPMODE_STATES_TERRITORIES", preview_map_mode::states},
		{36, "GFX_mapmode_states_edicts", "MAPMODE_STATES_EDICTS", preview_map_mode::count},
		{52, "GFX_mapmode_federations", "MAPMODE_FEDERATIONS", preview_map_mode::count},
		{53, "GFX_mapmode_rival", "MAPMODE_RIVALS", preview_map_mode::rivals},
		{54, "GFX_mapmode_economical", "MAPMODE_ECONOMY", preview_map_mode::development},
		{55, "GFX_mapmode_manpower", "MAPMODE_MANPOWER", preview_map_mode::manpower},
		{56, "GFX_mapmode_tradevalue", "MAPMODE_TRADE_VALUE", preview_map_mode::trade_value},
		{61, "GFX_mapmode_trade_leagues", "MAPMODE_TRADE_LEAGUES", preview_map_mode::count},
		{62, "GFX_mapmode_great_powers", "MAPMODE_GREAT_POWERS", preview_map_mode::great_powers},
		{63, "GFX_mapmode_devastation", "MAPMODE_DEVASTATION", preview_map_mode::devastation},
		{64, "GFX_mapmode_patriarchs", "MAPMODE_PATRIARCHS", preview_map_mode::count},
		{67, "GFX_mapmode_super_region", "MAPMODE_SUPER_REGION", preview_map_mode::superregions},
		{69, "GFX_mapmode_revolution", "MAPMODE_REVOLUTION", preview_map_mode::count},
		{70, "GFX_mapmode_great_projects", "MAPMODE_GREAT_PROJECTS", preview_map_mode::great_projects},
		{74, "GFX_mapmode_religious_leagues", "MAPMODE_RELIGIOUS_LEAGUES", preview_map_mode::count},
		{75, "GFX_mapmode_piracy", "MAPMODE_PIRACY", preview_map_mode::count},
		{76, "GFX_mapmode_razing", "MAPMODE_RAZING", preview_map_mode::count},
		{77, "GFX_mapmode_scorched_earth", "MAPMODE_SCORCHED_EARTH", preview_map_mode::count},
		{78, "GFX_mapmode_improved_infrastructure", "MAPMODE_IMPROVED_INFRASTRUCTURE", preview_map_mode::count},
		{79, "GFX_mapmode_parliament_seats", "MAPMODE_PARLIAMENT_SEATS", preview_map_mode::count}}};
	static eu4_map_mode const* eu4_map_mode_of(unsigned id) {
		const auto found = std::ranges::find(eu4_map_modes, id, &eu4_map_mode::id);
		return found == eu4_map_modes.end() ? nullptr : &*found;
	}
	// The category lists in their order (FUN_14124a5b0 by list bit: DAT_141fd4e88 = 1, DAT_141fd50c8 = 2, DAT_141fd7a50 = 4,
	// DAT_141fd79d8 = 8); the buttons category_button_political, _geographical, _economical and _map open them.
	static constexpr std::array<unsigned, 14> political_category{1, 3, 74, 11, 19, 2, 64, 12, 31, 32, 36, 33, 69, 79};
	static constexpr std::array<unsigned, 13> geographical_category{0, 26, 27, 10, 67, 35, 30, 22, 16, 25, 70, 20, 21};
	static constexpr std::array<unsigned, 16> economical_category{4, 54, 17, 55, 24, 14, 23, 15, 29, 56, 34, 63, 75, 76, 77, 78};
	static constexpr std::array<unsigned, 11> diplomatic_category{5, 6, 7, 8, 9, 52, 61, 53, 18, 62, 28};
	static std::vector<unsigned> map_mode_category_list(unsigned bits) {
		std::vector<unsigned> out;
		if(bits & 1) out.insert(out.end(), political_category.begin(), political_category.end());
		if(bits & 8) out.insert(out.end(), diplomatic_category.begin(), diplomatic_category.end());
		if(bits & 4) out.insert(out.end(), economical_category.begin(), economical_category.end());
		if(bits & 2) out.insert(out.end(), geographical_category.begin(), geographical_category.end());
		return out;
	}
	// The ten primary slots: each holds one or more map modes, shown in turn (ADD_MAPMODE_TT: "cycle between them by left
	// clicking"). The defaults are what a fresh EU4 configuration shows (the 01_map_hud capture).
	std::array<std::vector<unsigned>, 10> slot_modes{{{5}, {1}, {4}, {33}, {2}, {8}, {3}, {11}, {29}, {23}}};
	std::array<size_t, 10> slot_shown{};
	// mapmode_list_window: 0 closed; a category's bit (1, 2, 4, 8) | 0x10 browses it ("Change Map Mode"); 0x20 lists a
	// slot's modes ("Primary Map Modes"); 0x40 adds to a slot from every category ("Add Primary Map Mode").
	unsigned mapmode_list = 0, mapmode_list_slot = 0;
	int mapmode_list_scroll = 0;
	unsigned slot_shows(size_t slot) const {
		auto const& modes = slot_modes[slot];
		return modes.empty() ? UINT_MAX : modes[slot_shown[slot] % modes.size()];
	}
	void open_mapmode_list(unsigned kind, unsigned slot = 0, bool toggle = true) {
		mapmode_list = (toggle && mapmode_list == kind && mapmode_list_slot == slot) ? 0 : kind;
		mapmode_list_slot = slot;
		mapmode_list_scroll = 0;
		mapmode_list_dirty = true;
		navigation_dirty = true;
	}
	void close_mapmode_list() { mapmode_list = 0; mapmode_list_dirty = true; navigation_dirty = true; }
private:
	std::array<authored_control, 4> category_controls{};
	RECT mapmode_list_bounds{};
	hit_regions mapmode_list_hits;
	GLuint mapmode_list_texture = 0;
	bool mapmode_list_dirty = true;
	std::unordered_map<std::string, std::wstring> const* localisation = nullptr;
	RECT navigation_bounds{}, minimap_bounds{}, clock_bounds{};
	POINT minimap_frame_extent{};
	std::vector<RECT> campaign_surfaces, campaign_opaque;
	// Repeated lists: data providers by list name, the row being painted, and where named widgets landed.
	std::function<size_t(std::string_view)> repeat_count;
	// A list row's own height in layout units (0: the row template's), for lists whose rows differ (the reform view's tiers).
	std::function<int(std::string_view, size_t)> repeat_row_height;
	std::function<unsigned(std::string_view, size_t)> repeat_id;
	std::function<std::wstring(std::string_view, size_t, std::string_view)> repeat_field;
	std::optional<size_t> painting_row;
	std::optional<unsigned> painting_row_id;
	std::string painting_repeat;
	std::deque<std::wstring> row_texts;
	std::unordered_map<std::string, uint32_t> repeat_list_widgets;
	std::unordered_map<uint32_t, RECT> painted_rects;
	unsigned pending_reveal = 0;
	std::vector<uint16_t> owned_cache;
	std::vector<unsigned> ledger_cache; // ledger: countries owning land, by starting development
	unsigned owned_cache_country = ~0u;
	size_t owned_cache_size = 0;
	uint32_t unscrolled_list = 0;
	std::wstring current_date_text;
	// Floating windows take input only where their rendered art is visible: the alpha of the last
	// campaign frame inside their content rectangles decides it.
	std::vector<RECT> campaign_floating;
	std::vector<uint8_t> campaign_alpha;
	int campaign_alpha_width = 0;
	static constexpr uint8_t floating_hit_alpha = 24;
	bool clock_dirty = true;
	bool navigation_dirty = true;
	float navigation_scale = 1.f;
	int navigation_width = 0, navigation_height = 0;
	preview_map_mode rendered_navigation_mode = preview_map_mode::count;
	preview_ui_document const* campaign_layout = nullptr;
	uint32_t campaign_root = 0, lobby_root = 0;
	// EU4's main menu (interface/frontend.gui "mainmenu"), shown before the country selection when Mercator starts.
	uint32_t main_menu_root = 0;
	bool main_menu = false;
	// Authored mode: the campaign, or the country selection when the layout provides mercator_lobby.
	bool authored() const { return campaign_country || lobby_root; }
	uint32_t active_root() const { return campaign_country ? campaign_root : in_main_menu() ? main_menu_root : lobby_root; }
	std::vector<authored_control> campaign_controls;
	std::vector<std::wstring> campaign_labels, campaign_tooltips;
	struct bitmap_font;

	static RECT native_rect(preview_ui_rect r) { return {r.left, r.top, r.right, r.bottom}; }
	// 14000 -> "14,000", as EU4 writes men.
	static std::wstring grouped(long long value) {
		auto digits = std::to_wstring(value < 0 ? -value : value);
		for(int at = int(digits.size()) - 3; at > 0; at -= 3) digits.insert(size_t(at), L",");
		return value < 0 ? L"-" + digits : digits;
	}
	static preview_ui_rect logical_rect(RECT r) { return {r.left, r.top, r.right, r.bottom}; }


	// EU4's "£name" text icon: the sprite GFX_text_<name> (interface/texticons.gfx), loaded with the interface art.
	const std::function<image const*(std::string const&)> text_icon_lookup = [this](std::string const& name) { return artwork("GFX_text_" + name); };
	image const* artwork(std::string const& name) const {
		if(name.empty()) return nullptr;
		const auto found = authored_images.find(name);
		return found == authored_images.end() ? nullptr : &found->second;
	}
	// Sprites named by data (mercator_sprite_binding) load on first use; misses are remembered.
	std::function<void(std::string const&)> load_named_sprite;
	std::unordered_set<std::string> unavailable_sprites;
	image const* named_artwork(std::string const& name) {
		if(name.empty() || unavailable_sprites.contains(name)) return nullptr;
		if(!authored_images.contains(name) && load_named_sprite) load_named_sprite(name);
		if(const auto* art = artwork(name)) return art;
		unavailable_sprites.insert(name);
		return nullptr;
	}
	std::unordered_map<unsigned, image> flag_cache;
	std::unordered_map<unsigned, std::filesystem::path> flag_cache_paths; // the flag each cached slot was loaded from (change_tag swaps them)
	image const* country_flag(preview_catalog const& catalog, unsigned id) {
		if(!id || id >= catalog.countries.size()) return nullptr;
		auto found = flag_cache.find(id);
		if(found != flag_cache.end() && flag_cache_paths[id] != catalog.countries[id].flag) { flag_cache.erase(found); found = flag_cache.end(); }
		if(found == flag_cache.end()) {
			auto const& path = catalog.countries[id].flag;
			flag_cache_paths[id] = path;
			found = flag_cache.emplace(id, path.empty() ? image{} : load_tga(catalog.asset(path))).first;
		}
		return found->second.rgba.empty() ? nullptr : &found->second;
	}
	// Expands {binding} references in authored text from a list of (ASCII name, value) pairs.
	template<class Values>
	static std::wstring expand_bindings(std::wstring_view text, Values const& values) {
		return ui::expand_bindings(text, [&](std::wstring_view key) -> std::optional<std::wstring_view> {
			const auto value = std::ranges::find_if(values, [&](auto const& member) {
				return std::ranges::equal(member.first, key, [](char a, wchar_t b) { return wchar_t(a) == b; });
			});
			if(value == values.end()) return std::nullopt;
			return value->second;
		});
	}
	static bool wrapping_style(std::string_view style) { return style == "body" || style == "paper_body"; }
	void paint_backdrop(canvas const& out, image const* art, RECT bounds, RECT clip, COLORREF base,
			float zoom, unsigned frame = 0, unsigned opacity = 255) const {
		// Authored art keeps its own alpha; the flat base only stands in when the art is missing.
		if(art && !art->rgba.empty()) out.blit(*art, bounds, opacity, &clip, frame, zoom);
		else out.fill(clip, base);
	}
	// A flag in an EU4 maskedShieldType (GFX_shield_small, _medium, _thin, _fancy): the flag is cut by the mask, centred in
	// the overlay at the mask's share of the overlay's size, and the overlay (frame and ornaments) is drawn over it.
	void paint_masked_shield(canvas const& out, image const& flag_image, RECT art, preview_ui_rect clip, std::string const& sprite) {
		const auto type = shield_types.find(sprite);
		const auto* mask = type == shield_types.end() ? nullptr : named_artwork(type->second.mask);
		const auto* overlay = type == shield_types.end() ? nullptr : named_artwork(type->second.overlay);
		const long w = art.right - art.left, h = art.bottom - art.top;
		RECT crest = art;
		if(mask && overlay && overlay->frame_width() > 0 && overlay->height > 0) {
			const long cw = w * mask->width / overlay->frame_width(), ch = h * mask->height / overlay->height;
			crest = {art.left + (w - cw) / 2, art.top + (h - ch) / 2, art.left + (w - cw) / 2 + cw, art.top + (h - ch) / 2 + ch};
		}
		const auto crest_clip = native_rect(intersect(logical_rect(crest), clip));
		out.blit(flag_image, crest, 255, &crest_clip, 0, 0.f, mask);
		if(overlay) {
			const auto art_clip = native_rect(intersect(logical_rect(art), clip));
			out.blit(*overlay, art, 255, &art_clip);
		}
	}

	// Resolves a mercator_source rectangle against the art: negative origins count from the far edge.
	static ui::layout_rect resolve_source(ui::layout_rect source, image const* art) {
		if(source.empty() || !art) return {};
		const int fw = art->frame_width(), fh = art->height;
		if(source.left < 0) { source.right += fw; source.left += fw; }
		if(source.top < 0) { source.bottom += fh; source.top += fh; }
		return ui::intersect(source, {0, 0, fw, fh});
	}
	std::map<std::pair<int, bool>, HFONT> gdi_faces;
	HFONT gdi_face(int pixels, bool heading) {
		pixels = std::clamp(pixels, 6, 160);
		auto& face = gdi_faces[{pixels, heading}];
		if(!face) face = CreateFontW(-pixels, 0, 0, 0, heading ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
			heading ? original_heading_face : original_body_face);
		return face;
	}
	void release_faces() {
		for(auto& [key, face] : gdi_faces) if(face) DeleteObject(face);
		gdi_faces.clear();
	}
	static bool tooltip_only(preview_ui_target const& target) { return target.action == preview_ui_action::tooltip; }

	template<class Text, class Present>
	void paint_widgets(canvas const& out, preview_ui_document const* document, uint32_t root,
			std::span<const authored_control> bindings, preview_layout_item host, float zoom,
			POINT offset, hit_regions& hits, Present present, Text paint_text, COLORREF ink) {
		if(!document || bindings.empty() || host.clip.empty() || zoom <= 0) return;
		const auto& widgets = document->widgets;
		const auto subtree_end = widgets[root].subtree_end;
		if(subtree_end <= root) return;
		const auto find_binding = [&](size_t index) {
			return std::ranges::find(bindings, index, &authored_control::widget);
		};
		std::vector<preview_layout_item> items;
		// EU4's if_resolution: the screen height in layout units picks each widget's block, as mercator_min_viewport does.
		const int screen_height = out.height * 96 / int(std::max(1u, layout_dpi));
		const auto sprite_of = [&](preview_widget const& node) -> std::string const& {
			const auto* variant = preview_resolution(node, screen_height);
			return variant && !variant->sprite.empty() ? variant->sprite : node.sprite;
		};
		ui::layout_subtree(std::span<const preview_widget>(widgets), root, host, zoom, items,
			[&](size_t i, preview_layout_item parent) {
				auto const& node = widgets[i];
				const auto control = find_binding(i);
				const auto style = control == bindings.end() ? authored_presentation{} : present(*control);
				const auto* variant = preview_resolution(node, screen_height);
				// A sprite named by data (mercator_sprite_binding) sizes an unsized widget as its own sprite would.
				const auto* authored = !node.sprite_binding.empty() && style.replacement ? style.replacement : artwork(sprite_of(node));
				const float unit = parent.scale > 0 ? parent.scale : zoom;
				const auto cut = resolve_source(node.source, authored);
				const int natural_w = !cut.empty() ? cut.width() : authored ? authored->frame_width() : 0;
				const int natural_h = !cut.empty() ? cut.height() : authored ? authored->height : 0;
				const int own_w = variant && variant->size ? variant->size->first : node.width;
				const int own_h = variant && variant->size ? variant->size->second : node.height;
				const int w = own_w ? own_w : natural_w ? natural_w : int(parent.bounds.width() / unit);
				int h = own_h ? own_h : natural_h ? natural_h : int(parent.bounds.height() / unit);
				const auto* wrap_font = installed_font(node.font);
				const int wrap_pixels = wrap_font ? int(std::lround(unit * node.scale * wrap_font->line_height)) : 0;
				const int wrapped = style.visible && wrapping_style(node.style) && !style.text.empty() && wrap_font ?
					wrap_font->wrapped_height(style.text, int(std::lround((w - 2 * node.padding_x) * unit * node.scale)), wrap_pixels) : -1;
				if(wrapped >= 0) {
					h = std::max(h, int(std::ceil(wrapped / (unit * node.scale))) + 2 * node.padding_y);
				} else if(style.visible && wrapping_style(node.style) && !style.text.empty()) {
					const auto pixels_per_unit = unit * node.scale;
					RECT measured{0, 0, std::max(1L, std::lround((w - 2 * node.padding_x) * pixels_per_unit)), 0};
					const auto previous_face = node.text_size > 0 ?
						SelectObject(out.dc, gdi_face(int(std::lround(node.text_size * pixels_per_unit)), node.style == "heading")) : nullptr;
					DrawTextW(out.dc, style.text.data(), int(style.text.size()), &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
					if(previous_face) SelectObject(out.dc, previous_face);
					h = std::max(h, int(std::ceil(measured.bottom / pixels_per_unit)) + 2 * node.padding_y);
				}
				const auto scrolled = document == campaign_layout && node.parent != unscrolled_list ?
					campaign_scroll.find(node.parent) : campaign_scroll.end();
				auto position = variant ? variant->position : std::nullopt;
				if(style.offset) {
					const auto base = position.value_or(std::pair{node.x, node.y});
					position = std::pair{base.first + style.offset->first, base.second + style.offset->second};
				}
				return ui::widget_metrics{w, h, scrolled == campaign_scroll.end() ? 0 : scrolled->second, style.visible, position};
			});
		// Lists repeated over data rows (mercator_repeat) paint their row template once per row, after the list's own subtree.
		std::vector<uint32_t> repeat_lists;
		for(uint32_t i = root + 1; i < subtree_end; ++i)
			if(!widgets[i].repeat.empty()) {
				repeat_lists.push_back(i);
				i = widgets[i].subtree_end - 1;
			}
		const auto in_repeat = [&](uint32_t i) {
			return std::ranges::any_of(repeat_lists, [&](uint32_t list) { return i > list && i < widgets[list].subtree_end; });
		};
		// Each list's rows are painted once its own subtree is done, before the widgets after it in the document, so later
		// windows (a dialog over the diplomacy view's action list) cover them as in EU4.
		const auto paint_repeat = [&](uint32_t list) {
			const auto& placement = items[list - root];
			const auto& list_node = widgets[list];
			if(!placement.visible || list + 1 >= list_node.subtree_end || document != campaign_layout) return;
			const auto visible = intersect(placement.bounds, placement.clip);
			if(visible.empty()) return;
			const size_t count = repeat_count ? repeat_count(list_node.repeat) : 0;
			const float unit = placement.scale > 0 ? placement.scale : zoom;
			if(list_node.repeat_across) {
				// Rows side by side at the template's width, the whole row centred in the list; no scrolling.
				repeat_list_widgets[list_node.repeat] = list;
				const int row_width = std::max(1, int(std::lround(widgets[list + 1].width * unit)));
				const int first_left = placement.bounds.left + (list_node.repeat_from_left ? 0 :
					list_node.repeat_from_right ? placement.bounds.width() - int(count) * row_width : (placement.bounds.width() - int(count) * row_width) / 2);
				for(size_t row = 0; row < count; ++row) {
					painting_repeat = list_node.repeat;
					painting_row = row;
					painting_row_id = repeat_id ? std::optional<unsigned>(repeat_id(list_node.repeat, row)) : std::nullopt;
					auto row_host = placement;
					row_host.bounds.left = first_left + int(row) * row_width;
					row_host.bounds.right = row_host.bounds.left + row_width;
					row_host.clip = visible;
					const auto previous_unscrolled = unscrolled_list;
					unscrolled_list = list;
					paint_widgets(out, document, list, bindings, row_host, unit, offset, hits, present, paint_text, ink);
					unscrolled_list = previous_unscrolled;
				}
				painting_row.reset();
				painting_row_id.reset();
				painting_repeat.clear();
				return;
			}
			const int row_height = std::max(1, int(std::lround(widgets[list + 1].height * unit)));
			// Each row's top; a row may set its own height (repeat_row_height).
			std::vector<int> row_tops(count + 1, 0);
			for(size_t row = 0; row < count; ++row) {
				const int own = repeat_row_height ? repeat_row_height(list_node.repeat, row) : 0;
				row_tops[row + 1] = row_tops[row] + (own > 0 ? std::max(1, int(std::lround(own * unit))) : row_height);
			}
			const int limit = std::max(0, row_tops[count] - visible.height());
			auto& scrolled = campaign_scroll[list];
			if(pending_reveal && repeat_id)
				for(size_t row = 0; row < count; ++row)
					if(repeat_id(list_node.repeat, row) == pending_reveal) {
						const int top = row_tops[row], height = row_tops[row + 1] - row_tops[row];
						if(top < scrolled || top + height > scrolled + visible.height())
							scrolled = top - (visible.height() - height) / 2;
						pending_reveal = 0;
						break;
					}
			scrolled = std::clamp(scrolled, 0, limit);
			campaign_scroll_regions.push_back({visible, list, limit});
			repeat_list_widgets[list_node.repeat] = list;
			size_t first = 0;
			while(first < count && row_tops[first + 1] <= scrolled) ++first;
			size_t last = first;
			while(last < count && row_tops[last] < scrolled + visible.height()) ++last;
			for(size_t row = first; row < last; ++row) {
				painting_repeat = list_node.repeat;
				painting_row = row;
				painting_row_id = repeat_id ? std::optional<unsigned>(repeat_id(list_node.repeat, row)) : std::nullopt;
				// Rows sit at their scrolled position; the row's own layout must not scroll again.
				auto row_host = placement;
				row_host.bounds.top = placement.bounds.top + row_tops[row] - scrolled;
				// Rows may hang below their own slot (EU4's mission arrows span into the next tier); the list
				// viewport still clips, and later rows paint over the overhang. Row templates size themselves.
				row_host.bounds.bottom = std::max(row_host.bounds.top + (row_tops[row + 1] - row_tops[row]), visible.bottom);
				row_host.clip = visible;
				const auto previous_unscrolled = unscrolled_list;
				unscrolled_list = list;
				paint_widgets(out, document, list, bindings, row_host, unit, offset, hits, present, paint_text, ink);
				unscrolled_list = previous_unscrolled;
			}
			painting_row.reset();
			painting_row_id.reset();
			painting_repeat.clear();
		};
		size_t next_repeat = 0;
		// Scrollbars of the campaign's lists, each once its list's subtree is painted.
		const size_t scrollbars_before = document == campaign_layout ? campaign_scroll_regions.size() : 0;
		std::vector<bool> scrollbar_done;
		const auto paint_scrollbars = [&](uint32_t upto) {
			if(document != campaign_layout) return;
			scrollbar_done.resize(campaign_scroll_regions.size() - scrollbars_before);
			for(size_t r = 0; r < scrollbar_done.size(); ++r) {
				auto const& region = campaign_scroll_regions[scrollbars_before + r];
				if(scrollbar_done[r] || widgets[region.widget].subtree_end > upto) continue;
				scrollbar_done[r] = true;
				paint_scrollbar(out, region, zoom);
			}
		};
		for(uint32_t i = root + 1; i < subtree_end; ++i) {
			while(next_repeat < repeat_lists.size() && widgets[repeat_lists[next_repeat]].subtree_end <= i) paint_repeat(repeat_lists[next_repeat++]);
			paint_scrollbars(i);
			if(in_repeat(i)) continue;
			auto const& node = widgets[i];
			const auto control = find_binding(i);
			if(control == bindings.end()) continue;
			const auto& placement = items[i - root];
			if(!placement.visible) continue;
			auto visible = intersect(placement.bounds, placement.clip);
			if(visible.empty()) continue;
			// MERCATOR_UI_RECTS: where each widget lands (name, sprite, screen rectangle), for comparing with EU4 captures.
			if(static const char* rects_path = std::getenv("MERCATOR_UI_RECTS"); rects_path) {
				static std::ofstream rects(rects_path, std::ios::app);
				rects << node.name << ' ' << node.sprite << ' ' << placement.bounds.left + offset.x << ' ' << placement.bounds.top + offset.y
					<< ' ' << placement.bounds.width() << ' ' << placement.bounds.height() << '\n';
			}
			const float unit = placement.scale > 0 ? placement.scale : zoom;
			auto style = present(*control);
			// EU4's colour codes (§X ... §!, interface/core.gfx textcolors) around a whole bound value colour its ink.
			std::optional<COLORREF> coded_ink;
			// Only when the code spans the whole value: "\u00a7Y9\u00a7! States" is left to the inline pass below.
			const auto later_code = style.text.size() >= 2 ? style.text.find(L'\u00a7', 2) : std::wstring_view::npos;
			if(style.text.size() >= 2 && style.text[0] == L'\u00a7' && (later_code == std::wstring_view::npos || later_code + 2 == style.text.size())) {
				const auto font_colors = font_text_colors.find(node.font.empty() ? std::string("vic_18") : node.font);
				if(font_colors != font_text_colors.end())
					if(const auto found = font_colors->second.find(style.text[1]); found != font_colors->second.end()) coded_ink = found->second;
				if(!coded_ink)
					if(const auto found = text_colors.find(style.text[1]); found != text_colors.end()) coded_ink = found->second;
				style.text.remove_prefix(2);
				if(style.text.ends_with(L"\u00a7!")) style.text.remove_suffix(2);
			}
			if(style.progress) {
				auto const& b = placement.bounds;
				if(node.progress_vertical) visible.top = std::max(visible.top, b.bottom - int(std::lround((b.bottom - b.top) * *style.progress)));
				else visible.right = std::min(visible.right, b.left + int(std::lround((b.right - b.left) * *style.progress)));
				if(visible.empty()) continue;
			}
			const auto* rendered = style.replacement ? style.replacement : artwork(sprite_of(node));
			const auto* backdrop = artwork(node.backdrop);
			auto target = control->target;
			// "row" passes the row's id; "row+N" the id plus N (a mission row's id is its row x 8, N its slot).
			if(painting_row_id && node.argument == "row") target.argument = *painting_row_id;
			else if(painting_row_id && node.argument.starts_with("row+")) target.argument = *painting_row_id + preview_ui_command_argument(std::string_view(node.argument).substr(4));
			if(document == campaign_layout) painted_rects[i] = native_rect(visible);
			const bool clickable = target.action != preview_ui_action::none && !tooltip_only(target);
			const bool highlighted = clickable && (hovered == target || focused == target);
			if(document == campaign_layout && node.kind == preview_widget_kind::list && node.repeat.empty()) {
				const auto scrolled = campaign_scroll.find(i);
				const int scroll_pixels = scrolled == campaign_scroll.end() ? 0 : scrolled->second;
				auto bottom = placement.bounds.bottom;
				for(uint32_t child = i + 1; child < node.subtree_end; ++child)
					if(widgets[child].parent == i && items[child - root].visible)
						bottom = std::max(bottom, items[child - root].bounds.bottom + scroll_pixels);
				campaign_scroll_regions.push_back({visible, i, bottom - placement.bounds.bottom});
			}
			const bool down = highlighted && pressed == target && tracking_press;
			const auto clipped = native_rect(visible);
			const bool tab_surface = node.style == "tab";
			const bool button_surface = node.style == "button" || tab_surface;
			const bool medallion = node.style == "medallion";
			const bool paper = node.style == "parchment";
			auto text_rect = native_rect(placement.bounds);
			if(node.fill) out.tint(clipped, COLORREF(*node.fill), node.fill_alpha);
			if(!style.pie.empty()) out.pie(native_rect(placement.bounds), clipped, style.pie, style.pie_start);
			if(paper || backdrop || node.style == "card" || node.style == "surface" || button_surface || medallion) {
				const auto base = paper ? RGB(220, 190, 143) :
					highlighted || style.selected ? RGB(72, 53, 34) : RGB(37, 31, 26);
				const unsigned frame = backdrop && backdrop->frames >= 2 && style.selected ? 1 : 0;
				paint_backdrop(out, backdrop, text_rect, clipped, base, unit, frame, down ? 160 : highlighted ? 225 : 255);
			}
			// A floating window consumes input like a surface but keeps the alpha of its art,
			// so ornaments such as ribbons and tabs can extend past a rectangular frame.
			if(document == campaign_layout && node.style == "surface") {
				campaign_surfaces.push_back(clipped);
				campaign_opaque.push_back(clipped);
			} else if(document == campaign_layout && node.style == "floating") {
				// Consumes input only where visible children are, so hidden optional panes
				// (mercator_when, mercator_min_viewport) leave the map beneath them reachable.
				preview_ui_rect content{};
				for(uint32_t child = i + 1; child < node.subtree_end; ++child) {
					auto const& item = items[child - root];
					if(!item.visible) continue;
					// Descendants may extend past the declared window size (EU4's taller page backgrounds), so only the window's clip bounds them.
					const auto part = intersect(item.bounds, placement.clip);
					if(part.empty()) continue;
					content = content.empty() ? part : preview_ui_rect{std::min(content.left, part.left), std::min(content.top, part.top),
						std::max(content.right, part.right), std::max(content.bottom, part.bottom)};
				}
				if(!content.empty()) {
					campaign_surfaces.push_back(native_rect(content));
					campaign_floating.push_back(campaign_surfaces.back());
				}
			}
			if(rendered && !rendered->rgba.empty()) {
				const unsigned opacity = unsigned(std::lround(node.alpha * float(!style.enabled ? 255u : down ? 165u : highlighted || style.selected ? 255u : clickable ? 226u : 255u)));
				out.greyscale = !style.enabled;
				out.art_tint = style.tint;
				const struct reset_greyscale { canvas const& c; ~reset_greyscale() { c.greyscale = false; c.art_tint.reset(); } } greyscale_guard{out};
				const unsigned hover_frame = clickable && rendered->frames >= 2 && (highlighted || style.selected) ? 1u : 0u;
				const unsigned frame = style.frame.value_or(rendered->frames >= 2 && node.frame <= 1 ? hover_frame : unsigned(node.frame - 1));
				auto art = native_rect(placement.bounds);
				if(medallion) {
					const long badge = std::min(art.right - art.left, std::lround(20.f * unit));
					const long top = art.top + std::lround(3.f * unit);
					const long left = (art.left + art.right - badge) / 2;
					art = {left, top, left + badge, top + badge};
					text_rect.top = std::min(text_rect.bottom, art.bottom);
				} else if(tab_surface) {
					const long padding = std::max(2L, std::lround(3.f * unit));
					art.left += padding;
					art.top += padding;
					art.bottom -= padding;
					const long width = (art.bottom - art.top) * rendered->frame_width() / std::max(1, rendered->height);
					art.right = std::min(art.right, art.left + width);
					text_rect.left = std::min(text_rect.right, art.right + padding);
				}
				const auto art_clip = native_rect(intersect(logical_rect(art), visible));
				const auto cut = resolve_source(node.source, rendered);
				const auto* region = cut.empty() ? nullptr : &cut;
				if(node.style == "masked_shield") paint_masked_shield(out, *rendered, art, visible, node.shield);
				else if(node.style == "contain") out.contain(*rendered, art, opacity, frame);
				else if(node.style == "cover" && !IsRectEmpty(&art)) {
					const auto w = art.right - art.left, h = art.bottom - art.top;
					const auto sw = std::max(w, long(MulDiv(h, rendered->frame_width(), rendered->height)));
					const auto sh = std::max(h, long(MulDiv(w, rendered->height, rendered->frame_width())));
					art.left -= (sw - w) / 2;
					art.top -= (sh - h) / 2;
					art.right = art.left + sw;
					art.bottom = art.top + sh;
					out.blit(*rendered, art, 255, &art_clip, frame);
				} else out.blit(*rendered, art, opacity, &art_clip, frame, unit, nullptr, region);
			}
			if(!style.text.empty()) {
				const bool centered = node.alignment == ui::alignment::centered;
				const UINT align_text = centered ? DT_CENTER : node.alignment == ui::alignment::right ? DT_RIGHT : DT_LEFT;
				const auto* font = installed_font(node.font);
				const bool wrap = wrapping_style(node.style);
				const auto color = coded_ink ? *coded_ink : node.color ? COLORREF(*node.color) :
					node.style == "paper_body" || node.style == "paper_ink" ? RGB(64, 38, 25) :
					node.style == "paper_caption" ? RGB(100, 63, 34) :
					node.style == "accent" || node.style == "heading" ? RGB(237, 207, 146) :
					// EU4 greys a disabled button's sprite but keeps its text colour (strengthen_government at the start).
					!style.enabled && !(node.type == "guiButtonType" && !node.sprite.empty()) ? RGB(150, 140, 120) :
					// A widget naming an EU4 font draws in that font's colour, as EU4 does (vic_18 and vic_22 white).
					[&] { if(node.font.empty()) return ink; const auto f = font_base_colors.find(node.font); return f != font_base_colors.end() ? f->second : ink; }();
				const long pad_x = std::lround(node.padding_x * unit), pad_y = std::lround(node.padding_y * unit);
				text_rect.left = std::min(text_rect.right, text_rect.left + pad_x);
				text_rect.right = std::max(text_rect.left, text_rect.right - pad_x);
				text_rect.top = std::min(text_rect.bottom, text_rect.top + pad_y);
				text_rect.bottom = std::max(text_rect.top, text_rect.bottom - pad_y);
				const int glyph_pixels = font ? int(std::lround(unit * node.scale * font->line_height)) : 0;
				// A button's label sits at half the button less half the text, each halved down on its own: "Manage" (44) and
				// "Boost" (32) in the 105 px standard_button_105 start 30 and 36 px in (05_country_tab_9), "Latin Medieval
				// Infantry" (133) in the 220 px military_view_change_unit 44 (05_country_tab_11). Down the button the leftover
				// half pixel goes below: vic_18 (18) in the 21 px sort_button_128 / sort_136 sits 2 px down (05_country_tab_12,
				// _tab_4), in the 20 px culture_name_sort 1.
				auto text_alignment = node.alignment;
				if(node.type == "guiButtonType" && !node.sprite.empty() && !node.valign_top && font && glyph_pixels > 0 &&
						node.alignment == ui::alignment::centered && !wrap) {
					if((text_rect.bottom - text_rect.top - glyph_pixels) % 2 != 0) ++text_rect.top;
					const int measured = font->measure(style.text.find(L'\u00a7') == std::wstring::npos ? std::wstring_view(style.text) : std::wstring_view{});
					const int text_width = measured > 0 ? MulDiv(measured, glyph_pixels, font->line_height) : 0;
					const int box_width = int(text_rect.right - text_rect.left);
					if(text_width > 0 && text_width <= box_width) {
						text_rect.left += box_width / 2 - text_width / 2;
						text_alignment = ui::alignment::left;
					}
				}
				auto text_clip = native_rect(intersect(logical_rect(text_rect), visible));
				// Colour codes inside the text (EU4's "Age: §Y41§!") colour their part; the font's own textcolors come first.
				const std::function<std::optional<COLORREF>(wchar_t)> inline_codes = [&](wchar_t code) -> std::optional<COLORREF> {
					const auto font_colors = font_text_colors.find(node.font.empty() ? std::string("vic_18") : node.font);
					if(font_colors != font_text_colors.end())
						if(const auto found = font_colors->second.find(code); found != font_colors->second.end()) return found->second;
					if(const auto found = text_colors.find(code); found != text_colors.end()) return found->second;
					return std::nullopt;
				};
				const std::wstring_view coded_view = style.text;
				const bool inline_coded = coded_view.find(L'\u00a7') != coded_view.npos;
				std::wstring plain_text; // the text without its codes, for measuring and the system-font fallback
				if(inline_coded) {
					for(size_t k = 0; k < coded_view.size(); ++k) {
						if(coded_view[k] == L'\u00a7') { ++k; continue; }
						plain_text += coded_view[k];
					}
					style.text = plain_text;
				}
				// Top-aligned text (mercator_valign = "top"): the box shrinks to the text's height, so centring lands at the top.
				if(node.valign_top && font && glyph_pixels > 0) {
					const int needed = wrap ? font->wrapped_height(style.text, int(text_rect.right - text_rect.left), glyph_pixels) : glyph_pixels;
					if(needed > 0) {
						// A box shorter than the line (the subject row's name: maxHeight 15, vic_18 18 high) still draws from
						// its top, as EU4 does; only the clip cuts it.
						text_rect.bottom = LONG(text_rect.top + needed);
						text_clip = native_rect(intersect(logical_rect(text_rect), visible));
					}
				}
				const bool drawn = font && (wrap ?
					font->draw_lines(out, inline_coded ? coded_view : style.text, text_clip, glyph_pixels, node.alignment, color, node.shadow,
						inline_coded ? &inline_codes : nullptr) :
					font->draw(out, inline_coded ? coded_view : style.text, text_clip, glyph_pixels, text_alignment, color, node.shadow,
						inline_coded ? &inline_codes : nullptr));
				if(!drawn) font_audit_note("fallback", node.name, style.text);
				else if(wrap && glyph_pixels > 0) {
					if(font->wrapped_height(style.text, int(text_rect.right - text_rect.left), glyph_pixels) > text_rect.bottom - text_rect.top)
						font_audit_note("overflow", node.name, style.text);
				} else if(!wrap && glyph_pixels > 0)
					if(const int width = font->measure(style.text);
							width >= 0 && MulDiv(width, glyph_pixels, font->line_height) > text_rect.right - text_rect.left)
						font_audit_note("truncated", node.name, style.text);
				if(!drawn) {
					const int saved = SaveDC(out.dc);
					// Authored text sizes follow the widget's own scale; others keep the surface face.
					const bool sized = node.text_size > 0;
					if(sized) SelectObject(out.dc, gdi_face(int(std::lround(node.text_size * unit * node.scale)), node.style == "heading"));
					if(saved) IntersectClipRect(out.dc, clipped.left, clipped.top, clipped.right, clipped.bottom);
					const UINT format = wrap ? DT_WORDBREAK : align_text | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
					const auto area = saved ? text_rect : text_clip;
					if(node.shadow) {
						auto shade = area;
						const long step = std::max(1L, std::lround(unit));
						OffsetRect(&shade, step, step);
						paint_text(style.text, shade, RGB(10, 9, 8), format, !sized && node.style == "heading");
					}
					paint_text(style.text, area, color, format, !sized && node.style == "heading");
					if(saved) RestoreDC(out.dc, saved);
				}
			}
			if(target.action != preview_ui_action::none && (style.enabled || tooltip_only(target)) &&
					(rendered || backdrop || button_surface || !style.text.empty() || node.kind == preview_widget_kind::button)) {
				RECT hit = clipped;
				OffsetRect(&hit, offset.x, offset.y);
				hits.push_back({logical_rect(hit), target});
				if(node.kind == preview_widget_kind::button && sound_catalog) {
					std::string sound;
					if(!node.no_clicksound) {
						sound = node.clicksound;
						if(sound.empty())
							if(const auto art = sound_catalog->interface_sprites.find(sprite_of(node)); art != sound_catalog->interface_sprites.end()) sound = art->second.clicksound;
						// The nearest default up to the document's top (a list row or panel paints only a subtree of it).
						for(uint32_t up = uint32_t(i), depth = 0; sound.empty() && up < widgets.size() && depth < 64; up = widgets[up].parent, ++depth) {
							sound = widgets[up].default_clicksound;
							if(!up) break;
						}
					}
					click_sounds.insert_or_assign(std::pair{unsigned(target.action), target.argument}, std::move(sound));
				}
			}
		}
		while(next_repeat < repeat_lists.size()) paint_repeat(repeat_lists[next_repeat++]);
		paint_scrollbars(UINT32_MAX);
	}

	// A campaign list's scrollbar, painted when its list's subtree is done (paint_widgets), so later windows cover it.
	void paint_scrollbar(canvas const& out, scroll_region const& region, float zoom) {
		if(!region.limit && !campaign_layout->widgets[region.widget].slider_always) return;
		const auto current = campaign_scroll.find(region.widget);
		const int offset = current == campaign_scroll.end() || !region.limit ? 0 : std::clamp(current->second, 0, region.limit);
		// A list naming EU4's standardlistbox_slider (interface/core.gui; scrollbartype): GFX_scroll_up at the list's top, GFX_scroll_down at its
		// bottom, GFX_scroll_track between them and the GFX_scroll_drager knob, 16 px wide. Placed as measured on
		// EU4's day-zero captures (the diplomacy opinion list and the trade node list): 10 px right of a listboxType; a
		// smoothListboxType's (the mission tree) starts at its right edge. Other lists keep a thin bar inside their right edge.
		const auto* up = named_artwork("GFX_scroll_up");
		const auto* down = named_artwork("GFX_scroll_down");
		const auto* track = named_artwork("GFX_scroll_track");
		const auto* knob = named_artwork("GFX_scroll_drager");
		if(up && down && track && knob && campaign_layout->widgets[region.widget].scrollbar == "standardlistbox_slider") {
			auto const& list_widget = campaign_layout->widgets[region.widget];
			const int w = scale(16), left = region.bounds.right + (list_widget.smooth_list || list_widget.slider_on_edge ? 0 : scale(10));
			const RECT top_arrow{left, region.bounds.top, left + w, region.bounds.top + w};
			const RECT bottom_arrow{left, region.bounds.bottom - w, left + w, region.bounds.bottom};
			const RECT rail{left + scale(2), top_arrow.bottom, left + scale(14), bottom_arrow.top};
			if(rail.bottom - rail.top >= w) {
				out.blit(*track, rail, 255, &rail, 0, zoom); // corneredTileSpriteType: its 4 px borders keep their size
				const int travel = rail.bottom - rail.top - w;
				const int y = rail.top + (region.limit ? int((long long)travel * offset / region.limit) : 0);
				const RECT grip{left, y, left + w, y + w};
				out.blit(*knob, grip, 255, &grip);
			}
			out.blit(*up, top_arrow, 255, &top_arrow);
			out.blit(*down, bottom_arrow, 255, &bottom_arrow);
			return;
		}
		if(!region.limit) return;
		const int span = region.bounds.height(), grip = std::clamp(span * span / (span + region.limit), std::min(span, scale(10)), span);
		const int x = region.bounds.right - scale(3);
		const int top = region.bounds.top + (span - grip) * offset / region.limit;
		out.fill({x, region.bounds.top, region.bounds.right, region.bounds.bottom}, RGB(101, 74, 49));
		out.fill({x, top, region.bounds.right, top + grip}, RGB(194, 148, 82));
	}
	void paint_clock(std::wstring_view date, bool running, unsigned speed) {
		const auto bounds = logical_rect(clock_bounds);
		// In the campaign the installed clock frame keeps its alpha over the map; elsewhere it sits on a panel.
		clock_transparent = authored() && has_authored_clock();
		canvas out(bounds.width(), bounds.height(), clock_transparent);
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate campaign clock surface");
		const RECT surface{0, 0, out.width, out.height};
		if(!clock_transparent)
			paint_backdrop(out, artwork("GFX_status_message_window_bg"), surface, surface, RGB(37, 31, 26), float(layout_dpi) / 96.f);
		const auto font = CreateFontW(-scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, original_body_face);
		const auto previous = font ? SelectObject(out.dc, font) : nullptr;
		SetBkMode(out.dc, TRANSPARENT);
		const auto text = [&](std::wstring_view value, RECT rect, COLORREF ink, UINT format, bool = false) {
			if(!(format & DT_WORDBREAK) && draw_installed_line(out, value, rect, ink, format, false)) return;
			font_audit_note("fallback", "clock", value);
			SetTextColor(out.dc, ink);
			DrawTextW(out.dc, value.data(), int(value.size()), &rect, format | DT_NOPREFIX);
		};
		const auto date_height = std::max(1, out.height - scale(23));
		clock_hits.clear();
		const auto ink = RGB(247, 230, 193), muted = RGB(225, 193, 125);
		const auto maximum_speed = preview_clock::max_speed;
		const POINT offset{clock_bounds.left, clock_bounds.top};
		if(has_authored_clock()) {
			const preview_ui_rect viewport{0, 0, out.width, out.height};
			const auto zoom = std::min(float(layout_dpi) / 96.f, float(out.width) / 254.f);
			const auto present = [&](authored_control const& control) {
				const auto action = control.target.action;
				if(control.widget == dashboard_controls.back().widget) {
					authored_presentation indicator;
					indicator.visible = has_native_speed_indicator();
					indicator.selected = true;
					// The installed atlas groups running frames first, then paused frames.
					indicator.frame = speed - 1 + (running ? 0 : maximum_speed);
					return indicator;
				}
				// text_score / text_score_rank (FUN_1414321d0): the score (age scores, +0xbe8, and the score total) in whole
				// thousandths and the rank among countries with a higher score. Score is not simulated: shown as "-".
				auto const& name = dashboard_layout->widgets[control.widget].name;
				const std::wstring_view widget_text = name == "text_score" || name == "text_score_rank" ? std::wstring_view{L"-"} : date;
				// button_achievements is enabled only where achievements can be earned (FUN_141435160: Steam running, else
				// ACHIEVEMENTS_NO_STEAM, then the game's own conditions, ACHIEVEMENTS_DISABLED_BECAUSE); the preview has no
				// Steam session or achievements, so it shows disabled, as EU4 started without Steam does.
				return authored_presentation{
					dashboard_layout->widgets[control.widget].kind == preview_widget_kind::text ? widget_text : std::wstring_view{},
					nullptr, action == preview_ui_action::slower ? speed > 1 : action == preview_ui_action::faster ? speed < maximum_speed :
						name != "button_achievements",
					action == preview_ui_action::calendar && !running};
			};
			paint_widgets(out, dashboard_layout, dashboard_root, dashboard_controls, {viewport, viewport},
				zoom, offset, clock_hits, present, text, ink);
		} else {
			const int side = std::min(scale(38), out.width / 4);
			const auto control = [&](preview_ui_action action, RECT rect, std::wstring_view label, bool enabled) {
				const preview_ui_target target{action};
				out.fill(rect, enabled && (hovered == target || focused == target) ? RGB(53, 69, 76) : RGB(33, 48, 57));
				if(action != preview_ui_action::calendar || !installed_date_font ||
						!date_font.draw(out, label, rect, scale(18), ui::alignment::centered))
					text(label, rect, enabled ? ink : muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
				OffsetRect(&rect, offset.x, offset.y);
				if(enabled && !IsRectEmpty(&rect)) clock_hits.push_back({logical_rect(rect), target});
			};
			const RECT date_rect{side, 0, out.width - side, date_height};
			control(preview_ui_action::calendar, date_rect, date, true);
			control(preview_ui_action::slower, {0, 0, side, date_height}, L"−", speed > 1);
			control(preview_ui_action::faster, {out.width - side, 0, out.width, date_height}, L"+", speed < maximum_speed);
		}
		const auto status = (running ? L"Running" : L"Paused") + std::wstring(L" · Speed ") + std::to_wstring(speed) +
			(speed == maximum_speed ? L" (max)" : L"");
		// The installed frame's second row holds EU4's score and rank (drawn above); the speed shows in speed_indicator.
		if(!clock_transparent) {
			text(status, {scale(14), date_height, out.width - scale(12), out.height - scale(9)}, muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
		}
		if(previous) SelectObject(out.dc, previous);
		if(font) DeleteObject(font);
		GdiFlush();
		glBindTexture(GL_TEXTURE_2D, clock_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, out.width, out.height, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
		clock_dirty = false;
	}

	static image load_tga(std::filesystem::path const& path) {
		std::error_code error;
		const auto n = std::filesystem::file_size(path, error);
		if(error || n < 18 || n > 4 * 1024 * 1024) return {};
		std::vector<unsigned char> bytes(static_cast<size_t>(n));
		std::ifstream input(path, std::ios::binary);
		if(!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return {};
		image result;
		int channels = 0;
		if(!stbi_info_from_memory(bytes.data(), int(n), &result.width, &result.height, &channels) ||
				result.width <= 0 || result.height <= 0 || uint64_t(result.width) * result.height > 1024 * 1024) return {};
		std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
			stbi_load_from_memory(bytes.data(), int(n), &result.width, &result.height, &channels, 4), stbi_image_free);
		if(pixels) result.rgba.assign(pixels.get(), pixels.get() + size_t(result.width) * result.height * 4);
		return result;
	}

	template<class Dds>
	static image load_image(preview_sprite const& requested, Dds load_dds) {
		// EU4 loads a missing .tga from the .dds of the same name: eu3dialog.gfx's standarddialogshield names
		// gfx/interface/shield_frame.tga, which the game ships only as shield_frame.dds.
		preview_sprite sprite = requested;
		if(std::error_code ec; sprite.path.extension() == L".tga" && !std::filesystem::exists(sprite.path, ec)) sprite.path.replace_extension(L".dds");
		if(sprite.path.extension() == L".tga") {
			auto bitmap = load_tga(sprite.path);
			// Frames are width / noOfFrames wide; like EU4, spare columns past the last frame are ignored.
			if(!sprite.frames || bitmap.width < int(sprite.frames)) return {};
			bitmap.frames = sprite.frames;
			bitmap.border_x = sprite.border_x;
			bitmap.border_y = sprite.border_y;
			return bitmap;
		}
		if(sprite.path.extension() != L".dds" || !sprite.frames) return {};
		uint32_t width = 0, height = 0;
		// The DDS reader packs RGB rows tightly, including odd-width landscape art.
		GLint unpack_alignment = 0;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack_alignment);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		const auto handle = load_dds(sprite.path, width, height);
		glPixelStorei(GL_UNPACK_ALIGNMENT, unpack_alignment);
		image result;
		if(handle && width && height && width >= sprite.frames && uint64_t(width) * height <= 1024 * 1024) {
			glBindTexture(GL_TEXTURE_2D, handle);
			result = {int(width), int(height), std::vector<unsigned char>(size_t(width) * height * 4), sprite.frames,
				sprite.border_x, sprite.border_y};
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.rgba.data());
		}
		glDeleteTextures(1, &handle);
		return result;
	}



	template<class Dds>
	image font_coin(preview_catalog const& catalog, Dds load_dds) {
		const auto at = catalog.interface_sprites.find("GFX_icon_font_gold");
		return at == catalog.interface_sprites.end() ? image{} : load_image(at->second, load_dds);
	}
	template<class Dds>
	void load_authored_image(preview_catalog const& catalog, std::string const& name, Dds load_dds) {
		if(name.empty() || authored_images.contains(name)) return;
		const auto at = catalog.interface_sprites.find(name);
		if(at == catalog.interface_sprites.end()) return;
		auto bitmap = load_image(at->second, load_dds);
		if(!bitmap.rgba.empty()) authored_images.emplace(name, std::move(bitmap));
	}

	template<class Dds>
	void load_widget_images(preview_catalog const& catalog, preview_ui_document const& document,
			std::span<const authored_control> bindings, Dds load_dds) {
		for(auto const& control : bindings) {
			if(!control.widget) continue;
			auto const& widget = document.widgets[control.widget];
			load_authored_image(catalog, widget.sprite, load_dds);
			load_authored_image(catalog, widget.backdrop, load_dds);
			for(auto const& variant : widget.resolutions) load_authored_image(catalog, variant.sprite, load_dds);
		}
	}

	template<class Dds>
	void initialize_navigation(preview_catalog const& catalog, Dds load_dds) {
		if(auto file = catalog.interface_layouts.find("menubar"); file != catalog.interface_layouts.end()) {
			menubar_layout = &file->second;
			minimap_controls = {{{menubar_layout->find(0, "minimap_bg"), preview_ui_action::none},
				{menubar_layout->find(0, "minimap_pic"), preview_ui_action::minimap}}};
			load_widget_images(catalog, *menubar_layout, minimap_controls, load_dds);
			if(const auto frame = minimap_controls.front().widget) {
				if(const auto* art = artwork(menubar_layout->widgets[frame].sprite)) {
					// Measure the frame without the fully transparent DDS margins.
					const int frame_width = art->frame_width();
					for(int y = 0; y < art->height; ++y) {
						for(int x = 0; x < frame_width; ++x) {
							if(!art->rgba[4 * (size_t(y) * art->width + x) + 3]) continue;
							minimap_frame_extent.x = std::max(minimap_frame_extent.x, long(x + 1));
							minimap_frame_extent.y = std::max(minimap_frame_extent.y, long(y + 1));
						}
					}
				}
			}
		}
		const auto nav = catalog.interface_layouts.find("minimappanel");
		if(nav == catalog.interface_layouts.end()) return;
		navigation_layout = &nav->second;
		navigation_root = navigation_layout->find(0, "minimap_panel");
		if(!navigation_root) return;
		zoom_controls = {{{navigation_layout->find(navigation_root, "zoom_in"), preview_ui_action::zoom_in},
			{navigation_layout->find(navigation_root, "zoom_out"), preview_ui_action::zoom_out}}};
		load_widget_images(catalog, *navigation_layout, zoom_controls, load_dds);
		for(size_t i = 0; i < menu_bar_windows.size(); ++i)
			menu_bar_controls[i] = {navigation_layout->find(navigation_root, menu_bar_windows[i].first), preview_ui_action::none};
		load_widget_images(catalog, *navigation_layout, menu_bar_controls, load_dds);
		for(size_t i = 0; i < inert_navigation_names.size(); ++i)
			inert_navigation_controls[i] = {navigation_layout->find(navigation_root, inert_navigation_names[i]), preview_ui_action::none};
		load_widget_images(catalog, *navigation_layout, inert_navigation_controls, load_dds);
		// The ten custom map mode slots (custom_mapmode_1..10) show their current mode's GFX_mapmode_<mode> (two frames, the
		// second for the active mode); the four category buttons open their list in mapmode_list_window.
		localisation = &catalog.event_texts;
		for(size_t i = 0; i < map_mode_controls.size(); ++i)
			map_mode_controls[i] = {navigation_layout->find(navigation_root, "custom_mapmode_" + std::to_string(i + 1)),
				preview_ui_action::map_mode_slot, unsigned(i)};
		for(auto const& m : eu4_map_modes) load_authored_image(catalog, m.sprite, load_dds);
		constexpr std::array<std::pair<char const*, unsigned>, 4> categories{std::pair{"category_button_political", 1u},
			std::pair{"category_button_geographical", 2u}, std::pair{"category_button_economical", 4u}, std::pair{"category_button_map", 8u}};
		for(size_t i = 0; i < categories.size(); ++i)
			category_controls[i] = {navigation_layout->find(navigation_root, categories[i].first), preview_ui_action::map_mode_category,
				categories[i].second | 0x10u};
		load_widget_images(catalog, *navigation_layout, category_controls, load_dds);
		for(auto const* name : {"GFX_subject_actions_bg", "GFX_mapmode_notselected", "GFX_building_destroy", "GFX_closebutton2"})
			load_authored_image(catalog, name, load_dds);
		load_widget_images(catalog, *navigation_layout, map_mode_controls, load_dds);
	}

	void paint_navigation(preview_map_mode mode, bool terrain_available) {
		const auto w = navigation_width, h = navigation_height;
		canvas out(w, h, true);
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate navigation surface");
		navigation_hits.clear();
		minimap_bounds = {};
		const preview_ui_rect clip{0, 0, w, h};
		// minimappanel.gui and menubar.gui anchor LOWER_RIGHT at the screen corner; the frame's art runs past the edge there
		// as in EU4 (01_map_hud: the panel's buttons sit at their gui offsets from the corner).
		const int right = w, bottom = h;
		const POINT screen_origin{navigation_bounds.left, navigation_bounds.top};
		const preview_ui_rect origin{right, bottom, right, bottom};
		const auto use = [&](auto definition, uint32_t root, std::span<const authored_control> bindings, auto presentation) {
			const auto ignore_text = [](std::wstring_view, RECT, COLORREF, UINT, bool) {};
			paint_widgets(out, definition, root, bindings, {origin, clip}, navigation_scale,
				screen_origin, navigation_hits, presentation, ignore_text, RGB(235, 231, 217));
		};
		const auto standard = [](authored_control const&) { return authored_presentation{}; };
		use(menubar_layout, 0, minimap_controls, standard);
		if(navigation_root) {
			use(navigation_layout, navigation_root, zoom_controls, standard);
			// Bar buttons only where the authored layout has the window they open.
			std::vector<authored_control> bar;
			for(size_t i = 0; i < menu_bar_windows.size(); ++i)
				if(const auto window = campaign_layout && campaign_root ? campaign_layout->find(campaign_root, menu_bar_windows[i].second) : 0;
						window && menu_bar_controls[i].widget)
					bar.emplace_back(menu_bar_controls[i].widget, preview_ui_action::toggle, window);
			if(!bar.empty()) use(navigation_layout, navigation_root, std::span<const authored_control>(bar), standard);
			use(navigation_layout, navigation_root, inert_navigation_controls, standard);
			use(navigation_layout, navigation_root, category_controls, [&](authored_control const& control) {
				return authored_presentation{{}, nullptr, true, mapmode_list == control.target.argument};
			});
			use(navigation_layout, navigation_root, map_mode_controls, [&](authored_control const& control) {
				const auto slot = size_t(&control - map_mode_controls.data());
				const auto* shown = eu4_map_mode_of(slot_shows(slot));
				const auto* art = shown ? artwork(shown->sprite) : nullptr;
				const auto desired = shown ? shown->mode : preview_map_mode::count;
				const bool drawn = desired != preview_map_mode::count && (desired != preview_map_mode::terrain || terrain_available);
				// An empty slot shows GFX_mapmode_notselected ("Free slot for a primary mapmode"), still clickable.
				return authored_presentation{{}, art ? art : artwork("GFX_mapmode_notselected"), art ? drawn : true, drawn && mode == desired};
			});
		}
		for(auto const& hit : navigation_hits)
			if(hit.token.action == preview_ui_action::minimap) minimap_bounds = native_rect(hit.area);
		GdiFlush();
		glBindTexture(GL_TEXTURE_2D, navigation_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
		rendered_navigation_mode = mode;
		navigation_dirty = false;
	}

	// mapmode_list_window (minimappanel.gui): 282 x 242 at (-290, -515) from the screen's lower right, GFX_subject_actions_bg,
	// a vic_22 title at (26, 10), the list at (8, 36) with rows of 38 spaced 2.5 (mapmode_item: the mode's button at
	// (10, 4), the remove button GFX_building_destroy at (4, 0) in a slot's list, the name at (55, 7); add_mapmode_item:
	// GFX_mapmode_notselected at (10, 3) and ADD_MAPMODE at (55, 6)), and GFX_closebutton2 at (-10, -10).
	std::vector<unsigned> mapmode_list_rows() const {
		if(mapmode_list & 0x20) return mapmode_list_slot < slot_modes.size() ? slot_modes[mapmode_list_slot] : std::vector<unsigned>{};
		if(mapmode_list & 0x40) return map_mode_category_list(1 | 2 | 4 | 8);
		return map_mode_category_list(mapmode_list & 0xf);
	}
	std::wstring localised_text(std::string const& key) const {
		if(localisation)
			if(const auto found = localisation->find(key); found != localisation->end() && !found->second.empty()) return found->second;
		return simple_fs::utf8_to_native(key);
	}
	void paint_mapmode_list(preview_map_mode mode) {
		mapmode_list_hits.clear();
		mapmode_list_bounds = {};
		mapmode_list_dirty = false;
		if(!mapmode_list || !campaign_country || navigation_scale < .5f) return;
		const float sc = navigation_scale;
		const auto u = [sc](float v) { return int(std::lround(v * sc)); };
		const int pad = u(10), w = u(282), h = u(242);
		const RECT window{pad, pad, pad + w, pad + h};
		mapmode_list_bounds = {navigation_bounds.right + u(-290) - pad, std::max(0L, long(navigation_bounds.bottom + u(-515) - pad)), 0, 0};
		mapmode_list_bounds.right = mapmode_list_bounds.left + w + pad;
		mapmode_list_bounds.bottom = mapmode_list_bounds.top + h + pad;
		canvas out(w + pad, h + pad, true);
		if(!out.pixels) return;
		const auto add_hit = [&](RECT local, preview_ui_target target) {
			OffsetRect(&local, mapmode_list_bounds.left, mapmode_list_bounds.top);
			mapmode_list_hits.push_back({logical_rect(local), target, true});
		};
		if(const auto* bg = artwork("GFX_subject_actions_bg")) out.blit(*bg, window, 255, nullptr, 0, sc);
		else out.fill(window, RGB(32, 26, 20));
		const auto* font = installed_font("vic_22");
		const auto write = [&](std::wstring const& text, RECT rect) {
			if(font && font->draw(out, text, rect, scale(font->line_height), ui::alignment::left, RGB(255, 255, 255))) return;
			SetBkMode(out.dc, TRANSPARENT);
			SetTextColor(out.dc, RGB(255, 255, 255));
			DrawTextW(out.dc, text.data(), int(text.size()), &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
		};
		// FUN_14124a5b0's titles: a category browsed, a slot's own list, or a mode to add (SELECT_ when the slot is empty).
		const char* title = mapmode_list & 0x20 ? "PRIMARY_MAPMODES" : mapmode_list & 0x40
			? (mapmode_list_slot < slot_modes.size() && slot_modes[mapmode_list_slot].empty() ? "SELECT_PRIMARY_MAPMODE" : "ADD_PRIMARY_MAPMODE")
			: "CHANGE_MAPMODE";
		write(localised_text(title), {pad + u(26), pad + u(10), pad + u(226), pad + u(42)});
		const auto modes = mapmode_list_rows();
		const bool slot_list = mapmode_list & 0x20;
		const size_t total = modes.size() + (slot_list ? 1 : 0);
		const RECT list_clip{pad + u(8), pad + u(36), pad + u(268), pad + h - u(6)};
		const float pitch = 38.f + 2.5f;
		const int visible = std::max(1, int(float(list_clip.bottom - list_clip.top) / (pitch * sc)));
		mapmode_list_scroll = std::clamp(mapmode_list_scroll, 0, std::max(0, int(total) - visible));
		for(size_t row = size_t(mapmode_list_scroll); row < total && int(row) < mapmode_list_scroll + visible; ++row) {
			const int top = list_clip.top + u(pitch * float(row - size_t(mapmode_list_scroll)));
			const int left = list_clip.left;
			if(row == modes.size()) { // add_mapmode_item
				const RECT button{left + u(10), top + u(3), left + u(44), top + u(37)};
				if(const auto* art = artwork("GFX_mapmode_notselected")) out.contain(*art, button, 255);
				write(localised_text("ADD_MAPMODE"), {left + u(55), top + u(6), left + u(255), top + u(38)});
				add_hit({left, top, list_clip.right, top + u(38)}, {preview_ui_action::map_mode_add, mapmode_list_slot});
				continue;
			}
			const auto* m = eu4_map_mode_of(modes[row]);
			if(!m) continue;
			const bool drawn = m->mode != preview_map_mode::count;
			const RECT button{left + u(10), top + u(4), left + u(44), top + u(38)};
			if(const auto* art = artwork(m->sprite)) out.contain(*art, button, drawn ? 255 : 150, drawn && m->mode == mode ? 1 : 0);
			write(localised_text(m->key), {left + u(55), top + u(7), left + u(255), top + u(39)});
			add_hit({left + u(10), top, list_clip.right, top + u(38)}, {preview_ui_action::map_mode_pick, m->id});
			if(slot_list) {
				const RECT remove{left + u(4), top, left + u(4) + u(20), top + u(20)};
				if(const auto* art = artwork("GFX_building_destroy")) out.contain(*art, remove, 255);
				add_hit(remove, {preview_ui_action::map_mode_remove, unsigned(row)});
			}
		}
		// The close button's own hit area comes last so it wins where it overlaps the window.
		const RECT close{0, 0, u(28), u(28)};
		if(const auto* art = artwork("GFX_closebutton2")) out.contain(*art, close, 255);
		std::ranges::reverse(mapmode_list_hits);
		add_hit(close, {preview_ui_action::map_mode_list_close});
		std::ranges::reverse(mapmode_list_hits);
		GdiFlush();
		if(!mapmode_list_texture) {
			glGenTextures(1, &mapmode_list_texture);
			glBindTexture(GL_TEXTURE_2D, mapmode_list_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glBindTexture(GL_TEXTURE_2D, mapmode_list_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, out.width, out.height, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
	}

	void draw_navigation(int viewport_height, glm::vec2 camera) {
		const auto quad = [&](RECT r, GLuint handle) {
			if(IsRectEmpty(&r)) return;
			glViewport(r.left, viewport_height - r.bottom, r.right - r.left, r.bottom - r.top);
			glBindTexture(GL_TEXTURE_2D, handle);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		};
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		quad(navigation_bounds, navigation_texture);
		if(mapmode_list && mapmode_list_texture && !IsRectEmpty(&mapmode_list_bounds)) quad(mapmode_list_bounds, mapmode_list_texture);
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		if(IsRectEmpty(&minimap_bounds)) return;
		const auto& r = minimap_bounds;
		const int x = r.left + int(std::clamp(camera.x, 0.f, 1.f) * float(r.right - r.left - 1));
		const int y = r.top + int(std::clamp(camera.y, 0.f, 1.f) * float(r.bottom - r.top - 1));
		const int radius = std::max(3, int(std::lround(4.f * navigation_scale)));
		const RECT horizontal{x - radius, y, x + radius + 1, y + 2};
		const RECT vertical{x, y - radius, x + 2, y + radius + 1};
		RECT clipped{};
		if(IntersectRect(&clipped, &r, &horizontal))
			quad(clipped, marker_texture);
		if(IntersectRect(&clipped, &r, &vertical))
			quad(clipped, marker_texture);
	}

	struct bitmap_font : ui::bitmap_font_metrics {
		image atlas;
		// EU4 draws the currency sign (0xa4) as the GFX_icon_font_gold sprite (interface/core.gfx) in its own colours, the
		// image centred in the line (the subjects view's "0.92\u00a4" at 1:1); the font's own glyph is a plain sign.
		image coin;
		// EU4's text icons: "£name£" or "£name " (the space ends the name and is not drawn) shows the sprite GFX_text_<name>
		// (interface/texticons.gfx) in its own colours, centred in the line like the coin. `text_icon` finds the sprite.
		std::function<image const*(std::string const&)> const* text_icon = nullptr;
		mutable std::vector<image const*> inline_images;
		mutable std::unordered_map<std::string, wchar_t> inline_ids;
		std::wstring with_icons(std::wstring_view source) const {
			if(!text_icon || source.find(L'\u00a3') == source.npos) return std::wstring(source);
			std::wstring result;
			for(size_t k = 0; k < source.size(); ++k) {
				if(source[k] != L'\u00a3') { result += source[k]; continue; }
				size_t end = k + 1;
				while(end < source.size() && source[end] != L'\u00a3' && source[end] != L' ' && source[end] != L'\u00a7') ++end;
				std::string name;
				for(size_t c = k + 1; c < end; ++c) name += char(source[c] < 0x80 ? source[c] : L'?');
				auto id = inline_ids.find(name);
				if(id == inline_ids.end()) {
					image const* art = (*text_icon)(name);
					if(!art || art->rgba.empty()) { result += source[k]; continue; }
					inline_images.push_back(art);
					inline_advances.push_back(art->frame_width());
					id = inline_ids.emplace(name, wchar_t(inline_icon_base + inline_images.size() - 1)).first;
				}
				result += id->second;
				k = end < source.size() && (source[end] == L'\u00a3' || source[end] == L' ') ? end : end - 1;
			}
			return result;
		}
		void attach_coin(image sprite) {
			if(sprite.rgba.empty() || !line_height) return;
			coin = std::move(sprite);
			auto& g = glyphs[0xa4];
			g.width = g.height = 0;
			g.advance = coin.width;
		}

		template<class Dds>
		bool load(preview_catalog const& catalog, std::filesystem::path const& definition, Dds load_dds) {
			if(definition.empty()) return false;
			auto page = definition;
			page.replace_extension(L".tga");
			atlas = load_tga(catalog.asset(page));
			if(atlas.rgba.empty()) {
				page.replace_extension(L".dds");
				atlas = load_image({catalog.asset(page)}, load_dds);
			}
			std::ifstream metrics(catalog.asset(definition));
			return !atlas.rgba.empty() && metrics && ui::bitmap_font_metrics::load(metrics, atlas.width, atlas.height);
		}
		// Glyph coverage tints `ink`; an optional soft shadow keeps text legible on textured art. EU4's inline colour codes
		// (§X starts colour X, §! returns to `ink`) colour the characters after them when `codes` resolves the letters.
		bool draw(canvas const& out, std::wstring_view source, RECT rect, int pixels, ui::alignment alignment = ui::alignment::centered,
				COLORREF ink = RGB(235, 231, 217), bool shadow = false, std::function<std::optional<COLORREF>(wchar_t)> const* codes = nullptr) const {
			if(atlas.rgba.empty() || pixels <= 0) return false;
			const std::wstring iconed = with_icons(source);
			source = iconed;
			std::wstring plain;
			std::vector<COLORREF> inks;
			if(codes && source.find(L'\u00a7') != source.npos) {
				COLORREF current = ink;
				for(size_t k = 0; k < source.size(); ++k) {
					if(source[k] == L'\u00a7' && k + 1 < source.size()) {
						const auto code = source[++k];
						current = code == L'!' ? ink : (*codes)(code).value_or(current);
						continue;
					}
					plain += source[k];
					inks.push_back(current);
				}
				source = plain;
			}
			// Too long for the box: cut with an ellipsis as EU4 does rather than leave the installed font.
			const auto fitted = fit(source, MulDiv(int(rect.right - rect.left), line_height, pixels));
			if(!fitted) return false;
			const std::wstring_view label = *fitted;
			// A cut label's " ..." is drawn in the colour the text had where it was cut (EU4's "Stron ..." stays green).
			if(label.size() != source.size() && label.ends_with(L" ...") && !inks.empty()) {
				const size_t kept = label.size() - 4;
				const auto at_cut = inks[std::min(kept ? kept - 1 : 0, inks.size() - 1)];
				inks.resize(kept);
				inks.insert(inks.end(), 4, at_cut);
			}
			const int width = measure(label);
			if(width < 0) return false;
			const auto scaled = [&](int value) { return MulDiv(value, pixels, line_height); };
			// Centred text rounds its half-pixel to the right, as EU4 does (the "Paused" banner and the topbar envoy counts in
			// 01_map_hud sit 1 pixel right of a rounded-down centre).
			const int origin = alignment == ui::alignment::centered ? int(rect.left + rect.right - scaled(width) + 1) / 2 :
				alignment == ui::alignment::right ? int(rect.right - scaled(width)) : int(rect.left);
			const int top = int(rect.top + rect.bottom - pixels) / 2;
			GdiFlush();
			const auto pass = [&](int dx, int dy, std::array<unsigned, 3> base_tone, unsigned strength, bool coloured) {
				int advance = 0;
				unsigned previous = 0;
				size_t position = 0;
				for(const auto character : label) {
					auto tone = base_tone;
					if(coloured && !inks.empty()) {
						const auto c = inks[std::min(position, inks.size() - 1)];
						tone = {unsigned(GetBValue(c)), unsigned(GetGValue(c)), unsigned(GetRValue(c))};
					}
					++position;
					if(character >= inline_icon_base && size_t(character - inline_icon_base) < inline_images.size()) {
						// A text icon in its own colours; the shadow pass leaves it out.
						image const& art = *inline_images[size_t(character - inline_icon_base)];
						const int fw = art.frame_width();
						if(coloured) {
							const int left = origin + scaled(advance) + dx, w = scaled(fw), h = scaled(art.height);
							const int y0 = top + scaled(line_height - art.height) / 2 + dy;
							for(int y = std::max({y0, 0, int(rect.top)}); y < std::min({y0 + h, out.height, int(rect.bottom)}); ++y)
								for(int x = std::max({left, 0, int(rect.left)}); x < std::min({left + w, out.width, int(rect.right)}); ++x) {
									const auto index = size_t((y - y0) * art.height / h) * art.width + size_t((x - left) * fw / w);
									const unsigned a = art.rgba[4 * index + 3];
									auto* dst = out.pixels + 4 * (size_t(y) * out.width + x);
									for(int c = 0; c < 3; ++c)
										dst[c] = static_cast<unsigned char>((art.rgba[4 * index + size_t(2 - c)] * a + dst[c] * (255 - a) + 127) / 255);
								}
						}
						advance += fw;
						previous = 0;
						continue;
					}
					const auto id = ui::bitmap_font_code(character);
					const auto& g = glyphs[id];
					advance += kerning[previous * 256 + id];
					if(id == 0xa4 && !coin.rgba.empty()) {
						// The coin in its own colours (no ink); the shadow pass leaves it out.
						if(coloured) {
							const int left = origin + scaled(advance) + dx, w = scaled(coin.width), h = scaled(coin.height);
							const int y0 = top + scaled(line_height - coin.height) / 2 + dy; // centred in the line
							for(int y = std::max({y0, 0, int(rect.top)}); y < std::min({y0 + h, out.height, int(rect.bottom)}); ++y)
								for(int x = std::max({left, 0, int(rect.left)}); x < std::min({left + w, out.width, int(rect.right)}); ++x) {
									const auto index = size_t((y - y0) * coin.height / h) * coin.width + size_t((x - left) * coin.width / w);
									const unsigned a = coin.rgba[4 * index + 3];
									auto* dst = out.pixels + 4 * (size_t(y) * out.width + x);
									for(int c = 0; c < 3; ++c)
										dst[c] = static_cast<unsigned char>((coin.rgba[4 * index + size_t(2 - c)] * a + dst[c] * (255 - a) + 127) / 255);
								}
						}
						advance += g.advance;
						previous = id;
						continue;
					}
					const int left = origin + scaled(advance + g.left) + dx;
					const int y0 = top + scaled(g.top) + dy;
					const int w = scaled(g.width), h = scaled(g.height);
					if(w > 0 && h > 0)
					for(int y = std::max({y0, 0, int(rect.top)}); y < std::min({y0 + h, out.height, int(rect.bottom)}); ++y) {
						for(int x = std::max({left, 0, int(rect.left)}); x < std::min({left + w, out.width, int(rect.right)}); ++x) {
							const auto index = size_t(g.y + (y - y0) * g.height / h) * atlas.width + g.x + (x - left) * g.width / w;
							const auto a = unsigned(atlas.rgba[4 * index + 3]) * strength / 255;
							auto* dst = out.pixels + 4 * (size_t(y) * out.width + x);
							// The glyph's own colour tints the ink, as EU4 multiplies its font texture by the text colour (the
							// white fonts are unchanged; vic_18_grey's glyphs are grey). The shadow pass keeps its own tone.
							for(int c = 0; c < 3; ++c) {
								const unsigned glyph = coloured ? atlas.rgba[4 * index + size_t(2 - c)] : 255u;
								dst[c] = static_cast<unsigned char>((tone[c] * glyph / 255 * a + dst[c] * (255 - a) + 127) / 255);
							}
						}
					}
					advance += g.advance;
					previous = id;
				}
			};
			if(shadow) {
				const int offset = std::max(1, pixels / 14);
				pass(offset, offset, {8u, 10u, 12u}, 170u, false);
			}
			pass(0, 0, {unsigned(GetBValue(ink)), unsigned(GetGValue(ink)), unsigned(GetRValue(ink))}, 255u, true);
			return true;
		}
		// Word-wrapped text from the top of `rect`, one line per `pixels`; false if a glyph is missing.
		bool draw_lines(canvas const& out, std::wstring_view text, RECT rect, int pixels, ui::alignment alignment,
				COLORREF ink, bool shadow, std::function<std::optional<COLORREF>(wchar_t)> const* codes = nullptr) const {
			if(atlas.rgba.empty() || pixels <= 0) return false;
			const std::wstring iconed = with_icons(text);
			const auto lines = wrap(iconed, MulDiv(int(std::max(1L, rect.right - rect.left)), line_height, pixels));
			if(!lines) return false;
			int top = int(rect.top);
			for(auto const& line : *lines) {
				if(top >= rect.bottom) break;
				if(!line.empty()) draw(out, line, {rect.left, top, rect.right, std::min(rect.bottom, LONG(top + pixels))}, pixels, alignment, ink, shadow, codes);
				top += pixels;
			}
			return true;
		}
		// Height in pixels of the wrapped text, or -1 if a glyph is missing.
		int wrapped_height(std::wstring_view text, int width, int pixels) const {
			if(pixels <= 0) return -1;
			const std::wstring iconed = with_icons(text);
			const auto lines = wrap(iconed, MulDiv(std::max(1, width), line_height, pixels));
			return lines ? int(lines->size()) * pixels : -1;
		}
	};
	bitmap_font date_font;
	bool installed_date_font = false;
	// EU4's tooltip (interface/core.gui textBoxType ToolTip): its texture sliced by borderSize, the text font, the border
	// and maxWidth. Empty art leaves Mercator's own tooltip box.
	image eu4_tooltip_art;
	std::string eu4_tooltip_font = "vic_18";
	int eu4_tooltip_border = 0, eu4_tooltip_max_width = 0;
	std::unordered_map<std::string, bitmap_font> campaign_fonts;
	std::unordered_map<std::string, std::string> font_aliases; // EU4 bitmapfont name -> font path without extension
	std::unordered_map<wchar_t, COLORREF> text_colors; // EU4's textcolors (interface/core.gfx): code letter -> ink
	std::unordered_map<std::string, std::unordered_map<wchar_t, COLORREF>> font_text_colors; // a bitmapfont's own textcolors
	std::unordered_map<std::string, COLORREF> font_base_colors; // a bitmapfont's color (0xAARRGGBB; vic_18 0xffffffff)
	// One line in an installed font (vic_22 for headings, vic_18 otherwise), aligned as DrawTextW `format` asks.
	bool draw_installed_line(canvas const& out, std::wstring_view value, RECT rect, COLORREF ink, UINT format, bool heading) const {
		const auto* font = heading ? installed_font("vic_22") : nullptr;
		if(!font) font = installed_font("vic_18");
		if(!font || value.empty()) return false;
		const auto alignment = format & DT_CENTER ? ui::alignment::centered : format & DT_RIGHT ? ui::alignment::right : ui::alignment::left;
		const int pixels = std::min(scale(font->line_height), int(std::max(1L, rect.bottom - rect.top)));
		return font->draw(out, value, rect, pixels, alignment, ink, heading);
	}
	// The installed bitmap font a text widget uses: its own, or vic_18 (EU4's default) when none is named.
	bitmap_font const* installed_font(std::string const& name) const {
		if((name.empty() || name == "vic_18") && installed_date_font) return &date_font;
		const auto chosen = campaign_fonts.find(name);
		return chosen == campaign_fonts.end() ? nullptr : &chosen->second;
	}

	template<class Text>
	void paint_campaign_panel(canvas const& out, preview_catalog const& catalog, unsigned country, uint16_t province,
			bool terrain, bool terrain_available, bool running, Text text, COLORREF ink) {
		if(!active_root()) return;
		const auto subject = inspected_country ? inspected_country : country;
		const auto& entry = catalog.countries.at(subject);
		const bool management = management_page != preview_management_page::inspector;
		const bool province_panel = !management && inspect_province && province;
		const auto& profile = catalog.province_profiles.at(province_panel ? province : 0);
		const bool province_land = province_panel && profile.kind == preview_province_kind::land;
		const auto owner = province_panel ? catalog.owners.at(province) : 0u;
		// An uncolonised land province opens EU4's colonisation panel (colonisationpanel.gui) in place of the province view.
		const bool colonisation_panel = province_land && !owner && !(province < catalog.impassable.size() && catalog.impassable[province]);
		const auto panel_country = province_panel ? owner : subject;
		const image* panel_flag = nullptr;
		if(panel_country == flag_country && !flag.rgba.empty()) panel_flag = &flag;
		else if(panel_country) {
			if(panel_country != secondary_flag_country) {
				auto const& path = catalog.countries.at(panel_country).flag;
				secondary_flag = path.empty() ? image{} : load_tga(catalog.asset(path));
				secondary_flag_country = panel_country;
			}
			if(!secondary_flag.rgba.empty()) panel_flag = &secondary_flag;
		}
		std::wstring context, history, legal_history;
		const auto province_id = province_panel ? std::to_wstring(profile.original_id) : std::wstring{};
		const auto numbered_province = province_panel ? L"Province " + province_id : std::wstring{};
		const auto& realm = catalog.management.at(country);
		std::wstring fort;
		const auto join_rows = [](auto const& rows) {
			std::wstring result;
			for(auto const& row : rows) {
				if(!result.empty()) result += L"\r\n";
				result += row;
			}
			return result;
		};
		const auto relations = join_rows(realm.relations);
		const auto leaders = join_rows(realm.leaders);
		// Outliner rows: "Kind · Name" records split into the installed outliner's info and entry columns.
		constexpr size_t outliner_rows = 8;
		static constexpr std::array<std::string_view, outliner_rows> relation_kind_keys{"outliner_relation_1_kind",
			"outliner_relation_2_kind", "outliner_relation_3_kind", "outliner_relation_4_kind", "outliner_relation_5_kind",
			"outliner_relation_6_kind", "outliner_relation_7_kind", "outliner_relation_8_kind"};
		static constexpr std::array<std::string_view, outliner_rows> relation_name_keys{"outliner_relation_1_name",
			"outliner_relation_2_name", "outliner_relation_3_name", "outliner_relation_4_name", "outliner_relation_5_name",
			"outliner_relation_6_name", "outliner_relation_7_name", "outliner_relation_8_name"};
		static constexpr std::array<std::string_view, outliner_rows> leader_kind_keys{"outliner_leader_1_kind",
			"outliner_leader_2_kind", "outliner_leader_3_kind", "outliner_leader_4_kind", "outliner_leader_5_kind",
			"outliner_leader_6_kind", "outliner_leader_7_kind", "outliner_leader_8_kind"};
		static constexpr std::array<std::string_view, outliner_rows> leader_name_keys{"outliner_leader_1_name",
			"outliner_leader_2_name", "outliner_leader_3_name", "outliner_leader_4_name", "outliner_leader_5_name",
			"outliner_leader_6_name", "outliner_leader_7_name", "outliner_leader_8_name"};
		std::array<std::wstring, outliner_rows> relation_kinds, relation_names, leader_kinds, leader_names;
		const auto split_rows = [](auto const& rows, auto& kinds, auto& names) {
			for(size_t i = 0; i < kinds.size() && i < rows.size(); ++i) {
				std::wstring_view row = rows[i];
				const auto at = row.find(L" · ");
				kinds[i] = at == row.npos ? std::wstring{} : std::wstring(row.substr(0, at));
				names[i] = std::wstring(at == row.npos ? row : row.substr(at + 3));
			}
		};
		split_rows(realm.relations, relation_kinds, relation_names);
		split_rows(realm.leaders, leader_kinds, leader_names);
		const std::wstring relations_more = realm.relations.size() > outliner_rows ?
			L"+" + std::to_wstring(realm.relations.size() - outliner_rows) + L" more" : std::wstring{};
		const std::array realm_development{std::to_wstring(realm.development[0]), std::to_wstring(realm.development[1]),
			std::to_wstring(realm.development[2])};
		std::wstring fallback_name;
		std::wstring adjective_title;
		std::wstring_view title_value = province_panel ? catalog.province_name(province) : entry.label;
		if(province_panel && title_value.empty()) {
			fallback_name = L"Province " + province_id;
			title_value = fallback_name;
		}
		// The playing country owns the campaign; the inspected country may differ (owner inspection).
		const unsigned player = campaign_country ? campaign_country : country;
		const auto label = [&](uint32_t id) -> std::wstring const& { return catalog.province_labels.at(id); };
		const auto* landscape = profile.terrain_key ?
			artwork("GFX_combat_terrain_" + simple_fs::native_to_utf8(label(profile.terrain_key))) : nullptr;
		std::array<std::wstring, 3> development;
		std::wstring total_development, owner_name, controller_name, capital_line, fort_level, province_kind;
		const auto controller = province_panel ? catalog.controllers.at(province) : 0u;
		const bool occupied = province_land && controller && controller != owner;
		const bool province_capital = province_land && owner && catalog.countries.at(owner).capital == province;
		unsigned fort_value = 0;
		// Number formatting shared by derived indicators: integers stay integral, others keep two decimals.
		const auto number = [](double value, int decimals) {
			wchar_t buffer[32];
			swprintf(buffer, 32, L"%.*f", decimals, value);
			return std::wstring(buffer);
		};
		std::wstring fort_buildings, fort_capital, fort_modifiers, goods_price, buildings_allowed, buildings_used;
		if(province_land) {
			for(size_t i = 0; i < development.size(); ++i) development[i] = std::to_wstring(profile.development[i]);
			total_development = std::to_wstring(profile.development[0] + profile.development[1] + profile.development[2]);
			// Effective fort level from installed definitions (buildings, capital, permanent modifiers).
			fort_value = unsigned(std::max(0.0, std::round(profile.fort_level)));
			if(fort_value) {
				fort_level = std::to_wstring(fort_value);
				fort = L"Fort Level " + fort_level;
				fort_buildings = number(profile.fort_buildings, 0);
				fort_capital = number(profile.fort_capital, 0);
				fort_modifiers = number(profile.fort_modifiers, 0);
			}
			if(profile.goods_base_price > 0) goods_price = number(profile.goods_base_price, 2);
			buildings_allowed = std::to_wstring(profile.building_slots);
			buildings_used = std::to_wstring(profile.buildings.size());
		}
		// Building grid: occupied slots show the building, then free slots the default building,
		// then one locked slot with the development it needs; the rest stay empty.
		constexpr size_t grid_slots = 10;
		static constexpr std::array<std::string_view, grid_slots> slot_sprite_keys{"province_slot_1", "province_slot_2",
			"province_slot_3", "province_slot_4", "province_slot_5", "province_slot_6", "province_slot_7", "province_slot_8",
			"province_slot_9", "province_slot_10"};
		static constexpr std::array<std::string_view, grid_slots> slot_name_keys{"province_slot_1_name", "province_slot_2_name",
			"province_slot_3_name", "province_slot_4_name", "province_slot_5_name", "province_slot_6_name", "province_slot_7_name",
			"province_slot_8_name", "province_slot_9_name", "province_slot_10_name"};
		static constexpr std::array<std::string_view, grid_slots> slot_requirement_keys{"province_slot_1_requires",
			"province_slot_2_requires", "province_slot_3_requires", "province_slot_4_requires", "province_slot_5_requires",
			"province_slot_6_requires", "province_slot_7_requires", "province_slot_8_requires", "province_slot_9_requires",
			"province_slot_10_requires"};
		static constexpr std::array<std::string_view, grid_slots> slot_built_keys{"province_slot_1_built", "province_slot_2_built",
			"province_slot_3_built", "province_slot_4_built", "province_slot_5_built", "province_slot_6_built",
			"province_slot_7_built", "province_slot_8_built", "province_slot_9_built", "province_slot_10_built"};
		std::array<std::wstring, grid_slots> slot_sprites, slot_names, slot_requirements, slot_built, slot_demolish, slot_canbuild;
		static constexpr std::array<std::string_view, grid_slots> slot_canbuild_keys{"province_slot_1_canbuild", "province_slot_2_canbuild",
			"province_slot_3_canbuild", "province_slot_4_canbuild", "province_slot_5_canbuild", "province_slot_6_canbuild",
			"province_slot_7_canbuild", "province_slot_8_canbuild", "province_slot_9_canbuild", "province_slot_10_canbuild"};
		static constexpr std::array<std::string_view, grid_slots> slot_demolish_keys{"province_slot_1_demolish_can", "province_slot_2_demolish_can",
			"province_slot_3_demolish_can", "province_slot_4_demolish_can", "province_slot_5_demolish_can", "province_slot_6_demolish_can",
			"province_slot_7_demolish_can", "province_slot_8_demolish_can", "province_slot_9_demolish_can", "province_slot_10_demolish_can"};
		std::wstring fort_sprite, trade_center_sprite, trade_center_level, trade_center_name;
		if(province_land) {
			size_t slot = 0;
			for(size_t i = 0; i < profile.buildings.size(); ++i) {
				auto const& key = profile.buildings[i];
				if(key.starts_with("fort_")) fort_sprite = simple_fs::utf8_to_native("GFX_" + key);
				if(slot < grid_slots) {
					slot_sprites[slot] = simple_fs::utf8_to_native("GFX_" + key);
					slot_built[slot] = L"built";
					if(campaign_country && preview_can_demolish(catalog, unsigned(campaign_country), uint16_t(province), i)) slot_demolish[slot] = L"yes";
					slot_names[slot++] = i < profile.building_names.size() ? label(profile.building_names[i]) : std::wstring{};
				}
			}
			// A building under way shows in the next slot with the months left (eu4_preview_buildings.hpp).
			for(auto const& k : catalog.constructions)
				if(k.province == province && slot < grid_slots) {
					slot_sprites[slot] = simple_fs::utf8_to_native("GFX_" + catalog.building_defs[k.building].key);
					slot_names[slot++] = catalog.building_defs[k.building].name + L" (building: " + std::to_wstring(k.months_left) + L" months left)";
				}
			// The green outline (building_canbuild, FUN_14138cb00): shown when the player controls the province, the building
			// passes the build check (FUN_14032acb0) with no missionary there (FUN_140a1baf0), its cost (FUN_14032a420) is
			// within the treasury and nothing is under construction (FUN_140a1b4a0). Which building a free slot's entry holds
			// is not traced. EU4 outlines Paris's free slots on 1444-11-11 with 66 ducats, when only fort_15th (200) passes the
			// check, so a free slot is outlined when any building passes, without the cost test.
			bool slot_buildable = false;
			if(campaign_country && size_t(campaign_country) < catalog.countries.size() &&
				(province >= catalog.controllers.size() || !catalog.controllers[province] || catalog.controllers[province] == unsigned(campaign_country)))
				for(size_t b = 0; b < catalog.building_defs.size() && !slot_buildable; ++b)
					slot_buildable = preview_can_build(catalog, uint16_t(province), unsigned(campaign_country), b);
			for(; slot < grid_slots && slot < size_t(profile.building_slots); ++slot) {
				slot_sprites[slot] = L"GFX_building_default";
				slot_names[slot] = L"Free building slot: click to build";
				if(slot_buildable) slot_canbuild[slot] = L"yes";
			}
			if(slot < grid_slots && profile.next_slot_development > 0) {
				slot_sprites[slot] = L"GFX_locked_building_slot";
				slot_requirements[slot] = std::to_wstring(profile.next_slot_development);
				slot_names[slot] = L"Unlocks at " + slot_requirements[slot] + L" development";
			}
			if(profile.center_of_trade) {
				trade_center_level = std::to_wstring(profile.center_of_trade);
				trade_center_sprite = std::wstring(L"GFX_center_of_trade_") + (profile.coastal ? L"coastal_" : L"inland_") + trade_center_level;
				trade_center_name = L"Center of Trade (level " + trade_center_level + L")";
			}
		}
		const std::wstring current_age_index = catalog.current_age_index ? std::to_wstring(catalog.current_age_index) : std::wstring{};
		// Selected nation (country selection screen): history and installed definitions only. The diplomacy page
		// describes its target instead, when one was right-clicked on the map.
		const unsigned nation_country = management_page == preview_management_page::diplomacy && diplomacy_target &&
			diplomacy_target < catalog.countries.size() ? diplomacy_target : country;
		const auto& nation = catalog.countries.at(nation_country);
		// Culture rows (gov_view_cultureviewitem; FUN_140f30a40 fills the share, CULTURE_VIEW_DEV_EXPLAIN): the development
		// of the nation's state cores of each culture over all of its state-core development, the fixed-point ratio's
		// whole percent. Rows show by that share, largest first, as EU4's view lists them at the start (the default sort
		// mode is not traced).
		std::unordered_map<std::wstring, std::pair<std::string, int64_t>> culture_state_development;
		int64_t state_core_development = 0;
		for(size_t q = 1; q < catalog.owners.size() && q < catalog.province_profiles.size(); ++q) {
			auto const& culture_profile = catalog.province_profiles[q];
			if(catalog.owners[q] != nation_country || culture_profile.kind != preview_province_kind::land || !culture_profile.culture) continue;
			auto& culture_entry = culture_state_development[catalog.province_labels.at(culture_profile.culture)];
			culture_entry.first = culture_profile.culture_key;
			if(!preview_has_core(catalog, uint16_t(q), nation_country) || !catalog.states.contains(culture_profile.area_key + "|" + std::to_string(nation_country))) continue;
			const int64_t culture_development = culture_profile.development[0] + culture_profile.development[1] + culture_profile.development[2];
			culture_entry.second += culture_development;
			state_core_development += culture_development;
		}
		const auto culture_order = [&](std::vector<preview_country::culture_share> const& shares) {
			std::vector<size_t> order(shares.size());
			for(size_t i = 0; i < order.size(); ++i) order[i] = i;
			const auto share_of = [&](size_t i) { const auto f = culture_state_development.find(shares[i].name); return f == culture_state_development.end() ? int64_t(0) : f->second.second; };
			std::ranges::stable_sort(order, [&](size_t a, size_t b) { return share_of(a) > share_of(b); });
			return order;
		};
		const auto accepted_order = culture_order(nation.accepted_cultures), other_order = culture_order(nation.other_cultures);
		for(size_t list = 0; list < 2; ++list) {
			auto const& shares = list == 0 ? nation.accepted_cultures : nation.other_cultures;
			auto const& order = list == 0 ? accepted_order : other_order;
			culture_row_keys[list].clear();
			for(const auto i : order) culture_row_keys[list].push_back(shares[i].key);
		}
		const auto count_text = [](auto v) { return v ? std::to_wstring(v) : std::wstring{}; };
		const std::array<std::wstring, 3> nation_skills{count_text(nation.ruler_skills[0]), count_text(nation.ruler_skills[1]),
			count_text(nation.ruler_skills[2])};
		const std::wstring nation_rank = count_text(nation.rank), nation_religion_icon = count_text(nation.religion_icon),
			nation_tech = count_text(nation.technology_level), nation_provinces = count_text(nation.owned),
			nation_development = count_text(nation.total_development), nation_forts = std::to_wstring(nation.forts),
			nation_capital = nation.capital && nation.capital < catalog.names.size() ? catalog.province_name(nation.capital) : std::wstring{},
			nation_selected = country ? L"yes" : L"";
		// Trade page: the trade nodes holding the nation's provinces (most provinces first) and its home node, the
		// capital's; efficiency and range add technology to the base values and traditions read at import.
		// Decisions page (countrydecisionsview decisions_listbox): the country decisions whose potential holds for the
		// viewed country, in file order; the execute button is enabled when allow holds too. Evaluated only while the
		// page is open.
		std::vector<std::pair<size_t, bool>> decision_rows;
		// Religion page lists (filled with the page values below).
		std::vector<uint16_t> religion_other_rows; // owned provinces not of the state religion (province_listbox)
		std::vector<preview_catalog::religion_modifier_row> const* religion_modifiers = nullptr;
		if(management_page == preview_management_page::decisions && nation_country < catalog.countries.size()) {
			const preview_trigger_scope scope{&catalog, nation_country, event_year, 0, nation_country};
			for(size_t d = 0; d < catalog.decisions.size(); ++d) {
				auto const& decision = catalog.decisions[d];
				auto const& doc = *catalog.event_documents[decision.document];
				if(decision.potential && preview_eval_trigger(doc, decision.potential, scope) != true) continue;
				decision_rows.emplace_back(d, !decision.allow || preview_eval_trigger(doc, decision.allow, scope) == true);
			}
			// Listed alphabetically by title (the live view: Declare Statute..., Pass Act of Uniformity, Pass Advancement...,
			// Pass Declaration..., State Firearm Regiments, The Fate of Joan of Arc, from four files in another order).
			std::ranges::stable_sort(decision_rows, {}, [&](auto const& row) -> std::wstring const& { return catalog.decisions[row.first].title; });
		}
		std::vector<std::pair<uint32_t, unsigned>> trade_nodes;
		std::unordered_map<uint32_t, uint16_t> trade_node_index; // label -> index into catalog.trade_outgoing
		for(size_t id = 1; id < catalog.owners.size() && id < catalog.province_profiles.size(); ++id) {
			auto const& node = catalog.province_profiles[id].trade_node;
			if(catalog.owners[id] != country || !node || catalog.province_profiles[id].kind != preview_province_kind::land) continue;
			trade_node_index[node] = catalog.province_profiles[id].trade_node_index;
			const auto found = std::ranges::find(trade_nodes, node, &std::pair<uint32_t, unsigned>::first);
			if(found == trade_nodes.end()) trade_nodes.emplace_back(node, 1u); else ++found->second;
		}
		std::ranges::stable_sort(trade_nodes, std::greater{}, &std::pair<uint32_t, unsigned>::second);
		// Nodes within trade range (EU4: a node whose location lies within the country's trade range of one of its provinces,
		// in map pixels) are listed too, where a merchant can be sent.
		{
			static std::unordered_map<unsigned, uint16_t> compact_of;
			if(compact_of.empty())
				for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
			double range = 0;
			for(size_t i = 0; i <= nation.technology_level && i < catalog.technologies[1].size(); ++i)
				for(auto const& [name, value] : catalog.technologies[1][i].modifiers) if(name == "trade_range") range += value;
			range *= 1 + nation.trade_range_bonus;
			const auto pixels = [&](uint16_t p) {
				const auto at = p < catalog.army_positions.size() ? catalog.army_positions[p] : glm::vec2(-1.f);
				return glm::vec2(at.x * 5632.f, at.y * 2048.f);
			};
			std::vector<glm::vec2> own;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.army_positions.size(); ++p)
				if(catalog.owners[p] == country && catalog.army_positions[p].x >= 0.f) own.push_back(pixels(uint16_t(p)));
			for(size_t n = 1; n < catalog.trade_node_location.size(); ++n) {
				if(std::ranges::any_of(trade_node_index, [&](auto const& e) { return e.second == n; })) continue;
				const auto found = compact_of.find(catalog.trade_node_location[n]);
				if(found == compact_of.end() || catalog.army_positions[found->second].x < 0.f) continue;
				const auto at = pixels(found->second);
				if(!std::ranges::any_of(own, [&](glm::vec2 o) { return glm::distance(o, at) <= range; })) continue;
				const uint32_t range_label = catalog.province_profiles[found->second].trade_node;
				if(!range_label) continue;
				trade_node_index[range_label] = uint16_t(n);
				trade_nodes.emplace_back(range_label, 0u);
			}
		}
		// Nodes where the country has trade power but neither provinces nor range (power it gets from transfers).
		for(size_t n = 1; n < catalog.trade_node_power.size() && n < catalog.trade_node_location.size(); ++n) {
			const auto held = catalog.trade_node_power[n].find(country);
			if(held == catalog.trade_node_power[n].end() || held->second <= 0) continue;
			if(std::ranges::any_of(trade_node_index, [&](auto const& e) { return e.second == n; })) continue;
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
				if(catalog.province_profiles[p].original_id == catalog.trade_node_location[n]) {
					if(const uint32_t held_label = catalog.province_profiles[p].trade_node) {
						trade_node_index[held_label] = uint16_t(n);
						trade_nodes.emplace_back(held_label, 0u);
					}
					break;
				}
		}
		// EU4's list (FUN_14101f7a0) as its day-zero capture shows it: by the country's trade power there, highest first.
		{
			const auto power_in = [&](uint32_t label) {
				const auto n = trade_node_index[label];
				if(n >= catalog.trade_node_power.size()) return 0.0;
				const auto held = catalog.trade_node_power[n].find(country);
				return held == catalog.trade_node_power[n].end() ? 0.0 : held->second;
			};
			std::ranges::stable_sort(trade_nodes, [&](auto const& a, auto const& b) { return power_in(a.first) > power_in(b.first); });
		}
		trade_row_nodes.clear();
		for(auto const& [node_label, node_count] : trade_nodes) trade_row_nodes.push_back(trade_node_index[node_label]);
		const uint32_t home_node = nation.capital && nation.capital < catalog.province_profiles.size() ?
			catalog.province_profiles[nation.capital].trade_node : 0;
		const auto tree_total = [&](size_t tree, std::string_view key) {
			double total = 0;
			for(size_t i = 0; i <= nation.technology_level && i < catalog.technologies[tree].size(); ++i)
				for(auto const& [name, value] : catalog.technologies[tree][i].modifiers) if(name == key) total += value;
			return total;
		};
		const bool trade_known = nation.religion_known && nation.technology_level < catalog.technologies[1].size();
		const std::wstring trade_efficiency = trade_known ?
				number(preview_trade_efficiency(nation) * 100, 1) + L"%" : std::wstring{},
			trade_range = trade_known ? number(tree_total(1, "trade_range") * (1 + nation.trade_range_bonus), 0) : std::wstring{},
			merchants = trade_known ? number(nation.merchants, 0) : std::wstring{},
			home_node_name = home_node ? catalog.province_labels.at(home_node) : std::wstring{};
		// Stability page: overextension is the development of owned land provinces the nation has no core on.
		unsigned uncored_provinces = 0;
		int64_t uncored_development = 0;
		for(size_t id = 1; id < catalog.owners.size() && id < catalog.province_profiles.size(); ++id) {
			auto const& profile_here = catalog.province_profiles[id];
			if(catalog.owners[id] != country || profile_here.kind != preview_province_kind::land) continue;
			if(std::ranges::find(profile_here.core_countries, country) != profile_here.core_countries.end()) continue;
			++uncored_provinces;
			uncored_development += profile_here.development[0] + profile_here.development[1] + profile_here.development[2];
		}
		const std::wstring overextension = country ? std::to_wstring(uncored_development) + L"%" : std::wstring{},
			uncored_count = std::to_wstring(uncored_provinces);
		// Court page: ruler and heir as recorded in the country history, ages at the start date.
		const auto with_dynasty = [](std::wstring const& name, std::wstring const& dynasty) {
			return dynasty.empty() || name.empty() ? name : name + L" " + dynasty;
		};
		const std::wstring court_ruler = with_dynasty(nation.ruler, nation.ruler_dynasty),
			court_heir = with_dynasty(nation.heir, nation.heir_dynasty),
			court_ruler_age = nation.ruler_birth != INT_MIN ? std::to_wstring((int(catalog.today) - nation.ruler_birth) / 365) :
				nation.ruler_age >= 0 ? std::to_wstring(nation.ruler_age) : std::wstring{},
			court_heir_age = nation.heir_birth != INT_MIN ? std::to_wstring((int(catalog.today) - nation.heir_birth) / 365) :
				nation.heir_age >= 0 ? std::to_wstring(nation.heir_age) : std::wstring{};
		const std::array<std::wstring, 3> heir_skills{nation.heir.empty() ? std::wstring{} : std::to_wstring(nation.heir_skills[0]),
			nation.heir.empty() ? std::wstring{} : std::to_wstring(nation.heir_skills[1]),
			nation.heir.empty() ? std::wstring{} : std::to_wstring(nation.heir_skills[2])};
		// Religion page: tolerance and missionary strength (derived at import), and how many of the
		// realm's land provinces follow the state religion at the start date.
		std::array<std::wstring, 5> religion_values;
		if(nation.religion_known) {
			for(size_t i = 0; i < 3; ++i) religion_values[i] = number(nation.tolerance[i], 0);
			religion_values[3] = number(nation.missionary_strength * 100, 1) + L"%";
			unsigned faithful = 0, land = 0;
			for(size_t id = 1; id < catalog.owners.size() && id < catalog.province_profiles.size(); ++id)
				if(catalog.owners[id] == country && catalog.province_profiles[id].kind == preview_province_kind::land) {
					++land;
					if(catalog.province_labels.at(catalog.province_profiles[id].religion) == nation.religion) ++faithful;
				}
			if(land) religion_values[4] = std::to_wstring(faithful) + L" of " + std::to_wstring(land);
		}
		// Technology page: each tree's level is the technology group's start level (no research is simulated);
		// names, the next level's year and the cumulative bonuses come from common/technologies.
		static constexpr std::array<std::string_view, 3> tech_trees{"adm", "dip", "mil"};
		static constexpr std::array<std::pair<size_t, std::string_view>, 24> tech_stats{{
			{0, "allowed_idea_groups"}, {0, "production_efficiency"}, {0, "administrative_efficiency"}, {0, "development_cost_modifier"},
			{0, "governing_capacity"}, {1, "trade_efficiency"}, {1, "trade_range"}, {1, "naval_maintenance"}, {1, "range"},
			{1, "naval_morale"}, {1, "global_colonial_growth"}, {1, "num_accepted_cultures"}, {1, "naval_engagement_width"},
			{2, "military_tactics"}, {2, "maneuver_value"}, {2, "supply_limit"}, {2, "combat_width"}, {2, "land_morale"},
			{2, "infantry_fire"}, {2, "infantry_shock"}, {2, "cavalry_fire"}, {2, "cavalry_shock"}, {2, "artillery_fire"},
			{2, "artillery_shock"}}};
		std::vector<std::pair<std::string, std::wstring>> tech_values;
		for(size_t tree = 0; tree < tech_trees.size(); ++tree) {
			auto const& levels = catalog.technologies[tree];
			const unsigned tech_level = nation.tech[tree];
			const std::string prefix = "tech_" + std::string(tech_trees[tree]) + "_";
			const bool known = tech_level < levels.size() && nation.technology_group.size();
			tech_values.emplace_back(prefix + "level", known ? std::to_wstring(tech_level) : std::wstring{});
			tech_values.emplace_back(prefix + "name", known ? levels[tech_level].name : std::wstring{});
			const bool next = known && tech_level + 1 < levels.size();
			tech_values.emplace_back(prefix + "next", next ? levels[tech_level + 1].name : std::wstring{});
			tech_values.emplace_back(prefix + "next_year", next ? std::to_wstring(levels[tech_level + 1].year) : std::wstring{});
			// The research button names the next level with its number, as EU4 does: "Temples (4)".
			tech_values.emplace_back(prefix + "research", next ? levels[tech_level + 1].name + L" (" + std::to_wstring(tech_level + 1) + L")" : std::wstring{});
			// The next level's cost (eu4_preview_technology.hpp) and its ahead-of-time share.
			if(next) {
				const auto terms = preview_technology_cost_multiplier(catalog, nation_country, tree, event_year);
				tech_values.emplace_back(prefix + "cost", std::to_wstring(int(preview_technology_cost(catalog, nation_country, tree, event_year))));
				tech_values.emplace_back(prefix + "power", std::to_wstring(int(std::floor(nation.military.power[tree]))));
				wchar_t buffer[32];
				std::swprintf(buffer, 32, L"%+.0f%%", terms.ahead * 100);
				tech_values.emplace_back(prefix + "ahead", terms.ahead > 0 ? std::wstring(buffer) : std::wstring(L"0%"));
				// power_progress (FUN_141009350): the power held over the cost, in whole percent from 1 to 100 (a progressbar
				// sprite); tech_research is enabled once the power covers the cost.
				{
					const double cost = preview_technology_cost(catalog, nation_country, tree, event_year);
					const double held = std::floor(nation.military.power[tree]);
					const int percent = cost > 0 ? std::clamp(int(held * 100.0 / cost), 1, 100) : 1;
					tech_values.emplace_back(prefix + "progress", std::to_wstring(percent / 100.0));
					tech_values.emplace_back(prefix + "affordable", cost > 0 && held >= cost ? L"yes" : L"");
				}
				// required_institutions_box: the next level's expected institutions (GFX_tech_institution_<key>, five frames).
				// The capture shows frame 4 (green) for an embraced one; 5 (red) for one present but not embraced and 2 (grey)
				// for one not yet appeared follow the sprite's colours.
				{
					size_t shown = 0;
					for(auto const& [institution, penalty] : levels[tech_level + 1].expects_institution) {
						if(shown == 2) break;
						const std::string key = prefix + "inst" + std::to_string(++shown) + "_";
						const bool embraced = std::ranges::find(nation.institutions, institution) != nation.institutions.end();
						tech_values.emplace_back(key + "sprite", L"GFX_tech_institution_" + simple_fs::utf8_to_native(institution));
						tech_values.emplace_back(key + "frame", embraced ? L"4" : preview_institution_present(catalog, institution) ? L"5" : L"2");
					}
				}
				// tech_researchitems (countrytechnologyview.gui, an OverlappingElementsBox at 37,105): one icon for each thing the
				// next level brings, one item window per kind. The order is the item windows' order in the gui (inferred from the
				// capture: Marketplace before trade range though the file lists trade_range first; tactics before morale); the
				// unit strip's frames (1 infantry, 2 cavalry, 3 artillery, 4-7 heavy, light, galley, transport) are inferred.
				{
					auto const& next_level = levels[tech_level + 1];
					std::vector<std::pair<std::wstring, std::wstring>> items; // sprite, scale tag (+ frame after '#')
					static constexpr std::array<std::string_view, 7> unit_kinds{"infantry", "cavalry", "artillery", "heavy_ship", "light_ship", "galley", "transport"};
					for(auto const& unit : next_level.enables)
						for(auto const& type : catalog.unit_types)
							if(type.key == unit)
								if(const auto kind = std::ranges::find(unit_kinds, std::string_view(type.kind)); kind != unit_kinds.end())
									items.emplace_back(L"GFX_unit_types_strip_mil_center_view#" + std::to_wstring(kind - unit_kinds.begin() + 1), L"70");
					for(auto const& key : next_level.unlocks)
						if(std::ranges::any_of(catalog.building_defs, [&](auto const& b) { return b.key == key; }))
							items.emplace_back(L"GFX_" + simple_fs::utf8_to_native(key), L"60");
					const auto has = [&](std::string_view key) { return std::ranges::any_of(next_level.modifiers, [&](auto const& m) { return m.first == key; }); };
					const auto unlocked = [&](std::string_view key) { return std::ranges::find(next_level.unlocks, key) != next_level.unlocks.end(); };
					if(has("military_tactics")) items.emplace_back(L"GFX_icon_military_tactics", L"100");
					if(has("land_morale")) items.emplace_back(L"GFX_icon_land_moral", L"50");
					if(has("supply_limit")) items.emplace_back(L"GFX_icon_supply_limit", L"100");
					if(has("naval_morale")) items.emplace_back(L"GFX_icon_naval_moral", L"50");
					if(has("naval_maintenance")) items.emplace_back(L"GFX_icon_maintenance", L"100");
					if(has("trade_efficiency")) items.emplace_back(L"GFX_icon_trade_efficiency", L"100");
					if(has("trade_range")) items.emplace_back(L"GFX_icon_trade_range", L"100");
					if(has("range")) items.emplace_back(L"GFX_icon_tech_range", L"100");
					if(has("global_colonial_growth")) items.emplace_back(L"GFX_colonial_growth", L"50");
					if(unlocked("may_support_rebels")) items.emplace_back(L"GFX_diplomacy_spy_icon", L"100");
					for(auto const& key : next_level.unlocks)
						if(key.starts_with("may_") && key != "may_support_rebels") { items.emplace_back(L"GFX_icon_tech_may_study_technology", L"60"); break; }
					if(has("allowed_idea_groups")) items.emplace_back(L"GFX_icon_tech_idea_unlocked", L"100");
					if(has("governing_capacity")) items.emplace_back(L"GFX_icon_states", L"100");
					if(has("production_efficiency")) items.emplace_back(L"GFX_icon_production_efficiency", L"100");
					if(has("administrative_efficiency")) items.emplace_back(L"GFX_icon_administrative_efficiency", L"50");
					if(has("development_cost_modifier")) items.emplace_back(L"GFX_icon_development_cost_modifier", L"100");
					if(has("num_accepted_cultures")) items.emplace_back(L"GFX_icon_accepted_cultures", L"100");
					if(has("combat_width")) items.emplace_back(L"GFX_icon_combat_width", L"100");
					if(has("naval_engagement_width")) items.emplace_back(L"GFX_engagement_width_icon", L"100");
					if(has("infantry_fire") || has("cavalry_fire") || has("artillery_fire")) items.emplace_back(L"GFX_icon_fire", L"100");
					if(has("infantry_shock") || has("cavalry_shock") || has("artillery_shock")) items.emplace_back(L"GFX_icon_shock", L"100");
					if(has("maneuver_value")) items.emplace_back(L"GFX_icon_maneuver", L"100");
					for(size_t k = 0; k < items.size() && k < 5; ++k) {
						const std::string key = prefix + "item" + std::to_string(k + 1) + "_";
						auto sprite = items[k].first;
						std::wstring frame = L"1";
						if(const auto hash = sprite.find(L'#'); hash != sprite.npos) { frame = sprite.substr(hash + 1); sprite.resize(hash); }
						tech_values.emplace_back(key + "sprite", sprite);
						tech_values.emplace_back(key + "frame", frame);
						tech_values.emplace_back(key + "s" + simple_fs::native_to_utf8(items[k].second), L"yes");
						// Centred in the item's 32 x 32 window (countrytechnologyview_research*item size): the 24 px military tactics
						// icon sits 4 px in, the 64 px land_moral at 0.5 at 0 (05_country_tab_5); the slots are placed 2 px in.
						if(const auto* art = named_artwork(simple_fs::native_to_utf8(sprite))) {
							const double scale = std::stod(items[k].second) / 100.0;
							const auto inset = [&](int size) { return int(std::lround((32.0 - size * scale) / 2.0)) - 2; };
							tech_values.emplace_back(key + "offset", std::to_wstring(inset(art->frame_width())) + L"," + std::to_wstring(inset(art->height)));
						}
					}
				}
				// time_value (FUN_141009350): the tree's cost modifiers + the institution penalty + TECH_AHEAD_OF_TIME per year
				// the *current* level's year is still ahead (FUN_140b6e820 reads the level the country has, not the next), in
				// whole percent: white at 0, "§R+" above, "§G-" below.
				{
					const int ahead_years = std::max(0, levels[tech_level].year - event_year);
					const double shown = terms.modifiers + terms.institutions + catalog.defines.get("NCountry.TECH_AHEAD_OF_TIME", 0.1) * ahead_years;
					const long long percent = (long long)(shown * 100.0);
					tech_values.emplace_back(prefix + "time_shown", percent == 0 ? std::wstring(L"0%") : percent > 0 ?
						L"\u00a7R+" + std::to_wstring(percent) + L"%\u00a7!" : L"\u00a7G-" + std::to_wstring(-percent) + L"%\u00a7!");
				}
				std::swprintf(buffer, 32, L"%+.0f%%", (terms.total - 1.0) * 100);
				tech_values.emplace_back(prefix + "modifier", buffer);
				std::swprintf(buffer, 32, L"%+.0f%%", terms.institutions * 100);
				tech_values.emplace_back(prefix + "institutions", buffer);
				std::swprintf(buffer, 32, L"%+.1f%%", terms.time * 100);
				tech_values.emplace_back(prefix + "time", buffer);
			}
		}
		// Technology page, institutions (eu4_preview_institutions.hpp): each icon's status beside it (embraced, or the share of
		// the development at 100%) and its tooltip (what holds embracing back, or the cost).
		for(size_t k = 0; k < 8 && k < catalog.institution_keys.size(); ++k) {
			const std::string key = "inst_" + std::to_string(k + 1) + "_";
			auto const& id = catalog.institution_keys[k];
			const std::wstring name = k < catalog.institution_names.size() && !catalog.institution_names[k].empty() ? catalog.institution_names[k] : simple_fs::utf8_to_native(id);
			const bool embraced = std::ranges::find(nation.institutions, id) != nation.institutions.end();
			const bool spawned = catalog.institutions_started && k < catalog.institution_spawned.size() && catalog.institution_spawned[k];
			std::wstring share, tip;
			if(embraced) { share = L"E"; tip = name + L": embraced."; }
			else if(!spawned) { tip = name + L": has not appeared yet."; }
			else {
				const double held = preview_institution_share(catalog, nation_country, k);
				share = std::to_wstring(int(held * 100)) + L"%";
				const int cost = int(std::ceil(preview_embrace_cost(catalog, nation_country, k)));
				tip = name + L": " + share + L" of your development has it (10% needed to embrace). Embracing costs " + std::to_wstring(cost) +
					L" ducats" + (preview_can_embrace(catalog, nation_country, k) ? L": click to embrace." : held < 0.1 ? L"." : L"; you have " +
					std::to_wstring(int(nation.military.treasury)) + L".");
			}
			tech_values.emplace_back(key + "share", share);
			tech_values.emplace_back(key + "tooltip", tip);
		}
		// Ideas page: EU4's eight idea-group slots. Each opens at the administrative level that raises
		// allowed_idea_groups past it; open slots read "Free Slot", the others "Unlocked at" over "<level name> (<level>)".
		{
			auto const& adm = catalog.technologies[0];
			// CV_IDEAS_UNLOCK_ADM_LEVEL "Unlocked at\n$NAME$ " and CV_IDEAS_GROUP_UNLOCK "Free Slot". EU4 centres each line with
			// its trailing space, so the second line sits half a space left of the first.
			const auto loc = [&](std::string_view key, std::wstring_view fallback) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : std::wstring(fallback);
			};
			const auto unlock_text = loc("CV_IDEAS_UNLOCK_ADM_LEVEL", L"Unlocked at\n$NAME$ "), free_text = loc("CV_IDEAS_GROUP_UNLOCK", L"Free Slot");
			double allowed = 0;
			size_t slot = 0;
			for(size_t level = 0; level < adm.size() && slot < 8; ++level)
				for(auto const& [name, value] : adm[level].modifiers) {
					if(name != "allowed_idea_groups") continue;
					allowed = std::max(allowed, value); // each level states the running total
					while(slot < 8 && double(slot) < allowed - 1e-9) {
						const bool open = nation.technology_group.size() && nation.tech[0] < adm.size() && level <= nation.tech[0];
						tech_values.emplace_back("idea_slot_" + std::to_string(slot + 1) + "_free", open ? std::wstring(L"yes") : std::wstring{});
						tech_values.emplace_back("idea_slot_" + std::to_string(slot + 1), open ? free_text : [&] {
							auto text = unlock_text;
							if(const auto at = text.find(L"$NAME$"); at != text.npos)
								text.replace(at, 6, adm[level].name + L" (" + std::to_wstring(level) + L")");
							return text;
						}());
						++slot;
					}
				}
		}
		// Chosen idea groups (eu4_preview_ideas.hpp): the slot names the group and the ideas taken; its tooltip names the
		// next idea and its cost. The next open slot's tooltip says a group can be chosen.
		{
			const auto set = [&](std::string const& key, std::wstring text) {
				const auto found = std::ranges::find_if(tech_values, [&](auto const& v) { return v.first == key; });
				if(found != tech_values.end()) found->second = std::move(text);
				else tech_values.emplace_back(key, std::move(text));
			};
			const double idea_cost = preview_idea_cost(catalog, nation);
			static constexpr std::array<wchar_t const*, 3> powers{L"administrative", L"diplomatic", L"military"};
			for(size_t slot = 0; slot < 8; ++slot) {
				const auto slot_number = std::to_string(slot + 1);
				if(slot < nation.idea_choices.size()) {
					auto const& choice = nation.idea_choices[slot];
					auto const& def = catalog.idea_groups[choice.group];
					set("idea_slot_" + slot_number, def.name + L"\n" + std::to_wstring(choice.taken) + L" / " + std::to_wstring(def.idea_modifiers.size()));
					set("idea_slot_" + slot_number + "_free", L"yes");
					set("idea_slot_" + slot_number + "_chosen", L"yes");
					set("idea_slot_" + slot_number + "_abandon_tip", L"Abandon " + def.name + L": refunds " + std::to_wstring(int(std::floor(40.0 * choice.taken))) + L" " +
						powers[def.category] + L" power (10% of 400 an idea taken); national ideas lock again below one per 3 ideas.");
					set("idea_slot_" + slot_number + "_tip", choice.taken < def.idea_names.size() ?
						L"Next idea: " + def.idea_names[choice.taken] + L" (" + std::to_wstring(int(idea_cost)) + L" " + powers[def.category] + L" power)\n" + def.idea_effects[choice.taken] :
						L"All ideas taken. Bonus:\n" + def.bonus_effect);
				} else if(slot == nation.idea_choices.size() && slot < preview_idea_slots(catalog, nation))
					set("idea_slot_" + slot_number + "_tip", L"Choose an idea group for this slot.");
				else set("idea_slot_" + slot_number + "_tip", L"Not open yet.");
			}
		}
		// EU4's technology view shows what the technologies add, not the country's base values (combat width +5,
		// not 20), except military tactics, which it shows whole. Formats follow the live view: plain percentages
		// for efficiencies, signed ones for maintenance, maneuver and supply, two signed decimals for morale and
		// unit fire/shock, signed integers for widths, plain integers otherwise.
		enum class tech_format { percent, signed_percent, signed_decimal, decimal, signed_integer, integer };
		const auto format_of = [](std::string_view key) {
			if(key == "naval_maintenance" || key == "maneuver_value" || key == "supply_limit") return tech_format::signed_percent;
			if(key.ends_with("efficiency") || key.ends_with("_modifier")) return tech_format::percent;
			if(key.ends_with("morale") || key.ends_with("_fire") || key.ends_with("_shock")) return tech_format::signed_decimal;
			if(key == "military_tactics") return tech_format::decimal;
			if(key.ends_with("width")) return tech_format::signed_integer;
			return tech_format::integer;
		};
		for(auto const& [tree, key] : tech_stats) {
			auto const& levels = catalog.technologies[tree];
			double total = 0;
			if(key == "military_tactics") {
				// No installed file sets the base; EU4's engine starts every country at 0.5, which its technology
				// view shows at military technology 3 (live capture, 1.37.5) before the first tactics level.
				const auto base = catalog.country_base_values.find(std::string(key));
				total = base != catalog.country_base_values.end() ? base->second : 0.5;
			}
			const unsigned tech_level = nation.tech[tree];
			for(size_t i = 0; i <= tech_level && i < levels.size(); ++i)
				for(auto const& [name, value] : levels[i].modifiers)
					if(name == key) total += value;
			std::wstring shown;
			if(tech_level < levels.size() && nation.technology_group.size()) {
				wchar_t buffer[32];
				switch(format_of(key)) {
				case tech_format::percent: std::swprintf(buffer, 32, L"%.0f%%", total * 100); break;
				case tech_format::signed_percent: std::swprintf(buffer, 32, L"%+.0f%%", total * 100); break;
				case tech_format::signed_decimal: std::swprintf(buffer, 32, L"%+.2f", total); break;
				case tech_format::signed_integer: std::swprintf(buffer, 32, L"%+.0f", total); break;
				case tech_format::integer: std::swprintf(buffer, 32, L"%.0f", total); break;
				case tech_format::decimal:
					std::swprintf(buffer, 32, L"%.2f", total);
					break;
				}
				shown = buffer;
				if(format_of(key) == tech_format::decimal) {
					while(shown.back() == L'0') shown.pop_back();
					if(shown.back() == L'.') shown.pop_back();
				}
			}
			tech_values.emplace_back("tech_" + std::string(key), std::move(shown));
		}
		// Repeated lists. countries: owned countries in label order with the selection marked; relations,
		// wars, leaders: the inspected realm's start-date records split into kind and name; provinces:
		// the inspected realm's land provinces by development.
		auto const& records = catalog.management.at(subject);
		// The leaders the military view lists: the registry's living leaders and any still in command
		// (preview_leader_listed); a row's argument is the registry index, one-based.
		std::vector<int> leader_rows;
		for(size_t l = 0; l < records.leaders.size() && l < records.leader_frames.size(); ++l)
			if(preview_leader_listed(catalog, unsigned(subject), l)) leader_rows.push_back(int(l));
		if(owned_cache_country != subject || owned_cache_size != catalog.owners.size()) {
			owned_cache.clear();
			for(size_t id = 1; id < catalog.owners.size() && id < catalog.province_profiles.size(); ++id)
				if(catalog.owners[id] == subject && catalog.province_profiles[id].kind == preview_province_kind::land)
					owned_cache.push_back(uint16_t(id));
			std::ranges::stable_sort(owned_cache, std::greater{}, [&](uint16_t id) {
				auto const& d = catalog.province_profiles[id].development;
				return d[0] + d[1] + d[2];
			});
			owned_cache_country = subject;
			owned_cache_size = catalog.owners.size();
		}
		const auto record_list = [&](std::string_view list) -> std::vector<std::wstring> const* {
			if(list == "relations") return &records.relations;
			if(list == "wars") return &records.wars;
			if(list == "leaders") return &records.leaders;
			return nullptr;
		};
		if(ledger_cache.empty()) {
			for(unsigned i = 1; i < catalog.countries.size(); ++i)
				if(catalog.countries[i].owned) ledger_cache.push_back(i);
			std::ranges::stable_sort(ledger_cache, std::greater{}, [&](unsigned i) { return catalog.countries[i].total_development; });
		}
		const std::wstring ledger_count = std::to_wstring(ledger_cache.size());
		// "Provinces of Interest" (the diplomacy feedback tab for the player's own country, FUN_140efa000): the viewed country's
		// cores another country owns, in the order its core list holds them (catalog.core_order).
		const auto interest_provinces = [&] {
			std::vector<uint16_t> provinces;
			if(diplomacy_country() < catalog.core_order.size())
				for(const auto p : catalog.core_order[diplomacy_country()])
					if(p < catalog.owners.size() && catalog.owners[p] != diplomacy_country()) provinces.push_back(p);
			return provinces;
		};
		// The ships still afloat on one side of the selected army's naval battle (the battle window's ship lists).
		const auto battle_ships = [&](bool attacker) {
			std::vector<preview_regiment const*> ships;
			if(selected_army < 0 || size_t(selected_army) >= catalog.armies.size()) return ships;
			const auto battle = catalog.armies[size_t(selected_army)].battle;
			if(battle >= catalog.battles.size() || !catalog.battles[battle].naval) return ships;
			auto const& side = attacker ? catalog.battles[battle].attacker : catalog.battles[battle].defender;
			for(const auto a : side.armies)
				for(auto const& unit : catalog.armies[a].units) if(unit.strength > .001f) ships.push_back(&unit);
			return ships;
		};
		repeat_row_height = [&](std::string_view list, size_t row) -> int {
			if(list == "reform_view") return row < reform_view_rows.size() ? reform_view_rows[row].height : 0;
			return 0;
		};
		repeat_count = [&](std::string_view list) -> size_t {
			if(list == "great_projects") return great_project_rows.size();
			if(list == "war_icons") return war_icon_rows.size();
			if(list == "declare_war_cbs") return declare_war_cbs.size();
			if(list == "declare_war_allies") return declare_war_allies.size();
			if(list == "declare_war_enemies") return declare_war_enemies.size();
			if(list == "war_overview_us") return war_overview_rows[0].size();
			if(list == "parliament_seats") return parliament_seat_rows.size();
			if(list == "parliament_issues") return parliament_issue_rows.size();
			if(list == "war_overview_them") return war_overview_rows[1].size();
			if(list == "countries") return rows.size();
			if(list == "merchant_transit") return merchant_node && merchant_node < catalog.trade_outgoing.size() ? catalog.trade_outgoing[merchant_node].size() : 0u;
			if(list == "bookmarks") return catalog.bookmarks.size();
			if(list == "bookmark_countries") return catalog.bookmark_countries.size();
			if(list == "provinces") return owned_cache.size();
			if(list == "ideas") return nation.ideas.size();
			if(list == "missions") return nation.mission_rows;
			if(list == "nations") return ledger_cache.size();
			if(list == "regiments" || list == "reorg_left" || list == "reorg_right") {
				const int shown = list == "regiments" ? selected_army : !reorg_open ? -1 : list == "reorg_left" ? reorg_left : reorg_right;
				return shown >= 0 && size_t(shown) < catalog.armies.size() ? catalog.armies[size_t(shown)].units.size() : 0;
			}
			if(list == "battle_attacker_ships" || list == "battle_defender_ships") return battle_ships(list == "battle_attacker_ships").size();
			if(list == "subjects") return nation.subjects.size();
			if(list == "decisions") return decision_rows.size();
			if(list == "religion_others") return religion_other_rows.size();
			if(list == "religion_modifiers") return religion_modifiers ? religion_modifiers->size() : 0;
			if(list == "trade_nodes") return trade_nodes.size();
			if(list == "accepted_cultures") return nation.accepted_cultures.size();
			if(list == "estates") return nation.estates.size();
			if(list == "other_cultures") return nation.other_cultures.size();
			if(list == "diplomacy_rows") return diplomacy_rows_live.size();
			if(list == "diplomacy_actions") return diplomacy_action_rows.size();
			if(list == "diplomacy_opinions") return diplomacy_opinion_rows.size();
			if(list == "great_powers") return great_powers_open ? great_power_rows(catalog).size() : 0u;
			if(list == "diplomacy_interest") return interest_provinces().size();
			if(list == "peace_provinces") return peace_rows.size();
			if(list == "event_options") return event_option_rows.size();
			if(list == "advisor_pool") return court_pool_country && court_pool_country < catalog.countries.size() ? catalog.countries[court_pool_country].advisor_pool.size() : 0u;
			if(list.starts_with("idea_groups_")) return idea_select_open ? idea_select_category(list).size() : 0u;
			if(list == "policies_select") return policy_select_rows.size();
			if(list == "leaders_select") return leader_select_rows.size();
			if(list == "build_options") return build_open ? build_rows.size() : 0u;
			if(list == "reform_options") return reform_open ? reform_rows.size() : 0u;
			if(list == "reform_view") return reform_open ? reform_view_rows.size() : 0u;
			if(list == "state_provinces") return area_view_open ? state_province_rows.size() : 0u;
			if(list == "leaders") return leader_rows.size();
			if(const auto* items = record_list(list)) return items->size();
			return 0;
		};
		repeat_id = [&](std::string_view list, size_t row) -> unsigned {
			if(list == "great_projects") return unsigned(row) + 1; // the project's place in the province's list, one-based
			if(list == "war_icons") return row < war_icon_rows.size() ? war_icon_rows[row].enemy : 0u;
			if(list == "war_overview_us" || list == "war_overview_them") {
				auto const& side = war_overview_rows[list == "war_overview_them" ? 1 : 0];
				return row < side.size() ? side[row].country : 0u;
			}
			if(list == "declare_war_cbs") return unsigned(row) + 1; // 0 is No Casus Belli
			if(list == "parliament_seats") return row < parliament_seat_rows.size() ? unsigned(parliament_seat_rows[row]) : 0u;
			if(list == "parliament_issues") return unsigned(row) + 1; // the issue's place in parliament_issue_rows, one-based
			if(list == "declare_war_allies") return row < declare_war_allies.size() ? declare_war_allies[row] : 0u;
			if(list == "declare_war_enemies") return row < declare_war_enemies.size() ? declare_war_enemies[row] : 0u;
			if(list == "countries") return row < rows.size() ? rows[row] : 0;
			if(list == "bookmark_countries") return row < catalog.bookmark_countries.size() ? catalog.bookmark_countries[row].id : 0u;
			if(list.starts_with("idea_groups_")) { auto const& rows_of = idea_select_category(list); return row < rows_of.size() ? unsigned(rows_of[row]) + 1 : 0u; }
			// A policy row's argument is its index in catalog.policies, one-based.
			if(list == "policies_select") return row < policy_select_rows.size() ? unsigned(policy_select_rows[row]) + 1 : 0u;
			// A leader row's argument is its index in catalog.management[player].leaders, one-based.
			if(list == "leaders_select") return row < leader_select_rows.size() ? unsigned(leader_select_rows[row]) + 1 : 0u;
			if(list == "leaders") return row < leader_rows.size() ? unsigned(leader_rows[row]) + 1 : 0u;
			if(list == "trade_nodes") return row < trade_row_nodes.size() ? trade_row_nodes[row] : 0u;
			// A decision row's argument is its index in catalog.decisions, one-based.
			if(list == "decisions") return row < decision_rows.size() ? unsigned(decision_rows[row].first + 1) : 0u;
			if(list == "provinces") return row < owned_cache.size() ? owned_cache[row] : 0;
			// A mission row's id is its row x 8; its buttons add their slot (mercator_argument "row+N").
			if(list == "missions") return unsigned(row) * 8u;
			if(list == "nations") return row < ledger_cache.size() ? ledger_cache[row] : 0;
			// The reorganize window's right list: 1001 and up, so one action moves either way.
			if(list == "reorg_right") return unsigned(row + 1001);
			// A category row's argument is its category, one-based.
			if(list == "reform_view") return row < reform_view_rows.size() ? reform_view_rows[row].option : 0u;
			// A diplomacy category row's argument is its category, an action row's its index in catalog.diplomatic_actions,
			// both one-based (their buttons differ: diplomacy_category and diplomatic_action).
			if(list == "diplomacy_actions") {
				if(row >= diplomacy_action_rows.size()) return 0u;
				auto const& entry = diplomacy_action_rows[row];
				if(entry.action) return entry.index >= 0 ? unsigned(entry.index + 1) : 0u;
				return unsigned(entry.category + 1);
			}
			return unsigned(row + 1);
		};
		repeat_field = [&catalog, country, subject, nation_country, &record_list, &records, &nation, &trade_nodes, &decision_rows, &religion_other_rows, &religion_modifiers, home_node, battle_ships, this,
			culture_state_development, state_core_development, accepted_order, other_order, interest_provinces, &leader_rows](std::string_view list, size_t row, std::string_view field) -> std::wstring {
			if(list == "declare_war_cbs") {
				if(row >= declare_war_cbs.size()) return {};
				auto const& key = declare_war_cbs[row];
				const auto text = [&](std::string const& k) {
					const auto found = catalog.event_texts.find(k);
					return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(k);
				};
				if(field == "row_name") return text(key);
				if(field == "row_icon") return simple_fs::utf8_to_native("GFX_" + key);
				if(field == "row_frame") return key == declare_war_cb ? L"2" : L"1";
				if(field == "row_tip") return text(key + "_desc");
				return {};
			}
			if(list == "declare_war_allies" || list == "declare_war_enemies") {
				auto const& side = list == "declare_war_allies" ? declare_war_allies : declare_war_enemies;
				if(row >= side.size()) return {};
				if(field == "row_tag") return simple_fs::utf8_to_native(catalog.countries[side[row]].tag);
				if(field == "row_name") return catalog.countries[side[row]].name;
				return {};
			}
			if(list == "parliament_seats") {
				if(row >= parliament_seat_rows.size()) return {};
				if(field == "row_name") return catalog.province_name(parliament_seat_rows[row]);
				if(field.starts_with("row_bribe")) {
					const auto found = catalog.parliaments.find(unsigned(campaign_country));
					if(found == catalog.parliaments.end() || found->second.issue.empty()) return {};
					auto const& state = found->second;
					const auto seat = std::ranges::find(state.backing, parliament_seat_rows[row], &std::pair<uint16_t, bool>::first);
					const size_t at = size_t(seat - state.backing.begin());
					if(seat == state.backing.end() || seat->second || at >= state.bribes.size() || state.bribes[at] < 0) return {};
					if(field == "row_bribe_shown") return L"yes";
					if(field == "row_bribe_name") return catalog.parliament_bribes[size_t(state.bribes[at])].name;
					if(field == "row_bribe_tooltip") return preview_parliament_bribe_text(catalog, unsigned(campaign_country), state.bribes[at], catalog.province_name(parliament_seat_rows[row]));
					return {};
				}
				if(field == "row_color") // FUN_1412c28a0: NGui PARLIAMENT_SEAT_COLOR
					return std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_SEAT_COLOR_R", 60))) + L"," + std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_SEAT_COLOR_G", 117))) +
						L"," + std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_SEAT_COLOR_B", 165)));
				return {};
			}
			if(list == "parliament_issues") {
				if(row >= parliament_issue_rows.size()) return {};
				const auto* issue = preview_parliament_issue(catalog, parliament_issue_rows[row]);
				if(!issue) return {};
				if(field == "row_name") return issue->title;
				if(field == "row_color") // NGui PARLIAMENT_DEBATE_COLOR (read with the seat colour; its use on this banner is assumed)
					return std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_DEBATE_COLOR_R", 60))) + L"," + std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_DEBATE_COLOR_G", 117))) +
						L"," + std::to_wstring(int(catalog.defines.get("NGui.PARLIAMENT_DEBATE_COLOR_B", 165)));
				if(field == "row_effect") {
					const auto found = catalog.modifier_texts.find("parliament_issue_" + issue->key);
					return found != catalog.modifier_texts.end() ? found->second.second : std::wstring{};
				}
				return {};
			}
			if(list == "war_overview_us" || list == "war_overview_them") {
				auto const& side = war_overview_rows[list == "war_overview_them" ? 1 : 0];
				if(row >= side.size()) return {};
				auto const& r = side[row];
				if(field == "row_tag") return simple_fs::utf8_to_native(catalog.countries[r.country].tag);
				if(field == "row_name") return catalog.countries[r.country].name;
				if(field == "row_leader") return r.leader ? L"yes" : L"";
				if(field == "row_enthusiasm") return r.enthusiasm;
				if(field == "row_exhaustion") return r.exhaustion;
				if(field == "row_stability") return r.stability;
				if(field == "row_economy") return r.economy;
				if(field == "row_participation") return L"-";
				return {};
			}
			if(list == "war_icons") {
				if(row >= war_icon_rows.size()) return {};
				auto const& w = war_icon_rows[row];
				if(field == "row_tag") return simple_fs::utf8_to_native(catalog.countries[w.enemy].tag);
				if(field == "row_progress") return std::to_wstring(w.score) + L"%";
				if(field == "row_enthusiasm") return simple_fs::utf8_to_native(w.enthusiasm);
				if(field == "row_tip") return w.tip;
				return {};
			}
			if(list == "great_projects") {
				if(row >= great_project_rows.size()) return {};
				for(auto const& [k, v] : great_project_rows[row]) if(k == field) return v;
				return {};
			}
			if(list == "advisor_pool") {
				if(!court_pool_country || court_pool_country >= catalog.countries.size()) return {};
				auto const& nation_of = catalog.countries[court_pool_country];
				if(row >= nation_of.advisor_pool.size()) return {};
				auto const& a = nation_of.advisor_pool[row];
				const auto* t = preview_advisor_type(catalog, a.type);
				if(field == "row_label") return a.name + L", " + (t ? t->name : simple_fs::utf8_to_native(a.type)) + L" (" + std::to_wstring(a.skill) + L")";
				if(field == "row_value") {
					wchar_t salary[32];
					std::swprintf(salary, 32, L"%.2f", preview_advisor_salary(catalog, nation_of, a, event_year));
					return std::wstring(salary) + L" a month";
				}
				if(field == "row_tooltip") return t ? t->name + L"\n" + t->effect + L"\n+" + std::to_wstring(a.skill) + L" power a month" : std::wstring{};
				return {};
			}
			if(list == "reform_view") {
				if(row >= reform_view_rows.size()) return {};
				auto const& entry = reform_view_rows[row];
				if(field == "row_label") return entry.label;
				if(field == "row_value") return entry.value;
				if(field == "row_tooltip") return entry.tooltip;
				if(field == "row_heading") return entry.heading ? std::wstring(L"yes") : std::wstring{};
				if(field == "row_option") return entry.heading ? std::wstring{} : std::wstring(L"yes");
				if(field == "row_description") return entry.description;
				// row_icon_K, row_icon_K_shown, row_icon_K_enabled, row_icon_K_taken, row_icon_K_tooltip (K = 1-16), and the
				// taken reform's row_modifier_K_icon / row_modifier_K_desc (K = 1-6).
				if(field.starts_with("row_icon_") || field.starts_with("row_modifier_")) {
					const bool modifier = field.starts_with("row_modifier_");
					auto rest = field.substr(modifier ? 13 : 9);
					size_t k = 0, digits = 0;
					while(digits < rest.size() && rest[digits] >= '0' && rest[digits] <= '9') k = k * 10 + size_t(rest[digits++] - '0');
					if(!digits || k == 0) return {};
					rest = rest.substr(digits);
					if(modifier) {
						if(k > entry.modifiers.size()) return {};
						return rest == "_icon" ? entry.modifiers[k - 1].first : rest == "_desc" ? entry.modifiers[k - 1].second : std::wstring{};
					}
					if(k > entry.icons.size()) return {};
					auto const& icon = entry.icons[k - 1];
					if(rest.empty()) return icon.sprite;
					if(rest == "_shown") return L"yes";
					if(rest == "_enabled") return icon.enabled ? std::wstring(L"yes") : std::wstring{};
					if(rest == "_taken") return icon.taken ? std::wstring(L"yes") : std::wstring{};
					if(rest == "_tooltip") return icon.tooltip;
				}
				return {};
			}
			if(list == "reform_options") {
				if(row >= reform_rows.size()) return {};
				auto const& [key, can] = reform_rows[row];
				const auto found = catalog.reform_data_by_key.find(key);
				const std::wstring name = found != catalog.reform_data_by_key.end() && !found->second.name.empty() ? found->second.name : simple_fs::utf8_to_native(key);
				if(field == "row_label") return name;
				if(field == "row_value") return can ? std::wstring{} : std::wstring(L"requirements not met");
				if(field == "row_tooltip") return name + (found != catalog.reform_data_by_key.end() ? L"\n" + found->second.effect : std::wstring{});
				return {};
			}
			if(list == "build_options") {
				if(row >= build_rows.size()) return {};
				auto const& def = catalog.building_defs[build_rows[row]];
				if(field == "row_label") return def.name;
				if(field == "row_value") return std::to_wstring(int(preview_building_cost(catalog, campaign_country, build_rows[row], build_province))) + L" ducats, " +
					std::to_wstring(preview_building_months(catalog, campaign_country, build_rows[row], build_province)) + L" months";
				if(field == "row_tooltip") return def.name + L"\n" + def.effect;
				return {};
			}
			if(list == "leaders_select") {
				// unitpanel_sub.gui leader_entry; the tooltip as FUN_14145ddb0: LEADER, the unit it leads
				// (LEADER_ASSIGNED_TO_UNIT), a refusal (FUN_140862a70), then SELECT_LEADER.
				if(row >= leader_select_rows.size() || campaign_country >= catalog.management.size()) return {};
				const int leader = leader_select_rows[row];
				auto const& record = catalog.management[campaign_country];
				const auto loc = [&](std::string_view key) {
					const auto found = catalog.event_texts.find(std::string(key));
					return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
				};
				const size_t from = preview_leader_army(catalog, campaign_country, leader);
				const auto refusal = preview_leader_reassign_refusal(catalog, campaign_country, leader);
				if(field == "row_name") {
					std::wstring_view name = record.leaders[size_t(leader)];
					const auto at = name.find(L" \u00b7 ");
					return std::wstring(at == name.npos ? name : name.substr(at + 3));
				}
				static constexpr std::array<std::string_view, 5> frame_fields{
					"row_leader_type", "row_leader_fire", "row_leader_shock", "row_leader_maneuver", "row_leader_siege"};
				for(size_t i = 0; i < frame_fields.size(); ++i)
					if(field == frame_fields[i]) return std::to_wstring(record.leader_frames[size_t(leader)][i]);
				if(field == "row_allowed") return refusal.empty() ? L"yes" : L"";
				if(field == "row_tooltip") {
					std::wstring text = loc("LEADER");
					if(from != SIZE_MAX) {
						auto assigned = loc("LEADER_ASSIGNED_TO_UNIT");
						if(const auto at = assigned.find(L"$NAME$"); at != assigned.npos) assigned.replace(at, 6, catalog.armies[from].name);
						text += L"\n" + assigned;
					}
					if(!refusal.empty()) text += L"\n" + loc(refusal);
					return text + L"\n\n" + loc("SELECT_LEADER");
				}
				return {};
			}
			if(list == "policies_select") {
				if(row >= policy_select_rows.size()) return {};
				auto const& policy = catalog.policies[policy_select_rows[row]];
				const auto refusal = preview_policy_refusal(catalog, campaign_country, policy_select_rows[row], event_year);
				if(field == "row_label") return policy.title;
				if(field == "row_allowed") return refusal.empty() ? L"yes" : L"";
				if(field == "row_tooltip") {
					std::wstring text = policy.title + L"\n" + policy.effect_text;
					if(!refusal.empty()) {
						const auto found = catalog.event_texts.find(std::string(refusal));
						text += L"\n" + (found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(refusal));
						if(policy.allow) text += L"\n" + preview_policy_requirements(catalog, policy_select_rows[row], campaign_country, event_year);
					}
					return text;
				}
				return {};
			}
			if(list.starts_with("idea_groups_")) {
				const auto rows_of = idea_select_category(list);
				if(row >= rows_of.size()) return {};
				auto const& def = catalog.idea_groups[rows_of[row]];
				static constexpr std::array<wchar_t const*, 3> categories{L"Administrative", L"Diplomatic", L"Military"};
				if(field == "row_label") return def.name;
				if(field == "row_category") return std::wstring(categories[def.category]);
				if(field == "row_tooltip") {
					std::wstring text = def.name;
					for(size_t k = 0; k < def.idea_names.size(); ++k) text += L"\n" + def.idea_names[k] + L": " + def.idea_effects[k];
					return text + L"\nBonus: " + def.bonus_effect;
				}
				return {};
			}
			if(list == "event_options") {
				if(field == "row_label" && row < event_option_rows.size()) return event_option_rows[row];
				if(field == "row_tooltip" && row < event_option_tooltips.size()) return event_option_tooltips[row];
				return {};
			}
			if(list == "peace_provinces") {
				if(row >= peace_rows.size()) return {};
				std::vector<std::wstring> parts;
				for(size_t from = 0;;) {
					const auto at = peace_rows[row].find(L'	', from);
					parts.push_back(peace_rows[row].substr(from, at == std::wstring::npos ? std::wstring::npos : at - from));
					if(at == std::wstring::npos) break;
					from = at + 1;
				}
				const auto part = [&](size_t k) { return k < parts.size() ? parts[k] : std::wstring{}; };
				if(field == "row_label") return part(0);
				if(field == "row_value") return part(1);
				if(field == "row_dip") return part(2);
				if(field == "row_prestige") return part(3);
				if(field == "row_overex") return part(4);
				// GFX_peace_list_button: frame 1 normal, frame 3 ticked.
				if(field == "row_frame") return row < peace_row_provinces.size() &&
					std::ranges::find(peace_selected, peace_row_provinces[row]) != peace_selected.end() ? std::wstring(L"3") : std::wstring(L"1");
				return {};
			}
			if(list == "diplomacy_actions") {
				if(row >= diplomacy_action_rows.size()) return {};
				auto const& entry = diplomacy_action_rows[row];
				const bool category_row = !entry.action && entry.category >= 0;
				if(field == "row_label") return entry.label;
				if(field == "row_icon") return simple_fs::utf8_to_native(entry.sprite);
				if(field == "row_heading") return entry.action ? std::wstring{} : L"yes";
				if(field == "row_category") return category_row ? L"yes" : std::wstring{};
				if(field == "row_entry") return entry.action ? L"yes" : std::wstring{};
				if(field == "row_expand") return category_row ? (diplomacy_open_categories[unsigned(entry.category)] ? L"2" : L"1") : std::wstring{};
				return {};
			}
			if(list == "diplomacy_interest") {
				const auto provinces = interest_provinces();
				if(row >= provinces.size() || field != "row_name") return {};
				return provinces[row] < catalog.names.size() ? catalog.names[provinces[row]] : std::wstring{};
			}
			if(list == "great_powers") {
				// gp_entry (FUN_141152800): rank as a number and its ordinal suffix (FUN_14171f690: ST, ND, RD, else TH, 11-13
				// TH), "~" off the list; the name; rating (country +0x2298) and development (FUN_1407cf0c0) / 1000 as whole
				// numbers; "tech", the count of embraced institutions (non-zero entries of country +0xc68).
				const auto listed = great_power_rows(catalog);
				if(row >= listed.size()) return {};
				const unsigned id = listed[row];
				auto const& c = catalog.countries[id];
				if(field == "row_tag") return simple_fs::utf8_to_native(c.tag);
				if(field == "row_name") return c.name;
				if(field == "row_rank") {
					const auto at = std::ranges::find(catalog.great_powers, id);
					if(at == catalog.great_powers.end()) return L"~";
					const int rank = int(at - catalog.great_powers.begin()) + 1, last = rank % 10;
					char const* suffix = rank % 100 - last == 10 ? "TH" : last == 1 ? "ST" : last == 2 ? "ND" : last == 3 ? "RD" : "TH";
					return std::to_wstring(rank) + preview_loc_or(catalog, suffix, simple_fs::utf8_to_native(suffix));
				}
				if(field == "row_rating") return std::to_wstring((long long)preview_great_power_score(catalog, id));
				if(field == "row_development") {
					double d = 0;
					for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
						if(catalog.owners[p] == id) { auto const& v = catalog.province_profiles[p].development; d += v[0] + v[1] + v[2]; }
					return std::to_wstring((long long)d);
				}
				if(field == "row_tech") {
					size_t embraced = 0;
					for(size_t i = 0; i < catalog.institution_spawned.size() && i < catalog.institution_keys.size(); ++i)
						if(std::ranges::find(c.institutions, catalog.institution_keys[i]) != c.institutions.end()) ++embraced;
					return std::to_wstring(embraced);
				}
				return {};
			}
			if(list == "diplomacy_opinions") {
				if(row >= diplomacy_opinion_rows.size()) return {};
				auto const& entry = diplomacy_opinion_rows[row];
				// Above zero green, otherwise red, as EU4's day-zero list shows them.
				const auto opinion = [](int v) {
					return std::wstring(v > 0 ? L"\u00a7G+" : L"\u00a7R") + std::to_wstring(v) + L"\u00a7!";
				};
				if(field == "row_tag") return simple_fs::utf8_to_native(catalog.countries[entry.country].tag);
				if(field == "row_name") return catalog.countries[entry.country].name;
				if(field == "row_theirs") return opinion(entry.theirs);
				if(field == "row_ours") return opinion(entry.ours);
				return {};
			}
			if(list == "diplomacy_rows") {
				auto const& rows_here = diplomacy_rows_live;
				if(row >= rows_here.size()) return {};
				auto const& entry = rows_here[row];
				if(field == "row_sprite") return simple_fs::utf8_to_native(entry.sprite);
				if(field == "row_label") return entry.label;
				if(field.starts_with("row_flag_") && !field.ends_with("_offset")) {
					unsigned slot = 0;
					for(const auto c : field.substr(9)) slot = slot * 10 + unsigned(c - '0');
					if(!slot || slot > entry.countries.size()) return {};
					const auto id = entry.countries[slot - 1];
					return id < catalog.countries.size() ? simple_fs::utf8_to_native(catalog.countries[id].tag) : std::wstring{};
				}
				// Items in the row's OverlappingElementsBox (x 30, 190 wide): shielditem 28 wide, shieldprogressitem 32 wide with
				// its shield 1 px lower, each one pixel past the last (05_country_tab_2: 29 and 33 apart). A row too long for the
				// box is squeezed to fit; that spacing is not traced.
				if(field.starts_with("row_flag_") && field.ends_with("_offset")) {
					unsigned slot = 0;
					for(const auto c : field.substr(9)) { if(c < '0' || c > '9') break; slot = slot * 10 + unsigned(c - '0'); }
					if(!slot || slot > entry.countries.size()) return {};
					const int width = entry.progress ? 32 : 28, count = int(std::min<size_t>(entry.countries.size(), 7));
					if(!campaign_country) {
						// The country selection's rows squeeze into 123 px with a fractional pitch (fe_lobby_fra.png: France's five
						// appanage shields at 0, 23, 46, 68 and 91, measured).
						const double lobby_pitch = count > 1 ? std::min(double(width + 1), double(123 - width) / double(count - 1)) : 0.0;
						return std::to_wstring(int(std::lround(double(slot - 1) * lobby_pitch))) + L"," + (entry.progress ? L"1" : L"0");
					}
					int pitch = width + 1;
					if(count > 1 && (count - 1) * pitch + width > 190) pitch = (190 - width) / (count - 1);
					return std::to_wstring(int(slot - 1) * pitch) + L"," + (entry.progress ? L"1" : L"0");
				}
				if(field == "row_more") return entry.countries.size() > 7 ? L"+" + std::to_wstring(entry.countries.size() - 7) : std::wstring{};
				return {};
			}
			if(list == "estates") {
				if(row >= nation.estates.size()) return {};
				if(field == "row_name") return nation.estates[row].first;
				if(field == "row_icon") return std::to_wstring(nation.estates[row].second);
				auto const& d = catalog.defines;
				const auto whole_percent = [](double v, const wchar_t* colour) {
					// FUN_14071cab0 / FUN_14071c7e0: the thousandths / 1000 toward zero, "-" before a negative, then "%§!".
					const long long t = std::llround(v * 1000.0);
					return std::wstring(colour) + (t < 0 ? L"-" : L"") + std::to_wstring(std::llabs(t) / 1000) + L"%\u00a7!";
				};
				const std::string key = row < nation.estate_keys.size() ? nation.estate_keys[row] : std::string{};
				const double loyalty = row < nation.estate_loyalty.size() ? nation.estate_loyalty[row] : 0.0;
				const double influence = row < nation.estate_influence.size() ? nation.estate_influence[row] : 0.0;
				// Loyalty (FUN_14071cab0): §R below ESTATE_ANGRY_THRESHOLD, §Y below ESTATE_HAPPY_THRESHOLD, else §G.
				if(field == "row_loyalty")
					return whole_percent(loyalty, loyalty < d.get("NCountry.ESTATE_ANGRY_THRESHOLD", 30.0) ? L"\u00a7R" :
						loyalty < d.get("NCountry.ESTATE_HAPPY_THRESHOLD", 60.0) ? L"\u00a7Y" : L"\u00a7G");
				// Influence (FUN_14071c7e0): clamped to 0-100, §Y below ESTATE_DANGER_THRESHOLD, else §R.
				if(field == "row_influence") {
					const double shown = std::clamp(influence, 0.0, 100.0);
					return whole_percent(shown, shown < d.get("NCountry.ESTATE_DANGER_THRESHOLD", 100.0) ? L"\u00a7Y" : L"\u00a7R");
				}
				// Privileges held, in definition order (eu4.exe keeps them in a map by privilege id).
				std::vector<preview_catalog::privilege_def const*> held;
				for(auto const& def : catalog.privilege_defs)
					if(def.estate == key && std::ranges::find(nation.privilege_keys, def.key) != nation.privilege_keys.end()) held.push_back(&def);
				// PRIVILEGES_COUNT "$NUM$ / $MAX$" (FUN_140f2af60); the maximum (FUN_14071e9b0) is ESTATE_PRIVILEGES_MAX_CONCURRENT
				// + all_estate_possible_privileges + the estate's own <estate>_privilege_slots.
				const std::string short_key = key.starts_with("estate_") ? key.substr(7) : key;
				const long long most = std::llround(d.get("NCountry.ESTATE_PRIVILEGES_MAX_CONCURRENT", 6.0) +
					preview_country_modifier(nation, "all_estate_possible_privileges") + preview_country_modifier(nation, short_key + "_privilege_slots"));
				if(field == "row_privileges") return std::to_wstring(held.size()) + L" / " + std::to_wstring(most);
				// privileges_list (FUN_140f2a250): each privilege held, then one empty slot while fewer than the maximum.
				if(field.starts_with("row_privilege_")) {
					const size_t slot = size_t(field[14] - '1');
					const bool icon = field.ends_with("_icon"), name = field.ends_with("_name"), revocable = field.ends_with("_revocable");
					const size_t slots = held.size() + (std::cmp_less(held.size(), most) ? 1 : 0);
					if(slot >= slots) return {};
					if(slot >= held.size()) return icon || name ? std::wstring{} : L"yes";
					// FUN_140f26b30: a held privilege's buttons are disabled (drawn grey) unless it may be revoked (FUN_14071f430).
					if(revocable) return preview_can_revoke_privilege(catalog, nation_country, *held[slot]) ? L"yes" : L"";
					if(icon) return simple_fs::utf8_to_native(held[slot]->icon);
					if(name) {
						const auto text = catalog.event_texts.find(held[slot]->key);
						return text != catalog.event_texts.end() && !text->second.empty() ? text->second : simple_fs::utf8_to_native(held[slot]->key);
					}
					return L"yes";
				}
				// modifier_icon_1-3 / modifier_desc_1-3: the loyalty tier's country modifier, scaled by influence.
				if(field.starts_with("row_effect_")) {
					const size_t slot = size_t(field[11] - '1');
					const auto defs = catalog.estate_country_modifiers.find(key);
					if(defs == catalog.estate_country_modifiers.end()) return {};
					const auto lines = preview_estate_modifier_lines(catalog, nation, defs->second[preview_estate_loyalty_tier(catalog, loyalty)],
						preview_estate_influence_scale(catalog, influence));
					if(slot >= lines.size() || slot >= 3) return {};
					return field.ends_with("_icon") ? lines[slot].first : lines[slot].second;
				}
				return {};
			}
			if(list == "accepted_cultures" || list == "other_cultures") {
				const bool accepted_list = list == "accepted_cultures";
				auto const& shares = accepted_list ? nation.accepted_cultures : nation.other_cultures;
				auto const& order = accepted_list ? accepted_order : other_order;
				if(row >= shares.size() || row >= order.size()) return {};
				const size_t index = order[row];
				auto const& share = shares[index];
				const auto found = culture_state_development.find(share.name);
				const int64_t development = found == culture_state_development.end() ? 0 : found->second.second;
				// Acceptance (FUN_140f2e010): the primary culture (the first accepted entry), an accepted culture (the rest of
				// that list, from the history's add_accepted_culture), or a culture of the primary's group; acceptance_level_icon
				// takes frame 1, 2 or 3 and is hidden otherwise. Select shows for an accepted culture, promote for a
				// non-accepted one and demote for an accepted one (frame 1 outside the primary's group, 2 inside it).
				const bool primary = accepted_list && index == 0;
				const bool accepted = accepted_list && index > 0;
				const bool brother = found != culture_state_development.end() && !found->second.first.empty() && !nation.culture_group_key.empty() &&
					catalog.culture_group_of(found->second.first) == nation.culture_group_key;
				const std::wstring primary_name = nation.accepted_cultures.empty() ? std::wstring{} : nation.accepted_cultures.front().name;
				if(field == "row_name") return share.name;
				if(field == "row_development") return std::to_wstring(share.development);
				if(field == "row_provinces") return std::to_wstring(share.provinces);
				if(field == "row_primary") return primary ? L"yes" : L"";
				if(field == "row_share") return state_core_development > 0 ? std::to_wstring(development * 100 / state_core_development) + L"%" : L"-";
				if(field == "row_share_tooltip") return L"The amount of Development in our state Cores that belong to this culture is \u00a7Y" + std::to_wstring(development) +
					L"\u00a7! (\u00a7Y" + std::to_wstring(state_core_development > 0 ? development * 100 / state_core_development : 0) + L"%\u00a7! of total in state Cores).";
				if(field == "row_star") return primary ? L"1" : accepted ? L"2" : brother ? L"3" : L"";
				if(field == "row_star_tooltip") return primary ? share.name + L" is our Primary Culture. It gives us no penalties, and any cultures in the same culture group gives us reduced penalties." :
					accepted ? share.name + L" has been promoted to Accepted status, so it gives us no penalties." :
					brother ? share.name + L" belongs to the same culture group as " + primary_name + L", so it gives us reduced penalties." : std::wstring{};
				if(field == "row_can_select") return accepted ? L"yes" : L"";
				if(field == "row_can_promote") return !accepted_list ? L"yes" : L"";
				if(field == "row_can_demote") return accepted ? L"yes" : L"";
				if(field == "row_demote_frame") return brother ? L"2" : L"1";
				// Promote / demote (preview_promote_culture / preview_demote_culture), for the player's own country: the
				// title, the cost line (ADD_ACCEPTED_CULTURE_COST / REM_ACCEPTED_CULTURE_COST with the demote's unrest), the refusal.
				const bool own = campaign_country && nation_country == unsigned(campaign_country);
				const auto loc = [&](std::string_view k) {
					const auto f = catalog.event_texts.find(std::string(k));
					return f != catalog.event_texts.end() && !f->second.empty() ? f->second : preview_script_text(k);
				};
				const auto put = [](std::wstring text, std::wstring_view name, std::wstring const& v) {
					for(size_t at; (at = text.find(name)) != text.npos;) {
						const size_t close = text.find(L'$', at + 1);
						text.replace(at, close == text.npos ? name.size() : close + 1 - at, v);
					}
					return text;
				};
				if(field == "row_promote_enabled") return own && preview_promote_culture_refusal(catalog, nation_country, share.key).empty() ? L"yes" : L"";
				if(field == "row_demote_enabled") return own && preview_demote_culture_refusal(catalog, nation_country, share.key).empty() ? L"yes" : L"";
				if(field == "row_select_enabled") return own && preview_primary_culture_refusal(catalog, nation_country, share.key).empty() ? L"yes" : L"";
				if(field == "row_select_tooltip") {
					const std::wstring cost = std::to_wstring(int(preview_primary_culture_cost(catalog, nation)));
					std::wstring tip = put(put(loc("SET_PRIMARY_CULTURE_COST"), L"$NAME", share.name), L"$COST", cost);
					if(!own) return tip;
					const auto refusal = preview_primary_culture_refusal(catalog, nation_country, share.key);
					if(refusal.empty() || refusal == "NO_COUNTRY") return tip;
					std::wstring line = loc(refusal);
					line = put(line, L"$NAME", share.name);
					line = put(line, L"$GROUP", nation.culture_group);
					line = put(line, L"$NEED", L"50");
					line = put(line, L"$VAL|", std::to_wstring(int(std::floor(nation.military.power[1]))));
					line = put(line, L"$COST", cost);
					line = put(line, L"$VAL", refusal == "SET_PRIMARY_CULTURE_TOO_WEAK" ? std::to_wstring(preview_culture_state_share(catalog, nation_country, share.key) / 10) : std::to_wstring(int(std::floor(nation.military.power[1]))));
					return tip + L"\n" + line;
				}
				if(field == "row_promote_tooltip" || field == "row_demote_tooltip") {
					const bool promote = field == "row_promote_tooltip";
					const std::wstring cost = std::to_wstring(int(preview_culture_change_cost(catalog, nation, promote)));
					std::wstring tip = loc(promote ? "PROMOTE_CULTURE" : "DEMOTE_CULTURE") + L"\n" +
						put(put(loc(promote ? "ADD_ACCEPTED_CULTURE_COST" : "REM_ACCEPTED_CULTURE_COST"), L"$NAME", share.name), L"$COST", cost);
					if(!promote) {
						double unrest = 0;
						if(const auto m = catalog.named_modifiers.find("accepted_culture_demoted"); m != catalog.named_modifiers.end())
							for(auto const& [k, v] : m->second) if(k == "local_unrest") unrest += v;
						tip += L"\n" + put(put(loc("REM_ACC_CUL_UNREST_HIT"), L"$CULTURE", share.name), L"$VAL", std::to_wstring(int(unrest)));
						tip += L"\n" + put(loc("REM_ACC_CULT_UNREST_DECAY_TIME"), L"$YEARS", std::to_wstring(int(catalog.defines.get("NCountry.PS_REMOVE_ACCEPTED_CULTURE_UNREST_DURATION", 5.0))));
					}
					if(!own) return tip;
					const auto refusal = promote ? preview_promote_culture_refusal(catalog, nation_country, share.key) : preview_demote_culture_refusal(catalog, nation_country, share.key);
					if(refusal.empty() || refusal == "NO_COUNTRY") return tip;
					std::wstring line = loc(refusal);
					line = put(line, L"$NAME", share.name);
					line = put(line, L"$NEED", std::to_wstring(int(catalog.defines.get("NCountry.CULTURE_MIN_DEVELOPMENT_TO_PROMOTE", 20.0))));
					line = put(line, L"$VAL|", std::to_wstring(preview_culture_state_development(catalog, nation_country, share.key)));
					line = put(line, L"$CURR", std::to_wstring(nation.accepted_cultures.empty() ? 0 : nation.accepted_cultures.size() - 1));
					line = put(line, L"$MAX", std::to_wstring(int(std::floor(preview_country_modifier(nation, "num_accepted_cultures") + 1e-9))));
					line = put(line, L"$COST", cost);
					line = put(line, L"$VAL", std::to_wstring(int(std::floor(nation.military.power[1]))));
					return tip + L"\n" + line;
				}
				return {};
			}
			if(list == "trade_nodes") {
				if(row >= trade_nodes.size()) return {};
				if(field == "row_name") return catalog.province_labels.at(trade_nodes[row].first);
				if(field == "row_provinces") return std::to_wstring(trade_nodes[row].second);
				if(field == "row_home") return trade_nodes[row].first == home_node ? L"yes" : L"";
				const auto node = row < trade_row_nodes.size() ? trade_row_nodes[row] : uint16_t(0);
				// FUN_14101d300: three significant figures, truncated (2 decimals below 10, 1 below 100, none below 1000).
				const auto three = [](double v) {
					const long long thousandths = (long long)(v * 1000.0);
					const long long whole = std::llabs(thousandths);
					wchar_t text_of[40];
					if(whole < 10000) std::swprintf(text_of, 40, L"%s%lld.%02lld", thousandths < 0 ? L"-" : L"", whole / 1000, whole % 1000 / 10);
					else if(whole < 100000) std::swprintf(text_of, 40, L"%s%lld.%lld", thousandths < 0 ? L"-" : L"", whole / 1000, whole % 1000 / 100);
					else std::swprintf(text_of, 40, L"%s%lld", thousandths < 0 ? L"-" : L"", whole / 1000);
					return std::wstring(text_of);
				};
				const auto held_in = [&](std::vector<std::unordered_map<unsigned, double>> const& table, unsigned who) -> std::optional<double> {
					if(node >= table.size()) return std::nullopt;
					const auto found = table[node].find(who);
					return found == table[node].end() ? std::nullopt : std::optional<double>(found->second);
				};
				const double our_power = held_in(catalog.trade_node_power, country).value_or(0.0);
				const auto* merchant = [&]() -> preview_country::merchant const* {
					for(auto const& m : catalog.countries[country].merchants_placed) if(m.node == node && !m.days_left) return &m;
					return nullptr;
				}();
				if(field == "row_power") return node < catalog.trade_node_power.size() ? three(our_power) : std::wstring(L"-");
				if(field == "row_total_power") {
					if(node >= catalog.trade_node_power.size()) return L"-";
					double total = 0;
					for(auto const& [who, value] : catalog.trade_node_power[node]) total += value;
					return three(total);
				}
				if(field == "row_leader" || field == "row_leader_name") {
					if(node >= catalog.trade_node_power.size()) return {};
					unsigned leader = 0;
					double best = 0;
					for(auto const& [who, value] : catalog.trade_node_power[node])
						if(value > best || (value == best && who < leader)) { best = value; leader = who; }
					if(!leader || leader >= catalog.countries.size()) return {};
					return field == "row_leader" ? simple_fs::utf8_to_native(catalog.countries[leader].tag) : catalog.countries[leader].name;
				}
				if(field == "row_trader_frame") return merchant ? (merchant->steer ? L"3" : L"2") : L"1";
				if(field == "row_send_text") return L"Send"; // countrytradeview.gui send_merchant: buttonText SEND
				if(field == "row_indicator_frame" || field == "row_income") {
					const auto collected = held_in(catalog.trade_node_collected, country);
					const auto steered = collected ? std::nullopt : held_in(catalog.trade_node_steered, country);
					if(field == "row_indicator_frame") return collected ? L"1" : steered ? L"2" : our_power > 0 ? L"3" : L"";
					return collected ? three(*collected) : steered ? three(*steered) : std::wstring{};
				}
				if(field == "row_value") return node < catalog.trade_node_value.size() ? three(catalog.trade_node_value[node]) : std::wstring(L"-");
				if(field == "row_merchant") {
					if(trade_nodes[row].first == home_node) return L"Home: collecting";
					for(auto const& m : catalog.countries[country].merchants_placed)
						if(m.node == node) {
							if(m.days_left) return L"Merchant: travelling, " + std::to_wstring(m.days_left) + L" days";
							if(!m.steer) return L"Merchant: collecting";
							const auto& out = node < catalog.trade_outgoing.size() ? catalog.trade_outgoing[node] : std::vector<uint16_t>{};
							return L"Merchant: steering to " + (m.direction < out.size() && out[m.direction] < catalog.trade_node_names.size() ?
								catalog.trade_node_names[out[m.direction]] : std::wstring(L"?"));
						}
					return L"No merchant";
				}
				return {};
			}
			// send_merchant_window's transit_list: one Transfer Trade Power row per outgoing link of the open node.
			if(list == "merchant_transit") {
				if(!merchant_node || merchant_node >= catalog.trade_outgoing.size() || row >= catalog.trade_outgoing[merchant_node].size()) return {};
				const auto to = catalog.trade_outgoing[merchant_node][row];
				const auto refusal = preview_merchant_command_refusal(catalog, country, merchant_node, true, row);
				if(field == "row_label") return trade_node_display(catalog, to);
				if(field == "row_allowed") return refusal == preview_merchant_refusal::none ? L"yes" : L"";
				if(field == "row_reason") return refusal == preview_merchant_refusal::none ? L"Send Merchant to Transfer Trade Power." :
					std::wstring(preview_merchant_refusal_text(refusal));
				return {};
			}
			if(list == "religion_modifiers") {
				if(!religion_modifiers || row >= religion_modifiers->size()) return {};
				if(field == "row_picture") return (*religion_modifiers)[row].picture;
				if(field == "row_text") return (*religion_modifiers)[row].text;
				return {};
			}
			if(list == "religion_others") {
				if(row >= religion_other_rows.size()) return {};
				const auto id = religion_other_rows[row];
				if(field == "row_name") return catalog.province_name(id);
				if(field == "row_religion") return catalog.province_labels.at(catalog.province_profiles[id].religion);
				if(field == "row_religion_icon") return catalog.province_profiles[id].religion_icon ? std::to_wstring(catalog.province_profiles[id].religion_icon) : std::wstring{};
				return {};
			}
			if(list == "decisions") {
				if(row >= decision_rows.size()) return {};
				auto const& decision = catalog.decisions[decision_rows[row].first];
				if(field == "row_title") return decision.title;
				if(field == "row_major") return decision.major ? L"yes" : L"";
				if(field == "row_tooltip") return preview_decision_tooltip(catalog, decision_rows[row].first, nation_country, event_year);
				if(field == "row_minor") return decision.major ? L"" : L"yes";
				if(field == "row_allowed") return decision_rows[row].second && campaign_country && campaign_country == nation_country ? L"yes" : L"";
				if(field == "row_color") {
					// FUN_141062710: the decision's colour, else NGui DECISION_COLOR / MAJOR_DECISION_COLOR.
					const std::string prefix = decision.major ? "NGui.MAJOR_DECISION_COLOR_" : "NGui.DECISION_COLOR_";
					const std::array<int, 3> rgb = decision.color.value_or(std::array<int, 3>{int(catalog.defines.get(prefix + "R", 60)),
						int(catalog.defines.get(prefix + "G", 117)), int(catalog.defines.get(prefix + "B", 165))});
					return std::to_wstring(rgb[0]) + L"," + std::to_wstring(rgb[1]) + L"," + std::to_wstring(rgb[2]);
				}
				// decision_checkbox: alerts on unless the decision is on the country's ignored list (none at the start).
				if(field == "row_alert_frame") return L"2";
				return {};
			}
			if(list == "subjects") {
				if(row >= nation.subjects.size()) return {};
				auto const& [index, type] = nation.subjects[row];
				auto const& other = catalog.countries[index];
				if(field == "row_name") return other.name;
				if(field == "row_tag") return simple_fs::utf8_to_native(other.tag);
				if(field == "row_type") return type;
				if(field == "row_sprite") return row < nation.subject_sprites.size() ? simple_fs::utf8_to_native(nation.subject_sprites[row]) : std::wstring{};
				if(field == "row_armysize") {
					unsigned regiments = 0;
					for(auto const& army : catalog.armies) if(army.owner == index && !army.navy) regiments += unsigned(army.units.size());
					return std::to_wstring(regiments);
				}
				// Subject row (FUN_140f5de90): income in two decimals cut towards zero and the ducat glyph (0xa4), hidden below
				// 0; liberty desire (FUN_140af32c0) a whole percent, green under NCountry.HIGH_LIBERTY_DESIRE, yellow under 100,
				// red at 100. The payment follows preview_pay_overlords: pays_overlord x the overlord's vassal_income x the
				// subject's monthly tax, nothing at or above the high liberty desire.
				if(field == "row_income") {
					const double paid = preview_subject_payment(catalog, index);
					return paid < 0 ? std::wstring{} : preview_two_decimals(paid) + L"\u00a4";
				}
				if(field == "row_liberty") {
					if(other.liberty_desire < 0) return L"-";
					const double ld = std::clamp(other.liberty_desire, 0.0, 100.0);
					return (ld < catalog.defines.get("NCountry.HIGH_LIBERTY_DESIRE", 50.0) ? L"\u00a7G" : ld < 100 ? L"\u00a7Y" : L"\u00a7R") +
						std::to_wstring(int(ld)) + L"%\u00a7!";
				}
				// icon_mil_focus: GFX_subject_focus_icons frame focus + 1 (no focus: 1), for a type that uses_military_focus.
				if(field == "row_focus_frame") return L"1";
				if(field == "row_has_focus") {
					const auto found = catalog.subject_military_focus.find(other.subject_type);
					return found != catalog.subject_military_focus.end() && found->second ? L"yes" : L"";
				}
				if(field == "row_development") return std::to_wstring(other.total_development);
				if(field == "row_provinces") return std::to_wstring(other.owned);
				return {};
			}
			if(list == "battle_attacker_ships" || list == "battle_defender_ships") {
				const auto ships = battle_ships(list == "battle_attacker_ships");
				if(row >= ships.size()) return {};
				auto const& unit = *ships[row];
				auto const& kind = catalog.unit_types[unit.type].kind;
				if(field == "row_frame") return kind == "heavy_ship" ? L"4" : kind == "light_ship" ? L"5" : kind == "galley" ? L"6" : L"7";
				if(field == "row_name") return catalog.unit_types[unit.type].name;
				if(field == "row_str") return std::to_wstring(int(std::lround(unit.strength * 100.f))) + L"%";
				return {};
			}
			if(list == "regiments" || list == "reorg_left" || list == "reorg_right") {
				const int shown = list == "regiments" ? selected_army : !reorg_open ? -1 : list == "reorg_left" ? reorg_left : reorg_right;
				if(shown < 0 || size_t(shown) >= catalog.armies.size()) return {};
				auto const& army = catalog.armies[size_t(shown)];
				if(row >= army.units.size()) return {};
				auto const& unit = army.units[row];
				if(field == "row_name") {
					if(army.navy || !unit.home || unit.home >= catalog.names.size()) return catalog.unit_types[unit.type].name;
					const unsigned n = unit.number ? unit.number : 1;
					const auto suffix = n % 100 >= 11 && n % 100 <= 13 ? L"th" : n % 10 == 1 ? L"st" : n % 10 == 2 ? L"nd" : n % 10 == 3 ? L"rd" : L"th";
					return catalog.names[unit.home] + L"'s " + std::to_wstring(n) + suffix + L" Regiment";
				}
				if(field == "row_type") return catalog.unit_types[unit.type].name;
				if(field == "row_frame") {
					// GFX_unit_types_strip: infantry, cavalry, artillery, heavy, light, galley, transport.
					auto const& kind = catalog.unit_types[unit.type].kind;
					return kind == "cavalry" ? L"2" : kind == "artillery" ? L"3" : kind == "heavy_ship" ? L"4" : kind == "light_ship" ? L"5" :
						kind == "galley" ? L"6" : kind == "transport" ? L"7" : L"1";
				}
				if(field == "row_men") return army.navy ? std::to_wstring(int(std::lround(unit.strength * 100.f))) + L"%" : grouped(std::lround(unit.strength * 1000.f));
				if(field == "row_tooltip") {
					std::wostringstream o;
					o.imbue(std::locale::classic());
					o << L"Morale " << std::fixed << std::setprecision(2) << unit.morale << L" / " << catalog.countries[army.owner].military.land_morale;
					return o.str();
				}
				if(field == "row_morale") { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(2) << unit.morale; return o.str(); }
				return {};
			}
			if(list == "nations") {
				if(row >= ledger_cache.size()) return {};
				auto const& other = catalog.countries[ledger_cache[row]];
				if(field == "row_name") return other.name;
				if(field == "row_tag") return simple_fs::utf8_to_native(other.tag);
				if(field == "row_rank") return std::to_wstring(row + 1);
				// Some histories (e.g. personal unions) record no ruler for the start date: no skills either.
				if(field == "row_ruler") return other.ruler.empty() ? L"Not recorded" : other.ruler;
				if(field == "row_adm") return other.ruler.empty() ? std::wstring{} : std::to_wstring(other.ruler_skills[0]);
				if(field == "row_dip") return other.ruler.empty() ? std::wstring{} : std::to_wstring(other.ruler_skills[1]);
				if(field == "row_mil") return other.ruler.empty() ? std::wstring{} : std::to_wstring(other.ruler_skills[2]);
				if(field == "row_government") return other.government;
				if(field == "row_development") return std::to_wstring(other.total_development);
				if(field == "row_provinces") return std::to_wstring(other.owned);
				if(field == "row_religion") return other.religion;
				if(field == "row_religion_icon") return other.religion_icon ? std::to_wstring(other.religion_icon) : std::wstring{};
				if(field == "row_technology") return other.technology_group;
				// The military ledger: starting forces and quality.
				if(field == "row_regiments" || field == "row_ships") {
					const unsigned id = ledger_cache[row];
					unsigned count = 0;
					for(auto const& army : catalog.armies)
						if(army.owner == id && army.navy == (field == "row_ships")) count += unsigned(army.units.size());
					return std::to_wstring(count);
				}
				const auto fixed2 = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(2) << v; return o.str(); };
				if(field == "row_max_manpower") return other.economy.known ? std::to_wstring(int(std::lround(other.economy.max_manpower))) : std::wstring{L"-"};
				if(field == "row_land_limit") return other.economy.known ? std::to_wstring(int(std::floor(other.economy.land_force_limit))) : std::wstring{L"-"};
				if(field == "row_morale") return other.military.known ? fixed2(other.military.land_morale) : std::wstring{L"-"};
				if(field == "row_discipline") return other.military.known ? fixed2(other.military.discipline * 100.0) + L"%" : std::wstring{L"-"};
				if(field == "row_tactics") return other.military.known ? fixed2(other.military.military_tactics) : std::wstring{L"-"};
				if(field == "row_player") return ledger_cache[row] == (campaign_country ? campaign_country : country) ? L"yes" : L"";
				return {};
			}
			if(list == "missions") {
				// One tier of the starting mission tree: row_<slot>_icon / _title / _required for slots 1-5.
				if(field.size() < 6 || field[4] < '1' || field[4] > '5' || field[5] != '_') return {};
				const unsigned slot = unsigned(field[4] - '0');
				const auto suffix = field.substr(6);
				for(size_t index = 0; index < nation.missions.size(); ++index) {
					auto const& cell = nation.missions[index];
					if(cell.slot != slot || cell.row != row + 1) continue;
					if(suffix == "icon") return simple_fs::utf8_to_native(cell.icon);
					if(suffix == "title") return cell.name;
					if(suffix == "required") return cell.required.empty() ? std::wstring{} : L"Requires: " + cell.required;
					if(suffix == "present") return L"yes";
					// EU4 draws a mission whose prerequisites are not all completed in greyscale.
					if(suffix == "available") return cell.completed || preview_mission_unlocked(nation, cell) ? L"yes" : std::wstring{};
					if(suffix == "completed") return cell.completed ? L"yes" : std::wstring{};
					// The complete button: the player's own missions only.
					if(suffix == "can_complete")
						return campaign_country && campaign_country == nation_country && preview_mission_ready(catalog, nation_country, index, event_year) ? L"yes" : std::wstring{};
					if(suffix == "tooltip") return preview_mission_tooltip(catalog, nation_country, index, event_year);
					if(suffix == "shield") return cell.shield ? simple_fs::utf8_to_native(catalog.countries[nation_country].tag) : std::wstring{};
				}
				// Arrow pieces: row_<slot>_arrow_<piece> is "yes" when the cell carries that piece.
				if(suffix.starts_with("arrow_") && row < nation.mission_arrows.size()) {
					static constexpr std::array<std::pair<std::string_view, uint16_t>, 10> pieces{{
						{"top", mission_arrow_top}, {"skip_tier", mission_arrow_skip_tier}, {"end_center", mission_arrow_end_center},
						{"end_left", mission_arrow_end_left}, {"end_right", mission_arrow_end_right}, {"out_left", mission_arrow_out_left},
						{"out_right", mission_arrow_out_right}, {"in_left", mission_arrow_in_left}, {"in_right", mission_arrow_in_right},
						{"skip_slot", mission_arrow_skip_slot}}};
					const auto piece = std::ranges::find(pieces, suffix.substr(6), &std::pair<std::string_view, uint16_t>::first);
					if(piece != pieces.end() && (nation.mission_arrows[row][slot - 1] & piece->second)) return L"yes";
				}
				return {};
			}
			if(list == "ideas") {
				// National ideas in order: name, effect lines and the first modifier's icon; none is "taken"
				// because idea progress needs spent monarch power.
				if(row >= nation.ideas.size()) return {};
				auto const& idea = nation.ideas[row];
				if(field == "row_name") return idea.name;
				if(field == "row_effect") return idea.effect;
				if(field == "row_picture") return idea.picture;
				if(field == "row_number") return std::to_wstring(row + 1);
				return {};
			}
			// The country selection's bookmark list (frontend.gui bookmark_entry: title and date). Only the bookmarks on the
			// imported scenario's date can start a game.
			if(list == "bookmark_countries") {
				if(row >= catalog.bookmark_countries.size()) return {};
				auto const& entry = catalog.bookmark_countries[row];
				auto const& nation_of = catalog.countries[entry.id];
				if(field == "row_tag") return simple_fs::utf8_to_native(nation_of.tag);
				if(field == "row_name") return nation_of.name;
				if(field == "row_easy") return entry.easy ? L"yes" : L"";
				if(field == "row_selected") return entry.id == country ? L"yes" : L"";
				return {};
			}
			if(list == "bookmarks") {
				if(row >= catalog.bookmarks.size()) return {};
				auto const& mark = catalog.bookmarks[row];
				if(field == "row_name") return mark.name;
				if(field == "row_date") return mark.date;
				if(field == "row_available") return mark.at_start ? L"yes" : L"";
				return {};
			}
			if(list == "countries") {
				if(row >= rows.size()) return {};
				auto const& candidate = catalog.countries[rows[row]];
				if(field == "row_name") return candidate.name;
				if(field == "row_label") return candidate.label;
				if(field == "row_tag") return simple_fs::utf8_to_native(candidate.tag);
				if(field == "row_development") return std::to_wstring(candidate.total_development);
				if(field == "row_selected") return rows[row] == country ? L"yes" : L"";
				return {};
			}
			// The area view's province list (EU4's state_province_entry, filled by FUN_14133c150): name, owner shield,
			// development, religion, culture, unrest and devastation in EU4's percent format (FUN_1414be1a0), the fort level
			// (printed when 0 too) and the core icon, shown for the player's cores (FUN_140098840 with the player's tag).
			// The unrest column is the province's own unrest unfloored (FUN_140a07320); unowned provinces show 0.
			if(list == "state_provinces") {
				if(row >= state_province_rows.size()) return {};
				const auto id = state_province_rows[row];
				auto const& profile = catalog.province_profiles[id];
				const unsigned owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
				const unsigned viewer = campaign_country ? campaign_country : owner;
				if(field == "row_name") return catalog.province_name(id);
				if(field == "row_flag") return owner && owner < catalog.countries.size() ? simple_fs::utf8_to_native(catalog.countries[owner].tag) : std::wstring{};
				if(field == "row_development") return std::to_wstring(profile.development[0] + profile.development[1] + profile.development[2]);
				if(field == "row_religion_icon") return profile.religion_icon ? std::to_wstring(profile.religion_icon) : std::wstring{};
				if(field == "row_religion") return profile.religion < catalog.province_labels.size() ? catalog.province_labels[profile.religion] : std::wstring{};
				if(field == "row_culture") return profile.culture < catalog.province_labels.size() ? catalog.province_labels[profile.culture] : std::wstring{};
				if(field == "row_devastation") return preview_eu4_percent(id < catalog.province_devastation.size() ? catalog.province_devastation[id] : 0.0);
				if(field == "row_unrest") return preview_eu4_percent(owner ? preview_province_unrest(catalog, id).total : 0.0);
				if(field == "row_fort") return std::to_wstring(int(std::lround(profile.fort_level)));
				if(field == "row_core") return viewer && std::ranges::find(profile.core_countries, viewer) != profile.core_countries.end() ? std::wstring(L"yes") : std::wstring{};
				return {};
			}
			if(list == "provinces") {
				if(row >= owned_cache.size()) return {};
				const auto id = owned_cache[row];
				auto const& d = catalog.province_profiles[id].development;
				if(field == "row_name") return catalog.province_name(id);
				if(field == "row_tax") return std::to_wstring(d[0]);
				if(field == "row_production") return std::to_wstring(d[1]);
				if(field == "row_manpower") return std::to_wstring(d[2]);
				if(field == "row_development") return std::to_wstring(d[0] + d[1] + d[2]);
				auto const& religion = catalog.province_labels.at(catalog.province_profiles[id].religion);
				if(field == "row_religion") return religion;
				if(field == "row_religion_icon") return catalog.province_profiles[id].religion_icon ?
					std::to_wstring(catalog.province_profiles[id].religion_icon) : std::wstring{};
				if(field == "row_true_faith") return religion == catalog.countries[subject].religion ? L"yes" : L"";
				// The religion view's SEND button (preview_send_missionary for the row's province), the player's own only.
				const bool own_country = campaign_country && unsigned(subject) == unsigned(campaign_country);
				if(field == "row_can_send") return own_country && preview_can_send_missionary(catalog, unsigned(campaign_country), id) ? L"yes" : L"";
				if(field == "row_send_tooltip") {
					if(!own_country) return L"Send a missionary";
					if(preview_missionary_at(catalog, id)) {
						const double progress = id < catalog.province_conversion_progress.size() ? catalog.province_conversion_progress[id] : 0.0;
						return L"A missionary is at work here: " + std::to_wstring(int(std::floor(progress))) + L"% converted.";
					}
					const double strength = preview_missionary_strength(catalog, unsigned(campaign_country), id);
					std::wstring tip = L"Send a missionary\nMissionary strength here: " + std::to_wstring(int(std::lround(strength * 100.0))) + L"%";
					tip += preview_can_send_missionary(catalog, unsigned(campaign_country), id) ? L"\nClick to send a missionary." :
						L"\nCannot send a missionary now (same religion, no free missionary, no strength, or something else at work here).";
					return tip;
				}
				return {};
			}
			if(list == "leaders") {
				// The military view's leader rows (FUN_140fabbe0 draws them, FUN_140fac140 their tooltips).
				if(row >= leader_rows.size()) return {};
				const size_t index = size_t(leader_rows[row]);
				const unsigned owner = unsigned(subject);
				const auto loc = [&](std::string_view key) {
					const auto found = catalog.event_texts.find(std::string(key));
					return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
				};
				static constexpr std::array<std::string_view, 5> frame_fields{
					"row_leader_type", "row_leader_fire", "row_leader_shock", "row_leader_maneuver", "row_leader_siege"};
				for(size_t i = 0; i < frame_fields.size(); ++i)
					if(field == frame_fields[i]) return std::to_wstring(records.leader_frames[index][i]);
				const size_t from = preview_leader_army(catalog, owner, int(index));
				// The leader's unit (leader_assignment), "---" with none.
				if(field == "row_assignment") return from == SIZE_MAX ? std::wstring(L"---") : catalog.armies[from].name;
				const bool own = owner == campaign_country;
				if(field == "row_can_dismiss") return own && preview_dismiss_leader_refusal(catalog, owner, index).empty() ? L"yes" : L"";
				if(field == "row_dismiss_tooltip") {
					const auto refusal = preview_dismiss_leader_refusal(catalog, owner, index);
					return loc(refusal.empty() ? std::string_view("DISMISS") : refusal);
				}
				if(field == "row_can_detach") return own && from != SIZE_MAX && preview_detach_leader_refusal(catalog, owner, index).empty() ? L"yes" : L"";
				if(field == "row_detach_tooltip") {
					if(from == SIZE_MAX) return loc("CV_MILITARY_DETACH_LEADER_NOATTACHED");
					auto text = loc("CV_MILITARY_DETACH");
					if(const auto at = text.find(L"$ARMY$"); at != text.npos) text.replace(at, 6, catalog.armies[from].name);
					const auto location = catalog.armies[from].location;
					if(const auto at = text.find(L"$LOCATION$"); at != text.npos && location < catalog.names.size()) text.replace(at, 10, catalog.names[location]);
					const auto refusal = preview_detach_leader_refusal(catalog, owner, index);
					if(!refusal.empty()) text += L"\n" + loc(refusal);
					return text;
				}
				std::wstring_view record = records.leaders[index];
				const auto at = record.find(L" \u00b7 ");
				if(field == "row_kind") return at == record.npos ? std::wstring{} : std::wstring(record.substr(0, at));
				if(field == "row_name") return std::wstring(at == record.npos ? record : record.substr(at + 3));
				return {};
			}
			const auto* items = record_list(list);
			if(!items || row >= items->size()) return {};
			std::wstring_view record = (*items)[row];
			const auto at = record.find(L" · ");
			if(field == "row_kind") return at == record.npos ? std::wstring{} : std::wstring(record.substr(0, at));
			if(field == "row_name") return std::wstring(at == record.npos ? record : record.substr(at + 3));
			return {};
		};
		row_texts.clear();
		painted_rects.clear();
		// Country shields for cores and claims, and permanent province modifiers.
		constexpr size_t shield_slots = 4;
		static constexpr std::array<std::string_view, shield_slots> core_keys{"province_core_1", "province_core_2", "province_core_3", "province_core_4"};
		static constexpr std::array<std::string_view, shield_slots> core_name_keys{"province_core_1_name", "province_core_2_name",
			"province_core_3_name", "province_core_4_name"};
		static constexpr std::array<std::string_view, shield_slots> claim_keys{"province_claim_1", "province_claim_2", "province_claim_3", "province_claim_4"};
		static constexpr std::array<std::string_view, shield_slots> claim_name_keys{"province_claim_1_name", "province_claim_2_name",
			"province_claim_3_name", "province_claim_4_name"};
		static constexpr std::array<std::string_view, shield_slots> modifier_keys{"province_modifier_1", "province_modifier_2",
			"province_modifier_3", "province_modifier_4"};
		static constexpr std::array<std::string_view, shield_slots> modifier_name_keys{"province_modifier_1_name",
			"province_modifier_2_name", "province_modifier_3_name", "province_modifier_4_name"};
		std::array<std::wstring, shield_slots> core_tags, core_names, claim_tags, claim_names, modifier_sprites, modifier_labels;
		if(province_land) {
			for(size_t i = 0; i < shield_slots && i < profile.core_countries.size(); ++i) {
				core_tags[i] = simple_fs::utf8_to_native(catalog.countries.at(profile.core_countries[i]).tag);
				core_names[i] = catalog.countries.at(profile.core_countries[i]).name;
			}
			for(size_t i = 0; i < shield_slots && i < profile.claim_countries.size(); ++i) {
				claim_tags[i] = simple_fs::utf8_to_native(catalog.countries.at(profile.claim_countries[i]).tag);
				claim_names[i] = catalog.countries.at(profile.claim_countries[i]).name;
			}
			for(size_t i = 0; i < shield_slots && i < profile.modifiers.size(); ++i) {
				modifier_sprites[i] = i < profile.modifier_pictures.size() ? simple_fs::utf8_to_native(profile.modifier_pictures[i]) : std::wstring{};
				modifier_labels[i] = i < profile.modifier_names.size() ? label(profile.modifier_names[i]) : std::wstring{};
			}
		}
		if(province_panel) {
			owner_name = owner ? catalog.countries.at(owner).name : profile.kind == preview_province_kind::land ? L"Unowned" : L"";
			if(occupied) controller_name = catalog.countries.at(controller).name;
			if(province_capital) capital_line = L"Capital of " + catalog.countries.at(owner).name;
			switch(profile.kind) {
			case preview_province_kind::land: province_kind = L"Province"; break;
			case preview_province_kind::impassable: province_kind = L"Impassable land"; break;
			case preview_province_kind::sea: province_kind = L"Sea zone"; break;
			case preview_province_kind::lake: province_kind = L"Lake"; break;
			}
		}
		if(management) {
			title_value = management_page_labels[unsigned(management_page)];
			// window_title: countrydecisionsview HEADER_DECISIONS, countrystabilityview HEADER_STABILITY_EXPANSION.
			const char* header_key = management_page == preview_management_page::decisions ? "HEADER_DECISIONS" :
				management_page == preview_management_page::stability ? "HEADER_STABILITY_EXPANSION" : nullptr;
			if(header_key)
				if(const auto header = catalog.event_texts.find(header_key); header != catalog.event_texts.end() && !header->second.empty())
					title_value = header->second;
			// EU4 titles the missions view with the country's adjective ("French Missions").
			if(management_page == preview_management_page::missions && !catalog.countries[subject].adjective.empty()) {
				adjective_title = catalog.countries[subject].adjective + L" " + std::wstring(title_value);
				title_value = adjective_title;
			}
			context = entry.name + L" · Starting scenario";
			auto const& reference = catalog.management.at(subject);
			const auto add_rows = [&](auto const& rows) {
				for(auto const& row : rows) {
					if(!history.empty()) history += L"\r\n";
					history += row;
				}
			};
			switch(management_page) {
			case preview_management_page::government:
				history = reference.government;
				break;
			case preview_management_page::diplomacy:
				if(reference.relations.empty()) history = L"No diplomatic ties recorded in the imported snapshot.";
				else add_rows(reference.relations);
				{
					// Wars now (imported and declared), with the war score from this country's side: the war leaders'
					// occupation (eu4_preview_war.hpp: enemy leader's land held by our side, less our leader's land held by
					// theirs) plus battles (war.battle_score) and the war goal's ticking score.
					std::vector<std::wstring> war_rows;
					for(auto const& war : catalog.wars) {
						const bool attacking = std::ranges::find(war.attackers, unsigned(subject)) != war.attackers.end();
						const bool defending = std::ranges::find(war.defenders, unsigned(subject)) != war.defenders.end();
						if(!attacking && !defending) continue;
						const double score = preview_war_score(catalog, war, attacking);
						std::wostringstream war_text;
						war_text.imbue(std::locale::classic());
						war_text << (attacking ? L"Attacker" : L"Defender") << L" · " << war.name << L" (war score, occupation, battles and war goal: " << std::fixed <<
							std::setprecision(0) << score << L"%)";
						war_rows.push_back(war_text.str());
					}
					if(!war_rows.empty()) add_rows(war_rows);
				}
				break;
			case preview_management_page::economy:
				history = L"Starting province development\r\nTax · " + std::to_wstring(reference.development[0]) +
					L"\r\nProduction · " + std::to_wstring(reference.development[1]) +
					L"\r\nManpower · " + std::to_wstring(reference.development[2]) +
					L"\r\nTreasury and income are unavailable.";
				break;
			case preview_management_page::military:
				if(reference.leaders.empty()) history = L"No active leader records in the imported snapshot.";
				else add_rows(reference.leaders);
				history += L"\r\nArmies, fleets, and recruitment are unavailable.";
				break;
			default: break;
			}
		} else if(province_panel) {
			switch(profile.kind) {
			case preview_province_kind::land: context = owner ? L"Owner · " + catalog.countries.at(owner).name : L"Unowned"; break;
			case preview_province_kind::impassable: context = L"Impassable province"; break;
			case preview_province_kind::sea: context = L"Sea zone"; break;
			case preview_province_kind::lake: context = L"Lake"; break;
			}
			if(occupied) context += L"  |  Controller · " + controller_name;
			const auto add_detail = [&](std::wstring_view prefix, uint32_t value) {
				if(!value) return;
				if(!history.empty()) history += L"\r\n";
				history += prefix;
				history += label(value);
			};
			add_detail(L"Terrain · ", profile.terrain);
			add_detail(L"Area · ", profile.area);
			add_detail(L"Region · ", profile.region);
			add_detail(L"Culture · ", profile.culture);
			add_detail(L"Religion · ", profile.religion);
			add_detail(L"Trade good · ", profile.goods);
			const auto geography_and_society = history.size();
			add_detail(L"Cores · ", profile.cores);
			add_detail(L"Claims · ", profile.claims);
			if(history.size() > geography_and_society)
				legal_history = history.substr(geography_and_society ? geography_and_society + 2 : 0);
		} else {
			if(entry.capital) context = L"Capital · " + catalog.province_name(entry.capital);
			history = std::to_wstring(entry.owned) + L" provinces · " + std::to_wstring(entry.total_development) +
				L" development\r\n" + entry.profile;
		}
		std::vector<std::pair<std::string, std::wstring>> reform_owned; // values that must outlive `values` (it holds views)
		// The country selection's banner (frontend.gui lobby/top year_label): WORLD_YEAR with the start date's year.
		std::wstring world_year = localised_text("WORLD_YEAR"), start_year, start_day_month;
		if(const auto space = current_date_text.rfind(L' '); space != std::wstring::npos) {
			start_year = current_date_text.substr(space + 1);
			start_day_month = current_date_text.substr(0, space); // the date widget's year box and daymonth line
			if(const auto at = world_year.find(L"$YEAR$"); at != std::wstring::npos) world_year.replace(at, 6, start_year);
		}
		std::vector<std::pair<std::string_view, std::wstring_view>> values{
			std::pair<std::string_view, std::wstring_view>{"province_capital_name", province_land ? label(profile.capital_name) : std::wstring_view{}},
			std::pair<std::string_view, std::wstring_view>{"province_trade_node", province_land ? label(profile.trade_node) : std::wstring_view{}},
			std::pair<std::string_view, std::wstring_view>{"province_center_of_trade", trade_center_sprite},
			std::pair<std::string_view, std::wstring_view>{"province_center_of_trade_level", trade_center_level},
			std::pair<std::string_view, std::wstring_view>{"province_center_of_trade_name", trade_center_name},
			std::pair<std::string_view, std::wstring_view>{"province_fort_sprite", fort_value ? std::wstring_view(fort_sprite) : std::wstring_view{}},
			std::pair<std::string_view, std::wstring_view>{"province_parliament", province_land && profile.parliament ? L"Seat in Parliament" : L""},
			std::pair<std::string_view, std::wstring_view>{"country_name", entry.name},
			std::pair<std::string_view, std::wstring_view>{"player_name", catalog.countries.at(country).name},
			std::pair<std::string_view, std::wstring_view>{"current_age", catalog.current_age},
			std::pair<std::string_view, std::wstring_view>{"current_age_index", current_age_index},
			std::pair<std::string_view, std::wstring_view>{"current_date", current_date_text},
			std::pair<std::string_view, std::wstring_view>{"bookmark_name", catalog.bookmark_name},
			std::pair<std::string_view, std::wstring_view>{"world_year", world_year},
			std::pair<std::string_view, std::wstring_view>{"start_year", start_year},
			std::pair<std::string_view, std::wstring_view>{"start_day_month", start_day_month},
			std::pair<std::string_view, std::wstring_view>{"bookmark_description", catalog.bookmark_description},
			std::pair<std::string_view, std::wstring_view>{"province_id", province_id},
			std::pair<std::string_view, std::wstring_view>{"numbered_province", numbered_province},
			std::pair<std::string_view, std::wstring_view>{"outliner_relations", relations},
			std::pair<std::string_view, std::wstring_view>{"outliner_leaders", leaders},
			std::pair<std::string_view, std::wstring_view>{"province_legal_history", legal_history},
			std::pair<std::string_view, std::wstring_view>{"province_fort", fort},
			std::pair<std::string_view, std::wstring_view>{"realm_tax", realm_development[0]},
			std::pair<std::string_view, std::wstring_view>{"realm_production", realm_development[1]},
			std::pair<std::string_view, std::wstring_view>{"realm_manpower", realm_development[2]},
			std::pair<std::string_view, std::wstring_view>{"province_tax", development[0]},
			std::pair<std::string_view, std::wstring_view>{"province_production", development[1]},
			std::pair<std::string_view, std::wstring_view>{"province_manpower", development[2]},
			std::pair<std::string_view, std::wstring_view>{"province_terrain", label(profile.terrain)},
			std::pair<std::string_view, std::wstring_view>{"province_area", label(profile.area)},
			std::pair<std::string_view, std::wstring_view>{"province_region", label(profile.region)},
			std::pair<std::string_view, std::wstring_view>{"province_culture", label(profile.culture)},
			std::pair<std::string_view, std::wstring_view>{"province_religion", label(profile.religion)},
			std::pair<std::string_view, std::wstring_view>{"province_goods", label(profile.goods)},
			std::pair<std::string_view, std::wstring_view>{"province_cores", label(profile.cores)},
			std::pair<std::string_view, std::wstring_view>{"province_claims", label(profile.claims)},
			std::pair<std::string_view, std::wstring_view>{"province_total_development", total_development},
			std::pair<std::string_view, std::wstring_view>{"province_owner_name", owner_name},
			std::pair<std::string_view, std::wstring_view>{"province_controller_name", controller_name},
			std::pair<std::string_view, std::wstring_view>{"province_capital", capital_line},
			std::pair<std::string_view, std::wstring_view>{"province_fort_level", fort_level},
			std::pair<std::string_view, std::wstring_view>{"province_kind", province_kind},
			std::pair<std::string_view, std::wstring_view>{"inspector_title", title_value},
			std::pair<std::string_view, std::wstring_view>{"inspector_context", context},
			std::pair<std::string_view, std::wstring_view>{"inspector_history", history},
			std::pair<std::string_view, std::wstring_view>{"inspector_toggle", management ? L"Return to inspector" : province_panel ? L"Country information" : L"Province information"},
			std::pair<std::string_view, std::wstring_view>{"terrain_toggle", terrain ? L"Political map" : L"Terrain map"}};
		for(size_t i = 0; i < outliner_rows; ++i) {
			values.emplace_back(relation_kind_keys[i], relation_kinds[i]);
			values.emplace_back(relation_name_keys[i], relation_names[i]);
			values.emplace_back(leader_kind_keys[i], leader_kinds[i]);
			values.emplace_back(leader_name_keys[i], leader_names[i]);
		}
		values.emplace_back("outliner_relations_more", relations_more);
		values.emplace_back("nation_selected", nation_selected);
		// Diplomacy page: the described country's start-date facts. Opinions, rivals and force limits need the
		// simulation and stay unavailable.
		auto const& diplomacy = catalog.management.at(nation_country);
		const auto tag_text = [&](unsigned id) {
			return id && id < catalog.countries.size() ? simple_fs::utf8_to_native(catalog.countries[id].tag) : std::wstring{};
		};
		static constexpr std::array<std::wstring_view, 4> rank_names{L"", L"Duchy", L"Kingdom", L"Empire"};
		const std::wstring government_name = nation.government;
		const bool monarchy = government_name.find(L"onarch") != std::wstring::npos;
		// History files mark duchies (government_rank = 1) and empires; an unset rank is a kingdom (Scotland, Norway,
		// Poland), as EU4 shows them.
		const unsigned diplomacy_rank = nation.rank ? nation.rank : 2u;
		const bool ruled = !nation.ruler.empty();
		diplomacy_texts = {
			tag_text(nation_country),
			monarchy && diplomacy_rank < rank_names.size() ? std::wstring(rank_names[diplomacy_rank]) : government_name,
			nation.ruler.empty() ? std::wstring(L"(Interregnum)") : with_dynasty(nation.ruler, nation.ruler_dynasty),
			nation.heir.empty() ? std::wstring(L"No Legal Heir") : with_dynasty(nation.heir, nation.heir_dynasty),
			nation.technology_level ? std::to_wstring(nation.technology_level) : std::wstring{},
			std::to_wstring(nation.accepted_cultures.size()),
			diplomacy.enemies.empty() ? std::wstring(L"None") : std::wstring{},
			nation_country != country ? std::wstring(L"yes") : std::wstring{},
			std::to_wstring(diplomacy_rank),
			ruled ? std::to_wstring(nation.ruler_skills[0]) : std::wstring{},
			ruled ? std::to_wstring(nation.ruler_skills[1]) : std::wstring{},
			ruled ? std::to_wstring(nation.ruler_skills[2]) : std::wstring{}};
		values.emplace_back("diplomacy_tag", diplomacy_texts[0]);
		values.emplace_back("diplomacy_rank", diplomacy_texts[1]);
		values.emplace_back("diplomacy_ruler", diplomacy_texts[2]);
		values.emplace_back("diplomacy_heir", diplomacy_texts[3]);
		values.emplace_back("diplomacy_technology", diplomacy_texts[4]);
		values.emplace_back("diplomacy_cultures", diplomacy_texts[5]);
		values.emplace_back("diplomacy_no_enemies", diplomacy_texts[6]);
		values.emplace_back("diplomacy_foreign", diplomacy_texts[7]);
		// show_diploactions / show_opinions (two frames each, the second the open one): EU4 opens the opinion list for the
		// player's own country and the action list for another.
		{
			const unsigned tab = diplomacy_tab == UINT_MAX ? (nation_country != country ? 0u : 1u) :
				diplomacy_tab == 0 && nation_country == country ? 1u : diplomacy_tab;
			values.emplace_back("diplomacy_actions_frame", tab == 0 ? std::wstring_view(L"2") : std::wstring_view(L"1"));
			values.emplace_back("diplomacy_opinions_frame", tab == 1 ? std::wstring_view(L"2") : std::wstring_view(L"1"));
			values.emplace_back("diplomacy_feedback_frame", tab == 2 ? std::wstring_view(L"2") : std::wstring_view(L"1"));
			values.emplace_back("diplomacy_tab_actions", tab == 0 ? std::wstring_view(L"yes") : std::wstring_view{});
			// GFX_diploaction_sub_buttons: EU4 draws the Declare War / Sue for Peace entry with frame 2 (red) whether or not war can
			// be declared; frame 1 (green) is not used there (the owner's observation, and 09_diplo_england_actions).
			values.emplace_back("diplomacy_declare_frame", std::wstring_view(L"2"));
			values.emplace_back("diplomacy_tab_opinions", tab == 1 ? std::wstring_view(L"yes") : std::wstring_view{});
			// Trust and favors: 50 and 0 for every pair (not simulated yet; EU4 shows England's trust in France as 40 on day zero).
			values.emplace_back("diplomacy_trust_value", L"50");
			values.emplace_back("diplomacy_favors_value", L"0");
			// The bars are drawn full (only the indicator moves), as the capture shows them.
			values.emplace_back("diplomacy_trust_share", L"1");
			values.emplace_back("diplomacy_favors_share", L"1");
			values.emplace_back("diplomacy_progress_none", L"gfx/interface/diplomacy_progress_bar_none.dds");
			values.emplace_back("diplomacy_progress_fill", L"gfx/interface/diplomacy_progress_bar.dds");
			// The feedback tab (FUN_140efa000, tab 2): for the player's own country "Provinces of Interest" with its list (empty at
			// the start, so VITAL_PROVINCES_DESC shows); for another, trust and favors with it and the manual attitude checkboxes.
			values.emplace_back("diplomacy_tab_feedback_own", tab == 2 && nation_country == country ? std::wstring_view(L"yes") : std::wstring_view{});
			values.emplace_back("diplomacy_interest_empty", interest_provinces().empty() ? std::wstring_view(L"yes") : std::wstring_view{});
			values.emplace_back("diplomacy_tab_feedback_foreign", tab == 2 && nation_country != country ? std::wstring_view(L"yes") : std::wstring_view{});
			// Their labels, from the localisation (keys are views: each binding name is a literal).
			static constexpr std::array<std::pair<std::string_view, std::string_view>, 9> feedback_labels{{
				{"loc_BUTTON_TRUST", "BUTTON_TRUST"}, {"loc_BUTTON_FAVORS", "BUTTON_FAVORS"}, {"loc_MANAGE_MANUAL", "MANAGE_MANUAL"},
				{"loc_WANTS_NEUTRAL", "WANTS_NEUTRAL"}, {"loc_WANTS_ALLY", "WANTS_ALLY"}, {"loc_WANTS_ENEMY", "WANTS_ENEMY"},
				{"loc_IS_THREAT", "IS_THREAT"}, {"loc_VITAL_PROVINCES", "VITAL_PROVINCES"}, {"loc_VITAL_PROVINCES_DESC", "VITAL_PROVINCES_DESC"}}};
			for(auto const& [binding, key] : feedback_labels)
				if(const auto found = catalog.event_texts.find(std::string(key)); found != catalog.event_texts.end())
					values.emplace_back(binding, std::wstring_view(found->second));
		}
		values.emplace_back("diplomacy_rank_frame", diplomacy_texts[8]);
		values.emplace_back("diplomacy_ruler_adm", diplomacy_texts[9]);
		values.emplace_back("diplomacy_ruler_dip", diplomacy_texts[10]);
		values.emplace_back("diplomacy_ruler_mil", diplomacy_texts[11]);
		// The relation rows (eu4.exe FUN_140f01fb0), in its order: alliances; one row per subject sprite (the subject type's
		// diplomacy_overlord_sprite, "LEADSUBJECTSLIST"); the overlord (diplomacy_subject_sprite, "WEAKSUBJECTSLIST"); royal
		// marriages; casus belli held ("HASCBON"); guaranteed by; guaranteeing; military access given and held. Overlord and
		// subject give each other access, as France's appanages fill both access rows on day zero (05_country_tab_2). The
		// relation-improvement, trade, coalition and later rows are not modelled.
		diplomacy_rows_live.clear();
		// Only the diplomacy page lists these rows; its casus belli scan tests every CB type against every country, too
		// slow for each repaint of the running game's top bar (about 90 ms a day at the 1444 start).
		// The country selection's diplomatic_listbox (frontend.gui singleplayer) lists the same rows without the casus belli
		// and military access ones (fe_lobby_fra.png: France's alliance, appanages and guarantee, not its CBs or access).
		const bool lobby_relations = !campaign_country && lobby_root;
		if((management_page == preview_management_page::diplomacy || lobby_relations) && nation_country && nation_country < catalog.countries.size()) {
			auto const& k = catalog.countries[nation_country];
			std::vector<char> holds(catalog.countries.size(), 0);
			for(const auto holder : catalog.owners) if(holder < holds.size()) holds[holder] = 1;
			const auto alive = [&](unsigned c) { return c && c < holds.size() && holds[c]; };
			const auto add = [&](std::string sprite, std::wstring label, unsigned other) {
				if(sprite.empty() || !alive(other)) return;
				auto row = std::ranges::find(diplomacy_rows_live, sprite, &preview_diplomacy_row::sprite);
				if(row == diplomacy_rows_live.end()) { diplomacy_rows_live.push_back({sprite, std::move(label), {}}); row = diplomacy_rows_live.end() - 1; }
				if(std::ranges::find(row->countries, other) == row->countries.end()) row->countries.push_back(other);
			};
			const auto sprites = [&](std::string const& type) {
				const auto found = catalog.subject_diplomacy_sprites.find(type);
				return found != catalog.subject_diplomacy_sprites.end() ? found->second : std::pair<std::string, std::string>{};
			};
			// First the wars (GFX_diplomacy_war, ATWARWITH: every country it fights), then the truces (GFX_diplomacy_truce,
			// TRUCEWITH), as FUN_140f01fb0 adds them before the relation-improvement and alliance rows.
			for(unsigned c = 1; c < catalog.countries.size(); ++c)
				if(c != nation_country && preview_at_war(catalog, nation_country, c)) add("GFX_diplomacy_war", L"At war with", c);
			for(auto const& t : catalog.truces)
				if(t.until > catalog.today && (t.first == nation_country || t.second == nation_country))
					add("GFX_diplomacy_truce", L"Truce with", t.first == nation_country ? t.second : t.first);
			for(const auto ally : k.allies) add("GFX_diplomacy_alliances", L"Allies", ally);
			std::vector<unsigned> subjects;
			for(unsigned c = 1; c < catalog.countries.size(); ++c)
				if(catalog.countries[c].overlord == nation_country && alive(c)) subjects.push_back(c);
			for(const auto c : subjects) {
				const auto sprite = sprites(catalog.countries[c].subject_type).first;
				add(sprite, L"Subjects", c);
				if(const auto row = std::ranges::find(diplomacy_rows_live, sprite, &preview_diplomacy_row::sprite); row != diplomacy_rows_live.end()) row->progress = true;
			}
			if(k.overlord) add(sprites(k.subject_type).second, L"Overlord", k.overlord);
			for(const auto spouse : k.royal_marriages) add("GFX_diplomacy_royalmarriage", L"Royal marriages", spouse);
			const int year = int((catalog.start_days + catalog.today) / 365);
			for(unsigned c = 1; c < catalog.countries.size() && !lobby_relations; ++c) {
				if(c == nation_country || !alive(c)) continue;
				for(auto const& [type, def] : catalog.cb_types)
					if(preview_has_casus_belli(catalog, nation_country, c, type, year).value_or(false)) { add("GFX_diplomacy_casusbellis", L"Casus belli on", c); break; }
			}
			for(const auto by : k.guaranteed_by) add("GFX_diplomacy_guaranteed", L"Guaranteed by", by);
			for(unsigned c = 1; c < catalog.countries.size(); ++c)
				if(std::ranges::find(catalog.countries[c].guaranteed_by, nation_country) != catalog.countries[c].guaranteed_by.end())
					add("GFX_diplomacy_guaranting", L"Guaranteeing", c);
			for(const auto access : {"GFX_diplomacy_giveaccess", "GFX_diplomacy_hasaccess"}) {
				if(lobby_relations) break;
				const std::wstring access_label = std::string_view(access) == "GFX_diplomacy_giveaccess" ? L"Gives military access to" : L"Has military access in";
				if(k.overlord) add(access, access_label, k.overlord);
				for(const auto c : subjects) add(access, access_label, c);
			}
		}
		// Enemies and rivals (FUN_140efd450): enemies_box lists country +0x2218, the countries that have the viewed one as a
		// rival, in the order they chose it; rivals_box lists +0x2248, its own rivals, and on the player's own view fills the
		// NUM_POSSIBLE_RIVALS - rivals empty slots with placeholder shields (the rebel flag, 05_country_tab_2).
		diplomacy_enemy_tags.clear();
		diplomacy_rival_tags.clear();
		if(nation_country && nation_country < catalog.countries.size()) {
			std::vector<std::pair<int, unsigned>> rivalled_by;
			for(unsigned c = 1; c < catalog.countries.size(); ++c)
				for(auto const& [rival, day] : catalog.countries[c].rivals)
					if(rival == nation_country) rivalled_by.push_back({day, c});
			std::ranges::stable_sort(rivalled_by, {}, &std::pair<int, unsigned>::first);
			for(auto const& by : rivalled_by) diplomacy_enemy_tags.push_back(tag_text(by.second));
			auto const& own_rivals = catalog.countries[nation_country].rivals;
			for(auto const& held : own_rivals) diplomacy_rival_tags.push_back(tag_text(held.first));
			if(nation_country == country) {
				const int slots = catalog.defines.get_int("NDiplomacy.NUM_POSSIBLE_RIVALS", 3) - int(own_rivals.size());
				for(int i = 0; i < slots; ++i) diplomacy_rival_tags.push_back(L"REB");
			}
		}
		diplomacy_enemy_tags.resize(8);
		diplomacy_rival_tags.resize(6);
		static constexpr std::array<std::string_view, 8> enemy_keys{"diplomacy_enemy_1", "diplomacy_enemy_2", "diplomacy_enemy_3",
			"diplomacy_enemy_4", "diplomacy_enemy_5", "diplomacy_enemy_6", "diplomacy_enemy_7", "diplomacy_enemy_8"};
		for(size_t i = 0; i < enemy_keys.size(); ++i) values.emplace_back(enemy_keys[i], diplomacy_enemy_tags[i]);
		static constexpr std::array<std::string_view, 6> rival_keys{"diplomacy_rival_1", "diplomacy_rival_2", "diplomacy_rival_3",
			"diplomacy_rival_4", "diplomacy_rival_5", "diplomacy_rival_6"};
		for(size_t i = 0; i < rival_keys.size(); ++i) values.emplace_back(rival_keys[i], diplomacy_rival_tags[i]);
		static constexpr std::array<std::string_view, 9> category_sprites{"GFX_diplomacy_action_alliance", "GFX_diplomacy_action_influence",
			"GFX_diplomacy_action_relation", "GFX_diplomacy_action_dynasty", "GFX_diplomacy_action_covert", "GFX_diplomacy_action_economy",
			"GFX_diplomacy_action_access", "GFX_diplomacy_action_favors", "GFX_diplomacy_action_great_powers"};
		if(management_page == preview_management_page::diplomacy && nation_country == country) {
			if(diplomacy_opinion_country != nation_country || diplomacy_opinion_day != uint32_t(catalog.today)) {
				diplomacy_opinion_country = nation_country;
				diplomacy_opinion_day = uint32_t(catalog.today);
				diplomacy_opinion_rows.clear();
				const auto owned = preview_owned_provinces(catalog);
				for(unsigned i = 1; i < catalog.countries.size(); ++i)
					// FUN_140efc090 lists a country once the player has discovered one of its provinces (the discovered-by
					// bits at province +0x5e0), never the viewed country itself.
					if(i != nation_country && catalog.countries[i].owned && std::ranges::any_of(owned[i], [&](uint16_t p) {
						return preview_knows_province(catalog, nation_country, p); }))
						diplomacy_opinion_rows.push_back({i, preview_opinion_points(catalog, i, nation_country, &owned),
							preview_opinion_points(catalog, nation_country, i, &owned)});
				diplomacy_sorted_column = 0;
			}
			if(diplomacy_sorted_column != diplomacy_sort_column || diplomacy_sorted_descending != diplomacy_sort_descending) {
				diplomacy_sorted_column = diplomacy_sort_column;
				diplomacy_sorted_descending = diplomacy_sort_descending;
				std::ranges::stable_sort(diplomacy_opinion_rows, std::less{}, [&](auto const& r) { return catalog.countries[r.country].name; });
				if(diplomacy_sort_column == 2)
					std::ranges::stable_sort(diplomacy_opinion_rows, std::greater{}, &diplomacy_opinion_row::theirs);
				if(diplomacy_sort_descending) std::ranges::reverse(diplomacy_opinion_rows);
			}
		} else diplomacy_opinion_rows.clear(), diplomacy_opinion_country = 0;
		diplomacy_action_rows.clear();
		// The first entry: Declare War (WARTITLE), or Sue for Peace (PEACETITLE) when the player is at war with the viewed country;
		// at war its click opens the peace offer.
		{
			const bool fighting = country && nation_country && nation_country != country && preview_at_war(catalog, country, nation_country);
			const auto title = catalog.event_texts.find(fighting ? "PEACETITLE" : "WARTITLE");
			diplomacy_action_rows.push_back({-1, false, title != catalog.event_texts.end() && !title->second.empty() ? title->second :
				std::wstring(fighting ? L"Sue for Peace" : L"Declare War"), "GFX_diplomacy_action_declarewar"});
		}
		for(unsigned c = 0; c < category_sprites.size(); ++c) {
			diplomacy_action_rows.push_back({int(c), false, catalog.diplomatic_categories[c], std::string(category_sprites[c])});
			if(!diplomacy_open_categories[c]) continue;
			// Actions the player's country cannot see at the start date are left out, as EU4 hides them.
			for(size_t i = 0; i < catalog.diplomatic_actions.size(); ++i) {
				auto const& action = catalog.diplomatic_actions[i];
				if(action.category == c && !(country < action.hidden.size() && action.hidden[country]))
					diplomacy_action_rows.push_back({int(c), true, action.name, {}, int(i)});
			}
		}
		// The military view's land header: EU4 writes the technology group before UNIT_TECH ("Western Unit Tech").
		// unit_types_label (FUN_140fb2d90): "\u00a7Y" + the technology group's name + " " + UNIT_TECH + "\u00a7!".
		std::wstring nation_unit_tech;
		if(!nation.technology_group.empty()) {
			const auto unit_tech = catalog.event_texts.find("UNIT_TECH");
			nation_unit_tech = L"\u00a7Y" + nation.technology_group + L" " +
				(unit_tech != catalog.event_texts.end() && !unit_tech->second.empty() ? unit_tech->second : std::wstring(L"Unit Tech")) + L"\u00a7!";
		}
		values.emplace_back("nation_name", nation.name);
		values.emplace_back("nation_rank", nation_rank);
		values.emplace_back("nation_government", nation.government);
		// The government view's header (FUN_140f35910): government_name is the rank name (FUN_140317a60, "Kingdom") and
		// government_type_icon's frame is FUN_1407ad070's: nomad 1, native 2, tribal 0, religion 3, republic or
		// dictatorship 4, monarchy 5, otherwise 0 (the reform flags; WE_HAVE_GOV_* in FUN_140f3d0xx name them).
		const std::wstring nation_government_name = preview_government_rank_name(catalog, nation_country);
		const std::wstring nation_government_frame = std::to_wstring(
			nation.gov_nomad ? 1 : nation.gov_native ? 2 : nation.gov_tribal ? 0 : nation.gov_religion ? 3 :
			nation.gov_republic || nation.gov_dictatorship ? 4 : nation.gov_monarchy ? 5 : 0);
		values.emplace_back("nation_government_name", nation_government_name);
		values.emplace_back("nation_government_frame", nation_government_frame);
		// strengthen_government (FUN_1403f78e0): the player's own country only; STR_GOV_DO_IT with the cost and the gain
		// line, or the refusal (STR_GOV_NO_POINTS with the cost and the military power); no tooltip without a value.
		{
			const char* refusal = preview_strengthen_government_refusal(catalog, nation);
			const auto gov_text = [&](char const* key) { const auto f = catalog.event_texts.find(key); return f != catalog.event_texts.end() ? f->second : std::wstring{}; };
			const auto gov_replace = [](std::wstring s, std::wstring const& token, std::wstring const& value) {
				for(size_t at = s.find(token); at != std::wstring::npos; at = s.find(token, at + value.size())) s.replace(at, token.size(), value);
				return s;
			};
			const std::wstring cost = std::to_wstring(int(preview_strengthen_government_cost(catalog, nation)));
			std::wstring tip;
			if(std::string_view(refusal) != "-") {
				const auto v = preview_strengthen_government_value(catalog, nation);
				std::wstring line;
				if(!*refusal) {
					wchar_t gain[32];
					std::swprintf(gain, 32, L"%g", preview_strengthen_government_gain(catalog, v));
					line = gov_replace(gov_replace(gov_text("STR_GOV_DO_IT"), L"$COST$", cost), L"$EFFECT$", gov_replace(gov_text(preview_government_value_keys(v)[2]), L"$VAL$", gain));
				} else
					line = gov_replace(gov_replace(gov_text(refusal), L"$COST$", cost), L"$VAL$", std::to_wstring(int(nation.military.power[2])));
				tip = gov_text("STRENGTHEN_GOVERNMENT");
				if(!line.empty()) tip += L"\n" + line;
			}
			// government_upgrade (FUN_1403167b0): UPGRADE_GOV_RANK and the refusal (development: $AMT$ needed, $CUR$ held;
			// prestige: $AMT$ needed); nothing more at the maximum rank.
			{
				const char* rank_refusal = preview_rank_upgrade_refusal(catalog, nation_country);
				std::wstring rank_tip = gov_text("UPGRADE_GOV_RANK");
				if(std::string_view(rank_refusal) != "-" && *rank_refusal) {
					const int next = int(nation.rank) + 1;
					std::wstring line = gov_text(rank_refusal);
					line = gov_replace(line, L"$AMT$", std::to_wstring(int(std::string_view(rank_refusal) == "CANNOT_UPGRADE_RANK_NEED_PRESTIGE" ?
						preview_rank_min_prestige(catalog, next) : preview_rank_min_development(catalog, next))));
					line = gov_replace(line, L"$CUR$", std::to_wstring(nation.total_development));
					if(nation.overlord) line = gov_replace(line, L"$SUBJECTTYPE$", gov_text(nation.subject_type.c_str()));
					while(line.ends_with(L"\n") || line.ends_with(L"\\n")) line.resize(line.size() - (line.ends_with(L"\n") ? 1 : 2));
					if(!line.empty()) rank_tip += L"\n" + line;
				}
				values.emplace_back("nation_can_upgrade_rank", nation_country == campaign_country && campaign_country && !*rank_refusal ? L"yes" : L"");
				values.emplace_back("nation_upgrade_rank_tooltip", rank_tip);
			}
			values.emplace_back("nation_can_strengthen_government", nation_country == campaign_country && campaign_country && !*refusal ? L"yes" : L"");
			values.emplace_back("nation_strengthen_government_tooltip", tip);
		}
		values.emplace_back("nation_religion", nation.religion);
		values.emplace_back("nation_religion_icon", nation_religion_icon);
		values.emplace_back("nation_culture", nation.culture);
		// The government view's culture header (FUN_140f37b30, monarch_cultures): the primary culture, then " (" its group ")".
		const std::wstring nation_culture_heading = nation.culture_group.empty() ? nation.culture : nation.culture + L" (" + nation.culture_group + L")";
		values.emplace_back("nation_culture_heading", nation_culture_heading);
		// Its footer (FUN_140f35910, accepted_culture_slots: ACCEPTED_CULTURES_COUNT): $CURR$ is the accepted cultures beside the
		// primary one; $MAX$ (FUN_1402faaf0) the num_accepted_cultures modifier (base_values 2, technology, reforms), whole
		// slots, plus cultures promoted for free (FREE_CULTURES_DESC), which Mercator does not track: 0 here.
		std::wstring nation_culture_slots;
		if(const auto slots_text = catalog.event_texts.find("ACCEPTED_CULTURES_COUNT"); slots_text != catalog.event_texts.end() && !slots_text->second.empty()) {
			nation_culture_slots = slots_text->second;
			const auto put = [&](std::wstring_view mark, std::wstring const& value) {
				for(size_t at; (at = nation_culture_slots.find(mark)) != std::wstring::npos;) nation_culture_slots.replace(at, mark.size(), value);
			};
			put(L"$CURR$", std::to_wstring(nation.accepted_cultures.empty() ? 0 : nation.accepted_cultures.size() - 1));
			put(L"$MAX$", std::to_wstring(int(std::floor(preview_country_modifier(nation, "num_accepted_cultures") + 1e-9))));
		}
		values.emplace_back("nation_culture_slots", nation_culture_slots);
		values.emplace_back("nation_technology_group", nation.technology_group);
		values.emplace_back("nation_unit_tech", nation_unit_tech);
		static constexpr std::array<std::string_view, 7> unit_keys{"nation_unit_infantry", "nation_unit_cavalry",
			"nation_unit_artillery", "nation_unit_heavy_ship", "nation_unit_light_ship", "nation_unit_galley", "nation_unit_transport"};
		for(size_t k = 0; k < unit_keys.size(); ++k) values.emplace_back(unit_keys[k], nation.units[k]);
		values.emplace_back("nation_technology", nation_tech);
		values.emplace_back("nation_ruler", nation.ruler);
		values.emplace_back("nation_heir", nation.heir);
		values.emplace_back("nation_ruler_adm", nation_skills[0]);
		values.emplace_back("nation_ruler_dip", nation_skills[1]);
		values.emplace_back("nation_ruler_mil", nation_skills[2]);
		values.emplace_back("nation_ideas", nation.national_ideas);
		// The country selection (frontend.gui singleplayer; eu4.exe gamesetup.cpp, its strings beside the widget names):
		// selected_nation_status_label is INDEPENDANT, or SUBJECT_OF with the subject type and overlord; selected_ruler the
		// ruler's title, name and dynasty; fort_value the fort levels summed (FRONTEND_COUNTRY_FORTS_DESC); and
		// national_ideagroup_name the idea group's name with a colon (fe_lobby_fra.png: "French Ideas:").
		const auto text_of = [&](std::string const& key) -> std::wstring {
			const auto found = catalog.event_texts.find(key);
			return found != catalog.event_texts.end() ? found->second : std::wstring{};
		};
		std::wstring lobby_status = text_of("INDEPENDANT");
		if(nation.overlord && nation.overlord < catalog.countries.size()) {
			lobby_status = text_of("SUBJECT_OF");
			auto subject_type = text_of(nation.subject_type);
			if(subject_type.empty()) subject_type = simple_fs::utf8_to_native(nation.subject_type);
			for(auto [mark, value] : {std::pair<std::wstring_view, std::wstring>{L"$SUBJECTTYPE$", subject_type}, {L"$LORD$", catalog.countries[nation.overlord].name}})
				for(size_t at; (at = lobby_status.find(mark)) != std::wstring::npos;) lobby_status.replace(at, mark.size(), value);
		}
		values.emplace_back("nation_status", lobby_status);
		std::wstring lobby_ruler = nation.ruler;
		if(!nation.ruler_dynasty.empty() && !lobby_ruler.empty()) lobby_ruler += L" " + nation.ruler_dynasty;
		if(const auto title = preview_court_title(catalog, nation_country, preview_court_member::ruler, nation.ruler_female); !title.empty() && !lobby_ruler.empty())
			lobby_ruler = title + L" " + lobby_ruler;
		values.emplace_back("nation_ruler_titled", lobby_ruler);
		const std::wstring lobby_fort_level = std::to_wstring(int(std::lround(nation.fort_level_total)));
		values.emplace_back("nation_fort_level", lobby_fort_level);
		std::wstring lobby_techgroup_frame;
		if(const auto group = std::ranges::find(catalog.tech_group_order, nation.technology_group_key); group != catalog.tech_group_order.end())
			lobby_techgroup_frame = std::to_wstring(group - catalog.tech_group_order.begin() + 1);
		values.emplace_back("nation_techgroup_frame", lobby_techgroup_frame);
		// The count icons' tooltips: FRONTEND_COUNTRY_<X> over FRONTEND_COUNTRY_<X>_DESC with $COUNTRY$.
		const auto lobby_tip = [&](std::string const& key) {
			std::wstring desc = text_of(key + "_DESC");
			for(size_t at; (at = desc.find(L"$COUNTRY$")) != std::wstring::npos;) desc.replace(at, 9, nation.name);
			return text_of(key) + L"\n" + desc;
		};
		const std::wstring lobby_tip_provinces = lobby_tip("FRONTEND_COUNTRY_PROVINCES"), lobby_tip_economy = lobby_tip("FRONTEND_COUNTRY_ECONOMY"),
			lobby_tip_forts = lobby_tip("FRONTEND_COUNTRY_FORTS");
		values.emplace_back("lobby_tip_provinces", lobby_tip_provinces);
		values.emplace_back("lobby_tip_economy", lobby_tip_economy);
		values.emplace_back("lobby_tip_forts", lobby_tip_forts);
		const std::wstring lobby_ideas_label = nation.national_ideas.empty() ? std::wstring{} : nation.national_ideas + L":";
		values.emplace_back("nation_ideas_label", lobby_ideas_label);
		values.emplace_back("nation_traditions", nation.traditions);
		values.emplace_back("ledger_nation_count", ledger_count);
		values.emplace_back("nation_has_missions", nation.missions.empty() ? L"" : L"yes");
		values.emplace_back("nation_religion_group", nation.religion_group);
		values.emplace_back("nation_has_subjects", nation.subjects.empty() ? L"" : L"yes");
		// Policies (countrydecisionsview.cpp FUN_140fcb190): per category the capacity (FUN_140959a80:
		// NCountry.BASE_POSSIBLE_POLICIES + possible_policy + possible_<category>_policy), green while fewer policies are
		// active than that, and the monthly cost of the active ones beyond the free (preview_policy_cost). Active policies
		// fill the first slots (repealed by a click); then the slots show the free ones (GFX_policy_icon_frame_free, BASE_FREE_POLICIES +
		// free_<category>_policy), then empty frames up to the capacity.
		{
			auto const& policy_country = catalog.countries[nation_country];
			static constexpr std::array<char const*, 3> categories{"adm", "dip", "mil"};
			for(size_t kind = 0; kind < categories.size(); ++kind) {
				const std::string c = categories[kind];
				const int capacity = int(catalog.defines.get("NCountry.BASE_POSSIBLE_POLICIES", 3) +
					preview_country_modifier(policy_country, "possible_policy") + preview_country_modifier(policy_country, "possible_" + c + "_policy"));
				const int free = int(catalog.defines.get("NCountry.BASE_FREE_POLICIES", 1) + preview_country_modifier(policy_country, "free_" + c + "_policy"));
				std::vector<preview_country::active_policy> enacted;
				for(auto const& a : policy_country.active_policies) if(a.category == kind) enacted.push_back(a);
				const int active_policies = int(enacted.size());
				tech_values.emplace_back("policy_" + c + "_capacity", (active_policies < capacity ? L"\u00a7G" : L"\u00a7Y") + std::to_wstring(capacity) + L"\u00a7!");
				const long long cost = std::llround(preview_policy_cost(catalog.defines, policy_country, kind));
				tech_values.emplace_back("policy_" + c + "_cost", (cost ? L"\u00a7R" : L"\u00a7Y") + std::to_wstring(cost) + L"\u00a7!"); // FUN_1414be9f0 writes zero as §Y0§!
				const bool own = nation_country == campaign_country;
				for(int k = 1; k <= 5; ++k) {
					const std::string slot = "policy_" + c + "_slot_" + std::to_string(k);
					if(k <= active_policies) {
						// An active policy: its name, and the repeal (locked until preview_policy_repeal_day).
						auto const& a = enacted[size_t(k - 1)];
						auto const& policy = catalog.policies[a.policy];
						tech_values.emplace_back(slot + "_active", L"yes");
						tech_values.emplace_back(slot + "_name", policy.title);
						const int from = preview_policy_repeal_day(catalog, policy_country, a.policy);
						std::wstring tip = policy.title + L"\n" + policy.effect_text;
						if(own) tip += int(catalog.today) >= from ? L"\nClick to repeal." : L"\nLocked for " + std::to_wstring((from - int(catalog.today) + 364) / 365) + L" more years.";
						tech_values.emplace_back(slot + "_tip", tip);
						continue;
					}
					if(k <= std::min(capacity, free)) tech_values.emplace_back(slot + "_free", L"yes");
					else if(k <= capacity) tech_values.emplace_back(slot + "_empty", L"yes");
					if(own && k <= capacity) tech_values.emplace_back(slot + "_open", L"yes");
				}
			}
		}
		// Stability and expansion page (countrystabilityview, FUN_140f87e80).
		std::vector<size_t> disaster_rows;
		if(nation_country < catalog.countries.size()) {
			auto const& k = catalog.countries[nation_country];
			const auto fixed = [](double v, int places) { wchar_t b[48]; std::swprintf(b, 48, L"%.*f", places, v); return std::wstring(b); };
			const auto thousandths = [](double v) { return std::llround(v * 1000.0); };
			// WAREX_PROGRESS "$CURRENT$/$MAX$": the war exhaustion with two decimals over NCountry.MAX_WAR_EXHAUSTION; the bar
			// is their ratio.
			const double max_we = catalog.defines.get("NCountry.MAX_WAR_EXHAUSTION", 20);
			tech_values.emplace_back("stab_warex", fixed(k.war_exhaustion, 2) + L"/" + std::to_wstring(std::lround(max_we)));
			tech_values.emplace_back("stab_warex_fill", fixed(max_we > 0 ? std::clamp(k.war_exhaustion / max_we, 0.0, 1.0) : 0.0, 3));
			// warex_development_icon: the monthly war_exhaustion modifier; below -0.1 frame 1, below 0 frame 2, 0 frame 3,
			// above 0.1 frame 5, else 4 (DAT_141dc19ec = -0.1, DAT_141dc1528 = 0.1).
			const auto we_change = thousandths(preview_country_modifier(k, "war_exhaustion"));
			tech_values.emplace_back("stab_warex_frame", we_change < -100 ? L"1" : we_change < 0 ? L"2" : we_change == 0 ? L"3" : we_change > 100 ? L"5" : L"4");
			// Stability bars: below 0 the negative bar (black over red) shows 100 - |s|/3, else it is full and the positive
			// (green over black) shows s/3; the value and stability_progress_threshold move 16 px a point
			// (stability_progress_threshold_move).
			const auto stab = thousandths(k.stability);
			const auto share = [](long long a) { return double((std::llabs(a) * 100 / 3 + 500) / 1000) / 100.0; };
			tech_values.emplace_back("stab_negative_fill", fixed(stab < 0 ? 1.0 - share(stab) : 1.0, 2));
			tech_values.emplace_back("stab_positive_fill", fixed(stab < 0 ? 0.0 : share(stab), 2));
			const long long stab_points = std::clamp<long long>(stab / 1000, -3, 3);
			tech_values.emplace_back("stab_at_" + std::to_string(stab_points + 3), L"yes");
			// overex_progress_value: overextension with one decimal and %.
			tech_values.emplace_back("stab_overex", fixed(k.overextension * 100.0, 1) + L"%");
			// administrative_efficiency_value: the modifier in whole percent (truncated).
			tech_values.emplace_back("stab_admin_efficiency", std::to_wstring(thousandths(preview_country_modifier(k, "administrative_efficiency")) * 100 / 1000) + L"%");
			// GOVCAP_PROGRESS_VALUE "$USED|0$/$CAP|0$" and govcap_progress.
			const double used = preview_governing_used(catalog, unsigned(nation_country)), cap = preview_governing_capacity(k);
			tech_values.emplace_back("stab_govcap", fixed(used, 0) + L"/" + fixed(cap, 0));
			tech_values.emplace_back("stab_govcap_fill", fixed(cap > 0 ? std::clamp(used / cap, 0.0, 1.0) : 0.0, 3));
			// STATES_INFO_TEXT / TERRITORIES_INFO_TEXT "$VAL|Y$ States": the owned areas that are states, and the rest.
			std::set<std::string> owned_areas;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
				if(catalog.owners[p] == nation_country && !catalog.province_profiles[p].area_key.empty()) owned_areas.insert(catalog.province_profiles[p].area_key);
			size_t states = 0;
			for(auto const& area : owned_areas) states += catalog.states.contains(area + "|" + std::to_string(nation_country)) ? 1 : 0;
			tech_values.emplace_back("stab_states", L"§Y" + std::to_wstring(states) + L"§! States");
			tech_values.emplace_back("stab_territories", L"§Y" + std::to_wstring(owned_areas.size() - states) + L"§! Territories");
			// base_unrest_value: the global_unrest modifier with two decimals, "+" when positive.
			const double unrest = preview_country_modifier(k, "global_unrest");
			tech_values.emplace_back("stab_unrest", (thousandths(unrest) > 0 ? L"+" : L"") + fixed(unrest, 2));
			// colonial_growth_value (FUN_1414bca50): signed, green when positive, red when negative.
			for(auto const& [key, shown] : tech_values)
				if(key == "tech_global_colonial_growth" && !shown.empty()) {
					const double growth = std::wcstod(shown.c_str(), nullptr);
					tech_values.emplace_back("stab_growth", growth > 0 ? L"§G+" + fixed(growth, 0) + L"§!" : growth < 0 ? L"§R" + fixed(growth, 0) + L"§!" : L"0");
					break;
				}
			// The progress bars' textures (textureFile1 over textureFile2 of GFX_warex_progressbar, GFX_stability_*_progressbar,
			// GFX_default_progressbar and GFX_rebelsView_progressbar).
			tech_values.emplace_back("stab_tex_black", L"gfx/interface/default_progressbar_w256_h32_black.dds");
			tech_values.emplace_back("stab_tex_brightred", L"gfx/interface/default_progressbar_w256_h32_brightred.dds");
			tech_values.emplace_back("stab_tex_green", L"gfx/interface/default_progressbar_w256_h32_green.dds");
			tech_values.emplace_back("stab_tex_warex", L"gfx/interface/warex_progressbar_w256_h32_green_to_red.dds");
			tech_values.emplace_back("stab_tex_red_small", L"gfx/interface/provinceView_progressbar_w92_h11_red.dds");
			tech_values.emplace_back("stab_tex_black_small", L"gfx/interface/provinceView_progressbar_w92_h11_black.dds");
			tech_values.emplace_back("stab_break_fill", L"0"); // rebels are not simulated: they hold no provinces
			// stability_boost is enabled below +3 (can_increase_stability) when the administrative power covers the cost;
			// overex_manage only with overextended provinces (FUN_140f87e80). Reduce, the native policies and the disasters
			// stay disabled: those actions and disaster progress are not simulated.
			if(k.stability < 3.0 && preview_stability_cost(catalog.defines, k) <= k.military.power[0] &&
				preview_scripted_function(catalog, "can_increase_stability", preview_trigger_scope{&catalog, unsigned(&k - catalog.countries.data()), preview_calendar_year(catalog)})) tech_values.emplace_back("stab_can_boost", L"yes");
			if(k.overextension > 0) tech_values.emplace_back("stab_can_manage", L"yes");
			if(nation_country == campaign_country && preview_can_reduce_war_exhaustion(catalog, k)) tech_values.emplace_back("stab_can_reduce", L"yes");
			tech_values.emplace_back("stab_reduce_cost", std::to_wstring(std::llround(preview_reduce_war_exhaustion_cost(catalog, k))));
			tech_values.emplace_back("stab_reduce_amount", fixed(catalog.defines.get("NCountry.WAREXHAUSTION_REDUCTION", 2.0), 0));
			tech_values.emplace_back("stab_checked_frame", L"2"); // show_subject_revolts starts on (frame = 2)
			// disasters_box (FUN_140f86bd0): the disasters whose potential holds, in file order.
			if(management_page == preview_management_page::stability) {
				const preview_trigger_scope scope{&catalog, nation_country, event_year, 0, nation_country};
				for(size_t d = 0; d < catalog.disasters.size(); ++d) {
					auto const& disaster = catalog.disasters[d];
					if(disaster.potential && preview_eval_trigger(*catalog.event_documents[disaster.document], disaster.potential, scope) != true) continue;
					disaster_rows.push_back(d);
				}
			}
			// Each slot: its icon, the progress bar (disaster_item's progress, disaster_progress.dds) and a tooltip with the
			// progress and this month's change (DISASTER_PROGRESS_WHERE / _WHY are not built), or that it is running.
			tech_values.emplace_back("stab_disaster_bar_texture", L"gfx/interface/disaster_progress.dds");
			for(size_t slot = 0; slot < 7 && slot < disaster_rows.size(); ++slot) {
				const auto d = disaster_rows[slot];
				auto const& disaster = catalog.disasters[d];
				const auto name = "stab_disaster_" + std::to_string(slot + 1);
				tech_values.emplace_back(name, L"GFX_disaster_" + simple_fs::utf8_to_native(disaster.key));
				const bool under_way = preview_disaster_running(k, int(d));
				const int progress = under_way ? 100000 : preview_disaster_progress(k, int(d));
				tech_values.emplace_back(name + "_fill", std::to_wstring(progress / 100000.0));
				std::wstring tip = L"\u00a7Y" + localised_text(disaster.key) + L"\u00a7!\n";
				if(under_way) tip += L"This disaster is under way.";
				else {
					const bool down = preview_disaster_block_true(catalog, nation_country, disaster, disaster.can_stop);
					const int change = k.disaster_moving.size() > d && k.disaster_moving[d] ? preview_disaster_change(catalog, nation_country, disaster, down)
						: (preview_disaster_holds(catalog, nation_country, disaster, disaster.can_start) && !down ? preview_disaster_change(catalog, nation_country, disaster, false) : 0);
					tip += L"Progress: " + fixed(progress / 1000.0, 1) + L"% (" + (change >= 0 ? L"+" : L"") + fixed(change / 1000.0, 2) + L" monthly)";
				}
				tech_values.emplace_back(name + "_tip", std::move(tip));
			}
		}
		// Military page with Cradle of Civilization (flag 0x14233ff24, FUN_140fbc0a0): the view moves down by the
		// army_professionalism window's height (16) and shows CoCbackground; title and close button stay. Markers
		// (FUN_140fac8b0) sit at professionalism_marker_template (5, -1) + level x the bar's 483 width (fixed point, below), enabled
		// once the country's professionalism reaches the level.
		if(nation_country < catalog.countries.size() &&
				std::ranges::find(catalog.active_dlcs, std::string("Cradle of Civilization")) != catalog.active_dlcs.end()) {
			auto const& k = catalog.countries[nation_country];
			tech_values.emplace_back("mil_coc", L"yes");
			tech_values.emplace_back("mil_coc_offset", L"0,16");
			// GFX_army_professionalism_bar is a progressbartype: textureFile1 is the fill.
			tech_values.emplace_back("mil_tex_prof_bar", L"gfx/interface/army_professionalism/pa_progress_bar.dds");
			tech_values.emplace_back("mil_prof_fill", std::to_wstring(std::clamp(k.army_professionalism, 0.0, 1.0)));
			for(size_t m = 0; m < catalog.professionalism_markers.size() && m < 8; ++m) {
				auto const& [level, sprite] = catalog.professionalism_markers[m];
				const auto key = "mil_marker_" + std::to_string(m + 1);
				tech_values.emplace_back(key + "_sprite", simple_fs::utf8_to_native(sprite));
				// FUN_140fac8b0 in eu4.exe's fixed point: the level is held in 1/32768ths, read back as whole thousandths
				// (x 0x1f40000 >> 0x1e, truncated), then x 483 / 1000: 0.4 gives 399 -> 192, not floor(193.2).
				const long long fixed = (long long)(level * 32768.0);
				const long long thousandths = fixed * 1000 / 32768;
				tech_values.emplace_back(key + "_offset", std::to_wstring(thousandths * 483 / 1000) + L",0");
				if(k.army_professionalism >= level) tech_values.emplace_back(key + "_enabled", L"yes");
			}
		}
		// naval_doctrine_button: shown with Rule Britannia (flag 0x14233ff38, bit 0x1000 in FUN_140cc5ba0), frame 1 with no
		// doctrine chosen (country +0x9a60); enabled from a naval force limit (DAT_14233db0c) not traced, so left disabled.
		if(std::ranges::find(catalog.active_dlcs, std::string("Rule Britannia")) != catalog.active_dlcs.end()) {
			tech_values.emplace_back("mil_rule_britannia", L"yes");
			tech_values.emplace_back("mil_doctrine_frame", L"1");
		}
		// Religion page (countryreligionview, FUN_140fe8190 / FUN_140fec140).
		if(nation_country < catalog.countries.size()) {
			auto const& k = catalog.countries[nation_country];
			const auto fixed = [](double v, int places) { wchar_t b[48]; std::swprintf(b, 48, L"%.*f", places, v); return std::wstring(b); };
			// val_tolerance_*: rounded to a tenth, red below -1, yellow below 2, green from 2.
			static constexpr std::array<char const*, 3> tolerance_keys{"tolerance_own", "tolerance_heretic", "tolerance_heathen"};
			for(size_t i = 0; i < 3; ++i) {
				const double v = std::round(preview_country_modifier(k, tolerance_keys[i]) * 10.0) / 10.0;
				tech_values.emplace_back(std::string("rel_") + tolerance_keys[i], (v < -1.0 ? L"§R" : v < 2.0 ? L"§Y" : L"§G") + fixed(v, 1) + L"§!");
			}
			// icon_tolerance_heretic / _heathen: over the religion database, enabled religions other than the state one, the
			// one in the same group (heretic) or another group (heathen) with the highest count in the country's per-religion
			// array (+0x20c0; taken here as its provinces of that religion), the first on a tie; frame 1 when none.
			std::unordered_map<std::string, int> held;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
				if(catalog.owners[p] == nation_country) {
					++held[catalog.province_profiles[p].religion_key];
					if(catalog.province_profiles[p].religion_key != k.religion_key) religion_other_rows.push_back(uint16_t(p));
				}
			int best_heretic = -1, best_heathen = -1;
			unsigned heretic_icon = 1, heathen_icon = 1;
			for(auto const& faith : catalog.religion_order) {
				if(faith.key.empty() || faith.key == k.religion_key) continue;
				if(const auto enabled = catalog.religion_enabled.find(faith.key); enabled != catalog.religion_enabled.end() && !enabled->second) continue;
				const auto found = held.find(faith.key);
				const int count = found != held.end() ? found->second : 0;
				if(faith.group == k.religion_group_key) { if(best_heretic < count) { best_heretic = count; heretic_icon = faith.icon; } }
				else if(best_heathen < count) { best_heathen = count; heathen_icon = faith.icon; }
			}
			// current_religion_icon (FUN_140fe7df0): 62 px (0x3e) right when there is no secondary religion, no religious
			// school window and nothing in religion_sub_modifiers_listbox (taken as empty).
			bool schools = false;
			for(auto const& faith : catalog.religion_order) if(faith.key == k.religion_key) schools = faith.schools;
			if(k.secondary_religion_key.empty() && !schools) tech_values.emplace_back("rel_icon_shift", L"yes");
			tech_values.emplace_back("rel_heretic_icon", std::to_wstring(heretic_icon));
			tech_values.emplace_back("rel_heathen_icon", std::to_wstring(heathen_icon));
			// religiousunity_value: whole percent. Taken as the state religion's share of the owned development (inferred;
			// FUN_1403b4780 is not traced), at most 100%.
			double faithful = 0, total = 0;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
				if(catalog.owners[p] == nation_country) {
					auto const& d = catalog.province_profiles[p].development;
					const double dev = double(d[0] + d[1] + d[2]);
					total += dev;
					if(catalog.province_profiles[p].religion_key == k.religion_key) faithful += dev;
				}
			tech_values.emplace_back("rel_unity", std::to_wstring(total > 0 ? int(std::min(100.0, faithful * 100.0 / total)) : 100) + L"%");
			if(religion_other_rows.empty()) tech_values.emplace_back("rel_full_unity", L"yes");
			tech_values.emplace_back("rel_unchecked_frame", L"1"); // show_subjects starts off
			// missionary_strength_value MISSIONARY_STRENGTH "$VAL|1+%$": one decimal, signed colour.
			// EU4 colours it by sign but prints no "+" (the reference shows 2.0% in green).
			const auto signed_percent = [&](double v) {
				const double r = std::round(v * 1000.0) / 10.0;
				return (r > 0 ? L"§G" : r < 0 ? L"§R" : L"§Y") + fixed(r, 1) + L"%§!";
			};
			tech_values.emplace_back("rel_missionary_strength", signed_percent(nation.missionary_strength));
			// Catholic window: papal_influence_value (two decimals), reform_desire_value (whole percent; reform desire is not
			// simulated: 0), reform_resistance_value (global_religious_conversion_resistance as MISSIONARY_STRENGTH).
			if(catalog.papacy_active.contains(k.religion_key)) {
				tech_values.emplace_back("rel_papacy", L"yes");
				tech_values.emplace_back("rel_papal_influence", fixed(k.papal_influence, 2));
				tech_values.emplace_back("rel_reform_desire", L"0%");
				tech_values.emplace_back("rel_reform_resistance", signed_percent(preview_country_modifier(k, "global_religious_conversion_resistance")));
			}
			// defender_of_the_faith_tier: the tier whose [range_from, range_to[ holds the countries of the state religion.
			std::set<unsigned> owners;
			for(size_t p = 1; p < catalog.owners.size(); ++p) if(catalog.owners[p]) owners.insert(catalog.owners[p]);
			size_t faithful_countries = 0;
			for(const auto holder : owners) if(holder < catalog.countries.size() && catalog.countries[holder].religion_key == k.religion_key) ++faithful_countries;
			int tier = 0;
			for(auto const& [level, from] : catalog.defender_tiers) if(double(faithful_countries) >= from && level > tier) tier = level;
			// The tier frame and the emperor button need the Emperor DLC (flag 0x14233ff44, mask bit 0x8000 in FUN_140cc5ba0).
			if(std::ranges::find(catalog.active_dlcs, std::string("Emperor")) != catalog.active_dlcs.end()) {
				tech_values.emplace_back("rel_emperor", L"yes");
				if(tier > 0) tech_values.emplace_back("rel_defender_tier", std::to_wstring(tier));
			}
			if(const auto found_rows = catalog.religion_modifier_rows.find(k.religion_key); found_rows != catalog.religion_modifier_rows.end()) religion_modifiers = &found_rows->second;
		}
		// countrymissionsview_country_list: the viewed country, then its subjects (each has a mission tree to browse) in
		// country-tag order (France: Armagnac, Auvergne, Bourbonnais, Foix, Orleans in the live view), the reverse of the
		// subjects view's order kept in nation.subjects.
		tech_values.emplace_back("missions_country_1_tag", simple_fs::utf8_to_native(catalog.countries[nation_country].tag));
		for(size_t k = 0; k < nation.subjects.size() && k + 2 <= 14; ++k)
			tech_values.emplace_back("missions_country_" + std::to_string(k + 2) + "_tag",
				simple_fs::utf8_to_native(catalog.countries[nation.subjects[nation.subjects.size() - 1 - k].first].tag));
		values.emplace_back("trade_efficiency", trade_efficiency);
		values.emplace_back("trade_range", trade_range);
		values.emplace_back("trade_merchants", merchants);
		values.emplace_back("trade_home_node", home_node_name);
		values.emplace_back("stability_overextension", overextension);
		values.emplace_back("stability_uncored_provinces", uncored_count);
		static constexpr std::array<std::string_view, 3> reform_name_keys{"reform_1_name", "reform_2_name", "reform_3_name"};
		static constexpr std::array<std::string_view, 3> reform_effect_keys{"reform_1_effect", "reform_2_effect", "reform_3_effect"};
		static constexpr std::array<std::string_view, 3> reform_icon_keys{"reform_1_icon", "reform_2_icon", "reform_3_icon"};
		for(size_t i = 0; i < reform_name_keys.size() && i < nation.reforms.size(); ++i) {
			values.emplace_back(reform_name_keys[i], nation.reforms[i].name);
			values.emplace_back(reform_effect_keys[i], nation.reforms[i].effect);
			values.emplace_back(reform_icon_keys[i], nation.reforms[i].icon);
		}
		values.emplace_back("nation_estates_known", nation.estates_known ? L"yes" : L"");
		values.emplace_back("court_ruler", court_ruler);
		values.emplace_back("court_ruler_age", court_ruler_age);
		values.emplace_back("court_heir", court_heir);
		values.emplace_back("court_heir_age", court_heir_age);
		values.emplace_back("court_heir_adm", heir_skills[0]);
		values.emplace_back("court_heir_dip", heir_skills[1]);
		values.emplace_back("court_heir_mil", heir_skills[2]);
		{
			// Advisors (eu4_preview_advisors.hpp): the three seats, the consort, and the pool for the player's own court.
			static constexpr std::array<wchar_t const*, 3> seat_names{L"Administrative", L"Diplomatic", L"Military"};
			const int year = event_year;
			for(size_t k = 0; k < 3; ++k) {
				court_texts[k] = std::wstring(seat_names[k]) + L": ";
				if(nation.advisors[k]) {
					auto const& a = *nation.advisors[k];
					const auto* t = preview_advisor_type(catalog, a.type);
					wchar_t salary[32];
					std::swprintf(salary, 32, L"%.2f", preview_advisor_salary(catalog, nation, a, year));
					court_texts[k] += a.name + L", " + (t ? t->name : simple_fs::utf8_to_native(a.type)) + L" (skill " + std::to_wstring(a.skill) + L"), " + salary + L" a month";
					values.emplace_back(std::string("court_advisor_") + char('1' + k) + "_hired", L"yes");
					if(preview_can_promote(catalog, nation, k, year)) values.emplace_back(std::string("court_advisor_") + char('1' + k) + "_promote", L"yes");
				} else court_texts[k] += L"none";
				values.emplace_back(std::string("court_advisor_") + char('1' + k), court_texts[k]);
			}
			court_texts[3] = nation.has_consort ? L"Consort: " + with_dynasty(nation.consort_name, nation.consort_dynasty) + L" (" +
				std::to_wstring(nation.consort_skills[0]) + L"/" + std::to_wstring(nation.consort_skills[1]) + L"/" + std::to_wstring(nation.consort_skills[2]) + L")" :
				std::wstring(L"No consort.");
			values.emplace_back("court_consort", court_texts[3]);
			court_pool_country = subject == campaign_country ? subject : 0u;
			if(court_pool_country) values.emplace_back("court_pool_shown", L"yes");
		}
		values.emplace_back("nation_tolerance_own", religion_values[0]);
		values.emplace_back("nation_tolerance_heretic", religion_values[1]);
		values.emplace_back("nation_tolerance_heathen", religion_values[2]);
		values.emplace_back("nation_missionary_strength", religion_values[3]);
		values.emplace_back("nation_true_faith_provinces", religion_values[4]);
		values.emplace_back("nation_ambition", nation.ambition);
		static constexpr std::array<std::string_view, 3> idea_summary_picture_keys{"nation_tradition_1_picture",
			"nation_tradition_2_picture", "nation_ambition_picture"};
		static constexpr std::array<std::string_view, 3> idea_summary_value_keys{"nation_tradition_1_value",
			"nation_tradition_2_value", "nation_ambition_value"};
		// The seven-idea strip under the title.
		static constexpr std::array<std::string_view, 7> idea_picture_keys{"nation_idea_1_picture", "nation_idea_2_picture",
			"nation_idea_3_picture", "nation_idea_4_picture", "nation_idea_5_picture", "nation_idea_6_picture", "nation_idea_7_picture"};
		static constexpr std::array<std::string_view, 7> idea_name_keys{"nation_idea_1_name", "nation_idea_2_name", "nation_idea_3_name",
			"nation_idea_4_name", "nation_idea_5_name", "nation_idea_6_name", "nation_idea_7_name"};
		static constexpr std::array<std::string_view, 7> idea_effect_keys{"nation_idea_1_effect", "nation_idea_2_effect",
			"nation_idea_3_effect", "nation_idea_4_effect", "nation_idea_5_effect", "nation_idea_6_effect", "nation_idea_7_effect"};
		for(size_t i = 0; i < idea_picture_keys.size() && i < nation.ideas.size(); ++i) {
			values.emplace_back(idea_picture_keys[i], nation.ideas[i].picture);
			values.emplace_back(idea_name_keys[i], nation.ideas[i].name);
			values.emplace_back(idea_effect_keys[i], nation.ideas[i].effect);
			// Unlocked by ideas taken (preview_buy_idea: one per 3 ideas of the chosen groups).
			static constexpr std::array<std::string_view, 7> idea_taken_keys{"nation_idea_1_taken", "nation_idea_2_taken", "nation_idea_3_taken",
				"nation_idea_4_taken", "nation_idea_5_taken", "nation_idea_6_taken", "nation_idea_7_taken"};
			static constexpr std::array<std::string_view, 7> idea_state_keys{"nation_idea_1_state", "nation_idea_2_state", "nation_idea_3_state",
				"nation_idea_4_state", "nation_idea_5_state", "nation_idea_6_state", "nation_idea_7_state"};
			const bool unlocked = i < nation.national_ideas_unlocked;
			values.emplace_back(idea_taken_keys[i], unlocked ? L"yes" : L"");
			values.emplace_back(idea_state_keys[i], unlocked ? L"Unlocked." : L"Locked: unlocked by every 3 ideas taken from idea groups.");
		}
		{
			unsigned taken = 0;
			for(auto const& choice : nation.idea_choices) taken += choice.taken;
			tech_values.emplace_back("nation_ideas_progress_tip", L"National ideas unlocked: " + std::to_wstring(nation.national_ideas_unlocked) + L" of " + std::to_wstring(nation.national_idea_modifiers.size()) +
				L"\nIdeas taken from idea groups: " + std::to_wstring(taken) + L" (each 3 unlock the next national idea).");
		}
		for(size_t i = 0; i < 3; ++i) {
			values.emplace_back(idea_summary_picture_keys[i], nation.idea_summary_pictures[i]);
			// EU4's modifier text (FUN_1414bbe90): green when it adds, red when it takes away. The coloured copy lives in
			// tech_values, which outlives the views in values.
			auto const& summary = nation.idea_summary_values[i];
			tech_values.emplace_back(std::string(idea_summary_value_keys[i]), summary.empty() ? summary : summary.front() == L'-' ?
				L"\u00a7R" + summary + L"\u00a7!" : L"\u00a7G" + summary + L"\u00a7!");
		}
		// The province window's great project entry (provinceview.gui great_projects_window / great_project_entry), filled as
		// FUN_141399a20 does: the picture "GFX_great_project_" + key; the tier 0 icon always and tier N's once reached; the
		// upgrade and boost buttons for the owner (EU4 also for its overlord: not done); boosts enabled while the means are
		// there and the construction unfinished; the progress bar while an upgrade runs; the move button away from the capital.
		// One row per project in the province, in its list order (Paris has Notre Dame and Versailles at the start).
		// The player's war icons (menubar.gui waroverview_shieldItem in WarOverviewButtonList; filled by FUN_1408137c0): one per
		// country at war with the player that leads its side (war +0x48 / +0x78 first), its flag on GFX_shield_medium; "progress"
		// the war score (FUN_140d91d70) as a whole percent; war_enthusiasm_icon GFX_war_enthusiasm_high when the other side's
		// desire for peace (FUN_140d95b20; Mercator: preview_ai_war_enthusiasm, positive when willing) is below
		// NAI.WAR_ENTHUSIASM_HIGH_THRESHOLD (DAT_14233f1a0), _low above NAI.WAR_ENTHUSIASM_LOW_THRESHOLD (DAT_14233f19c),
		// _medium between.
		war_icon_rows.clear();
		if(campaign_country) {
			const unsigned me = unsigned(campaign_country);
			const int high = int(catalog.defines.get("NAI.WAR_ENTHUSIASM_HIGH_THRESHOLD", -20.0));
			const int low = int(catalog.defines.get("NAI.WAR_ENTHUSIASM_LOW_THRESHOLD", 0.0));
			const auto hint = catalog.event_texts.find("WAR_PROGRESS_ICON_D");
			for(auto const& war : catalog.wars) {
				const bool attacking = std::ranges::find(war.attackers, me) != war.attackers.end();
				if(!attacking && std::ranges::find(war.defenders, me) == war.defenders.end()) continue;
				auto const& them = attacking ? war.defenders : war.attackers;
				if(them.empty() || std::ranges::any_of(war_icon_rows, [&](auto const& r) { return r.enemy == them.front(); })) continue;
				const int desire = preview_ai_war_enthusiasm(catalog, war, them.front());
				war_icon_rows.push_back({them.front(), int(std::lround(preview_war_score(catalog, war, attacking))),
					desire < high ? "GFX_war_enthusiasm_high" : desire > low ? "GFX_war_enthusiasm_low" : "GFX_war_enthusiasm_medium",
					war.name + L"\n" + (hint != catalog.event_texts.end() ? hint->second : std::wstring{})});
			}
		}
		// The war overview (waroverview.gui; filled by FUN_141490320, rows by FUN_14148b710) for the war between the player and
		// war_overview_enemy; closed when no such war runs. Header: the war's name, " Started " (STARTED) and the year it was
		// declared (history wars: their file's first add), the casus belli's icon "GFX_" + the CB (shown when that sprite
		// exists), the war goal (its type's name; nowargoal for none). The war score marker (waroverview_icon and _value)
		// moves right of waroverview_icon_offset / _value_offset (112, 49 / 123, 54) by 24 + (s + MAX_WARSCORE) / 200 x 450
		// and down 375 (s the score in percent from the player's side; 200 and 450 DAT_141dc18ec / 141dc1920). Forces: each
		// side's regiments (men, strength x 1000) and ships by kind; losses: the war's battle and attrition losses of
		// regiments and all losses of ships per side (which of the save's loss counts make "ships lost" is not traced).
		// Rows: GFX_war_leader on each side's leader; war capacity WAR_ENTHUSIASM_HIGH / _MEDIUM / _LOW as the icons;
		// war exhaustion to one decimal (country +0xd10 / 1000), stability (+0xbd8 / 1000), economy the monthly balance to two
		// decimals and the ducat sign (approximated by the ledger's income less expenses; EU4 sums country +0x7b4 + 0x7b8 -
		// 0x840 - 0x844). Participation is not modelled ("-"). Not done: sorting, the ticking war score, the war goal's
		// progress bar, battles (NO_BATTLES_YET), unconditional surrender and assume leadership.
		// The declare war dialog (see campaign.gui's declare_war_dialog).
		declare_war_cbs.clear();
		declare_war_allies.clear();
		declare_war_enemies.clear();
		if(declare_war_target && campaign_country && declare_war_target < catalog.countries.size() && declare_war_target != unsigned(campaign_country)) {
			const unsigned me = unsigned(campaign_country), them = declare_war_target;
			const auto loc = [&](std::string const& key) {
				const auto found = catalog.event_texts.find(key);
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(key);
			};
			declare_war_cbs = preview_declarable_casus_belli(catalog, me, them);
			if(!declare_war_cb_set || (!declare_war_cb.empty() && std::ranges::find(declare_war_cbs, declare_war_cb) == declare_war_cbs.end()))
				declare_war_cb = declare_war_cbs.empty() ? std::string{} : declare_war_cbs.front();
			const auto cb_def = catalog.cb_types.find(declare_war_cb);
			auto [attackers, defenders] = preview_war_sides(catalog, me, them, nullptr, cb_def != catalog.cb_types.end() && cb_def->second.coalition);
			declare_war_allies.assign(attackers.begin() + (attackers.empty() ? 0 : 1), attackers.end());
			declare_war_enemies.assign(defenders.begin() + (defenders.empty() ? 0 : 1), defenders.end());
			tech_values.emplace_back("declare_war_shown", L"yes");
			tech_values.emplace_back("dw_title", loc("WARTITLE"));
			tech_values.emplace_back("dw_description", declare_war_cb.empty() ? loc("nocasusbelli_desc") : loc(declare_war_cb + "_desc"));
			tech_values.emplace_back("dw_cbs_title", loc("CASUS_BELLIS"));
			tech_values.emplace_back("dw_no_cb_name", loc("nocasusbelli"));
			tech_values.emplace_back("dw_no_cb_frame", declare_war_cb.empty() ? L"2" : L"1");
			tech_values.emplace_back("dw_allies_title", loc("CALL_ALLIES"));
			tech_values.emplace_back("dw_enemies_title", loc("ENEMY_ALLIES"));
			tech_values.emplace_back("dw_agree", loc("WARTITLE"));
			tech_values.emplace_back("dw_cancel", loc("CANCEL_OFFER"));
			tech_values.emplace_back("dw_left_tag", simple_fs::utf8_to_native(catalog.countries[me].tag));
			tech_values.emplace_back("dw_right_tag", simple_fs::utf8_to_native(catalog.countries[them].tag));
			const auto forces = [&](std::vector<unsigned> const& side, std::string const& prefix) {
				std::array<double, 3> men{};
				for(auto const& army : catalog.armies) {
					if(army.navy || std::ranges::find(side, army.owner) == side.end()) continue;
					for(auto const& unit : army.units) {
						if(unit.type >= catalog.unit_types.size()) continue;
						if(const auto k = preview_loss_slot(catalog, unit.type) / 3; k < 3) men[k] += unit.strength * 1000.0;
					}
				}
				const auto thousands = [](double v) {
					const long long m = std::llround(v);
					return m < 1000 ? std::to_wstring(m) : std::to_wstring(m / 1000) + L"k";
				};
				tech_values.emplace_back("dw_" + prefix + "_infantry_value", thousands(men[0]));
				tech_values.emplace_back("dw_" + prefix + "_cavalry_value", thousands(men[1]));
				tech_values.emplace_back("dw_" + prefix + "_artillery_value", thousands(men[2]));
				tech_values.emplace_back("dw_" + prefix + "_total_amount_value", thousands(men[0] + men[1] + men[2]));
			};
			forces(attackers, "allies");
			forces(defenders, "enemies");
		} else declare_war_target = 0;
		parliament_seat_rows.clear();
		parliament_issue_rows.clear();
		if(campaign_country && preview_has_parliament(catalog, unsigned(campaign_country))) tech_values.emplace_back("nation_has_parliament", L"yes");
		if(parliament_open && (!campaign_country || !preview_has_parliament(catalog, unsigned(campaign_country)))) parliament_open = parliament_choosing = false;
		if(parliament_open) {
			// FUN_1412c1520 (the window) and FUN_1412bfa40 (its texts and tooltips).
			const unsigned me = unsigned(campaign_country);
			auto const& nation_entry = catalog.countries[me];
			const auto loc = [&](std::string const& key, std::wstring const& fallback) { return preview_loc_or(catalog, key, fallback); };
			// "$KEY$" and its formatted forms ("$KEY|Y$"): the value, in the named colour.
			const auto put = [](std::wstring text, std::wstring_view key, std::wstring const& value) {
				const std::wstring_view name = key.substr(0, key.size() - 1); // "$KEY"
				for(size_t at = 0; (at = text.find(name, at)) != std::wstring::npos;) {
					const auto after = at + name.size();
					if(after < text.size() && (text[after] == L'$' || text[after] == L'|')) {
						const auto close = text.find(L'$', after);
						if(close == std::wstring::npos) break;
						// A colour letter after '|' (Y, G, R ...) colours the value, as EU4 does.
						const bool coloured = text[after] == L'|' && after + 1 < close && std::iswupper(text[after + 1]);
						const std::wstring shown = coloured ? std::wstring(L"\u00a7") + text[after + 1] + value + L"\u00a7!" : value;
						text.replace(at, close + 1 - at, shown);
						at += shown.size();
					} else at = after;
				}
				return text;
			};
			std::wstring name = loc(nation_entry.tag + "_parliament_name", {});
			if(name.empty() && !nation_entry.culture_group_key.empty()) name = loc(nation_entry.culture_group_key + "_parliament_name", {});
			if(name.empty()) name = loc("default_parliament_name", L"Parliament");
			static const preview_catalog::parliament_state none{};
			const auto state_it = catalog.parliaments.find(me);
			auto const& state = state_it != catalog.parliaments.end() ? state_it->second : none;
			parliament_seat_rows = preview_parliament_seats(catalog, me);
			const auto issue_text = [&](std::string const& key) {
				const auto found = catalog.modifier_texts.find("parliament_issue_" + key);
				return found != catalog.modifier_texts.end() ? found->second : std::pair<std::wstring, std::wstring>{};
			};
			tech_values.emplace_back("parliament_shown", L"yes");
			tech_values.emplace_back("pw_title", put(put(loc("PARL_TITLE_TEXT", L"$ADJ$ $NAME$"), L"$ADJ$", nation_entry.adjective), L"$NAME$", name));
			tech_values.emplace_back("pw_num_seats", put(loc("PARL_NUM_SEATS", L"Seats ($NUM$)"), L"$NUM$", std::to_wstring(parliament_seat_rows.size())));
			if(!state.issue.empty()) {
				const auto [title, effect] = issue_text(state.issue);
				tech_values.emplace_back("pw_debating", L"yes");
				tech_values.emplace_back("pw_current_issue", put(loc("PARLIAMENT_CURRENT_ISSUE_TITLE", L"Debated Issue: $NAME$"), L"$NAME$", title));
				tech_values.emplace_back("pw_current_effect", effect);
				tech_values.emplace_back("pw_chance_to_win", std::to_wstring(preview_parliament_chance_to_win(state)) + L"%");
				tech_values.emplace_back("pw_chance_to_end", std::to_wstring(preview_parliament_chance_to_end(catalog, me)) + L"%");
				int backing = 0;
				for(auto const& [seat, backs] : state.backing) backing += backs;
				tech_values.emplace_back("pw_chance_tooltip", put(put(put(loc("PARLIAMENT_BACKING_PROG", L"$CURR$ of our $TOTAL$ seats are currently backing us, giving us a $CHANCE$% chance of winning the debate."),
					L"$CURR$", std::to_wstring(backing)), L"$TOTAL$", std::to_wstring(state.backing.size())), L"$CHANCE$", std::to_wstring(preview_parliament_chance_to_win(state))));
				const auto until = preview_parliament_debate_end(catalog, me, state);
				tech_values.emplace_back("pw_end_tooltip", put(put(put(loc("PARLIAMENT_DEBATE_UNTIL", L"The debate will continue until at least $DATE$, after which it has a $CHANCE$% chance of ending each month."),
					L"$DATE$", preview_format_date(catalog, catalog.start_days + until)), L"$CHANCE$", std::to_wstring(preview_parliament_chance_to_end(catalog, me))),
					L"$PRESTIGE$", std::to_wstring(int(catalog.defines.get("NCountry.PARLIAMENT_PRESTIGE_HIT", -20.0)))));
			}
			// The start button (FUN_1412bfa40's start_issue tooltip): NEXT_DEBATE_ALLOWED with the day the enacted issue's
			// years run out, else START_DEBATE_TOOLTIP with its delayed text.
			if(preview_parliament_can_start(catalog, state)) {
				tech_values.emplace_back("pw_can_start", L"yes");
				tech_values.emplace_back("pw_start_tooltip", loc("START_DEBATE_TOOLTIP", L"Start Debate") + L"\n" + put(put(loc("START_DEBATE_TOOLTIP_DELAYED", L""),
					L"$YEARS$", std::to_wstring(catalog.defines.get_int("NCountry.PARLIAMENT_DEBATE_DURATION", 5))), L"$PRESTIGE$", std::to_wstring(int(catalog.defines.get("NCountry.PARLIAMENT_PRESTIGE_HIT", -20.0)))));
			} else if(state.issue.empty())
				tech_values.emplace_back("pw_start_tooltip", put(put(loc("NEXT_DEBATE_ALLOWED", L"Next debate: $DATE$"), L"$NAME$", name),
					L"$DATE$", preview_format_date(catalog, catalog.start_days + state.enacted_until)));
			// Reset (FUN_1412bfa40's reset_button tooltip): RESET_DEBATE, then NO_ACTIVE_DEBATE or the cooldown.
			{
				std::wstring tip = loc("RESET_DEBATE", L"Cancel the current debate in Parliament.");
				if(state.issue.empty()) tip += L"\n" + loc("NO_ACTIVE_DEBATE", L"There is no active debate in Parliament.");
				else if(!preview_parliament_can_reset(catalog, state))
					tip += L"\n" + put(put(loc("RESET_PARLIAMENT_DEBATE_COOLDOWN", L"Reset again on $UNTIL$."), L"$YEARS$", std::to_wstring(catalog.defines.get_int("NCountry.PARLIAMENT_RESET_COOLDOWN", 20))),
						L"$UNTIL$", preview_format_date(catalog, catalog.start_days + state.reset_until));
				else tip += L"\n" + loc("RESET_DEBATE_DELAYED", L"This will allow a new debate to start.");
				if(preview_parliament_can_reset(catalog, state)) tech_values.emplace_back("pw_reset_allowed", L"yes");
				tech_values.emplace_back("pw_reset_tooltip", tip);
			}
			if(!state.enacted.empty() && int(catalog.today) < state.enacted_until) {
				const auto [title, effect] = issue_text(state.enacted);
				tech_values.emplace_back("pw_enacted_label", put(loc("PARLIAMENT_ENACTED_ISSUE_TITLE", L"Enacted Issue: $NAME$"), L"$NAME$", title));
				tech_values.emplace_back("pw_enacted_effect", effect);
			}
			if(parliament_choosing && state.issue.empty()) {
				parliament_issue_rows = state.offered;
				tech_values.emplace_back("pw_choosing", L"yes");
				tech_values.emplace_back("pw_issue_title", put(loc("PARL_ISSUE_TITLE", L"Select Issue to push through $NAME$"), L"$NAME$", name));
			} else parliament_choosing = false;
		}
		war_overview_rows[0].clear();
		war_overview_rows[1].clear();
		if(war_overview_enemy && campaign_country) {
			const unsigned me = unsigned(campaign_country);
			preview_catalog::war const* shown = nullptr;
			bool attacking = false;
			for(auto const& war : catalog.wars) {
				attacking = std::ranges::find(war.attackers, me) != war.attackers.end();
				if(!attacking && std::ranges::find(war.defenders, me) == war.defenders.end()) continue;
				auto const& them = attacking ? war.defenders : war.attackers;
				if(!them.empty() && them.front() == war_overview_enemy) { shown = &war; break; }
			}
			if(!shown) war_overview_enemy = 0;
			else {
				auto const& war = *shown;
				const auto loc = [&](char const* key) {
					const auto found = catalog.event_texts.find(key);
					return found != catalog.event_texts.end() ? found->second : simple_fs::utf8_to_native(key);
				};
				const auto begun = catalog.history_wars.find(war.name);
				const bool from_begun = war.start == 0 && begun != catalog.history_wars.end();
				const int start_day = from_begun ? begun->second.start_days : catalog.start_days + int(war.start);
				const std::string cb = !war.casus_belli.empty() ? war.casus_belli : from_begun ? begun->second.casus_belli : std::string{};
				const std::string goal = !war.war_goal.empty() ? war.war_goal : from_begun ? begun->second.war_goal : std::string{};
				tech_values.emplace_back("war_overview_shown", L"yes");
				tech_values.emplace_back("wo_name", war.name);
				tech_values.emplace_back("wo_start", loc("STARTED") + std::to_wstring(start_day / 365));
				tech_values.emplace_back("wo_cb_sprite", cb.empty() ? std::wstring{} : simple_fs::utf8_to_native("GFX_" + cb));
				tech_values.emplace_back("wo_goal_title", loc("WAR_GOAL"));
				tech_values.emplace_back("wo_goal", goal.empty() ? loc("nowargoal") : loc(goal.c_str()));
				const double max_score = catalog.defines.get("NDiplomacy.MAX_WARSCORE", 100.0);
				const int score = int(std::lround(preview_war_score(catalog, war, attacking)));
				const int shift = int((double(score) * 100.0 / max_score + 100.0) / 200.0 * 450.0);
				tech_values.emplace_back("wo_score", std::to_wstring(score) + L"%");
				tech_values.emplace_back("wo_score_offset", std::to_wstring(shift) + L",0");
				tech_values.emplace_back("wo_close", loc("CLOSE"));
				tech_values.emplace_back("wo_name_header", loc("NAME"));
				tech_values.emplace_back("wo_battles_header", loc("NO_BATTLES_YET"));
				const int high = int(catalog.defines.get("NAI.WAR_ENTHUSIASM_HIGH_THRESHOLD", -20.0));
				const int low = int(catalog.defines.get("NAI.WAR_ENTHUSIASM_LOW_THRESHOLD", 0.0));
				for(int s = 0; s < 2; ++s) {
					auto const& side = (s == 0) == attacking ? war.attackers : war.defenders;
					std::array<double, 3> men{};
					std::array<int, 4> ships{}; // heavy, light, galley, transport
					double lost = 0, attrit = 0, ships_lost = 0;
					for(auto const id : side) {
						auto const& c = catalog.countries[id];
						const int desire = preview_ai_war_enthusiasm(catalog, war, id);
						wchar_t buffer[48];
						std::swprintf(buffer, 48, L"%.1f", c.war_exhaustion);
						std::wstring exhaustion = buffer;
						std::swprintf(buffer, 48, L"%d", int(c.stability));
						std::wstring stability = buffer;
						const auto ledger = preview_monthly_ledger(catalog, id);
						std::swprintf(buffer, 48, L"%.2f\u00a4", ledger.income() - ledger.expenses());
						war_overview_rows[size_t(s)].push_back({id, id == side.front(),
							loc(desire < high ? "WAR_ENTHUSIASM_HIGH" : desire > low ? "WAR_ENTHUSIASM_LOW" : "WAR_ENTHUSIASM_MEDIUM"),
							std::move(exhaustion), std::move(stability), buffer});
						for(auto const& army : catalog.armies) {
							if(army.owner != id) continue;
							for(auto const& unit : army.units) {
								if(unit.type >= catalog.unit_types.size()) continue;
								const auto k = preview_loss_slot(catalog, unit.type) / 3;
								if(army.navy) { if(k >= 3 && k < 7) ++ships[k - 3]; }
								else if(k < 3) men[k] += unit.strength * 1000.0;
							}
						}
						if(const auto part = std::ranges::find(war.participants, id, &preview_catalog::war::participant::country); part != war.participants.end())
							for(size_t k = 0; k < 7; ++k) {
								if(k < 3) { lost += part->losses[k * 3]; attrit += part->losses[k * 3 + 1]; }
								else ships_lost += part->losses[k * 3] + part->losses[k * 3 + 1] + part->losses[k * 3 + 2];
							}
					}
					const std::string p = s == 0 ? "wo_our" : "wo_enemy";
					const auto whole = [](double v) { return std::to_wstring((long long)std::lround(v)); };
					tech_values.emplace_back(p + "inf", whole(men[0]));
					tech_values.emplace_back(p + "cav", whole(men[1]));
					tech_values.emplace_back(p + "art", whole(men[2]));
					tech_values.emplace_back(p + "big", std::to_wstring(ships[0]));
					tech_values.emplace_back(p + "small", std::to_wstring(ships[1]));
					tech_values.emplace_back(p + "gal", std::to_wstring(ships[2]));
					tech_values.emplace_back(p + "trans", std::to_wstring(ships[3]));
					tech_values.emplace_back(p + "_lost", whole(lost));
					tech_values.emplace_back(p + "_attrit", whole(attrit));
					tech_values.emplace_back(p + "_ships_lost", whole(ships_lost));
				}
			}
		}
		great_project_rows.clear();
		if(province_land && !profile.great_projects.empty()) {
			tech_values.emplace_back("gp_shown", L"yes");
			const auto header = preview_localised(catalog, "LEDGER_GREAT_PROJECTS");
			tech_values.emplace_back("gp_header", header.empty() ? preview_script_text("LEDGER_GREAT_PROJECTS") : header);
		}
		for(size_t gp_row = 0; province_land && gp_row < profile.great_projects.size(); ++gp_row) {
			auto const& [gp_key, gp_tier] = profile.great_projects[gp_row];
			auto& row_values = great_project_rows.emplace_back();
			const auto gp_def = catalog.great_project_defs.find(gp_key);
			const auto gp_loc = [&](std::string_view key) {
				auto text = preview_localised(catalog, std::string(key));
				return text.empty() ? preview_script_text(key) : text;
			};
			// $KEY$ and $KEY|Y$ or $KEY|%1Y$ (a yellow value) in a localised text.
			const auto gp_fill = [](std::wstring text, std::wstring_view key, std::wstring const& value) {
				for(size_t at = 0; (at = text.find(L"$" + std::wstring(key), at)) != text.npos;) {
					const size_t after = at + 1 + key.size();
					if(after >= text.size() || (text[after] != L'$' && text[after] != L'|')) { at = after; continue; } // a longer key
					const size_t close = text.find(L'$', after);
					if(close == text.npos) break;
					// The format after '|' (Y, %1Y: yellow; the digits are decimals, given here by the caller).
					const bool yellow = text[after] == L'|' && text.substr(after, close - after).find(L'Y') != std::wstring::npos;
					text.replace(at, close - at + 1, yellow ? L"\u00a7Y" + value + L"\u00a7!" : value);
				}
				return text;
			};
			const std::wstring gp_name = gp_loc(gp_key);
			const std::wstring gp_type = gp_loc(gp_def != catalog.great_project_defs.end() && gp_def->second.type == "canal" ? "CANAL_TYPE_NAME" : "MONUMENT_TYPE_NAME");
			const std::string picture = "GFX_great_project_" + gp_key;
			row_values.emplace_back("row_gp_picture", simple_fs::utf8_to_native(named_artwork(picture) ? picture : std::string("GFX_great_project_place_holder")));
			row_values.emplace_back("row_gp_name", gp_name);
			static constexpr std::array<char const*, 4> tier_names{"TIER_0_DESCRIPTION", "TIER_1_DESCRIPTION", "TIER_2_DESCRIPTION", "TIER_3_DESCRIPTION"};
			for(int t = 0; t < 4; ++t) {
				const std::string n = std::to_string(t);
				if(t <= gp_tier) row_values.emplace_back("row_gp_tier" + n, L"yes");
				// FUN_14139ac40: the tier's description against the current one.
				const char* how = t < gp_tier ? "WORSE_TIER_DESCRIPTION" : t == gp_tier ? "MATCHING_TIER_DESCRIPTION" : "BETTER_TIER_DESCRIPTION";
				row_values.emplace_back("row_gp_tier" + n + "_tip", gp_fill(gp_fill(gp_loc(how), L"TYPE", gp_type), L"TIERDESCRIPTION", gp_loc(tier_names[size_t(t)])));
			}
			const unsigned gp_player = campaign_country ? unsigned(campaign_country) : 0u;
			const bool gp_ours = gp_player && owner == gp_player;
			if(gp_ours) {
				row_values.emplace_back("row_gp_ours", L"yes");
				// The upgrade (UPGRADE_GREAT_PROJECT_COST, or why not).
				std::wstring tip;
				if(gp_tier >= 3) tip = gp_fill(gp_loc("CANNOT_UPGRADE_GREAT_PROJECT_ALREADY_AT_MAX"), L"TYPE", gp_type);
				else {
					const double cost = preview_great_project_upgrade_cost(catalog, gp_player, uint16_t(province), gp_key, gp_tier + 1);
					const unsigned days = preview_great_project_upgrade_days(catalog, gp_player, uint16_t(province), gp_key, gp_tier + 1);
					wchar_t buffer[32];
					swprintf(buffer, 32, L"%.2f", cost);
					tip = gp_fill(gp_fill(gp_fill(gp_fill(gp_loc("UPGRADE_GREAT_PROJECT_COST"), L"TYPE", gp_type), L"NAME", gp_name), L"COST", buffer),
						L"UPGRADE_TIME_DAYS", std::to_wstring(days));
					tip = gp_fill(gp_fill(tip, L"COST_BREAKDOWN", L""), L"UPGRADE_TIME_DAYS_DESC", L"");
					if(preview_can_upgrade_great_project(catalog, gp_player, uint16_t(province), gp_key)) row_values.emplace_back("row_gp_upgrade_ok", L"yes");
				}
				row_values.emplace_back("row_gp_upgrade_tip", tip);
				for(const bool manpower : {false, true}) {
					const auto terms = preview_great_project_boost_terms(catalog, manpower);
					const auto refusal = preview_great_project_boost_refusal(catalog, gp_player, uint16_t(province), gp_key, manpower);
					const std::string k = manpower ? "gp_manpower" : "gp_money";
					std::wstring boost_tip;
					if(refusal.empty()) {
						row_values.emplace_back("row_" + k + "_ok", L"yes");
						const std::wstring amount = std::to_wstring((long long)terms.cost);
						boost_tip = gp_fill(gp_fill(gp_loc(manpower ? "SPEND_MANPOWER_TO_BOOST_PROGRESS" : "SPEND_MONEY_TO_BOOST_PROGRESS"), manpower ? L"NUMBER" : L"COST", amount),
							L"DAYS", std::to_wstring(terms.days)) + L"\n" +
							gp_fill(gp_fill(gp_loc(manpower ? "SHIFT_SPEND_MANPOWER_TO_BOOST_PROGRESS" : "SHIFT_SPEND_MONEY_TO_BOOST_PROGRESS"), manpower ? L"NUMBER" : L"COST", amount),
							L"DAYS", std::to_wstring(terms.days));
					} else boost_tip = gp_loc(refusal);
					row_values.emplace_back("row_" + k + "_tip", boost_tip);
				}
				if(owner < catalog.countries.size() && catalog.countries[owner].capital != province) {
					row_values.emplace_back("row_gp_move_shown", L"yes");
					row_values.emplace_back("row_gp_move_tip", gp_fill(gp_fill(gp_fill(gp_loc("MOVE_GREAT_PROJECT"), L"TYPE", gp_type), L"NAME", gp_name),
						L"PROVINCE", catalog.province_name(catalog.countries[owner].capital)) + L"\n\nMoving great projects is not simulated yet.");
				}
			}
			if(const auto* up = preview_great_project_upgrading(catalog, uint16_t(province), gp_key); up && up->country == gp_player) {
				row_values.emplace_back("row_gp_upgrading", L"yes");
				// GFX_provinceView_progressbar is a progressbartype: its green textureFile1, cut to the elapsed share.
				row_values.emplace_back("row_gp_progress_texture", L"gfx/interface/provinceView_progressbar_w92_h11_green.dds");
				const double span = std::max(1.0, double(up->end) - double(up->start));
				row_values.emplace_back("row_gp_progress_fill", std::to_wstring(std::clamp((double(catalog.today) - double(up->start)) / span, 0.0, 1.0)));
				static constexpr std::array<int, 13> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
				static constexpr std::array<char const*, 12> months{"January", "February", "March", "April", "May", "June",
					"July", "August", "September", "October", "November", "December"};
				const int when = catalog.start_days + up->end, day_of_year = when % 365;
				size_t m = 0;
				while(m < 11 && day_of_year >= before[m + 1]) ++m;
				const std::wstring date = std::to_wstring(day_of_year - before[m] + 1) + L" " + gp_loc(months[m]) + L" " + std::to_wstring(when / 365);
				row_values.emplace_back("row_gp_progress_tip", gp_fill(gp_fill(gp_fill(gp_loc("GREAT_PROJECT_UPGRADE_CONSTRUCTION_DESC"), L"TYPE", gp_type),
					L"NAME", gp_name), L"DATE", date));
				// The confirm dialog's CANCEL_GREAT_PROJECT_UPGRADE_PROGRESS share (FUN_141398460) under the button's title.
				row_values.emplace_back("row_gp_cancel_ok", L"yes");
				const double share = preview_great_project_cancel_share(catalog, *up);
				wchar_t share_text[16];
				std::swprintf(share_text, std::size(share_text), L"%.0f%%", share * 100.0);
				row_values.emplace_back("row_gp_cancel_tip", gp_loc("CANCEL_GREAT_PROJECT_UPGRADE") + L"\n" +
					gp_fill(gp_fill(gp_fill(gp_loc("CANCEL_GREAT_PROJECT_UPGRADE_PROGRESS"), L"BUILDING", gp_name), L"PROVINCE", catalog.province_name(uint16_t(province))),
						L"PERCENTAGE_RETURNED", share_text));
			}
		}
		for(auto const& [key, shown] : tech_values) values.emplace_back(key, shown);
		values.emplace_back("nation_provinces", nation_provinces);
		values.emplace_back("nation_development", nation_development);
		values.emplace_back("nation_forts", nation_forts);
		// The military view's fort count, active over total (mothball_label: forts - mothballed, FUN_140116420 / FUN_14011ed70).
		const auto [fort_total, fort_mothballed] = preview_fort_counts(catalog, unsigned(&nation - catalog.countries.data()));
		const std::wstring nation_forts_active = std::to_wstring(fort_total - fort_mothballed) + L"/" + std::to_wstring(fort_total);
		values.emplace_back("nation_forts_active", nation_forts_active);
		// Start-date economy (eu4_preview_economy.hpp): incomes with two decimals as EU4's economy view shows them, force
		// limits rounded down as the military view shows them, and the exact limits for the tooltips.
		const auto fixed = [](double value, int decimals) {
			std::wostringstream out;
			out.imbue(std::locale::classic());
			out << std::fixed << std::setprecision(decimals) << value;
			return out.str();
		};
		const auto& economy = nation.economy;
		const std::wstring nation_tax_income = economy.known ? fixed(economy.monthly_tax, 2) : std::wstring{L"-"};
		const std::wstring nation_production_income = economy.known ? fixed(economy.monthly_production, 2) : std::wstring{L"-"};
		const std::wstring nation_land_force_limit = economy.known ? std::to_wstring(int(std::floor(economy.land_force_limit))) : std::wstring{L"-"};
		const std::wstring nation_naval_force_limit = economy.known ? std::to_wstring(int(std::floor(economy.naval_force_limit))) : std::wstring{L"-"};
		const std::wstring nation_land_force_limit_exact = economy.known ? fixed(economy.land_force_limit, 2) : std::wstring{L"-"};
		const std::wstring nation_naval_force_limit_exact = economy.known ? fixed(economy.naval_force_limit, 2) : std::wstring{L"-"};
		// The troop panel (army_panel): the selected army's state, composition, strength, morale and owner's quality.
		std::wstring army_selected, army_name, army_owner, army_owner_tag, army_status, army_men, army_morale, army_quality;
		std::wstring army_infantry, army_cavalry, army_artillery;
		std::wstring army_infantry_men, army_cavalry_men, army_artillery_men, army_total, army_leader, army_location, army_morale_share;
		std::wstring army_attrition, army_supply, army_can_assault;
		std::wstring army_suppression, army_selection = std::to_wstring(std::max(1u, selected_count)) + (selected_army >= 0 && size_t(selected_army) < catalog.armies.size() && catalog.armies[size_t(selected_army)].navy ? L" Fleets" : L" Armies");
		const std::wstring army_morale_texture = L"gfx/interface/unitpanel_progressbar_w10_h39_green_v.dds";
		const preview_army* army_shown = selected_army >= 0 && size_t(selected_army) < catalog.armies.size() &&
			!catalog.armies[size_t(selected_army)].units.empty() ? &catalog.armies[size_t(selected_army)] : nullptr;
		if(army_shown) {
			auto const& army = *army_shown;
			auto const& owner_country = catalog.countries[army.owner];
			const auto place = [&](uint16_t p) { return p < catalog.names.size() ? catalog.names[p] : std::wstring{}; };
			army_selected = L"yes";
			army_name = army.name;
			army_owner = owner_country.name;
			army_owner_tag = simple_fs::utf8_to_native(owner_country.tag);
			switch(army.state) {
			case preview_army::activity::idle: {
				army_status = L"Standing in " + place(army.location);
				const auto siege = std::ranges::find(catalog.sieges, army.location, &preview_catalog::siege::province);
				if(siege != catalog.sieges.end() && siege->besieger == army.owner) {
					if(preview_assault_refusal(catalog, size_t(selected_army)).empty()) army_can_assault = L"yes"; // FUN_140381070
					const int level = army.location < catalog.province_profiles.size() ? int(std::lround(catalog.province_profiles[army.location].fort_level)) : 0;
					const unsigned holder = army.location < catalog.controllers.size() ? catalog.controllers[army.location] : 0u;
					const unsigned phase_days = preview_siege_phase_days(catalog, catalog.sim_rules, army.location, siege->besieger, holder);
					army_status = L"Besieging " + place(army.location) + (level > 0 ? L" (fort level " + std::to_wstring(level) + L")" : std::wstring{}) +
						L" · phase " + std::to_wstring(siege->phases + 1) + L", day " + std::to_wstring(siege->days) + L"/" + std::to_wstring(phase_days) + L" · status +" +
						std::to_wstring(siege->bonus) + (siege->breaches ? L" · breaches " + std::to_wstring(siege->breaches) : std::wstring{});
				}
				break;
			}
			case preview_army::activity::moving:
				army_status = L"Marching to " + (army.path.empty() ? place(army.location) : place(army.path.back())) + L" · next " +
					(army.path.empty() ? std::wstring{} : place(army.path.front())) + L" in " +
					std::to_wstring(int(std::ceil(std::max(0.f, army.travel_days - army.progress)))) + L" days";
				break;
			case preview_army::activity::fighting: army_status = L"Fighting at " + place(army.location); break;
			case preview_army::activity::retreating: army_status = L"Retreating from " + place(army.location); break;
			}
			unsigned counts[3]{};
			double men = 0, morale = 0, kind_men[3]{};
			for(auto const& unit : army.units) {
				auto const& type = catalog.unit_types[unit.type];
				const size_t kind = type.kind == "cavalry" ? 1 : type.kind == "artillery" ? 2 : 0;
				++counts[kind];
				kind_men[kind] += unit.strength * 1000.0;
				men += unit.strength * 1000.0;
				morale += unit.morale;
			}
			army_infantry_men = grouped(std::llround(kind_men[0]));
			army_cavalry_men = grouped(std::llround(kind_men[1]));
			army_artillery_men = grouped(std::llround(kind_men[2]));
			army_total = army.navy ? std::to_wstring(army.units.size()) : grouped(std::llround(men));
			{
				std::wostringstream o;
				o.imbue(std::locale::classic());
				o << std::fixed << std::setprecision(1) << army.attrition << L"%";
				army_attrition = o.str();
				double weight = 0;
				for(auto const& other : catalog.armies)
					if(!other.navy && other.owner == army.owner && other.location == army.location) weight += double(other.units.size());
				std::wostringstream t;
				t.imbue(std::locale::classic());
				t << L"Supply limit " << int(std::floor(preview_supply_limit(catalog, army.location, army.owner))) <<
					L" · weight " << weight << L". Over the limit, attrition is weight / limit percent a month, at most 5%.";
				army_supply = t.str();
			}
			// NMilitary.INF/CAV/ART_SUPPRESSION: each regiment lowers unrest where it stands by 0.25, up to MAX_REBEL_SUPPRESSION (5).
			if(!army.navy) {
				std::wostringstream o;
				o.imbue(std::locale::classic());
				o << std::fixed << std::setprecision(2) << -std::min(catalog.defines.get("NMilitary.MAX_REBEL_SUPPRESSION", 5.0), catalog.defines.get("NMilitary.INF_SUPPRESSION", 0.25) * double(army.units.size()));
				army_suppression = o.str();
			}
			army_leader = army.general.empty() ? std::wstring(L"No Leader") : army.general;
			army_location = place(army.location);
			{
				const double maximum = army.navy ? owner_country.military.naval_morale : owner_country.military.land_morale;
				std::wostringstream o;
				o.imbue(std::locale::classic());
				o << (maximum > 0 ? morale / std::max<size_t>(1, army.units.size()) / maximum : 0.0);
				army_morale_share = o.str();
			}
			army_infantry = std::to_wstring(counts[0]);
			army_cavalry = std::to_wstring(counts[1]);
			army_artillery = std::to_wstring(counts[2]);
			army_men = std::to_wstring(int(std::lround(men))) + L" men";
			const auto two = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(2) << v; return o.str(); };
			army_morale = L"Morale " + two(morale / std::max<size_t>(1, army.units.size())) + L" / " + two(owner_country.military.land_morale);
			army_quality = L"Discipline " + two(owner_country.military.discipline * 100.0) + L"% · Military tactics " +
				two(owner_country.military.military_tactics) + L" · Combat width " + std::to_wstring(int(owner_country.military.combat_width)) +
				L" · Tradition " + two(owner_country.military.army_tradition);
			if(!army.general.empty())
				army_status += L" · " + std::wstring(army.navy ? L"Admiral " : L"General ") + army.general + L" (" +
					std::to_wstring(army.general_pips[0]) + L"/" + std::to_wstring(army.general_pips[1]) + L"/" +
					std::to_wstring(army.general_pips[2]) + L"/" + std::to_wstring(army.general_pips[3]) + L")";
		}
		values.emplace_back("army_selected", army_selected);
		static std::array<std::wstring, 4> fleet_ships;
		static std::wstring army_navy;
		army_navy = army_shown && army_shown->navy ? L"yes" : L"";
		fleet_ships = {L"0", L"0", L"0", L"0"};
		if(army_shown && army_shown->navy) {
			std::array<unsigned, 4> count{};
			for(auto const& ship : army_shown->units) {
				auto const& kind = catalog.unit_types[ship.type].kind;
				++count[kind == "heavy_ship" ? 0 : kind == "light_ship" ? 1 : kind == "galley" ? 2 : 3];
			}
			for(size_t k = 0; k < 4; ++k) fleet_ships[k] = std::to_wstring(count[k]);
		}
		values.emplace_back("army_navy", army_navy);
		values.emplace_back("fleet_heavy", fleet_ships[0]);
		values.emplace_back("fleet_light", fleet_ships[1]);
		values.emplace_back("fleet_galley", fleet_ships[2]);
		values.emplace_back("fleet_transport", fleet_ships[3]);
		// The disband button: enabled for the player's own army when preview_disband_refusal allows it; the tooltip is the
		// game's DISBAND_UNIT title and DRO text, or the refusal's localisation.
		static std::wstring army_disband_ok, army_disband_tip, army_own;
		army_own = army_shown && army_shown->owner == campaign_country ? L"yes" : L"";
		army_disband_ok.clear();
		army_disband_tip.clear();
		if(army_shown && army_shown->owner == campaign_country) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto refusal = preview_disband_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			army_disband_ok = refusal.empty() ? L"yes" : L"";
			army_disband_tip = loc("DISBAND_UNIT") + L"\n" + (refusal.empty() ? loc(army_shown->navy ? "DISBAND_NAVY_DRO" : "DISBAND_UNIT_DRO") : loc(refusal));
		}
		values.emplace_back("army_own", army_own);
		{
			const auto found = catalog.event_texts.find("SELECT_LEADER");
			values.emplace_back("select_leader_text", found != catalog.event_texts.end() ? found->second : std::wstring{});
		}
		values.emplace_back("army_can_disband", army_disband_ok);
		values.emplace_back("army_disband_tooltip", army_disband_tip);
		// Split in half: enabled when preview_split_refusal allows it; the game's UNIT_SPLIT_HALF title, then the refusal.
		static std::wstring army_split_ok, army_split_tip;
		army_split_ok.clear();
		army_split_tip.clear();
		if(army_shown && army_shown->owner == campaign_country) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto refusal = preview_split_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			army_split_ok = refusal.empty() ? L"yes" : L"";
			army_split_tip = loc("UNIT_SPLIT_HALF");
			if(!refusal.empty() && refusal != "NO_UNIT") army_split_tip += L"\n" + loc(refusal);
		}
		values.emplace_back("army_can_split", army_split_ok);
		values.emplace_back("army_split_tooltip", army_split_tip);
		// Detach for siege: enabled when preview_detach_siege_refusal allows it; UNIT_DETACH_SIEGE, then DETSIEG_EXPL or the refusal.
		static std::wstring army_detach_siege_ok, army_detach_siege_tip;
		army_detach_siege_ok.clear();
		army_detach_siege_tip.clear();
		if(army_shown && army_shown->owner == campaign_country && !army_shown->navy) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto refusal = preview_detach_siege_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			army_detach_siege_ok = refusal.empty() ? L"yes" : L"";
			army_detach_siege_tip = loc("UNIT_DETACH_SIEGE") + L"\n" + loc(refusal.empty() ? "DETSIEG_EXPL"sv : refusal);
		}
		values.emplace_back("army_can_detach_siege", army_detach_siege_ok);
		values.emplace_back("army_detach_siege_tooltip", army_detach_siege_tip);
		// Forced march (FUN_14147dc70): FORCE_MARCH_IRO, or DISABLE_FORCE_MARCH while on, with $SPEED$ (100 + FORCE_MARCH_FACTOR
		// x 100) and $COST$; the refusal (FUN_1403809e0) when it cannot be ordered; then FORCED_MARCH_STATIONARY.
		static std::wstring army_force_march_ok, army_force_march_tip, army_force_march_on;
		army_force_march_ok.clear();
		army_force_march_tip.clear();
		army_force_march_on.clear();
		if(army_shown && army_shown->owner == campaign_country && !army_shown->navy && army_shown->owner < catalog.countries.size()) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto fill = [](std::wstring text, std::wstring_view key, std::wstring const& value) {
				if(const auto at = text.find(key); at != text.npos) text.replace(at, key.size(), value);
				return text;
			};
			auto const& own = catalog.countries[army_shown->owner];
			const auto cost = std::to_wstring((long long)preview_force_march_cost(catalog, own));
			const auto speed = std::to_wstring((long long)std::lround(100.0 + catalog.defines.get("NMilitary.FORCE_MARCH_FACTOR", 0.5) * 100.0));
			const auto refusal = preview_force_march_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			army_force_march_on = army_shown->forced_march ? L"yes" : L"";
			army_force_march_ok = army_shown->forced_march || refusal.empty() ? L"yes" : L"";
			army_force_march_tip = fill(fill(loc(army_shown->forced_march ? "DISABLE_FORCE_MARCH"sv : "FORCE_MARCH_IRO"sv), L"$SPEED$", speed), L"$COST$", cost);
			if(!army_shown->forced_march && !refusal.empty())
				army_force_march_tip += L"\n" + fill(fill(loc(refusal), L"$COST$", cost), L"$VAL$", std::to_wstring((long long)std::floor(own.military.power[2])));
			army_force_march_tip += L"\n" + loc("FORCED_MARCH_STATIONARY");
		}
		values.emplace_back("army_can_force_march", army_force_march_ok);
		values.emplace_back("army_force_march_on", army_force_march_on);
		values.emplace_back("army_force_march_tooltip", army_force_march_tip);
		// Consolidate regiments: CONSOLIDATE_BUTTON, CONSOLIDATE_BUTTON2, then the refusal (FUN_1401a5610).
		static std::wstring army_consolidate_ok, army_consolidate_tip;
		army_consolidate_ok.clear();
		army_consolidate_tip.clear();
		if(army_shown && army_shown->owner == campaign_country) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto refusal = preview_consolidate_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			army_consolidate_ok = refusal.empty() ? L"yes" : L"";
			army_consolidate_tip = loc("CONSOLIDATE_BUTTON") + L"\n" + loc("CONSOLIDATE_BUTTON2");
			if(!refusal.empty()) army_consolidate_tip += L"\n" + loc(refusal);
		}
		values.emplace_back("army_can_consolidate", army_consolidate_ok);
		// Scorched earth: SCORCH_EARTH_TITLE, UNIT_SCORCH_PROVINCE_IRO with the modifier's terms, then every refusal
		// (FUN_140344a40 lists them all).
		static std::wstring army_scorch_ok, army_scorch_tip;
		army_scorch_ok.clear();
		army_scorch_tip.clear();
		if(army_shown && army_shown->owner == campaign_country && !army_shown->navy) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const auto put = [](std::wstring text, std::wstring_view name, std::wstring const& value) {
				for(size_t at; (at = text.find(name)) != text.npos;) {
					const size_t close = text.find(L'$', at + 1);
					text.replace(at, close == text.npos ? name.size() : close + 1 - at, value);
				}
				return text;
			};
			auto const& c = catalog.countries[army_shown->owner];
			const std::wstring cost = std::to_wstring(int(preview_scorch_cost(catalog, c)));
			std::wstring body = loc("UNIT_SCORCH_PROVINCE_IRO");
			body = put(body, L"$COST", cost);
			body = put(body, L"$NAME", std::wstring(catalog.province_name(army_shown->location)));
			body = put(body, L"$MOD", loc("scorched_earth"));
			body = put(body, L"$TIME", std::to_wstring(int(catalog.defines.get("NMilitary.SCORCHED_DURATION", 60.0))));
			body = put(body, L"$AMOUNT", std::to_wstring(int(catalog.defines.get("NMilitary.SCORCHED_DEVASTATION_IMPACT", 10.0))));
			army_scorch_tip = loc("SCORCH_EARTH_TITLE") + L"\n" + body;
			if(const auto found = catalog.named_modifiers.find("scorched_earth"); found != catalog.named_modifiers.end())
				for(auto const& [key, value] : found->second) {
					std::string upper = "MODIFIER_" + key;
					for(auto& ch : upper) ch = char(std::toupper((unsigned char)ch));
					army_scorch_tip += L"\n" + loc(upper) + L": " + simple_fs::utf8_to_native(preview_tradition_value_text(key, value));
				}
			const auto refusals = preview_scorch_refusals(catalog, size_t(army_shown - catalog.armies.data()));
			for(const auto key : refusals) {
				std::wstring line = loc(key);
				line = put(line, L"$VAL|", L"90"); // NO_SCORCH_HI_DEVASTATION: the exe's literal 90
				line = put(line, L"$COST", cost);
				line = put(line, L"$VAL", std::to_wstring(int(c.military.power[2])));
				army_scorch_tip += L"\n" + line;
			}
			army_scorch_ok = refusals.empty() ? L"yes" : L"";
		}
		values.emplace_back("army_can_scorch", army_scorch_ok);
		// Attach (preview_toggle_attach): UNIT_ATTACH and UNIT_ATTACH_DESC, UW_ATTACH_TO with the leader when attached, or
		// NO_TARGETS_TO_ATTACH_TO; allow attach: ALLOWATTACH and TOOLTIP_TOGGLE_ALLOW_ATTACH_ARMY / _NAVY, lit when on.
		static std::wstring army_attach_ok, army_attach_tip, army_allow_attach_on, army_allow_attach_tip, army_attached;
		army_attach_ok.clear(); army_attach_tip.clear(); army_allow_attach_on.clear(); army_allow_attach_tip.clear(); army_attached.clear();
		if(army_shown && army_shown->owner == campaign_country) {
			const auto loc = [&](std::string_view key) {
				const auto found = catalog.event_texts.find(std::string(key));
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
			};
			const size_t index = size_t(army_shown - catalog.armies.data());
			army_attach_tip = loc("UNIT_ATTACH");
			if(army_shown->attached_to < catalog.armies.size()) {
				std::wstring line = loc("UW_ATTACH_TO");
				if(const auto at = line.find(L"$NAME$"); at != line.npos) line.replace(at, 6, catalog.armies[army_shown->attached_to].name);
				army_attach_tip += L"\n" + line;
				army_attach_ok = army_attached = L"yes";
			} else if(preview_attach_target(catalog, index) != SIZE_MAX) {
				army_attach_tip += L"\n" + loc("UNIT_ATTACH_DESC");
				army_attach_ok = L"yes";
			} else army_attach_tip += L"\n" + loc("NO_TARGETS_TO_ATTACH_TO");
			army_allow_attach_on = army_shown->allow_attach ? L"yes" : L"";
			army_allow_attach_tip = loc("ALLOWATTACH") + L"\n" + loc(army_shown->navy ? "TOOLTIP_TOGGLE_ALLOW_ATTACH_NAVY" : "TOOLTIP_TOGGLE_ALLOW_ATTACH_ARMY");
		}
		values.emplace_back("army_can_attach", army_attach_ok);
		values.emplace_back("army_attached", army_attached);
		values.emplace_back("army_attach_tooltip", army_attach_tip);
		values.emplace_back("army_allow_attach_on", army_allow_attach_on);
		values.emplace_back("army_allow_attach_tooltip", army_allow_attach_tip);
		values.emplace_back("army_scorch_tooltip", army_scorch_tip);
		values.emplace_back("army_consolidate_tooltip", army_consolidate_tip);
		static std::wstring fleet_selected, fleet_protecting, fleet_trade_power;
		fleet_selected = army_shown && army_shown->navy && army_shown->owner == campaign_country ? L"yes" : L"";
		fleet_protecting = army_shown && army_shown->navy && army_shown->protect_trade ? L"Protecting trade" : L"Not on a mission";
		{
			double ships = 0;
			if(army_shown && army_shown->navy)
				for(auto const& ship : army_shown->units) ships += catalog.unit_types[ship.type].trade_power * ship.strength;
			std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(1) << ships;
			fleet_trade_power = o.str();
		}
		values.emplace_back("fleet_selected", fleet_selected);
		values.emplace_back("fleet_protecting", fleet_protecting);
		values.emplace_back("fleet_trade_power", fleet_trade_power);
		values.emplace_back("army_name", army_name);
		values.emplace_back("army_infantry_men", army_infantry_men);
		values.emplace_back("army_cavalry_men", army_cavalry_men);
		values.emplace_back("army_artillery_men", army_artillery_men);
		values.emplace_back("army_total", army_total);
		values.emplace_back("army_suppression", army_suppression);
		values.emplace_back("army_attrition", army_attrition);
		values.emplace_back("army_can_assault", army_can_assault);
		// The siege window (EU4 siege.gui) for the selected army's siege.
		std::vector<std::pair<std::string, std::wstring>> siege_values;
		if(army_shown && !army_shown->navy) {
			auto const& army = *army_shown;
			const auto found = std::ranges::find_if(catalog.sieges, [&](auto const& s) { return s.province == army.location && s.besieger == army.owner; });
			if(found != catalog.sieges.end()) {
				auto const& s = *found;
				const auto p = s.province;
				const int level = p < catalog.fort_levels.size() ? catalog.fort_levels[p] : 0;
				const unsigned defender = p < catalog.controllers.size() && catalog.controllers[p] ? catalog.controllers[p] : catalog.owners[p];
				int leader = 0;
				std::array<double, 3> men{};
				double morale = 0, max_morale = catalog.countries[army.owner].military.land_morale;
				size_t count = 0;
				for(auto const& a : catalog.armies) {
					if(a.location != p || a.owner != s.besieger || a.navy) continue;
					leader = std::max(leader, a.general_pips[3]);
					for(auto const& unit : a.units) {
						auto const& kind = catalog.unit_types[unit.type].kind;
						men[kind == "cavalry" ? 1 : kind == "artillery" ? 2 : 0] += unit.strength * 1000.0;
						morale += unit.morale;
						++count;
					}
				}
				const int blockade = preview_blockade(catalog, p) >= 1.0 ? 1 : 0;
				// The chance the next phase takes the fort: a d14 roll of 2-14 (1 is disease) with the bonuses reaching
				// SIEGE_WIN (20); an unfortified province falls after one phase.
				int winning = 0;
				const int siege_win = catalog.defines.get_int("NMilitary.SIEGE_WIN", 20);
				for(int roll = 2; roll <= 14; ++roll) winning += roll + s.bonus + s.breaches + blockade + leader - level >= siege_win;
				const double chance = level ? winning / 14.0 : 1.0;
				const auto place = p < catalog.names.size() ? catalog.names[p] : std::wstring{};
				const auto pct = [](double v) { return std::to_wstring(int(std::lround(v * 100.0))) + L"%"; };
				const auto sign = [](int v) { return (v > 0 ? L"+" : L"") + std::to_wstring(v); };
				siege_values = {
					{"army_morale_bar_texture", L"gfx/interface/default_progressbar_w256_h32_green.dds"},
					{"siege_shown", L"yes"},
					{"siege_name", L"Siege of " + place},
					{"siege_walls", level ? L"yes" : L""},
					{"siege_no_walls", level ? L"" : L"yes"},
					{"siege_town_frame", std::to_wstring(std::clamp(level, 1, 4))},
					{"siege_breached", s.breaches ? L"yes" : L""},
					{"siege_assaulting", s.assaulting ? L"yes" : L""},
					{"siege_defender_tag", simple_fs::utf8_to_native(catalog.countries[defender].tag)},
					{"siege_attacker_tag", simple_fs::utf8_to_native(catalog.countries[army.owner].tag)},
					{"siege_garrison", grouped(std::llround(s.garrison))},
					{"siege_fort_level", std::to_wstring(level)},
					{"siege_regiments_needed", std::to_wstring(int(std::ceil(3.0 * s.garrison / 1000.0)))},
					{"siege_status_frame", std::to_wstring(s.bonus >= 3 ? 2 : s.bonus == 2 ? 3 : s.bonus == 1 ? 6 : 1)},
					{"siege_progress", sign(s.bonus)},
					{"siege_leader", sign(leader)},
					{"siege_artillery", L"0"},
					{"siege_blockade", sign(blockade)},
					{"siege_fort", sign(-level)},
					{"siege_breach", sign(s.breaches)},
					{"siege_roll", s.last_roll ? std::to_wstring(s.last_roll) : std::wstring(L"-")},
					{"siege_chance", pct(chance)},
					{"siege_day", L"Day " + std::to_wstring(s.days) + L" of 30 · phase " + std::to_wstring(s.phases + 1)},
					{"siege_infantry", grouped(std::llround(men[0]))},
					{"siege_cavalry", grouped(std::llround(men[1]))},
					{"siege_artillery_men", grouped(std::llround(men[2]))},
					{"siege_attacker_morale", max_morale > 0 && count ? std::to_wstring(std::clamp(morale / count / max_morale, 0.0, 1.0)) : L"0"},
					{"siege_attrition", [&] { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(1) << army.attrition << L"%"; return o.str(); }()},
				};
			}
		}
		// The siege view's own close button hides it for this army; the army panel's goto_siege_button ("Siege View",
		// OPEN_SIEGE_VIEW_UNIT) shows it again (the button's click object, unit panel +0x4f8, not traced: inferred).
		if(!siege_values.empty()) {
			values.emplace_back("army_has_siege", L"yes");
			if(siege_closed_army == selected_army) std::erase_if(siege_values, [](auto const& v) { return v.first == "siege_shown"; });
		}
		{
			static std::wstring siege_view_tip;
			const auto found = catalog.event_texts.find("OPEN_SIEGE_VIEW_UNIT");
			siege_view_tip = found != catalog.event_texts.end() && !found->second.empty() ? found->second : L"Siege View";
			values.emplace_back("army_siege_view_tooltip", siege_view_tip);
		}
		for(auto const& [key, value] : siege_values) values.emplace_back(key, value);
		// The battle window (EU4 combat.gui) for the selected army's land battle: per side its shield, best general, the
		// share of maximum morale its regiments keep, discipline, maximum morale, tactics, men by type and the phase's die
		// with the general's bonus (the side with more fire or shock pips adds the difference).
		std::vector<std::pair<std::string, std::wstring>> battle_values;
		if(army_shown && army_shown->battle < catalog.battles.size() && !catalog.battles[army_shown->battle].over) {
			auto const& b = catalog.battles[army_shown->battle];
			const bool naval = b.naval;
			const bool shock = (b.days / 3) % 2 == 1;
			const auto best_pips = [&](preview_catalog::battle_side const& side, int pip) {
				int best = 0;
				for(const auto a : side.armies) best = std::max(best, catalog.armies[a].general_pips[pip]);
				return best;
			};
			const int phase_pip = shock ? 1 : 0;
			const int attacker_general = best_pips(b.attacker, phase_pip), defender_general = best_pips(b.defender, phase_pip);
			const auto side_values = [&](std::string const& prefix, preview_catalog::battle_side const& side, int die, int general_bonus) {
				if(side.armies.empty()) return;
				auto const& lead = catalog.armies[side.armies.front()];
				auto const& military = catalog.countries[lead.owner].military;
				const double max_morale = naval ? military.naval_morale : military.land_morale;
				std::array<double, 3> men{};
				std::array<unsigned, 4> ships{}; // heavy, light, galley, transport
				double morale = 0;
				size_t count = 0;
				std::wstring general;
				int general_total = -1;
				for(const auto a : side.armies) {
					auto const& army = catalog.armies[a];
					const int total = army.general_pips[0] + army.general_pips[1] + army.general_pips[2] + army.general_pips[3];
					if(!army.general.empty() && total > general_total) {
						general_total = total;
						general = army.general + L" (" + std::to_wstring(army.general_pips[0]) + L"/" + std::to_wstring(army.general_pips[1]) +
							L"/" + std::to_wstring(army.general_pips[2]) + L"/" + std::to_wstring(army.general_pips[3]) + L")";
					}
					for(auto const& unit : army.units) {
						if(unit.strength < .001f) continue;
						auto const& kind = catalog.unit_types[unit.type].kind;
						if(naval) ++ships[kind == "heavy_ship" ? 0 : kind == "light_ship" ? 1 : kind == "galley" ? 2 : 3];
						else men[kind == "cavalry" ? 1 : kind == "artillery" ? 2 : 0] += unit.strength * 1000.0;
						morale += unit.morale;
						++count;
					}
				}
				const double average = count ? morale / count : 0.0;
				for(size_t k = 0; k < 4; ++k) battle_values.emplace_back(prefix + "ships_" + std::to_string(k + 1), std::to_wstring(ships[k]));
				battle_values.emplace_back(prefix + "tag", simple_fs::utf8_to_native(catalog.countries[lead.owner].tag));
				battle_values.emplace_back(prefix + "leader", general.empty() ? std::wstring(L"No leader") : general);
				battle_values.emplace_back(prefix + "morale", max_morale > 0 ? std::to_wstring(std::clamp(average / max_morale, 0.0, 1.0)) : L"0");
				battle_values.emplace_back(prefix + "morale_text", fixed(average, 2) + L"/" + fixed(max_morale, 2));
				battle_values.emplace_back(prefix + "discipline", std::to_wstring(int(std::lround(military.discipline * 100.0))) + L"%");
				battle_values.emplace_back(prefix + "max_morale", fixed(max_morale, 2));
				battle_values.emplace_back(prefix + "tactics", fixed(military.military_tactics, 2));
				battle_values.emplace_back(prefix + "infantry", grouped(std::llround(men[0])));
				battle_values.emplace_back(prefix + "cavalry", grouped(std::llround(men[1])));
				battle_values.emplace_back(prefix + "artillery", grouped(std::llround(men[2])));
				battle_values.emplace_back(prefix + "die", std::to_wstring(die));
				battle_values.emplace_back(prefix + "general_bonus", general_bonus > 0 ? L"+" + std::to_wstring(general_bonus) : L"");
				battle_values.emplace_back(prefix + "has_general_bonus", general_bonus > 0 ? L"yes" : L"");
				// Counters: the regiments able to fight (men and at least 0.01 morale), infantry and cavalry before artillery;
				// the first combat-width of them hold the line, the rest wait in the second row.
				std::vector<unsigned> kinds;
				if(!naval) for(const auto a : side.armies)
					for(auto const& unit : catalog.armies[a].units)
						if(unit.strength >= .001f && unit.morale >= .01f) {
							auto const& kind = catalog.unit_types[unit.type].kind;
							kinds.push_back(kind == "cavalry" ? 2u : kind == "artillery" ? 3u : 1u);
						}
				std::ranges::stable_sort(kinds, {}, [](unsigned k) { return k == 3u; });
				const size_t width = size_t(std::max(1.0, military.combat_width));
				for(size_t i = 0; i < 80; ++i) {
					const bool front = i < 40;
					const size_t slot = front ? i : i - 40;
					const size_t index = front ? slot : width + slot;
					const bool shown = front ? slot < std::min(width, kinds.size()) : index < kinds.size();
					battle_values.emplace_back(prefix + (front ? "front_" : "back_") + std::to_string(slot + 1), shown ? std::to_wstring(kinds[index]) : L"");
				}
			};
			battle_values.emplace_back("battle_shown", L"yes");
			battle_values.emplace_back(naval ? "battle_naval" : "battle_land", L"yes");
			battle_values.emplace_back("battle_day", std::to_wstring(b.days + 1));
			battle_values.emplace_back("army_morale_bar_texture", L"gfx/interface/default_progressbar_w256_h32_green.dds");
			battle_values.emplace_back("battle_name", std::wstring(naval ? L"Naval Battle of " : L"Battle of ") + (b.province < catalog.names.size() ? catalog.names[b.province] : std::wstring{}));
			battle_values.emplace_back("battle_terrain_sprite", b.province < catalog.province_profiles.size() && catalog.province_profiles[b.province].terrain_key ?
				L"GFX_combat_terrain_" + catalog.province_labels.at(catalog.province_profiles[b.province].terrain_key) : std::wstring{});
			battle_values.emplace_back("battle_phase", std::wstring(shock ? L"Shock" : L"Fire") + L" (day " + std::to_wstring(b.days + 1) + L")");
			battle_values.emplace_back("battle_width", std::to_wstring(int(std::lround(catalog.countries[catalog.armies[b.attacker.armies.front()].owner].military.combat_width))));
			side_values("battle_attacker_", b.attacker, b.attacker_die, std::max(0, attacker_general - defender_general));
			side_values("battle_defender_", b.defender, b.defender_die, std::max(0, defender_general - attacker_general));
		}
		for(auto const& [key, value] : battle_values) values.emplace_back(key, value);
		// The peace window: the war with peace_target, the provinces an enforced peace would take (eu4_preview_war.hpp),
		// the war score, and the diplomatic power and prestige it costs and gives.
		peace_rows.clear();
		if(peace_target && campaign_country) {
			for(auto const& war : catalog.wars) {
				const bool attacking = std::ranges::find(war.attackers, campaign_country) != war.attackers.end() &&
					std::ranges::find(war.defenders, peace_target) != war.defenders.end();
				const bool defending = std::ranges::find(war.defenders, campaign_country) != war.defenders.end() &&
					std::ranges::find(war.attackers, peace_target) != war.attackers.end();
				if(!attacking && !defending) continue;
				if(peace_suggest_pending) {
					peace_selected = preview_peace_demands(catalog, war, attacking).provinces;
					peace_suggest_pending = false;
				}
				// Rows: every province of the enemy war leader, dearest first; the selection is what is demanded.
				auto const& enemy_side = attacking ? war.defenders : war.attackers;
				peace_row_provinces.clear();
				for(size_t p = 1; p < catalog.owners.size(); ++p)
					if(!enemy_side.empty() && catalog.owners[p] == enemy_side.front()) peace_row_provinces.push_back(uint16_t(p));
				std::ranges::sort(peace_row_provinces, [&](uint16_t a, uint16_t b) {
					return preview_peace_province_cost(catalog, a, war) > preview_peace_province_cost(catalog, b, war); });
				std::erase_if(peace_selected, [&](uint16_t p) { return std::ranges::find(peace_row_provinces, p) == peace_row_provinces.end(); });
				const auto terms = preview_peace_terms_of(catalog, war, peace_selected);
				double prestige = 0;
				for(const auto p : terms.provinces) prestige += preview_peace_province_prestige(catalog, p, war, attacking);
				for(const auto p : peace_row_provinces) {
					auto const& d = catalog.province_profiles[p].development;
					std::wostringstream row;
					row.imbue(std::locale::classic());
					const double cost = preview_peace_province_cost(catalog, p, war);
					const bool goal = war.goal_province && catalog.province_profiles[p].original_id == war.goal_province;
					row << (p < catalog.names.size() ? catalog.names[p] : std::wstring{}) << L'	' << std::fixed << std::setprecision(0) <<
						cost << L'%' << L'	' << (goal ? 0.0 : std::floor(cost) * 2.5) << L'	' <<
						preview_peace_province_prestige(catalog, p, war, attacking) << L'	' <<
						preview_peace_province_overextension(catalog, p, campaign_country) << L'%';
					peace_rows.push_back(row.str());
				}
				const auto whole = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(0) << v; return o.str(); };
				peace_texts[0] = war.name;
				peace_texts[1] = whole(preview_war_score(catalog, war, attacking)) + L"%";
				const double gold_cost = preview_peace_gold_cost(catalog, war, attacking, peace_gold_steps);
				peace_texts[2] = whole(terms.cost + gold_cost) + L"%";
				peace_texts[6] = whole(double(peace_gold_steps) * preview_loan_size(catalog, enemy_side.front()));
				peace_texts[3] = whole(preview_peace_dip_cost(catalog, terms));
				peace_texts[4] = whole(prestige);
				{
					// Aggressive expansion of the demanded provinces (preview_peace_province_ae), one decimal as EU4 shows it.
					double ae = 0;
					for(const auto p : terms.provinces) ae += preview_peace_province_ae(catalog, p, campaign_country, &war);
					std::wostringstream o;
					o.imbue(std::locale::classic());
					o << std::fixed << std::setprecision(1) << ae;
					peace_texts[7] = o.str();
					double added_overextension = 0;
					for(const auto p : terms.provinces) added_overextension += preview_peace_province_overextension(catalog, p, campaign_country);
					std::wostringstream x;
					x.imbue(std::locale::classic());
					x << std::fixed << std::setprecision(0) << added_overextension << L'%';
					peace_texts[8] = x.str();
				}
				{
					// The summary line: the truce the deal would establish (preview_truce_months).
					std::wostringstream desc;
					desc.imbue(std::locale::classic());
					// EU4 lists each cession ("England will cede Alencon to France"); one line here.
					if(terms.provinces.empty()) desc << L"White peace.";
					else {
						desc << catalog.countries[enemy_side.front()].name << L" will cede ";
						for(size_t k = 0; k < terms.provinces.size(); ++k) {
							if(k == 3) { desc << L" and " << terms.provinces.size() - 3 << L" more"; break; }
							desc << (k ? L", " : L"") << catalog.names[terms.provinces[k]];
						}
						desc << L".";
					}
					peace_texts[5] = desc.str();
				}
				values.emplace_back("peace_shown", L"yes");
				values.emplace_back("peace_war_name", peace_texts[0]);
				values.emplace_back("peace_warscore", peace_texts[1]);
				values.emplace_back("peace_offer_score", peace_texts[2]);
				values.emplace_back("peace_dip_value", peace_texts[3]);
				values.emplace_back("peace_prestige_value", peace_texts[4]);
				values.emplace_back("peace_desc", peace_texts[5]);
				values.emplace_back("peace_cash", peace_texts[6]);
				values.emplace_back("peace_ae_value", peace_texts[7]);
				values.emplace_back("peace_overex_value", peace_texts[8]);
				break;
			}
		}
		build_rows.clear();
		build_province = province;
		if(build_open && campaign_country && province)
			for(size_t b = 0; b < catalog.building_defs.size(); ++b)
				if(preview_can_build(catalog, province, campaign_country, b)) build_rows.push_back(uint16_t(b));
		if(build_open && !build_rows.empty()) values.emplace_back("build_list_shown", L"yes");
		reform_rows.clear();
		if(reform_open && campaign_country) {
			reform_rows = preview_reform_options(catalog, campaign_country, preview_calendar_year(catalog));
			auto const& reformer = catalog.countries[campaign_country];
			values.emplace_back("reform_list_shown", L"yes");
			wchar_t status[160];
			std::swprintf(status, 160, L"Reform progress %.1f; the next reform costs %.0f", reformer.reform_progress, preview_next_reform_cost(catalog, reformer));
			reform_owned.emplace_back("reform_list_status", std::wstring(status) + (reform_rows.empty() ? L". No further reform." : L"."));
			// EU4's reform view (interface/countryreformview.gui gov_view_reform_select): the progress line and the levels.
			// EU4's header (FUN_141057ba0): the progress label is "progress/cost" with the bar at progress/cost, the
			// whole progress once every level is filled, and REFORM_ENACT_FOR_FREE while the next level costs nothing.
			const double next_cost = preview_next_reform_cost(catalog, reformer);
			const auto levels_of = catalog.reform_levels.find(reformer.government_key);
			const size_t level_count = levels_of != catalog.reform_levels.end() ? levels_of->second.size() : 0;
			const size_t filled_now = preview_reform_levels_filled(catalog, reformer);
			const bool all_filled = filled_now >= level_count;
			wchar_t progress[96];
			// FUN_141706270 of progress / 1000: whole points.
			if(all_filled) std::swprintf(progress, 96, L"%d", int(reformer.reform_progress));
			else std::swprintf(progress, 96, L"%d/%d", int(reformer.reform_progress), int(next_cost));
			reform_owned.emplace_back("reform_view_progress", all_filled || next_cost > 0 ? std::wstring(progress) :
				preview_loc_or(catalog, "REFORM_ENACT_FOR_FREE", L"Enact the First Tier Reform for free"));
			// EU4's reform_progress bar (countrygovernmentview.gfx: the green texture), filled to progress / the next cost.
			reform_owned.emplace_back("reform_view_bar_texture", L"gfx/interface/modifier_progress_w480_h18_green.dds");
			reform_owned.emplace_back("reform_view_fill", std::to_wstring(!all_filled && next_cost > 0 ? std::clamp(reformer.reform_progress / next_cost, 0.0, 1.0) : 1.0));
			// N_REFORM_UPGRADES_AVAILABLE with FUN_14040b350's count: from the next level on, each level whose cost the
			// remaining progress covers is counted and paid, while any progress remains.
			int affordable = 0;
			{
				double left = reformer.reform_progress;
				for(size_t tier = filled_now; tier < level_count && left > 0.0; ++tier) {
					const double cost = tier == 0 ? 0.0 : catalog.defines.get("NGovernment.GOVERNMENT_REFORM_BASE_COST", 100.0) +
						catalog.defines.get("NGovernment.GOVERNMENT_REFORM_COST_INCREASE", 40.0) * double(tier - 1);
					if(cost <= left) { left -= cost; ++affordable; }
				}
			}
			const auto put_key = [](std::wstring text, std::wstring_view key, std::wstring const& value) {
				for(const std::wstring mark : {L"$" + std::wstring(key) + L"$", L"$" + std::wstring(key) + L"|Y$"})
					if(const auto at = text.find(mark); at != std::wstring::npos) return text.replace(at, mark.size(), (mark.size() > key.size() + 2 ? L"\u00a7Y" + value + L"\u00a7!" : value));
				return text;
			};
			reform_owned.emplace_back("reform_view_available", put_key(preview_loc_or(catalog, "N_REFORM_UPGRADES_AVAILABLE", L"Reforms available: $UPGRADES|Y$"), L"UPGRADES", std::to_wstring(affordable)));
			// The next line: NO_MORE_UPGRADES once every level is filled, ALREADY_REACHED_TOOLTIP when the progress covers
			// the next cost, else NEXT_UPGRADE_AVAILABLE with the expected date (country +0x9a70). Approximation: that date
			// is taken as the first of the month in which this month's gain would cover the cost; how eu4.exe computes
			// +0x9a70 is not traced, and with no gain the line is left empty.
			std::wstring next_line;
			if(all_filled) next_line = preview_loc_or(catalog, "NO_MORE_UPGRADES", L"You have unlocked all the Government Reform Tiers");
			else if(reformer.reform_progress >= next_cost) next_line = preview_loc_or(catalog, "ALREADY_REACHED_TOOLTIP", L"We have enough to enact the next reform now!");
			else if(const double gain = preview_reform_progress_month(catalog, campaign_country); gain > 0) {
				static constexpr std::array<int, 13> month_start{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
				const int now = catalog.start_days + catalog.today;
				int month = 0;
				while(month < 11 && now % 365 >= month_start[month + 1]) ++month;
				const int months = int(std::ceil((next_cost - reformer.reform_progress) / gain));
				const int target = (now / 365 + (month + months) / 12) * 365 + month_start[(month + months) % 12];
				next_line = put_key(preview_loc_or(catalog, "NEXT_UPGRADE_AVAILABLE", L"Next Reform Tier: $NEXT|Y$"), L"NEXT", preview_format_date(catalog, target));
			}
			reform_owned.emplace_back("reform_view_next", next_line);
			reform_view_rows.clear();
			const auto levels = catalog.reform_levels.find(reformer.government_key);
			const auto names = catalog.reform_level_names.find(reformer.government_key);
			const size_t filled = preview_reform_levels_filled(catalog, reformer);
			// FUN_141057ba0 passes FUN_14040d7a0's result to every tier: reform progress at least the expand-administration
			// cost (FUN_14040d940: a define, taken as NCountry.EXPAND_ADMIN_COST, x (1 + expand_administration_cost), at least
			// 1). Without it an empty tier reads REFORM_LEVEL_LOCKED / REFORM_LEVEL_LOCKED_DESC (the owner's day-zero capture).
			double expand_modifier = 0;
			if(const auto m = reformer.start_modifiers.find("expand_administration_cost"); m != reformer.start_modifiers.end()) expand_modifier = m->second;
			const bool can_pick = reformer.reform_progress >= std::max(1.0, catalog.defines.get("NCountry.EXPAND_ADMIN_COST", 20.0) * (1.0 + expand_modifier));
			const preview_trigger_scope reform_scope{&catalog, unsigned(campaign_country), preview_calendar_year(catalog)};
			if(levels != catalog.reform_levels.end())
				// Every level, as FUN_141057ba0 lists them, each titled REFORM_LEVEL_TITLE "Tier $LEVEL$: $NAME|Y$"; its
				// reforms are those whose potential holds and the one taken (FUN_1407a5880), 4 to a row, and the entry is
				// gov_view_reform_level_entry_<rows> (110, 180, 260, 340 tall).
				for(size_t level = 0; level < levels->second.size(); ++level) {
					reform_view_row level_row;
					level_row.heading = true;
					const std::wstring level_name = names != catalog.reform_level_names.end() && level < names->second.size() ? names->second[level] : std::wstring{};
					level_row.label = put_key(put_key(preview_loc_or(catalog, "REFORM_LEVEL_TITLE", L"Tier $LEVEL$: $NAME|Y$"), L"LEVEL", std::to_wstring(level + 1)), L"NAME", level_name);
					const auto describe = [&](std::string const& key, reform_view_icon& icon) {
						const auto found = catalog.reform_data_by_key.find(key);
						const std::wstring name = found != catalog.reform_data_by_key.end() && !found->second.name.empty() ? found->second.name : simple_fs::utf8_to_native(key);
						icon.sprite = found != catalog.reform_data_by_key.end() ? found->second.icon : std::wstring{};
						icon.tooltip = name + (found != catalog.reform_data_by_key.end() ? L"\n" + found->second.effect : std::wstring{});
						return name;
					};
					const bool next_level = level == filled;
					std::string taken_key;
					for(auto const& key : levels->second[level]) {
						if(level_row.icons.size() >= 16) break;
						const bool taken = std::ranges::find(reformer.reform_keys, key) != reformer.reform_keys.end();
						if(!taken) {
							const auto found = catalog.reform_condition_nodes.find(key);
							if(found == catalog.reform_condition_nodes.end()) continue;
							if(found->second.potential && preview_eval_trigger(*catalog.event_documents[found->second.document], found->second.potential, reform_scope) != true) continue;
						}
						reform_view_icon icon;
						const auto name = describe(key, icon);
						icon.taken = taken;
						if(taken) { taken_key = key; level_row.value = name; level_row.tooltip = icon.tooltip; }
						// A reform of the next level is picked through reform_rows (its icon k is option k).
						if(next_level && !taken) {
							const auto option = std::ranges::find(reform_rows, key, &std::pair<std::string, bool>::first);
							icon.enabled = can_pick && option != reform_rows.end() && option->second && reformer.reform_progress >= next_cost;
							if(option != reform_rows.end() && !option->second) icon.tooltip += L"\n(requirements not met)";
						}
						level_row.icons.push_back(std::move(icon));
					}
					if(!taken_key.empty()) {
						// The taken reform's modifiers as EU4 lists them: icon and value, up to six, in eu4.exe's modifier order.
						if(const auto data = catalog.reform_data_by_key.find(taken_key); data != catalog.reform_data_by_key.end()) {
							auto terms = data->second.modifiers;
							std::ranges::stable_sort(terms, {}, [](auto const& t) { return eu4_modifier_rank(t.first); });
							level_row.modifiers = preview_estate_modifier_lines(catalog, reformer, terms, 1.0);
							if(level_row.modifiers.size() > 6) level_row.modifiers.resize(6);
						}
					} else if(!can_pick) {
						level_row.value = preview_loc_or(catalog, "REFORM_LEVEL_LOCKED", L"Locked");
						level_row.description = preview_loc_or(catalog, "REFORM_LEVEL_LOCKED_DESC", L"You cannot select any of these.");
					} else if(next_level) {
						level_row.value = preview_loc_or(catalog, "REFORM_UPGRADES_AVAILABLE", L"Reform available");
						level_row.description = preview_loc_or(catalog, "REFORM_UPGRADES_AVAILABLE_DESC", L"Spend one of your Upgrades to select one of the options.");
					} else {
						level_row.value = preview_loc_or(catalog, "REFORM_LEVEL_LOCKED", L"Locked");
						level_row.description = preview_loc_or(catalog, "REFORM_LEVEL_NEEDS_PREVIOUS_DESC", L"You need to enact the previous tiers before selecting any of these.");
					}
					static constexpr std::array<int, 4> entry_height{110, 180, 260, 340};
					level_row.height = entry_height[std::min<size_t>(3, level_row.icons.empty() ? 0 : (level_row.icons.size() - 1) / 4)];
					reform_view_rows.push_back(std::move(level_row));
				}
		}
		idea_select_rows.clear();
		if(idea_select_open && campaign_country) {
			for(size_t g = 0; g < catalog.idea_groups.size(); ++g)
				if(preview_idea_group_allowed(catalog, campaign_country, g, event_year)) idea_select_rows.push_back(uint16_t(g));
			for(auto& rows_of : idea_select_by_category) rows_of.clear();
			for(const auto g : idea_select_rows) idea_select_by_category[catalog.idea_groups[g].category].push_back(g);
			values.emplace_back("idea_select_shown", L"yes");
		}
		policy_select_rows.clear();
		if(policy_select_category >= 0 && campaign_country) {
			const preview_trigger_scope scope{&catalog, campaign_country, event_year};
			for(size_t p = 0; p < catalog.policies.size(); ++p) {
				auto const& policy = catalog.policies[p];
				if(policy.category != policy_select_category) continue;
				auto const& doc = *catalog.event_documents[policy.document];
				if(policy.potential && preview_eval_trigger(doc, policy.potential, scope) != true) continue;
				policy_select_rows.push_back(uint16_t(p));
			}
			values.emplace_back("policy_select_shown", L"yes");
			if(policy_select_rows.empty()) values.emplace_back("policy_select_none", L"yes");
		}
		event_option_rows.clear();
		event_option_tooltips.clear();
		event_option_indices.clear();
		// The first pending event that is due (country_event = { days = N } waits). A secondary seat (the interface's
		// country is not the simulation's player) shows its own due event from catalog.seat_events.
		event_seat_index = SIZE_MAX;
		const bool secondary_seat = campaign_country && catalog.player && unsigned(campaign_country) != catalog.player;
		auto due = std::ranges::find_if(catalog.pending_events, [&](auto const& p) { return p.day <= catalog.today; });
		if(secondary_seat) {
			const auto seat_due = std::ranges::find_if(catalog.seat_events,
				[&](auto const& p) { return p.country == unsigned(campaign_country) && p.day <= catalog.today; });
			due = seat_due;
			if(seat_due != catalog.seat_events.end()) event_seat_index = size_t(seat_due - catalog.seat_events.begin());
		}
		if(campaign_country && due != (secondary_seat ? catalog.seat_events.end() : catalog.pending_events.end()))
			if(const auto* e = preview_find_event(catalog, due->id)) {
				auto shown = preview_present_event(catalog, *e, campaign_country, event_year, true, due->from, due->province);
				event_window_texts = {std::move(shown.title), std::move(shown.desc), simple_fs::utf8_to_native(shown.picture)};
				event_option_rows = std::move(shown.option_names);
				event_option_tooltips = std::move(shown.option_tooltips);
				event_option_indices = std::move(shown.options);
				if(event_option_rows.empty()) { event_option_rows.push_back(L"OK"); event_option_indices.push_back(0); }
				values.emplace_back("event_shown", L"yes");
				values.emplace_back("event_title", event_window_texts[0]);
				values.emplace_back("event_desc", event_window_texts[1]);
				values.emplace_back("event_picture", event_window_texts[2]);
			}
		// EU4's DefaultPopup (eu3dialog.gui) for the campaign country's oldest waiting message: <TYPE>_HEADER, _1 .. _6 and
		// _BTN1 with the message's tokens. $MONARCHTITLE$ is "MY" + " " + the ruler's title (eu4.exe FUN_140317b30 with
		// FUN_140315ad0; a regent's title is not modelled). Tokens Mercator does not fill ($MESSENGER$, $CASUS$, casualty
		// counts...) are left out of the line.
		{
			const auto popup = std::ranges::find(catalog.message_popups, unsigned(campaign_country), &preview_catalog::log_message::country);
			message_popup_shown = campaign_country && popup != catalog.message_popups.end();
			if(message_popup_shown) {
				auto tokens = popup->tokens;
				const auto title = preview_court_title(catalog, unsigned(campaign_country), preview_court_member::ruler, catalog.countries[campaign_country].ruler_female);
				tokens.emplace_back(L"$MONARCHTITLE$", preview_localised(catalog, "MY") + (title.empty() ? std::wstring{} : L" " + title));
				const auto line = [&](char const* suffix) {
					std::wstring text = preview_localised(catalog, popup->type + suffix);
					for(auto const& [token, value] : tokens) preview_replace_token(text, token, value);
					for(size_t at = text.find(L'$'); at != std::wstring::npos; at = text.find(L'$', at)) {
						const size_t close = text.find(L'$', at + 1);
						if(close == std::wstring::npos) break;
						const bool token = close > at + 1 && std::all_of(text.begin() + long(at) + 1, text.begin() + long(close),
							[](wchar_t c) { return (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'|'; });
						if(token) text.erase(at, close - at + 1);
						else at = close;
					}
					return text;
				};
				auto& t = message_popup_texts;
				t[0] = line("_HEADER");
				for(size_t i = 1; i <= 6; ++i) t[i] = line(("_" + std::to_string(i)).c_str());
				t[7] = line("_BTN1");
				if(t[7].empty()) t[7] = preview_loc_or(catalog, "OK", L"OK");
				values.emplace_back("message_popup_shown", L"yes");
				values.emplace_back("message_popup_header", t[0]);
				static constexpr std::array<char const*, 6> line_names{"message_popup_line1", "message_popup_line2", "message_popup_line3",
					"message_popup_line4", "message_popup_line5", "message_popup_line6"};
				for(size_t i = 1; i <= 6; ++i) values.emplace_back(line_names[i - 1], t[i]);
				values.emplace_back("message_popup_ok", t[7]);
				// The shields: the player's on the left, the message's other country (if any) on the right.
				const auto tag_of = [&](unsigned id) {
					std::wstring tag;
					if(id && id < catalog.countries.size()) for(const char c : catalog.countries[id].tag) tag.push_back(wchar_t(c));
					return tag;
				};
				t[10] = tag_of(unsigned(campaign_country));
				t[11] = tag_of(popup->other);
				values.emplace_back("message_popup_left_tag", t[10]);
				if(!message_settings_type.empty()) {
					auto& m = message_settings_texts;
					m[0] = preview_localised(catalog, message_settings_type + "_TITLE");
					if(m[0].empty()) m[0] = std::wstring(message_settings_type.begin(), message_settings_type.end());
					static constexpr std::array<char const*, 5> labels{"LOG_SETTING_LOG", "LOG_SETTING_POPUP", "LOG_SETTING_MAP", "LOG_SETTING_PAUSE", "LOG_SETTING_ICON"};
					static constexpr std::array<char const*, 5> label_names{"message_settings_log", "message_settings_popup", "message_settings_onmap", "message_settings_pause", "message_settings_icon"};
					static constexpr std::array<char const*, 5> frame_names{"message_settings_log_frame", "message_settings_popup_frame", "message_settings_onmap_frame", "message_settings_pause_frame", "message_settings_icon_frame"};
					for(size_t i = 0; i < 5; ++i) {
						m[1 + i] = preview_localised(catalog, labels[i]);
						m[6 + i] = message_settings_edit[i] ? L"2" : L"1";
						values.emplace_back(label_names[i], m[1 + i]);
						values.emplace_back(frame_names[i], m[6 + i]);
					}
					m[11] = preview_loc_or(catalog, "CANCEL", L"Cancel");
					values.emplace_back("message_settings_shown", L"yes");
					values.emplace_back("message_settings_title", m[0]);
					values.emplace_back("message_settings_cancel", m[11]);
				}
				if(!t[11].empty()) values.emplace_back("message_popup_right_tag", t[11]);
				// eu4.exe FUN_1408c7790: with its flag at the message's +0x60 set, CenterOK is hidden and AgreeButton (_BTN2) and
				// DeclineButton (_BTN3, "Go to") are shown. The flag is taken to be "the message has a place" (not traced).
				t[8] = line("_BTN2");
				t[9] = line("_BTN3");
				if(popup->province && !t[9].empty()) {
					if(t[8].empty()) t[8] = t[7];
					values.emplace_back("message_popup_place", L"yes");
					values.emplace_back("message_popup_agree", t[8]);
					values.emplace_back("message_popup_goto", t[9]);
				} else values.emplace_back("message_popup_center", L"yes");
			}
		}
		// EU4's NewColonialCountryPopup (new_colonial_country_message.gui) for the player's first new colonial new_nation:
		// NEWCOLONIALCOUNTRY_1..5, the name in Line2's edit box (the region's suggested name until the player types), and
		// the colonial subject types as checkboxes. Line1 header's $MESSENGER$ is not modelled.
		{
			unsigned new_nation = 0;
			for(const auto id : catalog.new_colonial_popups)
				if(id < catalog.countries.size() && campaign_country && catalog.countries[id].overlord == unsigned(campaign_country)) { new_nation = id; break; }
			if(new_nation != colonial_popup_nation) {
				colonial_popup_nation = new_nation;
				colonial_name_edit = new_nation ? catalog.countries[new_nation].name : std::wstring{};
			}
			if(new_nation) {
				auto const& k = catalog.countries[new_nation];
				auto& t = colonial_popup_texts;
				const auto loc = [&](char const* key) { return preview_event_text(catalog, key, unsigned(campaign_country)); };
				t[0] = loc("NEWCOLONIALCOUNTRY_1");
				t[1] = colonial_name_edit + L"|";
				t[2] = loc("NEWCOLONIALCOUNTRY_3");
				t[3] = loc("NEWCOLONIALCOUNTRY_4");
				const auto fill = [](std::wstring& text, std::wstring_view from, std::wstring const& to) {
					for(size_t at; (at = text.find(from)) != text.npos;) text.replace(at, from.size(), to);
				};
				fill(t[3], L"$COUNTRY$", catalog.countries[campaign_country].name);
				fill(t[3], L"$REGION$", preview_loc_or(catalog, k.colonial_nation_region, preview_script_text(k.colonial_nation_region)));
				t[4] = loc("NEWCOLONIALCOUNTRY_5");
				t[5] = preview_loc_or(catalog, "OK", L"OK");
				values.emplace_back("colonial_popup_shown", L"yes");
				values.emplace_back("colonial_popup_title", t[0]);
				values.emplace_back("colonial_popup_name", t[1]);
				values.emplace_back("colonial_popup_line3", t[2]);
				values.emplace_back("colonial_popup_line4", t[3]);
				values.emplace_back("colonial_popup_line5", t[4]);
				values.emplace_back("colonial_popup_ok", t[5]);
				static constexpr std::array<std::string_view, 4> type_names{"colonial_type_1_name", "colonial_type_2_name", "colonial_type_3_name", "colonial_type_4_name"};
				static constexpr std::array<std::string_view, 4> type_checked{"colonial_type_1_frame", "colonial_type_2_frame", "colonial_type_3_frame", "colonial_type_4_frame"};
				for(size_t i = 0; i < type_names.size() && i < catalog.colonial_subject_types.size(); ++i) {
					auto const& type = catalog.colonial_subject_types[i];
					const auto info = catalog.subject_types.find(type);
					t[6 + i] = preview_loc_or(catalog, type, info == catalog.subject_types.end() ? preview_script_text(type) : info->second.title);
					values.emplace_back(type_names[i], t[6 + i]);
					values.emplace_back(type_checked[i], k.subject_type == type ? L"2" : L"1"); // buttonCheckbox_gold: frame 2 is ticked
				}
			}
		}
		// The leader picker (unitpanel_sub.gui leader_selection_panel) for the selected army of the player's: the
		// player's leaders that fit it, in their list order.
		leader_select_rows.clear();
		if(leader_select_army >= 0 && leader_select_army == selected_army && size_t(leader_select_army) < catalog.armies.size() && campaign_country &&
				catalog.armies[size_t(leader_select_army)].owner == campaign_country && campaign_country < catalog.management.size()) {
			auto const& army = catalog.armies[size_t(leader_select_army)];
			for(size_t l = 0; l < catalog.management[campaign_country].leader_frames.size(); ++l)
				if(int(l) != army.leader && preview_leader_fits(catalog, army, int(l))) leader_select_rows.push_back(int(l));
			values.emplace_back("leader_select_shown", L"yes");
			// The panel's Recruit General button (recruit_general), for the player's country.
			auto const& own = catalog.countries[campaign_country];
			if(preview_can_recruit_general(catalog, own)) values.emplace_back("leader_select_can_recruit", L"yes");
			const auto tip = catalog.event_texts.find("RECRUIT_GENERAL_IRO");
			std::wstring recruit_tip = tip != catalog.event_texts.end() ? tip->second : std::wstring{};
			if(const auto at = recruit_tip.find(L"$COST$"); at != recruit_tip.npos) recruit_tip.replace(at, 6, std::to_wstring((long long)preview_recruit_general_cost(catalog, own)));
			values.emplace_back("leader_select_recruit_tooltip", recruit_tip);
			if(!army.general.empty()) values.emplace_back("leader_select_has_leader", L"yes");
		}
		// The regiment list in the troop panel gives way to the siege or battle window, or the leader picker, in the lower left.
		if(std::ranges::any_of(values, [](auto const& v) { return v.first == "siege_shown" || v.first == "battle_shown" || v.first == "leader_select_shown"; }))
			values.emplace_back("lower_window_shown", L"yes");
		values.emplace_back("army_supply", army_supply);
		values.emplace_back("army_selection", army_selection);
		// The reorganize window: each side's name, and per kind (infantry, cavalry, artillery, or heavy, light, galley,
		// transport) its regiments and men (ships), with the transfer-all buttons lit when that side has the kind.
		if(reorg_open && reorg_left >= 0 && size_t(reorg_left) < catalog.armies.size()) {
			auto const& left = catalog.armies[size_t(reorg_left)];
			const bool right_ok = reorg_right >= 0 && size_t(reorg_right) < catalog.armies.size();
			values.emplace_back("reorg_shown", L"yes");
			values.emplace_back(left.navy ? "reorg_naval" : "reorg_land", L"yes");
			values.emplace_back("reorg_name_left", left.name);
			static std::wstring next_name;
			next_name = right_ok ? catalog.armies[size_t(reorg_right)].name : preview_next_unit_name(catalog, left.owner, left.navy);
			values.emplace_back("reorg_name_right", next_name);
			if(right_ok && !catalog.armies[size_t(reorg_right)].units.empty()) values.emplace_back("reorg_right_exists", L"yes");
			static constexpr std::array<std::string_view, 4> land_kinds{"infantry", "cavalry", "artillery", ""}, naval_kinds{"heavy_ship", "light_ship", "galley", "transport"};
			// [side * 4 + kind] for _count, _men and _any.
			static const std::array<std::array<std::string, 3>, 8> keys = [] {
				std::array<std::array<std::string, 3>, 8> k;
				for(size_t i = 0; i < 8; ++i) {
					const auto base = std::string(i < 4 ? "reorg_left_" : "reorg_right_") + std::to_string(i % 4 + 1);
					k[i] = {base + "_count", base + "_men", base + "_any"};
				}
				return k;
			}();
			static std::array<std::wstring, 8> counts, men;
			for(size_t side = 0; side < 2; ++side) {
				const int index = side == 0 ? reorg_left : reorg_right;
				for(size_t k = 0; k < 4; ++k) {
					auto const kind = (left.navy ? naval_kinds : land_kinds)[k];
					int n = 0;
					double strength = 0.0;
					if(index >= 0 && size_t(index) < catalog.armies.size() && !kind.empty())
						for(auto const& r : catalog.armies[size_t(index)].units)
							if(r.type < catalog.unit_types.size() && catalog.unit_types[r.type].kind == kind) { ++n; strength += r.strength; }
					counts[side * 4 + k] = std::to_wstring(n);
					men[side * 4 + k] = left.navy ? std::wstring{} : std::to_wstring(std::lround(strength * 1000.0));
					values.emplace_back(keys[side * 4 + k][0], counts[side * 4 + k]);
					values.emplace_back(keys[side * 4 + k][1], men[side * 4 + k]);
					if(n > 0) values.emplace_back(keys[side * 4 + k][2], L"yes");
				}
			}
		}
		// The reorganize buttons: the unit panel's (REORGANIZE_UNITS; a unit fighting or retreating cannot) and the selection
		// bar's (REORGANISE_UNITS and its description, two units under the merge check, else the refusal).
		static std::wstring reorg_tip, reorg_two_tip;
		reorg_tip.clear(); reorg_two_tip.clear();
		const auto loc_text = [&](std::string_view key) {
			const auto found = catalog.event_texts.find(std::string(key));
			return found != catalog.event_texts.end() && !found->second.empty() ? found->second : preview_script_text(key);
		};
		if(army_shown && army_shown->owner == campaign_country) {
			reorg_tip = loc_text("REORGANIZE_UNITS");
			if(army_shown->state == preview_army::activity::fighting) reorg_tip += L"\n" + loc_text("NO_REORGANISE_UNIT_IN_COMBAT");
			else if(army_shown->state == preview_army::activity::retreating) reorg_tip += L"\n" + loc_text("NO_REORGANISE_UNIT_RETREATING");
			else values.emplace_back("army_can_reorg", L"yes");
		}
		values.emplace_back("army_reorg_tooltip", reorg_tip);
		// The military view's leader pip icons (countrymilitaryview.gui icon_leader_*): EU4 shows their hints
		// (hints/hints.txt hint_leaderfire ... : HINT_LEADER*_TITLE and _TEXT).
		static std::array<std::wstring, 4> pip_hints;
		static constexpr std::array<std::string_view, 4> pip_keys{"FIRE", "SHOCK", "MANEUVER", "SIEGE"};
		static constexpr std::array<std::string_view, 4> pip_bindings{"hint_leader_fire", "hint_leader_shock", "hint_leader_maneuver", "hint_leader_siege"};
		for(size_t k = 0; k < 4; ++k) {
			const std::string base = "HINT_LEADER" + std::string(pip_keys[k]);
			pip_hints[k] = loc_text(base + "_TITLE") + L"\n" + loc_text(base + "_TEXT");
			values.emplace_back(pip_bindings[k], pip_hints[k]);
		}
		// Detach damaged (preview_detach_damaged): UNIT_DETACH_DAMAGED, or the refusal; lit with a unit below full strength.
		static std::wstring detach_damaged_tip;
		detach_damaged_tip.clear();
		if(army_shown && army_shown->owner == campaign_country) {
			const auto refusal = preview_detach_damaged_refusal(catalog, size_t(army_shown - catalog.armies.data()));
			detach_damaged_tip = loc_text("UNIT_DETACH_DAMAGED");
			if(refusal.empty()) values.emplace_back("army_can_detach_damaged", L"yes");
			else if(refusal == "CANT_DETACH_IN_COMBAT") detach_damaged_tip += L"\n" + loc_text(refusal);
		}
		values.emplace_back("army_detach_damaged_tooltip", detach_damaged_tip);
		if(selected_count >= 2) {
			reorg_two_tip = loc_text("REORGANISE_UNITS");
			const auto refusal = selected_count != 2 || selected_list.size() != 2 ? std::string("REORGANIZE_WRONG_NUMBER_OF_UNITS") : preview_merge_refusal(catalog, selected_list);
			if(refusal.empty()) values.emplace_back("army_can_reorg_two", L"yes");
			reorg_two_tip += L"\n" + loc_text(refusal.empty() ? std::string_view("REORGANISE_UNITS_DRO") : std::string_view(refusal));
		}
		values.emplace_back("army_reorg_two_tooltip", reorg_two_tip);
		// The selection bar's merge (preview_merge_armies): MERGE_UNITS and MERGE_UNITS_DRO, or the refusal.
		if(selected_count >= 2) {
			const auto& loc = loc_text;
			const auto refusal = preview_merge_refusal(catalog, selected_list);
			if(refusal.empty()) values.emplace_back("army_can_merge", L"yes");
			static std::wstring merge_tip;
			merge_tip = loc("MERGE_UNITS") + L"\n" + loc(refusal.empty() ? std::string_view("MERGE_UNITS_DRO") : std::string_view(refusal));
			values.emplace_back("army_merge_tooltip", merge_tip);
		}
		values.emplace_back("army_leader", army_leader);
		values.emplace_back("army_location", army_location);
		values.emplace_back("army_morale_share", army_morale_share);
		values.emplace_back("army_morale_texture", army_morale_texture);
		values.emplace_back("army_owner", army_owner);
		values.emplace_back("army_owner_tag", army_owner_tag);
		values.emplace_back("army_status", army_status);
		values.emplace_back("army_infantry", army_infantry);
		values.emplace_back("army_cavalry", army_cavalry);
		values.emplace_back("army_artillery", army_artillery);
		values.emplace_back("army_men", army_men);
		values.emplace_back("army_morale", army_morale);
		values.emplace_back("army_quality", army_quality);
		// Recruitment: the selected province's queue, the player's manpower pool and the last recruit result.
		std::wstring province_land_queue = L"0", nation_manpower = L"-", recruit_title, ship_title, treasury_tooltip;
		{
			unsigned queued = 0;
			for(auto const& r : catalog.recruitments) queued += r.province == province;
			province_land_queue = std::to_wstring(queued);
			if(nation.military.known) nation_manpower = std::to_wstring(int(std::lround(nation.military.manpower)));
		}
		values.emplace_back("province_land_queue", province_land_queue);
		values.emplace_back("nation_manpower", nation_manpower);
		std::wstring nation_treasury = L"-", nation_manpower_grouped = L"-", nation_max_manpower = L"-";
		std::wstring nation_sailors = L"-", nation_max_sailors = L"-";
		if(nation.military.known) {
			nation_treasury = std::to_wstring(std::lround(nation.military.treasury));
			nation_manpower_grouped = grouped(std::llround(nation.military.manpower));
			nation_max_manpower = grouped(std::llround(nation.economy.max_manpower));
			nation_sailors = grouped(std::llround(nation.military.sailors));
			nation_max_sailors = grouped(std::llround(nation.economy.max_sailors));
		}
		recruit_title = L"Recruit · " + nation_treasury + L" ducats · manpower " + nation_manpower_grouped;
		ship_title = L"Build ships · " + nation_treasury + L" ducats";
		values.emplace_back("nation_treasury", nation_treasury);
		// The treasury tooltip (FUN_140333750): CASH_IRO with YOU_HAVE (YOU_HAVE_CASH, THEY_HAVE_CASH for another country)
		// and MONTHLY, then the 14-dash line EU4 puts between a tooltip's two parts, then CASH_DRO and one line per
		// non-zero slot of last month's ledger, "<slot name>: §G+v§!¤" for income and "§R-v" for expenses, in slot order.
		// Income slots 9-11, 13, 14 and expense slots 11-14, 16-20, 28, 32, 35, 36 are left out. Amounts are eu4.exe's
		// thousandths cut to two decimals; MONTHLY is income minus expenses with a "+" when positive. Last month is the
		// ledger between the two most recent month ticks (military_values::income_tick - income_closed).
		if(nation.military.known) {
			const auto loc = [&](std::string const& key) {
				const auto found = catalog.event_texts.find(key);
				auto text = found != catalog.event_texts.end() && !found->second.empty() ? found->second : std::wstring(key.begin(), key.end());
				for(size_t at = text.find(L"\\n"); at != text.npos; at = text.find(L"\\n", at + 1)) text.replace(at, 2, L"\n");
				return text;
			};
			const auto fill = [](std::wstring text, std::wstring_view name, std::wstring const& with) {
				const auto token = L"$" + std::wstring(name) + L"$";
				if(const auto at = text.find(token); at != text.npos) text.replace(at, token.size(), with);
				return text;
			};
			const auto amount = [](double ducats) {
				const auto thousandths = std::llround(std::abs(ducats) * 1000.0);
				std::wstring digits = std::to_wstring(thousandths % 1000 + 1000);
				return std::to_wstring(thousandths / 1000) + L"." + digits.substr(1, 2);
			};
			static constexpr std::array<char const*, 19> income_names{"INCOMETAX", "INCOMEPROD", "INCOMETRADE", "INCOMEGOLD",
				"INCOMETARRIFFS", "INCOMEVASSAL", "INCOMEHARBORFEES", "INCOMESUBS", "INCOME_WAR_REPARATION", "INCOMELOAN", "INCOMEGIFT",
				"INCOMEEVENT", "SPOILS_OF_WAR_ECOVIEW", "INCOME_TREASURE_FLEET", "SIPHON_INCOME", "CONDOTTIERI", "KNOWLEDGE_SHARING",
				"INC_BLOCKADES", "INC_LOOTING"};
			static constexpr std::array<char const*, 38> expense_names{"EXPENSECOURTMAINTENANCE", "EXPENSEINTEREST",
				"EXPENSE_STATE_MAINTENANCE", "EXPENSEHARBORFEES", "EXPENSESUBS", "EXPENSE_WAR_REPARATIONS", "EXPENSEAM", "EXPENSEFM",
				"EXPENSEFORTM", "COLONIAL_MAINTENANCE", "EXPENSEMISSIONARY", "EXPENSEARMY", "EXPENSEFLEET", "EXPENSEFORT", "EXPENSEMAN",
				"EXPENSESUPPORTREBELS", "EXPENSELOAN", "EXPENSEGIFT", "EXPENSECOURT", "EXPENSEEVENTS", "EXPENSEPEACE", "EXPENSEVASSAL",
				"EXPENSETARIFFS", "SUPPORT_LOYALISTS", "SEND_OFFICERS", "EXPENSE_SIPHON_INCOME", "CONDOTTIERI", "EXPENSE_CORRUPTION",
				"EXPENSE_TECHNOLOGY", "EXPENSE_GREAT_POWER", "KNOWLEDGE_SHARING", "TRADE_COMPANY_INVESTMENTS", "NONE", "EXP_BLOCKADES",
				"EXP_LOOTING", "EXPENSEGREATPROJECTS", "CENTRE_OF_TRADE_UPGRADE", "COLONY_CHANGES"};
			auto const& m = nation.military;
			std::wstring lines;
			double balance = 0;
			for(size_t i = 0; i < income_names.size(); ++i) {
				const double v = m.income_tick[i] - m.income_closed[i];
				balance += v;
				if(std::llround(v * 1000.0) == 0 || i == 9 || i == 10 || i == 11 || i == 13 || i == 14) continue;
				lines += loc(income_names[i]) + L": \u00a7G+" + amount(v) + L"\u00a7!\u00a4\n";
			}
			for(size_t i = 0; i < expense_names.size(); ++i) {
				const double v = m.expense_tick[i] - m.expense_closed[i];
				balance -= v;
				if(std::llround(v * 1000.0) == 0 || (i >= 11 && i <= 14) || (i >= 16 && i <= 20) || i == 28 || i == 32 || i == 35 || i == 36) continue;
				lines += loc(expense_names[i]) + L": \u00a7R-" + amount(v) + L"\u00a7!\u00a4\n";
			}
			const auto have = fill(loc(nation_country == campaign_country ? "YOU_HAVE_CASH" : "THEY_HAVE_CASH"), L"CURRENT",
				(m.treasury < 0 ? L"-" : L"") + amount(m.treasury));
			const auto monthly = (balance > 0 ? L"+" : balance < 0 ? L"-" : L"") + amount(balance);
			treasury_tooltip = fill(fill(loc("CASH_IRO"), L"YOU_HAVE", have), L"MONTHLY", monthly) + L"\n--------------\n" + loc("CASH_DRO") + lines;
			while(!treasury_tooltip.empty() && treasury_tooltip.back() == L'\n') treasury_tooltip.pop_back();
		}
		values.emplace_back("treasury_tooltip", treasury_tooltip);
		static const std::array<char const*, 3> power_keys{"nation_adm_power", "nation_dip_power", "nation_mil_power"};
		static const std::array<char const*, 3> power_gain_keys{"nation_adm_gain", "nation_dip_gain", "nation_mil_gain"};
		// values holds views: the texts live in arrays that outlast it.
		std::array<std::wstring, 4> realm_texts{L"-", L"-", L"-", L"-"};
		if(nation.military.known) {
			const auto two = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(2) << v; return o.str(); };
			realm_texts = {std::to_wstring(std::lround(nation.stability)), two(nation.corruption), std::to_wstring(std::lround(nation.prestige)),
				nation.monarchy ? std::to_wstring(std::lround(nation.legitimacy)) : std::wstring(L"-")};
		}
		values.emplace_back("nation_stability", realm_texts[0]);
		static std::wstring stability_cost_text;
		stability_cost_text = std::to_wstring(std::lround(preview_stability_cost(catalog.defines, nation)));
		values.emplace_back("nation_stability_cost", stability_cost_text);
		values.emplace_back("nation_corruption", realm_texts[1]);
		values.emplace_back("nation_prestige", realm_texts[2]);
		values.emplace_back("nation_legitimacy", realm_texts[3]);
		std::array<std::wstring, 4> envoy_texts{L"-", L"-", L"-", L"-"};
		if(nation.religion_known)
			envoy_texts = {std::to_wstring(std::lround(nation.merchants)), std::to_wstring(std::lround(nation.colonists)),
				std::to_wstring(std::lround(nation.diplomats)), std::to_wstring(std::lround(nation.missionaries))};
		values.emplace_back("nation_merchants", envoy_texts[0]);
		values.emplace_back("nation_colonists", envoy_texts[1]);
		values.emplace_back("nation_diplomats", envoy_texts[2]);
		values.emplace_back("nation_missionaries", envoy_texts[3]);
		// The top bar's own texts (FUN_141435530), kept apart from the tooltips' plain values:
		// - stability: the whole part (cut towards zero), "§W+N" from 0 up, "§R-N" below;
		// - prestige: the whole part, "§W+N" above 0, "§Y0", "§R-N" below;
		// - corruption (FUN_140325070): rounded up to a whole number, 100 shown as 99 until it is exactly 100;
		// - envoys (FUN_141431dd0): "free/total", §G when all are free, §W when some are, §g when none are. Merchants on
		//   their way or placed are busy; diplomats, colonists and missionaries are not sent in the preview, so all are free.
		std::array<std::wstring, 8> bar_texts{L"-", L"-", L"-", L"-", L"-", L"-", L"-", L""};
		if(nation.military.known) {
			const long long stability = (long long)nation.stability;
			bar_texts[0] = stability < 0 ? L"\u00a7R" + std::to_wstring(stability) + L"\u00a7!" : L"\u00a7W+" + std::to_wstring(stability) + L"\u00a7!";
			const long long corruption_k = (long long)(nation.corruption * 1000.0);
			long long corruption = corruption_k / 1000 + (corruption_k % 1000 != 0 && corruption_k > 0 ? 1 : 0);
			if(corruption == 100 && corruption_k < 100000) corruption = 99;
			bar_texts[1] = std::to_wstring(corruption);
			const long long prestige = (long long)nation.prestige;
			bar_texts[2] = prestige > 0 ? L"\u00a7W+" + std::to_wstring(prestige) + L"\u00a7!" : prestige == 0 ? std::wstring(L"\u00a7Y0\u00a7!") :
				L"\u00a7R" + std::to_wstring(prestige) + L"\u00a7!";
		}
		if(nation.religion_known) {
			const auto envoy = [](long long total, long long busy) {
				const long long free = std::max(0LL, total - busy);
				const wchar_t* ink = free > 0 && free < total ? L"\u00a7W" : free > 0 && free == total ? L"\u00a7G" : L"\u00a7g";
				return std::wstring(ink) + std::to_wstring(free) + L"/" + std::to_wstring(total) + L"\u00a7!";
			};
			bar_texts[3] = envoy(std::lround(nation.merchants), (long long)nation.merchants_placed.size());
			bar_texts[4] = envoy(std::lround(nation.colonists), 0);
			bar_texts[5] = envoy(std::lround(nation.diplomats), 0);
			bar_texts[6] = envoy(std::lround(nation.missionaries), 0);
			// The powerprojection_topbar window (FUN_141432de0) shows for a country that is not a subject (eu4.exe
			// FUN_1414353c0 also keeps it for some subject types; a subject otherwise gets liberty_desire_topbar, not built).
			// Its text (FUN_141434650): the power projection cut to whole points, "§W+n" above 0, "§Y0" at 0, "§R-n" below.
			if(!nation.overlord) {
				const int projection = int(preview_power_projection(nation));
				bar_texts[7] = projection > 0 ? L"\u00a7W+" + std::to_wstring(projection) :
					projection < 0 ? L"\u00a7R" + std::to_wstring(projection) : std::wstring(L"\u00a7Y0");
			}
		}
		static constexpr std::array<char const*, 8> bar_keys{"topbar_stability", "topbar_corruption", "topbar_prestige", "topbar_merchants",
			"topbar_colonists", "topbar_diplomats", "topbar_missionaries", "topbar_power_projection"};
		for(size_t k = 0; k < bar_keys.size(); ++k) values.emplace_back(bar_keys[k], bar_texts[k]);
		{
			wchar_t buf[64];
			std::swprintf(buf, 64, L"%.2f", nation.reform_progress);
			wchar_t gain[64];
			std::swprintf(gain, 64, L"%.2f", preview_reform_progress_month(catalog, unsigned(nation_country)));
			reform_owned.emplace_back("nation_reform_progress", std::wstring(buf));
			reform_owned.emplace_back("nation_reform_progress_monthly", std::wstring(gain));
		}
		{
			// The shield's reform disc (FUN_141435530): the share of the next reform's cost in whole percent, cut towards zero
			// (progress x 1000 / cost, x 100 / 1000); 100 once every reform level is filled or the next level costs nothing.
			auto const& shield_owner = catalog.countries.at(country);
			const auto levels = catalog.reform_levels.find(shield_owner.government_key);
			const size_t filled = preview_reform_levels_filled(catalog, shield_owner);
			const double cost = preview_next_reform_cost(catalog, shield_owner);
			const bool last = levels == catalog.reform_levels.end() || filled >= levels->second.size();
			const long long percent = last || cost < 1.0 ? 100 : std::clamp((long long)(shield_owner.reform_progress * 1000.0) * 1000 / (long long)(cost * 1000.0) * 100 / 1000, 0LL, 100LL);
			reform_owned.emplace_back("topbar_reform_fill", std::to_wstring(double(percent) / 100.0));
			reform_owned.emplace_back("topbar_reform_green", L"gfx/interface/government_reforms_button_base_green.dds");
			// The great-power glow and button need Rights of Man or Emperor (FUN_1401295e0: flags 0x14233ff20, 0x14233ff44);
			// the glow is for a great power (FUN_1407cf050).
			const bool dlc = std::ranges::find(catalog.active_dlcs, std::string("Rights of Man")) != catalog.active_dlcs.end() ||
				std::ranges::find(catalog.active_dlcs, std::string("Emperor")) != catalog.active_dlcs.end();
			const bool great = std::ranges::find(catalog.great_powers, country) != catalog.great_powers.end();
			reform_owned.emplace_back("great_power_dlc", dlc ? L"1" : L"");
			reform_owned.emplace_back("player_great_power_glow", dlc && great ? L"1" : L"");
			if(great_powers_open) {
				great_powers_texts[0] = preview_loc_or(catalog, "GREATPOWERWIN_TITLE", L"The Great Powers of the World");
				great_powers_texts[1] = preview_loc_or(catalog, "HEGEMONS_TITLE_WIN", L"Hegemons");
				great_powers_texts[2] = preview_loc_or(catalog, "PAPACY_CLOSE", L"Close");
				great_powers_texts[3] = preview_loc_or(catalog, "GREATPOWERWIN_NAME", L"Name");
				reform_owned.emplace_back("great_powers_shown", L"yes");
				reform_owned.emplace_back("great_powers_title", great_powers_texts[0]);
				reform_owned.emplace_back("great_powers_hegemons", great_powers_texts[1]);
				reform_owned.emplace_back("great_powers_close", great_powers_texts[2]);
				reform_owned.emplace_back("great_powers_name_header", great_powers_texts[3]);
			}
		}
		{
			// The outliner's sections for the player (FUN_1412adbc0 order), at most eight rows each.
			auto const& me = catalog.countries.at(country);
			const auto loc = [&](char const* key) {
				const auto found = catalog.event_texts.find(key);
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(key);
			};
			const auto preview_replace = [](std::wstring row_text, std::wstring_view mark, std::wstring const& value) {
				for(size_t at = 0; (at = row_text.find(mark, at)) != row_text.npos; at += value.size()) row_text.replace(at, mark.size(), value);
				return row_text;
			};
			const auto row = [&](std::string_view section, size_t n, std::wstring info, std::wstring entry_text) {
				if(n >= 8) return;
				const auto base = "outliner_" + std::string(section) + "_" + std::to_string(n + 1);
				reform_owned.emplace_back(base + "_info", std::move(info));
				reform_owned.emplace_back(base + "_entry", std::move(entry_text));
			};
			// Diplomats: each free envoy, ENVOY_FREE "§YFree§!" (FUN_1406ffcf0) and its name. EU4 names an envoy when it is
			// created: a given name from the country's monarch_names (weight-0 names are picked too, so not by weight) and a
			// surname from its leader_names (the 1444 capture's France: Jean-Antoine de Boissieu, Philippe de Pellefort, Simon
			// de La Barthe). The generator is not traced; Mercator picks both evenly with a fixed per-country sequence.
			if(me.religion_known) {
				std::vector<std::wstring const*> given;
				for(auto const& [name, weight] : me.monarch_names) if(weight >= 0) given.push_back(&name);
				uint64_t seed = 0x9e3779b97f4a7c15ull;
				for(const auto c : me.tag) seed = (seed ^ uint64_t(uint8_t(c))) * 0x100000001b3ull;
				const auto next = [&] { seed += 0x9e3779b97f4a7c15ull; uint64_t z = seed; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
					z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; return z ^ (z >> 31); };
				const long long envoys = std::llround(me.diplomats);
				for(long long n = 0; n < envoys; ++n) {
					std::wstring name;
					if(!given.empty()) name = *given[size_t(next() % given.size())];
					if(!me.leader_names.empty()) name += (name.empty() ? L"" : L" ") + me.leader_names[size_t(next() % me.leader_names.size())];
					row("diplomats", size_t(n), loc("ENVOY_FREE"), name.empty() ? std::wstring(L"-") : name);
				}
			}
			// Merchants (FUN_1412bea50): the node, then INCOME_IN_TRADE2 "Collects §Y$VAL$§!¤" where it collects or
			// TRANSFER_IN_TRADE2 "§Y$VAL$§!¤ to $WHERE$" where it steers; values in thousandths cut to two decimals (one from
			// 100). A merchant still on its way shows OUTLINER_NUM_DAYS.
			const auto trade_value = [](double v) {
				const long long t = (long long)(v * 1000.0), a = std::llabs(t);
				std::wstring whole = (t < 0 ? L"-" : L"") + std::to_wstring(a / 1000) + L".";
				const std::wstring frac = std::to_wstring(a % 1000 + 1000).substr(1);
				return whole + frac.substr(0, t < 100000 ? 2 : 1);
			};
			// A node by its localised name: the label its provinces carry (the trade view's row_name).
			const auto node_label = [&](size_t n) {
				for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
					if(catalog.province_profiles[p].trade_node && catalog.province_profiles[p].trade_node_index == n)
						return std::wstring(catalog.province_labels.at(catalog.province_profiles[p].trade_node));
				return n < catalog.trade_node_names.size() ? catalog.trade_node_names[n] : std::wstring(L"-");
			};
			size_t merchant_row = 0;
			for(auto const& m : me.merchants_placed) {
				const std::wstring node_name = node_label(m.node);
				std::wstring row_text;
				if(m.days_left) row_text = preview_replace(loc("OUTLINER_NUM_DAYS"), L"$NUM$", std::to_wstring(m.days_left));
				else if(!m.steer) {
					double v = 0;
					if(m.node < catalog.trade_node_collected.size()) if(const auto f = catalog.trade_node_collected[m.node].find(country); f != catalog.trade_node_collected[m.node].end()) v = f->second;
					row_text = preview_replace(loc("INCOME_IN_TRADE2"), L"$VAL$", trade_value(v));
				} else {
					double v = 0;
					if(m.node < catalog.trade_node_steered.size()) if(const auto f = catalog.trade_node_steered[m.node].find(country); f != catalog.trade_node_steered[m.node].end()) v = f->second;
					const auto& links = m.node < catalog.trade_outgoing.size() ? catalog.trade_outgoing[m.node] : std::vector<uint16_t>{};
					const std::wstring where = m.direction < links.size() ? node_label(links[m.direction]) : std::wstring(L"?");
					row_text = preview_replace(preview_replace(loc("TRANSFER_IN_TRADE2"), L"$VAL$", trade_value(v)), L"$WHERE$", where);
				}
				row("merchants", merchant_row++, node_name, row_text);
			}
			// Armies: men (regiment strength x 1000, thousands grouped) and name; navies: ships and name.
			size_t army_row = 0, navy_row = 0;
			for(auto const& army : catalog.armies) {
				if(army.owner != country) continue;
				if(army.navy) { row("navies", navy_row++, std::to_wstring(army.units.size()), army.name); continue; }
				double men = 0;
				for(auto const& unit : army.units) men += unit.strength * 1000.0;
				std::wstring digits = std::to_wstring((long long)men), grouped;
				for(size_t k = 0; k < digits.size(); ++k) { if(k && (digits.size() - k) % 3 == 0) grouped += L','; grouped += digits[k]; }
				row("armies", army_row++, grouped, army.name);
			}
			// Estates: ESTATE_OL_ENTRY "£estate_loyalty $LOYALTY$ £estate_influence $INFL$ £estate_territory $TERR$"
			// (FUN_1407170d0) with the estates view's loyalty and influence colours (FUN_14071cab0, FUN_14071c7e0) and the
			// land share (FUN_14071d000); listed by name, as on the 1444 capture.
			{
				auto const& d = catalog.defines;
				const auto whole_percent = [](double v, const wchar_t* colour) {
					const long long t = std::llround(v * 1000.0);
					return std::wstring(colour) + (t < 0 ? L"-" : L"") + std::to_wstring(std::llabs(t) / 1000) + L"%\u00a7!";
				};
				std::vector<size_t> order(me.estates.size());
				for(size_t k = 0; k < order.size(); ++k) order[k] = k;
				std::ranges::sort(order, [&](size_t x, size_t y) { return me.estates[x].first < me.estates[y].first; });
				size_t estate_row = 0;
				for(const auto k : order) {
					const double loyalty = k < me.estate_loyalty.size() ? me.estate_loyalty[k] : 0.0;
					const double influence = std::clamp(k < me.estate_influence.size() ? me.estate_influence[k] : 0.0, 0.0, 100.0);
					const double land = k < me.estate_land.size() ? me.estate_land[k] : 0.0;
					std::wstring row_text = loc("ESTATE_OL_ENTRY");
					row_text = preview_replace(row_text, L"$LOYALTY$", whole_percent(loyalty, loyalty < d.get("NCountry.ESTATE_ANGRY_THRESHOLD", 30.0) ? L"\u00a7R" :
						loyalty < d.get("NCountry.ESTATE_HAPPY_THRESHOLD", 60.0) ? L"\u00a7Y" : L"\u00a7G"));
					row_text = preview_replace(row_text, L"$INFL$", whole_percent(influence, influence < d.get("NCountry.ESTATE_DANGER_THRESHOLD", 100.0) ? L"\u00a7Y" : L"\u00a7R"));
					row_text = preview_replace(row_text, L"$TERR$", whole_percent(land, L"\u00a7Y"));
					row("estates", estate_row++, me.estates[k].first, row_text);
				}
			}
		}
		std::array<std::wstring, 3> power_texts, power_gain_texts;
		for(size_t k = 0; k < 3; ++k) {
			power_texts[k] = nation.military.known ? std::to_wstring(std::lround(nation.military.power[k])) : std::wstring(L"-");
			power_gain_texts[k] = nation.military.known ? L"+" + std::to_wstring(std::lround(preview_monthly_power(catalog.defines, nation, k))) : std::wstring(L"-");
			values.emplace_back(power_keys[k], power_texts[k]);
			values.emplace_back(power_gain_keys[k], power_gain_texts[k]);
		}
		values.emplace_back("nation_manpower_grouped", nation_manpower_grouped);
		values.emplace_back("nation_max_manpower", nation_max_manpower);
		values.emplace_back("nation_sailors", nation_sailors);
		values.emplace_back("nation_max_sailors", nation_max_sailors);
		values.emplace_back("ship_title", ship_title);
		values.emplace_back("recruit_title", recruit_title);
		values.emplace_back("recruit_message", recruit_message);
		values.emplace_back("diplomacy_message", diplomacy_message);
		// send_merchant_window: the open node, whether Collect and Recall are available and why not.
		const auto merchant_collect_refusal = merchant_node ? preview_merchant_command_refusal(catalog, country, merchant_node, false) : preview_merchant_refusal::no_country;
		const std::wstring merchant_title = merchant_node ? trade_node_display(catalog, merchant_node) : std::wstring{};
		const std::wstring merchant_open = merchant_node ? L"yes" : L"";
		const std::wstring merchant_collect_allowed = merchant_collect_refusal == preview_merchant_refusal::none ? L"yes" : L"";
		const std::wstring merchant_collect_reason = merchant_collect_refusal == preview_merchant_refusal::none ? L"Send Merchant to Collect from Trade." :
			std::wstring(preview_merchant_refusal_text(merchant_collect_refusal));
		const std::wstring merchant_recall_allowed = merchant_node && country < catalog.countries.size() &&
			std::ranges::any_of(catalog.countries[country].merchants_placed, [&](auto const& m) { return m.node == merchant_node; }) ? L"yes" : L"";
		values.emplace_back("merchant_open", merchant_open);
		values.emplace_back("merchant_title", merchant_title);
		values.emplace_back("merchant_collect_allowed", merchant_collect_allowed);
		values.emplace_back("merchant_collect_reason", merchant_collect_reason);
		values.emplace_back("merchant_recall_allowed", merchant_recall_allowed);
		values.emplace_back("merchant_message", merchant_message);
		// GFX_checkbox frames: 1 unticked, 2 ticked.
		const std::wstring shadows_frame = shadows_on ? L"2" : L"1";
		values.emplace_back("shadows_frame", shadows_frame);
		// Values the start economy and military already compute (docs/UI_AUDIT_FROM_EXE.md, list A).
		std::vector<std::pair<std::string, std::wstring>> owned_values;
		{
			const auto fixed2 = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(2) << v; return o.str(); };
			const auto fixed1 = [](double v) { std::wostringstream o; o.imbue(std::locale::classic()); o << std::fixed << std::setprecision(1) << v; return o.str(); };
			auto const& m = nation.military;
			const unsigned viewed = unsigned(&nation - catalog.countries.data());
			// Regiments and ships of each kind, and the land and naval totals against the force limits.
			std::array<unsigned, 3> land{};
			std::array<unsigned, 4> ships{};
			unsigned regiments = 0, fleet = 0;
			for(auto const& army : catalog.armies) {
				if(army.owner != viewed) continue;
				for(auto const& unit : army.units) {
					auto const& kind = catalog.unit_types[unit.type].kind;
					if(army.navy) {
						++fleet;
						if(kind == "heavy_ship") ++ships[0]; else if(kind == "light_ship") ++ships[1]; else if(kind == "galley") ++ships[2]; else ++ships[3];
					} else {
						++regiments;
						++land[kind == "cavalry" ? 1 : kind == "artillery" ? 2 : 0];
					}
				}
			}
			// countrymilitaryview's unit rows (FUN_140fb2d90): cost "§Y" + the whole unit cost (FUN_140348330) + "§!",
			// empty for a kind the country has no unit of; power the <kind>_power modifier through FUN_1414bbe90; land fire
			// and shock the unit's value plus the <kind>_fire/_shock modifier, printed by FUN_141703b40 (no trailing zeros);
			// ship fire and shock the type's cannons and hull size as whole numbers; counts "§Y" + the number.
			const auto trimmed = [](double v) {
				wchar_t b[32];
				std::swprintf(b, 32, L"%.3f", v);
				std::wstring t = b;
				while(t.back() == L'0') t.pop_back();
				if(t.back() == L'.') t.pop_back();
				return t == L"-0" ? std::wstring(L"0") : t;
			};
			const auto yellow = [](std::wstring const& t) { return L"§Y" + t + L"§!"; };
			const auto modifier_text = [&](char const* key) {
				const double v = preview_country_modifier(nation, key);
				wchar_t b[32];
				std::swprintf(b, 32, L"%+.0f%%", v * 100.0);
				return (v > 0 ? L"§G" : v < 0 ? L"§R" : L"§Y") + std::wstring(b) + L"§!";
			};
			const auto unit_of = [&](size_t k) -> preview_unit_type const* {
				if(k >= nation.units.size() || nation.units[k].empty()) return nullptr;
				for(auto const& type : catalog.unit_types) if(type.name == nation.units[k]) return &type;
				return nullptr;
			};
			static constexpr std::array<char const*, 3> land_names{"infantry", "cavalry", "artillery"};
			for(size_t k = 0; k < 3; ++k) {
				const std::string n = std::string("military_") + land_names[k];
				const bool has = !nation.units[k].empty();
				owned_values.emplace_back(n + "_cost", m.known && has ? yellow(std::to_wstring(int(preview_unit_cost(nation, land_names[k])))) : L"");
				owned_values.emplace_back(n + "_power", m.known ? modifier_text((std::string(land_names[k]) + "_power").c_str()) : L"-");
				owned_values.emplace_back(n + "_fire", m.known ? trimmed(m.fire[k]) : L"-");
				owned_values.emplace_back(n + "_shock", m.known ? trimmed(m.shock[k]) : L"-");
				owned_values.emplace_back(n + "_count", yellow(std::to_wstring(land[k])));
			}
			static constexpr std::array<char const*, 4> ship_names{"heavy_ship", "light_ship", "galley", "transport"};
			for(size_t k = 0; k < 4; ++k) {
				const std::string n = "military_ship" + std::to_string(k + 1);
				const auto* type = unit_of(3 + k);
				owned_values.emplace_back(n + "_cost", m.known ? yellow(std::to_wstring(int(preview_unit_cost(nation, ship_names[k])))) : L"-");
				owned_values.emplace_back(n + "_power", m.known ? modifier_text((std::string(ship_names[k]) + "_power").c_str()) : L"-");
				owned_values.emplace_back(n + "_fire", type ? std::to_wstring(int(type->base_cannons)) : L"-");
				owned_values.emplace_back(n + "_shock", type ? std::to_wstring(int(type->hull_size)) : L"-");
				owned_values.emplace_back(n + "_count", yellow(std::to_wstring(ships[k])));
			}
			// ARMY_LEADER_LABEL / NAVY_LEADER_LABEL (FUN_140fb2010): leaders of each side against the leader pool
			// (FUN_1403841b0: free_leader_pool + free_land_leader_pool; FUN_140384450 the navy's), whole numbers.
			// The counts and pools are the leader upkeep's (preview_leader_count / preview_leader_pool): living leaders.
			const unsigned land_leaders = unsigned(preview_leader_count(catalog, viewed, false)), navy_leaders = unsigned(preview_leader_count(catalog, viewed, true));
			const auto leader_label = [&](char const* key, unsigned current, bool navy) {
				const auto found = catalog.event_texts.find(key);
				std::wstring text = found != catalog.event_texts.end() ? found->second : std::wstring{};
				const auto put = [&](std::wstring_view mark, std::wstring const& value) {
					for(size_t at; (at = text.find(mark)) != std::wstring::npos;) text.replace(at, mark.size(), value);
				};
				put(L"$CURR$", std::to_wstring(current));
				put(L"$FREE$", std::to_wstring(preview_leader_pool(catalog, viewed, navy)));
				put(L"$MISSION$", L""); // the leaders on missions: none at the start
				return text;
			};
			owned_values.emplace_back("military_army_label", leader_label("ARMY_LEADER_LABEL", land_leaders, false));
			owned_values.emplace_back("military_navy_label", leader_label("NAVY_LEADER_LABEL", navy_leaders, true));
			const auto& e = nation.economy;
			// The stats column (FUN_140fafb40). Traditions "§G" + one decimal; morale two decimals, green (red below 0);
			// discipline one decimal "%", red below 100%, yellow at it, green above; tactics one decimal, green above the
			// exe's 0.5 (DAT_141d99d94), else yellow; combat width, naval engagement and the cavalry ratio yellow whole
			// numbers; defensiveness and siege ability through FUN_1414bbe90; ship durability one decimal "%".
			const auto signed_colour = [](double v) { return std::wstring(v < 0 ? L"§R" : L"§G"); };
			const auto decimals = [](double v, int places) { wchar_t b[32]; std::swprintf(b, 32, L"%.*f", places, v); return std::wstring(b); };
			const auto percent_modifier = [&](char const* key) {
				// EU4 holds the value in fixed thousandths, so 0.0065 shows as +0.6%.
				const double raw = preview_country_modifier(nation, key);
				const double v = std::trunc(raw * 1000.0 + (raw < 0 ? -1e-6 : 1e-6)) / 1000.0;
				wchar_t b[32];
				std::swprintf(b, 32, L"%+.1f%%", v * 100.0);
				return (v > 0 ? L"§G" : v < 0 ? L"§R" : L"§Y") + std::wstring(b) + L"§!";
			};
			if(m.known) {
				owned_values.emplace_back("military_army_tradition_value", L"§G" + decimals(std::floor(m.army_tradition * 10.0 + 1e-9) / 10.0, 1) + L"§!");
				owned_values.emplace_back("military_navy_tradition_value", L"§G" + decimals(std::floor(nation.navy_tradition * 10.0 + 1e-9) / 10.0, 1) + L"§!");
				owned_values.emplace_back("military_land_morale_value", signed_colour(m.land_morale) + decimals(m.land_morale, 2) + L"§!");
				owned_values.emplace_back("military_naval_morale_value", signed_colour(m.naval_morale) + decimals(m.naval_morale, 2) + L"§!");
				const int discipline = int(std::lround(m.discipline * 1000.0));
				owned_values.emplace_back("military_discipline_value", (discipline < 1000 ? L"§R" : discipline == 1000 ? L"§Y" : L"§G") +
					decimals(m.discipline * 100.0, 1) + L"%§!");
				owned_values.emplace_back("military_military_tactics_value", (m.military_tactics > 0.5 ? L"§G" : L"§Y") +
					decimals(m.military_tactics, 1) + L"§!");
				owned_values.emplace_back("military_combat_width_value", L"§Y" + std::to_wstring(int(m.combat_width)) + L"§!");
				// naval_engagement_value (FUN_14032be50): (1 + global_naval_engagement_modifier) x (the tech's whole naval
				// engagement + NMilitary.NAVAL_BASE_ENGAGEMENT_WIDTH + global_naval_engagement).
				double tech_engagement = 0;
				for(unsigned level = 0; level <= nation.tech[1] && level < catalog.technologies[1].size(); ++level)
					for(auto const& [key, value] : catalog.technologies[1][level].modifiers) if(key == "naval_engagement_width") tech_engagement += value;
				const double engagement = (1.0 + preview_country_modifier(nation, "global_naval_engagement_modifier")) *
					(std::floor(tech_engagement) + catalog.defines.get("NMilitary.NAVAL_BASE_ENGAGEMENT_WIDTH", 5.0) +
					 preview_country_modifier(nation, "global_naval_engagement"));
				owned_values.emplace_back("military_naval_engagement_value", L"§Y" + std::to_wstring(int(engagement)) + L"§!");
				owned_values.emplace_back("military_cavalry_ratio_label", L"§Y" +
					std::to_wstring(int(std::lround(preview_country_modifier(nation, "cav_to_inf_ratio") * 100.0))) + L"§!");
				owned_values.emplace_back("military_defensiveness_value", percent_modifier("defensiveness"));
				owned_values.emplace_back("military_siegeability_value", percent_modifier("siege_ability"));
				const double durability = preview_country_modifier(nation, "ship_durability");
				owned_values.emplace_back("military_ship_durability_value", signed_colour(durability) + decimals(durability * 100.0, 1) + L"%§!");
				// land_support_limit_value / naval_support_limit_value: "regiments/limit" in whole numbers, red over the
				// limit, yellow at it, green under.
				const auto support = [&](unsigned used, double limit_value) {
					const int limit = int(std::floor(limit_value));
					const int count = int(used);
					return (limit < count ? L"§R" : limit == count ? L"§Y" : L"§G") + std::to_wstring(count) + L"/" + std::to_wstring(limit) + L"§!";
				};
				owned_values.emplace_back("military_land_support_value", support(regiments, nation.economy.land_force_limit));
				// mothball_all is enabled while some fort is active (mothballed < forts, FUN_14011ed70), activate_all while
				// one is mothballed: every fort starts active. automatic_full_maintenance_checkbox: frame 2 when the
				// country's flag (+0x2871) is set, as the 1444 start has it; slacken_button frame 1 (not slackened).
				{
					// mothball_all / activate_all tooltips (FUN_140fb4d30): MOTHBALL_ALL or ACTIVATE_ALL, and while disabled
					// NO_FORTS, ALL_MOTHBALLED or ALL_ACTIVATED.
					const auto [forts, mothballed] = preview_fort_counts(catalog, viewed);
					const auto fort_text = [&](char const* key) { const auto f = catalog.event_texts.find(key); return f != catalog.event_texts.end() ? f->second : std::wstring{}; };
					owned_values.emplace_back("mil_forts_can_mothball", mothballed < forts ? L"yes" : L"");
					owned_values.emplace_back("mil_forts_can_activate", mothballed > 0 ? L"yes" : L"");
					owned_values.emplace_back("mil_mothball_all_tooltip", fort_text("MOTHBALL_ALL") + (mothballed < forts ? L"" : L"\n" + fort_text(forts ? "ALL_MOTHBALLED" : "NO_FORTS")));
					owned_values.emplace_back("mil_activate_all_tooltip", fort_text("ACTIVATE_ALL") + (mothballed > 0 ? L"" : L"\n" + fort_text(forts ? "ALL_ACTIVATED" : "NO_FORTS")));
				}
				owned_values.emplace_back("mil_auto_maintenance_frame", L"2");
				owned_values.emplace_back("mil_slacken_frame", L"1");
				// Subjects income panel (FUN_140f50d20): the efficiencies are the vassal_income and global_tariffs modifiers in
				// one decimal (0 as "0%"); the incomes two decimals and the ducat glyph. Vassal income sums the subjects'
				// payments; colonial tariffs are not simulated, so colony income counts 0.
				{
					const auto efficiency = [&](char const* key) {
						const double v = std::trunc(preview_country_modifier(nation, key) * 1000.0 + 1e-6) / 10.0;
						if(v == 0) return std::wstring(L"0%");
						wchar_t b[32];
						std::swprintf(b, 32, L"%.1f%%", v);
						return std::wstring(b);
					};
					double vassal = 0;
					for(auto const& [index, type] : nation.subjects) vassal += preview_subject_payment(catalog, index);
					owned_values.emplace_back("subjects_vassal_efficiency", efficiency("vassal_income"));
					owned_values.emplace_back("subjects_colony_efficiency", efficiency("global_tariffs"));
					owned_values.emplace_back("subjects_vassal_income", preview_two_decimals(vassal) + L"\u00a4");
					owned_values.emplace_back("subjects_colony_income", preview_two_decimals(0) + L"\u00a4");
					owned_values.emplace_back("subjects_total_income", preview_two_decimals(vassal) + L"\u00a4");
				}
				// Estates view header (countryestatesview): the land shares, the crown land level and the interactions.
				if(!nation.estate_keys.empty()) {
					// DEV_SHARE_VAL "$VAL|&0Y$" per estate (FUN_140f286e0) and for the crown, 100 less the estates (FUN_140f25390):
					// whole percent toward zero (the 1444 capture's France shows 12.5 / 53.75 / 3.75 / 30 as 12 / 53 / 3 / 30).
					const auto share_text = [](double v) {
						const long long t = std::llround(v * 1000.0);
						return std::wstring(L"\u00a7Y") + (t < 0 ? L"-" : L"") + std::to_wstring(std::llabs(t) / 1000) + L"%\u00a7!";
					};
					double estates_land = 0;
					for(size_t est = 0; est < nation.estate_keys.size(); ++est) estates_land += est < nation.estate_land.size() ? nation.estate_land[est] : 0.0;
					const double crown = 100.0 - estates_land;
					size_t slot = 0;
					static constexpr std::array<std::string_view, 6> frame_keys{"est_share_1_frame", "est_share_2_frame", "est_share_3_frame", "est_share_4_frame", "est_share_5_frame", "est_share_6_frame"};
					static constexpr std::array<std::string_view, 6> crown_keys{"est_share_1_crown", "est_share_2_crown", "est_share_3_crown", "est_share_4_crown", "est_share_5_crown", "est_share_6_crown"};
					static constexpr std::array<std::string_view, 6> text_keys{"est_share_1_text", "est_share_2_text", "est_share_3_text", "est_share_4_text", "est_share_5_text", "est_share_6_text"};
					// The pie: counter-clockwise from 3 o'clock in estate order, the crown last (white); reversed for Mercator's
					// clockwise pie, which then starts a quarter turn in.
					std::wstring pie = L"@0.25;" + std::to_wstring(std::max(0.0, crown)) + L":255,255,255";
					for(size_t est = nation.estate_keys.size(); est-- > 0;) {
						const auto colour = catalog.estate_colors.contains(nation.estate_keys[est]) ? catalog.estate_colors.at(nation.estate_keys[est]) : std::array<int, 3>{};
						pie += L";" + std::to_wstring(est < nation.estate_land.size() ? nation.estate_land[est] : 0.0) + L":" + std::to_wstring(colour[0]) + L"," +
							std::to_wstring(colour[1]) + L"," + std::to_wstring(colour[2]);
					}
					owned_values.emplace_back("est_land_pie", pie);
					for(size_t est = 0; est < nation.estate_keys.size() && slot + 1 < frame_keys.size(); ++est, ++slot) {
						owned_values.emplace_back(std::string(frame_keys[slot]), std::to_wstring(est < nation.estates.size() ? nation.estates[est].second : 0));
						owned_values.emplace_back(std::string(text_keys[slot]), share_text(est < nation.estate_land.size() ? nation.estate_land[est] : 0.0));
					}
					owned_values.emplace_back(std::string(crown_keys[slot]), L"yes");
					owned_values.emplace_back(std::string(text_keys[slot]), share_text(crown));
					// crown_land_modifier_icon/desc 1-4 (FUN_140f28e00): the bonus whose [range_from, range_to[ holds the crown land,
					// else CROWN_LAND_NO_EFFECT in the first description.
					static constexpr std::array<std::string_view, 4> crown_icon_keys{"est_crown_mod_1_icon", "est_crown_mod_2_icon", "est_crown_mod_3_icon", "est_crown_mod_4_icon"};
					static constexpr std::array<std::string_view, 4> crown_text_keys{"est_crown_mod_1_text", "est_crown_mod_2_text", "est_crown_mod_3_text", "est_crown_mod_4_text"};
					preview_catalog::crown_land_bonus const* level = nullptr;
					for(auto const& bonus : catalog.crown_land_bonuses) if(crown >= bonus.from && crown < bonus.to) { level = &bonus; break; }
					if(!level) {
						const auto loc = catalog.event_texts.find("CROWN_LAND_NO_EFFECT");
						owned_values.emplace_back(std::string(crown_text_keys[0]), loc != catalog.event_texts.end() && !loc->second.empty() ? loc->second : std::wstring(L"CROWN_LAND_NO_EFFECT"));
					} else {
						const auto lines = preview_estate_modifier_lines(catalog, nation, level->modifiers, 1.0);
						for(size_t i = 0; i < lines.size() && i < crown_icon_keys.size(); ++i) {
							owned_values.emplace_back(std::string(crown_icon_keys[i]), lines[i].first);
							owned_values.emplace_back(std::string(crown_text_keys[i]), lines[i].second);
						}
					}
					// crown_land_interactions: GFX_<key> per interaction (FUN_140f26c50).
					static constexpr std::array<std::string_view, 3> interaction_keys{"est_interaction_1", "est_interaction_2", "est_interaction_3"};
					static constexpr std::array<std::string_view, 3> interaction_names{"est_interaction_1_name", "est_interaction_2_name", "est_interaction_3_name"};
					for(size_t i = 0; i < catalog.crown_land_interactions.size() && i < interaction_keys.size(); ++i) {
						auto const& key = catalog.crown_land_interactions[i].key;
						owned_values.emplace_back(std::string(interaction_keys[i]), simple_fs::utf8_to_native("GFX_" + key));
						const auto loc = catalog.event_texts.find(key);
						owned_values.emplace_back(std::string(interaction_names[i]), loc != catalog.event_texts.end() && !loc->second.empty() ? loc->second : simple_fs::utf8_to_native(key));
					}
					// agenda_icon: the estate of the active agenda.
					if(nation.active_agenda >= 0 && size_t(nation.active_agenda) < catalog.estate_agendas.size())
						for(size_t est = 0; est < nation.estate_keys.size(); ++est)
							if(nation.estate_keys[est] == catalog.estate_agendas[size_t(nation.active_agenda)].estate && est < nation.estates.size())
								owned_values.emplace_back("est_agenda_frame", std::to_wstring(nation.estates[est].second));
				}
				// Leader rows: the start leaders are men without an army, so gender frame 2, "---", dismiss enabled.
				owned_values.emplace_back("mil_leader_gender_frame", L"2");
				owned_values.emplace_back("mil_leader_can_dismiss", L"yes");
				// Recruit buttons (FUN_140fafb40): general and conquistador need the military power (+0x268), admiral and
				// explorer the diplomatic (+0x264), to cover FUN_140951980's cost: NCountry.PS_BUY_<kind> x (1 + leader_cost +
				// general_cost / admiral_cost). The admiral also needs a naval force limit of at least 1; explorer and
				// conquistador need may_explore and not can_not_build_colonies. The ruler and heir buttons follow
				// FUN_140307600 / FUN_140307810: a man (female leaders need a flag), not already a leader.
				{
					// The general: preview_can_recruit_general (FUN_140951980 type 3, finished with all_power_cost), for the
					// player's own country; the tooltip is RECRUIT_GENERAL_IRO with the cost, then RECRUIT_GENERAL_DRO.
					owned_values.emplace_back("mil_can_recruit_general", viewed == campaign_country && preview_can_recruit_general(catalog, nation) ? L"yes" : L"");
					{
						const auto loc = [&](std::string key) {
							const auto found = catalog.event_texts.find(key);
							return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(key);
						};
						std::wstring tip = loc("RECRUIT_GENERAL_IRO");
						if(const auto at = tip.find(L"$COST$"); at != tip.npos) tip.replace(at, 6, std::to_wstring((long long)preview_recruit_general_cost(catalog, nation)));
						owned_values.emplace_back("mil_recruit_general_tooltip", tip + L"\n" + loc("RECRUIT_GENERAL_DRO"));
					}
					// Admiral, conquistador, explorer (preview_recruit_leader): RECRUIT_<KIND>_IRO with the cost, then _DRO.
					for(const auto [kind, key] : {std::pair{preview_leader_kind::admiral, "ADMIRAL"}, std::pair{preview_leader_kind::conquistador, "CONQUISTADOR"},
							std::pair{preview_leader_kind::explorer, "EXPLORER"}}) {
						const auto loc = [&](std::string k) {
							const auto found = catalog.event_texts.find(k);
							return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(k);
						};
						std::string lower = key;
						for(auto& ch : lower) ch = char(std::tolower((unsigned char)ch));
						owned_values.emplace_back("mil_can_recruit_" + lower, viewed == campaign_country && preview_can_recruit_leader(catalog, nation, kind) ? L"yes" : L"");
						std::wstring tip = loc(std::string("RECRUIT_") + key + "_IRO");
						if(const auto at = tip.find(L"$COST$"); at != tip.npos) tip.replace(at, 6, std::to_wstring((long long)preview_recruit_leader_cost(catalog, nation, kind)));
						owned_values.emplace_back("mil_recruit_" + lower + "_tooltip", tip + L"\n" + loc(std::string("RECRUIT_") + key + "_DRO"));
					}
					// The ruler / heir as general (preview_convert_monarch_to_general), with FUN_140b7caf0's tooltip: the
					// title and description, NO_MIL_COST_MAINT and the tradition the pips roll with; or the refusal.
					const auto loc = [&](std::string_view k) {
						const auto found = catalog.event_texts.find(std::string(k));
						return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(std::string(k));
					};
					for(const bool heir : {false, true}) {
						const auto refusal = preview_monarch_general_refusal(catalog, unsigned(viewed), heir);
						std::wstring tip;
						if(refusal.empty()) {
							tip = loc(heir ? "CONVHEIR_IRO" : "CONVERT_RULER_IRO");
							if(!tip.empty() && tip.back() != L'\n') tip += L"\n";
							tip += loc(heir ? "CONVERT_HEIR_DRO" : "CONVERT_RULER_DRO") + L"\n";
							std::wstring maint = loc("NO_MIL_COST_MAINT");
							if(const auto at = maint.find(L"$TYPE$"); at != maint.npos) maint.erase(at, 6);
							std::wstring effect = loc(heir ? "CONVERT_HEIR_TO_GENERAL_EFFECT" : "CONVERT_RULER_TO_GENERAL_EFFECT");
							wchar_t power[32];
							std::swprintf(power, 32, L"%.1f", double(preview_monarch_general_power(nation, heir)) / 1000.0);
							if(const auto at = effect.find(L"$POWER$"); at != effect.npos) effect.replace(at, 7, power);
							tip += maint + effect;
						} else {
							tip = loc(refusal);
							std::string more(refusal);
							if(more.ends_with("_IRO")) more.replace(more.size() - 4, 4, "_DRO"); else more += "_DESC";
							if(const auto extra = loc(more); !extra.empty() && extra != simple_fs::utf8_to_native(more)) tip += L"\n" + extra;
						}
						owned_values.emplace_back(heir ? "mil_can_heir_general" : "mil_can_ruler_general", viewed == campaign_country && refusal.empty() ? L"yes" : L"");
						owned_values.emplace_back(heir ? "mil_heir_general_tooltip" : "mil_ruler_general_tooltip", tip);
					}
				}
				owned_values.emplace_back("military_naval_support_value", support(fleet, nation.economy.naval_force_limit));
			}
			// The economy view's amounts (FUN_1414bd200 with two decimals): thousandths truncated to hundredths; zero
			// "\u00a7Y0.00\u00a7!"; otherwise \u00a7G or \u00a7R by sign, an income green when positive (flag set) and an expense red.
			const auto money = [](double v, bool income) {
				const long long thousandths = std::llround(v * 1000.0);
				if(thousandths == 0) return std::wstring(L"\u00a7Y0.00\u00a7!");
				const long long hundredths = (thousandths < 0 ? -thousandths : thousandths) / 10;
				wchar_t amount[48];
				std::swprintf(amount, 48, L"%s%s%lld.%02lld\u00a7!", (thousandths > 0) == income ? L"\u00a7G" : L"\u00a7R",
					thousandths < 0 ? L"-" : L"", hundredths / 100, hundredths % 100);
				return std::wstring(amount);
			};
			const auto expense = [&](double v) { return money(v, false); };
			owned_values.emplace_back("economy_expenses_listbox_8_value", e.known ? expense(preview_land_upkeep(catalog, viewed)) : L"-");
			owned_values.emplace_back("economy_expenses_listbox_2_value", e.known ? expense(preview_monthly_interest(catalog.countries[viewed])) : L"-");
			// TAKE_LOAN_SUM ("$SUM|Y$\u00a4"): the whole ducats in yellow (EU4 shows 128 for 128.52); the icon is its own widget.
			owned_values.emplace_back("economy_take_loan_sum", L"\u00a7Y" + std::to_wstring((long long)preview_loan_size(catalog, viewed)) + L"\u00a7!");
			// inflation_info ("0.00%") and war_exhaustion ("0.0/20", of MAX_WAR_EXHAUSTION) as EU4 writes them.
			// The inflation arrow's frame: the yearly change is not modelled (no gold or inflation_reduction yet), so stable.
			owned_values.emplace_back("economy_inflation_trend", L"3");
			owned_values.emplace_back("economy_has_loans", catalog.countries[viewed].military.loans.empty() ? L"" : L"yes");
			// War taxes (preview_set_war_taxes): GFX_raise_war_tax frame 2 while raised; the tooltip after FUN_140ec1aa0's
			// raise_wartaxes case: DOMESTIC_WAR_TAXES, WAR_TAXES_TOOLTIP_START with the war_taxes static's effects, then
			// WAR_TAXES_TOOLTIP_COST with the cost (FUN_14033ce70) and its base (NCountry.PS_RAISE_WAR_TAXES).
			{
				auto const& taxer = catalog.countries[viewed];
				const auto loc = [&](std::string_view k) {
					const auto found = catalog.event_texts.find(std::string(k));
					return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(std::string(k));
				};
				owned_values.emplace_back("economy_war_taxes_frame", taxer.war_taxes ? L"2" : L"1");
				owned_values.emplace_back("economy_can_war_taxes", viewed == campaign_country ? L"yes" : L"");
				std::wstring tip = loc("DOMESTIC_WAR_TAXES") + L"\n" + loc("WAR_TAXES_TOOLTIP_START");
				if(const auto def = catalog.named_modifiers.find("war_taxes"); def != catalog.named_modifiers.end())
					for(auto const& line : preview_estate_modifier_lines(catalog, taxer, def->second, 1.0)) tip += line.second + L"\n";
				std::wstring cost = loc("WAR_TAXES_TOOLTIP_COST");
				const auto put = [&](std::wstring_view key, std::wstring const& value) {
					for(const auto pattern : {std::wstring(L"$") + std::wstring(key) + L"|Y$", std::wstring(L"$") + std::wstring(key) + L"$"})
						if(const auto at = cost.find(pattern); at != cost.npos) { cost.replace(at, pattern.size(), value); return; }
				};
				put(L"COST", std::to_wstring(preview_war_taxes_cost(catalog, taxer)));
				put(L"VAL", std::to_wstring((long long)catalog.defines.get("NCountry.PS_RAISE_WAR_TAXES", 2.0)));
				put(L"MODIFIERS", L"");
				tip += cost;
				owned_values.emplace_back("economy_war_taxes_tooltip", tip);
				// Debase currency (preview_debase_currency), the tooltip after FUN_140ec1aa0's debase_currency case:
				// DOMESTIC_DEBASE_CURRENCY; refused: CAN_DEBASE_EARLIEST (the date the next charge is stored) or
				// NO_MORE_DEBASING; else DEBASE_CURRENCY (one charge's AMOUNT, CORRUPTION, the stored charges as FACTOR,
				// MAX_CORRUPTION) and DEBASE_CURRENCY_MORE (the most at once); then DEBASE_CURRENCY_EXPLAIN.
				const auto fill = [](std::wstring text, std::wstring_view key, std::wstring const& value) {
					for(const auto pattern : {std::wstring(L"$") + std::wstring(key) + L"|Y$", std::wstring(L"$") + std::wstring(key) + L"$"})
						for(size_t at; (at = text.find(pattern)) != text.npos;) text.replace(at, pattern.size(), value);
					return text;
				};
				const auto whole = [](double v) { return std::to_wstring((long long)std::llround(v)); };
				const int per = std::max(1, catalog.defines.get_int("NEconomy.DEBASE_MONTHS_PER_CHARGE", 12));
				const int stored = catalog.defines.get_int("NEconomy.DEBASE_MAX_STORED_MONTHS", 60);
				const std::wstring max_corruption = whole(catalog.defines.get("NEconomy.DEBASE_MAX_CORRUPTION", 90.0));
				std::wstring debase = loc("DOMESTIC_DEBASE_CURRENCY") + L"\n";
				const bool can_debase = preview_can_debase(catalog, taxer);
				if(!can_debase && preview_debase_charges(catalog, taxer) < 1) {
					// Today plus the months until a whole charge is stored, as "11 November 1469".
					const int now = catalog.start_days + int(catalog.today);
					static constexpr std::array<int, 13> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
					static constexpr std::array<char const*, 12> months{"January", "February", "March", "April", "May", "June",
						"July", "August", "September", "October", "November", "December"};
					int year = now / 365, day_of_year = now % 365, month = 0;
					while(month < 11 && day_of_year >= before[size_t(month) + 1]) ++month;
					const int day = day_of_year - before[size_t(month)] + 1;
					const int total = month + (taxer.debase_months - stored + per);
					year += total / 12;
					month = total % 12;
					debase += fill(fill(loc("CAN_DEBASE_EARLIEST"), L"DATE", std::to_wstring(day) + L" " + loc(months[size_t(month)]) + L" " + std::to_wstring(year)),
						L"MAX_CORRUPTION", max_corruption);
				} else if(!can_debase) {
					debase += fill(loc("NO_MORE_DEBASING"), L"MAX_CORRUPTION", max_corruption);
				} else {
					debase += fill(fill(fill(fill(loc("DEBASE_CURRENCY"), L"AMOUNT", whole(preview_debase_amount(catalog, unsigned(viewed)))),
						L"CORRUPTION", whole(catalog.defines.get("NEconomy.DEBASE_ADDED_CORRUPTION", 2.0))), L"FACTOR", std::to_wstring(preview_debase_charges(catalog, taxer))),
						L"MAX_CORRUPTION", max_corruption);
					debase += L"\n" + fill(loc("DEBASE_CURRENCY_MORE"), L"FACTOR", std::to_wstring(preview_debase_most(catalog, taxer)));
				}
				debase += L"\n" + fill(fill(loc("DEBASE_CURRENCY_EXPLAIN"), L"MONTHS", std::to_wstring(per)), L"MAX_USES", std::to_wstring(stored / per));
				owned_values.emplace_back("economy_debase_tooltip", debase);
				owned_values.emplace_back("economy_can_debase", viewed == campaign_country && can_debase ? L"yes" : L"");
				// Declare bankruptcy (preview_go_bankrupt): DOMESTIC_GO_BANKRUPT and FUN_14033b600's text.
				const auto bankruptcy = preview_bankruptcy_check(catalog, unsigned(viewed));
				owned_values.emplace_back("economy_bankrupt_tooltip", loc("DOMESTIC_GO_BANKRUPT") + L"\n" + loc(bankruptcy));
				owned_values.emplace_back("economy_can_bankrupt", viewed == campaign_country && bankruptcy == "VOLUNTEER_BANKRUPT" ? L"yes" : L"");
			}
			owned_values.emplace_back("economy_inflation_info", e.known ? fixed2(catalog.countries[viewed].military.inflation) + L"%" : L"-");
			{
				std::wostringstream exhaustion;
				exhaustion.imbue(std::locale::classic());
				exhaustion << std::fixed << std::setprecision(1) << catalog.countries[viewed].war_exhaustion << L'/'
					<< catalog.defines.get_int("NCountry.MAX_WAR_EXHAUSTION", 20);
				owned_values.emplace_back("economy_war_exhaustion", e.known ? exhaustion.str() : L"-");
			}
			owned_values.emplace_back("economy_expenses_listbox_9_value", e.known ? expense(preview_naval_upkeep(catalog, viewed)) : L"-");
			owned_values.emplace_back("economy_expenses_listbox_4_value", e.known ? expense(preview_fort_upkeep(catalog, viewed)) : L"-");
			owned_values.emplace_back("economy_expenses_listbox_1_value", e.known ? expense(preview_state_upkeep(catalog, viewed, 5632.f)) : L"-");
			{
				// Root out corruption (preview_corruption_month): the slider, the share in use and its monthly cost.
				auto const& rc = catalog.countries[viewed];
				owned_values.emplace_back("economy_expenses_listbox_7_value", expense(preview_root_out_cost(catalog, viewed)));
				// The ledger's other rows, totals and balance (preview_monthly_ledger).
				const auto ledger = preview_monthly_ledger(catalog, viewed);
				owned_values.emplace_back("economy_expenses_listbox_0_value", e.known ? expense(ledger.advisors) : L"-");
				owned_values.emplace_back("economy_expenses_listbox_6_value", e.known ? expense(ledger.missionaries) : L"-");
				owned_values.emplace_back("economy_incomes_total", e.known ? money(ledger.income(), true) : L"-");
				owned_values.emplace_back("economy_incomes_listbox_0_value", e.known ? money(ledger.tax, true) : L"-");
				owned_values.emplace_back("economy_incomes_listbox_1_value", e.known ? money(ledger.production, true) : L"-");
				owned_values.emplace_back("economy_incomes_listbox_2_value", e.known ? money(ledger.trade, true) : L"-");
				owned_values.emplace_back("economy_incomes_listbox_3_value", e.known ? money(ledger.gold, true) : L"-");
				// The grey column (value2, FUN_140eb7cb0): "(x.x%)" of the modifier behind each income: global_tax_modifier
				// (modifier 0x1a) for taxation, production efficiency (FUN_1403335f0), trade efficiency (FUN_1403332e0) and
				// global_tariffs for tariffs.
				const auto efficiency = [&](double v) {
					wchar_t text_of[32];
					std::swprintf(text_of, 32, L"(%.1f%%)", v * 100.0);
					return std::wstring(text_of);
				};
				const double parts[4] = {preview_country_modifier(rc, "global_tax_modifier"), preview_country_modifier(rc, "production_efficiency"),
					preview_trade_efficiency(rc), preview_country_modifier(rc, "global_tariffs")};
				for(int k = 0; k < 4; ++k)
					owned_values.emplace_back("economy_incomes_listbox_" + std::to_string(k == 3 ? 4 : k) + "_share", e.known ? efficiency(parts[k]) : L"-");
				owned_values.emplace_back("economy_expenses_total", e.known ? expense(ledger.expenses()) : L"-");
				{
					// countrytradeview's numbers (FUN_1410215a0). Modifiers go through FUN_1414bbe90 (one decimal, signed, green
					// above 0, yellow at 0, red below), mercantilism through FUN_1414be1a0 (no sign) and the inland bonus through
					// FUN_1414bca50 (whole, signed).
					const auto tinted = [](long long tenths, std::wstring const& body) {
						return std::wstring(tenths > 0 ? L"\u00a7G" : tenths < 0 ? L"\u00a7R" : L"\u00a7Y") + body + L"\u00a7!";
					};
					const auto signed_percent = [&](double v) {
						const long long tenths = std::llround(v * 1000.0);
						wchar_t body[32];
						std::swprintf(body, 32, L"%s%lld.%lld%%", tenths < 0 ? L"-" : L"+", std::llabs(tenths) / 10, std::llabs(tenths) % 10);
						return tinted(tenths, body);
					};
					const auto modifier = [&](char const* key) { return preview_country_modifier(rc, key); };
					owned_values.emplace_back("tv_trade_efficiency", e.known ? signed_percent(preview_trade_efficiency(rc)) : L"-");
					owned_values.emplace_back("tv_trade_steering", e.known ? signed_percent(modifier("trade_steering")) : L"-");
					owned_values.emplace_back("tv_global_trade_power", e.known ? signed_percent(modifier("global_trade_power")) : L"-");
					owned_values.emplace_back("tv_privateer_efficiency", e.known ? signed_percent(modifier("privateer_efficiency")) : L"-");
					owned_values.emplace_back("tv_trade_goods_size", e.known ? signed_percent(modifier("global_trade_goods_size_modifier")) : L"-");
					owned_values.emplace_back("tv_embargo_efficiency", e.known ? signed_percent(modifier("embargo_efficiency")) : L"-");
					{
						const long long tenths = std::llround(rc.mercantilism * 10.0);
						wchar_t body[32];
						std::swprintf(body, 32, L"%lld.%lld%%", tenths / 10, std::llabs(tenths) % 10);
						owned_values.emplace_back("tv_mercantilism", e.known ? tinted(tenths, body) : L"-");
						// promote_mercantilism (FUN_1403f47a0): the player's own country only; PROMOTE_MERC_IRO with the
						// increase and the cost, or the refusal.
						const bool own = viewed == campaign_country && campaign_country;
						const char* refusal = preview_promote_mercantilism_refusal(catalog, rc);
						const auto merc_text = [&](char const* key) { const auto f = catalog.event_texts.find(key); return f != catalog.event_texts.end() ? f->second : std::wstring{}; };
						const auto replace_all = [](std::wstring text, std::wstring const& token, std::wstring const& value) {
							for(size_t at = text.find(token); at != std::wstring::npos; at = text.find(token, at + value.size())) text.replace(at, token.size(), value);
							return text;
						};
						const std::wstring cost = std::to_wstring(int(preview_promote_mercantilism_cost(catalog, rc)));
						std::wstring tip = merc_text("PROMOTE_MERCANTILISM");
						const double step = catalog.defines.get("NCountry.PROMOTE_MERCANTILISM_INCREASE", 1.0);
						std::wstring line = !*refusal ? merc_text("PROMOTE_MERC_IRO") : merc_text(refusal);
						line = replace_all(replace_all(line, L"$VAL$", !*refusal ? std::to_wstring(int(step)) : std::to_wstring(int(rc.military.power[1]))), L"$COST$", cost);
						if(!line.empty()) tip += L"\n" + line;
						owned_values.emplace_back("tv_can_promote_mercantilism", own && !*refusal ? L"yes" : L"");
						owned_values.emplace_back("tv_promote_mercantilism_tooltip", tip);
					}
					{
						// Inland bonus: the caravan power preview_compute_trade gives in an inland node (development / 3,
						// 2 to 50, x (1 + caravan_power)).
						double owned_development = 0;
						for(size_t pr = 1; pr < catalog.owners.size() && pr < catalog.province_profiles.size(); ++pr)
							if(catalog.owners[pr] == viewed) {
								auto const& d = catalog.province_profiles[pr].development;
								owned_development += d[0] + d[1] + d[2];
							}
						const long long caravan = std::llround(std::clamp(owned_development / 3.0, 2.0, 50.0) * (1.0 + modifier("caravan_power")));
						owned_values.emplace_back("tv_inland_bonus", e.known ? tinted(caravan, (caravan < 0 ? L"" : L"+") + std::to_wstring(caravan)) : L"-");
					}
					// trade_income_from_trade_value: two decimals then the coin (its own widget); the pie (GFX_trade_power_chart_small)
					// has "OTHER" (100 - p, black, _DAT_141dc23f0) then "TRADE" (p, green, _DAT_141dc2480), p = trade x 100 / income.
					// EU4's day-zero capture shows the slices starting at 6 o'clock.
					wchar_t income_text[32];
					std::swprintf(income_text, 32, L"%.2f", ledger.trade);
					owned_values.emplace_back("tv_trade_income", e.known ? std::wstring(income_text) : L"-");
					const long long share = ledger.income() > 0 ? std::llround(100.0 * ledger.trade / ledger.income()) : 0;
					owned_values.emplace_back("tv_trade_pie", e.known ? L"@0.5;" + std::to_wstring(100 - share) + L":0,0,0;" + std::to_wstring(share) + L":0,255,0" : L"");
				}
				{
					// The balance as EU4 shows it at the start: signed, green when positive, red when negative.
					const double balance = ledger.income() - ledger.expenses();
					const auto signed_text = money(balance, true);
					owned_values.emplace_back("economy_balance", !e.known ? std::wstring(L"-") : balance > 0 ? signed_text.substr(0, 2) + L"+" + signed_text.substr(2) : signed_text);
				}
				owned_values.emplace_back("economy_root_out_fill", std::to_wstring(rc.root_out_slider));
				// Army and navy maintenance sliders.
				owned_values.emplace_back("economy_army_fill", std::to_wstring(rc.land_maintenance));
				owned_values.emplace_back("economy_navy_fill", std::to_wstring(rc.naval_maintenance));
				owned_values.emplace_back("economy_army_tip", L"Army maintenance: the slider is at " + std::to_wstring(std::lround(rc.land_maintenance * 100.0)) +
					L"%. Upkeep is x (50% + half the slider) and maximum land morale x the slider (" + fixed2(preview_max_morale(rc, false)) + L" of " + fixed2(rc.military.land_morale) + L").");
				owned_values.emplace_back("economy_navy_tip", L"Fleet maintenance: the slider is at " + std::to_wstring(std::lround(rc.naval_maintenance * 100.0)) +
					L"%. Upkeep is x (50% + half the slider) and maximum naval morale x the slider (" + fixed2(preview_max_morale(rc, true)) + L" of " + fixed2(rc.military.naval_morale) + L").");
				owned_values.emplace_back("economy_root_out_tip", L"Root Out Corruption: the slider is at " + std::to_wstring(std::lround(rc.root_out_slider * 100.0)) +
					L"%, of which " + std::to_wstring(std::lround(rc.root_out_applied * 100.0)) + L"% is in use (only what brings corruption, now " + fixed2(rc.corruption) +
					L", to 0 within a month). Each share removes " + fixed2(-preview_root_out_yearly(catalog)) + L" corruption a year and costs 0.05 ducats a month per point of autonomy-adjusted development (" +
					fixed1(preview_autonomy_adjusted_development(catalog, viewed)) + L").");
			}
			// The diplomacy header's last row (FUN_140efa000): land_forcelimit_value the men in the country's armies, naval the
			// ship count, manpower_value the current manpower, men and manpower in whole thousands ("25k", truncated).
			{
				const auto thousands = [](long long men) { return men < 1000 ? std::to_wstring(men) : std::to_wstring(men / 1000) + L"k"; };
				double men = 0;
				for(auto const& army : catalog.armies)
					if(army.owner == viewed && !army.navy)
						for(auto const& unit : army.units) men += unit.strength * 1000.0;
				owned_values.emplace_back("diplomacy_land_men", thousands((long long)men));
				owned_values.emplace_back("diplomacy_ship_count", std::to_wstring(fleet));
				owned_values.emplace_back("diplomacy_manpower_value", m.known ? thousands((long long)m.manpower) : L"-");
			}
			// The selected province's military and income values (EU4's province view).
			const bool has = province && province < catalog.province_tax.size();
			const unsigned viewer = campaign_country ? campaign_country : viewed;
			const unsigned province_owner = province < catalog.owners.size() ? catalog.owners[province] : 0u;
			const bool land_province = has && province_owner;
			owned_values.emplace_back("military_supply_value", land_province ? std::to_wstring(int(std::floor(preview_supply_limit(catalog, province, viewer)))) : L"-");
			owned_values.emplace_back("military_supply_tooltip", land_province ? preview_supply_breakdown(catalog, province, viewer) : std::wstring(L"Supply Limit"));
			owned_values.emplace_back("military_manpower_value", land_province ? grouped(std::llround(catalog.province_manpower[province])) : L"-");
			// The province view's war score cost: its share of its owner's war score value, in percent (eu4_preview_war.hpp).
			// Missionaries (preview_send_missionary): the religion button sends one to the player's province of another
			// religion; its tooltip gives the strength, the monthly progress and the time, or the progress of one at work.
			if(land_province && campaign_country && province_owner == campaign_country) {
				const auto here = uint16_t(province);
				const bool working = preview_missionary_at(catalog, here);
				const double strength = preview_missionary_strength(catalog, unsigned(campaign_country), here);
				const double daily = preview_missionary_daily(catalog, unsigned(campaign_country), here);
				const double progress = here < catalog.province_conversion_progress.size() ? catalog.province_conversion_progress[here] : 0.0;
				std::wstring tip = L"Religion: " + std::wstring(catalog.province_labels.at(catalog.province_profiles[here].religion));
				if(working) {
					tip += L"\nMissionary progress: " + fixed1(progress) + L"%";
					if(daily > 0) tip += L"\nAbout " + std::to_wstring(int(std::ceil((100.0 - progress) / daily / 30.0))) + L" months left.";
				} else if(catalog.province_profiles[here].religion_key != catalog.countries[campaign_country].religion_key) {
					tip += L"\nMissionary strength here: " + fixed1(strength * 100.0) + L"%";
					tip += L"\nMonthly progress: " + fixed1(daily * 30.0) + L"%";
					if(daily > 0) tip += L"\nIt would take about " + std::to_wstring(int(std::ceil(100.0 / daily / 30.0))) + L" months.";
					tip += L"\nMaintenance: " + fixed1(preview_missionary_maintenance(catalog, unsigned(campaign_country), here)) + L" ducats a month.";
					if(preview_can_send_missionary(catalog, unsigned(campaign_country), here)) {
						owned_values.emplace_back("province_missionary_can", L"yes");
						tip += L"\nClick to send a missionary.";
					} else tip += L"\nCannot send a missionary now (no free missionary, no strength, or something else at work here).";
				}
				owned_values.emplace_back("province_missionary_tip", tip);
			}
			// Colonisation (eu4_preview_colonies.hpp): an unowned land province shows the colonist button
			// (colonisationpanel.gui send_colonist_button) with the colony under way, or why one cannot be sent.
			if(has && campaign_country && !province_owner && province < catalog.owners.size() && province < catalog.province_profiles.size() &&
					catalog.province_profiles[province].kind == preview_province_kind::land && !(province < catalog.impassable.size() && catalog.impassable[province])) {
				const auto here = uint16_t(province);
				owned_values.emplace_back("province_colonisable", L"yes");
				std::wstring tip;
				const auto colony = std::ranges::find_if(catalog.colonies, [&](auto const& col) { return col.province == here && col.owner; });
				if(const auto key = catalog.province_profiles[here].terrain_key; key && key < catalog.province_labels.size())
					owned_values.emplace_back("colony_terrain_sprite", L"GFX_colony_terrain_" + catalog.province_labels[key]);
				// colonisationpanel.gui: natives_window (native_size x 100, ferocity, aggressiveness = native_hostileness).
				auto const& natives = catalog.province_profiles[here];
				if(natives.native_size > 0) {
					owned_values.emplace_back("colony_natives", std::to_wstring(natives.native_size * 100));
					owned_values.emplace_back("colony_ferocity", std::to_wstring(natives.native_ferocity));
					owned_values.emplace_back("colony_aggressiveness", std::to_wstring(natives.native_hostileness));
				}
				if(colony != catalog.colonies.end()) {
					// present_envoy_window: the colonist on its way (colonist_progress), then colonist_window's settlers.
					owned_values.emplace_back("colony_present", L"yes");
					owned_values.emplace_back("colony_owner_name", catalog.countries[colony->owner].name);
					if(colony->travel_days > 0) {
						owned_values.emplace_back("colony_travelling", L"yes");
						owned_values.emplace_back("colony_status", L"Arrives in " + std::to_wstring(colony->travel_days) + L" days");
					} else {
						owned_values.emplace_back("colony_settled", L"yes");
						// Settlers are kept in thousandths (1,000,000 = 1,000 settlers, when the colony becomes a city).
						owned_values.emplace_back("colony_settlers", std::to_wstring(colony->settlers / 1000));
						// GFX_provinceView_progressbar is a progressbartype: its green textureFile1, cut to the settlers.
						owned_values.emplace_back("colony_settlers_texture", L"gfx/interface/provinceView_progressbar_w92_h11_green.dds");
						owned_values.emplace_back("colony_settlers_fill", std::to_wstring(std::clamp(colony->settlers / 1000000.0, 0.0, 1.0)));
						owned_values.emplace_back("colony_status", std::to_wstring(colony->settlers / 1000) + L" of 1000 settlers");
					}
					tip = L"Colony of " + catalog.countries[colony->owner].name + L": ";
					tip += colony->travel_days > 0 ? L"the colonist arrives in about " + std::to_wstring(colony->travel_days) + L" days."
						: L"settlers " + std::to_wstring(colony->settlers / 1000) + L" of 1000.";
				} else {
					double distance = 1e30; // unmeasured when refused before the range test
					const auto refusal = preview_send_colonist_refusal(catalog, unsigned(campaign_country), here, map_texels, &distance);
					const double range = preview_colonial_range(catalog, catalog.countries[campaign_country]);
					owned_values.emplace_back("colony_absent", L"yes");
					if(distance < 1e29) // send_envoy_window time_value: the travel preview_send_colonist would set.
						owned_values.emplace_back("colony_travel_time", std::to_wstring(preview_colonist_travel_days(catalog, unsigned(campaign_country), distance)) + L" days");
					tip = refusal.empty() ? preview_loc_or(catalog, "SEND_COLONIST", L"Send colonist") : preview_loc_or(catalog, "COLONIZE_PROVINCE", L"Colonize province");
					tip += L"\nColonists free: " + std::to_wstring(std::max(0, preview_free_colonists(catalog, unsigned(campaign_country))));
					if(distance < 1e29) tip += L"\nDistance " + std::to_wstring(int(distance)) + L", colonial range " + std::to_wstring(int(range));
					if(refusal.empty()) {
						owned_values.emplace_back("province_colonist_can", L"yes");
						tip += L"\nClick to send a colonist.";
					} else if(refusal == "NOCOLONISTS") tip += L"\n" + preview_loc_or(catalog, "NOCOLONISTS", L"You have no colonists to send.");
					else if(refusal == "COLONIAL_RANGE") tip += L"\nOutside the colonial range.";
					else if(refusal == "[not discovered]") tip += L"\nNot discovered.";
					else tip += L"\nCannot be colonised.";
				}
				owned_values.emplace_back("province_colonist_tip", tip);
			}
			// Raising / lowering autonomy (preview_change_autonomy).
			if(land_province && campaign_country && province_owner == campaign_country) {
				const auto here = uint16_t(province);
				const auto lock = std::ranges::find_if(catalog.province_profiles[here].event_modifiers,
					[](auto const& m) { return m.name == "autonomy_increased" || m.name == "autonomy_decreased"; });
				const std::wstring locked = lock != catalog.province_profiles[here].event_modifiers.end() ?
					L"\nAutonomy was changed recently (" + std::to_wstring((int(lock->until) - int(catalog.today)) / 365 + 1) + L" years left)." : std::wstring{};
				if(preview_can_change_autonomy(catalog, unsigned(campaign_country), here, false)) owned_values.emplace_back("province_autonomy_lower_can", L"yes");
				if(preview_can_change_autonomy(catalog, unsigned(campaign_country), here, true)) owned_values.emplace_back("province_autonomy_raise_can", L"yes");
				owned_values.emplace_back("province_autonomy_lower_tip", L"Decrease autonomy by 25 (at least 10 needed, not at war): +10 unrest for 30 years." + locked);
				owned_values.emplace_back("province_autonomy_raise_tip", L"Increase autonomy by 25 (at most 91, not the capital): -10 unrest for 30 years." + locked);
			}
			// Loot (preview_loot_month): what is left to loot, as EU4's LOOT_NOT_LOOTING says it.
			if(land_province) {
				const auto here = uint16_t(province);
				const double left = here < catalog.province_loot_left.size() ? catalog.province_loot_left[here] : 1.0;
				const double worth = left * preview_loot_available(catalog, here, 0);
				// The loot bar (FUN_141373fd0's loot_progress): the share left, in whole percent (+0x8c8 x 100 / 1000).
				owned_values.emplace_back("province_loot_fill", std::to_wstring(double(std::clamp((long long)(left * 100.0), 0LL, 100LL)) / 100.0));
				owned_values.emplace_back("province_loot_bar", L"gfx/interface/loot_bar.dds");
				owned_values.emplace_back("province_loot_bar_bg", L"gfx/interface/loot_bar_bg.dds");
				// Devastation (devastation_value, FUN_1414be1a0 with 2 decimals): 0..100 with two decimals and "%".
				const double devastation = here < catalog.province_devastation.size() ? catalog.province_devastation[here] : 0.0;
				const long long hundredths = (long long)(devastation * 100.0);
				wchar_t devastation_text[32];
				std::swprintf(devastation_text, 32, L"%lld.%02lld%%", hundredths / 100, hundredths % 100);
				owned_values.emplace_back("province_devastation", devastation_text);
				owned_values.emplace_back("province_loot_tip", worth <= 0 ? std::wstring(L"This province is completely drained by war; there is no more loot here.") :
					L"There is " + fixed1(worth) + L" ducats worth of loot in this province (" + std::to_wstring(int(std::lround(left * 100))) + L"% left)." +
					L"\nHostile armies standing here loot up to 5 ducats a month; it starts recovering 730 days after the last looting.");
			}
			// Unrest (preview_province_unrest): the province view's value and its parts; the stability page's national unrest.
			if(land_province) {
				const auto u = preview_province_unrest(catalog, uint16_t(province));
				// EU4's unrest_value (FUN_141373fd0 with FUN_141381b60 / FUN_140a13e30): §Y, the unrest floored at 0, one decimal
				// cut towards zero, §! (Paris at -11 reads 0.0).
				{
					const long long tenths = (long long)(std::max(0.0, u.total) * 10.0);
					owned_values.emplace_back("province_unrest", L"\u00a7Y" + std::to_wstring(tenths / 10) + L"." + std::to_wstring(tenths % 10) + L"\u00a7!");
				}
				// local_autonomy_value (FUN_141373fd0): §Y, the autonomy within its minimum and maximum (the capital's maximum is
				// CAPITAL_MAX_AUTONOMY, 0), floored at 0, one decimal, %§!.
				{
					const auto& owner_country = catalog.countries[province_owner];
					const double autonomy = owner_country.capital == province ? std::min(catalog.defines.get("NEconomy.CAPITAL_MAX_AUTONOMY", 0.0),
						catalog.province_profiles[province].local_autonomy) : catalog.province_profiles[province].local_autonomy;
					wchar_t text_buffer[32];
					std::swprintf(text_buffer, 32, L"\u00a7Y%.1f%%\u00a7!", std::max(0.0, autonomy));
					owned_values.emplace_back("province_autonomy", text_buffer);
				}
				// The trade lines (FUN_141371e40): trade power (+0x890) to one decimal cut towards zero; trade value
				// (FUN_140a13fd0) and goods produced (FUN_140a112a0) to two decimals.
				{
					const long long power_tenths = (long long)(preview_province_trade_power(catalog, uint16_t(province)) * 10.0);
					owned_values.emplace_back("province_trade_power", std::to_wstring(power_tenths / 10) + L"." + std::to_wstring(std::llabs(power_tenths % 10)));
					wchar_t text_buffer[32];
					std::swprintf(text_buffer, 32, L"%.2f", province < catalog.province_trade_value.size() ? catalog.province_trade_value[province] : 0.0);
					owned_values.emplace_back("province_trade_value", text_buffer);
					std::swprintf(text_buffer, 32, L"%.2f", province < catalog.province_goods_produced.size() ? catalog.province_goods_produced[province] : 0.0);
					owned_values.emplace_back("province_goods_produced", text_buffer);
				}
				std::wstring tip = L"Unrest: " + fixed1(u.total) + L"\nFrom local modifiers: " + fixed1(u.local) + L"\nNational unrest: " + fixed1(u.national);
				if(u.culture != 0) tip += L"\nNon-accepted culture: " + fixed1(u.culture);
				tip += L"\nReligious tolerance: " + fixed1(u.religion);
				if(u.catholic != 0) tip += L"\nCatholic provinces: " + fixed1(u.catholic);
				if(u.separatism != 0) tip += L"\nSeparatism: " + fixed1(u.separatism) + L" (" + std::to_wstring(preview_separatism_years(catalog, uint16_t(province))) + L" years)";
				tip += L"\nMissionaries, regiments and autonomy changes are not simulated.";
				owned_values.emplace_back("province_unrest_tip", tip);
			}
			owned_values.emplace_back("nation_unrest", fixed1(preview_country_modifier(nation, "global_unrest")));
			owned_values.emplace_back("warscore_value", land_province ? fixed1(preview_province_war_score(catalog, uint16_t(province))) + L"%" : L"-");
			// Trade companies (EU4's trade_company_button, FUN_140e33a60): shown on the player's own province when it is in the
			// trade company (frame 4) or can be added (frame 3, FUN_1403ba790); hidden otherwise.
			if(land_province && campaign_country && province_owner == campaign_country) {
				const bool joined = province < catalog.in_trade_company.size() && catalog.in_trade_company[province];
				const bool can = !joined && preview_can_add_trade_company(catalog, campaign_country, uint16_t(province));
				if(joined || can) {
					owned_values.emplace_back("province_trade_company_shown", L"yes");
					owned_values.emplace_back("province_trade_company_frame", joined ? L"4" : L"3");
					if(can) owned_values.emplace_back("province_trade_company_can", L"yes");
					owned_values.emplace_back("province_trade_company_tip", joined ? std::wstring(L"In your trade company.") :
						std::wstring(L"Add this province to your trade company: less tax and manpower, more value for trade."));
				}
			}
			// Another country's province (EU4's trade_company_icon): frame 1 when it is in its owner's trade company, frame 2
			// when its owner could add it (the same conditions; a further check, FUN_1409f8620, is not identified).
			if(land_province && province_owner && province_owner != campaign_country && province < catalog.trade_company_region.size() &&
					!catalog.trade_company_region[province].empty()) {
				const bool joined = province < catalog.in_trade_company.size() && catalog.in_trade_company[province];
				const bool could = !joined && preview_can_add_trade_company(catalog, province_owner, uint16_t(province));
				if(joined || could) {
					owned_values.emplace_back("province_trade_company_icon_shown", L"yes");
					owned_values.emplace_back("province_trade_company_icon_frame", joined ? L"1" : L"2");
					owned_values.emplace_back("province_trade_company_icon_tip", joined ? std::wstring(L"In its owner's trade company.") :
						std::wstring(L"Its owner could add this province to a trade company."));
				}
			}
			// The area tab (EU4's state_window) with the trade company investment view (stateviews_listbox entry 0x2fa6,
			// FUN_1413c6cf0): the area's investment slots by category, each with its cost, whether the player holds it
			// (built_icon) and whether it upgrades (upgrade_arrow); a slot is clickable when preview_can_invest holds.
			if(area_view_open && land_province) {
				owned_values.emplace_back("area_view_open", L"yes");
				// The state view's header (FUN_141350e10): STATE_OF / CAPITAL_STATE_OF / TERRITORY_OF the area; the income line,
				// the owner's tax and production there a month less the state's maintenance (FUN_1403f1510, states only); the
				// governing capacity the area uses (FUN_14088d5c0). Values are cut to two decimals, as EU4 prints them.
				{
					auto const& area_key = catalog.province_profiles[province].area_key;
					const bool is_state = catalog.states.contains(area_key + "|" + std::to_string(province_owner));
					auto const& owner_nation = catalog.countries[province_owner];
					const bool capital_state = is_state && owner_nation.capital && owner_nation.capital < catalog.province_profiles.size() &&
						catalog.province_profiles[owner_nation.capital].area_key == area_key;
					const std::wstring area_name = catalog.province_labels.at(catalog.province_profiles[province].area);
					owned_values.emplace_back("area_state_name", std::wstring(!is_state ? L"Territory of " : capital_state ? L"Capital State of " : L"State of ") + area_name);
					owned_values.emplace_back(is_state ? "area_is_state" : "area_is_territory", L"yes");
					// The state buttons (FUN_141349f40): make_state on a territory, abandon_state on a state, whoever owns it; each
					// enabled only for the player (CanMakeState FUN_1403f34f0 with the player; abandon needs the player's own state).
					const bool players = campaign_country && province_owner == campaign_country;
					if(!is_state) {
						owned_values.emplace_back("area_make_state_shown", L"yes");
						if(players && preview_can_make_state(catalog, unsigned(campaign_country), uint16_t(province))) owned_values.emplace_back("area_make_state_enabled", L"yes");
					} else {
						owned_values.emplace_back("area_abandon_state_shown", L"yes");
						if(players && preview_can_abandon_state(catalog, unsigned(campaign_country), uint16_t(province))) owned_values.emplace_back("area_abandon_state_enabled", L"yes");
					}
					const auto has_dlc = [&](char const* name) { return std::ranges::find(catalog.active_dlcs, std::string(name)) != catalog.active_dlcs.end(); };
					// concentrate_development and centralize_state are shown with Leviathan (FUN_1409751b0: the flag 0x14233ff48 that
					// FUN_140cc6140 sets from mask bit 0x10000, which FUN_140cc5ba0 gives "Leviathan"). Neither is simulated, so
					// they stay disabled (EU4 enables them by FUN_140ac3000 and, for the player's state, FUN_140275980).
					if(has_dlc("Leviathan")) owned_values.emplace_back("area_leviathan_buttons", L"yes");
					// core_all is always shown, enabled when the area's province is the player's and some of the player's provinces
					// there can be cored (FUN_141349dd0 with FUN_1403f4160's list).
					if(players)
						for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
							if(catalog.province_profiles[p].area_key == area_key && catalog.owners[p] == campaign_country &&
								!preview_has_core(catalog, uint16_t(p), unsigned(campaign_country))) { owned_values.emplace_back("area_core_all_enabled", L"yes"); break; }
					// Edicts and prosperity (FUN_141350e10, FUN_14134ddd0): with Mandate of Heaven (0x14233ff2c) on a state.
					// (A country term at +0x9a78 that also hides them is not identified.) No edict is simulated, so the box reads
					// NO_CURRRENT_EDICT with GFX_no_edict; View Edicts is enabled for the player's own state. Prosperity
					// (preview_prosperity_month) fills the progress bar; its strip shows frame 4 at 100, frame 3 (growing) when
					// FUN_140abc470 holds -- the owner's stability is at least 1 (NO_PROSP_NO_POSSTABI) and, taken here as its
					// province test, no owned province there is devastated -- frame 2 when it declines (FUN_140abc610, above 0),
					// else frame 1. (Frame order as Mercator read it before; FUN_14134ddd0's choice is not re-read.)
					if(has_dlc("Mandate of Heaven") && is_state) {
						owned_values.emplace_back("area_edicts_shown", L"yes");
						const auto edict_text = catalog.event_texts.find("NO_CURRRENT_EDICT");
						owned_values.emplace_back("area_current_edict", edict_text != catalog.event_texts.end() && !edict_text->second.empty() ? edict_text->second : std::wstring(L"NO_CURRRENT_EDICT"));
						if(players) owned_values.emplace_back("area_view_edicts_enabled", L"yes");
						bool devastated = false;
						for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
							if(catalog.province_profiles[p].area_key == area_key && catalog.owners[p] == province_owner &&
								p < catalog.province_devastation.size() && catalog.province_devastation[p] > 0.0) devastated = true;
						const auto found = catalog.state_prosperity.find(area_key + "|" + std::to_string(province_owner));
						const double prosperity = found == catalog.state_prosperity.end() ? 0.0 : found->second;
						const bool growing = owner_nation.stability >= 1.0 && !devastated;
						owned_values.emplace_back("area_prosperity_frame", prosperity >= 100.0 ? L"4" : growing ? L"3" :
							prosperity > 0.0 && (devastated || owner_nation.stability < 0.0) ? L"2" : L"1");
						owned_values.emplace_back("area_prosperity_fill", std::to_wstring(prosperity / 100.0));
						owned_values.emplace_back("area_prosperity_texture", L"gfx/interface/institutions/institution_progress_bar.dds");
					}
					double income = 0;
					state_province_rows.clear();
					for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
						if(catalog.province_profiles[p].area_key != area_key || catalog.province_profiles[p].kind != preview_province_kind::land) continue;
						state_province_rows.push_back(uint16_t(p));
						if(catalog.owners[p] != province_owner) continue;
						if(p < catalog.province_tax.size()) income += catalog.province_tax[p];
						if(p < catalog.province_production.size()) income += catalog.province_production[p];
					}
					// The list's order (FUN_141344090): sorted by the chosen column, by default the first (core status for the
					// player, FUN_141353b40). EU4's insertion sort (FUN_1413552e0, lists under 33) moves a row before every row
					// whose key is not above its own, so ties come out in reverse area order (Ile-de-France: area.txt's Valois,
					// Paris, Nemours, Chartres shows Chartres, Nemours, Paris, then Valois, not a French core).
					if(!state_sort_column) {
						const unsigned state_viewer = campaign_country ? campaign_country : province_owner;
						const auto core = [&](uint16_t q) { auto const& cc = catalog.province_profiles[q].core_countries; return std::ranges::find(cc, state_viewer) != cc.end(); };
						std::ranges::reverse(state_province_rows);
						std::ranges::stable_sort(state_province_rows, [&](uint16_t a, uint16_t b) { return core(a) && !core(b); });
					}
					// The sort headers (EU4's sort_state_*): a column, again for the other direction.
					if(state_sort_column) {
						const auto key = [&](uint16_t q) -> std::pair<double, std::wstring> {
							auto const& pr = catalog.province_profiles[q];
							const unsigned o = q < catalog.owners.size() ? catalog.owners[q] : 0u;
							switch(state_sort_column) {
							case 1: return {o && std::ranges::find(pr.core_countries, o) != pr.core_countries.end() ? 1.0 : 0.0, {}};
							case 2: return {0.0, std::wstring(catalog.province_name(q))};
							case 3: return {0.0, o && o < catalog.countries.size() ? catalog.countries[o].name : std::wstring{}};
							case 4: return {double(pr.development[0] + pr.development[1] + pr.development[2]), {}};
							case 5: return {0.0, pr.religion < catalog.province_labels.size() ? catalog.province_labels[pr.religion] : std::wstring{}};
							case 6: return {0.0, pr.culture < catalog.province_labels.size() ? catalog.province_labels[pr.culture] : std::wstring{}};
							case 7: return {preview_province_unrest(catalog, q).total, {}};
							case 8: return {pr.fort_level, {}};
							default: return {0.0, {}};
							}
						};
						std::ranges::stable_sort(state_province_rows, [&](uint16_t a, uint16_t b) {
							return state_sort_descending ? key(b) < key(a) : key(a) < key(b);
						});
					}
					income /= 12.0;
					if(is_state) income -= preview_state_upkeep(catalog, province_owner, 5632.f, catalog.province_profiles[province].area);
					const auto cut2 = [](double v) {
						const long long hundredths = (long long)(v * 100.0); // toward zero
						wchar_t text[32];
						std::swprintf(text, 32, L"%s%lld.%02lld", hundredths < 0 ? L"-" : L"", std::llabs(hundredths) / 100, std::llabs(hundredths) % 100);
						return std::wstring(text);
					};
					owned_values.emplace_back("area_income_label", L"State Income (" + std::wstring(owner_nation.name) + L"):");
					owned_values.emplace_back("area_income_value", cut2(income));
					owned_values.emplace_back("area_governing_label", L"Governing Capacity:");
					owned_values.emplace_back("area_governing_value", cut2(preview_governing_used(catalog, province_owner, &area_key)));
				}
				auto const& area = catalog.province_profiles[province].area_key;
				// Whether stateviews_listbox lists the investment view (its predicate FUN_140ad71b0, registered for 0x2fa6 by
				// FUN_140081ab0): Dharma (0x14233ff98), the area's province is the player's, and one of the player's provinces
				// in the area is in a trade company (province flag +0x958 & 4, set for the company's provinces by
				// FUN_140b3c8e0). Being in a trade company region alone (Ile-de-France is in trade_company_champagne) is not enough.
				const bool investments_listed = [&] {
					if(std::ranges::find(catalog.active_dlcs, std::string("Dharma")) == catalog.active_dlcs.end()) return false;
					if(!campaign_country || province_owner != campaign_country) return false;
					const auto area_id = catalog.province_profiles[province].area;
					for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
						if(catalog.province_profiles[p].area == area_id && catalog.owners[p] == campaign_country &&
							p < catalog.in_trade_company.size() && catalog.in_trade_company[p]) return true;
					return false;
				}();
				if(investments_listed && !preview_area_company_region(catalog, area).empty() && !catalog.trade_investments.empty()) {
					owned_values.emplace_back("investments_shown", L"yes");
					std::vector<std::string> categories;
					for(auto const& d : catalog.trade_investments) if(std::ranges::find(categories, d.category) == categories.end()) categories.push_back(d.category);
					investment_slots.assign(categories.size() * 3, catalog.trade_investments.size());
					std::vector<size_t> filled(categories.size(), 0);
					for(size_t d = 0; d < catalog.trade_investments.size(); ++d) {
						const auto c = size_t(std::ranges::find(categories, catalog.trade_investments[d].category) - categories.begin());
						if(filled[c] < 3) investment_slots[c * 3 + filled[c]++] = d;
					}
					const int year = preview_calendar_year(catalog);
					for(size_t c = 0; c < categories.size() && c < 5; ++c)
						owned_values.emplace_back("investment_category_" + std::to_string(c + 1), catalog.trade_investments[investment_slots[c * 3]].category_name);
					for(size_t s = 0; s < investment_slots.size() && s < 15; ++s) {
						const auto d = investment_slots[s];
						if(d >= catalog.trade_investments.size()) continue;
						auto const& def = catalog.trade_investments[d];
						const auto slot = "investment_" + std::to_string(s + 1);
						owned_values.emplace_back(slot + "_sprite", simple_fs::utf8_to_native(def.sprite));
						const bool held = campaign_country && preview_held_investment(catalog, unsigned(campaign_country), area, def.key);
						const double cost = campaign_country ? preview_investment_cost(catalog, unsigned(campaign_country), area, d) : def.cost;
						owned_values.emplace_back(slot + "_cost", std::to_wstring(int(std::lround(cost))));
						if(held) owned_values.emplace_back(slot + "_built", L"yes");
						if(!def.upgrades_to.empty()) owned_values.emplace_back(slot + "_upgrades", L"yes");
						const bool can = campaign_country && preview_can_invest(catalog, unsigned(campaign_country), area, d, year);
						if(can) owned_values.emplace_back(slot + "_enabled", L"yes");
						std::wstring tip = def.name + L"\n" + L"Cost: " + std::to_wstring(int(std::lround(cost))) + L" ducats";
						if(held) tip += L"\nYou hold this investment here.";
						else if(!can) tip += L"\nNot available: it needs Dharma, a province of your trade company in this area, its own requirements and the ducats.";
						if(!def.effects.empty()) tip += L"\n\n" + def.effects;
						owned_values.emplace_back(slot + "_tip", tip);
					}
				}
			}
			// Making a core (eu4_preview_cores.hpp): the player's own province without the player's core.
			if(land_province && campaign_country && province_owner == campaign_country && !preview_has_core(catalog, uint16_t(province), campaign_country)) {
				auto const& player_nation = catalog.countries[campaign_country];
				const auto progress = std::ranges::find_if(player_nation.coring, [&](auto const& e) { return e.province == province; });
				if(progress != player_nation.coring.end()) owned_values.emplace_back("province_coring", std::to_wstring(progress->months_left));
				else {
					owned_values.emplace_back("province_can_core", L"yes");
					owned_values.emplace_back("province_core_cost", std::to_wstring(int(preview_core_cost(catalog, uint16_t(province), campaign_country))));
					owned_values.emplace_back("province_core_months", std::to_wstring(preview_core_months(catalog, uint16_t(province), campaign_country)));
				}
			}
			// Buying development (eu4_preview_development.hpp): the cost of the next point in the player's own province.
			if(land_province && campaign_country && province_owner == campaign_country)
				owned_values.emplace_back("province_development_cost", std::to_wstring(int(preview_development_cost(catalog, uint16_t(province), campaign_country))));
			// The development buttons (tax/prod/mp_base_increase_button, FUN_141373fd0 over FUN_140a29380 and its siblings,
			// all FUN_1403e6ec0): the player owns and controls the province, it is not under siege, not a colony, a core, the
			// type is not greater than the other two combined (IMPPR_TOO_MUCH_ONE_TYPE_*), and the player has the power
			// (IMPPR_NOT_ENOUGH_POWER). Not modelled: the subject branch (a subject's province, which Mercator's
			// buy_development does not take) and the per-type scripted triggers FUN_140acd3a0 +0x148/+0x158/+0x168.
			if(land_province && has && campaign_country && province_owner == campaign_country) {
				auto const& dev_profile = catalog.province_profiles[province];
				auto const& buyer = catalog.countries[campaign_country];
				const auto name = std::wstring(catalog.province_name(province));
				const double cost = preview_development_cost(catalog, uint16_t(province), campaign_country);
				std::wstring blocked;
				if(province < catalog.controllers.size() && catalog.controllers[province] && catalog.controllers[province] != campaign_country)
					blocked = L"You cannot develop the province in a province that you do not control.";
				else if(std::ranges::any_of(catalog.sieges, [&](auto const& k) { return k.province == province; }))
					blocked = L"You cannot develop the province in a province that is under siege.";
				else if(!preview_has_core(catalog, uint16_t(province), campaign_country))
					blocked = name + L" is not one of our cores, so it is not possible to develop the province in it yet.";
				static constexpr std::array<std::string_view, 3> develop_keys{"province_develop_tax", "province_develop_production", "province_develop_manpower"};
				static constexpr std::array<std::string_view, 3> develop_reasons{"province_develop_tax_reason", "province_develop_production_reason", "province_develop_manpower_reason"};
				static constexpr std::array<wchar_t const*, 3> part_names{L"Base Tax", L"Base Production", L"Base Manpower"};
				static constexpr std::array<wchar_t const*, 3> others{L"Base Production and Manpower", L"Base Tax and Manpower", L"Base Tax and Production"};
				static constexpr std::array<wchar_t const*, 3> powers{L"Administrative", L"Diplomatic", L"Military"};
				for(size_t k = 0; k < 3; ++k) {
					std::wstring reason = blocked;
					const auto& d = dev_profile.development;
					if(reason.empty() && d[k] > d[(k + 1) % 3] + d[(k + 2) % 3])
						reason = std::wstring(L"You cannot improve the ") + part_names[k] + L" of " + name + L" because it is greater than its " + others[k] + L" combined.";
					if(reason.empty() && std::floor(buyer.military.power[k]) < cost)
						reason = L"\u00a7RYou do not have the " + std::to_wstring(int(cost)) + L" " + powers[k] + L" Power required to develop the province in " + name + L".\u00a7!";
					if(reason.empty()) owned_values.emplace_back(develop_keys[k], L"yes");
					owned_values.emplace_back(develop_reasons[k], reason);
				}
			}
			owned_values.emplace_back("military_sailors_value", land_province ? grouped(std::llround(catalog.province_sailors[province])) : L"-");
			const auto& shown_profile = catalog.province_profiles[has ? province : 0];
			const double shown_development = double(shown_profile.development[0] + shown_profile.development[1] + shown_profile.development[2]);
			owned_values.emplace_back("land_force_limit_value", land_province ? fixed2(.1 * shown_development) : L"-");
			owned_values.emplace_back("naval_force_limit_value", land_province ? fixed2(shown_profile.coastal ? .1 * shown_development : 0.0) : L"-");
			// The exploit development buttons (tax/prod/mp_base_exploit_button, FUN_141373fd0): shown with Cradle of Civilization
			// (DLC flag 0x14233ff24); enabled by FUN_140407350: the player owns the province, it is a core, not occupied or
			// besieged, the base value is at least 2 (production also needs sailors there). Not modelled: the cooldown after an
			// exploit (Mercator has no exploit action yet) and the per-type scripted trigger FUN_140acccf0 checks, and the
			// tax check's extra term for a capital under a government with offset 0x9a78 set (not identified).
			if(land_province && has && campaign_country && province_owner == campaign_country &&
				std::ranges::find(catalog.active_dlcs, std::string("Cradle of Civilization")) != catalog.active_dlcs.end()) {
				owned_values.emplace_back("province_exploit_shown", L"yes");
				const bool besieged = std::ranges::any_of(catalog.sieges, [&](auto const& k) { return k.province == province; });
				std::wstring blocked;
				if(!preview_has_core(catalog, uint16_t(province), campaign_country)) blocked = L"\u00a7R- We cannot exploit " + std::wstring(catalog.province_name(province)) + L" as it is not a core province.\u00a7!";
				else if(province < catalog.controllers.size() && catalog.controllers[province] && catalog.controllers[province] != campaign_country)
					blocked = L"\u00a7R- You cannot exploit development as " + std::wstring(catalog.province_name(province)) + L" is currently occupied by hostile forces.\u00a7!";
				else if(besieged) blocked = L"\u00a7R- " + std::wstring(catalog.province_name(province)) + L" is under siege.\u00a7!";
				static constexpr std::array<std::string_view, 3> exploit_keys{"province_exploit_tax", "province_exploit_production", "province_exploit_manpower"};
				static constexpr std::array<std::string_view, 3> reason_keys{"province_exploit_tax_reason", "province_exploit_production_reason", "province_exploit_manpower_reason"};
				static constexpr std::array<wchar_t const*, 3> too_low{L"\u00a7R- The Base Tax is too low to be exploited.\u00a7!",
					L"\u00a7R- The Base Production is too low to be exploited.\u00a7!", L"\u00a7R- The Base Manpower is too low to be exploited.\u00a7!"};
				for(size_t k = 0; k < 3; ++k) {
					std::wstring reason = blocked;
					if(reason.empty() && k == 1 && (province >= catalog.province_sailors.size() || catalog.province_sailors[province] < 1.0)) reason = L"There are no sailors here.";
					if(reason.empty() && shown_profile.development[k] < 2) reason = too_low[k];
					if(reason.empty()) owned_values.emplace_back(exploit_keys[k], L"yes");
					owned_values.emplace_back(reason_keys[k], reason.empty() ? std::wstring(L"Exploiting development is not simulated yet.") : reason);
				}
			}
			// The trade post button (tradepost_button, FUN_141373fd0): shown with Res Publica (FUN_140975a60, flag 0x14233fed4,
			// DLC mask 0x4); FUN_1403d8680 refuses first any country that is not a merchant republic (FUN_1407ad4e0, its
			// government's merchant republic mechanic: the reforms with is_merchant_republic), then the capital's node,
			// colonies, non-cores, an existing post in the node and the power cost. Trading posts are not simulated, so the
			// button stays disabled.
			if(land_province && has && campaign_country &&
				std::ranges::find(catalog.active_dlcs, std::string("Res Publica")) != catalog.active_dlcs.end()) {
				owned_values.emplace_back("province_tradepost_shown", L"yes");
				const bool merchant = std::ranges::any_of(catalog.countries[campaign_country].reform_keys, [&](std::string const& r) {
					const auto found = catalog.reform_data_by_key.find(r);
					return found != catalog.reform_data_by_key.end() && std::ranges::find(found->second.attributes, std::string("is_merchant_republic")) != found->second.attributes.end();
				});
				owned_values.emplace_back("province_tradepost_reason", merchant ? L"Trading posts are not simulated yet." : L"Only a merchant republic can create a trading post.");
			}
			// Return province and create client state (FUN_141373fd0, FUN_141373550): shown in the player's own provinces with
			// Common Sense (flag 0x14233ff40, mask 0x20) and Art of War (0x14233ff94, mask 0x8). FUN_1409fdef0 and FUN_1403dd270
			// refuse the capital first (CANNOT_RETURN_PROVINCE_CAPITAL, CS_CAPITAL); neither action is simulated yet, so both stay
			// disabled.
			if(land_province && has && campaign_country && province_owner == campaign_country) {
				const auto dlc = [&](char const* name) { return std::ranges::find(catalog.active_dlcs, std::string(name)) != catalog.active_dlcs.end(); };
				if(dlc("Common Sense")) {
					owned_values.emplace_back("province_return_shown", L"yes");
					owned_values.emplace_back("province_return_reason", province_capital ?
						L"\u00a7RYou cannot return your capital province!\u00a7!" : L"Returning provinces is not simulated yet.");
				}
				if(dlc("Art of War")) {
					owned_values.emplace_back("province_client_state_shown", L"yes");
					owned_values.emplace_back("province_client_state_reason", province_capital ?
						L"You cannot give away your capital province to a client state." : L"Client states are not simulated yet.");
				}
			}
			// The trade pie (trade_pie, FUN_141371e40): the share of the province's node value that leaves it (outgoing / (local +
			// incoming), whole percent cut; PART_OF_OUTGOING) in red (0.65, 0.23, 0.23), the part that stays in green (0.23, 0.65,
			// 0.23). The shield (trade_shield): the country with the most trade power in the node (TRADE_POWER_LEADER).
			if(land_province && has) {
				const size_t node = shown_profile.trade_node_index;
				if(node && node < catalog.trade_node_value.size() && node < catalog.trade_node_retained.size() && catalog.trade_node_value[node] > 0) {
					const double total = catalog.trade_node_value[node];
					const long long leaving = std::clamp((long long)((total - catalog.trade_node_retained[node]) * 100.0 / total), 0LL, 100LL);
					const auto channel = [](double f) { return std::to_wstring(int(std::lround(f * 255.0))); };
					const std::wstring red = channel(.65) + L"," + channel(.23) + L"," + channel(.23);
					const std::wstring green = channel(.23) + L"," + channel(.65) + L"," + channel(.23);
					owned_values.emplace_back("province_trade_pie", std::to_wstring(leaving) + L":" + red + L";" + std::to_wstring(100 - leaving) + L":" + green);
					owned_values.emplace_back("province_trade_leaving", std::to_wstring(leaving));
					owned_values.emplace_back("province_trade_staying", std::to_wstring(100 - leaving));
				}
				if(node && node < catalog.trade_node_power.size()) {
					unsigned leader = 0;
					double most = 0;
					for(auto const& [c, value] : catalog.trade_node_power[node])
						if(c < catalog.countries.size() && (value > most || (value == most && value > 0 && c < leader))) { leader = c; most = value; }
					if(leader) {
						owned_values.emplace_back("province_trade_leader", simple_fs::utf8_to_native(catalog.countries[leader].tag));
						owned_values.emplace_back("province_trade_leader_name", catalog.countries[leader].name);
						owned_values.emplace_back("province_trade_leader_power", fixed2(most));
					}
				}
			}
			// Construction cost and time (FUN_141390880): the province's local_build_cost / local_build_time plus the owner's
			// build_cost / build_time (modifiers 7 + 6, 9 + 8), as a percentage to one decimal: "§G" at or below 0, "§R+" above,
			// then "%§!". Governing cost (capacity_value, FUN_140a2e6a0): the province's part of the capacity used, one decimal.
			if(land_province && has && province_owner) {
				auto const& owner_nation = catalog.countries[province_owner];
				const auto percent = [](double share) {
					const long long tenths = (long long)(share * 1000.0); // per mille: one decimal of a percentage, cut
					const long long a = tenths < 0 ? -tenths : tenths;
					return std::wstring(tenths > 0 ? L"\u00a7R+" : L"\u00a7G") + (tenths < 0 ? L"-" : L"") + std::to_wstring(a / 10) + L"." +
						std::to_wstring(a % 10) + L"%\u00a7!";
				};
				owned_values.emplace_back("province_build_cost_modifier", percent(shown_profile.local_build_cost + preview_country_modifier(owner_nation, "build_cost")));
				owned_values.emplace_back("province_build_time_modifier", percent(shown_profile.local_build_time + preview_country_modifier(owner_nation, "build_time")));
				const long long governing_tenths = (long long)(preview_governing_used(catalog, province_owner, nullptr, size_t(province)) * 10.0);
				owned_values.emplace_back("province_governing_cost", std::to_wstring(governing_tenths / 10) + L"." + std::to_wstring(governing_tenths % 10));
				// Fort defence (defensiveness_value, FUN_141371220): local_defensiveness (0x80) + the owner's defensiveness (0x7f),
				// a whole percentage, "§G" from 0 up and "§R" below, then "%§!".
				const double defence = preview_siege_local(catalog, uint16_t(province), "local_defensiveness") + preview_country_modifier(owner_nation, "defensiveness");
				const long long defence_percent = (long long)(defence * 100.0);
				// War score cost (warscore_value, FUN_141371220): FUN_140a18540 with the player as the demander, whole percent.
				owned_values.emplace_back("province_warscore", std::to_wstring((long long)preview_province_demand_cost(catalog, uint16_t(province),
					campaign_country ? unsigned(campaign_country) : 0u)) + L"%");
				owned_values.emplace_back("province_defensiveness", std::wstring(defence_percent < 0 ? L"\u00a7R" : L"\u00a7G") + std::to_wstring(defence_percent) + L"%\u00a7!");
			}
			// EU4's tax_value / production_value / total_value (FUN_141373fd0 with FUN_141381ca0): the month's value in
			// thousandths, two decimals cut towards zero, §G when above 0, else §R; the total is the sum of the two.
			{
				const auto eu4_income = [](long long thousandths) {
					const long long hundredths = std::llabs(thousandths) / 10;
					wchar_t text_buffer[40];
					std::swprintf(text_buffer, 40, L"%s%s%lld.%02lld\u00a7!", thousandths > 0 ? L"\u00a7G" : L"\u00a7R", thousandths < 0 ? L"-" : L"",
						hundredths / 100, hundredths % 100);
					return std::wstring(text_buffer);
				};
				const long long tax_k = land_province ? (long long)(catalog.province_tax[province] / 12.0 * 1000.0) : 0;
				const long long production_k = land_province ? (long long)(catalog.province_production[province] / 12.0 * 1000.0) : 0;
				owned_values.emplace_back("income_tax_value", land_province ? eu4_income(tax_k) : L"-");
				owned_values.emplace_back("income_production_value", land_province ? eu4_income(production_k) : L"-");
				owned_values.emplace_back("income_total_value", land_province ? eu4_income(tax_k + production_k) : L"-");
			}
			unsigned ships_queued = 0;
			for(auto const& r : catalog.recruitments) ships_queued += r.province == province && !catalog.unit_types[r.type].land();
			owned_values.emplace_back("province_naval_queue", std::to_wstring(ships_queued));
		}
		// The court view's texts (eu4.exe FUN_140ed2be0 and the advisor rows' FUN_140ecd760), localised from the game files:
		// - ruler: the government_names title, a space, the name; heir and consort: their title, ": ", the name;
		// - ages: HEIR_AGE; the heir's claim: HEIR_CLAIM with CLAIM_WEAK / CLAIM_AVERAGE / CLAIM_STRONG below
		//   CLAIM_STRENGTH_WEAK_THRESHOLD / CLAIM_STRENGTH_AVERAGE_THRESHOLD, then " (" + the claim to two decimals (cut) + ")"
		//   in the same colour (FUN_140a524e0); the crown shows from AGE_OF_ADULTHOOD;
		// - each advisor row: the advisor's name (NO_ADVISOR without one), skill and monthly salary (two decimals cut,
		//   COUVIEW_MCOST); on the right the monthly gain in that power (§W, §R below zero), CV_COURT_POWER with the whole
		//   stored power, and a bar filled by power / the most power that can be held (FUN_14037f280: POWER_MAX, and never
		//   less than what is held), at least 1%.
		if(nation_country) {
			const auto loc = [&](char const* key) {
				const auto found = catalog.event_texts.find(key);
				return found != catalog.event_texts.end() && !found->second.empty() ? found->second : simple_fs::utf8_to_native(key);
			};
			const auto fill = [](std::wstring text, std::wstring_view name, std::wstring const& value) {
				const std::wstring mark = L"$" + std::wstring(name) + L"$";
				for(size_t at; (at = text.find(mark)) != text.npos;) text.replace(at, mark.size(), value);
				return text;
			};
			const auto cut2 = [](double v) {
				const long long k = (long long)(v * 1000.0);
				const long long a = k < 0 ? -k : k;
				wchar_t buffer[48];
				std::swprintf(buffer, 48, L"%s%lld.%02lld", k < 0 ? L"-" : L"", a / 1000, (a % 1000) / 10);
				return std::wstring(buffer);
			};
			const auto named = [](std::wstring const& title, std::wstring_view separator, std::wstring const& name) {
				return title.empty() ? name : title + std::wstring(separator) + name;
			};
			const auto age_of = [&](int birth, int fallback) {
				const int age = birth != INT_MIN ? (int(catalog.today) - birth) / 365 : fallback;
				return age >= 0 ? fill(loc("HEIR_AGE"), L"AGE", std::to_wstring(age)) : std::wstring{};
			};
			const auto join = [](std::wstring const& name, std::wstring const& dynasty) { return dynasty.empty() || name.empty() ? name : name + L" " + dynasty; };
			owned_values.emplace_back("cv_ruler", named(preview_court_title(catalog, nation_country, preview_court_member::ruler, nation.ruler_female), L" ",
				join(nation.ruler, nation.ruler_dynasty)));
			owned_values.emplace_back("cv_ruler_gender", nation.ruler_female ? L"1" : L"2");
			owned_values.emplace_back("cv_ruler_age", age_of(nation.ruler_birth, nation.ruler_age));
			if(!nation.heir.empty()) {
				owned_values.emplace_back("cv_heir", named(preview_court_title(catalog, nation_country, preview_court_member::heir, nation.heir_female), L": ",
					join(nation.heir, nation.heir_dynasty)));
				owned_values.emplace_back("cv_heir_shown", L"yes");
				owned_values.emplace_back("cv_heir_gender", nation.heir_female ? L"1" : L"2");
				owned_values.emplace_back("cv_heir_age", age_of(nation.heir_birth, nation.heir_age));
				const int heir_age = nation.heir_birth != INT_MIN ? (int(catalog.today) - nation.heir_birth) / 365 : nation.heir_age;
				if(heir_age >= catalog.defines.get_int("NCountry.AGE_OF_ADULTHOOD", 15)) owned_values.emplace_back("cv_heir_crown", L"yes");
				const long long claim = (long long)(nation.heir_claim * 1000.0);
				const long long weak = (long long)(catalog.defines.get("NCountry.CLAIM_STRENGTH_WEAK_THRESHOLD", 33.3) * 1000.0);
				const long long average = (long long)(catalog.defines.get("NCountry.CLAIM_STRENGTH_AVERAGE_THRESHOLD", 66.6) * 1000.0);
				const bool is_weak = claim < weak, is_average = !is_weak && claim < average;
				const std::wstring word = loc(is_weak ? "CLAIM_WEAK" : is_average ? "CLAIM_AVERAGE" : "CLAIM_STRONG");
				owned_values.emplace_back("cv_heir_claim", fill(loc("HEIR_CLAIM"), L"CLAIM", word + (is_weak ? L"\u00a7R" : is_average ? L"\u00a7Y" : L"\u00a7G") +
					L" (" + cut2(nation.heir_claim) + L")\u00a7!"));
			} else owned_values.emplace_back("cv_heir", loc("NO_HEIR"));
			// Diplomacy header (eu4.exe FUN_140efd450).
			{
				// label_ruler: the ruler's title, a space and the monarch's name (FUN_140315ab0 + FUN_140a4b2c0), the name alone
				// past 32 characters. monarch_gender / heir_gender: frame 2 - female.
				const std::wstring monarch = join(nation.ruler, nation.ruler_dynasty);
				const auto titled = named(preview_court_title(catalog, nation_country, preview_court_member::ruler, nation.ruler_female), L" ", monarch);
				owned_values.emplace_back("diplomacy_ruler_label", nation.ruler.empty() ? std::wstring(L"(Interregnum)") : titled.size() > 32 ? monarch : titled);
				owned_values.emplace_back("diplomacy_ruler_gender", nation.ruler_female ? L"1" : L"2");
				// personality_icons_strip: the AI personality's icon (common/ai_personalities); the player's country is the
				// "human" personality (FUN_14075cb10).
				const std::string personality = nation_country == country ? std::string("human") : nation.ai_personality;
				for(auto const& def : catalog.ai_personality_defs)
					if(def.key == personality && def.icon > 0) owned_values.emplace_back("diplomacy_personality_frame", std::to_wstring(def.icon));
				// The heir line: HEIR_INFO with the age and CLAIM_* + " (" + the claim, two decimals truncated, + ")" (FUN_140a524e0);
				// no heir hides the label, the icon and the info and writes NO_HEIR where the name goes.
				if(!nation.heir.empty()) {
					owned_values.emplace_back("diplomacy_heir_shown", L"yes");
					owned_values.emplace_back("diplomacy_heir_gender", nation.heir_female ? L"1" : L"2");
					owned_values.emplace_back("diplomacy_heir_name", join(nation.heir, nation.heir_dynasty));
					const int heir_age = nation.heir_birth != INT_MIN ? (int(catalog.today) - nation.heir_birth) / 365 : nation.heir_age;
					const long long claim = (long long)(nation.heir_claim * 1000.0);
					const char* word = claim < (long long)(catalog.defines.get("NCountry.CLAIM_STRENGTH_WEAK_THRESHOLD", 33.3) * 1000.0) ? "CLAIM_WEAK" :
						claim < (long long)(catalog.defines.get("NCountry.CLAIM_STRENGTH_AVERAGE_THRESHOLD", 66.6) * 1000.0) ? "CLAIM_AVERAGE" : "CLAIM_STRONG";
					owned_values.emplace_back("diplomacy_heir_info", fill(fill(loc("HEIR_INFO"), L"AGE", std::to_wstring(std::max(0, heir_age))), L"CLAIM",
						loc(word) + L" (" + cut2(nation.heir_claim) + L")"));
				} else owned_values.emplace_back("diplomacy_heir_name", loc("NO_HEIR"));
				owned_values.emplace_back("loc_HEIR", loc("HEIR"));
				if(nation_country == country) {
					// The envoy boxes for the player's own country. num_relations_value: the relations in use / the diplomatic_upkeep
					// modifier (0x9f) in whole units: alliances, royal marriages, guarantees given and subjects whose type
					// takes_diplo_slot (France 1444: five appanages, Provence, Scotland = 7).
					int used = int(nation.allies.size() + nation.royal_marriages.size()); // as preview_relations_used
					for(unsigned x = 1; x < catalog.countries.size(); ++x)
						if(std::ranges::find(catalog.countries[x].guaranteed_by, nation_country) != catalog.countries[x].guaranteed_by.end()) ++used;
					for(auto const& [held, name] : nation.subjects)
						if(held < catalog.countries.size())
							if(const auto slot = catalog.subject_takes_diplo_slot.find(catalog.countries[held].subject_type);
								slot == catalog.subject_takes_diplo_slot.end() || slot->second) ++used;
					const long long upkeep = (long long)(preview_country_modifier(nation, "diplomatic_upkeep") * 1000.0) / 1000;
					owned_values.emplace_back("diplomacy_relations_value", std::to_wstring(used) + L"/" + std::to_wstring(upkeep));
					// reputation_value: diplomatic_reputation, signed and coloured, two decimals below 10 and one from 10 up
					// (FUN_1414bca50; the threshold is the float 10.0 at 0x141dc181c).
					const long long rep = (long long)(preview_country_modifier(nation, "diplomatic_reputation") * 1000.0);
					const long long a = rep < 0 ? -rep : rep;
					wchar_t rep_text[48];
					if(a < 10000) std::swprintf(rep_text, 48, L"%s%s%lld.%02lld\u00a7!", rep > 0 ? L"\u00a7G+" : rep < 0 ? L"\u00a7R-" : L"\u00a7Y", L"", a / 1000, (a % 1000) / 10);
					else std::swprintf(rep_text, 48, L"%s%lld.%lld\u00a7!", rep > 0 ? L"\u00a7G+" : L"\u00a7R-", a / 1000, (a % 1000) / 100);
					owned_values.emplace_back("diplomacy_reputation_text", rep_text);
					// improve_relation_value: improve_relation_modifier (0x94) in whole percent, signed and coloured (FUN_1414bbe90).
					const long long improve = (long long)(preview_country_modifier(nation, "improve_relation_modifier") * 100.0);
					owned_values.emplace_back("diplomacy_improve_text", std::wstring(improve > 0 ? L"\u00a7G+" : improve < 0 ? L"\u00a7R" : L"\u00a7Y") +
						std::to_wstring(improve) + L"%\u00a7!");
					owned_values.emplace_back("diplomacy_own", L"yes");
				} else if(management_page == preview_management_page::diplomacy) {
					// Another country: relation_value its opinion of the player, relation_value_2 the player's of it (FUN_140383860),
					// "+" before a positive value. The attitude icons beside them are not drawn (Mercator's attitudes do not decide
					// hostile or outraged yet).
					const auto owned = preview_owned_provinces(catalog);
					const auto signed_opinion = [](int v) { return (v > 0 ? L"+" : L"") + std::to_wstring(v); };
					owned_values.emplace_back("diplomacy_relation_theirs", signed_opinion(preview_opinion_points(catalog, nation_country, country, &owned)));
					owned_values.emplace_back("diplomacy_relation_ours", signed_opinion(preview_opinion_points(catalog, country, nation_country, &owned)));
				}
				// The grid: cultures_value the accepted cultures (FUN_1402faaf0, without the primary), stability whole with "+"
				// above 0, prestige whole (truncated), spy_value "-" for the player's own country (no spy networks otherwise).
				owned_values.emplace_back("diplomacy_accepted_cultures", std::to_wstring(nation.accepted_cultures.empty() ? 0 : nation.accepted_cultures.size() - 1));
				const long long stability = (long long)nation.stability;
				owned_values.emplace_back("diplomacy_stability_text", (stability > 0 ? L"+" : L"") + std::to_wstring(stability));
				{
					// The icon's tooltip: DIPLO_STABILITY ("Stability of $WHO$: ") and the value.
					const auto found = catalog.event_texts.find("DIPLO_STABILITY");
					std::wstring tip = found != catalog.event_texts.end() && !found->second.empty() ? found->second : std::wstring(L"Stability of $WHO$: ");
					if(const auto at = tip.find(L"$WHO$"); at != tip.npos) tip.replace(at, 5, nation.name);
					owned_values.emplace_back("diplomacy_stability_tip", tip + (stability > 0 ? L"+" : L"") + std::to_wstring(stability));
				}
				owned_values.emplace_back("diplomacy_prestige_text", std::to_wstring((long long)nation.prestige));
				// techgroup_icon: the technology group's frame (group +0x34), the strip's order being technology.txt's.
				if(const auto group = std::ranges::find(catalog.tech_group_order, nation.technology_group_key); group != catalog.tech_group_order.end())
					owned_values.emplace_back("diplomacy_techgroup_frame", std::to_wstring(group - catalog.tech_group_order.begin() + 1));
				owned_values.emplace_back("diplomacy_spy_text", nation_country == country ? L"-" : L"0");
			}
			// The heir buttons (FUN_140ed1ad0): disinherit with Leviathan (0x14233ff48) in a monarchy with heirs that is not
			// elective (government +0xf0, +0xb8, +0xa8), unless FUN_1403d84e0 holds for the country (not identified; taken as
			// false); support heir in an elective one (its DLC gates 0x14233fed4 / 0x14233ff40 are not identified).
			if(nation.gov_monarchy && nation.gov_heir && !nation.gov_elective &&
					std::ranges::find(catalog.active_dlcs, std::string("Leviathan")) != catalog.active_dlcs.end())
				owned_values.emplace_back("cv_disinherit_shown", L"yes");
			if(nation.gov_elective && !nation.heir.empty()) owned_values.emplace_back("cv_support_heir_shown", L"yes");
			if(nation.has_consort) {
				owned_values.emplace_back("cv_consort", named(preview_court_title(catalog, nation_country, preview_court_member::consort, nation.consort_female), L": ",
					join(nation.consort_name, nation.consort_dynasty)));
				owned_values.emplace_back("cv_consort_shown", L"yes");
				owned_values.emplace_back("cv_consort_gender", nation.consort_female ? L"1" : L"2");
				owned_values.emplace_back("cv_consort_age", age_of(nation.consort_birth, -1));
				static constexpr std::array<char const*, 3> consort_skill_keys{"cv_consort_adm", "cv_consort_dip", "cv_consort_mil"};
				for(size_t k = 0; k < 3; ++k) owned_values.emplace_back(consort_skill_keys[k], std::to_wstring(nation.consort_skills[k]));
			} else owned_values.emplace_back("cv_consort", loc("NO_QUEEN"));
			// Personality lists (monarch_ruler/heir/queen_personality_list, FUN_140ed0400): each held personality draws the
			// icon FUN_1408efc40 names, gfx/interface/ideas_EU4/<its first modifier>.dds, with its name as the tooltip. The
			// ruler's first missing slot (at most 1 + MAX_EXTRA_PERSONALITIES) shows no_personality_icon, a pie of the years
			// ruled against FIRST_EXTRA_PERSONALITY + (slot - 1) x YEARS_PER_EXTRA_PERSONALITY (slot 0: age against
			// AGE_OF_ADULTHOOD).
			{
				const auto personalities = [&](std::string const& role, std::vector<std::string> const& held) {
					for(size_t k = 0; k < held.size() && k < 3; ++k) {
						const auto def = std::ranges::find(catalog.personality_defs, held[k], &preview_catalog::personality_def::key);
						if(def == catalog.personality_defs.end() || def->modifiers.empty()) continue;
						const std::string slot = "cv_" + role + "_personality_" + std::to_string(k + 1);
						owned_values.emplace_back(slot + "_icon", L"gfx/interface/ideas_EU4/" + simple_fs::utf8_to_native(def->modifiers.front().first) + L".dds");
						owned_values.emplace_back(slot + "_name", loc(held[k].c_str()));
					}
				};
				personalities("ruler", nation.ruler_personalities);
				if(!nation.heir.empty()) personalities("heir", nation.heir_personalities);
				if(nation.has_consort) personalities("consort", nation.consort_personalities);
				const size_t slots = 1 + size_t(catalog.defines.get_int("NCountry.MAX_EXTRA_PERSONALITIES", 2));
				const size_t next = nation.ruler_personalities.size();
				if(!nation.ruler.empty() && !nation.regency && next < std::min<size_t>(slots, 3)) {
					const int age = nation.ruler_birth != INT_MIN ? (int(catalog.today) - nation.ruler_birth) / 365 : nation.ruler_age;
					const double reign = nation.ruler_inauguration != INT_MIN ? (int(catalog.today) - nation.ruler_inauguration) / 365.0 : 0.0;
					const double need = next == 0 ? catalog.defines.get("NCountry.AGE_OF_ADULTHOOD", 15.0) :
						catalog.defines.get("NCountry.FIRST_EXTRA_PERSONALITY", 10.0) + double(next - 1) * catalog.defines.get("NCountry.YEARS_PER_EXTRA_PERSONALITY", 15.0);
					const double done = need > 0 ? std::clamp((next == 0 ? double(age) : reign) / need, 0.0, 1.0) : 1.0;
					const int green = int(std::lround(done * 100.0));
					// Colours sampled from EU4's day-zero capture (the pie's own colours are set in code, not traced).
					owned_values.emplace_back("cv_ruler_personality_" + std::to_string(next + 1) + "_pie",
						std::to_wstring(green) + L":80,153,80;" + std::to_wstring(100 - green) + L":184,115,115");
				}
			}
			const double most_power = std::max({catalog.defines.get("NCountry.POWER_MAX", 999.0), nation.military.power[0], nation.military.power[1], nation.military.power[2]});
			for(size_t k = 0; k < 3; ++k) {
				const std::string row = "cv_advisor_" + std::to_string(k + 1);
				if(nation.advisors[k]) {
					auto const& a = *nation.advisors[k];
					owned_values.emplace_back(row + "_name", a.name);
					owned_values.emplace_back(row + "_skill", std::to_wstring(a.skill));
					owned_values.emplace_back(row + "_cost", cut2(preview_advisor_salary(catalog, nation, a, event_year)) + L" " + loc("COUVIEW_MCOST"));
				} else owned_values.emplace_back(row + "_name", loc("NO_ADVISOR"));
				if(!nation.military.known) continue;
				const long long gain = std::lround(preview_monthly_power(catalog.defines, nation, k));
				owned_values.emplace_back(row + "_gain", std::wstring(gain < 0 ? L"\u00a7R" : L"\u00a7W") + std::to_wstring(gain) + L"\u00a7!");
				const long long held = (long long)nation.military.power[k];
				owned_values.emplace_back(row + "_power", fill(loc("CV_COURT_POWER"), L"POWER", std::to_wstring(held)));
				const long long percent = most_power > 0 ? std::clamp((long long)(double(held) / most_power * 100.0), 1LL, 100LL) : 1LL;
				owned_values.emplace_back(row + "_power_fill", std::to_wstring(double(percent) / 100.0));
			}
			// National focus buttons (GFX_icon_national_focus_*: frame 2 is the checked one). Tooltips from EU4's NAT_FOCUS_*
			// texts; how eu4.exe joins them is not traced. Clicking the current focus removes it (NAT_FOCUS_UNSET_DESC).
			{
				static constexpr std::array<char const*, 3> power_names{"ADM", "DIP", "MIL"};
				const auto plus = catalog.defines.get("NCountry.NAT_FOCUS_INCREASE", 2.0), minus = -catalog.defines.get("NCountry.NAT_FOCUS_DECREASE", -1.0);
				const int wait = preview_focus_wait_days(catalog, nation);
				const auto focus_number = [](double v) { return std::to_wstring(std::lround(v)); };
				for(int k = 0; k < 3; ++k) {
					const std::string key = "cv_focus_" + std::to_string(k + 1);
					const bool current = nation.military.focus == k;
					owned_values.emplace_back(key + "_frame", current ? L"2" : L"1");
					if(!wait) owned_values.emplace_back(key + "_can", L"yes");
					std::wstring tip;
					if(current) tip = fill(fill(loc("NAT_FOCUS_DESC"), L"POWER", loc(power_names[k])), L"VAL", focus_number(plus)) + L"\n\n" +
						fill(loc("NAT_FOCUS_UNSET_DESC"), L"POWER", loc(power_names[k]));
					else {
						tip = nation.military.focus < 0 ? loc("NAT_FOCUS_NOT_SET_DESC") :
							fill(fill(loc("NAT_FOCUS_NOT_DESC"), L"POWER", loc(power_names[k])), L"VAL", focus_number(minus));
						tip += L"\n\n" + fill(fill(fill(loc("NAT_FOCUS_CHANGE_DESC"), L"POWER", loc(power_names[k])), L"VAL", focus_number(plus)), L"OTHERVAL", focus_number(minus));
					}
					if(wait) {
						// A 365-day calendar day as "11 November 1469" (EU4's month names).
						const auto preview_date_text = [&](int days) {
							static constexpr std::array<int, 13> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
							static constexpr std::array<char const*, 12> months{"January", "February", "March", "April", "May", "June",
								"July", "August", "September", "October", "November", "December"};
							const int year = days / 365, day_of_year = days % 365;
							size_t m = 0;
							while(m < 11 && day_of_year >= before[m + 1]) ++m;
							return std::to_wstring(day_of_year - before[m] + 1) + L" " + loc(months[m]) + L" " + std::to_wstring(year);
						};
						const int years = preview_focus_cooldown_days(catalog, nation) / 365;
						tip += L"\n\n" + fill(fill(loc("NAT_FOCUS_COOLDOWN"), L"YEARS", std::to_wstring(years)), L"DATE",
							preview_date_text(catalog.start_days + int(catalog.today) + wait));
					}
					owned_values.emplace_back(key + "_tip", tip);
				}
			}
			owned_values.emplace_back("cv_power_bar_texture", L"gfx/interface/default_progressbar_w256_h32_green.dds");
			// GFX_technologyView_progressbar's textureFile1 (general_stuff.gfx).
			owned_values.emplace_back("tech_progress_texture", L"gfx/interface/technologyView_progressbar_w151_h10_green.dds");
			owned_values.emplace_back("cv_select_title", loc("SELECT_ADVISOR"));
			owned_values.emplace_back("cv_back", loc("DOMESTIC_BACK"));
		}
		for(auto const& [key, value] : owned_values) values.emplace_back(key, value);
		for(auto const& [key, value] : reform_owned) values.emplace_back(key, value);
		values.emplace_back("nation_tax_income", nation_tax_income);
		static std::wstring nation_trade_income;
		nation_trade_income = nation_country < catalog.country_trade_income.size() ? fixed(catalog.country_trade_income[nation_country], 2) : std::wstring(L"-");
		values.emplace_back("nation_trade_income", nation_trade_income);
		values.emplace_back("nation_production_income", nation_production_income);
		values.emplace_back("nation_land_force_limit", nation_land_force_limit);
		values.emplace_back("nation_naval_force_limit", nation_naval_force_limit);
		values.emplace_back("nation_land_force_limit_exact", nation_land_force_limit_exact);
		values.emplace_back("nation_naval_force_limit_exact", nation_naval_force_limit_exact);
		values.emplace_back("nation_capital", nation_capital);
		values.emplace_back("outliner_has_relations", realm.relations.empty() ? L"" : L"yes");
		values.emplace_back("outliner_has_leaders", realm.leaders.empty() ? L"" : L"yes");
		for(size_t i = 0; i < grid_slots; ++i) {
			values.emplace_back(slot_sprite_keys[i], slot_sprites[i]);
			values.emplace_back(slot_name_keys[i], slot_names[i]);
			values.emplace_back(slot_requirement_keys[i], slot_requirements[i]);
			values.emplace_back(slot_built_keys[i], slot_built[i]);
			values.emplace_back(slot_demolish_keys[i], slot_demolish[i]);
			values.emplace_back(slot_canbuild_keys[i], slot_canbuild[i]);
		}
		for(size_t i = 0; i < shield_slots; ++i) {
			values.emplace_back(core_keys[i], core_tags[i]);
			values.emplace_back(core_name_keys[i], core_names[i]);
			values.emplace_back(claim_keys[i], claim_tags[i]);
			values.emplace_back(claim_name_keys[i], claim_names[i]);
			values.emplace_back(modifier_keys[i], modifier_sprites[i]);
			values.emplace_back(modifier_name_keys[i], modifier_labels[i]);
		}
		values.emplace_back("province_fort_buildings", fort_buildings);
		values.emplace_back("province_fort_capital", fort_capital);
		values.emplace_back("province_fort_modifiers", fort_modifiers);
		values.emplace_back("province_goods_price", goods_price);
		const std::wstring garrison = province_land && profile.garrison > 0 ? number(profile.garrison, 0) : std::wstring{};
		values.emplace_back("province_garrison", garrison);
		values.emplace_back("province_river", province_land && profile.river ? L"River" : L"");
		values.emplace_back("province_buildings_allowed", buildings_allowed);
		values.emplace_back("province_buildings_used", buildings_used);
		// The open management page as a lower-case key ("government"), for page_* conditions.
		std::string page_key = simple_fs::native_to_utf8(std::wstring(management_page_labels[unsigned(management_page)]));
		for(auto& c : page_key) c = char(std::tolower(static_cast<unsigned char>(c)));
		const auto bound = [&](std::string_view key) -> std::optional<std::wstring_view> {
			// Inside a repeated list, row_* bindings come from the list's data provider.
			if(painting_row && key.starts_with("row_") && repeat_field) {
				row_texts.push_back(repeat_field(painting_repeat, *painting_row, key));
				return std::wstring_view(row_texts.back());
			}
			const auto found = std::ranges::find_if(values, [&](auto const& member) { return member.first == key; });
			if(found == values.end()) return std::nullopt;
			return found->second;
		};
		const auto present = [&](authored_control const& control) {
			const auto& node = campaign_layout->widgets[control.widget];
			const auto value = std::ranges::find_if(values, [&](auto const& member) { return member.first == node.binding; });
			auto visual = authored_presentation{};
			visual.text = value != values.end() ? value->second : std::wstring_view(campaign_labels[control.widget]);
			if(node.binding.starts_with("row_") && painting_row)
				if(const auto row_value = bound(node.binding)) visual.text = *row_value;
			// Data-named sprite: hidden when the binding is empty or names no installed sprite.
			bool sprite_bound = true;
			if(!node.sprite_binding.empty()) {
				const auto name = bound(node.sprite_binding);
				visual.replacement = name && !name->empty() ? named_artwork(simple_fs::native_to_utf8(*name)) : nullptr;
				sprite_bound = visual.replacement != nullptr;
			}
						if(node.binding == "country_flag" && !province_panel && panel_flag) visual.replacement = panel_flag;
			if(node.binding == "inspector_flag") visual.replacement = panel_flag;
			if(node.binding == "player_flag" && !flag.rgba.empty()) visual.replacement = &flag;
			if(node.binding == "peace_player_flag") visual.replacement = country_flag(catalog, campaign_country);
			if(node.binding == "peace_opponent_flag") visual.replacement = country_flag(catalog, peace_target);
			if(node.binding == "province_landscape") visual.replacement = landscape;
			if(node.binding == "province_owner_flag") visual.replacement = country_flag(catalog, owner);
			if(node.binding == "province_controller_flag") visual.replacement = country_flag(catalog, occupied ? controller : 0u);
			if(node.binding == "development_icon" && !development_icon.rgba.empty()) visual.replacement = &development_icon;
			const auto atlas_frame = [&](unsigned one_based) -> std::optional<unsigned> {
				// A sprite named by data (mercator_sprite_binding) has its own frames.
				const auto* art = !node.sprite_binding.empty() ? visual.replacement : artwork(node.sprite);
				if(!one_based || !art || one_based > art->frames) return std::nullopt;
				return one_based - 1;
			};
			if(node.binding == "province_religion_icon") visual.frame = atlas_frame(province_land ? profile.religion_icon : 0u);
			if(node.binding == "province_goods_icon") visual.frame = atlas_frame(province_land ? profile.goods_icon : 0u);
			if(node.binding == "province_window_art" && owner && owner != player)
				visual.replacement = artwork("GFX_provinceview_foreign_bg_new");
			visual.selected = control.target.action == preview_ui_action::management &&
				control.target.argument == unsigned(management_page);
			// Named conditions; "!NAME" negates, "collapsed:NAME" tests a toggled widget, and any other
			// name refers to a binding that holds while its value is non-empty.
			const auto atom = [&](std::string_view condition) -> bool {
				if(condition.starts_with("collapsed:"))
					return collapsed_widgets.contains(campaign_layout->find(active_root(), condition.substr(10)));
				if(condition == "inspection_switch_available") return management || province;
				if(condition == "country_flag_available") return !province_panel && panel_flag;
				if(condition == "inspector_flag_available") return panel_flag;
				if(condition == "province_owner_available") return owner;
				if(condition == "province_land") return province_land;
				if(condition == "compact_history") return !province_land;
				if(condition == "province_selected") return province;
				if(condition == "terrain_available") return terrain_available;
				if(condition == "country_inspector") return !management && !province_panel;
				if(condition == "province_inspector") return province_panel && !colonisation_panel;
				if(condition == "colonisation_panel") return colonisation_panel;
				if(condition == "management_open") return management;
				if(condition.starts_with("page_")) return management && condition.substr(5) == page_key;
				if(condition == "archive_inspector") return !province_panel;
				if(condition == "calendar_paused") return !running;
				if(condition == "province_nonland") return province_panel && !province_land;
				if(condition == "province_landscape_available") return landscape;
				if(condition == "province_capital") return province_capital;
				// have_trade_port (FUN_14134a530): with Wealth of Nations (flag 0x14233ff50), in the player's province that is its
				// country's main trade port (+0x14d0). Every country's trade_port is its capital in the 1444 save, coastal or not,
				// and Mercator has no command that moves it.
				if(condition == "province_main_trade_port") return province_capital && owner && owner == player &&
					std::ranges::find(catalog.active_dlcs, std::string("Wealth of Nations")) != catalog.active_dlcs.end();
				if(condition == "province_fort") return province_land && profile.fort_level > 0;
				if(condition == "province_coastal") return province_land && profile.coastal;
				if(condition == "province_occupied") return occupied;
				if(condition == "province_besieged") return province_land && std::ranges::any_of(catalog.sieges, [&](auto const& k) { return k.province == province; });
				if(condition == "province_unowned") return province_land && !owner;
				if(condition == "province_owned_by_player") return province_land && owner && owner == player;
				if(condition == "province_foreign") return province_land && owner && owner != player;
				if(condition == "province_cores_available") return province_land && profile.cores;
				if(condition == "province_claims_available") return province_land && profile.claims;
				if(condition == "province_religion_icon_available") return atlas_frame(province_land ? profile.religion_icon : 0u).has_value();
				if(condition == "province_goods_icon_available") return atlas_frame(province_land ? profile.goods_icon : 0u).has_value();
				if(condition == "province_owner_flag_available") return country_flag(catalog, owner);
				if(condition == "province_controller_flag_available") return country_flag(catalog, occupied ? controller : 0u);
				// Engine systems this preview does not simulate: their controls are always unavailable.
				if(condition == "simulation_available") return false;
				const auto named = bound(condition);
				return named && !named->empty();
			};
			const auto holds = [&](std::string_view condition) { return ui::evaluate_condition(condition, atom); };
			// Country shields named by data: the binding holds a country tag.
			bool country_bound = true;
			if(!node.country_binding.empty()) {
				const auto tag = bound(node.country_binding);
				unsigned id = 0;
				if(tag && !tag->empty())
					for(unsigned i = 1; i < catalog.countries.size() && !id; ++i)
						if(std::ranges::equal(catalog.countries[i].tag, *tag, [](char a, wchar_t b) { return wchar_t(a) == b; })) id = i;
				visual.replacement = country_flag(catalog, id);
				country_bound = visual.replacement != nullptr;
			}
			// Frames named by data: the binding holds a 1-based frame of the widget's sprite atlas.
			bool frame_bound = true;
			if(!node.frame_binding.empty()) {
				const auto text = bound(node.frame_binding);
				unsigned one_based = 0;
				if(text) for(const auto c : *text) { if(c < L'0' || c > L'9') { one_based = 0; break; } one_based = one_based * 10 + unsigned(c - L'0'); }
				visual.frame = atlas_frame(one_based);
				frame_bound = visual.frame.has_value();
			}
			if(!node.progress_binding.empty())
				if(const auto text = bound(node.progress_binding); text && !text->empty())
					visual.progress = std::clamp(float(std::wcstod(std::wstring(*text).c_str(), nullptr)), 0.f, 1.f);
			if(!node.tint_binding.empty())
				if(const auto text = bound(node.tint_binding); text && !text->empty()) {
					unsigned r = 255, g = 255, b = 255;
					if(std::swscanf(std::wstring(*text).c_str(), L"%u,%u,%u", &r, &g, &b) == 3)
						visual.tint = RGB(std::min(r, 255u), std::min(g, 255u), std::min(b, 255u));
				}
			if(!node.offset_binding.empty())
				if(const auto text = bound(node.offset_binding); text && !text->empty()) {
					int dx = 0, dy = 0;
					if(std::swscanf(std::wstring(*text).c_str(), L"%d,%d", &dx, &dy) == 2) visual.offset = std::pair{dx, dy};
				}
			if(!node.pie_binding.empty())
				if(const auto text = bound(node.pie_binding); text && !text->empty()) {
					// "percent:r,g,b;percent:r,g,b", optionally led by "@turns;" for where the first slice starts
					std::wstring spec(*text);
					wchar_t const* at = spec.c_str();
					if(*at == L'@') {
						wchar_t* stop = nullptr;
						visual.pie_start = std::wcstod(at + 1, &stop);
						at = *stop == L';' ? stop + 1 : stop;
					}
					while(*at) {
						wchar_t* stop = nullptr;
						const double share = std::wcstod(at, &stop);
						if(stop == at || *stop != L':') break;
						at = stop + 1;
						unsigned channel[3]{};
						for(int c = 0; c < 3; ++c) {
							channel[c] = unsigned(std::wcstoul(at, &stop, 10));
							at = stop;
							if(*at == L',') ++at;
						}
						visual.pie.emplace_back(share, RGB(channel[0], channel[1], channel[2]));
						if(*at == L';') ++at;
						else break;
					}
				}
			visual.visible = holds(node.condition) && sprite_bound && country_bound && frame_bound &&
				!collapsed_widgets.contains(control.widget);
			// Data-driven availability: disabled widgets draw dimmed and do not act, but still explain themselves.
			if(!node.enabled_condition.empty()) visual.enabled = holds(node.enabled_condition);
			// Responsive subtrees: viewport extent in layout units at the current DPI.
			if(node.min_viewport_x && out.width * 96 < node.min_viewport_x * int(layout_dpi)) visual.visible = false;
			if(node.min_viewport_y && out.height * 96 < node.min_viewport_y * int(layout_dpi)) visual.visible = false;
			if(node.max_viewport_x && out.width * 96 > node.max_viewport_x * int(layout_dpi)) visual.visible = false;
			if(node.max_viewport_y && out.height * 96 > node.max_viewport_y * int(layout_dpi)) visual.visible = false;
			if(node.binding == "province_religion_icon" || node.binding == "province_goods_icon") visual.visible = visual.visible && visual.frame;
			return visual;
		};
		const preview_ui_rect surface{0, 0, out.width, out.height};
		const auto& root = campaign_layout->widgets[active_root()];
		const float zoom = float(layout_dpi) / 96.f;
		auto host = place_widget(root, {surface, surface}, zoom,
			root.width ? root.width : int(surface.width() / zoom), root.height ? root.height : int(surface.height() / zoom));
		host.clip = intersect(host.clip, host.bounds);
		campaign_scroll_regions.clear();
		if(host.clip.empty()) return;
		if(!uses_docked_layout()) {
			campaign_surfaces.push_back(native_rect(host.clip));
			campaign_opaque.push_back(campaign_surfaces.back());
			paint_backdrop(out, artwork(root.backdrop), native_rect(host.bounds), campaign_surfaces.back(), RGB(42, 34, 27), zoom);
		}
		paint_widgets(out, campaign_layout, active_root(), campaign_controls, host, zoom, {}, targets, present, text, ink);
		// Font audit: every on-screen control's tooltip, bindings filled in, must be drawable in vic_18.
		if(font_audit_enabled())
			if(const auto* audit_font = installed_font("vic_18"))
				for(auto const& region : targets) {
					const auto source = std::ranges::find(campaign_controls, region.token, &authored_control::target);
					if(source == campaign_controls.end() || campaign_tooltips[source->widget].empty()) continue;
					const auto help = expand_bindings(campaign_tooltips[source->widget], values);
					if(!audit_font->wrap(help, 1 << 20)) font_audit_note("tooltip", campaign_layout->widgets[source->widget].name, help);
				}
		if(tooltip) {
			const auto source = std::ranges::find(campaign_controls, hovered, &authored_control::target);
			const bool alert_tip = hovered.action == preview_ui_action::alert && hovered.argument < alert_tooltips.size();
			if(source != campaign_controls.end() || alert_tip) {
				const auto help = alert_tip ? alert_tooltips[hovered.argument] : expand_bindings(campaign_tooltips[source->widget], values);
				auto const& hit_list = alert_tip ? alert_hits : targets;
				const auto region = std::ranges::find(hit_list, hovered, &ui::target_region<preview_ui_target>::token);
				if(!help.empty() && region != hit_list.end() && !eu4_tooltip_art.rgba.empty() && eu4_tooltip_max_width > 2 * eu4_tooltip_border) {
					// EU4's tooltip box: the text in the ToolTip font, wrapped at maxWidth less both borders, the box as wide
					// as its widest line plus the borders and its texture sliced by the border; wrapped at maxWidth less four borders. A colour code holds across
					// line breaks until §! (each drawn line starts again with the colour in force).
					const auto* font = installed_font(eu4_tooltip_font);
					const std::function<std::optional<COLORREF>(wchar_t)> codes = [&](wchar_t code) -> std::optional<COLORREF> {
						const auto font_colors = font_text_colors.find(eu4_tooltip_font);
						if(font_colors != font_text_colors.end())
							if(const auto found = font_colors->second.find(code); found != font_colors->second.end()) return found->second;
						if(const auto found = text_colors.find(code); found != text_colors.end()) return found->second;
						return std::nullopt;
					};
					if(font) {
						const int pixels = scale(font->line_height), border = scale(eu4_tooltip_border);
						// The wrap width: maxWidth less the border twice on each side. Inferred from 02_tooltip_treasury, where a
						// 323-pixel line stays whole and a 335-pixel one breaks (400 - 4 x 18 = 328).
						const int limit = font->line_height > 0 ? eu4_tooltip_max_width - 4 * eu4_tooltip_border : 0;
						const auto plain_width = [&](std::wstring_view coded) {
							std::wstring plain;
							for(size_t k = 0; k < coded.size(); ++k) {
								if(coded[k] == L'\u00a7') { ++k; continue; }
								plain += coded[k];
							}
							return font->measure(font->with_icons(plain));
						};
						std::vector<std::wstring> lines;
						wchar_t colour_code = 0;
						int widest = 0;
						const auto track = [&](std::wstring_view coded) {
							for(size_t k = 0; k + 1 < coded.size(); ++k)
								if(coded[k] == L'\u00a7') { colour_code = coded[k + 1] == L'!' ? 0 : coded[k + 1]; ++k; }
						};
						size_t para_start = 0;
						while(para_start <= help.size()) {
							size_t para_end = help.find(L'\n', para_start);
							if(para_end == help.npos) para_end = help.size();
							std::wstring_view paragraph(help.data() + para_start, para_end - para_start);
							if(!paragraph.empty() && paragraph.back() == L'\r') paragraph.remove_suffix(1);
							std::wstring line = colour_code ? std::wstring(L"\u00a7") + colour_code : std::wstring{};
							bool filled = false;
							size_t at = 0;
							while(at <= paragraph.size()) {
								auto space = paragraph.find(L' ', at);
								if(space == paragraph.npos) space = paragraph.size();
								const auto word = paragraph.substr(at, space - at);
								at = space + 1;
								if(word.empty() && space < paragraph.size()) continue;
								if(word.empty()) break;
								const auto joined = filled ? line + L" " + std::wstring(word) : line + std::wstring(word);
								if(!filled || plain_width(joined) < limit) { line = joined; filled = true; }
								else {
									widest = std::max(widest, plain_width(line));
									lines.push_back(std::move(line));
									line = colour_code ? std::wstring(L"\u00a7") + colour_code : std::wstring{};
									line += word;
								}
								track(word);
							}
							widest = std::max(widest, plain_width(line));
							lines.push_back(std::move(line));
							if(para_end >= help.size()) break;
							para_start = para_end + 1;
						}
						const int width = std::min(host.clip.width(), MulDiv(std::max(widest, 0), pixels, font->line_height) + 2 * border);
						// The box is 2 px shorter than its lines and both borders: measured on 02_tooltip_treasury (16 lines, frame
						// 57-370) and 08_icon_hover (5 lines, frame 828-943), both lines x 18 + 26 between the frame rows.
						const int height = std::min(host.clip.height(), int(lines.size()) * pixels + 2 * border - scale(2));
						int top = region->area.bottom + scale(5);
						if(top + height > host.clip.bottom) top = region->area.top - scale(5) - height;
						top = std::clamp(top, host.clip.top, std::max(host.clip.top, host.clip.bottom - height));
						const int left = std::clamp(region->area.left, host.clip.left, std::max(host.clip.left, host.clip.right - width));
						const RECT box{left, top, left + width, top + height};
						campaign_surfaces.push_back(box);
						campaign_opaque.push_back(box);
						out.blit(eu4_tooltip_art, box, 255, &box, 0, float(scale(1000)) / 1000.f);
						int y = box.top + border;
						for(auto const& line : lines) {
							if(y >= box.bottom - border) break;
							if(!line.empty()) font->draw(out, line, {box.left + border, y, box.right, y + pixels}, pixels, ui::alignment::left, ink, false, &codes);
							y += pixels;
						}
						goto tooltip_done;
					}
				}
				if(!alert_tip && !help.empty() && region != targets.end()) {
					const auto& node = campaign_layout->widgets[source->widget];
					const auto body = present(*source);
					// Tooltip-only icons explain themselves in the body; titles belong to labelled controls.
					const std::wstring_view title = tooltip_only(source->target) ? std::wstring_view{} : body.text;
					const auto* icon = title.empty() ? nullptr : artwork(node.sprite);
					const int width = std::min(host.clip.width(), scale(300));
					const int inset = scale(12);
					const auto* body_font = installed_font("vic_18");
					const auto* title_font = installed_font("vic_22");
					if(!title_font) title_font = body_font;
					const int body_pixels = body_font ? scale(body_font->line_height) : 0;
					int body_height = body_font ? body_font->wrapped_height(help, width - 2 * inset, body_pixels) : -1;
					if(body_height < 0) {
						RECT measured{0, 0, std::max(1, width - 2 * inset), 0};
						DrawTextW(out.dc, help.data(), int(help.size()), &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
						body_height = int(measured.bottom);
					}
					const int heading = title.empty() ? scale(8) : scale(30);
					const int height = std::min(host.clip.height(), heading + body_height + scale(10));
					// Prefer below the control; flip above when the window edge is in the way.
					int top = region->area.bottom + scale(5);
					if(top + height > host.clip.bottom) top = region->area.top - scale(5) - height;
					top = std::clamp(top, host.clip.top, std::max(host.clip.top, host.clip.bottom - height));
					const int left = std::clamp(region->area.left, host.clip.left, std::max(host.clip.left, host.clip.right - width));
					const RECT box{left, top, left + width, top + height};
					campaign_surfaces.push_back(box);
					campaign_opaque.push_back(box);
					paint_backdrop(out, artwork("SandboxFloaterBackground"), box, box, RGB(40, 30, 22), zoom);
					int x = box.left + inset;
					if(icon) {
						out.contain(*icon, {x, box.top + scale(9), x + scale(20), box.top + scale(29)}, 255);
						x += scale(25);
					}
					if(!title.empty()) {
						const RECT title_box{x, box.top + scale(5), box.right - scale(10), box.top + scale(28)};
						if(!title_font || !title_font->draw(out, title, title_box, scale(title_font->line_height), ui::alignment::left,
								RGB(237, 207, 146), true))
						{
							font_audit_note("fallback", "tooltip title", title);
							text(title, title_box, RGB(237, 207, 146), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
						}
					}
					const RECT body_box{box.left + inset, box.top + heading, box.right - inset, box.bottom - scale(4)};
					if(!body_font || !body_font->draw_lines(out, help, body_box, body_pixels, ui::alignment::left, ink, false)) {
						font_audit_note("fallback", "tooltip", help);
						text(help, body_box, ink, DT_WORDBREAK);
					}
				}
			}
		}
		tooltip_done:
		for(auto rect : campaign_opaque) out.make_opaque(rect);
	}

	int scale(int n) const { return MulDiv(n, int(layout_dpi), 96); }
	int surface_width() const {
		if(!authored() || !uses_docked_layout()) return panel_width;
		const auto& root = campaign_layout->widgets[active_root()];
		return root.width ? std::min(scale(root.width), window_width) : window_width;
	}
	int list_top() const { return scale(panel_height < scale(690) ? 339 : 356); }
	int row_height() const { return scale(30); }
	int row_capacity() const {
		return std::max(0, (panel_height - list_top() - scale(58)) / row_height());
	}
	int final_first_row() const { return std::max(0, int(rows.size()) - row_capacity()); }

	void reveal(unsigned country) {
		const auto position = std::find(rows.begin(), rows.end(), country);
		if(position == rows.end()) return;
		const int row = int(position - rows.begin());
		if(row < first_row || row >= first_row + row_capacity())
			first_row = std::clamp(row - row_capacity() / 2, 0, final_first_row());
	}

	void rasterize(preview_catalog const& catalog, unsigned country, uint16_t province, bool terrain, bool terrain_available, bool running) {
		std::optional<preview_clock_profile> step(std::in_place, "ui: canvas");
		canvas out(surface_width(), panel_height, authored());
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate Mercator UI surface");
		const COLORREF ink = RGB(235, 231, 217), accent = RGB(221, 189, 121), mute = RGB(163, 180, 187);
		const COLORREF panel = RGB(23, 34, 43), card = RGB(33, 48, 57), line = RGB(53, 69, 76);
		const int margin = scale(22), right = panel_width - margin, mid = panel_width / 2;
		const auto area = [&](int top, int bottom) { return RECT{margin, scale(top), right, scale(bottom)}; };
		campaign_surfaces.clear();
		campaign_opaque.clear();
		campaign_floating.clear();
		// Only the drawn country rail has a backdrop; EU4's authored lobby and menu float their art over the map.
		if(!campaign_country && !in_main_menu() && !lobby_root) {
			out.fill({0, 0, panel_width, panel_height}, panel);
			out.fill({panel_width - 1, 0, panel_width, panel_height}, line);
		}
		const auto body = CreateFontW(-scale(campaign_country ? 13 : 15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, original_body_face);
		const auto title = CreateFontW(-scale(campaign_country ? 18 : 33), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, original_heading_face);
		const auto old_font = SelectObject(out.dc, body);
		SetBkMode(out.dc, TRANSPARENT);
		const auto text = [&](std::wstring_view value, RECT rect, COLORREF color,
				UINT format = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, bool heading = false) {
			if(!(format & DT_WORDBREAK) && draw_installed_line(out, value, rect, color, format, heading)) return;
			font_audit_note("fallback", "panel", value);
			const auto previous = heading && title ? SelectObject(out.dc, title) : nullptr;
			SetTextColor(out.dc, color);
			DrawTextW(out.dc, value.data(), int(value.size()), &rect, format | DT_NOPREFIX);
			if(previous) SelectObject(out.dc, previous);
		};
		targets.clear();
		const auto button = [&](std::wstring_view label, RECT rect, preview_ui_action action, bool enabled = true) {
			const preview_ui_target target{action};
			if(action != preview_ui_action::campaign)
				out.fill(rect, enabled && (hovered == target || focused == target) ? line : card);
			text(label, rect, enabled ? ink : mute, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			if(enabled || action == preview_ui_action::campaign) targets.push_back({logical_rect(rect), target, enabled});
		};
		if(country && flag_country != country) {
			auto const& path = catalog.countries.at(country).flag;
			flag = path.empty() ? image{} : load_tga(catalog.asset(path));
			flag_country = country;
		}
		step.reset();
		step.emplace("ui: paint panel");
		if(authored()) {
			paint_campaign_panel(out, catalog, country, campaign_country ? province : 0, terrain, terrain_available, running, text,
				RGB(245, 228, 194));
		} else {
		SelectObject(out.dc, title);
		text(L"Mercator", area(14, 63), ink);
		SelectObject(out.dc, body);
		text(L"Choose a country", area(62, 84), accent);
		button(L"Fit world", {margin, scale(90), mid - scale(4), scale(119)}, preview_ui_action::fit);
		button(terrain ? L"Political map" : L"Terrain map", {mid + scale(4), scale(90), right, scale(119)},
			preview_ui_action::terrain, terrain_available);

		const auto& entry = catalog.countries.at(country);
		const bool compact = panel_height < scale(690);
		if(country) {
			out.fill(area(132, compact ? 289 : 303), card);

			const auto inset = margin + scale(11), name_left = inset + scale(flag.rgba.empty() ? 0 : 53);
			out.contain(flag, {inset, scale(138), inset + scale(42), scale(178)}, 255);
			text(entry.name, {name_left, scale(137), right - scale(8), scale(160)}, ink);
			text(simple_fs::utf8_to_native(entry.tag), {name_left, scale(159), right - scale(8), scale(175)}, accent);
			std::wstring facts = std::to_wstring(entry.owned) + L" provinces · " +
				std::to_wstring(entry.total_development) + L" development";
			if(!development_icon.rgba.empty()) out.blit(development_icon, {inset, scale(181), inset + scale(15), scale(196)});
			text(facts, {inset + scale(development_icon.rgba.empty() ? 0 : 20), scale(177), right - scale(8), scale(202)}, ink);
			if(entry.capital && entry.capital < catalog.names.size())
				text(L"Capital · " + catalog.province_name(entry.capital), {inset, scale(200), right - scale(8), scale(221)}, ink);
			text(entry.profile, {inset, scale(223), right - scale(9), scale(compact ? 287 : 299)}, mute, DT_WORDBREAK);
		} else {
			text(L"Select on the map or in the country list.", area(132, 170), mute);
		}
		if(province && province < catalog.names.size())
			text(L"Province · " + catalog.province_name(province), area(compact ? 291 : 305, compact ? 313 : 329), mute);
		text(L"Countries", area(compact ? 314 : 330, compact ? 338 : 355), accent);
		first_row = std::clamp(first_row, 0, final_first_row());
		for(int row = 0; row < row_capacity() && row + first_row < int(rows.size()); ++row) {
			const auto id = rows[row + first_row];
			const auto& candidate = catalog.countries[id];
			const preview_ui_target target{preview_ui_action::country, id};
			const int top = list_top() + row * row_height();
			const RECT bounds{margin, top, right, top + row_height() - 1};
			out.fill(bounds, id == country || (hovered == target || focused == target) ? line : card);
			out.fill({margin, top, margin + scale(3), bounds.bottom}, candidate.color & 0xffffff);
			text(candidate.label, {margin + scale(12), top, right - scale(8), bounds.bottom}, ink);
			targets.push_back({logical_rect(bounds), target});
		}
		const RECT campaign{mid - scale(116), panel_height - scale(46), mid + scale(116), panel_height - scale(12)};
		out.contain(campaign_button, campaign, country ? 255 : 137);
		button(L"Enter campaign preview", campaign, preview_ui_action::campaign, country != 0);
		if(tooltip && hovered.action == preview_ui_action::campaign) {
			const RECT tip{margin, campaign.top - scale(45), right, campaign.top - scale(5)};
			out.fill(tip, RGB(10, 18, 24));
						text(country ? L"Open the historical world with the calendar paused." : L"Choose a country to enter the preview.",
				tip, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		}
		}
		SelectObject(out.dc, old_font);
		if(body) DeleteObject(body);
		if(title) DeleteObject(title);
		GdiFlush();
		step.reset();
		step.emplace("ui: alpha and upload");
		if(authored()) {
			campaign_alpha.assign(size_t(out.width) * out.height, 0);
			campaign_alpha_width = out.width;
			for(auto const& rect : campaign_floating)
				for(int y = std::max(0L, rect.top); y < std::min(long(out.height), rect.bottom); ++y)
					for(int x = std::max(0L, rect.left); x < std::min(long(out.width), rect.right); ++x)
						campaign_alpha[size_t(y) * out.width + x] = out.pixels[4 * (size_t(y) * out.width + x) + 3];
		}
		glBindTexture(GL_TEXTURE_2D, texture);
		if(!authored() || uploaded_width != out.width || uploaded_height != out.height) {
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, out.width, out.height, 0, GL_BGRA, GL_UNSIGNED_BYTE,
				authored() ? nullptr : out.pixels);
			uploaded_width = out.width;
			uploaded_height = out.height;
		}
		if(authored()) {
			GLint old_row_length = 0;
			glGetIntegerv(GL_UNPACK_ROW_LENGTH, &old_row_length);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, out.width);
			for(auto const& rect : campaign_surfaces) {
				const auto* first = out.pixels + 4 * (size_t(rect.top) * out.width + rect.left);
				glTexSubImage2D(GL_TEXTURE_2D, 0, rect.left, rect.top, rect.right - rect.left,
					rect.bottom - rect.top, GL_BGRA, GL_UNSIGNED_BYTE, first);
			}
			glPixelStorei(GL_UNPACK_ROW_LENGTH, old_row_length);
		}
	}

public:
	int selected_army = -1; // the army the troop panel shows (index into the catalog's armies)
	int siege_closed_army = -1; // the army whose siege view was closed (siege_view_close); its panel button reopens it
	// The reorganize window (reorg_window_main.gui): its two units, the right one -1 while it is a new unit not yet made.
	bool reorg_open = false;
	int reorg_left = -1, reorg_right = -1;
	unsigned selected_count = 1; // armies in the selection (a drag box can select several)
	std::vector<int> selected_list; // their indices, when a drag box selected several
	// The peace window (EU4's peace_view, simplified): the country the player is offering peace to; 0 when closed.
	unsigned peace_target = 0;
	// The idea group selection list (EU4's idea group picker): open while choosing a group for the next slot.
	bool idea_select_open = false;
	int policy_select_category = -1; // the policy picker's category (0 adm, 1 dip, 2 mil), -1 while closed
	std::vector<uint16_t> policy_select_rows; // catalog.policies indices it lists
	int leader_select_army = -1; // the army whose leader picker is open, -1 while closed
	std::vector<int> leader_select_rows; // the player's leaders (catalog.management indices) that fit that unit
	std::array<std::wstring, 4> court_texts; // owned storage for the court page's advisor and consort lines
	unsigned court_pool_country = 0; // the country whose advisor pool the court page lists (the player's)
	// The build list (buildings the player may start in the selected province); open after clicking a free slot.
	bool build_open = false;
	bool reform_open = false;
	// The province view's area tab (EU4's state_window) and its trade company investment slots: slot s (1-based, the
	// `invest` action's argument) holds trade_investments[investment_slots[s - 1]], categories in file order, 3 each.
	bool area_view_open = false;
	std::vector<size_t> investment_slots;
	std::vector<uint16_t> state_province_rows; // the area view's provinces_listbox: the area's land provinces
	unsigned state_sort_column = 0; bool state_sort_descending = false; // its sort header (0: none)
	// The diplomacy view's opinion list headers (sort_name 1, sort_opinion 2); the same header again flips the direction.
	// Which opinion sort_opinion orders by is not traced: the first column, the other country's opinion of the viewed one.
	unsigned diplomacy_sort_column = 1; bool diplomacy_sort_descending = false;
	std::vector<std::pair<std::string, bool>> reform_rows; // the next level's reforms and whether each can be enacted
	// The reform view's rows: a level heading (its name and the reform taken) or one of the next level's reforms.
	// One row per reform level (EU4's gov_view_reform_level_entry): its name, the reform taken (or the prompt), that
	// reform's effect, and up to eight reform icons: the one taken for a past level, the options for the next level.
	// A reform's effect text for the reform view: localisation placeholders such as [Country.GetNobilityName] become
	// the word between Get and Name (Nobility), and at most `lines` lines are kept (an ellipsis marks the cut).
	static std::wstring reform_effect_lines(std::wstring text, size_t lines) {
		for(size_t open = text.find(L'['); open != std::wstring::npos; open = text.find(L'[', open + 1)) {
			const size_t close = text.find(L']', open);
			if(close == std::wstring::npos) break;
			const auto inner = std::wstring_view(text).substr(open + 1, close - open - 1);
			const size_t get = inner.rfind(L"Get"), name = inner.rfind(L"Name");
			if(get == std::wstring_view::npos || name == std::wstring_view::npos || name <= get + 3) continue;
			text.replace(open, close - open + 1, std::wstring(inner.substr(get + 3, name - get - 3)));
		}
		std::erase(text, L'\r'); // the effect lines are joined with \r\n; the installed font has no glyph for \r
		size_t at = 0;
		for(size_t k = 0; k < lines; ++k) {
			at = text.find(L'\n', at);
			if(at == std::wstring::npos) return text;
			if(k + 1 < lines) ++at;
		}
		return text.substr(0, at) + L" ...";
	}
	struct reform_view_icon { std::wstring sprite, tooltip; bool enabled = false, taken = false; };
	struct reform_view_row { bool heading = false; std::wstring label, value, tooltip, description; unsigned option = 0; std::vector<reform_view_icon> icons;
		std::vector<std::pair<std::wstring, std::wstring>> modifiers; int height = 0; };
	std::vector<reform_view_row> reform_view_rows;
	std::vector<uint16_t> build_rows; // catalog.building_defs indices
	// The province window's great project rows (list "great_projects"): each project's row_gp_* fields.
	std::vector<std::vector<std::pair<std::string, std::wstring>>> great_project_rows;
	struct war_icon_row { unsigned enemy = 0; int score = 0; std::string enthusiasm; std::wstring tip; };
	std::vector<war_icon_row> war_icon_rows;
	// waroverview.gui's waroverview window, opened by a war icon: the war with this enemy war leader (0: closed). Its two
	// country lists (us, them; waroverview_countryItem rows filled by FUN_14148b710), each row's values as shown.
	unsigned war_overview_enemy = 0;
	// countrydiplomacyview.gui's DeclareWarDialog: the country war would be declared on (0: closed), the casus belli picked
	// (empty: No Casus Belli; declare_war_cb_set false until the player picks, when the first held one is preselected),
	// and the lists as shown.
	unsigned declare_war_target = 0;
	std::string declare_war_cb;
	bool declare_war_cb_set = false;
	std::vector<std::string> declare_war_cbs;
	std::vector<unsigned> declare_war_allies, declare_war_enemies;
	void open_declare_war(unsigned target) { declare_war_target = target; declare_war_cb.clear(); declare_war_cb_set = false; invalidate(); }
	struct war_overview_row { unsigned country = 0; bool leader = false; std::wstring enthusiasm, exhaustion, stability, economy; };
	// parliament.gui's parliament_window (eu4_preview_parliament.hpp): open, its select_new_issue_window open, and the
	// rows as shown (seats_listbox: the seats' provinces; the issue list: catalog.parliament_issues keys).
	bool parliament_open = false, parliament_choosing = false;
	std::vector<uint16_t> parliament_seat_rows;
	std::vector<std::string> parliament_issue_rows;
	std::array<std::vector<war_overview_row>, 2> war_overview_rows;
	uint16_t build_province = 0; // the province the build list is for
	std::vector<uint16_t> idea_select_rows; // catalog.idea_groups indices the player may choose
	std::array<std::vector<uint16_t>, 3> idea_select_by_category;
	std::vector<uint16_t> const& idea_select_category(std::string_view list) const {
		return idea_select_by_category[list.ends_with("dip") ? 1 : list.ends_with("mil") ? 2 : 0];
	}
	std::vector<size_t> event_option_indices; // the event's option index for each row
	// The shown event's index in catalog.seat_events when this interface is a secondary seat (not catalog.player);
	// SIZE_MAX: the primary's pending_events.
	size_t event_seat_index = SIZE_MAX;
	// NewColonialCountryPopup: the colonial nation it is for (0: closed), the name being typed (filled with the region's
	// suggested name when it opens) and the texts its bindings show.
	unsigned colonial_popup_nation = 0;
	std::wstring colonial_name_edit;
	std::array<std::wstring, 12> colonial_popup_texts;
	bool colonial_popup_open() const { return colonial_popup_nation != 0; }
	bool message_popup_shown = false; // a DefaultPopup message is open for the campaign country
	std::array<std::wstring, 12> message_popup_texts;
	// messagesettings.gui MessageSettingWindow, opened by the popup's Settings button for the popup's message type: the
	// edited log, popup, onmap, pause and icon settings (applied by OK) and the texts the UI values refer to.
	std::string message_settings_type;
	std::array<bool, 5> message_settings_edit{};
	std::array<std::wstring, 12> message_settings_texts; // header, Line1 .. Line6, CenterOK, AgreeButton, DeclineButton (the UI values refer to them)
	// great_powers.gui's great_powers window, opened by the top bar's great_power_button.
	bool great_powers_open = false;
	std::array<std::wstring, 4> great_powers_texts; // title, hegemons label, close, name header (the UI values refer to them)
	// The window's rows (FUN_141153450): each country on the great-power list (gamestate +0x1e58 +0x10), then the player when
	// not on it.
	std::vector<unsigned> great_power_rows(preview_catalog const& from) const {
		std::vector<unsigned> listed(from.great_powers.begin(), from.great_powers.end());
		const unsigned player = playing_country();
		if(player && player < from.countries.size() && std::ranges::find(listed, player) == listed.end()) listed.push_back(player);
		return listed;
	}
	int event_year = 1444; // the year triggers are evaluated in (set by the monthly tick)
	std::vector<uint16_t> peace_selected; // the provinces ticked in the peace window
	std::vector<uint16_t> peace_row_provinces; // the window's rows: the enemy leader's provinces, dearest first
	unsigned peace_gold_steps = 0; // loans of gold demanded
	bool peace_suggest_pending = false; // fill the selection with the suggestion when the window next draws
	std::wstring recruit_message; // the last recruitment's result, shown in the recruit chooser
	std::wstring diplomacy_message; // the answer to the last diplomatic action, shown in the diplomacy view until it changes country
	bool shadows_on = true; // the graphics setting the settings window's Shadows checkbox shows (preview_graphics_settings)
	uint16_t merchant_node = 0; // the node whose send_merchant_window is open (0: closed)
	// A trade node's localised name, as the trade page's rows show it: its location province's node label.
	static std::wstring trade_node_display(preview_catalog const& catalog, uint16_t n) {
		if(n < catalog.trade_node_location.size())
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
				if(catalog.province_profiles[p].original_id == catalog.trade_node_location[n]) {
					const auto label = catalog.province_profiles[p].trade_node;
					if(label && label < catalog.province_labels.size()) return catalog.province_labels[label];
					break;
				}
		return n < catalog.trade_node_names.size() ? catalog.trade_node_names[n] : std::wstring(L"?");
	}
	std::wstring merchant_message; // the last merchant command's refusal, shown in that window
	bool active = false;
	preview_ui_target pressed{};
	bool tracking_press = false;

	template<class Dds>
	void initialize(preview_catalog const& catalog, Dds load_dds) {
		sound_catalog = &catalog;
		for(unsigned id = 1; id < catalog.countries.size(); ++id)
			if(catalog.countries[id].owned) rows.push_back(id);
		std::ranges::sort(rows, [&](unsigned lhs, unsigned rhs) {
			return catalog.countries[lhs].label < catalog.countries[rhs].label;
		});
		installed_date_font = date_font.load(catalog, catalog.ui_date_font, load_dds);
		if(installed_date_font) { date_font.attach_coin(font_coin(catalog, load_dds)); date_font.text_icon = &text_icon_lookup; }
		// Font audit: every name and text the interface can show, checked against vic_18's glyphs.
		if(font_audit_enabled() && installed_date_font) {
			const auto check = [&](std::string_view where, std::wstring_view value) {
				if(!value.empty() && !date_font.wrap(value, 1 << 20)) font_audit_note("glyph", where, value);
			};
			for(auto const& name : catalog.names) check("province name", name);
			for(auto const& set : catalog.province_name_sets)
				for(auto const& [original, name] : set) check("owner province name", name);
			for(auto const& label : catalog.province_labels) check("province label", label);
			for(auto const& country : catalog.countries) {
				for(auto const* value : {&country.name, &country.ruler, &country.heir, &country.ruler_dynasty, &country.heir_dynasty,
						&country.government, &country.religion, &country.culture, &country.national_ideas, &country.traditions,
						&country.ambition, &country.religion_group})
					check(country.tag, *value);
				for(auto const& idea : country.ideas) { check(country.tag, idea.name); check(country.tag, idea.effect); }
				for(auto const& mission : country.missions) { check(country.tag, mission.name); check(country.tag, mission.required); }
				for(auto const& [index, type] : country.subjects) check(country.tag, type);
			}
			for(auto const& tree : catalog.technologies) for(auto const& level : tree) check("technology", level.name);
			for(auto const& records : catalog.management) {
				for(auto const* list : {&records.relations, &records.wars, &records.leaders}) for(auto const& line : *list) check("records", line);
				check("records", records.government);
			}
		}
		// Data may name a sprite definition (GFX_...) or an installed texture path (gfx/...), as EU4's
		// event modifier pictures are plain textures without a sprite definition.
		load_named_sprite = [this, &catalog, load_dds](std::string const& name) {
			if(name.find('/') == name.npos) {
				load_authored_image(catalog, name, load_dds);
				return;
			}
			if(name.find("..") != name.npos || name.front() == '/' || name.find(':') != name.npos) return;
			auto bitmap = load_image({catalog.asset(name), 1}, load_dds);
			// EU4 takes a missing .tga from the .dds of the same name (standarddialogshield's shield_frame.tga).
			if(bitmap.rgba.empty() && name.ends_with(".tga")) bitmap = load_image({catalog.asset(name.substr(0, name.size() - 4) + ".dds"), 1}, load_dds);
			if(!bitmap.rgba.empty()) authored_images.emplace(name, std::move(bitmap));
		};
		campaign_button = load_image(catalog.ui_campaign_button, load_dds);
		development_icon = load_image({catalog.development_sprite}, load_dds);
		shield_types = catalog.interface_shields;
		for(auto name : {"GFX_status_message_window_bg", "SandboxFloaterBackground", "GFX_provinceview_foreign_bg_new"})
			load_authored_image(catalog, name, load_dds);
		if(std::ifstream core(catalog.asset(L"interface/core.gui")); core) {
			const std::string text((std::istreambuf_iterator<char>(core)), std::istreambuf_iterator<char>());
			for(size_t at = text.find("textBoxType"); at != text.npos; at = text.find("textBoxType", at + 11)) {
				const auto open = text.find('{', at);
				size_t close = open, depth = 0;
				for(; close < text.size(); ++close) {
					if(text[close] == '{') ++depth;
					else if(text[close] == '}' && --depth == 0) break;
				}
				if(open == text.npos || close >= text.size()) break;
				std::string block = text.substr(open, close - open);
				for(size_t c = block.find('#'); c != block.npos; c = block.find('#', c)) block.erase(c, block.find('\n', c) - c);
				const auto quoted = [&](std::string_view key) -> std::string {
					const auto k = block.find(key);
					if(k == block.npos) return {};
					const auto a = block.find('"', k), b = a == block.npos ? block.npos : block.find('"', a + 1);
					return b == block.npos ? std::string{} : block.substr(a + 1, b - a - 1);
				};
				const auto number = [&](std::string_view key, std::string_view inner = {}) {
					auto k = block.find(key);
					if(k != block.npos && !inner.empty()) k = block.find(inner, k);
					if(k == block.npos) return 0;
					const auto d = block.find_first_of("-0123456789", block.find('=', k));
					return d == block.npos ? 0 : std::atoi(block.c_str() + d);
				};
				if(quoted("name") != "ToolTip") continue;
				auto texture_file = quoted("textureFile");
				for(auto& ch : texture_file) if(ch == '\\') ch = '/';
				while(texture_file.find("//") != texture_file.npos) texture_file.erase(texture_file.find("//"), 1);
				if(!texture_file.empty() && texture_file.find("..") == texture_file.npos) {
					std::filesystem::path path(texture_file);
					eu4_tooltip_art = load_image({catalog.asset(path.wstring()), 1}, load_dds);
					if(eu4_tooltip_art.rgba.empty()) { path.replace_extension(L".dds"); eu4_tooltip_art = load_image({catalog.asset(path.wstring()), 1}, load_dds); }
				}
				if(const auto font = quoted("font"); !font.empty()) eu4_tooltip_font = font;
				eu4_tooltip_border = number("borderSize", "x");
				eu4_tooltip_max_width = number("maxWidth");
				eu4_tooltip_art.border_x = eu4_tooltip_art.border_y = eu4_tooltip_border;
				break;
			}
		}
		for(auto const& [name, material] : catalog.interface_sprites)
			if(name.starts_with("GFX_combat_terrain_") || name.starts_with("GFX_text_")) load_authored_image(catalog, name, load_dds);
		if(const auto found = catalog.interface_layouts.find("frontend"); found != catalog.interface_layouts.end())
			lobby_layout = &found->second;
		if(const auto found = catalog.interface_layouts.find("speed_controls"); found != catalog.interface_layouts.end()) {
			dashboard_layout = &found->second;
			dashboard_root = dashboard_layout->find(0, "speed_controls");
			constexpr std::array names{"icon_date_bg", "button_pause", "DateText", "button_speedup", "button_speeddown",
				"icon_score", "text_score", "text_score_rank", "button_nextsong", "button_timeline", "button_achievements",
				"button_outliner", "speed_indicator"};
			constexpr std::array actions{preview_ui_action::none, preview_ui_action::calendar, preview_ui_action::none,
				preview_ui_action::faster, preview_ui_action::slower, preview_ui_action::none, preview_ui_action::none,
				preview_ui_action::none, preview_ui_action::none, preview_ui_action::none, preview_ui_action::none,
				preview_ui_action::none, preview_ui_action::none};
			static_assert(names.size() == std::tuple_size_v<decltype(dashboard_controls)> && actions.size() == names.size());
			if(dashboard_root) {
				for(size_t i = 0; i < names.size(); ++i)
					dashboard_controls[i] = {dashboard_layout->find(dashboard_root, names[i]), actions[i]};
				load_widget_images(catalog, *dashboard_layout, dashboard_controls, load_dds);
			}
		}
		initialize_navigation(catalog, load_dds);
		if(const auto found = catalog.interface_layouts.find("mercator_campaign"); found != catalog.interface_layouts.end()) {
			campaign_layout = &found->second;
			campaign_root = campaign_layout->find(0, "mercator_campaign");
			lobby_root = campaign_layout->find(0, "mercator_lobby");
			main_menu_root = campaign_layout->find(0, "mercator_main_menu");
			if(campaign_root) {
				constexpr std::array actions{
										std::pair{"inspect", preview_ui_action::inspect}, std::pair{"inspect_owner", preview_ui_action::inspect_owner}, std::pair{"diplomacy_category", preview_ui_action::diplomacy_category}, std::pair{"recruit", preview_ui_action::recruit}, std::pair{"army_close", preview_ui_action::army_close}, std::pair{"assault", preview_ui_action::assault}, std::pair{"declare_war", preview_ui_action::declare_war}, std::pair{"boost_stability", preview_ui_action::boost_stability}, std::pair{"merchant", preview_ui_action::merchant}, std::pair{"protect_trade", preview_ui_action::protect_trade}, std::pair{"peace_send", preview_ui_action::peace_send}, std::pair{"peace_close", preview_ui_action::peace_close}, std::pair{"peace_toggle", preview_ui_action::peace_toggle}, std::pair{"peace_clear", preview_ui_action::peace_clear}, std::pair{"peace_suggest", preview_ui_action::peace_suggest}, std::pair{"peace_gold_more", preview_ui_action::peace_gold_more}, std::pair{"peace_gold_less", preview_ui_action::peace_gold_less}, std::pair{"take_loan", preview_ui_action::take_loan}, std::pair{"repay_loan", preview_ui_action::repay_loan}, std::pair{"repay_all_loans", preview_ui_action::repay_all_loans}, std::pair{"event_choose", preview_ui_action::event_choose}, std::pair{"research_tech", preview_ui_action::research_tech}, std::pair{"embrace_institution", preview_ui_action::embrace_institution}, std::pair{"make_core", preview_ui_action::make_core}, std::pair{"buy_development", preview_ui_action::buy_development}, std::pair{"idea_slot", preview_ui_action::idea_slot}, std::pair{"idea_choose", preview_ui_action::idea_choose}, std::pair{"idea_select_close", preview_ui_action::idea_select_close}, std::pair{"build_open", preview_ui_action::build_open}, std::pair{"build_choose", preview_ui_action::build_choose}, std::pair{"build_close", preview_ui_action::build_close}, std::pair{"advisor_hire", preview_ui_action::advisor_hire}, std::pair{"advisor_fire", preview_ui_action::advisor_fire}, std::pair{"reform_open", preview_ui_action::reform_open}, std::pair{"reform_choose", preview_ui_action::reform_choose}, std::pair{"reform_close", preview_ui_action::reform_close}, std::pair{"add_trade_company", preview_ui_action::add_trade_company}, std::pair{"area_view", preview_ui_action::area_view}, std::pair{"invest", preview_ui_action::invest}, std::pair{"make_state", preview_ui_action::make_state}, std::pair{"abandon_state", preview_ui_action::abandon_state}, std::pair{"send_missionary", preview_ui_action::send_missionary}, std::pair{"change_autonomy", preview_ui_action::change_autonomy}, std::pair{"state_sort", preview_ui_action::state_sort}, std::pair{"idea_abandon", preview_ui_action::idea_abandon}, std::pair{"building_demolish", preview_ui_action::building_demolish}, std::pair{"great_project_upgrade", preview_ui_action::great_project_upgrade}, std::pair{"great_project_boost", preview_ui_action::great_project_boost}, std::pair{"great_project_cancel", preview_ui_action::great_project_cancel}, std::pair{"war_icon", preview_ui_action::war_icon}, std::pair{"advisor_promote", preview_ui_action::advisor_promote}, std::pair{"root_out", preview_ui_action::root_out}, std::pair{"maintenance", preview_ui_action::maintenance}, std::pair{"diplomacy_sort", preview_ui_action::diplomacy_sort}, std::pair{"set_focus", preview_ui_action::set_focus}, std::pair{"diplomacy_tab", preview_ui_action::diplomacy_tab}, std::pair{"diplomatic_action", preview_ui_action::diplomatic_action}, std::pair{"toggle_shadows", preview_ui_action::toggle_shadows}, std::pair{"merchant_collect", preview_ui_action::merchant_collect}, std::pair{"merchant_transfer", preview_ui_action::merchant_transfer}, std::pair{"merchant_recall", preview_ui_action::merchant_recall}, std::pair{"merchant_cancel", preview_ui_action::merchant_cancel}, std::pair{"take_decision", preview_ui_action::take_decision}, std::pair{"reduce_war_exhaustion", preview_ui_action::reduce_war_exhaustion}, std::pair{"army_goto", preview_ui_action::army_goto}, std::pair{"army_next", preview_ui_action::army_next}, std::pair{"army_prev", preview_ui_action::army_prev}, std::pair{"army_disband", preview_ui_action::army_disband}, std::pair{"army_split", preview_ui_action::army_split}, std::pair{"army_detach_siege", preview_ui_action::army_detach_siege}, std::pair{"recruit_general", preview_ui_action::recruit_general}, std::pair{"policy_slot", preview_ui_action::policy_slot}, std::pair{"policy_choose", preview_ui_action::policy_choose}, std::pair{"policy_close", preview_ui_action::policy_close}, std::pair{"leader_open", preview_ui_action::leader_open}, std::pair{"leader_choose", preview_ui_action::leader_choose}, std::pair{"leader_none", preview_ui_action::leader_none}, std::pair{"leader_close", preview_ui_action::leader_close}, std::pair{"leader_dismiss", preview_ui_action::leader_dismiss}, std::pair{"leader_detach", preview_ui_action::leader_detach}, std::pair{"army_force_march", preview_ui_action::army_force_march}, std::pair{"army_consolidate", preview_ui_action::army_consolidate}, std::pair{"religion_send", preview_ui_action::religion_send}, std::pair{"army_scorch", preview_ui_action::army_scorch}, std::pair{"recruit_leader", preview_ui_action::recruit_leader}, std::pair{"culture_promote", preview_ui_action::culture_promote}, std::pair{"culture_demote", preview_ui_action::culture_demote}, std::pair{"culture_select", preview_ui_action::culture_select}, std::pair{"army_attach", preview_ui_action::army_attach}, std::pair{"army_allow_attach", preview_ui_action::army_allow_attach}, std::pair{"army_merge", preview_ui_action::army_merge}, std::pair{"reorg_open", preview_ui_action::reorg_open}, std::pair{"reorg_close", preview_ui_action::reorg_close}, std::pair{"reorg_move", preview_ui_action::reorg_move}, std::pair{"reorg_kind", preview_ui_action::reorg_kind}, std::pair{"reorg_select", preview_ui_action::reorg_select}, std::pair{"army_detach_damaged", preview_ui_action::army_detach_damaged}, std::pair{"monarch_general", preview_ui_action::monarch_general}, std::pair{"war_taxes", preview_ui_action::war_taxes}, std::pair{"debase_currency", preview_ui_action::debase_currency}, std::pair{"go_bankrupt", preview_ui_action::go_bankrupt}, std::pair{"siege_view_close", preview_ui_action::siege_view_close}, std::pair{"siege_view_toggle", preview_ui_action::siege_view_toggle}, std::pair{"mothball_all_forts", preview_ui_action::mothball_all_forts}, std::pair{"activate_all_forts", preview_ui_action::activate_all_forts}, std::pair{"promote_mercantilism", preview_ui_action::promote_mercantilism}, std::pair{"strengthen_government", preview_ui_action::strengthen_government}, std::pair{"upgrade_rank", preview_ui_action::upgrade_rank}, std::pair{"complete_mission", preview_ui_action::complete_mission}, std::pair{"send_colonist", preview_ui_action::send_colonist}, std::pair{"colonial_ok", preview_ui_action::colonial_ok}, std::pair{"colonial_type", preview_ui_action::colonial_type}, std::pair{"message_popup_ok", preview_ui_action::message_popup_ok}, std::pair{"message_popup_goto", preview_ui_action::message_popup_goto}, std::pair{"message_settings_open", preview_ui_action::message_settings_open}, std::pair{"message_settings_toggle", preview_ui_action::message_settings_toggle}, std::pair{"message_settings_ok", preview_ui_action::message_settings_ok}, std::pair{"message_settings_cancel", preview_ui_action::message_settings_cancel}, std::pair{"great_powers_open", preview_ui_action::great_powers_open}, std::pair{"great_powers_close", preview_ui_action::great_powers_close}, std::pair{"war_overview_close", preview_ui_action::war_overview_close}, std::pair{"war_overview_peace", preview_ui_action::war_overview_peace}, std::pair{"declare_war_cb", preview_ui_action::declare_war_cb}, std::pair{"declare_war_confirm", preview_ui_action::declare_war_confirm}, std::pair{"declare_war_cancel", preview_ui_action::declare_war_cancel}, std::pair{"parliament_open", preview_ui_action::parliament_open}, std::pair{"parliament_close", preview_ui_action::parliament_close}, std::pair{"parliament_start", preview_ui_action::parliament_start}, std::pair{"parliament_issue", preview_ui_action::parliament_issue}, std::pair{"parliament_back", preview_ui_action::parliament_back}, std::pair{"parliament_reset", preview_ui_action::parliament_reset}, std::pair{"parliament_bribe", preview_ui_action::parliament_bribe},
					std::pair{"map_modes", preview_ui_action::map_modes},
					std::pair{"terrain", preview_ui_action::terrain}, std::pair{"fit", preview_ui_action::fit},
					std::pair{"calendar", preview_ui_action::calendar}, std::pair{"back", preview_ui_action::back},
					std::pair{"close", preview_ui_action::close}, std::pair{"campaign", preview_ui_action::campaign},
					std::pair{"country", preview_ui_action::country}, std::pair{"quit", preview_ui_action::quit},
					std::pair{"map_mode", preview_ui_action::map_mode}, std::pair{"random_country", preview_ui_action::random_country}, std::pair{"single_player", preview_ui_action::single_player}, std::pair{"main_menu", preview_ui_action::main_menu}};
				campaign_labels.resize(campaign_layout->widgets.size());
				campaign_tooltips.resize(campaign_labels.size());
				constexpr std::array page_names{"inspector", "government", "diplomacy", "economy", "military", "technology", "ideas", "religion", "missions", "court", "subjects", "trade", "stability", "decisions", "estates"};
				static_assert(page_names.size() == management_page_labels.size());
				for(const auto authored_root : {campaign_root, lobby_root, main_menu_root}) for(uint32_t i = authored_root + 1;
						authored_root && i < campaign_layout->widgets[authored_root].subtree_end; ++i) {
					const auto& node = campaign_layout->widgets[i];
					if(node.start_collapsed) { start_collapsed_widgets.insert(i); collapsed_widgets.insert(i); }
					const auto action = std::ranges::find(actions, node.action, &std::pair<char const*, preview_ui_action>::first);
					if(node.action == "toggle") {
						// Collapses or restores the named widget's subtree (e.g. an optional side pane).
						campaign_controls.emplace_back(i, preview_ui_action::toggle, campaign_layout->find(authored_root, node.argument));
					} else if(node.action == "open_page") {
						const auto found_page = std::ranges::find(page_names, node.argument);
						campaign_controls.emplace_back(i, found_page == page_names.end() ? preview_ui_action::none : preview_ui_action::management,
							unsigned(found_page - page_names.begin()));
					} else if(action == actions.end() && !node.tooltip.empty()) {
						// A tooltip without an action makes the widget hoverable but not focusable or clickable.
						campaign_controls.emplace_back(i, preview_ui_action::tooltip, i);
					} else {
						// The authored argument goes with every command; "row" is filled in per list row when painted.
						campaign_controls.emplace_back(i, action == actions.end() ? preview_ui_action::none : action->second,
							preview_ui_command_argument(node.argument));
					}
					campaign_labels[i] = simple_fs::utf8_to_native(node.text);
					// A text or buttonText that is a localisation key shows its localised text, as EU4's gui does ("CULTURE").
					if(const auto localised = catalog.event_texts.find(node.text); localised != catalog.event_texts.end() && !localised->second.empty())
						campaign_labels[i] = localised->second;
					auto help = simple_fs::utf8_to_native(node.tooltip);
					for(size_t at = help.find(L"\\n"); at != help.npos; at = help.find(L"\\n", at + 2)) help.replace(at, 2, L"\r\n");
					campaign_tooltips[i] = std::move(help);
					if(node.font.empty() || node.font == "vic_18" || campaign_fonts.contains(node.font) ||
							node.font.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != node.font.npos) continue;
					bitmap_font selected_font;
					// EU4 names fonts in its bitmapfont definitions (interface/core.gfx: ToolTip_Font is garamond_16);
					// a name without one is the file name itself.
					if(font_aliases.empty()) {
						std::ifstream definitions(catalog.asset(L"interface/core.gfx"));
						std::string text((std::istreambuf_iterator<char>(definitions)), std::istreambuf_iterator<char>());
						for(size_t at = text.find("bitmapfont"); at != text.npos; at = text.find("bitmapfont", at + 10)) {
							const auto open = text.find('{', at), close = open == text.npos ? text.npos : text.find('}', open);
							if(close == text.npos) break;
							const std::string_view block(text.data() + open, close - open);
							const auto quoted = [&](std::string_view key) -> std::string {
								const auto k = block.find(key);
								if(k == block.npos) return {};
								const auto a = block.find('"', k), b = a == block.npos ? block.npos : block.find('"', a + 1);
								return b == block.npos ? std::string{} : std::string(block.substr(a + 1, b - a - 1));
							};
							if(auto name = quoted("name"), path = quoted("path"); !name.empty() && !path.empty())
								font_aliases.emplace(std::move(name), std::move(path));
						}
						if(font_aliases.empty()) font_aliases.emplace("", "");
						// EU4's textcolors (letter = { R G B }): the first block is global; a bitmapfont may carry its own, which
						// its text uses first (vic_18: G 44 171 50 against the global 0 255 0).
						const auto block_end = [&](size_t open) {
							int depth = 0;
							size_t close_at = open;
							for(; close_at < text.size(); ++close_at) { if(text[close_at] == '{') ++depth; else if(text[close_at] == '}' && --depth == 0) break; }
							return std::min(close_at, text.size());
						};
						const auto read_colors = [&](size_t from, size_t to, std::unordered_map<wchar_t, COLORREF>& into) {
							const auto at = text.find("textcolors", from);
							if(at == text.npos || at >= to) return;
							const auto open = text.find('{', at);
							if(open == text.npos || open >= to) return;
							const std::string_view block(text.data() + open + 1, block_end(open) - open - 1);
							for(size_t k = 0; k < block.size();) {
								const auto eol = block.find('\n', k);
								auto line = block.substr(k, eol == block.npos ? block.npos : eol - k);
								k = eol == block.npos ? block.size() : eol + 1;
								if(const auto hash = line.find('#'); hash != line.npos) line = line.substr(0, hash);
								const auto eq = line.find('='), lb = line.find('{'), rb = line.find('}');
								if(eq == line.npos || lb == line.npos || rb == line.npos || lb > rb) continue;
								const auto letter = line.find_first_not_of(" \t\r");
								if(letter == line.npos || letter >= eq) continue;
								int r = 0, g = 0, b = 0;
								if(std::sscanf(std::string(line.substr(lb + 1, rb - lb - 1)).c_str(), "%d %d %d", &r, &g, &b) == 3)
									into.emplace(wchar_t(line[letter]), RGB(r, g, b));
							}
						};
						read_colors(0, text.size(), text_colors);
						for(size_t at = text.find("bitmapfont"); at != text.npos; at = text.find("bitmapfont", at + 10)) {
							const auto open = text.find('{', at);
							if(open == text.npos) break;
							const auto close_at = block_end(open);
							const auto key = text.find("name", open);
							if(key == text.npos || key >= close_at) continue;
							const auto a = text.find('"', key), b = a == text.npos ? text.npos : text.find('"', a + 1);
							if(b == text.npos || b >= close_at) continue;
							std::unordered_map<wchar_t, COLORREF> own;
							read_colors(open, close_at, own);
							// The font's own colour (interface/core.gfx bitmapfont color = 0xAARRGGBB), its text's default ink.
							for(auto c = text.find("color", open); c != text.npos && c < close_at; c = text.find("color", c + 5)) {
								if(c > 0 && (std::isalnum(static_cast<unsigned char>(text[c - 1])) || text[c - 1] == '_')) continue;
								const auto eq = text.find('=', c), hex = text.find("0x", c);
								if(eq == text.npos || hex == text.npos || hex >= close_at || text.find('\n', c) < hex) continue;
								const auto argb = std::strtoul(text.c_str() + hex + 2, nullptr, 16);
								font_base_colors.emplace(text.substr(a + 1, b - a - 1), RGB((argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff));
								break;
							}
							if(!own.empty()) font_text_colors.emplace(text.substr(a + 1, b - a - 1), std::move(own));
						}
					}
					const auto alias = font_aliases.find(node.font);
					const auto font_file = alias != font_aliases.end() && !alias->second.empty()
						? std::filesystem::path(simple_fs::utf8_to_native(alias->second + ".fnt"))
						: std::filesystem::path(L"gfx/fonts") / (simple_fs::utf8_to_native(node.font) + L".fnt");
					if(selected_font.load(catalog, font_file, load_dds)) {
						selected_font.attach_coin(font_coin(catalog, load_dds));
						selected_font.text_icon = &text_icon_lookup;
						campaign_fonts.emplace(node.font, std::move(selected_font));
					}
				}
				// The unit counters' strength font (mapicons.gui unit_strength: Arial12, interface/core.gfx path gfx/fonts/Arial12),
				// which no campaign widget may name.
				// mapmode_list_window's titles and rows (minimappanel.gui: vic_22) likewise.
				// The trade map mode's node panels (mapicons.gui trade_mapicon: standard_18) too.
				for(std::string const name : {"Arial12", "vic_22", "standard_18"}) {
					if(campaign_fonts.contains(name)) continue;
					const auto alias = font_aliases.find(name);
					const auto font_file = alias != font_aliases.end() && !alias->second.empty()
						? std::filesystem::path(simple_fs::utf8_to_native(alias->second + ".fnt")) : std::filesystem::path(L"gfx/fonts/" + simple_fs::utf8_to_native(name) + L".fnt");
					bitmap_font extra_font;
					if(extra_font.load(catalog, font_file, load_dds)) {
						if(name == "standard_18") extra_font.attach_coin(font_coin(catalog, load_dds)); // the node panels' value
						campaign_fonts.emplace(name, std::move(extra_font));
					}
				}
				load_authored_image(catalog, campaign_layout->widgets[campaign_root].backdrop, load_dds);
				if(lobby_root) load_authored_image(catalog, campaign_layout->widgets[lobby_root].backdrop, load_dds);
				load_widget_images(catalog, *campaign_layout, campaign_controls, load_dds);
			}
		}
		program = ogl::create_program(R"(#version 330 core
uniform vec2 panel_extent;
out vec2 uv;
void main() {
	uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
	gl_Position = vec4(-1.0 + 2.0 * uv.x * panel_extent.x, 1.0 - 2.0 * uv.y * panel_extent.y, 0.0, 1.0);
}
)", R"(#version 330 core
uniform sampler2D panel;
uniform bool preserve_alpha;
in vec2 uv;
out vec4 color;
void main() {
	vec4 sample_color = texture(panel, uv);
	color = vec4(sample_color.rgb, preserve_alpha ? sample_color.a : 1.0);
}
)");
		if(!program) throw std::runtime_error("Cannot compile Mercator UI panel shader");
		panel_extent = glGetUniformLocation(program, "panel_extent");
		panel_alpha = glGetUniformLocation(program, "preserve_alpha");
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "panel"), 0);
		glGenVertexArrays(1, &vao);
		glGenTextures(1, &texture);
		glGenTextures(1, &navigation_texture);
		glGenTextures(1, &clock_texture);
		glGenTextures(1, &marker_texture);
		glActiveTexture(GL_TEXTURE0);
		for(const GLuint handle : {texture, navigation_texture, clock_texture, marker_texture}) {
			glBindTexture(GL_TEXTURE_2D, handle);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		constexpr std::array<uint8_t, 4> navigation_marker{255, 218, 142, 255};
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, navigation_marker.data());
	}

	// EU4's unit map icon (interface/mapicons.gui unit_mapicon): the owner's small shield at (0, 22), the Unit_Panel_bg
	// plate at (23, 21) with the strength in thousands (ships for a fleet) and the vertical morale bar at (75, 19-33).
	// Over the plate FUN_1413320a0 sets GFX_unit_panel_relation (19, 27) to a frame by the viewer's relation to the
	// owner: 1 (green) own; 2 (blue) a country in the viewer's +0x1b50 set (FUN_140368560 -> FUN_140141740), which a save
	// writes as call_to_arms_friends: France's 1444 list is its subjects AMG AUV BOU FOI ORL and its ally PRO, the blue
	// counters of mm_2_political; 4 (red) at war (country +0x14f8) or rebels; 5 (orange) a fleet case not modelled; 3
	// (grey) otherwise. Each counter is rasterized when its contents change and drawn as a quad
	// centred under its army, below the interface panels.
	struct army_counter_texture { std::wstring key; GLuint texture = 0; int width = 0, height = 0; };
	std::unordered_map<unsigned, army_counter_texture> army_counter_textures;
	void draw_army_counters(int viewport_width, int viewport_height, preview_catalog const& catalog,
			std::span<const std::pair<unsigned, POINT>> placed, std::function<bool(unsigned)> const& enemy,
			std::function<bool(unsigned)> const& friendly) {
		if(!active || !program || placed.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const int w = int(u(86)), h = int(u(54)); // the navy counter's flag reaches y 53
		const auto* army_plate = named_artwork("GFX_unit_panel_bg");
		const auto* navy_plate = named_artwork("GFX_Navy_panel_bg");
		const auto* relation_art = named_artwork("GFX_unit_panel_relation");
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		const unsigned player = campaign_country;
		for(auto const& [index, at] : placed) {
			if(index >= catalog.armies.size()) continue;
			// Centred on the plate under the army's feet; off-screen counters are neither painted nor drawn.
			const long left = at.x - u(51), top = at.y - u(18);
			if(left + w < 0 || top + h < 0 || left >= viewport_width || top >= viewport_height) continue;
			auto const& army = catalog.armies[index];
			if(army.units.empty() || army.owner >= catalog.countries.size()) continue;
			double men = 0, morale = 0;
			for(auto const& unit : army.units) { men += unit.strength * 1000.0; morale += unit.morale; }
			auto const& owner = catalog.countries[army.owner];
			const double max_morale = army.navy ? owner.military.naval_morale : owner.military.land_morale;
			const double share = max_morale > 0 ? std::clamp(morale / army.units.size() / max_morale, 0.0, 1.0) : 0.0;
			std::wstring strength;
			if(army.navy) strength = std::to_wstring(army.units.size());
			else {
				const double thousands = std::round(men / 100.0) / 10.0;
				std::wostringstream o;
				o.imbue(std::locale::classic());
				// EU4 writes thousands with a k ("14k" under the Armée royale in a live 3440x1440 view).
				if(thousands == std::floor(thousands)) o << int(thousands);
				else o << std::fixed << std::setprecision(1) << thousands;
				strength = o.str() + L"k";
			}
			// GFX_unit_panel_relation frame, 0-based: own, friend, neutral, enemy.
			const unsigned relation = army.owner == player ? 0u : enemy(army.owner) ? 3u : friendly(army.owner) ? 1u : 2u;
			const bool chosen = int(index) == selected_army;
			std::wstring key = strength + L'|' + std::to_wstring(relation) + L'|' + std::to_wstring(int(share * 28)) + L'|' +
				std::to_wstring(army.owner) + (chosen ? L"|s" : L"");
			auto& entry = army_counter_textures[index];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				const RECT whole{0, 0, w, h};
				// mapicons.gui: unit_mapicon for an army (unit_panel_bg (23, 21), unit_panel_relation (19, 27), unit_strength
				// (24, 29), the morale bar at (75, 33), holder_shield GFX_shield_small at (0, 22)); navy_mapicon for a fleet,
				// mirrored (GFX_Navy_panel_bg (1, 21), relation (6, 27), strength (7, 29), the bar at (12, 33), holder_shield
				// GFX_Navy_shield_small at (47, 18)). Both windows are 80 x 40, CENTER, so they share the anchor.
				const bool fleet = army.navy;
				const auto* plate = fleet && navy_plate ? navy_plate : army_plate;
				const float plate_x = fleet ? 1.f : 23.f, relation_x = fleet ? 6.f : 19.f, text_x = fleet ? 7.f : 24.f, bar_x = fleet ? 12.f : 75.f;
				const RECT plate_rect{u(plate_x), u(21), u(plate_x + 56), u(49)};
				if(plate) out.blit(*plate, plate_rect); // blit walks its clip: the plate itself
				else out.fill(plate_rect, RGB(52, 52, 60));
				// The relation frame covers Unit_Panel_bg's magenta field; without the sprite the field is tinted the same way.
				const RECT relation_rect{u(relation_x), u(27), u(relation_x + 64), u(43)};
				if(relation_art && relation < relation_art->frames) out.blit(*relation_art, relation_rect, 255, &relation_rect, relation);
				else {
					const std::array<std::array<int, 3>, 4> fields{{{31, 73, 36}, {18, 58, 100}, {51, 51, 51}, {80, 13, 13}}};
					const auto field = fields[relation];
					GdiFlush();
					for(long y = std::max(0L, plate_rect.top); y < std::min(long(h), plate_rect.bottom); ++y)
						for(long x = std::max(0L, plate_rect.left); x < std::min(long(w), plate_rect.right); ++x) {
							auto* p = out.pixels + 4 * (size_t(y) * w + x);
							if(p[2] < p[1] + 24 || p[0] < p[1] + 24) continue;
							p[0] = static_cast<unsigned char>(field[2]);
							p[1] = static_cast<unsigned char>(field[1]);
							p[2] = static_cast<unsigned char>(field[0]);
						}
				}
				if(chosen) {
					out.tint({plate_rect.left, plate_rect.top, plate_rect.right, plate_rect.top + u(2)}, RGB(237, 207, 146), 255);
					out.tint({plate_rect.left, plate_rect.bottom - u(2), plate_rect.right, plate_rect.bottom}, RGB(237, 207, 146), 255);
				}
				const RECT text_rect{u(text_x), u(25), u(text_x + 50), u(47)};
				// EU4 writes the strength in Arial12 (mapicons.gui unit_strength). GDI clears alpha where it draws, so each
				// pixel's own alpha is restored: the plate's transparent rows above and below its field stay transparent.
				{
					GdiFlush();
					std::vector<unsigned char> alpha_before;
					for(long y = text_rect.top; y < std::min(long(h), text_rect.bottom); ++y)
						for(long x = text_rect.left; x < std::min(long(w), text_rect.right); ++x) alpha_before.push_back(out.pixels[4 * (size_t(y) * w + x) + 3]);
					// Arial12 where installed, centred in the text box; GDI Arial otherwise.
					// unit_strength: (24, 29), 50 wide, centred.
					const auto* counter_font = installed_font("Arial12");
					RECT r = counter_font ? RECT{u(text_x), u(29), u(text_x + 50), u(29) + scale(counter_font->line_height)} : RECT{u(text_x + 2), u(25), u(text_x + 50), u(45)};
					if(!counter_font || !counter_font->draw(out, strength, r, scale(counter_font->line_height), ui::alignment::centered, RGB(255, 255, 255))) {
						const auto font = CreateFontW(-int(u(13)), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
							CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial");
						const auto before = font ? SelectObject(out.dc, font) : nullptr;
						SetBkMode(out.dc, TRANSPARENT);
						SetTextColor(out.dc, RGB(255, 255, 255));
						DrawTextW(out.dc, strength.data(), int(strength.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
						if(before) SelectObject(out.dc, before);
						if(font) DeleteObject(font);
					}
					GdiFlush();
					size_t restored = 0;
					for(long y = text_rect.top; y < std::min(long(h), text_rect.bottom); ++y)
						for(long x = text_rect.left; x < std::min(long(w), text_rect.right); ++x) out.pixels[4 * (size_t(y) * w + x) + 3] = alpha_before[restored++];
				}
				if(const auto* flag_art = country_flag(catalog, army.owner)) {
					if(fleet) paint_masked_shield(out, *flag_art, {u(47), u(18), u(82), u(53)}, logical_rect(whole), "GFX_Navy_shield_small"); // 35 x 35
					else paint_masked_shield(out, *flag_art, {0, u(22), u(32), u(54)}, logical_rect(whole), "GFX_shield_small"); // holder_shield (0, 22)
				}
				// The morale bar (unit_panel_moral_bar: GFX_unitpanel_moralebar_on_map, a 14 x 8 progressbartype, rotated):
				// textureFile1 (unitpanel_moralebar_5.dds, green) up to the share, textureFile2 (_4, red) above it. Measured
				// on four mm_2_political counters, the texel (u, v) lands at (68 + v, 41 - u): the bar stands in the plate's
				// end box and fills upwards; the rotation's pivot is not traced.
				const auto* full_bar = named_artwork("gfx/interface/unitpanel_moralebar_5.dds");
				const auto* empty_bar = named_artwork("gfx/interface/unitpanel_moralebar_4.dds");
				if(full_bar && empty_bar && full_bar->width == empty_bar->width && full_bar->height == empty_bar->height) {
					GdiFlush();
					const int length = full_bar->width, thickness = full_bar->height;
					// The army's bar at gui x 75 lands at 68 (the rotation's pivot); the fleet's at 12 is taken to land 7 left likewise.
					const float bar_left = bar_x - 7.f;
					for(long y = u(41 + 1 - float(length)); y < std::min(long(h), u(42)); ++y)
						for(long x = u(bar_left); x < std::min(long(w), u(bar_left + float(thickness))); ++x) {
							const int v = int(float(x) / z - bar_left), along = 41 - int(float(y) / z);
							if(v < 0 || v >= thickness || along < 0 || along >= length || y < 0 || x < 0) continue;
							const auto* bar = (along + .5) / length <= share ? full_bar : empty_bar;
							const unsigned char* t = bar->rgba.data() + 4 * (size_t(v) * bar->width + along);
							if(t[3] < 128) continue;
							auto* q = out.pixels + 4 * (size_t(y) * w + x);
							q[0] = t[2]; q[1] = t[1]; q[2] = t[0]; q[3] = 255;
						}
				}
				GdiFlush();
				// Other uploads (map textures, the flag atlas) may leave unpack state behind; the canvas is tightly packed.
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = std::move(key);
				entry.width = w;
				entry.height = h;
			}
			glViewport(left, viewport_height - (top + h), w, h);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}

	// EU4's battle map icon (interface/mapicons.gui combat_mapicon, 140 x 40, centred): relation plates
	// (GFX_unit_battle_relation: own, ally, neutral, enemy) at (16, 7) and (70, 7) under the GFX_unit_panel_combat_bg_2
	// frame with its crossed swords; each side's men in thousands in Arial12 at (18, 16) and (74, 16), 50 wide; morale
	// bars (32 x 8) at (29, 29) and (82, 29); small shields at (-3, 9) and (113, 9). Drawn in place of the two armies'
	// own counters while they fight.
	std::unordered_map<unsigned, army_counter_texture> battle_counter_textures;
	void draw_battle_counters(int viewport_width, int viewport_height, preview_catalog const& catalog,
			std::span<const std::pair<unsigned, POINT>> placed, std::function<bool(unsigned)> const& enemy) {
		if(!active || !program || placed.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const long pad = u(6);
		const int w = int(u(140) + 2 * pad), h = int(u(48));
		const auto* frame_art = named_artwork("GFX_unit_panel_combat_bg_2");
		const auto* relation_art = named_artwork("GFX_unit_battle_relation");
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		const unsigned player = campaign_country;
		for(auto const& [index, at] : placed) {
			if(index >= catalog.battles.size()) continue;
			auto const& b = catalog.battles[index];
			if(b.over || b.attacker.armies.empty() || b.defender.armies.empty()) continue;
			const long left = at.x - u(70) - pad, top = at.y - u(18);
			if(left + w < 0 || top + h < 0 || left >= viewport_width || top >= viewport_height) continue;
			struct side_summary { unsigned owner = 0; double men = 0, share = 0; int relation = 2; std::wstring text; };
			const auto summarize = [&](preview_catalog::battle_side const& side) {
				side_summary s;
				s.owner = catalog.armies[side.armies.front()].owner;
				double morale = 0;
				size_t count = 0;
				for(const auto a : side.armies)
					for(auto const& unit : catalog.armies[a].units) {
						s.men += unit.strength * (b.naval ? 1.0 : 1000.0);
						morale += unit.morale;
						++count;
					}
				auto const& military = catalog.countries[s.owner].military;
				const double max_morale = b.naval ? military.naval_morale : military.land_morale;
				s.share = max_morale > 0 && count ? std::clamp(morale / count / max_morale, 0.0, 1.0) : 0.0;
				s.relation = s.owner == player ? 0 : enemy(s.owner) ? 3 : 2;
				std::wostringstream o;
				o.imbue(std::locale::classic());
				if(b.naval) o << count;
				else {
					const double thousands = std::round(s.men / 100.0) / 10.0;
					if(thousands == std::floor(thousands)) o << int(thousands);
					else o << std::fixed << std::setprecision(1) << thousands;
					o << L"k";
				}
				s.text = o.str();
				return s;
			};
			const auto sides = std::array{summarize(b.attacker), summarize(b.defender)};
			std::wstring key;
			for(auto const& s : sides)
				key += s.text + L'|' + std::to_wstring(s.relation) + L'|' + std::to_wstring(int(s.share * 32)) + L'|' + std::to_wstring(s.owner) + L'|';
			auto& entry = battle_counter_textures[index];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				const RECT whole{0, 0, w, h};
				const auto at_icon = [&](float x, float y, float rw, float rh) {
					return RECT{pad + u(x), u(y), pad + u(x + rw), u(y + rh)};
				};
				for(size_t i = 0; i < 2; ++i) {
					const RECT plate = at_icon(i ? 70.f : 16.f, 7.f, 64.f, 32.f);
					if(relation_art) out.blit(*relation_art, plate, 255, &plate, unsigned(sides[i].relation));
					// Morale: the green bar over a dark track (GFX_unitpanel_moralebar_on_map_in_battle_2, 32 x 8).
					const RECT track = at_icon(i ? 82.f : 29.f, 29.f, 32.f, 8.f);
					out.tint(track, RGB(28, 22, 20), 230);
					const long fill = long(std::lround((track.right - track.left - u(2)) * sides[i].share));
					out.tint({track.left + u(1), track.top + u(1), track.left + u(1) + fill, track.bottom - u(1)}, RGB(64, 168, 72), 255);
				}
				if(frame_art) {
					const RECT frame_rect = at_icon(0.f, 0.f, 140.f, 48.f);
					out.blit(*frame_art, frame_rect, 255, &frame_rect);
				}
				GdiFlush();
				// attacker_unit_strength / defender_unit_strength: Arial12 at (18, 16) and (74, 16), 50 wide, centred (mapicons.gui
				// combat_mapicon); GDI Arial when the font is not installed. GDI and the glyph blit may clear alpha, so each
				// pixel's own alpha is restored afterwards.
				const auto* counter_font = installed_font("Arial12");
				const long line = counter_font ? scale(counter_font->line_height) : u(16);
				const std::array<RECT, 2> text_rects{at_icon(18.f, counter_font ? 16.f : 13.f, 50.f, 18.f), at_icon(74.f, counter_font ? 16.f : 13.f, 50.f, 18.f)};
				std::vector<unsigned char> alpha_before;
				for(auto const& r : text_rects)
					for(long y = std::max(0L, r.top); y < std::min(long(h), r.bottom); ++y)
						for(long x = std::max(0L, r.left); x < std::min(long(w), r.right); ++x) alpha_before.push_back(out.pixels[4 * (size_t(y) * w + x) + 3]);
				for(size_t i = 0; i < 2; ++i) {
					RECT r = text_rects[i];
					if(counter_font) {
						r.bottom = r.top + line;
						if(counter_font->draw(out, sides[i].text, r, int(line), ui::alignment::centered, RGB(255, 255, 255))) continue;
					}
					const auto font = CreateFontW(-int(u(13)), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
						CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial");
					const auto before = font ? SelectObject(out.dc, font) : nullptr;
					SetBkMode(out.dc, TRANSPARENT);
					SetTextColor(out.dc, RGB(255, 255, 255));
					DrawTextW(out.dc, sides[i].text.data(), int(sides[i].text.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
					if(before) SelectObject(out.dc, before);
					if(font) DeleteObject(font);
				}
				GdiFlush();
				size_t restored = 0;
				for(auto const& r : text_rects)
					for(long y = std::max(0L, r.top); y < std::min(long(h), r.bottom); ++y)
						for(long x = std::max(0L, r.left); x < std::min(long(w), r.right); ++x) out.pixels[4 * (size_t(y) * w + x) + 3] = alpha_before[restored++];
				for(size_t i = 0; i < 2; ++i)
					if(const auto* flag_art = country_flag(catalog, sides[i].owner))
						paint_masked_shield(out, *flag_art, at_icon(i ? 113.f : -3.f, 9.f, 32.f, 32.f), logical_rect(whole), "GFX_shield_small");
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = std::move(key);
				entry.width = w;
				entry.height = h;
			}
			glViewport(left, viewport_height - (top + h), w, h);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}

	// EU4's trade map mode modifier icons (FUN_141336f90, interface/mapicons.gui "trade_modifier"): a 64 x 64 window centred
	// on the province's map anchor (FUN_14132e300 subtracts half the window), its "modifiers" box listing a 25 px wide
	// "trade_modifier_item" per modifier, left to right. Each item draws GFX_prov_modifier_bg at (15, 20), scale 0.75, and the
	// modifier picture over it. The picture's drawn size is measured in mm_3_trade (London: about 24 px, as the frame), not
	// traced: the item's 0.42 "icon" scale would give 27 px over GFX_idea_unknown's 64 px template.
	std::unordered_map<unsigned, army_counter_texture> trade_icon_textures;
	// EU4's trade node panels in the trade map mode (FUN_141336550, mapicons.gui "trade_mapicon"): a 128 x 128 window centred
	// on the node's anchor whose child, trade_small_mapicon or trade_big_mapicon, sits at (-64, -64). The big one (where the
	// player has trade power) writes "influence" (the player's power and its share of the node's) over "total_value"; the
	// small one only total_value, beside GFX_icon_font_gold. Under either, flag_list holds the countries with the most power
	// (NDiplomacy MAX_TRADE_NODE_FLAGS_SHOWN). The flags' drawn size (13 x 9 inside a 1 px dark rim, 16 px apart) is
	// measured on mm_3_trade's Leipzig panel, not traced.
	struct trade_node_panel {
		unsigned node = 0;
		POINT at{};
		bool big = false, inland = false, merchant = false, port = false;
		float scale = 1.f; // FUN_14132e300's depth scale, as the goods icons (about the anchor)
		std::wstring influence, value;
		unsigned ships = 0;
		std::vector<unsigned> flags;
	};
	std::unordered_map<unsigned, army_counter_texture> trade_panel_textures;
	void draw_trade_node_panels(int viewport_width, int viewport_height, preview_catalog const& catalog,
			std::span<const trade_node_panel> panels) {
		if(!active || !program || panels.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const auto* font = installed_font("standard_18");
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		// The canvas covers the child window from (0, -16) to (160, 144): the art starts at y = -5 and the port icon at -12.
		constexpr float top = -16.f;
		for(auto const& panel : panels) {
			const int w = int(u(160.f)), h = int(u(160.f));
			const auto s = [&](float v) { return long(std::lround(v * z * panel.scale)); };
			const long left = panel.at.x - s(64.f), canvas_top = panel.at.y - s(64.f) + s(top);
			const int dw = std::max(1, int(s(160.f))), dh = std::max(1, int(s(160.f)));
			if(left + dw < 0 || canvas_top + dh < 0 || left >= viewport_width || canvas_top >= viewport_height) continue;
			std::wstring key = (panel.big ? L"B" : L"S") + panel.influence + L"|" + panel.value + L"|" + std::to_wstring(panel.ships) +
				(panel.inland ? L"i" : L"") + (panel.merchant ? L"m" : L"") + (panel.port ? L"p" : L"");
			for(const auto c : panel.flags) key += L"," + std::to_wstring(c);
			auto& entry = trade_panel_textures[panel.node];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				const auto at = [&](float x, float y, float width, float height) {
					return RECT{u(x), u(y - top), u(x + width), u(y - top + height)};
				};
				const auto sprite = [&](std::string const& name, float x, float y, float scale = 1.f) {
					if(const auto* art = named_artwork(name)) {
						const float fw = float(art->width) / float(std::max(1u, art->frames));
						const auto r = at(x, y, fw * scale, float(art->height) * scale);
						out.blit(*art, r, 255, &r);
					}
				};
				const auto text = [&](std::wstring const& t, float x, float y, float width, ui::alignment align) {
					if(!font || t.empty()) return;
					RECT r = at(x, y, width, 18.f);
					font->draw(out, t, r, scale(font->line_height), align, RGB(255, 255, 255));
				};
				if(panel.big) {
					sprite("GFX_tradenode_bg", 20.f, -5.f);
					if(panel.inland) sprite("GFX_inland_icon", 125.f, 4.f);
					// trade_port_icon: the player's home node (country +0x14c8's node, FUN_1413db0e0).
					if(panel.port) sprite("GFX_port_icon", 67.f, -12.f);
					text(panel.influence, 42.f, 14.f, 80.f, ui::alignment::centered);
					text(panel.value, 42.f, 33.f, 85.f, ui::alignment::centered);
					if(panel.merchant) sprite("GFX_icon_merchant", 95.f, 49.f, .75f);
					sprite("GFX_icon_trade_ship", 44.f, 49.f);
					text(std::to_wstring(panel.ships), 60.f, 52.f, 32.f, ui::alignment::right);
				} else {
					sprite("GFX_tradenode_bg2", 20.f, -5.f);
					sprite("GFX_icon_font_gold", 95.f, 24.f);
					if(panel.inland) sprite("GFX_inland_icon", 116.f, 11.f);
					text(panel.value, 22.f, 25.f, 70.f, ui::alignment::right);
				}
				const float flags_y = panel.big ? 77.f : 67.f;
				for(size_t i = 0; i < panel.flags.size(); ++i) {
					const auto* flag_art = country_flag(catalog, panel.flags[i]);
					if(!flag_art) continue;
					const float x = 43.f + 16.f * float(i);
					out.fill(at(x, flags_y, 15.f, 11.f), RGB(16, 16, 16));
					const auto inner = at(x + 1.f, flags_y + 1.f, 13.f, 9.f);
					out.blit(*flag_art, inner, 255, &inner);
				}
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = std::move(key);
				entry.width = w;
				entry.height = h;
			}
			glViewport(left, viewport_height - (canvas_top + dh), dw, dh);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			// expand_interface: the panel's background is a button. EU4 opens the node's trade view; Mercator opens the node's
			// send_merchant_window, which offers what that view's merchant row does.
			if(const auto* bg = named_artwork(panel.big ? "GFX_tradenode_bg" : "GFX_tradenode_bg2")) {
				const long bx = panel.at.x - s(64.f) + s(20.f), by = panel.at.y - s(64.f) - s(5.f);
				map_icon_hits.push_back({logical_rect(RECT{bx, by, bx + s(float(bg->frame_width())), by + s(float(bg->height))}),
					{preview_ui_action::merchant, panel.node}, true});
			}
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	// EU4's alerts (graphics/alertmanager.cpp, interface/alerts.gui alerticon_window), drawn under the top bar.
	// - Slots: alerticon_startposition (140, 78), alerticon_offset 45 px apart, 450 / 45 = 10 to a row (FUN_140df20f0,
	//   param +0x10), rows 51 px apart (FUN_140df5860). A new alert takes the slot after the last one shown whose
	//   category is the same or higher, and the ones after it move up a slot (FUN_140e06fb0); a removed one's followers
	//   move down (FUN_140e0d650).
	// - Motion (FUN_140df5860, dt = the frame's seconds): a new alert starts at its column, y = -64, at rest. Falling:
	//   vy += 65 dt, clamped to +-30, y += 5 vy dt; on reaching its row it bounces (vy x -0.4) once, then stops there.
	//   Sideways it eases to its column: the speed grows 140 / s to at most 170 px/s, and within 25 px drops 120 / s to
	//   no less than 20 px/s, stopping on the column.
	// - Window: alerticon_banner (the category's banner from common/alerts.txt; GFX_alerticon_banner is 20 frames at
	//   20 fps that pauses 2 s after each loop) at (10, 1), alerticon (GFX_alerticons, frame = the id) at (19, 11).
	// - Right-click dismisses for now, Shift+right-click disables it (FUN_140e02120; EU4 keeps disabled alerts in its
	//   settings, Mercator for the session). A dismissed alert shows again once its condition has lapsed and returns.
	struct alert_view { unsigned id = 0; uint8_t category = 2; int slot = 0; float x = 0, y = -64.f, vy = 0, vx = 0; bool landed = false; std::chrono::steady_clock::time_point shown{}; };
	std::vector<alert_view> alerts_shown;
	std::array<bool, 114> alert_dismissed{}, alert_disabled{};
	std::array<std::wstring, 114> alert_tooltips;
	std::array<std::vector<std::pair<std::wstring, std::wstring>>, 114> alert_bindings; // $NUM$, $LIST$ ... per alert, set by the view // set by the view: "<name>_instant\n<name>_delayed\n\nALERT_RIGHTCLICK"
	std::chrono::steady_clock::time_point alerts_tick{};
	std::unordered_map<unsigned, army_counter_texture> alert_textures;
	static constexpr float alert_start_x = 140.f, alert_start_y = 78.f, alert_offset = 45.f, alert_row = 51.f;
	static constexpr int alerts_per_row = 450 / 45;
	float alert_column(int slot) const { return float(slot % alerts_per_row) * alert_offset + alert_start_x; }
	float alert_row_y(int slot) const { return float(slot / alerts_per_row) * alert_row + alert_start_y; }
	// Brings the shown alerts in line with today's: returns the ids that just appeared (for their sound).
	std::vector<unsigned> set_alerts(std::span<const unsigned> current, std::array<uint8_t, 114> const& categories) {
		std::vector<unsigned> added;
		std::array<bool, 114> on{};
		for(const auto id : current) if(id < on.size()) on[id] = true;
		for(unsigned id = 0; id < on.size(); ++id) if(!on[id]) alert_dismissed[id] = false;
		for(size_t i = 0; i < alerts_shown.size();) {
			const auto id = alerts_shown[i].id;
			if(on[id] && !alert_dismissed[id] && !alert_disabled[id]) { ++i; continue; }
			remove_alert_at(i);
		}
		for(const auto id : current) {
			if(id >= on.size() || alert_dismissed[id] || alert_disabled[id] || categories[id] > 2) continue;
			if(std::ranges::any_of(alerts_shown, [&](auto const& a) { return a.id == id; })) continue;
			alert_view a;
			a.id = id;
			a.category = categories[id];
			int slot = 0;
			for(auto const& b : alerts_shown) if(b.category <= a.category) slot = std::max(slot, b.slot + 1);
			for(auto& b : alerts_shown) if(b.slot >= slot) ++b.slot;
			a.slot = slot;
			a.x = alert_column(slot);
			a.shown = std::chrono::steady_clock::now();
			alerts_shown.push_back(a);
			added.push_back(id);
		}
		for(auto const& a : alerts_shown) {
			const std::string name(preview_alert_names[a.id]);
			auto text = localised_text(name + "_instant") + L"\n" + localised_text(name + "_delayed");
			for(auto const& [key, value] : alert_bindings[a.id])
				for(size_t at = text.find(key); at != text.npos; at = text.find(key, at + value.size())) text.replace(at, key.size(), value);
			alert_tooltips[a.id] = text + L"\n\n" + localised_text("ALERT_RIGHTCLICK");
		}
		return added;
	}
	void remove_alert_at(size_t i) {
		const int slot = alerts_shown[i].slot;
		alerts_shown.erase(alerts_shown.begin() + std::ptrdiff_t(i));
		for(auto& b : alerts_shown) if(b.slot > slot) --b.slot;
	}
	bool dismiss_alert(unsigned id, bool disable) {
		const auto it = std::ranges::find(alerts_shown, id, &alert_view::id);
		if(it == alerts_shown.end()) return false;
		(disable ? alert_disabled : alert_dismissed)[id] = true;
		remove_alert_at(size_t(it - alerts_shown.begin()));
		return true;
	}
	// One frame of FUN_140df5860's motion. dt is capped so a stalled frame does not throw an alert past its row.
	void animate_alerts(float dt) {
		dt = std::clamp(dt, 0.f, .1f);
		for(auto& a : alerts_shown) {
			a.vy = std::clamp(a.vy, -30.f, 30.f);
			const float row = alert_row_y(a.slot);
			float base = a.y;
			if(row <= a.y) {
				a.vy = a.landed ? 0.f : a.vy * -.4f;
				a.landed = true;
				base = row;
			} else a.vy += dt * 65.f;
			a.y = a.vy * dt * 5.f + base;
			const float column = alert_column(a.slot);
			if(a.x != column) {
				const float gap = std::abs(column - a.x);
				a.vx = gap <= 25.f ? std::max(20.f, a.vx - dt * 120.f) : std::min(170.f, a.vx + dt * 140.f);
				const float step = a.vx * dt;
				if(step >= gap) { a.x = column; a.vx = 0; }
				else a.x += column > a.x ? step : -step;
			}
		}
	}
	bool alerts_moving() const {
		return std::ranges::any_of(alerts_shown, [&](auto const& a) {
			return !a.landed || a.vy != 0.f || a.x != alert_column(a.slot) || a.category == 0; // the HIGH banner animates
		});
	}
	// The message log (menubar.gui messagelog_window in the full-screen menubar window, LOWER_RIGHT): 770 x 100 at
	// (-1325, -100) from the screen's lower right when shown, (-1325, 10) when hidden, sliding between them in 1000 ms
	// (animation_type decelerated). GFX_log_bg at (0, -10); the messagelog listbox at (120, 10), 715 x 90, rows the logtext
	// window (700 x 18, spacing 5) with messagelogbutton's text (vic_18, left) at (10, -6). Mercator's choices, not traced:
	// shown while the cursor is over the window or the 12 px screen strip below it; newest message first.
	float message_log_shown = 0.f; // 0 hidden .. 1 shown
	std::chrono::steady_clock::time_point message_log_tick{};
	army_counter_texture message_log_texture;
	RECT message_log_rect{};
	int message_log_scroll = 0; // rows scrolled back from the newest (the wheel over the log, as EU4's listbox)
	// messagelog_window's filter checkboxes (menubar.gui). The five category buttons hide messages whose
	// messagetypes.txt msg_icontype is combat, diplo, gov, trade or event (inferred from their sprites' names,
	// GFX_msg_log_<icontype>; EU4's own mapping is not traced); frame 0 shows, frame 1 (crossed out) hides.
	// logfilter_me (frame 1 on) shows the player's own messages, the only ones Mercator logs; logfilter_interesting
	// and logfilter_other are drawn off, with no messages behind them yet.
	static constexpr std::array<char const*, 5> message_log_icons{"combat", "diplo", "gov", "trade", "event"};
	std::array<bool, 5> message_log_hidden{};
	bool message_log_me = true;
	std::vector<std::pair<RECT, int>> message_log_boxes; // screen rect, 0..4 a category, 5 logfilter_me
	bool message_log_click(int x, int y) {
		for(auto const& [rect, which] : message_log_boxes)
			if(PtInRect(&rect, {x, y})) {
				if(which < 5) message_log_hidden[size_t(which)] = !message_log_hidden[size_t(which)];
				else message_log_me = !message_log_me;
				message_log_scroll = 0;
				return true;
			}
		return false;
	}
	bool message_log_painted() const { return !IsRectEmpty(&message_log_rect); }
	void draw_message_log(int viewport_width, int viewport_height, preview_catalog const& catalog, POINT cursor) {
		if(!active || !program || !campaign_country) return;
		std::vector<std::wstring const*> lines;
		const auto listed = [&](preview_catalog::log_message const& m) {
			if(m.country != campaign_country || !message_log_me) return false;
			const auto type = catalog.message_types.find(m.type);
			if(type == catalog.message_types.end()) return true;
			for(size_t i = 0; i < message_log_icons.size(); ++i)
				if(message_log_hidden[i] && type->second.icon == message_log_icons[i]) return false;
			return true;
		};
		const int total = int(std::ranges::count_if(catalog.message_log, listed));
		message_log_scroll = std::clamp(message_log_scroll, 0, std::max(0, total - 4));
		int skip = message_log_scroll;
		for(auto at = catalog.message_log.rbegin(); at != catalog.message_log.rend() && lines.size() < 4; ++at)
			if(listed(*at) && skip-- <= 0) lines.push_back(&at->text);
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const long left = viewport_width - u(1325.f), shown_top = viewport_height - u(100.f), hidden_top = viewport_height + u(10.f);
		const RECT shown_rect{left, shown_top - u(10.f), left + u(770.f), viewport_height};
		const RECT strip{left, viewport_height - u(12.f), left + u(770.f), viewport_height};
		const bool want = PtInRect(&strip, cursor) || (message_log_shown > 0.5f && PtInRect(&shown_rect, cursor)) ||
			(message_log_shown > 0.f && PtInRect(&message_log_rect, cursor));
		const auto now = std::chrono::steady_clock::now();
		const float dt = message_log_tick.time_since_epoch().count() ? std::chrono::duration<float>(now - message_log_tick).count() : 0.f;
		message_log_tick = now;
		message_log_shown = std::clamp(message_log_shown + (want ? dt : -dt) / 1.f, 0.f, 1.f);
		static const bool settle = GetEnvironmentVariableW(L"MERCATOR_HIDDEN_WINDOW", nullptr, 0) > 1;
		if(settle) message_log_shown = std::ranges::find(catalog.message_log, campaign_country, &preview_catalog::log_message::country) == catalog.message_log.end() ? 0.f : 1.f;
		message_log_rect = {};
		message_log_boxes.clear();
		if(message_log_shown <= 0.f) return;
		const float eased = 1.f - (1.f - message_log_shown) * (1.f - message_log_shown); // decelerated
		const long top = long(std::lround(float(hidden_top) + float(shown_top - hidden_top) * eased));
		const auto* log_bg = named_artwork("GFX_log_bg");
		const auto* font = installed_font("vic_18");
		const int w = int(u(log_bg ? std::max(770.f, float(log_bg->frame_width())) : 770.f));
		const int h = int(u(log_bg ? std::max(110.f, float(log_bg->height)) : 110.f));
		std::wstring key = std::to_wstring(w) + L"|" + std::to_wstring(h) + L"|" + std::to_wstring(int(message_log_me));
		for(const bool hidden : message_log_hidden) key += hidden ? L"1" : L"0";
		// The checkboxes, in canvas coordinates (window y + 10): LOWER_LEFT positions from the window's bottom (100).
		struct box { image const* art; long x, y; unsigned frame; int which; };
		std::vector<box> boxes;
		static constexpr std::array<char const*, 5> category_sprites{"GFX_msg_log_combat", "GFX_msg_log_diplo", "GFX_msg_log_gov", "GFX_msg_log_trade", "GFX_msg_log_event"};
		static constexpr std::array<long, 5> category_x{225, 200, 175, 150, 125};
		for(size_t i = 0; i < 5; ++i)
			if(const auto* art = named_artwork(category_sprites[i])) boxes.push_back({art, category_x[i], 100 - 110 + 10, message_log_hidden[i] ? 1u : 0u, int(i)});
		if(const auto* art = named_artwork("GFX_checkbox_logfilter_me")) boxes.push_back({art, 96, 100 - 101 + 10, message_log_me ? 1u : 0u, 5});
		if(const auto* art = named_artwork("GFX_checkbox_logfilter_interesting")) boxes.push_back({art, 96, 100 - 68 + 10, 0u, -1});
		if(const auto* art = named_artwork("GFX_checkbox_logfilter_other")) boxes.push_back({art, 96, 100 - 35 + 10, 0u, -1});
		for(auto const* line : lines) key += L"|" + *line;
		auto& entry = message_log_texture;
		if(!entry.texture) {
			glGenTextures(1, &entry.texture);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		if(entry.key != key) {
			canvas out(w, h, true);
			if(!out.pixels) return;
			if(log_bg) {
				const RECT r{0, 0, u(float(log_bg->frame_width())), u(float(log_bg->height))};
				out.blit(*log_bg, r, 255, &r, 0);
			}
			for(auto const& b : boxes) {
				const RECT r{u(float(b.x)), u(float(b.y)), u(float(b.x + b.art->frame_width())), u(float(b.y + b.art->height))};
				out.blit(*b.art, r, 255, nullptr, b.frame);
			}
			// The canvas starts at the window's y - 10 (log_bg's offset), so window coordinates are y + 10.
			for(size_t i = 0; i < lines.size(); ++i) {
				const float row = 10.f + 10.f + float(i) * 23.f;
				const RECT r{u(120.f + 10.f), u(row - 6.f), u(120.f + 10.f + 700.f), u(row - 6.f + 16.f)};
				if(font) font->draw(out, *lines[i], r, int(u(float(font->line_height))), ui::alignment::left, RGB(255, 255, 255));
			}
			GdiFlush();
			glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
			glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
			entry.key = key;
			entry.width = w;
			entry.height = h;
		}
		const long canvas_top = top - u(10.f);
		message_log_rect = {left, canvas_top, left + w, canvas_top + h};
		for(auto const& b : boxes)
			if(b.which >= 0)
				message_log_boxes.push_back({RECT{left + u(float(b.x)), canvas_top + u(float(b.y)), left + u(float(b.x + b.art->frame_width())),
					canvas_top + u(float(b.y + b.art->height))}, b.which});
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glViewport(left, viewport_height - (canvas_top + h), w, h);
		glBindTexture(GL_TEXTURE_2D, entry.texture);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	void draw_alerts(int viewport_width, int viewport_height, preview_catalog const& catalog) {
		alert_hits.clear();
		if(!active || !program || !campaign_country) return;
		const auto now = std::chrono::steady_clock::now();
		const float dt = alerts_tick.time_since_epoch().count() ? std::chrono::duration<float>(now - alerts_tick).count() : 0.f;
		alerts_tick = now;
		animate_alerts(dt);
		// A hidden-window test capture draws one frame per picture: the alerts are shown where they come to rest.
		static const bool settle = GetEnvironmentVariableW(L"MERCATOR_HIDDEN_WINDOW", nullptr, 0) > 1;
		if(settle)
			for(auto& a : alerts_shown) { a.x = alert_column(a.slot); a.y = alert_row_y(a.slot); a.vx = a.vy = 0; a.landed = true; }
		if(alerts_shown.empty()) return;
		const auto* icons = named_artwork("GFX_alerticons");
		if(!icons) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		const int w = int(u(64.f)), h = int(u(64.f));
		for(auto const& a : alerts_shown) {
			const auto* banner = named_artwork(catalog.alert_banners[std::min<size_t>(a.category, 2)]);
			unsigned frame = 0;
			if(banner && banner->frames > 1) {
				// 20 frames at 20 fps (GFX_alerticon_banner), then 2 s on the first frame (pause_on_loop), from when shown.
				const float t = std::fmod(std::chrono::duration<float>(now - a.shown).count(), float(banner->frames) / 20.f + 2.f);
				frame = t < float(banner->frames) / 20.f ? std::min(banner->frames - 1, unsigned(t * 20.f)) : 0u;
			}
			const std::wstring key = std::to_wstring(a.id) + L"|" + std::to_wstring(a.category) + L"|" + std::to_wstring(frame);
			auto& entry = alert_textures[a.id];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				if(banner) {
					const RECT r{u(10.f), u(1.f), u(10.f + float(banner->frame_width())), u(1.f + float(banner->height))};
					out.blit(*banner, r, 255, &r, frame);
				}
				if(a.id < std::max(1u, icons->frames)) {
					const RECT r{u(19.f), u(11.f), u(19.f + float(icons->frame_width())), u(11.f + float(icons->height))};
					out.blit(*icons, r, 255, &r, a.id);
				}
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = key;
				entry.width = w;
				entry.height = h;
			}
			const long left = u(a.x), top = u(a.y);
			glViewport(left, viewport_height - (top + h), w, h);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			if(banner)
				alert_hits.push_back({logical_rect(RECT{left + u(10.f), top + u(1.f), left + u(10.f + float(banner->frame_width())),
					top + u(1.f + float(banner->height))}), {preview_ui_action::alert, a.id}, true});
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	// EU4's trade route branch panels (FUN_1410a6ec0 -> FUN_1413378c0, mapicons.gui "trade_route_branch"), one per trade
	// link whose source node's location the player has discovered, in the trade map mode: an 80 x 40 window centred on the
	// route's anchor. GFX_trade_branch_panel_bg at (0, -45); branch_income, the value sent along the link (link +0x10, in
	// thousandths cut to two decimals), centred in 50 px at (0, -28) beside GFX_icon_font_gold at (43, -28); steer_button
	// (GFX_trade_steer_button, two frames) at (20, -7), frame 1 where the player's merchant steers down this link and 2
	// otherwise (FUN_1413fcd80); director_flags at (-17, 13), 100 px wide and centred, the countries whose merchants steer
	// down it, strongest first.
	struct trade_branch_panel {
		unsigned node = 0, link = 0;
		POINT at{};
		std::wstring income;
		unsigned steer_frame = 2;
		float scale = 1.f;
		std::vector<unsigned> directors;
	};
	std::unordered_map<unsigned, army_counter_texture> trade_branch_textures;
	void draw_trade_branch_panels(int viewport_width, int viewport_height, preview_catalog const& catalog,
			std::span<const trade_branch_panel> panels) {
		if(!active || !program || panels.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const auto* font = installed_font("standard_18");
		const auto* steer = named_artwork("GFX_trade_steer_button");
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		// The canvas spans the window's children: x from -20 to 100, y from -45 to 45 (window coordinates).
		constexpr float left_edge = -20.f, top_edge = -45.f;
		for(auto const& panel : panels) {
			const int w = int(u(120.f)), h = int(u(90.f));
			const auto s = [&](float v) { return long(std::lround(v * z * panel.scale)); };
			const long origin_x = panel.at.x - s(40.f), origin_y = panel.at.y - s(20.f);
			const long left = origin_x + s(left_edge), top = origin_y + s(top_edge);
			const int dw = std::max(1, int(s(120.f))), dh = std::max(1, int(s(90.f)));
			if(left + dw < 0 || top + dh < 0 || left >= viewport_width || top >= viewport_height) continue;
			std::wstring key = panel.income + L"|" + std::to_wstring(panel.steer_frame);
			for(const auto c : panel.directors) key += L"," + std::to_wstring(c);
			auto& entry = trade_branch_textures[panel.node * 64u + panel.link];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				const auto at = [&](float x, float y, float width, float height) {
					return RECT{u(x - left_edge), u(y - top_edge), u(x - left_edge + width), u(y - top_edge + height)};
				};
				const auto sprite = [&](std::string const& name, float x, float y) {
					if(const auto* art = named_artwork(name)) {
						const auto r = at(x, y, float(art->frame_width()), float(art->height));
						out.blit(*art, r, 255, &r);
					}
				};
				sprite("GFX_trade_branch_panel_bg", 0.f, -45.f);
				if(font) {
					RECT r = at(0.f, -28.f, 50.f, 18.f);
					font->draw(out, panel.income, r, scale(font->line_height), ui::alignment::centered, RGB(255, 255, 255));
				}
				sprite("GFX_icon_font_gold", 43.f, -28.f);
				if(steer && steer->frames >= 1 && panel.steer_frame >= 1) {
					const auto frame = std::min(panel.steer_frame - 1, steer->frames - 1);
					const auto r = at(20.f, -7.f, float(steer->frame_width()), float(steer->height));
					out.blit(*steer, r, 255, &r, frame);
				}
				// director_flags: an overlapping box, centred in its 100 px; flags as the node panels draw them.
				const float count = float(panel.directors.size());
				const float start = -17.f + std::max(0.f, (100.f - 16.f * count) * .5f);
				for(size_t i = 0; i < panel.directors.size(); ++i) {
					const auto* flag_art = country_flag(catalog, panel.directors[i]);
					if(!flag_art) continue;
					const float x = start + 16.f * float(i);
					out.fill(at(x, 13.f, 15.f, 11.f), RGB(16, 16, 16));
					const auto inner = at(x + 1.f, 14.f, 13.f, 9.f);
					out.blit(*flag_art, inner, 255, &inner);
				}
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = std::move(key);
				entry.width = w;
				entry.height = h;
			}
			glViewport(left, viewport_height - (top + dh), dw, dh);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			if(steer) {
				const long sx = origin_x + s(20.f), sy = origin_y + s(-7.f);
				map_icon_hits.push_back({logical_rect(RECT{sx, sy, sx + s(float(steer->frame_width())), sy + s(float(steer->height))}),
					{preview_ui_action::steer_trade, panel.node * 64u + panel.link + 1u}, true});
			}
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	// EU4's trade goods map icons (FUN_14132e860, mapicons.gui "tradegoods_mapicon"): a 64 x 64 window holding the
	// GFX_resource_icon_transparent frame of the province's good at (0, 0). FUN_14132e300 places the window's top-left
	// 32 px above and left of the anchor; the icon is scaled by `scale` and moved by (1 - scale) x 32 on both axes
	// (DAT_141dc1868), so it stays centred, and drawn at `alpha` (0-255).
	// The same placement draws the religion mode's cardinal icons (mapicons.gui "cardinal_mapicon", a 48 x 48 window
	// holding GFX_cardinal_icon at (0, 0)): `sprite`, `window` and their own texture cache.
	std::unordered_map<unsigned, army_counter_texture> goods_icon_textures, cardinal_icon_textures;
	void draw_goods_icons(int viewport_width, int viewport_height,
			std::span<const std::tuple<unsigned, POINT, unsigned, float, unsigned>> placed, char const* sprite = "GFX_resource_icon_transparent",
			float window = 64.f) {
		if(!active || !program || placed.empty()) return;
		const auto* strip = named_artwork(sprite);
		if(!strip) return;
		auto& textures = window == 64.f ? goods_icon_textures : cardinal_icon_textures;
		const float z = float(layout_dpi) / 96.f;
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		const int side = int(std::lround(window * z));
		for(auto const& [province, at, frame, scale, alpha] : placed) {
			if(frame >= std::max(1u, strip->frames) || alpha == 0) continue;
			const int drawn = std::max(1, int(std::lround(window * z * scale)));
			const long left = at.x - long(std::lround(window * .5f * z * scale)), top = at.y - long(std::lround(window * .5f * z * scale));
			if(left + drawn < 0 || top + drawn < 0 || left >= viewport_width || top >= viewport_height) continue;
			const std::wstring key = std::to_wstring(frame) + L"|" + std::to_wstring(alpha);
			auto& entry = textures[province];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != side) {
				canvas out(side, side, true);
				if(!out.pixels) continue;
				const int fw = window == 64.f ? side : int(std::lround(float(strip->frame_width()) * z));
				const int fh = window == 64.f ? side : int(std::lround(float(strip->height) * z));
				const RECT cell{0, 0, fw, fh};
				out.blit(*strip, cell, alpha, &cell, frame);
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, side, side, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = key;
				entry.width = side;
				entry.height = side;
			}
			glViewport(left, viewport_height - (top + drawn), drawn, drawn);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	// EU4's fort map icons (FUN_14132ab20, mapicons.gui "fort_mapicon"): a 32 x 32 window whose top-left FUN_14132e300 puts
	// half its size above and left of the anchor (the window's own -16, -16 is replaced), holding GFX_fort_mapicon's
	// 28 px frame at (0, 0), unscaled. FUN_141226f20 picks the frame.
	std::unordered_map<unsigned, army_counter_texture> fort_icon_textures;
	void draw_fort_icons(int viewport_width, int viewport_height, std::span<const std::pair<POINT, unsigned>> placed) {
		if(!active || !program || placed.empty()) return;
		const auto* strip = named_artwork("GFX_fort_mapicon");
		if(!strip || !strip->frames) return;
		const float z = float(layout_dpi) / 96.f;
		const int side = std::max(1, int(std::lround(float(strip->frame_width()) * z)));
		const long half = long(std::lround(16.f * z));
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		for(auto const& [at, frame] : placed) {
			if(frame >= strip->frames) continue;
			const long left = at.x - half, top = at.y - half;
			if(left + side < 0 || top + side < 0 || left >= viewport_width || top >= viewport_height) continue;
			auto& entry = fort_icon_textures[frame];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.width != side) {
				canvas out(side, side, true);
				if(!out.pixels) continue;
				const RECT cell{0, 0, side, side};
				out.blit(*strip, cell, 255, &cell, frame);
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, side, side, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.width = side;
				entry.height = side;
			}
			glViewport(left, viewport_height - (top + side), side, side);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	// "Show on map": the campaign country's new map messages (catalog.map_messages), each shown for 3 s from when the view
	// first sees it, rising 40 px and fading out over its last second (timings Mercator's), in vic_22 over a dark shadow.
	struct map_text { std::wstring text; uint16_t province = 0; std::chrono::steady_clock::time_point born; };
	std::vector<map_text> map_texts;
	uint32_t map_texts_seen = 0;
	std::unordered_map<std::wstring, army_counter_texture> map_text_textures;
	static constexpr float map_text_seconds = 3.f;
	void sync_map_texts(preview_catalog const& catalog) {
		const auto now = std::chrono::steady_clock::now();
		if(catalog.map_message_count < map_texts_seen) map_texts_seen = 0; // a new campaign
		const size_t fresh = std::min<size_t>(catalog.map_message_count - map_texts_seen, catalog.map_messages.size());
		for(size_t i = catalog.map_messages.size() - fresh; i < catalog.map_messages.size(); ++i)
			if(auto const& m = catalog.map_messages[i]; campaign_country && m.country == unsigned(campaign_country)) map_texts.push_back({m.text, m.province, now});
		map_texts_seen = catalog.map_message_count;
		std::erase_if(map_texts, [&](auto const& t) { return std::chrono::duration<float>(now - t.born).count() > map_text_seconds; });
	}
	void draw_map_texts(int viewport_width, int viewport_height, std::span<const std::pair<size_t, POINT>> placed) {
		if(!active || !program || placed.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const auto* font = installed_font("vic_22");
		if(!font) return;
		const auto now = std::chrono::steady_clock::now();
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		for(auto const& [index, at] : placed) {
			if(index >= map_texts.size()) continue;
			auto const& t = map_texts[index];
			const float age = std::chrono::duration<float>(now - t.born).count();
			const int w = int(u(240.f)), h = int(u(30.f));
			const long left = at.x - w / 2, top = at.y - h / 2 - u(40.f * std::clamp(age / map_text_seconds, 0.f, 1.f));
			if(left + w < 0 || top + h < 0 || left >= viewport_width || top >= viewport_height) continue;
			auto& entry = map_text_textures[t.text];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				const RECT shadow{2, 2, w + 2, h + 2}, face{0, 0, w, h};
				font->draw(out, t.text, shadow, int(u(float(font->line_height))), ui::alignment::centered, RGB(0, 0, 0));
				font->draw(out, t.text, face, int(u(float(font->line_height))), ui::alignment::centered, RGB(255, 255, 255));
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.width = w;
				entry.height = h;
			}
			// The last second fades out: the premultiplied texture drawn with a constant blend factor.
			const float fade = std::clamp(map_text_seconds - age, 0.f, 1.f);
			glBlendColor(fade, fade, fade, fade);
			glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			glViewport(left, viewport_height - (top + h), w, h);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
	void draw_trade_modifier_icons(int viewport_width, int viewport_height,
			std::span<const std::tuple<unsigned, POINT, std::vector<std::string>>> placed) {
		if(!active || !program || placed.empty()) return;
		const float z = float(layout_dpi) / 96.f;
		const auto u = [z](float v) { return long(std::lround(v * z)); };
		const auto* frame_art = named_artwork("GFX_prov_modifier_bg");
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glBindVertexArray(vao);
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		glUniform2f(panel_extent, 1.f, 1.f);
		glUniform1i(panel_alpha, 1);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		for(auto const& [province, at, pictures] : placed) {
			if(pictures.empty()) continue;
			const int w = int(u(25.f * float(pictures.size()) + 25.f)), h = int(u(64.f));
			const long left = at.x - u(32.f), top = at.y - u(32.f);
			if(left + w < 0 || top + h < 0 || left >= viewport_width || top >= viewport_height) continue;
			std::wstring key;
			for(auto const& picture : pictures) key += simple_fs::utf8_to_native(picture) + L"|";
			auto& entry = trade_icon_textures[province];
			if(!entry.texture) {
				glGenTextures(1, &entry.texture);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			if(entry.key != key || entry.width != w || entry.height != h) {
				canvas out(w, h, true);
				if(!out.pixels) continue;
				for(size_t i = 0; i < pictures.size(); ++i) {
					const float x = 25.f * float(i) + 15.f;
					const RECT cell{u(x), u(20.f), u(x + 24.f), u(44.f)};
					if(frame_art) out.blit(*frame_art, cell, 255, &cell);
					if(const auto* art = named_artwork(pictures[i])) out.blit(*art, cell, 255, &cell);
				}
				GdiFlush();
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glBindTexture(GL_TEXTURE_2D, entry.texture);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
				entry.key = std::move(key);
				entry.width = w;
				entry.height = h;
			}
			glViewport(left, viewport_height - (top + h), w, h);
			glBindTexture(GL_TEXTURE_2D, entry.texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		glViewport(0, 0, viewport_width, viewport_height);
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}

	void release() {
		release_faces();
		glDeleteProgram(program);
		glDeleteVertexArrays(1, &vao);
		const std::array release_textures{texture, navigation_texture, clock_texture, marker_texture};
		glDeleteTextures(GLsizei(release_textures.size()), release_textures.data());
		for(auto& [index, entry] : army_counter_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		army_counter_textures.clear();
		for(auto& [index, entry] : battle_counter_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		battle_counter_textures.clear();
		for(auto& [index, entry] : trade_icon_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		trade_icon_textures.clear();
		for(auto& [index, entry] : trade_panel_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		trade_panel_textures.clear();
		for(auto& [index, entry] : goods_icon_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		goods_icon_textures.clear();
		for(auto& [index, entry] : fort_icon_textures) if(entry.texture) glDeleteTextures(1, &entry.texture);
		fort_icon_textures.clear();
	}
	bool has_authored_clock() const {
		if(!dashboard_root) return false;
		return std::ranges::all_of(std::span(dashboard_controls).first(dashboard_required), [&](auto const& control) {
			if(!control.widget) return false;
			const auto& widget = dashboard_layout->widgets[control.widget];
			return widget.kind == preview_widget_kind::text || authored_images.contains(widget.sprite);
		});
	}
	std::optional<glm::vec2> minimap_position(int x, int y) const {
		if(!campaign_country || IsRectEmpty(&minimap_bounds)) return std::nullopt;
		const auto& r = minimap_bounds;
		const auto u = (std::clamp(long(x), r.left, r.right - 1) - r.left + .5f) / (r.right - r.left);
		const auto v = (std::clamp(long(y), r.top, r.bottom - 1) - r.top + .5f) / (r.bottom - r.top);
		return glm::vec2(u, v);
	}
	unsigned playing_country() const { return campaign_country; }
	std::wstring text_for(std::string const& key) const { return localised_text(key); }
	void set_map_texels(glm::vec2 size) { map_texels = size; }
	// The province of a row of the owned-province lists (religion view), 0 when out of range.
	uint16_t owned_row_province(size_t row) const { return row < owned_cache.size() ? owned_cache[row] : uint16_t(0); }
	// The culture key of a row of the government view's accepted (0) / other (1) culture lists, as last drawn.
	std::string culture_row_key(size_t list, size_t row) const { return list < 2 && row < culture_row_keys[list].size() ? culture_row_keys[list][row] : std::string{}; }
	std::array<std::vector<std::string>, 2> culture_row_keys;
	void enter_campaign(unsigned country) { collapsed_widgets = start_collapsed_widgets; campaign_country = country; inspected_country = 0; inspect_province = false; management_page = preview_management_page::inspector; focused = {}; campaign_scroll.clear(); hover({}); invalidate(); }
	bool in_main_menu() const { return main_menu && main_menu_root && !campaign_country; }
	void open_main_menu() { main_menu = true; focused = {}; hover({}); invalidate(); }
	void leave_main_menu() { main_menu = false; focused = {}; hover({}); invalidate(); }
	void exit_campaign() { collapsed_widgets = start_collapsed_widgets; campaign_country = 0; inspected_country = 0; inspect_province = false; management_page = preview_management_page::inspector; focused = {}; navigation_hits.clear(); clock_hits.clear(); minimap_bounds = {}; hover({}); invalidate(); }
	unsigned inspection_subject() const { return inspected_country ? inspected_country : campaign_country; }
	void inspect_owner(unsigned country) {
		if(!campaign_country || !country) return;
		inspected_country = country;
		inspect_province = false;
		open_management(preview_management_page::inspector);
	}
	void show_province() {
		inspected_country = 0;
		inspect_province = true;
		open_management(preview_management_page::inspector);
	}
	bool showing_tooltip() const { return tooltip; }
	bool province_open() const { return campaign_country && inspect_province && management_page == preview_management_page::inspector; }
	// Widgets collapsed by a `toggle` action stay hidden, with their subtree, until toggled again.
	std::unordered_set<unsigned> collapsed_widgets;
	std::unordered_set<unsigned> start_collapsed_widgets; // mercator_collapsed: hidden again whenever a campaign starts or ends
	void toggle_widget(unsigned widget) {
		if(!widget) return;
		if(!collapsed_widgets.erase(widget)) collapsed_widgets.insert(widget);
		hover({});
		invalidate();
	}
	bool widget_collapsed(unsigned widget) const { return collapsed_widgets.contains(widget); }
	// Toggles a campaign widget by name (the ledger, the military ledger switch).
	void toggle_named(std::string_view name) {
		if(campaign_layout && campaign_root) toggle_widget(campaign_layout->find(campaign_root, name));
	}
	void close_province() {
		inspect_province = false;
		area_view_open = false;
		campaign_scroll.clear();
		hover({});
		invalidate();
	}
	// Reports authored campaign sprites that did not resolve to decoded installed art.
	std::vector<std::string> missing_campaign_sprites() const {
		std::vector<std::string> missing;
		if(!campaign_layout || !campaign_root) return missing;
		for(uint32_t i = campaign_root; i < campaign_layout->widgets[campaign_root].subtree_end; ++i)
			for(auto const* name : {&campaign_layout->widgets[i].sprite, &campaign_layout->widgets[i].backdrop})
				if(!name->empty() && !artwork(*name) && std::ranges::find(missing, *name) == missing.end()) missing.push_back(*name);
		return missing;
	}
	std::optional<std::pair<int, int>> sprite_extent(std::string const& name) const {
		const auto* art = artwork(name);
		if(!art) return std::nullopt;
		return std::pair{art->frame_width(), art->height};
	}
	unsigned sprite_frames(std::string const& name) const {
		const auto* art = artwork(name);
		return art ? art->frames : 0u;
	}
	preview_management_page visible_management() const { return management_page; }
	std::optional<POINT> scrollable_history_point() const {
		for(auto const& region : campaign_scroll_regions)
			if(region.limit) return POINT{(region.bounds.left + region.bounds.right) / 2,
				(region.bounds.top + region.bounds.bottom) / 2};
		return std::nullopt;
	}
	int history_scroll_offset() const {
		int offset = 0;
		for(auto const& item : campaign_scroll) offset = std::max(offset, item.second);
		return offset;
	}
	// Right-clicking a country on the map opens its diplomacy view, as in EU4; the player's own opens theirs.
	// Opens the peace window for a war with `target` and closes the management view, as EU4's peace view replaces it.
	void open_peace(unsigned target) {
		peace_target = target;
		peace_selected.clear();
		peace_gold_steps = 0;
		peace_suggest_pending = true;
		management_page = preview_management_page::inspector;
		recruit_message.clear();
		invalidate();
	}
	void open_diplomacy(unsigned target) {
		if(!campaign_country) return;
		open_management(preview_management_page::diplomacy);
		diplomacy_target = target == campaign_country ? 0 : target;
		diplomacy_message.clear();
	}
	unsigned diplomacy_subtab() const { return diplomacy_tab; }
	void select_diplomacy_tab(unsigned tab) {
		if(tab > 2) return;
		diplomacy_tab = tab;
		invalidate();
	}
	void toggle_diplomacy_category(unsigned category) {
		if(category >= diplomacy_open_categories.size()) return;
		diplomacy_open_categories[category] = !diplomacy_open_categories[category];
		invalidate();
	}
	bool diplomacy_category_open(unsigned category) const {
		return category < diplomacy_open_categories.size() && diplomacy_open_categories[category];
	}
	unsigned diplomacy_country() const { return diplomacy_target ? diplomacy_target : campaign_country; }
	size_t sounded_buttons() const { return click_sounds.size(); }
	// The sound name the button with this target plays ("" for none), as recorded when it was last painted.
	std::string const& click_sound_of(preview_ui_target target) const {
		static const std::string none;
		const auto found = click_sounds.find({unsigned(target.action), target.argument});
		return found == click_sounds.end() ? none : found->second;
	}
	void open_management(preview_management_page page) {
		if(!campaign_country || page >= preview_management_page::count) return;
		diplomacy_target = 0;
		diplomacy_open_categories = {};
		management_page = page;
		reform_open = false; // the reform view closes with a change of page (the reforms button reopens it)
		campaign_scroll.clear();
		hover({});
		invalidate();
	}
	void toggle_inspector() {
		if(management_page != preview_management_page::inspector) open_management(preview_management_page::inspector);
		else {
			inspect_province = !inspect_province;
			campaign_scroll.clear();
			invalidate();
		}
	}
	bool has_native_speed_indicator() const {
		const auto id = dashboard_controls.back().widget;
		const auto* source = id ? artwork(dashboard_layout->widgets[id].sprite) : nullptr;
		return source && source->frames == 2 * preview_clock::max_speed;
	}
	bool uses_docked_layout() const { return active_root() && campaign_layout->widgets[active_root()].style == "dock"; }
	bool has_historical_control_art() const {
		return artwork("GFX_topbar_bg") && artwork("GFX_topbar_banner") && artwork("GFX_age_button") &&
			artwork("GFX_provinceview_bg_new") && artwork("GFX_provinceview_foreign_bg_new") &&
			artwork("GFX_outliner_top") &&
			artwork("GFX_outliner_standard") && artwork("GFX_combat_terrain_farmlands") &&
			shield_types.contains("GFX_shield_small");
	}
	bool has_date_font() const { return installed_date_font; }
	bool has_campaign_button() const { return !campaign_button.rgba.empty(); }
	bool has_flag() const { return !flag.rgba.empty(); }
	int scroll_origin() const {
		// The authored country list scrolls in pixels; the drawn list in rows.
		if(!campaign_country && lobby_root)
			if(const auto list = repeat_list_widgets.find("countries"); list != repeat_list_widgets.end()) {
				const auto offset = campaign_scroll.find(list->second);
				return offset == campaign_scroll.end() ? 0 : offset->second;
			}
		return first_row;
	}
	size_t target_count(preview_ui_action action) const {
		return size_t(std::ranges::count_if(targets, [&](auto const& region) { return region.token.action == action; }));
	}
	// Centre of a named authored widget as last painted, for tests and keyboard aids.
	std::optional<POINT> widget_point(std::string_view name) const {
		if(!campaign_layout) return std::nullopt;
		for(uint32_t i = 1; i < campaign_layout->widgets.size(); ++i) {
			if(campaign_layout->widgets[i].name != name) continue;
			const auto found = painted_rects.find(i);
			if(found == painted_rects.end() || IsRectEmpty(&found->second)) continue;
			return POINT{(found->second.left + found->second.right) / 2, (found->second.top + found->second.bottom) / 2};
		}
		return std::nullopt;
	}
	int width() const { return panel_width; }

	void resize(int width, int height, UINT dpi) {
		dpi = std::clamp(dpi, 96u, 240u);
		// At high DPI and a small window, keep room for the map and usable rows.
		dpi = std::clamp(std::min({dpi, UINT(MulDiv(width, 96, 650)), UINT(MulDiv(height, 96, 533))}), 72u, 240u);
		const int rail = std::max(1, std::min(MulDiv(414, int(dpi), 96), width * 3 / 5));
		const int available_width = std::max(0, width - rail);
		const int clock_width = std::min(MulDiv(260, int(dpi), 96), available_width);
		// date_bg.dds has art down to row 106 and sits at y = -1 (speed_controls.gui), covering button_outliner (64 + 35 x 0.97).
		const int clock_height = std::min(MulDiv(106, int(dpi), 96), height);
		const RECT resized_clock{width - clock_width, 0, width, clock_height};
		const auto nav_scale = std::min({float(dpi) / 96.f, float(available_width) / 348.f, float(height - clock_height) / 247.f});
		const int nav_w = int(std::lround(348.f * nav_scale)), nav_h = int(std::lround(247.f * nav_scale));
		const RECT nav_bounds{width - nav_w, height - nav_h, width, height};
		if(!EqualRect(&clock_bounds, &resized_clock)) {
			clock_bounds = resized_clock;
			clock_hits.clear();
			clock_dirty = true;
		}
		if(!EqualRect(&navigation_bounds, &nav_bounds)) {
			navigation_bounds = nav_bounds;
			navigation_width = nav_w;
			navigation_height = nav_h;
			navigation_scale = nav_scale;
			navigation_hits.clear();
			minimap_bounds = {};
			navigation_dirty = true;
		}
		if(panel_width == rail && panel_height == height && window_width == width && layout_dpi == dpi) return;
		window_width = width;
		layout_dpi = dpi;
		panel_width = rail;
		panel_height = height;
		dirty = true;
		targets.clear();
	}
	void clear_map_icon_hits() { map_icon_hits.clear(); }
	void invalidate() { dirty = true; navigation_dirty = true; clock_dirty = true; }
	void select(unsigned country) { reveal(country); pending_reveal = country; invalidate(); }
	bool covers(int x, int y) const {
		if(!active) return false;
		const POINT cursor{x, y};
		if(campaign_country && ui::hit_test<preview_ui_target>(map_icon_hits, x, y, true).action != preview_ui_action::none) return true;
		if(campaign_country && ui::hit_test<preview_ui_target>(alert_hits, x, y, true).action != preview_ui_action::none) return true;
		if(PtInRect(&clock_bounds, cursor)) return true;
		if(campaign_country && PtInRect(&message_log_rect, cursor)) return true;
		if(authored()) {
			const auto inside = [&](RECT const& rect) { return PtInRect(&rect, cursor) != FALSE; };
			const bool solid = std::ranges::any_of(campaign_surfaces, [&](RECT const& rect) {
				return inside(rect) && std::ranges::find_if(campaign_floating, [&](RECT const& f) { return EqualRect(&f, &rect); }) ==
					campaign_floating.end();
			});
			const bool art = std::ranges::any_of(campaign_floating, inside) && campaign_alpha_width > 0 &&
				size_t(y) * campaign_alpha_width + x < campaign_alpha.size() &&
				campaign_alpha[size_t(y) * campaign_alpha_width + x] >= floating_hit_alpha;
			return solid || art || (campaign_country && navigation_scale >= .5f && (PtInRect(&navigation_bounds, cursor) ||
				(mapmode_list && PtInRect(&mapmode_list_bounds, cursor))));
		}
		return x >= 0 && y >= 0 && x < panel_width && y < panel_height;
	}
	preview_ui_target hit(int x, int y) const {
		// EU4's main menu and country selection have no clock.
		const auto clock_control = !campaign_country ? preview_ui_target{} : ui::hit_test<preview_ui_target>(clock_hits, x, y, true);
		if(clock_control.action != preview_ui_action::none) return clock_control;
		if(campaign_country) {
			if(mapmode_list && PtInRect(&mapmode_list_bounds, {x, y})) {
				return ui::hit_test<preview_ui_target>(mapmode_list_hits, x, y, true); // covers() keeps the map from the rest
			}
			const auto nav = ui::hit_test<preview_ui_target>(navigation_hits, x, y, true);
			if(nav.action != preview_ui_action::none) return nav;
		}
		const auto panel = ui::hit_test<preview_ui_target>(targets, x, y, true);
		if(panel.action != preview_ui_action::none || !campaign_country) return panel;
		if(const auto alert = ui::hit_test<preview_ui_target>(alert_hits, x, y, true); alert.action != preview_ui_action::none) return alert;
		return ui::hit_test<preview_ui_target>(map_icon_hits, x, y, true);
	}
	std::optional<POINT> point(preview_ui_target target) const {
		const auto locate = [target](hit_regions const& regions) -> std::optional<POINT> {
			for(auto const& region : regions)
				if(region.token == target && region.enabled) return POINT{(region.area.left + region.area.right) / 2,
					(region.area.top + region.area.bottom) / 2};
			return std::nullopt;
		};
		if(campaign_country)
			if(const auto point = locate(clock_hits)) return point;
		if(campaign_country && mapmode_list)
			if(const auto point = locate(mapmode_list_hits)) return point;
		if(campaign_country)
			if(const auto point = locate(navigation_hits)) return point;
		if(const auto point = locate(targets)) return point;
		if(campaign_country)
			if(const auto point = locate(alert_hits)) return point;
		if(campaign_country) return locate(map_icon_hits);
		return std::nullopt;
	}
	void cycle_focus(bool backwards) {
		hit_regions choices = clock_hits;
		choices.insert(choices.end(), targets.begin(), targets.end());
		if(campaign_country)
			for(auto const& region : navigation_hits)
				if(region.token.action != preview_ui_action::minimap) choices.push_back(region);
		std::erase_if(choices, [](auto const& region) { return tooltip_only(region.token); });
		focused = ui::next_focus<preview_ui_target>(choices, focused, backwards);
		invalidate();
	}
	preview_ui_target focused_action() const { return point(focused) ? focused : preview_ui_target{}; }
	void hover(preview_ui_target target) {
		if(hovered == target) return;
		hovered = target;
		hover_since = std::chrono::steady_clock::now();
		tooltip = false;
		invalidate();
	}
	void scroll(int delta, int x, int y) {
		if(PtInRect(&clock_bounds, {x, y})) return;
		if(campaign_country && PtInRect(&message_log_rect, {x, y})) { // wheel up: older messages
			message_log_scroll += delta > 0 ? 1 : -1;
			return;
		}
		if(mapmode_list && PtInRect(&mapmode_list_bounds, {x, y})) {
			mapmode_list_scroll += delta > 0 ? -1 : 1;
			mapmode_list_dirty = true;
			return;
		}
		wheel_remainder += delta;
		const int steps = wheel_remainder / WHEEL_DELTA;
		wheel_remainder %= WHEEL_DELTA;
		if(authored()) {
			for(auto it = campaign_scroll_regions.rbegin(); it != campaign_scroll_regions.rend(); ++it) {
				if(!it->bounds.contains(x, y) || !it->limit) continue;
				auto& offset = campaign_scroll[it->widget];
				offset = ui::scroll_origin(offset, it->limit, 0, -steps * scale(24));
				invalidate();
				return;
			}
			return;
		}
		const auto previous = first_row;
		first_row = ui::scroll_origin(first_row, int(rows.size()), row_capacity(), -steps * 3);
		if(first_row != previous) {
			hover({});
			targets.clear();
			dirty = true;
		}
	}
	void draw(int width, int height, preview_catalog const& catalog, unsigned country, uint16_t province, std::wstring_view date,
			bool terrain, bool terrain_available, bool running, unsigned speed, preview_map_mode mode,
			glm::vec2 camera) {
		if(!active || !texture || panel_width < 40 || panel_height < 140) return;
		if(current_date_text != date) {
			current_date_text.assign(date);
			if(!campaign_country && lobby_root) dirty = true; // only the country selection shows the date in its panel
		}
		if(!tooltip && hovered.action != preview_ui_action::none &&
				std::chrono::steady_clock::now() - hover_since >= std::chrono::milliseconds(550)) {
			tooltip = true;
			dirty = true;
		}
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		if(dirty) {
			rasterize(catalog, country, province, terrain, terrain_available, running);
			dirty = false;
		}
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_CULL_FACE);
		glViewport(0, 0, width, height);
		glUseProgram(program);
		glUniform2f(panel_extent, float(surface_width()) / width, float(panel_height) / height);
		glBindVertexArray(vao);
		glBindTexture(GL_TEXTURE_2D, texture);
		if(authored()) {
			glUniform1i(panel_alpha, 1);
			glEnable(GL_BLEND);
			glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			const bool had_scissor = glIsEnabled(GL_SCISSOR_TEST);
			std::array<GLint, 4> previous_scissor{};
			glGetIntegerv(GL_SCISSOR_BOX, previous_scissor.data());
			glEnable(GL_SCISSOR_TEST);
			for(auto const& rect : campaign_surfaces) {
				glScissor(rect.left, height - rect.bottom, rect.right - rect.left, rect.bottom - rect.top);
				glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			}
			glScissor(previous_scissor[0], previous_scissor[1], previous_scissor[2], previous_scissor[3]);
			if(!had_scissor) glDisable(GL_SCISSOR_TEST);
		} else glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glDisable(GL_BLEND);
		glUniform1i(panel_alpha, 0);
		if(!IsRectEmpty(&clock_bounds) && campaign_country) {
			if(clock_dirty) { const preview_clock_profile _p("ui: clock"); paint_clock(date, running, speed); }
			glViewport(clock_bounds.left, height - clock_bounds.bottom,
				clock_bounds.right - clock_bounds.left, clock_bounds.bottom - clock_bounds.top);
			glUniform2f(panel_extent, 1.f, 1.f);
			glBindTexture(GL_TEXTURE_2D, clock_texture);
			if(clock_transparent) {
				glUniform1i(panel_alpha, 1);
				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			}
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			if(clock_transparent) {
				glDisable(GL_BLEND);
				glUniform1i(panel_alpha, 0);
			}
			glViewport(0, 0, width, height);
		}
		if(campaign_country && navigation_scale >= .5f) {
			if(navigation_dirty || rendered_navigation_mode != mode) {
				const preview_clock_profile _p("ui: navigation");
				paint_navigation(mode, terrain_available);
				paint_mapmode_list(mode);
			} else if(mapmode_list_dirty) paint_mapmode_list(mode);
			draw_navigation(height, camera);
			glViewport(0, 0, width, height);
		}
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
};
} // namespace extension
