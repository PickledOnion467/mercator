#pragma once
#include <array>
#include <filesystem>
#include <map>
#include <fstream>
#include <string>
#include <string_view>

namespace extension {

// Mercator's graphics settings, kept in its own settings file (mercator_settings.txt) with EU4's settings.txt keys and
// values (`shadows=yes`). EU4 installs with shadows on; its settings.gui has the Shadows checkbox commented out, so the
// option only lives in settings.txt there. Mercator shows it in its settings window.
struct preview_graphics_settings {
	bool shadows = false; // the owner's choice (2026-12-16): flag shadows off unless turned on in Settings
	bool overridden = false; // set by MERCATOR_MODEL_SHADOWS for one run (reference comparisons); never saved
	// The player's message settings (messagesettings.gui), by message type: log, popup, on map, pause, icon. Saved as
	// `message.<TYPE>=yes,no,no,no,no`; they replace messagetypes.txt's values for that type.
	std::map<std::string, std::array<bool, 5>> messages;
};

// Reads `key=value` lines (spaces around `=` allowed, `#` comments); unknown keys are ignored, a missing file keeps the
// defaults.
inline preview_graphics_settings preview_read_graphics_settings(std::istream& in) {
	preview_graphics_settings settings;
	std::string line;
	const auto trim = [](std::string_view s) {
		while(!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
		while(!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
		return s;
	};
	while(std::getline(in, line)) {
		std::string_view text(line);
		if(const auto hash = text.find('#'); hash != std::string_view::npos) text = text.substr(0, hash);
		const auto eq = text.find('=');
		if(eq == std::string_view::npos) continue;
		const auto key = trim(text.substr(0, eq)), value = trim(text.substr(eq + 1));
		if(key == "shadows") {
			if(value == "yes") settings.shadows = true;
			else if(value == "no") settings.shadows = false;
		} else if(key.starts_with("message.") && key.size() > 8) {
			std::array<bool, 5> flags{};
			size_t i = 0;
			bool valid = true;
			for(std::string_view rest = value; valid && i < 5; ++i) {
				const auto comma = rest.find(',');
				const auto item = trim(rest.substr(0, comma));
				if(item == "yes") flags[i] = true;
				else if(item != "no") valid = false;
				rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
			}
			if(valid) settings.messages[std::string(key.substr(8))] = flags;
		}
	}
	return settings;
}
inline preview_graphics_settings preview_read_graphics_settings(std::filesystem::path const& path) {
	std::ifstream in(path);
	return in ? preview_read_graphics_settings(in) : preview_graphics_settings{};
}
// MERCATOR_MODEL_SHADOWS=0 or 1 sets shadows for this run only, as the reference comparisons need when EU4 had them off.
inline void preview_apply_graphics_override(preview_graphics_settings& settings, char const* shadows) {
	if(!shadows) return;
	const std::string_view value(shadows);
	if(value == "0" || value == "1") {
		settings.shadows = value == "1";
		settings.overridden = true;
	}
}
inline bool preview_write_graphics_settings(std::filesystem::path const& path, preview_graphics_settings const& settings) {
	if(path.empty()) return false;
	std::ofstream out(path, std::ios::trunc);
	out << "shadows=" << (settings.shadows ? "yes" : "no") << "\n";
	for(auto const& [type, flags] : settings.messages) {
		out << "message." << type << '=';
		for(size_t i = 0; i < flags.size(); ++i) out << (i ? "," : "") << (flags[i] ? "yes" : "no");
		out << "\n";
	}
	return bool(out);
}

} // namespace extension
