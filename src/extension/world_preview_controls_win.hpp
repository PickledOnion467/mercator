#pragma once
#include "stb_image.h"
#include <CommCtrl.h>
#include "original_fonts_win.hpp"

namespace extension {
namespace {
enum : int {
	country_combo = 201, use_owner, fit_map, fullscreen_map, show_capitals, toggle_clock, slower_clock, faster_clock,
	save_preview, load_preview, toggle_sites, toggle_map_mode, country_details
};

struct preview_controls {
	HWND combo = nullptr, owner = nullptr, fit = nullptr, fullscreen = nullptr, markers = nullptr, flag = nullptr;
	HWND play = nullptr, slower = nullptr, faster = nullptr, save = nullptr, load = nullptr;
	HWND sites = nullptr, map_mode = nullptr, development_icon = nullptr, development_total = nullptr;
	HWND country_view = nullptr, government_icon = nullptr, tooltip = nullptr;
	HFONT font = nullptr;
	HBITMAP flag_bitmap = nullptr, development_bitmap = nullptr, government_bitmap = nullptr;
	UINT dpi = 96;
	unsigned flag_country = 0;
	int scale(int logical) const { return MulDiv(logical, int(dpi), 96); }
	int dock_height(bool eu4) const { return scale(eu4 ? 211 : 76); }

	~preview_controls() {
		if(flag_bitmap) DeleteObject(flag_bitmap);
		if(development_bitmap) DeleteObject(development_bitmap);
		if(government_bitmap) DeleteObject(government_bitmap);
		if(font) DeleteObject(font);
	}
	void create(HWND parent, preview_catalog const& catalog) {
		const auto make = [&](wchar_t const* type, wchar_t const* label, DWORD extra, int id) {
			return CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | extra, 0, 0, 1, 1, parent,
				reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
		};
		combo = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_SORT | WS_VSCROLL | WS_TABSTOP, country_combo);
		owner = make(L"BUTTON", L"Select owner", BS_PUSHBUTTON | WS_TABSTOP, use_owner);
		fit = make(L"BUTTON", L"Fit map", BS_PUSHBUTTON | WS_TABSTOP, fit_map);
		fullscreen = make(L"BUTTON", L"Fullscreen", BS_PUSHBUTTON | WS_TABSTOP, fullscreen_map);
		markers = make(L"BUTTON", L"Capitals", BS_AUTOCHECKBOX | WS_TABSTOP, show_capitals);
		flag = make(L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE, 0);
		play = make(L"BUTTON", L"Run calendar", BS_PUSHBUTTON | WS_TABSTOP, toggle_clock);
		slower = make(L"BUTTON", L"Slower", BS_PUSHBUTTON | WS_TABSTOP, slower_clock);
		faster = make(L"BUTTON", L"Faster", BS_PUSHBUTTON | WS_TABSTOP, faster_clock);
		save = make(L"BUTTON", L"Save preview", BS_PUSHBUTTON | WS_TABSTOP, save_preview);
		load = make(L"BUTTON", L"Load preview", BS_PUSHBUTTON | WS_TABSTOP, load_preview);
		sites = make(L"BUTTON", L"Sites", BS_AUTOCHECKBOX | WS_TABSTOP, toggle_sites);
		map_mode = make(L"BUTTON", L"Terrain", BS_PUSHBUTTON | WS_TABSTOP, toggle_map_mode);
		development_icon = make(L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE, 0);
		development_total = make(L"STATIC", L"", SS_LEFT | SS_CENTERIMAGE, 0);
		country_view = make(L"BUTTON", L"Country", BS_PUSHBUTTON | WS_TABSTOP, country_details);
		government_icon = make(L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE, 0);
		if(!combo || !owner || !fit || !fullscreen || !markers || !flag || !play || !slower || !faster || !save || !load ||
				!sites || !map_mode || !development_icon || !development_total || !country_view || !government_icon)
			throw std::runtime_error("Cannot create preview controls");
		SendMessageW(combo, CB_INITSTORAGE, WPARAM(catalog.countries.size()), LPARAM(catalog.countries.size() * 64));
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			const auto& c = catalog.countries[i];
			if(!c.owned) continue;
			const auto row = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.label.c_str()));
			if(row < 0) throw std::runtime_error("Cannot add country selector row");
			SendMessageW(combo, CB_SETITEMDATA, WPARAM(row), LPARAM(i));
		}
		const LRESULT placeholder = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Choose country"));
		if(placeholder < 0) throw std::runtime_error("Cannot add country selector placeholder");
		SendMessageW(combo, CB_SETITEMDATA, WPARAM(placeholder), 0);
		SendMessageW(combo, CB_SETCURSEL, WPARAM(placeholder), 0);
		const INITCOMMONCONTROLSEX common{sizeof(common), ICC_WIN95_CLASSES};
		InitCommonControlsEx(&common);
		tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
			CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
		if(tooltip) {
			SendMessageW(tooltip, TTM_SETMAXTIPWIDTH, 0, scale(270));
			const std::array tips{
				std::pair{combo, L"Choose a country from the 11 November 1444 snapshot."},
				std::pair{owner, L"Select the country that owns the current province."},
				std::pair{country_view, L"Show the selected country's historical government and ruler."},
				std::pair{map_mode, L"Switch between political and terrain views."},
				std::pair{play, L"Advance the calendar. The imported historical world stays fixed."},
				std::pair{sites, L"Show cities, ports and forts. Zoom in further for installed models."},
				std::pair{save, L"Save the preview's date, country and speed."}};
			for(auto const& [handle, message] : tips) {
				TOOLINFOW tool{sizeof(TOOLINFOW)};
				tool.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
				tool.hwnd = parent;
				tool.uId = reinterpret_cast<UINT_PTR>(handle);
				tool.lpszText = const_cast<wchar_t*>(message);
				if(!SendMessageW(tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool))) {
					tool.cbSize = TTTOOLINFOW_V1_SIZE;
					SendMessageW(tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
				}
			}
		}
		refresh_government_icon(catalog.government_sprite);
	}
	void set_font(HWND panel) {
		const auto next = CreateFontW(-scale(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, original_body_face);
		if(!next) return;
		for(auto handle : {panel, combo, owner, fit, fullscreen, markers, play, slower, faster, save, load,
				sites, map_mode, development_total, country_view})
			if(handle) SendMessageW(handle, WM_SETFONT, reinterpret_cast<WPARAM>(next), TRUE);
		if(font) DeleteObject(font);
		font = next;
		if(tooltip) SendMessageW(tooltip, TTM_SETMAXTIPWIDTH, 0, scale(270));
	}
	void layout(HWND panel, int width, int map_height, bool eu4) const {
		const auto inner = std::max(1, width - scale(24));
		const auto top = map_height + scale(6);
		const int left = scale(12);
		if(!eu4) {
			MoveWindow(panel, left, top, inner, scale(62), TRUE);
			return;
		}
		const auto total = inner - scale(488);
		const auto combo_width = std::max(scale(110), std::min(scale(300), total));
		MoveWindow(combo, left, top, combo_width, scale(270), TRUE);
		int x = left + combo_width + scale(8);
		MoveWindow(owner, x, top, scale(104), scale(27), TRUE);
		x += scale(111);
		MoveWindow(fit, x, top, scale(70), scale(27), TRUE);
		x += scale(77);
		MoveWindow(fullscreen, x, top, scale(98), scale(27), TRUE);
		x += scale(104);
		MoveWindow(markers, x, top, scale(84), scale(27), TRUE);
		MoveWindow(map_mode, x + scale(91), top, scale(94), scale(27), TRUE);
		MoveWindow(flag, left, top + scale(38), scale(62), scale(62), TRUE);
		MoveWindow(development_icon, left, top + scale(103), scale(26), scale(26), TRUE);
		MoveWindow(government_icon, left, top + scale(103), scale(26), scale(26), TRUE);
		MoveWindow(development_total, left + scale(29), top + scale(103), scale(42), scale(26), TRUE);
		MoveWindow(panel, left + scale(72), top + scale(36), std::max(1, inner - scale(72)), scale(125), TRUE);
		int calendar_x = left;
		for(const auto& [control, logical] : {std::pair{play, 125}, {slower, 62}, {faster, 62}, {save, 94}, {load, 94},
				{sites, 65}, {country_view, 80}}) {
			MoveWindow(control, calendar_x, top + scale(166), scale(logical), scale(27), TRUE);
			calendar_x += scale(logical + 7);
		}
	}
	void combo_select(unsigned country) const {
		const auto entries = SendMessageW(combo, CB_GETCOUNT, 0, 0);
		for(LRESULT row = 0; row < entries; ++row) {
			if(SendMessageW(combo, CB_GETITEMDATA, WPARAM(row), 0) == LRESULT(country)) {
				SendMessageW(combo, CB_SETCURSEL, WPARAM(row), 0);
				return;
			}
		}
	}
	void display_flag(preview_catalog const& catalog, unsigned id, bool refresh = false) {
		if(!flag || (id == flag_country && !refresh)) return;
		flag_country = id;
		HBITMAP image = nullptr;
		const auto& source = catalog.countries.at(id).flag;
		if(!source.empty() && !source.has_root_path()) {
			std::error_code ec;
			const auto file = catalog.asset(source);
			const auto bytes = std::filesystem::file_size(file, ec);
			if(!ec && bytes && bytes < 4 * 1024 * 1024) {
				std::vector<unsigned char> buffer(static_cast<size_t>(bytes));
				std::ifstream stream(file, std::ios::binary);
				if(stream.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(bytes))) {
					int width = 0, height = 0, channels = 0;
					const auto length = static_cast<int>(buffer.size());
					if(stbi_info_from_memory(buffer.data(), length, &width, &height, &channels) &&
							width > 0 && height > 0 && width <= 1024 && height <= 1024) {
						std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
							stbi_load_from_memory(buffer.data(), length, &width, &height, &channels, 4), stbi_image_free);
						if(pixels) image = make_bitmap(pixels.get(), width, height, scale(54), false);
					}
				}
			}
		}
		SendMessageW(flag, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(image));
		if(flag_bitmap) DeleteObject(flag_bitmap);
		flag_bitmap = image;
	}
	void refresh_development_icon(std::vector<unsigned char> const& rgba, uint32_t width, uint32_t height) {
		if(!development_icon || rgba.empty()) return;
		const auto image = make_bitmap(rgba.data(), int(width), int(height), scale(24), true);
		SendMessageW(development_icon, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(image));
		if(development_bitmap) DeleteObject(development_bitmap);
		development_bitmap = image;
	}
	void refresh_government_icon(preview_sprite const& sprite) {
		if(!government_icon || sprite.path.empty() || !sprite.frames || sprite.path.extension() != L".tga") return;
		std::error_code ec;
		const auto bytes = std::filesystem::file_size(sprite.path, ec);
		if(ec || !bytes || bytes >= 4 * 1024 * 1024) return;
		std::vector<unsigned char> input(static_cast<size_t>(bytes));
		std::ifstream stream(sprite.path, std::ios::binary);
		if(!stream.read(reinterpret_cast<char*>(input.data()), std::streamsize(input.size()))) return;
		int width = 0, height = 0, channels = 0;
		if(!stbi_info_from_memory(input.data(), int(input.size()), &width, &height, &channels) ||
				width < int(sprite.frames) || width > 1024 || height <= 0 || height > 1024 || width % int(sprite.frames))
			return;
		std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
			stbi_load_from_memory(input.data(), int(input.size()), &width, &height, &channels, 4), stbi_image_free);
		if(!pixels) return;
		set_government_bitmap(pixels.get(), width, height, sprite.frames);
	}
	void set_government_bitmap(unsigned char const* pixels, int width, int height, unsigned frames) {
		if(!government_icon || !pixels || !frames || width < int(frames) || width % int(frames) || height <= 0) return;
		const auto image = make_bitmap(pixels, width / int(frames), height, scale(24), true, width);
		SendMessageW(government_icon, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(image));
		if(government_bitmap) DeleteObject(government_bitmap);
		government_bitmap = image;
	}
	void display_development(preview_catalog const& catalog, uint16_t selected) {
		const bool show = development_bitmap && selected && catalog.development.at(selected) > 0;
		ShowWindow(development_icon, show ? SW_SHOWNA : SW_HIDE);
		ShowWindow(development_total, show ? SW_SHOWNA : SW_HIDE);
		if(show) SetWindowTextW(development_total, std::to_wstring(catalog.development.at(selected)).c_str());
	}
private:
	HBITMAP make_bitmap(unsigned char const* pixels, int width, int height, int extent, bool alpha, int source_stride = 0) const {
		if(!source_stride) source_stride = width;
		const int w = std::max(1, extent * width / std::max(width, height));
		const int h = std::max(1, extent * height / std::max(width, height));
		BITMAPINFO info{};
		info.bmiHeader.biSize = sizeof(info.bmiHeader);
		info.bmiHeader.biWidth = w;
		info.bmiHeader.biHeight = -h;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 24;
		void* storage = nullptr;
		const auto image = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
		if(!image || !storage) return image;
		const auto stride = (3 * w + 3) & ~3;
		const auto backdrop = GetSysColor(COLOR_WINDOW);
		for(int y = 0; y < h; ++y) {
			auto* dest = static_cast<unsigned char*>(storage) + size_t(y) * stride;
			for(int x = 0; x < w; ++x) {
				const auto* src = pixels + 4 * (size_t(y * height / h) * source_stride + x * width / w);
				const auto sample = [&](unsigned value, unsigned backdrop_channel) {
					return static_cast<unsigned char>(alpha ? (value * src[3] + backdrop_channel * (255u - src[3]) + 127u) / 255u : value);
				};
				*dest++ = sample(src[2], GetBValue(backdrop));
				*dest++ = sample(src[1], GetGValue(backdrop));
				*dest++ = sample(src[0], GetRValue(backdrop));
			}
		}
		return image;
	}
};
}
}
