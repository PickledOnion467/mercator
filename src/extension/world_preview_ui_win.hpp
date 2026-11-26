#pragma once
#include "../gui/gui_bitmap_font.hpp"

namespace extension {

enum class preview_ui_action { none, country, fit, terrain, calendar, slower, faster, campaign, back, inspect, map_modes, map_mode, minimap, zoom_in, zoom_out, management, inspect_owner };

struct preview_ui_target {
	preview_ui_action action{};
	unsigned argument = 0;
	bool operator==(preview_ui_target const&) const = default;
};

// The panel caches a single opaque surface. World state changes and pointer
// transitions invalidate it; drawing a stationary panel only submits one quad.
class preview_world_interface {
	struct image {
		int width = 0, height = 0;
		std::vector<unsigned char> rgba;
		unsigned frames = 1;
		int frame_width() const { return ui::horizontal_atlas(width, frames, 0).value_or(ui::atlas_frame{}).width; }
	};
	struct canvas {
		HDC dc = CreateCompatibleDC(nullptr);
		HBITMAP bitmap = nullptr;
		HGDIOBJ previous = nullptr;
		unsigned char* pixels = nullptr;
		int width, height;
		bool transparent;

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
		void fill(RECT rect, COLORREF color) const {
			SetDCBrushColor(dc, color);
			FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		void contain(image const& source, RECT rect, unsigned opacity) const {
			if(source.rgba.empty()) return;
			const auto w = rect.right - rect.left, h = rect.bottom - rect.top;
			const auto span = std::min(w, long(MulDiv(h, source.frame_width(), source.height)));
			const auto rise = std::min(h, long(MulDiv(w, source.height, source.frame_width())));
			const auto x = rect.left + (w - span) / 2, y = rect.top + (h - rise) / 2;
			blit(source, {x, y, x + span, y + rise}, opacity);
		}
		void blit(image const& source, RECT rect, unsigned opacity = 255, RECT const* clip = nullptr, unsigned frame = 0) const {
			if(source.rgba.empty()) return;
			GdiFlush();
			if(clip && (clip->left >= clip->right || clip->top >= clip->bottom)) return;
			const auto visible = clip ? *clip : rect;
			const int frame_width = source.frame_width();
			const int frame_left = int(std::min(frame, source.frames - 1)) * frame_width;
			for(int y = std::max(0L, visible.top); y < std::min(long(height), visible.bottom); ++y) {
				const auto row = size_t(y - rect.top) * source.height / (rect.bottom - rect.top);
				for(int x = std::max(0L, visible.left); x < std::min(long(width), visible.right); ++x) {
					const auto i = 4 * (row * source.width + frame_left + size_t(x - rect.left) * frame_width / (rect.right - rect.left));
					const auto a = unsigned(source.rgba[i + 3]) * opacity / 255;
					auto* out = pixels + 4 * (size_t(y) * width + x);
					if(transparent) out[3] = static_cast<unsigned char>(a + (out[3] * (255 - a) + 127) / 255);
					for(int c = 0; c < 3; ++c)
						out[c] = static_cast<unsigned char>((source.rgba[i + 2 - c] * a + out[c] * (255 - a) + 127) / 255);
				}
			}
		}
	};

	GLuint program = 0, vao = 0, texture = 0, navigation_texture = 0, marker_texture = 0, clock_texture = 0;
	GLint panel_extent = -1, panel_alpha = -1;
	int panel_width = 0, panel_height = 0;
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
	preview_ui_target hovered{};
	bool tooltip = false;
	std::chrono::steady_clock::time_point hover_since{};
	image date_frame, campaign_button, development_icon, flag;
	unsigned flag_country = 0;
	unsigned inspected_country = 0, secondary_flag_country = 0;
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
	};
	preview_ui_document const* dashboard_layout = nullptr;
	uint32_t dashboard_root = 0;
	preview_ui_document const* lobby_layout = nullptr;
	uint32_t lobby_date_root = 0;
	std::array<authored_control, 2> lobby_date_controls{};
	std::array<authored_control, 5> dashboard_controls{};
	std::unordered_map<std::string, image> authored_images;
	unsigned campaign_country = 0;
	bool inspect_province = false;
	preview_management_page management_page = preview_management_page::inspector;
	preview_ui_document const* menubar_layout = nullptr;
	preview_ui_document const* navigation_layout = nullptr;
	uint32_t navigation_root = 0;
	std::array<authored_control, 2> minimap_controls{}, zoom_controls{};
	std::array<authored_control, 6> map_mode_controls{};
	RECT navigation_bounds{}, minimap_bounds{}, clock_bounds{};
	bool clock_dirty = true;
	bool navigation_dirty = true;
	float navigation_scale = 1.f;
	int navigation_width = 0, navigation_height = 0;
	preview_map_mode rendered_navigation_mode = preview_map_mode::count;
	std::array<image const*, 6> map_mode_art{};
	preview_ui_document const* campaign_layout = nullptr;
	uint32_t campaign_root = 0;
	std::vector<authored_control> campaign_controls;
	std::vector<std::wstring> campaign_labels, campaign_tooltips;
	struct bitmap_font;

	static RECT native_rect(preview_ui_rect r) { return {r.left, r.top, r.right, r.bottom}; }
	static preview_ui_rect logical_rect(RECT r) { return {r.left, r.top, r.right, r.bottom}; }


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
		ui::layout_subtree(std::span<const preview_widget>(widgets), root, host, zoom, items,
			[&](size_t i, preview_layout_item parent) {
				auto const& node = widgets[i];
				const auto control = find_binding(i);
				const auto style = control == bindings.end() ? authored_presentation{} : present(*control);
				const auto bitmap = authored_images.find(node.sprite);
				const auto* authored = bitmap == authored_images.end() ? nullptr : &bitmap->second;
				const int w = node.width ? node.width : authored ? authored->frame_width() : int(parent.bounds.width() / zoom);
				int h = node.height ? node.height : authored ? authored->height : int(parent.bounds.height() / zoom);
				if(style.visible && node.style == "body" && !style.text.empty()) {
					const auto pixels_per_unit = zoom * node.scale;
					RECT measured{0, 0, std::max(1L, std::lround(w * pixels_per_unit)), 0};
					DrawTextW(out.dc, style.text.data(), int(style.text.size()), &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
					h = std::max(h, int(std::ceil(measured.bottom / pixels_per_unit)));
				}
				const auto scrolled = document == campaign_layout ? campaign_scroll.find(node.parent) : campaign_scroll.end();
				return ui::widget_metrics{w, h, scrolled == campaign_scroll.end() ? 0 : scrolled->second, style.visible};
			});
		for(uint32_t i = root + 1; i < subtree_end; ++i) {
			auto const& node = widgets[i];
			const auto control = find_binding(i);
			if(control == bindings.end()) continue;
			const auto& placement = items[i - root];
			if(!placement.visible) continue;
			const auto visible = intersect(placement.bounds, placement.clip);
			if(visible.empty()) continue;
			const auto style = present(*control);
			const auto bitmap = authored_images.find(node.sprite);
			const auto* rendered = style.replacement ? style.replacement : bitmap == authored_images.end() ? nullptr : &bitmap->second;
			const auto target = control->target;
			const bool clickable = target.action != preview_ui_action::none;
			const bool highlighted = clickable && (hovered == target || focused == target);
			if(document == campaign_layout && node.kind == preview_widget_kind::list) {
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
			if(node.style == "card" || button_surface)
				out.fill(clipped, button_surface && (highlighted || down || style.selected) ? RGB(53, 69, 76) : RGB(33, 48, 57));
			auto text_rect = native_rect(placement.bounds);
			if(rendered && !rendered->rgba.empty()) {
				const unsigned opacity = !style.enabled ? 108u : down ? 165u : highlighted || style.selected ? 255u : 226u;
				const unsigned frame = style.selected && rendered->frames == 2 ? 1 : unsigned(node.frame - 1);
				auto art = native_rect(placement.bounds);
				if(tab_surface) {
					const long padding = std::max(2L, std::lround(3.f * zoom));
					art.left += padding;
					art.top += padding;
					art.bottom -= padding;
					const long width = (art.bottom - art.top) * rendered->frame_width() / std::max(1, rendered->height);
					art.right = std::min(art.right, art.left + width);
					text_rect.left = std::min(text_rect.right, art.right + padding);
				}
				const auto art_clip = native_rect(intersect(logical_rect(art), visible));
				out.blit(*rendered, art, opacity, &art_clip, frame);
			}
			if(!style.text.empty()) {
				const bool centered = node.alignment == ui::alignment::centered;
				const UINT align_text = centered ? DT_CENTER : node.alignment == ui::alignment::right ? DT_RIGHT : DT_LEFT;
				const auto* font = node.font == "vic_18" && installed_date_font ? &date_font : nullptr;
				if(!font) {
					const auto chosen = campaign_fonts.find(node.font);
					if(chosen != campaign_fonts.end()) font = &chosen->second;
				}
				const auto wrap = node.style == "body";
				const auto text_clip = native_rect(intersect(logical_rect(text_rect), visible));
				if(wrap || !font || !font->draw(out, style.text, text_clip, int(std::lround(zoom * font->line_height)), node.alignment)) {
					const int saved = SaveDC(out.dc);
					if(saved) IntersectClipRect(out.dc, clipped.left, clipped.top, clipped.right, clipped.bottom);
					paint_text(style.text, saved ? text_rect : text_clip, node.style == "accent" ? RGB(221, 189, 121) : ink,
						wrap ? DT_WORDBREAK : align_text | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
					if(saved) RestoreDC(out.dc, saved);
				}
			}
			if(style.selected && target.action == preview_ui_action::calendar) {
				const auto bar_top = std::max(clipped.top, clipped.bottom - 2);
				out.fill({clipped.left + 2, bar_top, clipped.right - 2, clipped.bottom}, RGB(221, 189, 121));
			}
			if(clickable && style.enabled && (rendered || button_surface || !style.text.empty())) {
				RECT hit = clipped;
				OffsetRect(&hit, offset.x, offset.y);
				hits.push_back({logical_rect(hit), target});
			}
		}
	}

	template<class Text>
	void paint_date_controls(canvas const& out, preview_ui_document const* document, uint32_t root,
			std::span<const authored_control> bindings, RECT host, int logical_width, std::wstring_view date,
			bool running, unsigned speed, Text paint_text, COLORREF ink, hit_regions& hits, POINT offset = {}) {
		if(!root) return;
		const auto viewport = logical_rect(host);
		const float zoom = std::min(float(layout_dpi) / 96.f, float(viewport.width()) / logical_width);
		const auto present = [&](authored_control const& control) {
			const auto action = control.target.action;
			return authored_presentation{
				document->widgets[control.widget].kind == preview_widget_kind::text ? date : std::wstring_view{},
				nullptr, action == preview_ui_action::slower ? speed > 1 : action == preview_ui_action::faster ? speed < 4 : true,
				action == preview_ui_action::calendar && !running};
		};
		paint_widgets(out, document, root, bindings, {viewport, viewport}, zoom, offset, hits, present, paint_text, ink);
	}

	void paint_campaign_clock(std::wstring_view date, bool running, unsigned speed) {
		const auto bounds = logical_rect(clock_bounds);
		canvas out(bounds.width(), bounds.height());
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate campaign clock surface");
		out.fill({0, 0, out.width, out.height}, RGB(23, 34, 43));
		const auto font = CreateFontW(-scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		const auto previous = font ? SelectObject(out.dc, font) : nullptr;
		SetBkMode(out.dc, TRANSPARENT);
		const auto text = [&](std::wstring_view value, RECT rect, COLORREF ink, UINT format) {
			SetTextColor(out.dc, ink);
			DrawTextW(out.dc, value.data(), int(value.size()), &rect, format | DT_NOPREFIX);
		};
		const auto date_height = std::max(1, out.height - scale(23));
		clock_hits.clear();
		paint_date_controls(out, dashboard_layout, dashboard_root, dashboard_controls, {0, 0, out.width, date_height},
			254, date, running, speed, text, RGB(235, 231, 217), clock_hits, {clock_bounds.left, clock_bounds.top});
		const auto status = (running ? L"Calendar running" : L"Calendar paused") + std::wstring(L" · ") +
			std::to_wstring(speed) + L"×";
		text(status, {scale(10), date_height, out.width, out.height}, RGB(163, 180, 187), DT_SINGLELINE | DT_VCENTER);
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
	static image load_image(preview_sprite const& sprite, Dds load_dds) {
		if(sprite.path.extension() == L".tga") {
			auto bitmap = load_tga(sprite.path);
			if(!sprite.frames || bitmap.width % sprite.frames) return {};
			bitmap.frames = sprite.frames;
			return bitmap;
		}
		if(sprite.path.extension() != L".dds" || !sprite.frames) return {};
		uint32_t width = 0, height = 0;
		const auto handle = load_dds(sprite.path, width, height);
		image result;
		if(handle && width && height && width % sprite.frames == 0 && uint64_t(width) * height <= 1024 * 1024) {
			glBindTexture(GL_TEXTURE_2D, handle);
			result = {int(width), int(height), std::vector<unsigned char>(size_t(width) * height * 4), sprite.frames};
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.rgba.data());
		}
		glDeleteTextures(1, &handle);
		return result;
	}



	template<class Dds>
	void load_widget_images(preview_catalog const& catalog, preview_ui_document const& document,
			std::span<const authored_control> bindings, Dds load_dds) {
		for(auto const& control : bindings) {
			if(!control.widget) continue;
			const auto& sprite = document.widgets[control.widget].sprite;
			if(sprite.empty() || authored_images.contains(sprite)) continue;
			const auto at = catalog.interface_sprites.find(sprite);
			if(at == catalog.interface_sprites.end()) continue;
			auto bitmap = load_image(at->second, load_dds);
			if(!bitmap.rgba.empty()) authored_images.emplace(sprite, std::move(bitmap));
		}
	}

	template<class Dds>
	void initialize_navigation(preview_catalog const& catalog, Dds load_dds) {
		if(auto file = catalog.interface_layouts.find("menubar"); file != catalog.interface_layouts.end()) {
			menubar_layout = &file->second;
			minimap_controls = {{{menubar_layout->find(0, "minimap_bg"), preview_ui_action::none},
				{menubar_layout->find(0, "minimap_pic"), preview_ui_action::minimap}}};
			load_widget_images(catalog, *menubar_layout, minimap_controls, load_dds);
		}
		const auto nav = catalog.interface_layouts.find("minimappanel");
		if(nav == catalog.interface_layouts.end()) return;
		navigation_layout = &nav->second;
		navigation_root = navigation_layout->find(0, "minimap_panel");
		if(!navigation_root) return;
		zoom_controls = {{{navigation_layout->find(navigation_root, "zoom_in"), preview_ui_action::zoom_in},
			{navigation_layout->find(navigation_root, "zoom_out"), preview_ui_action::zoom_out}}};
		load_widget_images(catalog, *navigation_layout, zoom_controls, load_dds);
		if(!lobby_layout) return;
		const auto lobby = lobby_layout->find(0, "lobby");
		const auto source_root = lobby ? lobby_layout->find(lobby, "top") : 0;
		if(!source_root) return;
		constexpr std::array sources{std::pair{"mapmode_terrain", preview_map_mode::terrain},
			std::pair{"mapmode_political", preview_map_mode::political}, std::pair{"mapmode_trade", preview_map_mode::trade},
			std::pair{"mapmode_religion", preview_map_mode::religions}, std::pair{"mapmode_region", preview_map_mode::regions},
			std::pair{"mapmode_culture", preview_map_mode::cultures}};
		std::array<authored_control, sources.size()> icon_sources{};
		for(size_t i = 0; i < sources.size(); ++i) {
			map_mode_controls[i] = {navigation_layout->find(navigation_root, "custom_mapmode_" + std::to_string(i + 1)),
				preview_ui_action::map_mode, unsigned(sources[i].second)};
			icon_sources[i] = {lobby_layout->find(source_root, sources[i].first), preview_ui_action::none};
		}
		load_widget_images(catalog, *navigation_layout, map_mode_controls, load_dds);
		load_widget_images(catalog, *lobby_layout, icon_sources, load_dds);
		for(size_t i = 0; i < icon_sources.size(); ++i) {
			if(!icon_sources[i].widget) continue;
			const auto image_data = authored_images.find(lobby_layout->widgets[icon_sources[i].widget].sprite);
			if(image_data != authored_images.end()) map_mode_art[i] = &image_data->second;
		}
	}

	void paint_navigation(preview_map_mode mode, bool terrain_available) {
		const auto w = navigation_width, h = navigation_height;
		canvas out(w, h, true);
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate navigation surface");
		navigation_hits.clear();
		minimap_bounds = {};
		const preview_ui_rect clip{0, 0, w, h};
		const auto local = [&](int n) { return int(std::lround(n * navigation_scale)); };
		const int right = w - local(13), bottom = h - local(9);
		const POINT screen_origin{navigation_bounds.left, navigation_bounds.top};
		const preview_ui_rect origin{right, bottom, right, bottom};
		const auto use = [&](auto definition, uint32_t root, std::span<const authored_control> bindings, auto presentation) {
			const auto ignore_text = [](std::wstring_view, RECT, COLORREF, UINT) {};
			paint_widgets(out, definition, root, bindings, {origin, clip}, navigation_scale,
				screen_origin, navigation_hits, presentation, ignore_text, RGB(235, 231, 217));
		};
		const auto standard = [](authored_control const&) { return authored_presentation{}; };
		use(menubar_layout, 0, minimap_controls, standard);
		if(navigation_root) {
			use(navigation_layout, navigation_root, zoom_controls, standard);
			use(navigation_layout, navigation_root, map_mode_controls, [&](authored_control const& control) {
				const auto desired = preview_map_mode(control.target.argument);
				const auto index = size_t(&control - map_mode_controls.data());
				return authored_presentation{{}, map_mode_art[index],
					map_mode_art[index] && (desired != preview_map_mode::terrain || terrain_available), mode == desired};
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
		bool draw(canvas const& out, std::wstring_view label, RECT rect, int pixels, ui::alignment alignment = ui::alignment::centered) const {
			const int width = measure(label);
			if(width < 0 || atlas.rgba.empty()) return false;
			unsigned previous = 0;
			const auto scaled = [&](int value) { return MulDiv(value, pixels, line_height); };
			if(scaled(width) > rect.right - rect.left) return false;
						const int origin = alignment == ui::alignment::centered ? int(rect.left + rect.right - scaled(width)) / 2 :
				alignment == ui::alignment::right ? int(rect.right - scaled(width)) : int(rect.left);
			const int top = int(rect.top + rect.bottom - pixels) / 2;
			GdiFlush();
			int advance = 0;
			previous = 0;
			for(const auto character : label) {
				const auto id = unsigned(character);
				const auto& g = glyphs[id];
				advance += kerning[previous * 256 + id];
				const int left = origin + scaled(advance + g.left);
				const int y0 = top + scaled(g.top);
				const int w = scaled(g.width), h = scaled(g.height);
				for(int y = std::max({y0, 0, int(rect.top)}); y < std::min({y0 + h, out.height, int(rect.bottom)}); ++y) {
					for(int x = std::max({left, 0, int(rect.left)}); x < std::min({left + w, out.width, int(rect.right)}); ++x) {
						const auto index = size_t(g.y + (y - y0) * g.height / h) * atlas.width + g.x + (x - left) * g.width / w;
						const auto a = unsigned(atlas.rgba[4 * index + 3]);
						auto* dst = out.pixels + 4 * (size_t(y) * out.width + x);
						constexpr std::array tone{217u, 231u, 235u};
						for(int c = 0; c < 3; ++c)
							dst[c] = static_cast<unsigned char>((tone[c] * a + dst[c] * (255 - a) + 127) / 255);
					}
				}
				advance += g.advance;
				previous = id;
			}
			return true;
		}
	};
	bitmap_font date_font;
	bool installed_date_font = false;
	std::unordered_map<std::string, bitmap_font> campaign_fonts;

	template<class Text>
	void paint_campaign_panel(canvas const& out, preview_catalog const& catalog, unsigned country, uint16_t province,
			bool terrain, bool terrain_available, Text text, COLORREF ink) {
		if(!campaign_root) return;
		const auto subject = inspected_country ? inspected_country : country;
		const auto& entry = catalog.countries.at(subject);
		const bool management = management_page != preview_management_page::inspector;
		const bool province_panel = !management && inspect_province && province;
		const auto& profile = catalog.province_profiles.at(province_panel ? province : 0);
		const bool province_land = province_panel && profile.kind == preview_province_kind::land;
		const auto owner = province_panel ? catalog.owners.at(province) : 0u;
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
		std::wstring context, history;
		const auto province_id = province_panel ? std::to_wstring(profile.original_id) : std::wstring{};
		std::wstring fallback_name;
		std::wstring_view title_value = province_panel ? catalog.names.at(province) : entry.label;
		if(province_panel && title_value.empty()) {
			fallback_name = L"Province " + province_id;
			title_value = fallback_name;
		}
		const auto label = [&](uint32_t id) -> std::wstring const& { return catalog.province_labels.at(id); };
		std::array<std::wstring, 3> development;
		if(province_land)
			for(size_t i = 0; i < development.size(); ++i) development[i] = std::to_wstring(profile.development[i]);
		if(management) {
			title_value = management_page_labels[unsigned(management_page)];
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
				if(!reference.wars.empty()) add_rows(reference.wars);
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
			const auto controller = catalog.controllers.at(province);
			switch(profile.kind) {
			case preview_province_kind::land: context = owner ? L"Owner · " + catalog.countries.at(owner).name : L"Unowned"; break;
			case preview_province_kind::impassable: context = L"Impassable province"; break;
			case preview_province_kind::sea: context = L"Sea zone"; break;
			case preview_province_kind::lake: context = L"Lake"; break;
			}
			if(controller && controller != owner) context += L"  |  Controller · " + catalog.countries.at(controller).name;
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
			add_detail(L"Cores · ", profile.cores);
			add_detail(L"Claims · ", profile.claims);
		} else {
			if(entry.capital) context = L"Capital · " + catalog.names.at(entry.capital);
			history = std::to_wstring(entry.owned) + L" provinces · " + std::to_wstring(entry.total_development) +
				L" development\r\n" + entry.profile;
		}
		const std::array values{
			std::pair<std::string_view, std::wstring_view>{"country_name", entry.name},
			std::pair<std::string_view, std::wstring_view>{"player_name", catalog.countries.at(country).name},
			std::pair<std::string_view, std::wstring_view>{"province_id", province_id},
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
			std::pair<std::string_view, std::wstring_view>{"inspector_title", title_value},
			std::pair<std::string_view, std::wstring_view>{"inspector_context", context},
			std::pair<std::string_view, std::wstring_view>{"inspector_history", history},
			std::pair<std::string_view, std::wstring_view>{"inspector_toggle", management ? L"Return to inspector" : province_panel ? L"Country information" : L"Province information"},
			std::pair<std::string_view, std::wstring_view>{"terrain_toggle", terrain ? L"Political map" : L"Terrain map"}};
		const auto present = [&](authored_control const& control) {
			const auto& node = campaign_layout->widgets[control.widget];
			const auto value = std::ranges::find_if(values, [&](auto const& member) { return member.first == node.binding; });
			auto visual = authored_presentation{};
			visual.text = value != values.end() ? value->second : std::wstring_view(campaign_labels[control.widget - campaign_root]);
						if(node.binding == "country_flag" && !province_panel && panel_flag) visual.replacement = panel_flag;
			if(node.binding == "inspector_flag") visual.replacement = panel_flag;
			visual.selected = control.target.action == preview_ui_action::management &&
				control.target.argument == unsigned(management_page);
			visual.visible = node.condition.empty() ||
				(node.condition == "inspection_switch_available" && (management || province)) ||
								(node.condition == "country_flag_available" && !province_panel && panel_flag) ||
				(node.condition == "inspector_flag_available" && panel_flag) ||
				(node.condition == "province_owner_available" && owner) ||
				(node.condition == "province_land" && province_land) ||
				(node.condition == "compact_history" && !province_land) ||
				(node.condition == "province_selected" && province) ||
				(node.condition == "terrain_available" && terrain_available) ||
				(node.condition == "country_inspector" && !management && !province_panel) ||
				(node.condition == "province_inspector" && province_panel);
			return visual;
		};
		const preview_ui_rect surface{0, 0, panel_width, panel_height - scale(49)};
		const auto& root = campaign_layout->widgets[campaign_root];
		const float zoom = float(layout_dpi) / 96.f;
		const auto host = place_widget(root, {surface, surface}, zoom,
			root.width ? root.width : int(surface.width() / zoom), root.height ? root.height : int(surface.height() / zoom));
		campaign_scroll_regions.clear();
		paint_widgets(out, campaign_layout, campaign_root, campaign_controls, host, zoom, {}, targets, present, text, ink);
		for(auto const& region : campaign_scroll_regions) {
			if(!region.limit) continue;
			const auto current = campaign_scroll.find(region.widget);
			const int offset = current == campaign_scroll.end() ? 0 : std::clamp(current->second, 0, region.limit);
			const int span = region.bounds.height(), grip = std::clamp(span * span / (span + region.limit), std::min(span, scale(10)), span);
			const int x = region.bounds.right - scale(3);
			const int top = region.bounds.top + (span - grip) * offset / region.limit;
			out.fill({x, region.bounds.top, region.bounds.right, region.bounds.bottom}, RGB(22, 32, 39));
			out.fill({x, top, region.bounds.right, top + grip}, RGB(119, 147, 156));
		}
		if(tooltip) {
			const auto source = std::ranges::find(campaign_controls, hovered, &authored_control::target);
			if(source != campaign_controls.end()) {
				const auto& help = campaign_tooltips[source->widget - campaign_root];
				const auto region = std::ranges::find(targets, hovered, &ui::target_region<preview_ui_target>::token);
				if(!help.empty() && region != targets.end()) {
					const int y = std::min(region->area.bottom + scale(4), int(surface.bottom) - scale(42));
					const RECT box{scale(22), y, panel_width - scale(22), y + scale(42)};
					out.fill(box, RGB(10, 18, 24));
					text(help, box, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
				}
			}
		}
	}

	void paint_campaign(preview_catalog const& catalog, unsigned country, uint16_t province,
			bool terrain, bool terrain_available, canvas const& out, auto const& area, auto const& text, auto const& button,
			COLORREF ink, COLORREF accent, HFONT body, HFONT title) {
		SelectObject(out.dc, title);
		text(L"Mercator", area(14, 63), ink);
		SelectObject(out.dc, body);
		const auto& entry = catalog.countries.at(country);
		text(L"Campaign preview · " + entry.name, area(62, 84), accent);

		paint_campaign_panel(out, catalog, country, province, terrain, terrain_available, text, ink);
		const int left = area(0, 0).left;
		button(L"Return to country selection", {left, panel_height - scale(47), area(0, 0).right, panel_height - scale(12)},
			preview_ui_action::back);
	}

	int scale(int n) const { return MulDiv(n, int(layout_dpi), 96); }
	int list_top() const { return scale(panel_height < scale(690) ? 415 : 432); }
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

	void rasterize(preview_catalog const& catalog, unsigned country, uint16_t province, std::wstring_view date,
			bool terrain, bool terrain_available, bool running, unsigned speed) {
		canvas out(panel_width, panel_height);
		if(!out.dc || !out.bitmap || !out.previous || !out.pixels) throw std::runtime_error("Cannot allocate Mercator UI surface");
		const COLORREF ink = RGB(235, 231, 217), accent = RGB(221, 189, 121), mute = RGB(163, 180, 187);
		const COLORREF panel = RGB(23, 34, 43), card = RGB(33, 48, 57), line = RGB(53, 69, 76);
		const int margin = scale(22), right = panel_width - margin, mid = panel_width / 2;
		const auto area = [&](int top, int bottom) { return RECT{margin, scale(top), right, scale(bottom)}; };
		out.fill({0, 0, panel_width, panel_height}, panel);
		out.fill({panel_width - 1, 0, panel_width, panel_height}, line);
		const auto body = CreateFontW(-scale(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		const auto title = CreateFontW(-scale(33), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Georgia");
		const auto old_font = SelectObject(out.dc, body);
		SetBkMode(out.dc, TRANSPARENT);
		const auto text = [&](std::wstring_view value, RECT rect, COLORREF color, UINT format = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS) {
			SetTextColor(out.dc, color);
			DrawTextW(out.dc, value.data(), int(value.size()), &rect, format | DT_NOPREFIX);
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
		if(campaign_country) {
			paint_campaign(catalog, country, province, terrain, terrain_available, out, area, text, button,
				ink, accent, body, title);
		} else {
		SelectObject(out.dc, title);
		text(L"Mercator", area(14, 63), ink);
		SelectObject(out.dc, body);
		text(L"Choose a country", area(62, 84), accent);
		const auto date_rect = area(90, 122);
		out.fill(date_rect, card);
		const auto date_half = std::min(scale(140), int(date_rect.right - date_rect.left) / 2);
		if(lobby_date_root) {
			paint_date_controls(out, lobby_layout, lobby_date_root, lobby_date_controls,
				{mid - date_half, date_rect.top, mid + date_half, date_rect.bottom}, 280, date, running, speed, text, ink, targets);
		} else if(!installed_date_font || !date_font.draw(out, date, date_rect, scale(18))) {
			text(date, date_rect, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		}
		button(L"Fit world", {margin, scale(131), mid - scale(4), scale(160)}, preview_ui_action::fit);
		button(terrain ? L"Political map" : L"Terrain map", {mid + scale(4), scale(131), right, scale(160)},
			preview_ui_action::terrain, terrain_available);
		const auto small = scale(34);
		button(L"−", {margin, scale(166), margin + small, scale(195)}, preview_ui_action::slower, speed > 1);
		button(L"+", {right - small, scale(166), right, scale(195)}, preview_ui_action::faster, speed < 4);
		button((running ? L"Pause calendar" : L"Run calendar") + std::wstring(L" · ") + std::to_wstring(speed) + L"×",
			{margin + small + scale(4), scale(166), right - small - scale(4), scale(195)}, preview_ui_action::calendar);

		const auto& entry = catalog.countries.at(country);
		const bool compact = panel_height < scale(690);
		if(country) {
			out.fill(area(208, compact ? 365 : 379), card);

			const auto inset = margin + scale(11), name_left = inset + scale(flag.rgba.empty() ? 0 : 53);
			out.contain(flag, {inset, scale(214), inset + scale(42), scale(254)}, 255);
			text(entry.name, {name_left, scale(213), right - scale(8), scale(236)}, ink);
			text(simple_fs::utf8_to_native(entry.tag), {name_left, scale(235), right - scale(8), scale(251)}, accent);
			std::wstring facts = std::to_wstring(entry.owned) + L" provinces · " +
				std::to_wstring(entry.total_development) + L" development";
			if(!development_icon.rgba.empty()) out.blit(development_icon, {inset, scale(257), inset + scale(15), scale(272)});
			text(facts, {inset + scale(development_icon.rgba.empty() ? 0 : 20), scale(253), right - scale(8), scale(278)}, ink);
			if(entry.capital && entry.capital < catalog.names.size())
				text(L"Capital · " + catalog.names[entry.capital], {inset, scale(276), right - scale(8), scale(297)}, ink);
			text(entry.profile, {inset, scale(299), right - scale(9), scale(compact ? 363 : 375)}, mute, DT_WORDBREAK);
		} else {
			text(L"Select on the map or in the country list.", area(208, 246), mute);
		}
		if(province && province < catalog.names.size())
			text(L"Province · " + catalog.names[province], area(compact ? 367 : 381, compact ? 389 : 405), mute);
		text(L"Countries", area(compact ? 390 : 406, compact ? 414 : 431), accent);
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
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, panel_width, panel_height, 0, GL_BGRA, GL_UNSIGNED_BYTE, out.pixels);
	}

public:
	bool active = false;
	preview_ui_target pressed{};
	bool tracking_press = false;

	template<class Dds>
	void initialize(preview_catalog const& catalog, Dds load_dds) {
		for(unsigned id = 1; id < catalog.countries.size(); ++id)
			if(catalog.countries[id].owned) rows.push_back(id);
		std::ranges::sort(rows, [&](unsigned lhs, unsigned rhs) {
			return catalog.countries[lhs].label < catalog.countries[rhs].label;
		});
		date_frame = load_image(catalog.ui_date_frame, load_dds);
		installed_date_font = date_font.load(catalog, catalog.ui_date_font, load_dds);
		campaign_button = load_image(catalog.ui_campaign_button, load_dds);
		development_icon = load_image({catalog.development_sprite}, load_dds);
		if(const auto found = catalog.interface_layouts.find("frontend"); found != catalog.interface_layouts.end()) {
			lobby_layout = &found->second;
			lobby_date_root = lobby_layout->find(0, "datewidget");
			if(lobby_date_root) {
				lobby_date_controls = {{{lobby_layout->find(lobby_date_root, "selectdate_bg"), preview_ui_action::none},
					{lobby_layout->find(lobby_date_root, "startdatelabel"), preview_ui_action::none}}};
			}
		}
		if(const auto found = catalog.interface_layouts.find("speed_controls"); found != catalog.interface_layouts.end()) {
			dashboard_layout = &found->second;
			dashboard_root = dashboard_layout->find(0, "speed_controls");
			constexpr std::array names{"icon_date_bg", "button_pause", "DateText", "button_speedup", "button_speeddown"};
			constexpr std::array actions{preview_ui_action::none, preview_ui_action::calendar, preview_ui_action::none,
				preview_ui_action::faster, preview_ui_action::slower};
			for(size_t i = 0; dashboard_root && i < names.size(); ++i) {
				const auto id = dashboard_layout->find(dashboard_root, names[i]);
				dashboard_controls[i] = {id, actions[i]};
				if(!id) continue;
				const auto& sprite = dashboard_layout->widgets[id].sprite;
				if(const auto match = catalog.interface_sprites.find(sprite); match != catalog.interface_sprites.end() && match->second.frames == 1) {
					auto bitmap = load_image(match->second, load_dds);
					if(!bitmap.rgba.empty()) authored_images.emplace(sprite, std::move(bitmap));
				}
			}
		}
		initialize_navigation(catalog, load_dds);
		if(const auto found = catalog.interface_layouts.find("mercator_campaign"); found != catalog.interface_layouts.end()) {
			campaign_layout = &found->second;
			campaign_root = campaign_layout->find(0, "mercator_campaign");
			if(campaign_root) {
				constexpr std::array actions{
										std::pair{"inspect", preview_ui_action::inspect}, std::pair{"inspect_owner", preview_ui_action::inspect_owner},
					std::pair{"map_modes", preview_ui_action::map_modes},
					std::pair{"terrain", preview_ui_action::terrain}, std::pair{"fit", preview_ui_action::fit},
					std::pair{"calendar", preview_ui_action::calendar}, std::pair{"back", preview_ui_action::back}};
								campaign_labels.resize(campaign_layout->widgets[campaign_root].subtree_end - campaign_root);
				campaign_tooltips.resize(campaign_labels.size());
				constexpr std::array page_names{"inspector", "government", "diplomacy", "economy", "military"};
				static_assert(page_names.size() == management_page_labels.size());
				for(uint32_t i = campaign_root + 1; i < campaign_layout->widgets[campaign_root].subtree_end; ++i) {
					const auto& node = campaign_layout->widgets[i];
					const auto action = std::ranges::find(actions, node.action, &std::pair<char const*, preview_ui_action>::first);
					if(node.action == "open_page") {
						const auto found_page = std::ranges::find(page_names, node.argument);
						campaign_controls.emplace_back(i, found_page == page_names.end() ? preview_ui_action::none : preview_ui_action::management,
							unsigned(found_page - page_names.begin()));
					} else {
						campaign_controls.emplace_back(i, action == actions.end() ? preview_ui_action::none : action->second);
					}
					campaign_labels[i - campaign_root] = simple_fs::utf8_to_native(node.text);
					campaign_tooltips[i - campaign_root] = simple_fs::utf8_to_native(node.tooltip);
					if(node.font.empty() || node.font == "vic_18" || campaign_fonts.contains(node.font) ||
							node.font.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != node.font.npos) continue;
					bitmap_font selected_font;
					const auto font_file = std::filesystem::path(L"gfx/fonts") / (simple_fs::utf8_to_native(node.font) + L".fnt");
					if(selected_font.load(catalog, font_file, load_dds)) campaign_fonts.emplace(node.font, std::move(selected_font));
				}
				load_widget_images(catalog, *campaign_layout, campaign_controls, load_dds);
			}
		}
		if(lobby_date_controls[0].widget)
			authored_images.emplace(lobby_layout->widgets[lobby_date_controls[0].widget].sprite, std::move(date_frame));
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

	void release() const {
		glDeleteProgram(program);
		glDeleteVertexArrays(1, &vao);
		const std::array release_textures{texture, navigation_texture, clock_texture, marker_texture};
		glDeleteTextures(GLsizei(release_textures.size()), release_textures.data());
	}
	bool has_date_frame() const {
		if(!lobby_date_controls[0].widget) return false;
		const auto found = authored_images.find(lobby_layout->widgets[lobby_date_controls[0].widget].sprite);
		return found != authored_images.end() && !found->second.rgba.empty();
	}
	bool has_authored_clock() const {
		if(!dashboard_root) return false;
		return std::ranges::all_of(dashboard_controls, [&](auto const& control) {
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
	void enter_campaign(unsigned country) { campaign_country = country; inspected_country = 0; inspect_province = false; management_page = preview_management_page::inspector; focused = {}; campaign_scroll.clear(); hover({}); invalidate(); }
	void exit_campaign() { campaign_country = 0; inspected_country = 0; inspect_province = false; management_page = preview_management_page::inspector; focused = {}; navigation_hits.clear(); clock_hits.clear(); minimap_bounds = {}; hover({}); invalidate(); }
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
	void open_management(preview_management_page page) {
		if(!campaign_country || page >= preview_management_page::count) return;
		management_page = page;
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
	bool has_date_font() const { return installed_date_font; }
	bool has_campaign_button() const { return !campaign_button.rgba.empty(); }
	bool has_flag() const { return !flag.rgba.empty(); }
	int scroll_origin() const { return first_row; }
	int width() const { return panel_width; }

	void resize(int width, int height, UINT dpi) {
		dpi = std::clamp(dpi, 96u, 240u);
		// At high DPI and a small window, keep room for the map and usable rows.
		dpi = std::clamp(std::min({dpi, UINT(MulDiv(width, 96, 650)), UINT(MulDiv(height, 96, 533))}), 72u, 240u);
		const int rail = std::max(1, std::min(MulDiv(414, int(dpi), 96), width * 3 / 5));
		const auto nav_scale = std::min(float(dpi) / 96.f, float(std::max(0, width - rail - 32)) / 348.f);
		const int nav_w = int(std::lround(348.f * nav_scale)), nav_h = int(std::lround(247.f * nav_scale));
		const int inset = MulDiv(12, int(dpi), 96);
		const RECT nav_bounds{width - inset - nav_w, height - inset - nav_h, width - inset, height - inset};
		const int clock_width = std::min(MulDiv(260, int(dpi), 96), std::max(0, width - rail - 2 * inset));
		const int clock_height = MulDiv(89, int(dpi), 96);
		const RECT resized_clock{width - inset - clock_width, inset, width - inset, inset + clock_height};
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
		if(panel_width == rail && panel_height == height && layout_dpi == dpi) return;
		layout_dpi = dpi;
		panel_width = rail;
		panel_height = height;
		dirty = true;
		targets.clear();
	}
	void invalidate() { dirty = true; navigation_dirty = true; clock_dirty = true; }
	void select(unsigned country) { reveal(country); invalidate(); }
	bool covers(int x, int y) const {
		if(!active) return false;
		if(x >= 0 && y >= 0 && x < panel_width && y < panel_height) return true;
		const POINT cursor{x, y};
		return campaign_country && (PtInRect(&clock_bounds, cursor) ||
			(navigation_scale >= .5f && PtInRect(&navigation_bounds, cursor)));
	}
	preview_ui_target hit(int x, int y) const {
		if(campaign_country) {
			const auto clock_control = ui::hit_test<preview_ui_target>(clock_hits, x, y, true);
			if(clock_control.action != preview_ui_action::none) return clock_control;
			const auto nav = ui::hit_test<preview_ui_target>(navigation_hits, x, y, true);
			if(nav.action != preview_ui_action::none) return nav;
		}
		return ui::hit_test<preview_ui_target>(targets, x, y, true);
	}
	std::optional<POINT> point(preview_ui_target target) const {
		const auto locate = [target](hit_regions const& regions) -> std::optional<POINT> {
			for(auto const& region : regions)
				if(region.token == target && region.enabled) return POINT{(region.area.left + region.area.right) / 2,
					(region.area.top + region.area.bottom) / 2};
			return std::nullopt;
		};
		if(campaign_country) {
			if(const auto point = locate(clock_hits)) return point;
			if(const auto point = locate(navigation_hits)) return point;
		}
		return locate(targets);
	}
	void cycle_focus(bool backwards) {
		hit_regions choices = clock_hits;
		choices.insert(choices.end(), targets.begin(), targets.end());
		if(campaign_country)
			for(auto const& region : navigation_hits)
				if(region.token.action != preview_ui_action::minimap) choices.push_back(region);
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
		wheel_remainder += delta;
		const int steps = wheel_remainder / WHEEL_DELTA;
		wheel_remainder %= WHEEL_DELTA;
		if(campaign_country) {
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
		if(!tooltip && hovered.action != preview_ui_action::none &&
				std::chrono::steady_clock::now() - hover_since >= std::chrono::milliseconds(550)) {
			tooltip = true;
			dirty = true;
		}
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		if(dirty) {
			rasterize(catalog, country, province, date, terrain, terrain_available, running, speed);
			dirty = false;
		}
		const bool srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_CULL_FACE);
		glViewport(0, 0, width, height);
		glUseProgram(program);
		glUniform2f(panel_extent, float(panel_width) / width, float(panel_height) / height);
		glBindVertexArray(vao);
		glBindTexture(GL_TEXTURE_2D, texture);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		if(campaign_country && !IsRectEmpty(&clock_bounds)) {
			if(clock_dirty) paint_campaign_clock(date, running, speed);
			glViewport(clock_bounds.left, height - clock_bounds.bottom,
				clock_bounds.right - clock_bounds.left, clock_bounds.bottom - clock_bounds.top);
			glUniform2f(panel_extent, 1.f, 1.f);
			glBindTexture(GL_TEXTURE_2D, clock_texture);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			glViewport(0, 0, width, height);
		}
		if(campaign_country && navigation_scale >= .5f) {
			if(navigation_dirty || rendered_navigation_mode != mode) paint_navigation(mode, terrain_available);
			draw_navigation(height, camera);
			glViewport(0, 0, width, height);
		}
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
};
} // namespace extension
