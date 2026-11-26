#include "system_state.hpp"
#include "serialization.hpp"
#include <filesystem>
#include <iterator>
#include <string_view>

#ifndef UNICODE
#define UNICODE
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include <Windows.h>
#include <shellapi.h>
#include "Objbase.h"
#include "window.hpp"

#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "icu.lib")

namespace extension { int run_world_preview(sys::state&, int, wchar_t**); }

static sys::state game_state; // too big for the stack
static CRITICAL_SECTION guard_abort_handler;

static std::filesystem::path sibling_executable(wchar_t const* name) {
	wchar_t executable[32768];
	auto const length = GetModuleFileNameW(nullptr, executable, DWORD(std::size(executable)));
	if(length == 0 || length >= std::size(executable))
		return {};
	return std::filesystem::path(std::wstring_view(executable, length)).parent_path() / name;
}

void signal_abort_handler(int) {
	static bool run_once = false;

	EnterCriticalSection(&guard_abort_handler);
	if(run_once == false) {
		run_once = true;

		STARTUPINFO si;
		ZeroMemory(&si, sizeof(si));
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi;
		ZeroMemory(&pi, sizeof(pi));
		// Start the child process. 
		auto const debugger = sibling_executable(L"dbg_mercator.exe");
		if(!debugger.empty() && CreateProcessW(
			debugger.c_str(),   // Module name
			NULL, // Command line
			NULL, // Process handle not inheritable
			NULL, // Thread handle not inheritable
			FALSE, // Set handle inheritance to FALSE
			0, // No creation flags
			NULL, // Use parent's environment block
			NULL, // Use parent's starting directory 
			&si, // Pointer to STARTUPINFO structure
			&pi) == 0) {

			// create process failed
			LeaveCriticalSection(&guard_abort_handler);
			return;

		}
		// Wait until child process exits.
		WaitForSingleObject(pi.hProcess, INFINITE);
		// Close process and thread handles. 
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
	}
	LeaveCriticalSection(&guard_abort_handler);
}

LONG WINAPI uef_wrapper(struct _EXCEPTION_POINTERS* lpTopLevelExceptionFilter) {
	signal_abort_handler(0);
	return EXCEPTION_CONTINUE_SEARCH;
}

void generic_wrapper() {
	signal_abort_handler(0);
}
void invalid_parameter_wrapper(
   const wchar_t* expression,
   const wchar_t* function,
   const wchar_t* file,
   unsigned int line,
   uintptr_t pReserved
) {
	signal_abort_handler(0);
}

void EnableCrashingOnCrashes() {
	typedef BOOL(WINAPI* tGetPolicy)(LPDWORD lpFlags);
	typedef BOOL(WINAPI* tSetPolicy)(DWORD dwFlags);
	const DWORD EXCEPTION_SWALLOWING = 0x1;

	HMODULE kernel32 = LoadLibraryA("kernel32.dll");
	if(kernel32) {
		tGetPolicy pGetPolicy = (tGetPolicy)GetProcAddress(kernel32, "GetProcessUserModeExceptionPolicy");
		tSetPolicy pSetPolicy = (tSetPolicy)GetProcAddress(kernel32, "SetProcessUserModeExceptionPolicy");
		if(pGetPolicy && pSetPolicy) {
			DWORD dwFlags;
			if(pGetPolicy(&dwFlags)) {
				// Turn off the filter
				pSetPolicy(dwFlags & ~EXCEPTION_SWALLOWING);
			}
		}
	}
	BOOL insanity = FALSE;
	SetUserObjectInformationA(GetCurrentProcess(), UOI_TIMERPROC_EXCEPTION_SUPPRESSION, &insanity, sizeof(insanity));
}

int WINAPI wWinMain(HINSTANCE /*hInstance*/, HINSTANCE /*hPrevInstance*/, LPWSTR /*commandline*/, int /*nCmdShow*/
) {

#ifdef _DEBUG
	HeapSetInformation(NULL, HeapEnableTerminationOnCorruption, NULL, 0);
#endif

	InitializeCriticalSection(&guard_abort_handler);

	if(!IsDebuggerPresent()) {
		EnableCrashingOnCrashes();
		_set_purecall_handler(generic_wrapper);
		_set_invalid_parameter_handler(invalid_parameter_wrapper);
		_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
		SetUnhandledExceptionFilter(uef_wrapper);
		signal(SIGABRT, signal_abort_handler);
	}

	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

	if(SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) {
		// do everything here: create a window, read messages

		int num_params = 0;
		auto parsed_cmd = CommandLineToArgvW(GetCommandLineW(), &num_params);
		if(parsed_cmd && num_params > 1 && (std::wstring_view(parsed_cmd[1]) == L"--synthetic-map" ||
				std::wstring_view(parsed_cmd[1]) == L"--eu4-map" || std::wstring_view(parsed_cmd[1]) == L"--eu4-map-parity" ||
				std::wstring_view(parsed_cmd[1]) == L"--eu4-map-mod" || std::wstring_view(parsed_cmd[1]) == L"--eu4-map-ui")) {
			auto const result = extension::run_world_preview(game_state, num_params, parsed_cmd);
			LocalFree(parsed_cmd);
			CoUninitialize();
			return result;
		}

		int headless_speed = 6;
		bool headless_repeat = false;
		bool headless = false;
		bool has_identity = false;
		native_string server_save;
		std::string server_autosave = "monthly";

		network::port_forwarder forwarding_apparatus;

		if(num_params < 2) {
#ifdef NDEBUG
			// Keep a direct Mercator.exe start useful for players and launch the
			// frontend which selects mods and prepares the required scenario file.
			STARTUPINFOW startup_info{};
			startup_info.cb = sizeof(startup_info);
			PROCESS_INFORMATION process_info{};
			auto const launcher = sibling_executable(L"launch_mercator.exe");
			if(launcher.empty() || CreateProcessW(launcher.c_str(), nullptr, nullptr, nullptr, FALSE, 0,
				nullptr, launcher.parent_path().c_str(), &startup_info, &process_info) == 0) {
				window::emit_error_message("Unable to start launch_mercator.exe. Place it next to Mercator.exe.", true);
			} else {
				CloseHandle(process_info.hProcess);
				CloseHandle(process_info.hThread);
			}
			LocalFree(parsed_cmd);
			return 0;
#else
			
			add_root(game_state.common_fs, NATIVE("."));				 // for the moment this lets us find the shader files
			

			if(!sys::try_read_scenario_and_save_file(game_state, NATIVE("development_test_file.bin"))) {
				// scenario making functions
				parsers::error_handler err{ "" };

				simple_fs::file_system fs_root;
				simple_fs::add_root(fs_root, L".");

				auto root = get_root(fs_root);
				auto common = open_directory(root, NATIVE("common"));

				parsers::bookmark_context bookmark_context;
				if(auto f = open_file(common, NATIVE("bookmarks.txt")); f) {
					auto bookmark_content = simple_fs::view_contents(*f);
					err.file_name = "bookmarks.txt";
					parsers::token_generator gen(bookmark_content.data, bookmark_content.data + bookmark_content.file_size);
					parsers::parse_bookmark_file(gen, err, bookmark_context);
					assert(!bookmark_context.bookmark_dates.empty());
				} else {
					err.accumulated_errors += "File common/bookmarks.txt could not be opened\n";
				}

				auto to_hex = [](uint64_t v) {
					native_string ret;
					constexpr native_char digits[] = NATIVE("0123456789ABCDEF");
					do {
						ret += digits[v & 0x0F];
						v = v >> 4;
					} while(v != 0);
					return ret;
				};

				sys::checksum_key scenario_key;
				for(uint32_t date_index = 0; date_index < uint32_t(bookmark_context.bookmark_dates.size()); date_index++) {
					err.accumulated_errors.clear();
					err.accumulated_warnings.clear();
					//
					auto inner_game_state = std::make_unique<sys::state>();
					simple_fs::add_root(inner_game_state->common_fs, L".");

					inner_game_state->load_scenario_data(err, bookmark_context.bookmark_dates[date_index].date_);
					if(err.fatal)
						break;
					if(date_index == 0) {
						auto sdir = simple_fs::get_or_create_scenario_directory();
						int32_t append = 0;
						auto time_stamp = uint64_t(std::time(0));
						auto selected_scenario_file = native_string(NATIVE("development_test_file.bin"));
						sys::write_scenario_file(*inner_game_state, selected_scenario_file, 0);
						if(auto of = simple_fs::open_file(sdir, selected_scenario_file); of) {
							auto content = view_contents(*of);
							auto desc = sys::extract_mod_information(reinterpret_cast<uint8_t const*>(content.data), content.file_size);
						}
						scenario_key = inner_game_state->scenario_checksum;
					} else {
						inner_game_state->scenario_checksum = scenario_key;
						sys::write_save_file(*inner_game_state, sys::save_type::bookmark, bookmark_context.bookmark_dates[date_index].name_);
					}
				}

				if(!err.accumulated_errors.empty()) {
					auto assembled_file = std::string("You can still play the mod, but it might be unstable\r\nThe following problems were encountered while creating the scenario:\r\n\r\nErrors:\r\n") + err.accumulated_errors + "\r\n\r\nWarnings:\r\n" + err.accumulated_warnings;
					auto pdir = simple_fs::get_or_create_settings_directory();
					simple_fs::write_file(pdir, NATIVE("scenario_errors.txt"), assembled_file.data(), uint32_t(assembled_file.length()));

					auto fname = simple_fs::get_full_name(pdir) + NATIVE("\\scenario_errors.txt");
					ShellExecuteW(
							nullptr,
							L"open",
							fname.c_str(),
							nullptr,
							nullptr,
							SW_NORMAL
						);
					
					std::abort();
				}
				if(!sys::try_read_scenario_and_save_file(game_state, NATIVE("development_test_file.bin")))
					std::abort();
			}

			game_state.fill_unsaved_data();
#endif
		} else {
			for(int i = 1; i < num_params; ++i) {
				if(native_string(parsed_cmd[i]) == NATIVE("-host")) {
					forwarding_apparatus.start_forwarding();
					game_state.network_mode = sys::network_mode_type::host;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-join")) {
					game_state.network_mode = sys::network_mode_type::client;
					game_state.network_state.ip_address = "127.0.0.1";
					if(i + 1 < num_params) {
						network::split_address(simple_fs::native_to_utf8(native_string(parsed_cmd[i + 1])), game_state.network_state.ip_address, game_state.network_state.port);
						i++;
					}
				} else if(native_string(parsed_cmd[i]) == NATIVE("-server")) {
					game_state.network_mode = sys::network_mode_type::host;
					game_state.network_state.as_dedicated = true;
					headless = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-port") && i + 1 < num_params) {
					game_state.network_state.port = uint16_t(std::atoi(simple_fs::native_to_utf8(native_string(parsed_cmd[++i])).c_str()));
				} else if(native_string(parsed_cmd[i]) == NATIVE("-control") && i + 1 < num_params) {
					game_state.network_state.control_port = uint16_t(std::atoi(simple_fs::native_to_utf8(native_string(parsed_cmd[++i])).c_str()));
				} else if(native_string(parsed_cmd[i]) == NATIVE("-save") && i + 1 < num_params) {
					server_save = native_string(parsed_cmd[++i]);
				} else if(native_string(parsed_cmd[i]) == NATIVE("-autosave") && i + 1 < num_params) {
					server_autosave = simple_fs::native_to_utf8(native_string(parsed_cmd[++i]));
				} else if(native_string(parsed_cmd[i]) == NATIVE("-identity") && i + 1 < num_params) {
					// several players on one computer
					auto const text = simple_fs::native_to_utf8(native_string(parsed_cmd[++i]));
					for(size_t k = 0; k < text.size() && k < sizeof(game_state.network_state.identity); ++k)
						game_state.network_state.identity[k] = uint8_t(text[k]);
					has_identity = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-log") && i + 1 < num_params) {
					_wputenv_s(L"MERCATOR_SERVER_LOG", parsed_cmd[++i]);
				} else if(native_string(parsed_cmd[i]) == NATIVE("-daily-check")) {
					game_state.network_state.daily_check = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-name")) {
					if(i + 1 < num_params) {
						std::string nickname = simple_fs::native_to_utf8(native_string(parsed_cmd[i + 1]));
						memcpy(game_state.network_state.nickname.data, nickname.data(), std::min<size_t>(nickname.length(), sizeof(game_state.network_state.nickname.data) - 1));
						i++;
					}
				} else if(native_string(parsed_cmd[i]) == NATIVE("-password")) {
					if(i + 1 < num_params) {
						auto str = simple_fs::native_to_utf8(native_string(parsed_cmd[i + 1]));
						std::memset(game_state.network_state.password, '\0', sizeof(game_state.network_state.password));
						std::memcpy(game_state.network_state.password, str.c_str(), std::min(sizeof(game_state.network_state.password), str.length()));
						i++;
					}
				} else if(native_string(parsed_cmd[i]) == NATIVE("-v6")) {
					game_state.network_state.as_v6 = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-v4")) {
					game_state.network_state.as_v6 = false;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-headless")) {
					headless = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-repeat")) {
					headless_repeat = true;
				} else if(native_string(parsed_cmd[i]) == NATIVE("-speed")) {
					if(i + 1 < num_params) {
						auto str = simple_fs::native_to_utf8(native_string(parsed_cmd[i + 1]));
						headless_speed = std::atoi(str.c_str());
						i++;
					}
				}
			}

			if(headless && game_state.network_mode != sys::network_mode_type::single_player) {
				game_state.network_state.headless = true;
				_wputenv_s(L"ALICE_NO_DIALOGS", L"1");
			}
			if(game_state.network_mode == sys::network_mode_type::client && !has_identity)
				network::load_or_create_identity(game_state);

			if(sys::try_read_scenario_and_save_file(game_state, parsed_cmd[1])) {
				game_state.fill_unsaved_data();
			} else {
				auto msg = std::string("Scenario file ") + simple_fs::native_to_utf8(parsed_cmd[1]) + " could not be read";
				window::emit_error_message(msg, true);
				return 0;
			}

			network::init(game_state);
		}
		LocalFree(parsed_cmd);

		// scenario loading functions (would have to run these even when scenario is pre-built)
		game_state.load_user_settings();
		ui::populate_definitions_map(game_state);

		if(game_state.network_state.headless) {
			// dedicated server, or a windowless client for testing: the lobby first
			game_state.user_settings.autosaves = sys::autosave_frequency::none;
			if(game_state.network_state.as_dedicated) {
				if(server_autosave == "daily") game_state.user_settings.autosaves = sys::autosave_frequency::daily;
				else if(server_autosave == "monthly") game_state.user_settings.autosaves = sys::autosave_frequency::monthly;
				else if(server_autosave == "yearly") game_state.user_settings.autosaves = sys::autosave_frequency::yearly;
			}
			game_state.actual_game_speed = 0;
			game_state.ui_pause.store(false, std::memory_order::release);
			game_scene::switch_scene(game_state, game_scene::scene_id::pick_nation);
			if(game_state.network_state.as_dedicated && !server_save.empty() && !network::load_dedicated_save(game_state, server_save))
				network::log(game_state, "save could not be loaded: " + simple_fs::native_to_utf8(server_save));
			game_state.game_loop();
		} else if(headless) {
			game_state.actual_game_speed = headless_speed;
			game_state.ui_pause.store(false, std::memory_order::release);
			game_scene::switch_scene(game_state, game_scene::scene_id::in_game_basic);
			game_state.local_player_nation = dcon::nation_id{};
			if(headless_repeat) {
				std::thread update_thread([&]() { game_state.game_loop(); });
				while(!game_state.quit_signaled.load(std::memory_order::acquire)) {
					while(game_state.current_scene.game_in_progress) {
						std::this_thread::sleep_for(std::chrono::milliseconds(15));
					}
					//Reload savefile
					network::finish(game_state, true);
					game_state.actual_game_speed = 0;
					//
					if(sys::try_read_scenario_and_save_file(game_state, parsed_cmd[1])) {
						game_state.fill_unsaved_data();
					} else {
						auto msg = std::string("Scenario file ") + simple_fs::native_to_utf8(parsed_cmd[1]) + " could not be read";
						window::emit_error_message(msg, true);
						return 0;
					}
					//
					network::init(game_state);
					game_scene::switch_scene(game_state, game_scene::scene_id::in_game_basic);
					game_state.actual_game_speed = headless_speed;
				};
				update_thread.join();
			} else {
				game_state.game_loop();
			}
		} else {
			std::thread update_thread([&]() { game_state.game_loop(); });
			// entire game runs during this line
			window::create_window(game_state, window::creation_parameters{ 1024, 780, window::window_state::maximized, game_state.user_settings.prefer_fullscreen });
			game_state.quit_signaled.store(true, std::memory_order_release);
			update_thread.join();
		}

		network::finish(game_state, true);
		CoUninitialize();
	}
	return 0;
}
