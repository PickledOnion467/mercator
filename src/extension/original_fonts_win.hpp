#pragma once
#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string>
#include <system_error>

namespace extension {
// Project Alice's original typefaces (assets/fonts, assigned in assets/fonts/font.txt): regular text, and
// headers and map labels. Mercator's own text is drawn with the installed EU4 bitmap fonts; these faces
// serve only where those fonts have no glyph or a native Windows control needs a GDI font.
inline constexpr wchar_t original_body_face[] = L"Libre Caslon Text";
inline constexpr wchar_t original_heading_face[] = L"Source Serif 4 Subhead";

// Registers assets/fonts/*.ttf for this process only (nothing is installed system-wide). Looks beside the
// executable and under `root`; returns whether any font was registered.
inline bool register_original_fonts(std::filesystem::path const& root = {}) {
	static bool registered = false;
	if(registered) return true;
	std::filesystem::path folders[2];
	wchar_t executable[MAX_PATH]{};
	if(GetModuleFileNameW(nullptr, executable, MAX_PATH)) folders[0] = std::filesystem::path(executable).parent_path() / L"assets" / L"fonts";
	if(!root.empty()) folders[1] = root / L"assets" / L"fonts";
	for(auto const& folder : folders) {
		std::error_code error;
		if(folder.empty() || !std::filesystem::is_directory(folder, error)) continue;
		for(auto const& entry : std::filesystem::directory_iterator(folder, error)) {
			auto extension = entry.path().extension().wstring();
			std::ranges::transform(extension, extension.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
			if(extension == L".ttf" && AddFontResourceExW(entry.path().c_str(), FR_PRIVATE, nullptr) > 0) registered = true;
		}
		if(registered) break;
	}
	return registered;
}
} // namespace extension
