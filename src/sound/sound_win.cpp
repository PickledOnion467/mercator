#include "sound.hpp"
#include "system_state.hpp"
#include "Dshow.h"
#include <filesystem>
#include <fstream>
#include <algorithm>

#define WM_GRAPHNOTIFY (WM_APP + 1)

#pragma comment(lib, "Strmiids.lib")

namespace sound {

constexpr int32_t volume_function(float v) {
	return std::clamp(int32_t((v + -1.0f) * 4'500.0f), -10'000, 0);
}

audio_instance::~audio_instance() {
	if(audio_interface) {
		((IBasicAudio*)audio_interface)->Release();
		audio_interface = nullptr;
	}
	if(control_interface) {
		((IMediaControl*)control_interface)->Release();
		control_interface = nullptr;
	}
	if(seek_interface) {
		((IMediaSeeking*)seek_interface)->Release();
		seek_interface = nullptr;
	}
	if(event_interface) {
		((IMediaEventEx*)event_interface)->SetNotifyWindow(NULL, 0, NULL);
		((IMediaEventEx*)event_interface)->Release();
		event_interface = nullptr;
	}
	if(graph_interface) {
		((IGraphBuilder*)graph_interface)->Release();
		graph_interface = nullptr;
	}
}

// Windows does not recognize an mp3 behind a tag with a large picture; such a file is played from a temporary copy without the tag.
static std::wstring playable_file(std::wstring const& name) {
	namespace fs = std::filesystem;
	std::ifstream in(fs::path(name), std::ios::binary);
	unsigned char h[10] = { 0 };
	if(!in.read(reinterpret_cast<char*>(h), 10) || h[0] != 'I' || h[1] != 'D' || h[2] != '3')
		return name;
	auto const tag = 10u + ((uint32_t(h[6] & 127) << 21) | (uint32_t(h[7] & 127) << 14) | (uint32_t(h[8] & 127) << 7) | uint32_t(h[9] & 127));
	if(tag < 32 * 1024)
		return name;
	std::error_code ec;
	auto const total = fs::file_size(fs::path(name), ec);
	if(ec || total <= tag)
		return name;
	auto const folder = fs::temp_directory_path(ec) / L"Victoria II (Rust) music";
	fs::create_directories(folder, ec);
	auto const copy = folder / fs::path(name).filename();
	if(fs::exists(copy, ec) && fs::file_size(copy, ec) == total - tag)
		return copy.wstring();
	in.seekg(tag);
	std::ofstream out(copy, std::ios::binary | std::ios::trunc);
	out << in.rdbuf();
	out.close();
	return out && fs::file_size(copy, ec) == total - tag ? copy.wstring() : name;
}

void audio_instance::play(float volume, bool as_music, void* window_handle) {
	if(volume * volume_multiplier <= 0.0f || filename.size() == 0)
		return;

	if(!graph_interface) {
		IGraphBuilder* pGraph = nullptr;

		HRESULT hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_IGraphBuilder, (void**)&pGraph);
		if(FAILED(hr)) {
			window::emit_error_message("failed to create graph builder", false);
			return;
		}

		auto const file = as_music ? playable_file(filename) : filename;
		hr = pGraph->RenderFile(file.c_str(), nullptr);
		if(FAILED(hr)) {
			window::emit_error_message("unable to play audio file", false);
			volume_multiplier = 0.0f;
			return;
		}
		IMediaControl* pControl = nullptr;
		hr = pGraph->QueryInterface(IID_IMediaControl, (void**)&pControl);
		if(FAILED(hr)) {
			window::emit_error_message("failed to get control interface", false);
			return;
		}
		if(as_music) {
			IMediaEventEx* pEvent = nullptr;
			hr = pGraph->QueryInterface(IID_IMediaEventEx, (void**)&pEvent);
			if(FAILED(hr)) {
				window::emit_error_message("failed to get event interface", false);
				return;
			}
			auto const res_b = pEvent->SetNotifyWindow((OAHWND)window_handle, WM_GRAPHNOTIFY, NULL);
			if(FAILED(res_b)) {
				window::emit_error_message("failed to set notification window", false);
				return;
			}
			event_interface = pEvent;
		}
		IBasicAudio* pAudio = nullptr;
		hr = pGraph->QueryInterface(IID_IBasicAudio, (void**)&pAudio);
		if(FAILED(hr)) {
			window::emit_error_message("failed to get audio interface", false);
			return;
		}
		IMediaSeeking* pSeek = nullptr;
		hr = pGraph->QueryInterface(IID_IMediaSeeking, (void**)&pSeek);
		if(FAILED(hr)) {
			window::emit_error_message("failed to get seeking interface", false);
			return;
		}
		graph_interface = pGraph;
		control_interface = pControl;
		audio_interface = pAudio;
		seek_interface = pSeek;
		hr = ((IBasicAudio*)pAudio)->put_Volume(volume_function(volume * volume_multiplier));
		if(FAILED(hr)) {
			window::emit_error_message("failed to put_Volume", false);
		}
		LONGLONG new_position = 0;
		hr = ((IMediaSeeking*)pSeek)->SetPositions(&new_position, AM_SEEKING_AbsolutePositioning, nullptr, AM_SEEKING_NoPositioning);
		if(FAILED(hr)) {
			window::emit_error_message("failed to SetPositions", false);
		}
		hr = ((IMediaControl*)pControl)->Run();
		if(FAILED(hr)) {
			window::emit_error_message("failed to Run", false);
		}
	} else {
		HRESULT hr;
		if(audio_interface) {
			hr = audio_interface->put_Volume(volume_function(volume * volume_multiplier));
			if(FAILED(hr)) {
				window::emit_error_message("failed to put_Volume", false);
			}
		}
		if(seek_interface) {
			LONGLONG new_position = 0;
			hr = seek_interface->SetPositions(&new_position, AM_SEEKING_AbsolutePositioning, nullptr, AM_SEEKING_NoPositioning);
			if(FAILED(hr)) {
				window::emit_error_message("failed to SetPositions", false);
			}
		}
		if(control_interface) {
			hr = control_interface->Run();
			if(FAILED(hr)) {
				window::emit_error_message("failed to Run", false);
			}
		}
	}
}

void audio_instance::pause() const {
	if(control_interface)
		control_interface->Pause();
}
void audio_instance::resume() const {
	if(control_interface)
		control_interface->Run();
}
void audio_instance::stop() const {
	if(control_interface)
		control_interface->Pause();
}

bool audio_instance::is_playing() const {
	if(seek_interface && volume_multiplier > 0.0f) {
		LONGLONG end_position = 0;
		LONGLONG current_position = 0;
		auto const result = seek_interface->GetPositions(&current_position, &end_position);

		return !(FAILED(result) || current_position >= end_position);
	} else {
		return false;
	}
}

int32_t audio_instance::position_in_seconds() const {
	LONGLONG now = 0;
	if(!seek_interface || FAILED(seek_interface->GetCurrentPosition(&now)))
		return 0;
	return int32_t(now / 10'000'000);
}

void audio_instance::change_volume(float new_volume) const {
	if(new_volume * volume_multiplier > 0.0f) {
		if(audio_interface)
			audio_interface->put_Volume(volume_function(new_volume * volume_multiplier));
	} else {
		if(control_interface)
			control_interface->Pause();
	}
}

void sound_impl::play_new_track(sys::state& ws) {
	if(!shuffled) {
		play_next_track(ws);
	} else if(music_list.size() > 0) {
		// nothing that was played lately
		auto const recent = std::min(history.size(), music_list.size() / 2);
		int32_t result = int32_t(rand() % music_list.size()); // well aware that using rand is terrible, thanks
		for(uint32_t i = 0; i < 64 && (result == last_music || std::find(history.end() - recent, history.end(), result) != history.end()); i++) {
			result = int32_t(rand() % music_list.size());
		}
		play_music(result, ws.user_settings.master_volume * ws.user_settings.music_volume);
	}
}
void sound_impl::play_next_track(sys::state& ws) {
	if(music_list.size() > 0) {
		int32_t result = int32_t((last_music + 1) % music_list.size());
		play_music(result, ws.user_settings.master_volume * ws.user_settings.music_volume);
	}
}
void sound_impl::play_previous_track(sys::state& ws) {
	if(music_list.size() > 0) {
		int32_t result = last_music > 0 ? last_music - 1 : int32_t(music_list.size()) - 1;
		if(!history.empty()) {
			result = history.back();
			history.pop_back();
		}
		auto const kept = history;
		last_music = [&]() { if(last_music != -1) music_list[last_music].stop(); return -1; }();
		history = kept;
		play_music(result, ws.user_settings.master_volume * ws.user_settings.music_volume);
	}
}

bool sound_impl::music_finished() const {
	auto const lm = last_music;
	if(lm == -1)
		return false;

	long evCode;
	LONG_PTR param1, param2;
	auto const event_interface = music_list[lm].event_interface;
	if(event_interface) {
		while(SUCCEEDED(event_interface->GetEvent(&evCode, &param1, &param2, 0))) {
			event_interface->FreeEventParams(evCode, param1, param2);
			switch(evCode) {
			case EC_COMPLETE:	 // Fall through.
			case EC_USERABORT: // Fall through.
				return true;
			default:;
				// nothing
			}
		}
		return false;
	} else {
		return false;
	}
}

void sound_impl::play_effect(audio_instance& s, float volume) {
	if(global_pause)
		return;

	if(!current_effect || current_effect->is_playing() == false) {
		current_effect = &s;
		s.play(volume, false, window_handle);
	}
}

void sound_impl::play_interface_sound(audio_instance& s, float volume) {
	if(global_pause)
		return;

	if(current_interface_sound)
		current_interface_sound->stop();
	current_interface_sound = &s;
	s.play(volume, false, window_handle);
}

void sound_impl::play_music(int32_t track, float volume) {
	if(global_pause)
		return;

	auto const lm = last_music;
	if(lm != -1)
		music_list[lm].stop();
	if(lm != -1 && lm != track) {
		history.push_back(lm);
		if(history.size() > 100)
			history.erase(history.begin());
	}
	last_music = track;
	music_paused = false;
	if(track != -1)
		music_list[track].play(volume, true, window_handle);
}

void sound_impl::change_effect_volume(float v) const {
	if(current_effect)
		current_effect->change_volume(v);
}

void sound_impl::change_interface_volume(float v) const {
	if(current_interface_sound)
		current_interface_sound->change_volume(v);
}

void sound_impl::change_music_volume(float v) const {
	auto const lm = last_music;
	if(lm != -1) {
		music_list[lm].change_volume(v);
	}
}

void sound_impl::pause_effect() const {
	if(current_effect)
		current_effect->pause();
}
void sound_impl::pause_interface_sound() const {
	if(current_interface_sound)
		current_interface_sound->pause();
}
void sound_impl::pause_music() const {
	auto const lm = last_music;
	if(lm != -1) {
		music_list[lm].pause();
	}
}

void sound_impl::resume_effect() const {
	if(current_effect)
		current_effect->resume();
}
void sound_impl::resume_interface_sound() const {
	if(current_interface_sound)
		current_interface_sound->resume();
}
void sound_impl::resume_music() const {
	auto const lm = last_music;
	if(lm != -1 && !music_paused) {
		music_list[lm].resume();
	}
}

// Victoria 3's own copies of its music, if the player has that game: nothing is copied, the files are played where they are.
static std::filesystem::path find_victoria_3() {
	namespace fs = std::filesystem;
	std::error_code ec;
	auto good = [&](fs::path const& steam_common) {
		return fs::is_directory(steam_common / L"Victoria 3" / L"game", ec);
	};
	// beside this game, in the same Steam library
	if(auto here = fs::current_path(ec).parent_path(); good(here))
		return here / L"Victoria 3" / L"game";
	wchar_t steam[1024] = { 0 };
	DWORD size = sizeof(steam) - sizeof(wchar_t);
	if(RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size) != ERROR_SUCCESS)
		return fs::path{};
	if(auto common = fs::path(steam) / L"steamapps" / L"common"; good(common))
		return common / L"Victoria 3" / L"game";
	std::ifstream libraries(fs::path(steam) / L"steamapps" / L"libraryfolders.vdf");
	std::string line;
	while(std::getline(libraries, line)) { //  "path"   "D:\\SteamLibrary"
		auto const key = line.find("\"path\"");
		if(key == std::string::npos)
			continue;
		auto const from = line.find('"', key + 6);
		auto const to = from == std::string::npos ? from : line.find('"', from + 1);
		if(to == std::string::npos)
			continue;
		std::string folder;
		for(auto i = from + 1; i < to; ++i) {
			if(line[i] == '\\' && i + 1 < to && line[i + 1] == '\\')
				++i;
			folder += line[i];
		}
		auto common = fs::path(simple_fs::utf8_to_native(folder)) / L"steamapps" / L"common";
		if(good(common))
			return common / L"Victoria 3" / L"game";
	}
	return fs::path{};
}
static std::wstring plain_track_name(std::wstring const& stem) { // "03 - Album - Buckingham Palace" -> "buckinghampalace"
	auto const dash = stem.rfind(L" - ");
	std::wstring result;
	for(auto ch : dash == std::wstring::npos ? stem : stem.substr(dash + 3)) {
		if(ch >= L'A' && ch <= L'Z')
			result += wchar_t(ch - L'A' + L'a');
		else if((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9'))
			result += ch;
	}
	return result;
}
static std::vector<std::filesystem::path> mp3_files(std::filesystem::path const& folder) {
	std::vector<std::filesystem::path> result;
	std::error_code ec;
	for(std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
		auto extension = it->path().extension().wstring();
		if(extension == L".mp3" || extension == L".MP3")
			result.push_back(it->path());
	}
	std::sort(result.begin(), result.end());
	return result;
}
// The remastered Victoria 2 music takes the place of the same tracks of this game, and Victoria 3's own are added.
static void add_victoria_3_music(sound_impl& sound) {
	auto const game = find_victoria_3();
	if(game.empty())
		return;
	for(auto const& file : mp3_files(game / L"dlc" / L"dlc001_preorder" / L"Victoria 2 Remastered Soundtrack" / L"Mp3")) {
		auto const name = plain_track_name(file.stem().wstring());
		if(name.empty())
			continue;
		bool replaced = false;
		for(auto& track : sound.music_list) {
			// "thecoronation_titletheme" is "Coronation", "theroyalmarch" is "Royal March"
			if(plain_track_name(std::filesystem::path(track.filename).stem().wstring()).find(name) != std::wstring::npos) {
				track.set_file(file.wstring());
				replaced = true;
			}
		}
		if(!replaced)
			sound.music_list.emplace_back(file.wstring());
	}
	// all of its own soundtrack, and that of every music pack that brings its tracks as files
	auto add_all = [&](std::filesystem::path const& folder) {
		std::vector<std::filesystem::path> found;
		std::error_code ec;
		for(std::filesystem::recursive_directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
			auto extension = it->path().extension().wstring();
			if(extension == L".mp3" || extension == L".MP3")
				found.push_back(it->path());
		}
		std::sort(found.begin(), found.end());
		for(auto const& file : found) {
			auto const name = plain_track_name(file.stem().wstring());
			bool const known = std::any_of(sound.music_list.begin(), sound.music_list.end(), [&](auto const& track) {
				return plain_track_name(std::filesystem::path(track.filename).stem().wstring()) == name;
			});
			if(!known)
				sound.music_list.emplace_back(file.wstring());
		}
	};
	add_all(game / L"soundtrack");
	add_all(game / L"dlc");
}

// called on startup and shutdown -- initialize should also load the list of available music files and load sound effects
void initialize_sound_system(sys::state& state) {
	state.sound_ptr = std::make_unique<sound_impl>();
	state.sound_ptr->window_handle = state.win_ptr->hwnd;

	auto root_dir = simple_fs::get_root(state.common_fs);
	auto const music_dir = simple_fs::open_directory(root_dir, NATIVE("music"));
	for(auto const& mp3_file : simple_fs::list_files(music_dir, NATIVE(".mp3"))) {
		auto file_name = simple_fs::get_full_name(mp3_file);
		state.sound_ptr->music_list.emplace_back(file_name);
		if(parsers::native_has_fixed_suffix_ci(file_name.c_str(), file_name.c_str() + file_name.length(), NATIVE("thecoronation_titletheme.mp3")))
			state.sound_ptr->first_music = int32_t(state.sound_ptr->music_list.size()) - 1;
	}
	for(auto const& music_subdir : simple_fs::list_subdirectories(music_dir)) {
		for(auto const& mp3_file : simple_fs::list_files(music_subdir, NATIVE(".mp3"))) {
			auto file_name = simple_fs::get_full_name(mp3_file);
			state.sound_ptr->music_list.emplace_back(file_name);
		}
	}

	add_victoria_3_music(*state.sound_ptr);

	struct {
		audio_instance* audio;
		native_string_view name;
	} vanilla_sound_table[] = {
		// UI click feedback is part of the base Victoria 2 sound set.
		{ &state.sound_ptr->click_sound, NATIVE("GI_ValidClick.wav") },
		{ &state.sound_ptr->click_left_sound, NATIVE("GI_ValidClick.wav") },
		{ &state.sound_ptr->click_right_sound, NATIVE("GI_ValidClick.wav") },
		{ &state.sound_ptr->technology_finished_sound, NATIVE("UI_TechnologyFinished.wav") },
		{ &state.sound_ptr->army_move_sound, NATIVE("GI_InfantryMove.wav") },
		{ &state.sound_ptr->army_select_sound, NATIVE("GI_InfantrySelected.wav") },
		{ &state.sound_ptr->navy_move_sound, NATIVE("UI_SailMove.wav") },
		{ &state.sound_ptr->navy_select_sound, NATIVE("UI_SailSelected.wav") },
		{ &state.sound_ptr->declaration_of_war_sound, NATIVE("DeclarationofWar.wav") },
		{ &state.sound_ptr->chat_message_sound, NATIVE("GI_ChatMessage.wav") },
		{ &state.sound_ptr->error_sound, NATIVE("GI_ErrorBlip.wav") },
		{ &state.sound_ptr->peace_sound, NATIVE("Misc_Peace.wav") },
		{ &state.sound_ptr->army_built_sound, NATIVE("UI_LandUnitFinished.wav") },
		{ &state.sound_ptr->navy_built_sound, NATIVE("UI_NavalUnitFinished.wav") },
		{ &state.sound_ptr->factory_built_sound, NATIVE("Misc_NewFactory.wav") },
		{ &state.sound_ptr->revolt_sound, NATIVE("Misc_revolt.wav") },
		{ &state.sound_ptr->fort_built_sound, NATIVE("Misc_Fortification.wav") },
		{ &state.sound_ptr->railroad_built_sound, NATIVE("Misc_Infrastructure.wav") },
		{ &state.sound_ptr->naval_base_built_sound, NATIVE("Misc_CoalingStation.wav") },
		{ &state.sound_ptr->minor_event_sound, NATIVE("GI_MinorBlip.wav") },
		{ &state.sound_ptr->major_event_sound, NATIVE("Misc_Attention.wav") },
		{ &state.sound_ptr->decline_sound, NATIVE("GI_FailureBlip.wav") },
		{ &state.sound_ptr->accept_sound, NATIVE("GI_SuccessBlip.wav") },
		{ &state.sound_ptr->diplomatic_request_sound, NATIVE("GI_MessageWindow.wav") },
		{ &state.sound_ptr->election_sound, NATIVE("Misc_ElectionHeld.wav") },
		{ &state.sound_ptr->land_battle_sounds[0], NATIVE("Combat_Cavalry_1.wav") },
		{ &state.sound_ptr->land_battle_sounds[1], NATIVE("Combat_Cavalry_2.wav") },
		{ &state.sound_ptr->land_battle_sounds[2], NATIVE("Combat_Cavalry_3.wav") },
		{ &state.sound_ptr->land_battle_sounds[3], NATIVE("Combat_Infantry_1.wav") },
		{ &state.sound_ptr->land_battle_sounds[4], NATIVE("Combat_Infantry_2.wav") },
		{ &state.sound_ptr->land_battle_sounds[5], NATIVE("Combat_Infantry_3.wav") },
		{ &state.sound_ptr->naval_battle_sounds[0], NATIVE("Combat_MajorShip_1.wav") },
		{ &state.sound_ptr->naval_battle_sounds[1], NATIVE("Combat_MajorShip_2.wav") },
		{ &state.sound_ptr->naval_battle_sounds[2], NATIVE("Combat_MajorShip_3.wav") },
		{ &state.sound_ptr->naval_battle_sounds[3], NATIVE("Combat_MinorShip_1.wav") },
		{ &state.sound_ptr->naval_battle_sounds[4], NATIVE("Combat_MinorShip_2.wav") },
		{ &state.sound_ptr->naval_battle_sounds[5], NATIVE("Combat_MinorShip_3.wav") },
	};
	auto const sound_directory = simple_fs::open_directory(root_dir, NATIVE("sound"));
	for(const auto& e : vanilla_sound_table) {
		auto file_peek = simple_fs::peek_file(sound_directory, e.name);
		e.audio->set_file(file_peek ? simple_fs::get_full_name(*file_peek) : native_string());
	}
	struct {
		audio_instance* audio;
		native_string_view name;
	} new_sound_table[] = {
		{ &state.sound_ptr->console_open_sound, NATIVE("NU_OpenConsole.wav") },
		{ &state.sound_ptr->console_close_sound, NATIVE("NU_CloseConsole.wav") },
		{ &state.sound_ptr->tab_budget_sound, NATIVE("NU_TabBudget.wav") },
		{ &state.sound_ptr->hover_sound, NATIVE("NU_Hover.wav") },
		{ &state.sound_ptr->checkbox_sound, NATIVE("NU_Checkbox.wav") },
		{ &state.sound_ptr->enact_sound, NATIVE("NU_Enact.wav") },
		{ &state.sound_ptr->subtab_sound, NATIVE("NU_Subtab.wav") },
		{ &state.sound_ptr->delete_sound, NATIVE("NU_Delete.wav") },
		{ &state.sound_ptr->autochoose_sound, NATIVE("NU_Autochoose.wav") },
		{ &state.sound_ptr->tab_politics_sound, NATIVE("NU_TabPolitics.wav") },
		{ &state.sound_ptr->tab_diplomacy_sound, NATIVE("NU_TabDiplomacy.wav") },
		{ &state.sound_ptr->tab_military_sound, NATIVE("NU_TabMilitary.wav") },
		{ &state.sound_ptr->tab_population_sound, NATIVE("NU_TabPopulation.wav") },
		{ &state.sound_ptr->tab_production_sound, NATIVE("NU_TabProduction.wav") },
		{ &state.sound_ptr->tab_technology_sound, NATIVE("NU_TabTechnology.wav") },
		{ &state.sound_ptr->tab_military_sound, NATIVE("NU_TabMilitary.wav") },
		{ &state.sound_ptr->event_sound, NATIVE("NU_Event.wav") },
		{ &state.sound_ptr->decision_sound, NATIVE("NU_Decision.wav") },
		{ &state.sound_ptr->pause_sound, NATIVE("NU_Pause.wav") },
		{ &state.sound_ptr->unpause_sound, NATIVE("NU_Unpause.wav") },
		{ &state.sound_ptr->province_select_sounds[0], NATIVE("NU_ProvSelect1.wav") },
		{ &state.sound_ptr->province_select_sounds[1], NATIVE("NU_ProvSelect2.wav") },
		{ &state.sound_ptr->province_select_sounds[2], NATIVE("NU_ProvSelect3.wav") },
		{ &state.sound_ptr->province_select_sounds[3], NATIVE("NU_ProvSelect4.wav") },
	};
	auto const assets_directory = simple_fs::open_directory(root_dir, NATIVE("\\assets"));
	for(const auto& e : new_sound_table) {
		auto file_peek = simple_fs::peek_file(assets_directory, e.name);
		e.audio->set_file(file_peek ? simple_fs::get_full_name(*file_peek) : native_string());
	}
}

// these functions are called to change the volume of the currently playing track or effect
void change_effect_volume(sys::state& state, float v) {
	state.sound_ptr->change_effect_volume(v);
}
void change_interface_volume(sys::state& state, float v) {
	state.sound_ptr->change_interface_volume(v);
}
void change_music_volume(sys::state& state, float v) {
	state.sound_ptr->change_music_volume(v);
}

// these start playing an effect or track at the specified volume
void play_effect(sys::state& state, audio_instance& s, float volume) {
	if(volume > 0.0f)
		state.sound_ptr->play_effect(s, volume);
}
void play_interface_sound(sys::state& state, audio_instance& s, float volume) {
	if(volume > 0.0f)
		state.sound_ptr->play_interface_sound(s, volume);
}

// controls autoplaying music (start music should start with the main theme)
void stop_music(sys::state& state) {
	if(state.sound_ptr->last_music != -1)
		state.sound_ptr->music_list[state.sound_ptr->last_music].stop();
	state.sound_ptr->last_music = -1;
}
void start_music(sys::state& state, float v) {
	if(v > 0.0f && state.sound_ptr->music_list.size() != 0) {
		if(state.sound_ptr->first_music != -1)
			state.sound_ptr->play_music(state.sound_ptr->first_music, v);
		else
			state.sound_ptr->play_music(int32_t(rand() % state.sound_ptr->music_list.size()), v);
	}
}

void pause_all(sys::state& state) {
	if(!state.sound_ptr.get())
		return;

	state.sound_ptr->global_pause = true;
	state.sound_ptr->pause_effect();
	state.sound_ptr->pause_interface_sound();
	state.sound_ptr->pause_music();
}
void resume_all(sys::state& state) {
	if(!state.sound_ptr.get())
		return;

	state.sound_ptr->global_pause = false;
	state.sound_ptr->resume_effect();
	state.sound_ptr->resume_interface_sound();
	state.sound_ptr->resume_music();
}

void update_music_track(sys::state& state) {
	if(state.sound_ptr->music_finished())
		state.sound_ptr->play_new_track(state);
}

// returns the default click sound -- expect this list of functions to expand as
//    we implement more of the fixed sound effects
audio_instance& get_click_sound(sys::state& state) {
	return state.sound_ptr->click_sound;
}
audio_instance& get_click_left_sound(sys::state& state) {
	return state.sound_ptr->click_left_sound;
}
audio_instance& get_click_right_sound(sys::state& state) {
	return state.sound_ptr->click_right_sound;
}
audio_instance& get_tab_budget_sound(sys::state& state) {
	return state.sound_ptr->tab_budget_sound;
}
audio_instance& get_hover_sound(sys::state& state) {
	return state.sound_ptr->hover_sound;
}
audio_instance& get_checkbox_sound(sys::state& state) {
	return state.sound_ptr->checkbox_sound;
}
audio_instance& get_enact_sound(sys::state& state) {
	return state.sound_ptr->enact_sound;
}
audio_instance& get_subtab_sound(sys::state& state) {
	return state.sound_ptr->subtab_sound;
}
audio_instance& get_delete_sound(sys::state& state) {
	return state.sound_ptr->delete_sound;
}
audio_instance& get_autochoose_sound(sys::state& state) {
	return state.sound_ptr->autochoose_sound;
}
audio_instance& get_tab_politics_sound(sys::state& state) {
	return state.sound_ptr->tab_politics_sound;
}
audio_instance& get_tab_diplomacy_sound(sys::state& state) {
	return state.sound_ptr->tab_diplomacy_sound;
}
audio_instance& get_tab_military_sound(sys::state& state) {
	return state.sound_ptr->tab_military_sound;
}
audio_instance& get_tab_population_sound(sys::state& state) {
	return state.sound_ptr->tab_population_sound;
}
audio_instance& get_tab_production_sound(sys::state& state) {
	return state.sound_ptr->tab_production_sound;
}
audio_instance& get_tab_technology_sound(sys::state& state) {
	return state.sound_ptr->tab_technology_sound;
}
audio_instance& get_army_select_sound(sys::state& state) {
	return state.sound_ptr->army_select_sound;
}
audio_instance& get_army_move_sound(sys::state& state) {
	return state.sound_ptr->army_move_sound;
}
audio_instance& get_navy_select_sound(sys::state& state) {
	return state.sound_ptr->navy_select_sound;
}
audio_instance& get_navy_move_sound(sys::state& state) {
	return state.sound_ptr->navy_move_sound;
}
audio_instance& get_error_sound(sys::state& state) {
	return state.sound_ptr->error_sound;
}
audio_instance& get_peace_sound(sys::state& state) {
	return state.sound_ptr->peace_sound;
}
audio_instance& get_army_built_sound(sys::state& state) {
	return state.sound_ptr->army_built_sound;
}
audio_instance& get_navy_built_sound(sys::state& state) {
	return state.sound_ptr->navy_built_sound;
}
audio_instance& get_declaration_of_war_sound(sys::state& state) {
	return state.sound_ptr->declaration_of_war_sound;
}
audio_instance& get_technology_finished_sound(sys::state& state) {
	return state.sound_ptr->technology_finished_sound;
}
audio_instance& get_factory_built_sound(sys::state& state) {
	return state.sound_ptr->factory_built_sound;
}
audio_instance& get_election_sound(sys::state& state) {
	return state.sound_ptr->election_sound;
}
audio_instance& get_revolt_sound(sys::state& state) {
	return state.sound_ptr->revolt_sound;
}
audio_instance& get_fort_built_sound(sys::state& state) {
	return state.sound_ptr->fort_built_sound;
}
audio_instance& get_railroad_built_sound(sys::state& state) {
	return state.sound_ptr->railroad_built_sound;
}
audio_instance& get_naval_base_built_sound(sys::state& state) {
	return state.sound_ptr->naval_base_built_sound;
}
audio_instance& get_minor_event_sound(sys::state& state) {
	return state.sound_ptr->minor_event_sound;
}
audio_instance& get_major_event_sound(sys::state& state) {
	return state.sound_ptr->major_event_sound;
}
audio_instance& get_decline_sound(sys::state& state) {
	return state.sound_ptr->decline_sound;
}
audio_instance& get_accept_sound(sys::state& state) {
	return state.sound_ptr->accept_sound;
}
audio_instance& get_diplomatic_request_sound(sys::state& state) {
	return state.sound_ptr->diplomatic_request_sound;
}
audio_instance& get_chat_message_sound(sys::state& state) {
	return state.sound_ptr->chat_message_sound;
}
audio_instance& get_console_open_sound(sys::state& state) {
	return state.sound_ptr->console_open_sound;
}
audio_instance& get_console_close_sound(sys::state& state) {
	return state.sound_ptr->console_close_sound;
}

audio_instance& get_event_sound(sys::state& state) {
	return state.sound_ptr->event_sound;
}
audio_instance& get_decision_sound(sys::state& state) {
	return state.sound_ptr->decision_sound;
}
audio_instance& get_pause_sound(sys::state& state) {
	return state.sound_ptr->pause_sound;
}
audio_instance& get_unpause_sound(sys::state& state) {
	return state.sound_ptr->unpause_sound;
}

audio_instance& get_random_land_battle_sound(sys::state& state) {
	return state.sound_ptr->land_battle_sounds[int32_t(std::rand() % 6)];
}
audio_instance& get_random_naval_battle_sound(sys::state& state) {
	return state.sound_ptr->naval_battle_sounds[int32_t(std::rand() % 6)];
}
audio_instance& get_random_province_select_sound(sys::state& state) {
	return state.sound_ptr->province_select_sounds[int32_t(std::rand() % 4)];
}

void play_new_track(sys::state& state) {
	state.sound_ptr->play_new_track(state);
}
void play_next_track(sys::state& state) {
	state.sound_ptr->play_next_track(state);
}
void play_previous_track(sys::state& state) {
	state.sound_ptr->play_previous_track(state);
}

bool is_music_shuffled(sys::state& state) {
	return state.sound_ptr && state.sound_ptr->shuffled;
}
void set_music_shuffled(sys::state& state, bool shuffled) {
	if(state.sound_ptr)
		state.sound_ptr->shuffled = shuffled;
}

int32_t track_count(sys::state& state) {
	return state.sound_ptr ? int32_t(state.sound_ptr->music_list.size()) : 0;
}
int32_t current_track(sys::state& state) {
	return state.sound_ptr ? state.sound_ptr->last_music : -1;
}
std::string track_title(sys::state& state, int32_t track) {
	if(track < 0 || track >= track_count(state))
		return std::string{};
	auto const stem = std::filesystem::path(state.sound_ptr->music_list[track].filename).stem().wstring();
	static std::pair<std::wstring_view, std::string_view> const known[] = {
		{ L"adayatthecourt", "A Day at the Court" }, { L"battlehymnoftherepublic", "Battle Hymn of the Republic" },
		{ L"buckinghampalace", "Buckingham Palace" }, { L"countryside", "Countryside" }, { L"deathofprincealbert", "Death of Prince Albert" },
		{ L"europeanno1850", "Europe Anno 1850" }, { L"forgodandqueen", "For God and Queen" }, { L"handelthis", "Handel This" },
		{ L"inventions", "Inventions" }, { L"johanswaltz", "Johan's Waltz" }, { L"jonnycomesmarchinghome", "When Johnny Comes Marching Home" },
		{ L"lamentforthequeen_bonustrack", "Lament for the Queen" }, { L"marchingthroughgeorgia", "Marching Through Georgia" },
		{ L"newworldanthem", "New World Anthem" }, { L"ohimagoodolrebel", "Oh, I'm a Good Ol' Rebel" }, { L"poverty", "Poverty" },
		{ L"queensscherzo", "Queen's Scherzo" }, { L"russia1917", "Russia 1917" }, { L"thecoronation_titletheme", "Coronation" },
		{ L"theroyalmarch", "Royal March" }, { L"wehaveindependence", "We Have Independence" }, { L"winter", "Winter" }
	};
	for(auto& k : known) {
		if(stem == k.first)
			return std::string(k.second);
	}
	auto const dash = stem.rfind(L" - ");
	return simple_fs::native_to_utf8(dash == std::wstring::npos ? stem : stem.substr(dash + 3));
}
int32_t track_length(sys::state& state, int32_t track) {
	if(track < 0 || track >= track_count(state))
		return 0;
	static std::unordered_map<std::wstring, int32_t> lengths;
	auto const& name = state.sound_ptr->music_list[track].filename;
	if(auto it = lengths.find(name); it != lengths.end())
		return it->second;
	int32_t seconds = 0;
	std::ifstream in(std::filesystem::path(name), std::ios::binary);
	unsigned char h[10] = { 0 };
	uint32_t start = 0;
	if(in.read(reinterpret_cast<char*>(h), 10) && h[0] == 'I' && h[1] == 'D' && h[2] == '3')
		start = 10u + ((uint32_t(h[6] & 127) << 21) | (uint32_t(h[7] & 127) << 14) | (uint32_t(h[8] & 127) << 7) | uint32_t(h[9] & 127));
	in.clear();
	in.seekg(0, std::ios::end);
	auto const total = uint64_t(in.tellg());
	std::vector<unsigned char> b(16384, 0);
	in.seekg(start);
	in.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
	static int32_t const rates[] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 }; // MPEG 1 layer 3
	static int32_t const frequencies[] = { 44100, 48000, 32000, 0 };
	for(size_t i = 0; i + 200 < b.size(); ++i) {
		if(b[i] != 0xFF || (b[i + 1] & 0xFE) != 0xFA)
			continue;
		auto const rate = rates[b[i + 2] >> 4];
		auto const frequency = frequencies[(b[i + 2] >> 2) & 3];
		if(!rate || !frequency)
			continue;
		seconds = int32_t((total - start) * 8 / (uint64_t(rate) * 1000));
		for(size_t x : { i + 36, i + 21 }) { // with a variable rate the first frame says how many there are
			if((std::memcmp(&b[x], "Xing", 4) == 0 || std::memcmp(&b[x], "Info", 4) == 0) && (b[x + 7] & 1)) {
				auto const frames = (uint32_t(b[x + 8]) << 24) | (uint32_t(b[x + 9]) << 16) | (uint32_t(b[x + 10]) << 8) | uint32_t(b[x + 11]);
				seconds = int32_t(uint64_t(frames) * 1152 / uint64_t(frequency));
			}
		}
		break;
	}
	lengths.emplace(name, seconds);
	return seconds;
}
int32_t track_position(sys::state& state) {
	auto const t = current_track(state);
	return t == -1 ? 0 : state.sound_ptr->music_list[t].position_in_seconds();
}
void play_track(sys::state& state, int32_t track) {
	if(track >= 0 && track < track_count(state))
		state.sound_ptr->play_music(track, state.user_settings.master_volume * state.user_settings.music_volume);
}
bool is_music_paused(sys::state& state) {
	return state.sound_ptr && state.sound_ptr->music_paused;
}
void set_music_paused(sys::state& state, bool paused) {
	if(!state.sound_ptr || state.sound_ptr->last_music == -1)
		return;
	if(paused)
		state.sound_ptr->pause_music();
	state.sound_ptr->music_paused = paused;
	if(!paused)
		state.sound_ptr->resume_music();
}

native_string get_current_track_name(sys::state& state) {
	if(state.sound_ptr->last_music == -1)
		return NATIVE("");
	auto fname = state.sound_ptr->music_list[state.sound_ptr->last_music].filename;
	auto f = simple_fs::peek_file(simple_fs::get_root(state.common_fs), fname);
	if(f) {
		return simple_fs::get_file_name(*f);
	}
	return fname;
}

} // namespace sound
