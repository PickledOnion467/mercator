#pragma once

namespace extension {
namespace {
class preview_relief {
	std::vector<float> elevations;
	unsigned sections = 0, shore_level = 0;
	GLuint texture = 0, bathymetry = 0;

public:
	bool available() const { return texture != 0; }
	GLuint handle() const { return texture; }
	unsigned subdivisions() const { return sections; }
	GLuint depth_texture() const { return bathymetry; }
	unsigned coast_height() const { return shore_level; }
	void release() {
		glDeleteTextures(1, &texture);
		glDeleteTextures(1, &bathymetry);
	}

	bool load(std::string_view bmp, unsigned map_width, unsigned map_height, unsigned vertices,
			std::vector<uint16_t> const& provinces, unsigned first_water) {
		if(bmp.size() < 54 || !bmp.starts_with("BM") || pdx_binary::word(bmp, 14) < 40 ||
				pdx_binary::word(bmp, 26) != 0x80001 || pdx_binary::word(bmp, 30) != 0) return false;
		const auto offset = pdx_binary::word(bmp, 10);
		const auto width = pdx_binary::word(bmp, 18);
		const auto signed_height = std::bit_cast<int32_t>(pdx_binary::word(bmp, 22));
		if(!width || width > 32768 || !signed_height || signed_height < -32768 || signed_height > 32768) return false;
		const auto height = unsigned(std::abs(signed_height));
		if(width != map_width || height != map_height) return false;
		const auto stride = (width + 3) & ~3u;
		if(offset > bmp.size() || size_t(stride) * height > bmp.size() - offset) return false;
		const size_t palette_start = 14ull + pdx_binary::word(bmp, 14);
		if(palette_start > offset || offset - palette_start < 256 * 4) return false;
		std::array<unsigned char, 256> heights{};
		for(size_t i = 0; i < heights.size(); ++i) {
			const auto at = palette_start + i * 4;
			if(bmp[at] != bmp[at + 1] || bmp[at] != bmp[at + 2]) return false;
			heights[i] = static_cast<unsigned char>(bmp[at]);
		}
		const unsigned side = unsigned(std::sqrt(double(vertices)));
		if(side < 2 || side * side != vertices) return false;
		sections = side - 1;
		elevations.resize(size_t(side) * side);

		const auto pixel = [&](unsigned x, unsigned y) -> unsigned {
			const size_t row = size_t(signed_height < 0 ? y : height - 1 - y) * stride;
			return heights[static_cast<unsigned char>(bmp[offset + row + x])];
		};
		const auto sea = [&](unsigned id) { return first_water && id >= first_water; };
		std::array<unsigned, 256> shore{};
		for(unsigned y = 0; y < height; ++y) {
			const auto* row = provinces.data() + size_t(y) * width;
			for(unsigned x = 0; x < width; ++x) {
				const auto id = row[x];
				if(!id || sea(id)) continue;
				const auto prev = x > 0 ? x - 1 : width - 1, next = x + 1 < width ? x + 1 : 0;
				if(sea(row[prev]) || sea(row[next]) || (y && sea(row[x - std::ptrdiff_t(width)])) ||
						(y + 1 < height && sea(row[x + width])))
					++shore[pixel(x, y)];
			}
		}
		const auto samples = std::accumulate(shore.begin(), shore.end(), 0u);
		unsigned datum = 0, sum = 0;
		if(samples) {
			for(; datum < shore.size() - 1; ++datum) {
				sum += shore[datum];
				if(sum > samples / 2) break;
			}
		}
		shore_level = datum;
		const auto sample = [&](float u, float v) {
			const float x = u * width - .5f;
			const float y = std::clamp(v * height - .5f, 0.f, float(height - 1));
			const int lo = int(std::floor(x));
			const auto ax = unsigned((lo + int(width)) % int(width)), bx = (ax + 1) % width;
			const auto ay = unsigned(y), by = std::min(ay + 1, height - 1);
			const float fx = x - lo, fy = y - ay;
			return glm::mix(glm::mix(float(pixel(ax, ay)), float(pixel(bx, ay)), fx),
				glm::mix(float(pixel(ax, by)), float(pixel(bx, by)), fx), fy);
		};
		const float maximum_step = .54f * height / sections;
		for(unsigned x = 0; x < side; ++x) {
			for(unsigned y = 0; y < side; ++y) {
				const float raw = sample(float(x) / sections, float(y) / sections);
				auto& current = elevations[size_t(y) * side + x];
				current = .28f * std::max(0.f, raw - datum);
				if(y) current = std::min(current, elevations[size_t(y - 1) * side + x] + maximum_step);
			}
			for(unsigned y = sections; y-- > 0;) {
				auto& current = elevations[size_t(y) * side + x];
				current = std::min(current, elevations[size_t(y + 1) * side + x] + maximum_step);
			}
		}
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, GLsizei(side), GLsizei(side), 0, GL_RED, GL_FLOAT, elevations.data());
		ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		const unsigned depth_width = (width + 1) / 2, depth_height = (height + 1) / 2;
		std::vector<unsigned char> depth(size_t(depth_width) * depth_height);
		for(unsigned y = 0; y < depth_height; ++y) {
			const auto ty = y * 2, by = std::min(ty + 1, height - 1);
			for(unsigned x = 0; x < depth_width; ++x) {
				const auto lx = x * 2, rx = (lx + 1) % width;
				depth[size_t(y) * depth_width + x] = static_cast<unsigned char>(
					(pixel(lx, ty) + pixel(rx, ty) + pixel(lx, by) + pixel(rx, by) + 2) / 4);
			}
		}
		glGenTextures(1, &bathymetry);
		glBindTexture(GL_TEXTURE_2D, bathymetry);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, GLsizei(depth_width), GLsizei(depth_height), 0, GL_RED, GL_UNSIGNED_BYTE, depth.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		return true;
	}

	float at(float u, float v) const {
		const float gx = std::clamp(u, 0.f, 1.f) * sections, gy = std::clamp(v, 0.f, 1.f) * sections;
		const auto x = std::min(unsigned(gx), sections - 1), y = std::min(unsigned(gy), sections - 1);
		const auto side = sections + 1;
		const float fx = gx - x, fy = gy - y;
		const float* row = elevations.data() + size_t(y) * side + x;
		return fx + fy <= 1.f
			? row[0] + (row[1] - row[0]) * fx + (row[side] - row[0]) * fy
			: row[side + 1] + (row[side] - row[side + 1]) * (1.f - fx) + (row[1] - row[side + 1]) * (1.f - fy);
	}

	float unproject_y(float u, float projected, float elevation_scale) const {
		const float gx = std::clamp(u, 0.f, 1.f) * sections;
		const auto col = std::min(unsigned(gx), sections - 1);
		const auto side = sections + 1;
		const float fx = gx - col;
		const auto edge = [&](unsigned row) {
			const float* values = elevations.data() + size_t(row) * side + col;
			return float(row) / sections - elevation_scale * glm::mix(values[0], values[1], fx);
		};
		unsigned lo = 0, hi = sections;
		float min_y = edge(lo), max_y = edge(hi);
		if(projected < min_y || projected >= max_y) return -1.f;
		// The slope limit orders the projected grid rows. A row interval has two linear pieces.
		while(hi - lo > 1) {
			const auto mid = (lo + hi) / 2;
			const auto y = edge(mid);
			if(y <= projected) { lo = mid; min_y = y; }
			else { hi = mid; max_y = y; }
		}
		const float clipped = 1.f - fx;
		const float* row = elevations.data() + size_t(lo) * side + col;
		const auto diagonal = (lo + clipped) / sections - elevation_scale * glm::mix(row[1], row[side], clipped);
		if(diagonal <= min_y || diagonal >= max_y)
			return (lo + (projected - min_y) / (max_y - min_y)) / sections;
		const float fraction = projected < diagonal
			? clipped * (projected - min_y) / (diagonal - min_y)
			: clipped + fx * (projected - diagonal) / (max_y - diagonal);
		return (lo + fraction) / sections;
	}
};

constexpr char relief_glsl[] = R"GLSL(
uniform sampler2D height_grid;
uniform int height_sections;
uniform float relief_amount;
float relief_at(vec2 uv) {
	if(relief_amount <= 0.0) return 0.0;
	vec2 grid = clamp(uv, 0.0, 1.0) * float(height_sections);
	ivec2 base = min(ivec2(grid), ivec2(height_sections - 1));
	vec2 f = grid - vec2(base);
	float a = texelFetch(height_grid, base, 0).r;
	float b = texelFetch(height_grid, base + ivec2(1, 0), 0).r;
	float c = texelFetch(height_grid, base + ivec2(0, 1), 0).r;
	float d = texelFetch(height_grid, base + ivec2(1, 1), 0).r;
	return relief_amount * (f.x + f.y <= 1.0
		? a + (b - a) * f.x + (c - a) * f.y
		: d + (c - d) * (1.0 - f.x) + (b - d) * (1.0 - f.y));
}
)GLSL";

constexpr char preview_relief_vertex[] = R"GLSL(
layout(location=0) in vec2 vertex_position;
out vec2 tex_coord;
uniform vec2 offset;
uniform vec2 map_size;
uniform float aspect_ratio;
uniform float zoom;
void main() {
	tex_coord = vertex_position;
	vec2 p = vertex_position + vec2(-offset.x, offset.y);
	p.y += relief_at(vec2(vertex_position.x, 1.0 - vertex_position.y)) / map_size.y;
	gl_Position = vec4((2.0 * p.x - 1.0) * zoom * map_size.x / (aspect_ratio * map_size.y),
		(2.0 * p.y - 1.0) * zoom, 0.0, 1.0);
}
)GLSL";
}
}
