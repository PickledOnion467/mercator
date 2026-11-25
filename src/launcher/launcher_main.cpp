#define ALICE_NO_ENTRY_POINT 1

#include "common_types.cpp"
#include "system_state.cpp"
#ifndef INCREMENTAL
#include "parsers.cpp"
#include "text.cpp"
#include "float_from_chars.cpp"
#include "fonts.cpp"
#include "date_interface.cpp"
#include "serialization.cpp"
#include "nations.cpp"
#include "culture.cpp"
#include "military.cpp"
#include "modifiers.cpp"
#include "province.cpp"
#include "triggers.cpp"
#include "effects.cpp"
#include "economy.cpp"
#include "demographics.cpp"
#include "bmfont.cpp"
#include "rebels.cpp"
#include "politics.cpp"
#include "events.cpp"
#include "gui_graphics.cpp"
#include "gui_common_elements.cpp"
#include "widgets/table.cpp"
#include "gui_trigger_tooltips.cpp"
#include "gui_effect_tooltips.cpp"
#include "gui_modifier_tooltips.cpp"
#include "gui_leader_tooltip.cpp"
#include "gui_leader_select.cpp"
#include "gui_production_window.cpp"
#include "gui_province_window.cpp"
#include "gui_population_window.cpp"
#include "gui_budget_window.cpp"
#include "gui_technology_window.cpp"
#include "gui_error_window.cpp"
#include "game_scene.cpp"
#include "commands.cpp"
#include "network.cpp"
#include "null_slots.cpp"
#include "gui_startup_multiplayer.cpp"
#include "diplomatic_messages.cpp"
#include "notifications.cpp"
#include "map_tooltip.cpp"
#include "unit_tooltip.cpp"
#include "ai.cpp"
#include "fif_triggers.cpp"
#include "map_modes.cpp"
#include "platform_specific.cpp"
#include "opengl_wrapper.cpp"
#include "prng.cpp"
#include "blake2.cpp"
#include "zstd.cpp"
#include "pcp.cpp"
#endif
#include "gui_element_types.cpp"
#include "gui_main_menu.cpp"
#include "gui_console.cpp"
#include "gui_event.cpp"
#include "gui_message_settings_window.cpp"

#ifndef UNICODE
#define UNICODE
#endif
#include <Windowsx.h>
#include <shellapi.h>
#include <objidl.h>
#include <propidl.h>
#include "Objbase.h"
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
#include <filesystem>
#include <map>
#include "resource.h"
#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "icu.lib")
#pragma comment(lib, "gdiplus.lib")
#include "system_state.hpp"
#include "serialization.hpp"
#include "simple_fs.hpp"

// The launcher: choose mods, press Play. It is drawn with the artwork of the installed game, so that it looks like its
// menus. What the game needs to load (the scenario) is made when Play is pressed for the first time with those mods.
namespace launcher {

constexpr int32_t base_width = 960;
constexpr int32_t base_height = 600;
constexpr int32_t strip_height = 44;
constexpr int32_t row_height = 28;
constexpr int32_t row_count = 10;
constexpr UINT wm_prepared = WM_APP + 1;

static HWND m_hwnd = nullptr;
static float scaling_factor = 1.0f;
static int32_t mouse_x = -1;
static int32_t mouse_y = -1;
static int32_t first_row = 0;
static bool dragging_slider = false;

struct rect {
	int32_t x = 0;
	int32_t y = 0;
	int32_t width = 0;
	int32_t height = 0;

	bool has_mouse() const {
		return mouse_x >= x && mouse_x < x + width && mouse_y >= y && mouse_y < y + height;
	}
};

constexpr rect close_rect{ base_width - 38, 6, 32, 32 };
constexpr rect panel_rect{ 592, 60, 340, 372 };
constexpr rect list_rect{ panel_rect.x + 14, panel_rect.y + 74, 296, row_height * row_count };
constexpr rect bar_rect{ list_rect.x + list_rect.width + 4, list_rect.y, 12, list_rect.height };
constexpr rect play_rect{ 644, 452, 236, 48 };
constexpr rect exit_rect{ 664, 508, 196, 36 };
constexpr rect update_rect{ 160, 508, 196, 36 };

enum class object { none, close, row, row_up, row_down, bar, play, exit, update };
struct hit {
	object what = object::none;
	int32_t index = -1;
	bool operator==(hit const& o) const {
		return what == o.what && index == o.index;
	}
};
static hit under_mouse;

//
// mods
//

static std::vector<parsers::mod_file> mod_list;

struct scenario_file {
	native_string file_name;
	sys::mod_identifier ident;
};

static std::vector<scenario_file> scenario_files;
static native_string selected_scenario_file;
static uint32_t max_scenario_count = 0;
static bool preparing = false;
static bool files_changed = false;

void recursively_remove_from_list(parsers::mod_file const& mod) {
	for(auto& m : mod_list) {
		if(m.mod_selected && std::find(m.dependent_mods.begin(), m.dependent_mods.end(), mod.name_) != m.dependent_mods.end()) {
			m.mod_selected = false;
			recursively_remove_from_list(m);
		}
	}
}
void recursively_add_to_list(parsers::mod_file const& mod) {
	for(auto& dep : mod.dependent_mods) {
		for(auto& m : mod_list) {
			if(!m.mod_selected && m.name_ == dep) {
				m.mod_selected = true;
				recursively_add_to_list(m);
			}
		}
	}
}

bool transitively_depends_on_internal(parsers::mod_file const& moda, parsers::mod_file const& modb, std::vector<bool>& seen_indices) {
	for(auto& dep : moda.dependent_mods) {
		if(dep == modb.name_)
			return true;
		for(size_t i = 0; i < mod_list.size(); ++i) {
			if(!seen_indices[i] && mod_list[i].name_ == dep) {
				seen_indices[i] = true;
				if(transitively_depends_on_internal(mod_list[i], modb, seen_indices))
					return true;
			}
		}
	}
	return false;
}
bool transitively_depends_on(parsers::mod_file const& moda, parsers::mod_file const& modb) {
	std::vector<bool> seen_indices(mod_list.size());
	return transitively_depends_on_internal(moda, modb, seen_indices);
}

// the chosen ones first, in the order they are loaded in, each after those it depends on
void enforce_list_order() {
	std::stable_sort(mod_list.begin(), mod_list.end(), [](parsers::mod_file const& a, parsers::mod_file const& b) {
		if(a.mod_selected != b.mod_selected)
			return a.mod_selected;
		return !a.mod_selected && a.name_ < b.name_;
	});
	auto const count = std::count_if(mod_list.begin(), mod_list.end(), [](auto& m) { return m.mod_selected; });
	for(int64_t passes = 0; passes < count; ++passes) {
		for(int64_t i = 0; i < count; ++i) {
			for(int64_t j = i + 1; j < count; ++j) {
				if(transitively_depends_on(mod_list[i], mod_list[j]) && !transitively_depends_on(mod_list[j], mod_list[i]))
					std::rotate(mod_list.begin() + i, mod_list.begin() + j, mod_list.begin() + j + 1);
			}
		}
	}
}

bool can_move_up(int32_t n) {
	return n > 0 && n < int32_t(mod_list.size()) && mod_list[n].mod_selected && !transitively_depends_on(mod_list[n], mod_list[n - 1]);
}
bool can_move_down(int32_t n) {
	return n >= 0 && n + 1 < int32_t(mod_list.size()) && mod_list[n + 1].mod_selected && !transitively_depends_on(mod_list[n + 1], mod_list[n]);
}

native_string produce_mod_path() {
	simple_fs::file_system dummy;
	simple_fs::add_root(dummy, NATIVE("."));
	for(auto& m : mod_list) {
		if(m.mod_selected)
			m.add_to_file_system(dummy);
	}
	return simple_fs::extract_state(dummy);
}

// whether something the scenario was made from is newer than it
bool mods_are_newer(native_string const& scenario) {
	std::error_code ec;
	auto const made = std::filesystem::last_write_time(simple_fs::get_full_name(simple_fs::get_or_create_scenario_directory()) + NATIVE("\\") + scenario, ec);
	if(ec)
		return false;
	for(auto& m : mod_list) {
		if(!m.mod_selected)
			continue;
		auto path = m.path_;
		while(!path.empty() && (path.front() == '/' || path.front() == '\\'))
			path.erase(path.begin());
		if(path.empty())
			continue;
		for(auto it = std::filesystem::recursive_directory_iterator(simple_fs::utf8_to_native(path), std::filesystem::directory_options::skip_permission_denied, ec);
			!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			auto name = it->path().filename().native();
			std::transform(name.begin(), name.end(), name.begin(), ::towlower);
			std::error_code problem;
			if(it->is_directory(problem)) {
				// read when the game starts, or not at all
				if(name == L"localisation" || name == L"sound" || name == L"music" || name == L"flags" || name == L"models" || name == L"anims" || name == L"pictures" || name == L".git")
					it.disable_recursion_pending();
				continue;
			}
			auto const type = std::filesystem::path(name).extension().native();
			if(type != L".txt" && type != L".csv" && type != L".gui" && type != L".gfx" && type != L".bmp" && type != L".map")
				continue;
			if(it->last_write_time(problem) > made && !problem)
				return true;
		}
	}
	return false;
}

void find_scenario_file() {
	selected_scenario_file.clear();
	auto const mod_path = produce_mod_path();
	for(auto& f : scenario_files) {
		if(f.ident.mod_path == mod_path) {
			selected_scenario_file = f.file_name;
			break;
		}
	}
	files_changed = !selected_scenario_file.empty() && mods_are_newer(selected_scenario_file);
}

void remember_mods() {
	std::string text;
	for(auto& m : mod_list) {
		if(m.mod_selected)
			text += m.path_ + "\n";
	}
	simple_fs::write_file(simple_fs::get_or_create_settings_directory(), NATIVE("launcher_mods.txt"), text.data(), uint32_t(text.size()));
}

void recall_mods() {
	auto f = simple_fs::open_file(simple_fs::get_or_create_settings_directory(), NATIVE("launcher_mods.txt"));
	if(!f)
		return;
	auto const content = simple_fs::view_contents(*f);
	std::string text(content.data, content.file_size);
	size_t done = 0;
	for(size_t start = 0; start < text.size();) {
		auto const end = std::min(text.find('\n', start), text.size());
		auto const path = text.substr(start, end - start);
		start = end + 1;
		for(size_t i = done; i < mod_list.size(); ++i) {
			if(mod_list[i].path_ == path && !path.empty()) {
				mod_list[i].mod_selected = true;
				std::rotate(mod_list.begin() + done, mod_list.begin() + i, mod_list.begin() + i + 1);
				++done;
				break;
			}
		}
	}
	for(size_t i = 0; i < mod_list.size(); ++i) {
		if(mod_list[i].mod_selected)
			recursively_add_to_list(mod_list[i]);
	}
}

void load_lists() {
	simple_fs::file_system fs;
	simple_fs::add_root(fs, NATIVE("."));
	auto mod_dir = simple_fs::open_directory(get_root(fs), NATIVE("mod"));
	parsers::error_handler err("");
	for(auto& f : simple_fs::list_files(mod_dir, NATIVE(".mod"))) {
		if(auto of = simple_fs::open_file(f); of) {
			auto content = view_contents(*of);
			parsers::token_generator gen(content.data, content.data + content.file_size);
			mod_list.push_back(parsers::parse_mod_file(gen, err, parsers::mod_file_context{}));
		}
	}
	std::sort(mod_list.begin(), mod_list.end(), [](auto& a, auto& b) { return a.name_ < b.name_; });

	for(auto& f : simple_fs::list_files(simple_fs::get_or_create_scenario_directory(), NATIVE(".bin"))) {
		if(auto of = simple_fs::open_file(f); of) {
			auto content = view_contents(*of);
			auto desc = sys::extract_mod_information(reinterpret_cast<uint8_t const*>(content.data), content.file_size);
			if(desc.count != 0) {
				max_scenario_count = std::max(desc.count, max_scenario_count);
				scenario_files.push_back(scenario_file{ simple_fs::get_file_name(f), desc });
			}
		}
	}
	std::sort(scenario_files.begin(), scenario_files.end(), [](scenario_file const& a, scenario_file const& b) {
		return a.ident.count > b.ident.count;
	});
	recall_mods();
	enforce_list_order();
	find_scenario_file();
}

//
// preparing and starting the game
//

native_string to_hex(uint64_t v) {
	native_string ret;
	constexpr native_char digits[] = NATIVE("0123456789ABCDEF");
	do {
		ret += digits[v & 0x0F];
		v = v >> 4;
	} while(v != 0);
	return ret;
}

// On its own thread. The name of the new file, or nothing.
native_string make_scenario(native_string const& path, uint32_t count) {
	simple_fs::file_system fs_root;
	simple_fs::restore_state(fs_root, path);
	parsers::error_handler err("");
	std::string report;
	native_string result;
	auto common = open_directory(get_root(fs_root), NATIVE("common"));
	parsers::bookmark_context bookmark_context;
	if(auto f = open_file(common, NATIVE("bookmarks.txt")); f) {
		auto bookmark_content = simple_fs::view_contents(*f);
		err.file_name = "bookmarks.txt";
		parsers::token_generator gen(bookmark_content.data, bookmark_content.data + bookmark_content.file_size);
		parsers::parse_bookmark_file(gen, err, bookmark_context);
	} else {
		err.accumulated_errors += "File common/bookmarks.txt could not be opened\n";
	}

	sys::checksum_key scenario_key;
	for(uint32_t date_index = 0; date_index < uint32_t(bookmark_context.bookmark_dates.size()); date_index++) {
		err.accumulated_errors.clear();
		err.accumulated_warnings.clear();
		auto game_state = std::make_unique<sys::state>();
		simple_fs::restore_state(game_state->common_fs, path);
		game_state->load_scenario_data(err, bookmark_context.bookmark_dates[date_index].date_);
		if(err.fatal)
			break;
		if(date_index == 0) {
			auto sdir = simple_fs::get_or_create_scenario_directory();
			int32_t append = 0;
			auto const base_name = to_hex(uint64_t(std::time(0)));
			while(simple_fs::peek_file(sdir, base_name + NATIVE("-") + std::to_wstring(append) + NATIVE(".bin")))
				++append;
			result = base_name + NATIVE("-") + std::to_wstring(append) + NATIVE(".bin");
			sys::write_scenario_file(*game_state, result, count);
			scenario_key = game_state->scenario_checksum;
		} else {
			game_state->scenario_checksum = scenario_key;
			sys::write_save_file(*game_state, sys::save_type::bookmark, bookmark_context.bookmark_dates[date_index].name_);
		}
	}
	if(!err.accumulated_errors.empty() || !err.accumulated_warnings.empty()) {
		report = "The following problems were found in the files of the game and its mods:\r\n\r\nErrors:\r\n" + err.accumulated_errors + "\r\n\r\nWarnings:\r\n" + err.accumulated_warnings;
		simple_fs::write_file(simple_fs::get_or_create_settings_directory(), NATIVE("scenario_errors.txt"), report.data(), uint32_t(report.length()));
	}
	return result;
}

void prepare() {
	preparing = true;
	std::thread([path = produce_mod_path(), count = max_scenario_count + 1]() {
		auto* const name = new native_string(make_scenario(path, count));
		PostMessageW(m_hwnd, wm_prepared, 0, LPARAM(name));
	}).detach();
	SetTimer(m_hwnd, 1, 400, nullptr);
}

void start_game() {
	remember_mods();
	wchar_t folder[4096] = { 0 };
	GetCurrentDirectoryW(4095, folder);
	native_string const program = native_string(folder) + NATIVE("\\Mercator.exe");
	native_string command = NATIVE("\"") + program + NATIVE("\" ") + selected_scenario_file;
	STARTUPINFO si;
	ZeroMemory(&si, sizeof(si));
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi;
	ZeroMemory(&pi, sizeof(pi));
	if(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) != 0) {
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
		PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
	} else {
		MessageBoxW(m_hwnd, L"Mercator.exe could not be started. It belongs in the same folder as this launcher.", L"Project Mercator Launcher", MB_OK | MB_ICONERROR);
	}
}

void play(bool anew) {
	if(preparing)
		return;
	if(selected_scenario_file.empty() || anew)
		prepare();
	else
		start_game();
}

void prepared(native_string const& name) {
	preparing = false;
	KillTimer(m_hwnd, 1);
	if(!name.empty()) {
		if(auto of = simple_fs::open_file(simple_fs::get_or_create_scenario_directory(), name); of) {
			auto content = view_contents(*of);
			auto desc = sys::extract_mod_information(reinterpret_cast<uint8_t const*>(content.data), content.file_size);
			if(desc.count != 0) {
				max_scenario_count = std::max(max_scenario_count, desc.count);
				scenario_files.insert(scenario_files.begin(), scenario_file{ name, desc });
			}
		}
	}
	find_scenario_file();
	if(!name.empty() && selected_scenario_file == name) {
		start_game();
	} else if(MessageBoxW(m_hwnd, L"The game could not be prepared with these mods. Do you want to see what went wrong?", L"Project Mercator Launcher", MB_YESNO | MB_ICONERROR) == IDYES) {
		auto const report = simple_fs::get_full_name(simple_fs::get_or_create_settings_directory()) + NATIVE("\\scenario_errors.txt");
		ShellExecuteW(nullptr, L"open", report.c_str(), nullptr, nullptr, SW_NORMAL);
	}
}

//
// drawing
//

struct picture {
	std::vector<uint8_t> data;
	std::unique_ptr<Gdiplus::Bitmap> bitmap;
	int32_t width = 0;
	int32_t height = 0;
};

// the game's interface pictures that are used here are all plain 32 bit
picture& art(native_string const& name) {
	static std::map<native_string, picture> loaded;
	auto it = loaded.find(name);
	if(it != loaded.end())
		return it->second;
	auto& result = loaded[name];
	simple_fs::file_system fs;
	simple_fs::add_root(fs, NATIVE("."));
	auto f = simple_fs::open_file(get_root(fs), NATIVE("gfx\\interface\\") + name + NATIVE(".dds"));
	if(!f)
		return result;
	auto const content = simple_fs::view_contents(*f);
	uint32_t header[32];
	if(content.file_size < sizeof(header))
		return result;
	std::memcpy(header, content.data, sizeof(header));
	uint32_t const height = header[3];
	uint32_t const width = header[4];
	if(header[0] != 0x20534444 || header[21] != 0 || header[22] != 32 || header[23] != 0x00FF0000 || width == 0 || height == 0 || width > 8192 || height > 8192
		|| content.file_size < sizeof(header) + size_t(width) * height * 4)
		return result;
	result.data.assign(reinterpret_cast<uint8_t const*>(content.data) + sizeof(header), reinterpret_cast<uint8_t const*>(content.data) + sizeof(header) + size_t(width) * height * 4);
	result.width = int32_t(width);
	result.height = int32_t(height);
	result.bitmap = std::make_unique<Gdiplus::Bitmap>(INT(width), INT(height), INT(width * 4), PixelFormat32bppARGB, result.data.data());
	return result;
}

// a part of a picture, lit up or greyed
void draw_part(Gdiplus::Graphics& g, picture& p, rect const& to, rect const& from, float brightness = 0.0f, bool grey = false) {
	if(!p.bitmap || to.width <= 0 || to.height <= 0)
		return;
	Gdiplus::ImageAttributes attributes;
	Gdiplus::ColorMatrix m = { { { 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 0, 1, 0 }, { brightness, brightness, brightness, 0, 1 } } };
	if(grey) {
		for(int32_t i = 0; i < 3; ++i)
			m.m[0][i] = m.m[1][i] = m.m[2][i] = 0.25f;
	}
	attributes.SetColorMatrix(&m);
	attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // no seams at the edges
	g.DrawImage(p.bitmap.get(), Gdiplus::RectF(float(to.x), float(to.y), float(to.width), float(to.height)),
		float(from.x), float(from.y), float(from.width), float(from.height), Gdiplus::UnitPixel, &attributes);
}

// keeps the corners and stretches the rest
void draw_framed(Gdiplus::Graphics& g, picture& p, rect const& to, int32_t border, int32_t top, float brightness = 0.0f, bool grey = false) {
	int32_t const sx[4] = { 0, border, p.width - border, p.width };
	int32_t const sy[4] = { 0, top, p.height - border, p.height };
	int32_t const dx[4] = { to.x, to.x + border, to.x + to.width - border, to.x + to.width };
	int32_t const dy[4] = { to.y, to.y + top, to.y + to.height - border, to.y + to.height };
	for(int32_t i = 0; i < 3; ++i) {
		for(int32_t j = 0; j < 3; ++j)
			draw_part(g, p, rect{ dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j] }, rect{ sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j] }, brightness, grey);
	}
}

Gdiplus::FontFamily* font_family() {
	static Gdiplus::PrivateFontCollection collection;
	static std::unique_ptr<Gdiplus::FontFamily> family = []() {
		std::unique_ptr<Gdiplus::FontFamily> result;
		if(collection.AddFontFile(L"assets\\fonts\\LibreCaslonText-Regular.ttf") == Gdiplus::Ok) {
			Gdiplus::FontFamily found;
			INT count = 0;
			collection.GetFamilies(1, &found, &count);
			if(count == 1) {
				WCHAR name[LF_FACESIZE];
				found.GetFamilyName(name);
				result = std::make_unique<Gdiplus::FontFamily>(name, &collection);
			}
		}
		if(!result || !result->IsAvailable())
			result = std::make_unique<Gdiplus::FontFamily>(L"Georgia");
		return result;
	}();
	return family.get();
}

void draw_text(Gdiplus::Graphics& g, std::wstring const& text, rect const& in, float size, Gdiplus::Color color, Gdiplus::StringAlignment align, bool shadow) {
	Gdiplus::Font font(font_family(), size, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
	Gdiplus::StringFormat format;
	format.SetAlignment(align);
	format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
	format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
	if(in.height < size * 2.2f)
		format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
	if(shadow) {
		Gdiplus::SolidBrush dark(Gdiplus::Color(200, 0, 0, 0));
		g.DrawString(text.c_str(), -1, &font, Gdiplus::RectF(in.x + 1.0f, in.y + 1.0f, float(in.width), float(in.height)), &format, &dark);
	}
	Gdiplus::SolidBrush brush(color);
	g.DrawString(text.c_str(), -1, &font, Gdiplus::RectF(float(in.x), float(in.y), float(in.width), float(in.height)), &format, &brush);
}

void draw_button(Gdiplus::Graphics& g, rect const& where, native_string const& picture_name, std::wstring const& label, float size, object what, bool disabled) {
	bool const lit = !disabled && under_mouse.what == what;
	if(auto& p = art(picture_name); p.bitmap) {
		draw_framed(g, p, where, 14, 14, lit ? 0.08f : 0.0f, disabled);
	} else {
		Gdiplus::SolidBrush brush(lit ? Gdiplus::Color(255, 160, 190, 198) : Gdiplus::Color(255, 135, 168, 178));
		g.FillRectangle(&brush, where.x, where.y, where.width, where.height);
	}
	draw_text(g, label, rect{ where.x, where.y + 2, where.width, where.height }, size, disabled ? Gdiplus::Color(255, 70, 70, 70) : Gdiplus::Color(255, 25, 20, 15), Gdiplus::StringAlignmentCenter, false);
}

std::wstring wide(std::string const& text) {
	// names in mod files are either
	auto page = UINT(CP_UTF8);
	auto count = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
	if(count == 0) {
		page = 1252;
		count = MultiByteToWideChar(page, 0, text.data(), int(text.size()), nullptr, 0);
	}
	std::wstring result(size_t(count), L' ');
	MultiByteToWideChar(page, 0, text.data(), int(text.size()), result.data(), count);
	return result;
}

int32_t max_first_row() {
	return std::max(0, int32_t(mod_list.size()) - row_count);
}
rect row_rect(int32_t row) {
	return rect{ list_rect.x, list_rect.y + row * row_height, list_rect.width, row_height };
}
rect up_rect(int32_t row) {
	return rect{ list_rect.x + list_rect.width - 44, list_rect.y + row * row_height + 6, 16, 16 };
}
rect down_rect(int32_t row) {
	return rect{ list_rect.x + list_rect.width - 22, list_rect.y + row * row_height + 6, 16, 16 };
}
rect slider_rect() {
	auto const length = std::max(24, bar_rect.height * row_count / std::max(row_count, int32_t(mod_list.size())));
	auto const way = max_first_row() > 0 ? (bar_rect.height - length) * first_row / max_first_row() : 0;
	return rect{ bar_rect.x, bar_rect.y + way, bar_rect.width, length };
}

std::wstring status_text() {
	if(preparing)
		return L"Preparing the game with these mods. It starts by itself when it is ready" + std::wstring(1 + (GetTickCount() / 400) % 3, L'.');
	if(files_changed)
		return L"The files of these mods have changed since the game was prepared. Games saved before may not fit after an update.";
	if(selected_scenario_file.empty())
		return L"The first start with these mods takes a little longer.";
	return L"";
}

void draw(Gdiplus::Graphics& g) {
	using Gdiplus::Color;
	g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
	g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
	g.Clear(Color(255, 20, 14, 12));

	// the painting of the main menu between its two bands
	if(auto& bg = art(NATIVE("frontend_main_bg")); bg.bitmap) {
		auto const shown_height = base_height - 2 * strip_height;
		auto const shown_width = std::min(bg.width, base_width * bg.height / shown_height);
		auto const left = std::min(bg.width - shown_width, bg.width * 455 / 1876);
		draw_part(g, bg, rect{ 0, strip_height, base_width, shown_height }, rect{ left, 0, shown_width, bg.height });
	}
	auto& top = art(NATIVE("frontend_toptile"));
	auto& bottom = art(NATIVE("frontend_bottomtile"));
	for(int32_t x = 0; x < base_width && top.width > 3; x += top.width - 3)
		draw_part(g, top, rect{ x, 0, top.width, strip_height }, rect{ 0, top.height - strip_height, top.width, strip_height });
	for(int32_t x = 0; x < base_width && bottom.width > 3; x += bottom.width - 3)
		draw_part(g, bottom, rect{ x, base_height - strip_height, bottom.width, strip_height }, rect{ 0, 0, bottom.width, strip_height });

	// the mods
	if(auto& p = art(NATIVE("frontend_menu_bg")); p.bitmap) {
		draw_framed(g, p, panel_rect, 24, 52);
	} else {
		Gdiplus::SolidBrush brush(Color(230, 52, 20, 14));
		g.FillRectangle(&brush, panel_rect.x, panel_rect.y, panel_rect.width, panel_rect.height);
	}
	Color const cream(255, 240, 230, 205);
	draw_text(g, L"Mods", rect{ panel_rect.x, panel_rect.y + 6, panel_rect.width, 22 }, 17.0f, Color(255, 25, 20, 15), Gdiplus::StringAlignmentCenter, false);
	draw_text(g, L"Choose what to play with", rect{ panel_rect.x, panel_rect.y + 33, panel_rect.width, 28 }, 14.0f, cream, Gdiplus::StringAlignmentCenter, true);
	if(mod_list.empty())
		draw_text(g, L"No mods are installed.", list_rect, 15.0f, cream, Gdiplus::StringAlignmentCenter, true);

	auto& check = art(NATIVE("checkbox_default"));
	auto& up = art(NATIVE("scrollbar_upbutton"));
	auto& down = art(NATIVE("scrollbar_downbutton"));
	for(int32_t row = 0; row < row_count && first_row + row < int32_t(mod_list.size()); ++row) {
		auto const index = first_row + row;
		auto const& mod = mod_list[index];
		auto const where = row_rect(row);
		bool const lit = !preparing && under_mouse.index == index;
		if(lit || mod.mod_selected) {
			Gdiplus::SolidBrush brush(lit ? Color(46, 255, 226, 170) : Color(24, 255, 226, 170));
			g.FillRectangle(&brush, where.x, where.y + 1, where.width, where.height - 2);
		}
		draw_part(g, check, rect{ where.x + 6, where.y + 4, 20, 20 }, rect{ mod.mod_selected ? check.width / 2 : 0, 0, check.width / 2, check.height }, 0.0f, preparing);
		bool const arrows = lit && (can_move_up(index) || can_move_down(index));
		draw_text(g, wide(mod.name_), rect{ where.x + 34, where.y, where.width - (arrows ? 80 : 38), where.height }, 15.0f,
			mod.mod_selected ? cream : Color(255, 190, 172, 150), Gdiplus::StringAlignmentNear, true);
		if(lit && can_move_up(index))
			draw_part(g, up, up_rect(row), rect{ 0, 0, up.width / 4, up.height }, under_mouse.what == object::row_up ? 0.2f : 0.0f);
		if(lit && can_move_down(index))
			draw_part(g, down, down_rect(row), rect{ 0, 0, down.width / 4, down.height }, under_mouse.what == object::row_down ? 0.2f : 0.0f);
	}
	if(max_first_row() > 0) {
		Gdiplus::SolidBrush groove(Color(120, 0, 0, 0));
		g.FillRectangle(&groove, bar_rect.x, bar_rect.y, bar_rect.width, bar_rect.height);
		auto const s = slider_rect();
		Gdiplus::SolidBrush knob(dragging_slider || under_mouse.what == object::bar ? Color(255, 214, 190, 120) : Color(255, 178, 152, 88));
		Gdiplus::Pen edge(Color(255, 70, 52, 24));
		g.FillRectangle(&knob, s.x, s.y, s.width, s.height);
		g.DrawRectangle(&edge, s.x, s.y, s.width - 1, s.height - 1);
	}

	draw_button(g, play_rect, NATIVE("frontend_button_236"), preparing ? L"Preparing..." : L"Play", 24.0f, object::play, preparing);
	draw_button(g, exit_rect, NATIVE("frontend_button_196"), L"Exit", 18.0f, object::exit, false);

	if(auto const text = status_text(); !text.empty()) {
		rect const where{ 40, 440, 436, 60 };
		Gdiplus::SolidBrush brush(Color(150, 0, 0, 0));
		g.FillRectangle(&brush, where.x - 12, where.y, where.width + 24, files_changed && !preparing ? 110 : 60);
		draw_text(g, text, where, 15.0f, cream, Gdiplus::StringAlignmentCenter, true);
		if(files_changed && !preparing)
			draw_button(g, update_rect, NATIVE("frontend_button_196"), L"Update and play", 17.0f, object::update, false);
	}
	if(auto& p = art(NATIVE("button_close")); p.bitmap)
		draw_part(g, p, close_rect, rect{ 0, 0, p.width, p.height }, under_mouse.what == object::close ? 0.15f : 0.0f);
	else
		draw_text(g, L"X", close_rect, 20.0f, cream, Gdiplus::StringAlignmentCenter, true);

	Gdiplus::Pen gold(Color(255, 132, 108, 58));
	g.DrawRectangle(&gold, 0, 0, base_width - 1, base_height - 1);
}

void render_to(Gdiplus::Bitmap& target, float scale) {
	Gdiplus::Graphics g(&target);
	g.ScaleTransform(scale, scale);
	draw(g);
}

void paint(HDC dc) {
	RECT client;
	GetClientRect(m_hwnd, &client);
	if(client.right <= 0 || client.bottom <= 0)
		return;
	Gdiplus::Bitmap buffer(client.right, client.bottom, PixelFormat32bppPARGB);
	render_to(buffer, float(client.right) / float(base_width));
	Gdiplus::Graphics screen(dc);
	screen.DrawImage(&buffer, 0, 0, client.right, client.bottom);
}

//
// input
//

hit find_under_mouse() {
	if(close_rect.has_mouse())
		return hit{ object::close };
	if(exit_rect.has_mouse())
		return hit{ object::exit };
	if(preparing)
		return hit{};
	if(play_rect.has_mouse())
		return hit{ object::play };
	if(files_changed && update_rect.has_mouse())
		return hit{ object::update };
	if(max_first_row() > 0 && bar_rect.has_mouse())
		return hit{ object::bar };
	for(int32_t row = 0; row < row_count && first_row + row < int32_t(mod_list.size()); ++row) {
		auto const index = first_row + row;
		if(up_rect(row).has_mouse() && can_move_up(index))
			return hit{ object::row_up, index };
		if(down_rect(row).has_mouse() && can_move_down(index))
			return hit{ object::row_down, index };
		if(row_rect(row).has_mouse())
			return hit{ object::row, index };
	}
	return hit{};
}

void redraw() {
	InvalidateRect(m_hwnd, nullptr, FALSE);
}

void mouse_moved(LPARAM position) {
	mouse_x = int32_t(std::floor(float(GET_X_LPARAM(position)) / scaling_factor));
	mouse_y = int32_t(std::floor(float(GET_Y_LPARAM(position)) / scaling_factor));
	if(dragging_slider) {
		auto const length = slider_rect().height;
		auto const way = std::max(1, bar_rect.height - length);
		first_row = std::clamp(((mouse_y - bar_rect.y - length / 2) * max_first_row() + way / 2) / way, 0, max_first_row());
		redraw();
	}
	if(auto const now = find_under_mouse(); !(now == under_mouse)) {
		under_mouse = now;
		redraw();
	}
}

void scroll(int32_t rows) {
	first_row = std::clamp(first_row + rows, 0, max_first_row());
	under_mouse = find_under_mouse();
	redraw();
}

void mods_changed() {
	enforce_list_order();
	find_scenario_file();
	remember_mods();
	under_mouse = find_under_mouse();
	redraw();
}

void mouse_click() {
	auto const index = under_mouse.index;
	switch(under_mouse.what) {
	case object::close:
	case object::exit:
		PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
		break;
	case object::play:
		play(false);
		redraw();
		break;
	case object::update:
		play(true);
		redraw();
		break;
	case object::bar:
		dragging_slider = true;
		SetCapture(m_hwnd);
		break;
	case object::row: {
		auto& mod = mod_list[index];
		mod.mod_selected = !mod.mod_selected;
		auto const copy = mod;
		if(copy.mod_selected)
			recursively_add_to_list(copy);
		else
			recursively_remove_from_list(copy);
		mods_changed();
		break;
	}
	case object::row_up:
		std::swap(mod_list[index], mod_list[index - 1]);
		mods_changed();
		break;
	case object::row_down:
		std::swap(mod_list[index], mod_list[index + 1]);
		mods_changed();
		break;
	default:
		break;
	}
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
	switch(message) {
	case WM_CREATE:
		m_hwnd = hwnd;
		load_lists();
		return 0;
	case WM_DPICHANGED: {
		auto r = reinterpret_cast<RECT*>(lParam);
		scaling_factor = float(r->right - r->left) / float(base_width);
		SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
		redraw();
		return 0;
	}
	case WM_NCMOUSEMOVE:
		if(under_mouse.what != object::none) {
			under_mouse = hit{};
			redraw();
		}
		break;
	case WM_MOUSEMOVE: {
		TRACKMOUSEEVENT track{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
		TrackMouseEvent(&track);
		mouse_moved(lParam);
		return 0;
	}
	case WM_MOUSELEAVE:
		mouse_x = mouse_y = -1;
		under_mouse = hit{};
		redraw();
		return 0;
	case WM_LBUTTONDOWN:
		mouse_moved(lParam);
		mouse_click();
		if(dragging_slider)
			mouse_moved(lParam);
		return 0;
	case WM_LBUTTONUP:
		if(dragging_slider) {
			dragging_slider = false;
			ReleaseCapture();
			redraw();
		}
		return 0;
	case WM_MOUSEWHEEL:
		scroll(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -2 : 2);
		return 0;
	case WM_KEYDOWN:
		if(wParam == VK_RETURN) {
			play(false);
			redraw();
		} else if(wParam == VK_ESCAPE) {
			PostMessageW(hwnd, WM_CLOSE, 0, 0);
		}
		return 0;
	case WM_TIMER:
		redraw();
		return 0;
	case wm_prepared: {
		std::unique_ptr<native_string> name(reinterpret_cast<native_string*>(lParam));
		prepared(*name);
		redraw();
		return 0;
	}
	case WM_NCCALCSIZE:
		if(wParam == TRUE)
			return 0;
		break;
	case WM_NCHITTEST: {
		RECT window_rect;
		GetWindowRect(hwnd, &window_rect);
		if(GET_Y_LPARAM(lParam) < window_rect.top + int32_t(strip_height * scaling_factor)
			&& GET_X_LPARAM(lParam) < window_rect.left + int32_t(close_rect.x * scaling_factor))
			return HTCAPTION;
		return HTCLIENT;
	}
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT: {
		PAINTSTRUCT ps;
		auto dc = BeginPaint(hwnd, &ps);
		paint(dc);
		EndPaint(hwnd, &ps);
		return 0;
	}
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	default:
		break;
	}
	return DefWindowProcW(hwnd, message, wParam, lParam);
}

// "-preview file.png [scale] [preparing|changed|hover]": draws the window into a picture, for tests
bool preview() {
	int count = 0;
	auto arguments = CommandLineToArgvW(GetCommandLineW(), &count);
	if(!arguments || count < 3 || std::wstring(arguments[1]) != L"-preview")
		return false;
	load_lists();
	float const scale = count > 3 ? float(_wtof(arguments[3])) : 1.0f;
	if(count > 4) {
		std::wstring const what = arguments[4];
		preparing = what == L"preparing";
		files_changed = files_changed || what == L"changed";
		if(what == L"hover") {
			mouse_x = list_rect.x + 100;
			mouse_y = list_rect.y + 10;
			under_mouse = find_under_mouse();
		}
	}
	Gdiplus::Bitmap target(INT(base_width * scale), INT(base_height * scale), PixelFormat32bppARGB);
	render_to(target, scale);
	CLSID const png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
	target.Save(arguments[2], &png);
	return true;
}

} // namespace launcher

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	if(!SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
		return 0;
	ULONG_PTR gdiplus_token = 0;
	Gdiplus::GdiplusStartupInput gdiplus_input;
	Gdiplus::GdiplusStartup(&gdiplus_token, &gdiplus_input, nullptr);

	// everything is looked for next to the launcher
	wchar_t program[4096] = { 0 };
	GetModuleFileNameW(nullptr, program, 4095);
	std::error_code ec;
	if(auto const folder = std::filesystem::path(program).parent_path(); std::filesystem::exists(folder / L"Mercator.exe", ec))
		SetCurrentDirectoryW(folder.c_str());

	if(launcher::preview())
		return 0;

	WNDCLASSEX wcex = {};
	wcex.cbSize = UINT(sizeof(WNDCLASSEX));
	wcex.lpfnWndProc = launcher::WndProc;
	wcex.hInstance = GetModuleHandle(nullptr);
	wcex.hIcon = (HICON)LoadImage(GetModuleHandleW(nullptr), MAKEINTRESOURCE(IDI_ICON1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
	wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
	wcex.lpszClassName = NATIVE("mercator_launcher_class");
	if(RegisterClassEx(&wcex) == 0)
		window::emit_error_message("Unable to register window class", true);

	auto const hwnd = CreateWindowEx(0, L"mercator_launcher_class", L"Project Mercator Launcher", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, 0, 0, NULL, NULL, GetModuleHandle(nullptr), nullptr);
	if(hwnd) {
		POINT cursor{ 0, 0 };
		GetCursorPos(&cursor);
		MONITORINFO mi;
		mi.cbSize = sizeof(mi);
		GetMonitorInfo(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &mi);
		auto const space_x = mi.rcWork.right - mi.rcWork.left;
		auto const space_y = mi.rcWork.bottom - mi.rcWork.top;
		auto const fits = std::min(float(space_x) / float(launcher::base_width), float(space_y) / float(launcher::base_height));
		launcher::scaling_factor = std::min(fits, std::max(0.75f, std::round(float(space_y) / 1040.0f * 4.0f) / 4.0f));
		auto const width = int32_t(launcher::base_width * launcher::scaling_factor);
		auto const height = int32_t(launcher::base_height * launcher::scaling_factor);
		SetWindowPos(hwnd, nullptr, mi.rcWork.left + (space_x - width) / 2, mi.rcWork.top + (space_y - height) / 2, width, height, SWP_NOZORDER | SWP_FRAMECHANGED);
		// moving it to another monitor may have rescaled it
		RECT r;
		GetWindowRect(hwnd, &r);
		launcher::scaling_factor = float(r.right - r.left) / float(launcher::base_width);
		ShowWindow(hwnd, SW_SHOWNORMAL);
		UpdateWindow(hwnd);
	}

	MSG msg;
	while(GetMessage(&msg, NULL, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	CoUninitialize();
	return 0;
}
