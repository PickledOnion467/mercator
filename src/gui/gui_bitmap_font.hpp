#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ui {
// EU4's bitmap fonts index glyphs by Windows-1252 byte; maps a UTF-16 unit to that byte, or 256 if none.
constexpr unsigned bitmap_font_code(wchar_t character) {
	const unsigned c = unsigned(character);
	if(c < 0x80 || (c >= 0xA0 && c <= 0xFF)) return c;
	switch(c) {
	case 0x20AC: return 0x80; case 0x201A: return 0x82; case 0x0192: return 0x83; case 0x201E: return 0x84;
	case 0x2026: return 0x85; case 0x2020: return 0x86; case 0x2021: return 0x87; case 0x02C6: return 0x88;
	case 0x2030: return 0x89; case 0x0160: return 0x8A; case 0x2039: return 0x8B; case 0x0152: return 0x8C;
	case 0x017D: return 0x8E; case 0x2018: return 0x91; case 0x2019: return 0x92; case 0x201C: return 0x93;
	case 0x201D: return 0x94; case 0x2022: return 0x95; case 0x2013: return 0x96; case 0x2014: return 0x97;
	case 0x02DC: return 0x98; case 0x2122: return 0x99; case 0x0161: return 0x9A; case 0x203A: return 0x9B;
	case 0x0153: return 0x9C; case 0x017E: return 0x9E; case 0x0178: return 0x9F;
	default: return 256;
	}
}

struct bitmap_glyph {
	int x = 0, y = 0, width = 0, height = 0, left = 0, top = 0, advance = 0;
};

// One BMFont page using byte-sized character IDs. Unsupported glyphs
// are left empty so the caller can fall back to its regular text shaper.
struct bitmap_font_metrics {
	int line_height = 0;
	std::array<bitmap_glyph, 256> glyphs{};
	std::vector<int8_t> kerning;
	// Inline icons (EU4's "£name" text icons) stand in the text as private-use characters U+E000 + i, each as wide as
	// inline_advances[i] font units, with no kerning on either side.
	static constexpr wchar_t inline_icon_base = 0xE000;
	mutable std::vector<int> inline_advances;

	bool load(std::istream& metrics, int atlas_width, int atlas_height) {
		line_height = 0;
		glyphs = {};
		int rows = 0, columns = 0;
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
				rows = field(" scaleH=");
				if(field(" pages=") != 1 || line_height < 1 || line_height > 128) return false;
			} else if(line.starts_with("char ")) {
				const auto id = unsigned(field(" id="));
				if(id >= glyphs.size() || field(" page=")) continue;
				bitmap_glyph data{field(" x="), field(" y="), field(" width="), field(" height="),
					field(" xoffset="), field(" yoffset="), field(" xadvance=")};
				if(data.x >= 0 && data.y >= 0 && data.x < columns && data.y < rows && data.width >= 0 && data.height >= 0 &&
						data.width <= columns - data.x && data.height <= rows - data.y && data.advance > 0 && data.advance < 128 &&
						data.left >= -128 && data.left <= 128 && data.top >= -128 && data.top <= 128) glyphs[id] = data;
			} else if(line.starts_with("kerning ")) {
				const auto first = unsigned(field(" first=")), second = unsigned(field(" second="));
				const auto amount = field(" amount=");
				if(first < 256 && second < 256 && amount >= -64 && amount <= 64)
					kerning[first * 256 + second] = int8_t(amount);
			}
		}
		return line_height && rows > 0 && columns > 0 && rows == atlas_height && columns == atlas_width;
	}

	// Width in font units, or -1 when a character has no glyph.
	int measure(std::wstring_view label) const {
		if(!line_height || kerning.empty()) return -1;
		int width = 0;
		unsigned previous = 0;
		for(const auto character : label) {
			if(character >= inline_icon_base && size_t(character - inline_icon_base) < inline_advances.size()) {
				width += inline_advances[size_t(character - inline_icon_base)];
				previous = 0;
				continue;
			}
			const auto id = bitmap_font_code(character);
			if(id >= glyphs.size() || !glyphs[id].advance) return -1;
			width += glyphs[id].advance + kerning[previous * 256 + id];
			previous = id;
		}
		return width;
	}
	// The label cut to `limit` font units with EU4's " ..." appended, or nullopt if a glyph is missing. eu4.exe
	// FUN_14159ec30 keeps the positions of the last four characters drawn (a deque) and, when a character overflows the
	// box, cuts the text at the oldest of them and appends the string at 0x141d267f0, a space and three periods: the
	// capture's heir line "Age: 21 Claim: Strong (100.00)" becomes "Age: 21 Claim: Stron ...". A cut still too wide with
	// the dots backs off further.
	std::optional<std::wstring> fit(std::wstring_view label, int limit) const {
		const int full = measure(label);
		if(full < 0) return std::nullopt;
		if(full <= limit) return std::wstring(label);
		const std::wstring_view dots = L" ...";
		size_t overflow = 0;
		while(overflow < label.size() && measure(label.substr(0, overflow + 1)) <= limit) ++overflow;
		size_t keep = overflow >= 4 ? overflow - 4 : 0;
		for(;; --keep) {
			const auto candidate = std::wstring(label.substr(0, keep)) + std::wstring(dots);
			if(const int width = measure(candidate); width >= 0 && width <= limit) return candidate;
			if(keep == 0) break;
		}
		return measure(dots) <= limit ? std::optional<std::wstring>(std::wstring(dots)) : std::optional<std::wstring>(std::wstring{});
	}
	// Word-wrapped lines no wider than `limit` font units; explicit line breaks are kept and words longer
	// than a line are broken. nullopt when a character has no glyph.
	std::optional<std::vector<std::wstring>> wrap(std::wstring_view text, int limit) const {
		if(measure(L" ") < 0) return std::nullopt;
		std::vector<std::wstring> lines;
		size_t start = 0;
		while(start <= text.size()) {
			size_t end = text.find(L'\n', start);
			if(end == text.npos) end = text.size();
			std::wstring_view paragraph = text.substr(start, end - start);
			if(!paragraph.empty() && paragraph.back() == L'\r') paragraph.remove_suffix(1);
			std::wstring line;
			size_t at = 0;
			bool any = false;
			// EU4 lays a word out with the space after it: the pair must fit within the limit, and a line that breaks
			// keeps that space, so centred text sits half a space left (05_country_tab_7: "Liberate " centred 2 px
			// left of "Liberate"). The last word has no space, so "Retake Gascony" at exactly maxWidth 90 stays on one
			// line while the religion view breaks a 482-wide line before "the".
			while(at < paragraph.size()) {
				const auto space = paragraph.find(L' ', at);
				auto word = std::wstring(paragraph.substr(at, space == paragraph.npos ? paragraph.npos : space - at));
				at = space == paragraph.npos ? paragraph.size() : space + 1;
				if(word.empty()) continue;
				if(measure(word) < 0) return std::nullopt;
				if(at < paragraph.size() && paragraph.find_first_not_of(L' ', at) != paragraph.npos) word += L' ';
				const auto joined = line + word;
				if(measure(joined) <= limit) { line = joined; any = true; continue; }
				if(!line.empty()) lines.push_back(std::move(line));
				line.clear();
				if(measure(word) <= limit) { line = std::move(word); any = true; continue; }
				std::wstring piece;
				for(const auto character : word) {
					if(!piece.empty() && measure(piece + character) > limit) { lines.push_back(std::move(piece)); piece.clear(); }
					piece += character;
				}
				line = std::move(piece);
				any = true;
			}
			if(any || lines.empty() || end < text.size()) lines.push_back(std::move(line));
			if(end >= text.size()) break;
			start = end + 1;
		}
		while(!lines.empty() && lines.back().empty()) lines.pop_back();
		return lines;
	}
};
} // namespace ui
