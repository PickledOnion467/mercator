#pragma once
#include <cstdint>
namespace ui {
enum class alignment : uint8_t { // 2 bits
	left = 0x00,
	right = 0x01,
	centered = 0x02,
	justified = 0x03
};

inline constexpr int32_t orientation_bit_offset = 5;
enum class orientation : uint8_t { // 3 bits
	upper_left = (0x00 << orientation_bit_offset),
	upper_right = (0x01 << orientation_bit_offset),
	lower_left = (0x02 << orientation_bit_offset),
	lower_right = (0x03 << orientation_bit_offset),
	upper_center = (0x04 << orientation_bit_offset),
	lower_center = (0x05 << orientation_bit_offset),
	center = (0x06 << orientation_bit_offset)
};

struct layout_origin { int x, y; };
constexpr layout_origin anchored_origin(orientation anchor, int width, int height, int x, int y) {
	switch(anchor) {
	case orientation::upper_right:
	case orientation::lower_right: x += width; break;
	case orientation::upper_center:
	case orientation::lower_center:
	case orientation::center: x += width / 2; break;
	default: break;
	}
	switch(anchor) {
	case orientation::lower_left:
	case orientation::lower_right:
	case orientation::lower_center: y += height; break;
	case orientation::center: y += height / 2; break;
	default: break;
	}
	return {x, y};
}
}
