#include "system_state.hpp"
#include "gui_nation_picker.hpp"
#include "network.hpp"
#ifdef _WIN64
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace ui {

void open_startup_multiplayer(sys::state& state, bool open) {
	auto* const frontend = static_cast<window_element_base*>(state.ui_state.main_menu_win);
	if(!frontend)
		return;
	state.ui_state.edit_target = nullptr;
	if(auto* w = frontend->get_child_by_name(state, "multiplayer_menu"))
		w->set_visible(state, open);
	if(auto* w = frontend->get_child_by_name(state, "mainmenu_panel"))
		w->set_visible(state, !open);
}

static native_string in_quotes(native_string const& text) {
	return NATIVE("\"") + text + NATIVE("\"");
}

static bool start_again(sys::state& state, native_string const& scenario, native_string const& arguments) {
#ifdef _WIN64
	wchar_t program[4096] = { 0 };
	GetModuleFileNameW(nullptr, program, 4095);
	native_string command = in_quotes(program) + NATIVE(" ") + in_quotes(scenario) + NATIVE(" ") + arguments;
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if(CreateProcessW(program, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) == 0)
		return false;
	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	window::close_window(state);
	return true;
#else
	return false;
#endif
}

void leave_multiplayer(sys::state& state) {
	start_again(state, state.loaded_scenario_file, NATIVE(""));
}

message_result startup_mp_edit_box::on_key_down(sys::state& state, sys::virtual_key key, sys::key_modifiers mods) noexcept {
	if(state.ui_state.edit_target == this && is_visible()) {
		if(key == sys::virtual_key::RETURN) {
			static_cast<startup_multiplayer_window*>(parent)->press(state, 0);
			return message_result::consumed;
		} else if(key == sys::virtual_key::TAB) {
			if(next) {
				next->set_value(state, next->value(state));
				state.ui_state.edit_target = next;
			}
			return message_result::consumed;
		} else if(key == sys::virtual_key::ESCAPE) {
			state.ui_state.edit_target = nullptr;
			return message_result::consumed;
		}
	}
	return edit_box_element_base::on_key_down(state, key, mods);
}

void startup_mp_button::button_action(sys::state& state) noexcept {
	static_cast<startup_multiplayer_window*>(parent)->press(state, purpose);
}

std::unique_ptr<element_base> startup_multiplayer_window::make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept {
	auto const button = [&](int32_t purpose, std::string const& label) {
		auto ptr = make_element_by_type<startup_mp_button>(state, id);
		ptr->purpose = purpose;
		ptr->label = label;
		if(!label.empty())
			ptr->set_button_text(state, label);
		return ptr;
	};
	if(name == "playername") {
		edit_def = id;
		auto ptr = make_element_by_type<startup_mp_edit_box>(state, id);
		ptr->base_data.position.x += 8;
		ptr->base_data.position.y += 4; // into the frame that is part of the picture
		name_box = ptr.get();
		return ptr;
	} else if(name == "name_label") {
		label_def = id;
	} else if(name == "host") {
		auto ptr = button(1, "");
		ptr->base_data.position.y = int16_t(315);
		return ptr;
	} else if(name == "join_direct") {
		auto ptr = button(0, "Join server");
		ptr->base_data.position.y = int16_t(270);
		return ptr;
	} else if(name == "back") {
		auto ptr = button(2, "");
		ptr->base_data.position.y = int16_t(385);
		return ptr;
	} else if(name == "games" || name == "join" || name == "scan" || name == "metaserver") {
		return make_element_by_type<invisible_element>(state, id);
	}
	return nullptr;
}

startup_mp_edit_box* startup_multiplayer_window::add_row(sys::state& state, int16_t y, std::string const& text, bool secret) {
	auto label = make_element_by_type<startup_mp_label>(state, label_def);
	label->base_data.position.x = int16_t(150);
	label->base_data.position.y = int16_t(y + 6);
	label->show(state, text);
	add_child_to_front(std::move(label));

	auto box = make_element_by_type<startup_mp_edit_box>(state, edit_def);
	box->base_data.position.x = int16_t(245);
	box->base_data.position.y = y;
	box->base_data.size.x = int16_t(190);
	box->base_data.size.y = int16_t(32);
	box->is_secret = secret;
	box->draw_frame = true;
	box->set_value(state, "");
	auto* result = box.get();
	add_child_to_front(std::move(box));
	return result;
}

void startup_multiplayer_window::on_create(sys::state& state) noexcept {
	window_element_base::on_create(state);
	// the original places the panel left of the middle of the screen
	if(auto* panel = get_child_by_name(state, "bg_multiplayer_menu"); panel && base_data.get_orientation() == orientation::center)
		base_data.position.x = int16_t(-(panel->base_data.position.x + panel->base_data.size.x / 2));
	if(name_box && label_def) {
		address_box = add_row(state, 122, "Address:", false);
		address_box->max_length = 120;
		password_box = add_row(state, 160, "Password:", true);
		password_box->max_length = 16;
		name_box->max_length = 24;
		name_box->next = address_box;
		address_box->next = password_box;
		password_box->next = name_box;

		auto line = make_element_by_type<startup_mp_label>(state, label_def);
		line->base_data.position.x = int16_t(150);
		line->base_data.position.y = int16_t(206);
		line->base_data.size.x = int16_t(290);
		status = line.get();
		line->show(state, " ");
		add_child_to_front(std::move(line));

		std::string player = "Player";
		std::string address;
		if(auto f = simple_fs::open_file(simple_fs::get_or_create_settings_directory(), NATIVE("multiplayer.txt")); f) {
			auto const content = simple_fs::view_contents(*f);
			std::string text(content.data, content.file_size);
			auto const line_end = text.find('\n');
			player = text.substr(0, line_end);
			if(line_end != std::string::npos)
				address = text.substr(line_end + 1, text.find('\n', line_end + 1) - line_end - 1);
		}
		name_box->set_value(state, player);
		address_box->set_value(state, address);
	}
	set_visible(state, false);
}

static std::string clean_text(std::string const& text, bool keep_spaces) {
	std::string result;
	for(auto c : text) {
		if(c == '"' || c == '\\' || uint8_t(c) < 32)
			continue;
		result += (c == ' ' && !keep_spaces) ? '_' : c;
	}
	return result;
}

std::string startup_multiplayer_window::entered_name(sys::state& state) {
	auto const player = clean_text(name_box->value(state), false);
	return player.empty() ? std::string("Player") : player;
}

void startup_multiplayer_window::remember(sys::state& state) {
	auto const text = entered_name(state) + "\n" + clean_text(address_box->value(state), false) + "\n";
	simple_fs::write_file(simple_fs::get_or_create_settings_directory(), NATIVE("multiplayer.txt"), text.data(), uint32_t(text.size()));
}

void startup_multiplayer_window::launch(sys::state& state, native_string const& scenario, bool hosting) {
	remember(state);
	auto const password = clean_text(password_box->value(state), true);
	native_string arguments = hosting ? native_string(NATIVE("-host")) : NATIVE("-join ") + in_quotes(simple_fs::utf8_to_native(clean_text(address_box->value(state), false)));
	arguments += NATIVE(" -name ") + in_quotes(simple_fs::utf8_to_native(entered_name(state)));
	if(!password.empty())
		arguments += NATIVE(" -password ") + in_quotes(simple_fs::utf8_to_native(password));
	if(!start_again(state, scenario, arguments))
		status->show(state, "The game could not be started again.");
}

// "https://...", or a name on the internet without a port. Numbers, names of the home network and anything with a port
// are connected to directly.
static bool is_website(std::string const& address) {
	if(address.find("://") != std::string::npos)
		return true;
	auto const last_dot = address.rfind('.');
	if(last_dot == std::string::npos || last_dot + 1 >= address.size() || address.find(':') != std::string::npos)
		return false;
	auto const ending = address.substr(last_dot + 1);
	if(ending == "local" || ending == "lan" || ending == "home" || ending == "internal" || ending == "arpa")
		return false;
	return std::isalpha(static_cast<unsigned char>(ending[0])) != 0;
}

bool startup_multiplayer_window::start_helper(std::string const& address, std::string const& player, std::string const& password) {
#ifdef _WIN64
	wchar_t program[4096] = { 0 };
	GetModuleFileNameW(nullptr, program, 4095);
	native_string helper = program;
	helper = helper.substr(0, helper.find_last_of(L'\\') + 1) + NATIVE("alice_connect.exe");
	native_string command = in_quotes(helper) + NATIVE(" join ") + in_quotes(simple_fs::utf8_to_native(address)) + NATIVE(" ") + in_quotes(simple_fs::utf8_to_native(player));

	SECURITY_ATTRIBUTES inherit{};
	inherit.nLength = sizeof(inherit);
	inherit.bInheritHandle = TRUE;
	HANDLE read_end = nullptr;
	HANDLE write_end = nullptr;
	if(!CreatePipe(&read_end, &write_end, &inherit, 0))
		return false;
	SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdOutput = write_end;
	PROCESS_INFORMATION pi{};
	// not on the command line, where every program could read it
	SetEnvironmentVariableW(L"ALICE_CONNECT_PASSWORD", simple_fs::utf8_to_native(password).c_str());
	auto const started = CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
	SetEnvironmentVariableW(L"ALICE_CONNECT_PASSWORD", nullptr);
	CloseHandle(write_end);
	if(!started) {
		CloseHandle(read_end);
		return false;
	}
	CloseHandle(pi.hThread);
	AllowSetForegroundWindow(pi.dwProcessId);
	helper_process = pi.hProcess;
	helper_launched.store(false, std::memory_order::release);
	worker = std::thread([this, read_end]() {
		std::string input;
		char buffer[512];
		DWORD count = 0;
		while(!helper_launched.load(std::memory_order::acquire) && ReadFile(read_end, buffer, sizeof(buffer), &count, nullptr) && count != 0) {
			input.append(buffer, count);
			for(auto end = input.find('\n'); end != std::string::npos; end = input.find('\n')) {
				auto line = input.substr(0, end);
				input.erase(0, end + 1);
				while(!line.empty() && uint8_t(line.back()) <= 32)
					line.pop_back();
				if(line == "LAUNCH") {
					helper_launched.store(true, std::memory_order::release);
				} else if(line.size() > 2 && line[1] == ' ') {
					std::lock_guard lock{ progress_lock };
					progress = line.substr(2);
				}
			}
		}
		CloseHandle(read_end);
		finished.store(true, std::memory_order::release);
	});
	return true;
#else
	return false;
#endif
}

void startup_multiplayer_window::stop_helper() {
#ifdef _WIN64
	if(helper_process) {
		if(!helper_launched.load(std::memory_order::acquire)) // otherwise it carries the connection of the new game
			TerminateProcess(helper_process, 1);
		CloseHandle(helper_process);
		helper_process = nullptr;
	}
#endif
	if(worker.joinable())
		worker.join();
}

startup_multiplayer_window::~startup_multiplayer_window() {
	stop_helper();
}

void startup_multiplayer_window::press(sys::state& state, int32_t purpose) {
	if(!status)
		return;
	if(busy) {
		if(through_website && purpose == 2 && !helper_launched.load(std::memory_order::acquire)) { // cancel
			stop_helper();
			busy = false;
			status->show(state, " ");
		}
		return;
	}
	if(purpose == 2) {
		open_startup_multiplayer(state, false);
	} else if(purpose == 1) {
		launch(state, state.loaded_scenario_file, true);
	} else {
		stop_helper();
		status->show(state, "Contacting the server...");
		finished.store(false, std::memory_order::release);
		auto const address = clean_text(address_box->value(state), false);
		through_website = is_website(address);
		if(through_website) {
			remember(state);
			shown_progress.clear();
			{
				std::lock_guard lock{ progress_lock };
				progress = "Contacting the server...";
			}
			busy = start_helper(address, entered_name(state), clean_text(password_box->value(state), true));
			if(!busy)
				status->show(state, "alice_connect.exe is missing.");
		} else {
			busy = true;
			worker = std::thread([this, address, password = password_box->value(state)]() {
				answer = network::probe_server(address, password);
				finished.store(true, std::memory_order::release);
			});
		}
	}
}

void startup_multiplayer_window::render(sys::state& state, int32_t x, int32_t y) noexcept {
	if(busy && through_website) {
		std::string text;
		{
			std::lock_guard lock{ progress_lock };
			text = progress;
		}
		if(text != shown_progress) {
			shown_progress = text;
			status->show(state, text);
		}
		if(finished.load(std::memory_order::acquire)) {
			busy = false;
			if(helper_launched.load(std::memory_order::acquire))
				window::close_window(state);
		}
	} else if(busy && finished.load(std::memory_order::acquire)) {
		busy = false;
		status->show(state, answer.message);
		if(answer.success)
			launch(state, answer.scenario_file, false);
	}
	window_element_base::render(state, x, y);
}

}
