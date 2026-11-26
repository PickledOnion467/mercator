#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <istream>
#include <string>
#include <string_view>
#include <vector>

namespace ui {
struct bitmap_glyph {
	int x = 0, y = 0, width = 0, height = 0, left = 0, top = 0, advance = 0;
};

// One BMFont page using byte-sized character IDs. Unsupported glyphs
// are left empty so the caller can fall back to its regular text shaper.
struct bitmap_font_metrics {
	int line_height = 0;
	std::array<bitmap_glyph, 256> glyphs{};
	std::vector<int8_t> kerning;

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

	int measure(std::wstring_view label) const {
		if(!line_height || kerning.empty()) return -1;
		int width = 0;
		unsigned previous = 0;
		for(const auto character : label) {
			const auto id = unsigned(character);
			if(id >= glyphs.size() || !glyphs[id].advance) return -1;
			width += glyphs[id].advance + kerning[previous * 256 + id];
			previous = id;
		}
		return width;
	}
};
} // namespace ui
