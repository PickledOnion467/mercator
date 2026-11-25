#pragma once

namespace extension {
namespace {
uint8_t contour_crossing(std::span<const uint16_t> raster, int width, int height, int x, int y,
			int dx, int dy, uint16_t a, uint16_t b) {
	constexpr int midpoint = 128;
	if(a == b) return midpoint;
	const auto read = [&](int px, int py) {
		px = (px + width) % width;
		py = std::clamp(py, 0, height - 1);
		return raster[size_t(py) * width + px];
	};
	const auto pair_vote = [&](uint16_t id) { return int(id == a) - int(id == b); };
	int votes = 0;
	int neighbor_a = int(read(x - dx, y - dy) == a);
	int neighbor_b = int(read(x + 2 * dx, y + 2 * dy) == b);
	for(const int step : {-1, 1, -2, 2}) {
		const int px = x + step * dy, py = y + step * dx;
		const auto flank_a = read(px, py), flank_b = read(px + dx, py + dy);
		const int va = pair_vote(flank_a), vb = pair_vote(flank_b);
		if(std::abs(step) == 1) {
			// Meet multi-province junctions and disconnected diagonal cuts at their original midpoint.
			if(!va || !vb || (va < 0 && vb > 0)) return midpoint;
			neighbor_a += flank_a == a;
			neighbor_b += flank_b == b;
			votes += 2 * (va + vb);
		} else votes += va + vb;
	}
	// Leave extra area at one-texel islands and narrow tips, keeping each pixel center on its original side.
	const int cap = std::min(neighbor_a, neighbor_b) == 0 ? 16 : 36;
	return uint8_t(midpoint + std::clamp(4 * votes, -cap, cap));
}

GLuint upload_preview_province_raster(std::span<const uint16_t> raster, int width, int height) {
	GLuint texture = 0;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
	constexpr int rows = 96;
	std::vector<std::array<uint8_t, 4>> strip(size_t(width) * std::min(rows, height));
	for(int from = 0; from < height; from += rows) {
		const auto end = std::min(height, from + rows);
		for(int y = from; y < end; ++y) {
			auto const* row = raster.data() + size_t(y) * width;
			auto* dest = strip.data() + size_t(y - from) * width;
			const auto* next = y + 1 < height ? row + width : row;
			for(int x = 0; x < width; ++x) {
				const auto id = row[x];
				dest[x] = {uint8_t(id), uint8_t(id >> 8),
					contour_crossing(raster, width, height, x, y, 1, 0, id, row[x + 1 < width ? x + 1 : 0]),
					contour_crossing(raster, width, height, x, y, 0, 1, id, next[x])};
			}
		}
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, from, width, end - from, GL_RGBA, GL_UNSIGNED_BYTE, strip.data());
	}
	ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
	return texture;
}

constexpr char preview_contour_raster_glsl[] = R"GLSL(
uniform sampler2D province_raster;
uniform float contour_offset_strength;

float contour_crossing_offset(ivec2 p, ivec2 size, bool horizontal) {
	if(contour_offset_strength == 0.0) return 0.0;
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	vec2 encoded = texelFetch(province_raster, p, 0).ba;
	return ((horizontal ? encoded.x : encoded.y) * 255.0 - 128.0) * (.0078125 * contour_offset_strength);
}
)GLSL";
}
}
