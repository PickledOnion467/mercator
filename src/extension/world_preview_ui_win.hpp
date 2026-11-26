#pragma once

namespace extension {

enum class preview_ui_action { none, country, fit, terrain, calendar, slower, faster, campaign, back, inspect, map_modes };

struct preview_ui_target {
	preview_ui_action action{};
	unsigned country = 0;
	bool operator==(preview_ui_target const&) const = default;
};

// The panel caches a single opaque surface. World state changes and pointer
// transitions invalidate it; drawing a stationary panel only submits one quad.
class preview_world_interface {
	struct image {
		int width = 0, height = 0;
		std::vector<unsigned char> rgba;
	};
	struct canvas {
		HDC dc = CreateCompatibleDC(nullptr);
		HBITMAP bitmap = nullptr;
		HGDIOBJ previous = nullptr;
		unsigned char* pixels = nullptr;
		int width, height;

		canvas(int w, int h) : width(w), height(h) {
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
			const auto span = std::min(w, long(MulDiv(h, source.width, source.height)));
			const auto rise = std::min(h, long(MulDiv(w, source.height, source.width)));
			const auto x = rect.left + (w - span) / 2, y = rect.top + (h - rise) / 2;
			blit(source, {x, y, x + span, y + rise}, opacity);
		}
		void blit(image const& source, RECT rect, unsigned opacity = 255, RECT const* clip = nullptr) const {
			if(source.rgba.empty()) return;
			GdiFlush();
			if(clip && (clip->left >= clip->right || clip->top >= clip->bottom)) return;
			const auto visible = clip ? *clip : rect;
			for(int y = std::max(0L, visible.top); y < std::min(long(height), visible.bottom); ++y) {
				const auto row = size_t(y - rect.top) * source.height / (rect.bottom - rect.top);
				for(int x = std::max(0L, visible.left); x < std::min(long(width), visible.right); ++x) {
					const auto i = 4 * (row * source.width + size_t(x - rect.left) * source.width / (rect.right - rect.left));
					const auto a = unsigned(source.rgba[i + 3]) * opacity / 255;
					auto* out = pixels + 4 * (size_t(y) * width + x);
					for(int c = 0; c < 3; ++c)
						out[c] = static_cast<unsigned char>((source.rgba[i + 2 - c] * a + out[c] * (255 - a) + 127) / 255);
				}
			}
		}
	};

	GLuint program = 0, vao = 0, texture = 0;
	GLint panel_extent = -1;
	int panel_width = 0, panel_height = 0;
	UINT layout_dpi = 96;
	bool dirty = true;
	int first_row = 0, wheel_remainder = 0;
	std::vector<unsigned> rows;
	std::vector<std::pair<RECT, preview_ui_target>> targets;
	preview_ui_target hovered{};
	bool tooltip = false;
	std::chrono::steady_clock::time_point hover_since{};
	image date_frame, campaign_button, development_icon, flag;
	unsigned flag_country = 0;

	struct authored_control {
		uint32_t widget = 0;
		preview_ui_action action{};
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

	static RECT native_rect(preview_ui_rect r) { return {r.left, r.top, r.right, r.bottom}; }
	static preview_ui_rect logical_rect(RECT r) { return {r.left, r.top, r.right, r.bottom}; }

	template<class Text>
	void paint_widgets(canvas const& out, preview_ui_document const* document, uint32_t root,
			std::span<const authored_control> bindings, RECT host, int logical_width,
			std::wstring_view date, bool running, unsigned speed, Text text, COLORREF ink) {
		if(!document || !root || host.right <= host.left || host.bottom <= host.top) return;
		const auto& widgets = document->widgets;
		const auto subtree_end = widgets[root].subtree_end;
		std::vector<preview_layout_item> items(subtree_end - root);
		const auto viewport = logical_rect(host);
		items[0] = {viewport, viewport};
		const float zoom = std::min(float(layout_dpi) / 96.f, float(viewport.width()) / logical_width);
		for(uint32_t i = root + 1; i < subtree_end; ++i) {
			const auto& node = widgets[i];
			auto parent = items[node.parent - root];
			if(widgets[node.parent].clip_children) parent.clip = intersect(parent.bounds, parent.clip);
			const auto bitmap = authored_images.find(node.sprite);
			const auto* image_data = bitmap == authored_images.end() ? nullptr : &bitmap->second;
			const int w = node.width ? node.width : image_data ? image_data->width : int(parent.bounds.width() / zoom);
			const int h = node.height ? node.height : image_data ? image_data->height : int(parent.bounds.height() / zoom);
			auto& placement = items[i - root];
			placement = place_preview_widget(node, parent, zoom, w, h);
			const auto visible = intersect(placement.bounds, placement.clip);
			if(visible.empty()) continue;
			const auto control = std::ranges::find(bindings, i, &authored_control::widget);
			if(control == bindings.end()) continue;
			const preview_ui_target target{control->action};
			const bool enabled = target.action == preview_ui_action::slower ? speed > 1 :
				target.action == preview_ui_action::faster ? speed < 4 : true;
						const bool down = target.action != preview_ui_action::none && pressed == target && tracking_press && hovered == target;
			const bool highlighted = target.action != preview_ui_action::none && hovered == target;
			const auto clipped = native_rect(visible);
			if(image_data) {
				const auto opacity = !enabled ? 110 : down ? 165 : highlighted ? 255 : 218;
				out.blit(*image_data, native_rect(placement.bounds), unsigned(opacity), &clipped);
			}
			if(node.kind == preview_widget_kind::text) {
				const auto size = int(std::lround(zoom * 18.f));
				const bool centered = node.alignment == ui::alignment::centered;
				const UINT align_text = centered ? DT_CENTER : node.alignment == ui::alignment::right ? DT_RIGHT : DT_LEFT;
				if(!centered || !installed_date_font || !date_font.draw(out, date, clipped, size))
					text(date, clipped, ink, align_text | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			}
			if(target.action == preview_ui_action::calendar && !running) {
				const auto bar_top = clipped.top + 3, bar_bottom = clipped.bottom - 3;
				if(bar_top < bar_bottom) out.fill({clipped.left + 2, bar_top, clipped.left + 4, bar_bottom}, RGB(221, 189, 121));
			}
			if(target.action != preview_ui_action::none && enabled) targets.emplace_back(clipped, target);
		}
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
		if(sprite.path.extension() == L".tga") return load_tga(sprite.path);
		if(sprite.path.extension() != L".dds") return {};
		uint32_t width = 0, height = 0;
		const auto handle = load_dds(sprite.path, width, height);
		image result;
		if(handle && width && height && uint64_t(width) * height <= 1024 * 1024) {
			glBindTexture(GL_TEXTURE_2D, handle);
			result = {int(width), int(height), std::vector<unsigned char>(size_t(width) * height * 4)};
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.rgba.data());
		}
		glDeleteTextures(1, &handle);
		return result;
	}


	struct bitmap_font {
		struct glyph { int x, y, width, height, left, top, advance; };
		int line_height = 0;
		image atlas;
		std::array<glyph, 256> glyphs{};
		std::vector<int8_t> kerning;

		bool load(preview_catalog const& catalog) {
			if(catalog.ui_date_font.empty()) return false;
			const auto definition = catalog.ui_date_font;
			const auto page = definition.parent_path() / (definition.stem().wstring() + L".tga");
			atlas = load_tga(catalog.asset(page));
			std::ifstream metrics(catalog.asset(definition));
			if(atlas.rgba.empty() || !metrics) return false;
			int atlas_rows = 0, columns = 0;
			kerning.assign(256 * 256, 0);
			for(std::string line; std::getline(metrics, line);) {
				const auto field = [&](std::string_view key) {
					int value = 0;
					const auto at = line.find(key);
					if(at != line.npos)
						std::from_chars(line.data() + at + key.size(), line.data() + line.size(), value);
					return value;
				};
				if(line.starts_with("common ")) {
					line_height = field(" lineHeight=");
					columns = field(" scaleW=");
					atlas_rows = field(" scaleH=");
					if(field(" pages=") != 1 || line_height < 1 || line_height > 128) return false;
				} else if(line.starts_with("char ")) {
					const auto id = unsigned(field(" id="));
					if(id >= glyphs.size() || field(" page=")) continue;
					glyph data{field(" x="), field(" y="), field(" width="), field(" height="),
						field(" xoffset="), field(" yoffset="), field(" xadvance=")};
					if(data.x >= 0 && data.y >= 0 && data.x < columns && data.y < atlas_rows && data.width >= 0 && data.height >= 0 &&
							data.width <= columns - data.x && data.height <= atlas_rows - data.y && data.advance > 0 && data.advance < 128 &&
							data.left >= -128 && data.left <= 128 && data.top >= -128 && data.top <= 128) glyphs[id] = data;
				} else if(line.starts_with("kerning ")) {
					const auto first = unsigned(field(" first=")), second = unsigned(field(" second="));
					const auto amount = field(" amount=");
					if(first < 256 && second < 256 && amount >= -64 && amount <= 64)
						kerning[first * 256 + second] = int8_t(amount);
				}
			}
			return atlas_rows == atlas.height && columns == atlas.width && glyphs['A'].advance && glyphs['0'].advance;
		}
		bool draw(canvas const& out, std::wstring_view label, RECT rect, int pixels) const {
			if(!line_height || atlas.rgba.empty() || kerning.empty() || !glyphs['A'].advance) return false;
			int width = 0;
			unsigned previous = 0;
			for(const auto character : label) {
				const auto id = unsigned(character);
				if(id >= glyphs.size() || !glyphs[id].advance) return false;
				width += glyphs[id].advance + kerning[previous * 256 + id];
				previous = id;
			}
			const auto scaled = [&](int value) { return MulDiv(value, pixels, line_height); };
			if(scaled(width) > rect.right - rect.left) return false;
			const int origin = int(rect.left + rect.right - scaled(width)) / 2;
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

	void paint_campaign(preview_catalog const& catalog, unsigned country, uint16_t province, std::wstring_view detail,
			std::wstring_view date, bool terrain, bool terrain_available, bool running, unsigned speed,
			canvas const& out, auto const& area, auto const& text, auto const& button,
			COLORREF ink, COLORREF accent, COLORREF mute, COLORREF card, HFONT body, HFONT title) {
		SelectObject(out.dc, title);
		text(L"Mercator", area(14, 63), ink);
		SelectObject(out.dc, body);
		const auto& entry = catalog.countries.at(country);
		text(L"Campaign preview · " + entry.name, area(62, 84), accent);
		paint_widgets(out, dashboard_layout, dashboard_root, dashboard_controls, area(88, 154),
			254, date, running, speed, text, ink);
		text((running ? L"Calendar running" : L"Calendar paused") + std::wstring(L" · ") + std::to_wstring(speed) + L"×",
			area(150, 173), mute);
		button(L"Map modes", area(184, 214), preview_ui_action::map_modes);
		out.fill(area(228, 404), card);
		const int left = area(0, 0).left;
		const int inset = left + scale(10);
		const int edge = area(0, 0).right - scale(10);
		if(inspect_province && province) {
			const auto owner = catalog.owners.at(province), controller = catalog.controllers.at(province);
			const auto& name = catalog.names.at(province);
			text(name.empty() ? L"Province" : name, {inset, scale(233), edge, scale(259)}, ink);
			text(owner ? L"Owner · " + catalog.countries[owner].name : L"Unowned",
				{inset, scale(260), edge, scale(278)}, accent);
			if(controller && controller != owner)
				text(L"Controller · " + catalog.countries[controller].name, {inset, scale(278), edge, scale(297)}, ink);
			text(detail, {inset, scale(controller && controller != owner ? 299 : 281), edge, scale(400)}, mute, DT_WORDBREAK);
		} else {
			out.contain(flag, {inset, scale(235), inset + scale(38), scale(273)}, 255);
			text(entry.label, {inset + scale(48), scale(235), edge, scale(259)}, ink);
			if(entry.capital) text(L"Capital · " + catalog.names.at(entry.capital), {inset + scale(48), scale(257), edge, scale(278)}, accent);
			text(std::to_wstring(entry.owned) + L" provinces · " + std::to_wstring(entry.total_development) + L" development",
				{inset, scale(279), edge, scale(298)}, ink);
			text(entry.profile, {inset, scale(300), edge, scale(373)}, mute, DT_WORDBREAK);
		}
		button(inspect_province ? L"Country information" : L"Province information", area(411, 442),
			preview_ui_action::inspect, province != 0);
		button(terrain ? L"Political map" : L"Terrain map", area(450, 481), preview_ui_action::terrain, terrain_available);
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

	void rasterize(preview_catalog const& catalog, unsigned country, uint16_t province, std::wstring_view detail, std::wstring_view date,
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
				out.fill(rect, enabled && hovered == target ? line : card);
			text(label, rect, enabled ? ink : mute, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			if(enabled || action == preview_ui_action::campaign) targets.emplace_back(rect, target);
		};
		if(country && flag_country != country) {
			auto const& path = catalog.countries.at(country).flag;
			flag = path.empty() ? image{} : load_tga(catalog.asset(path));
			flag_country = country;
		}
		if(campaign_country) {
			paint_campaign(catalog, country, province, detail, date, terrain, terrain_available, running, speed,
				out, area, text, button, ink, accent, mute, card, body, title);
		} else {
		SelectObject(out.dc, title);
		text(L"Mercator", area(14, 63), ink);
		SelectObject(out.dc, body);
		text(L"Choose a country", area(62, 84), accent);
		const auto date_rect = area(90, 122);
		out.fill(date_rect, card);
		const auto date_half = std::min(scale(140), int(date_rect.right - date_rect.left) / 2);
		if(lobby_date_root) {
			paint_widgets(out, lobby_layout, lobby_date_root, lobby_date_controls,
				{mid - date_half, date_rect.top, mid + date_half, date_rect.bottom}, 280, date, running, speed, text, ink);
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
			out.fill(bounds, id == country || hovered == target ? line : card);
			out.fill({margin, top, margin + scale(3), bounds.bottom}, candidate.color & 0xffffff);
			text(candidate.label, {margin + scale(12), top, right - scale(8), bounds.bottom}, ink);
			targets.emplace_back(bounds, target);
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
		installed_date_font = date_font.load(catalog);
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
in vec2 uv;
out vec4 color;
void main() { color = vec4(texture(panel, uv).rgb, 1.0); }
)");
		if(!program) throw std::runtime_error("Cannot compile Mercator UI panel shader");
		panel_extent = glGetUniformLocation(program, "panel_extent");
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "panel"), 0);
		glGenVertexArrays(1, &vao);
		glGenTextures(1, &texture);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}

	void release() const {
		glDeleteProgram(program);
		glDeleteVertexArrays(1, &vao);
		glDeleteTextures(1, &texture);
	}
	bool has_date_frame() const {
		if(!lobby_date_controls[0].widget) return false;
		const auto found = authored_images.find(lobby_layout->widgets[lobby_date_controls[0].widget].sprite);
		return found != authored_images.end() && !found->second.rgba.empty();
	}
	bool has_authored_clock() const { return dashboard_root && authored_images.size() >= 5; }
	unsigned playing_country() const { return campaign_country; }
	void enter_campaign(unsigned country) { campaign_country = country; inspect_province = false; hover({}); invalidate(); }
	void exit_campaign() { campaign_country = 0; inspect_province = false; hover({}); invalidate(); }
	void show_province() { inspect_province = true; invalidate(); }
	void toggle_inspector() { inspect_province = !inspect_province; invalidate(); }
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
		if(panel_width == rail && panel_height == height && layout_dpi == dpi) return;
		layout_dpi = dpi;
		panel_width = rail;
		panel_height = height;
		dirty = true;
		targets.clear();
	}
	void invalidate() { dirty = true; }
	void select(unsigned country) { reveal(country); invalidate(); }
	bool covers(int x, int y) const { return active && x >= 0 && y >= 0 && x < panel_width && y < panel_height; }
	preview_ui_target hit(int x, int y) const {
		const POINT point{x, y};
		for(auto it = targets.rbegin(); it != targets.rend(); ++it)
			if(PtInRect(&it->first, point)) return it->second;
		return {};
	}
	std::optional<POINT> point(preview_ui_target target) const {
		for(auto const& [bounds, found] : targets)
			if(found == target) return POINT{(bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2};
		return std::nullopt;
	}
	void hover(preview_ui_target target) {
		if(hovered == target) return;
		hovered = target;
		hover_since = std::chrono::steady_clock::now();
		tooltip = false;
		dirty = true;
	}
	void scroll(int delta) {
		if(campaign_country) return;
		wheel_remainder += delta;
		const int steps = wheel_remainder / WHEEL_DELTA;
		wheel_remainder %= WHEEL_DELTA;
		const auto previous = first_row;
		first_row = std::clamp(first_row - steps * 3, 0, final_first_row());
		if(first_row != previous) {
			hover({});
			targets.clear();
			dirty = true;
		}
	}
	void draw(int width, int height, preview_catalog const& catalog, unsigned country, uint16_t province, std::wstring_view detail, std::wstring_view date,
			bool terrain, bool terrain_available, bool running, unsigned speed) {
		if(!active || !texture || panel_width < 40 || panel_height < 140) return;
		if(!tooltip && hovered.action == preview_ui_action::campaign &&
				std::chrono::steady_clock::now() - hover_since >= std::chrono::milliseconds(550)) {
			tooltip = true;
			dirty = true;
		}
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
		if(dirty) {
			rasterize(catalog, country, province, detail, date, terrain, terrain_available, running, speed);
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
		if(srgb) glEnable(GL_FRAMEBUFFER_SRGB);
	}
};
} // namespace extension
