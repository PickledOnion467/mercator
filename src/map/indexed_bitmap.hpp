#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

// Decodes 8 bit BMP files (plain or RLE8) from memory, without the game state or the file system.
namespace map {

struct bmp_pixel_data {
	uint8_t blue;
	uint8_t green;
	uint8_t red;
	uint8_t _0x00;
};

// The picture is placed in a canvas, with 3/5 of any missing rows above it and the rest below. Pixels missing from a
// file that ends early keep the fill value. Nothing is returned when the header cannot be used.
inline std::optional<std::vector<uint8_t>> decode_indexed_bitmap(uint8_t const* file, size_t length, int32_t canvas_x,
		int32_t canvas_y, uint8_t fill, std::vector<bmp_pixel_data>* color_table) {
	auto const u16 = [&](size_t at) { uint16_t v = 0; std::memcpy(&v, file + at, sizeof(v)); return v; };
	auto const u32 = [&](size_t at) { uint32_t v = 0; std::memcpy(&v, file + at, sizeof(v)); return v; };
	constexpr size_t file_header = 14;

	if(canvas_x <= 0 || canvas_y <= 0 || length < file_header + 12)
		return std::nullopt;

	auto const header_size = u32(file_header);
	int32_t size_x = 0;
	int32_t size_y = 0;
	uint32_t compression = 0;
	uint32_t colors = 0;
	uint32_t bits = 0;
	if(header_size == 12) {
		size_x = u16(file_header + 4);
		size_y = u16(file_header + 6);
		bits = u16(file_header + 10);
	} else if(header_size == 40 || header_size == 108 || header_size == 124) {
		if(length < file_header + header_size)
			return std::nullopt;
		size_x = int32_t(u32(file_header + 4));
		size_y = int32_t(u32(file_header + 8));
		bits = u16(file_header + 14);
		compression = u32(file_header + 16);
		colors = u32(file_header + 32);
	} else {
		return std::nullopt;
	}
	if(size_x <= 0 || size_y <= 0 || bits != 8 || int64_t(size_x) * size_y > int64_t(1) << 30)
		return std::nullopt;
	if(colors == 0)
		colors = 256;

	if(color_table) {
		size_t const start = file_header + header_size;
		for(size_t i = 0; i < colors && start + (i + 1) * sizeof(bmp_pixel_data) <= length; ++i) {
			bmp_pixel_data c;
			std::memcpy(&c, file + start + i * sizeof(c), sizeof(c));
			color_table->push_back(c);
		}
	}

	size_t position = std::min(size_t(u32(10)), length);
	size_t const pixels = size_t(size_x) * size_t(size_y);
	std::vector<uint8_t> unpacked;
	uint8_t const* data = file + position;
	size_t available = length - position;

	if(compression == 1) {
		unpacked.assign(pixels, uint8_t(0xFF));
		size_t out = 0;
		while(position + 1 < length && out < pixels) {
			auto const first = file[position];
			auto const second = file[position + 1];
			if(first != 0) {
				auto const n = std::min(size_t(first), pixels - out);
				std::memset(unpacked.data() + out, second, n);
				out += n;
				position += 2;
			} else if(second == 0) { // end of line
				out = out == 0 ? size_t(size_x) : ((out - 1) / size_t(size_x) + 1) * size_t(size_x);
				position += 2;
			} else if(second == 1) { // end of bitmap
				break;
			} else if(second == 2) { // move
				if(position + 3 >= length)
					break;
				out += size_t(file[position + 3]) * size_t(size_x) + file[position + 2];
				position += 4;
			} else { // copy
				auto const n = std::min({ size_t(second), pixels - out, length - (position + 2) });
				std::memcpy(unpacked.data() + out, file + position + 2, n);
				out += second;
				position += 2 + size_t(second) + (second & 1);
			}
		}
		data = unpacked.data();
		available = pixels;
	}

	std::vector<uint8_t> output(size_t(canvas_x) * size_t(canvas_y), fill);
	int64_t const top = (int64_t(std::max(0, canvas_y - size_y)) * 3) / 5;
	// Rows run from bottom to top. As in the loader this replaces, rows have no padding and are as wide as the canvas.
	size_t read = 0;
	for(int64_t y = top + size_y - 1; y >= top; --y) {
		for(int64_t x = 0; x < size_x && read < available; ++x, ++read) {
			auto const at = size_t(y * size_x + x);
			if(at < output.size())
				output[at] = data[read];
		}
	}
	return output;
}

} // namespace map
