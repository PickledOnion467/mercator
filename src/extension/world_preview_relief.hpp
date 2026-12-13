#pragma once

namespace extension {
namespace {
// EU4's world height per heightmap code: pdxmap.shader's terrain vertex shader scales the heightmap by
// vBorderLookup_HeightScale.y x 255, and FUN_1412e6890 writes that .y as 0.2 (DAT_141dc1540). So sea level, WATER_HEIGHT
// 19, is code 95, and the snow heights (SNOW_START_HEIGHT 18 and the rest) compare against code x 0.2.
constexpr float preview_height_code_scale = .2f;

struct preview_height_bitmap {
	std::string_view bytes;
	unsigned width = 0, height = 0, stride = 0, offset = 0;
	bool top_down = false;
	std::array<uint8_t, 256> palette{};

	static std::optional<preview_height_bitmap> decode(std::string_view bmp, unsigned map_width, unsigned map_height) {
		if(bmp.size() < 54 || !bmp.starts_with("BM") || pdx_binary::word(bmp, 14) < 40 ||
				pdx_binary::word(bmp, 26) != 0x80001 || pdx_binary::word(bmp, 30) != 0) return std::nullopt;
		const auto offset = pdx_binary::word(bmp, 10);
		const auto width = pdx_binary::word(bmp, 18);
		const auto signed_height = std::bit_cast<int32_t>(pdx_binary::word(bmp, 22));
		if(!width || width > 32768 || !signed_height || signed_height < -32768 || signed_height > 32768) return std::nullopt;
		const auto height = unsigned(std::abs(signed_height));
		if(width != map_width || height != map_height) return std::nullopt;
		const auto stride = (width + 3) & ~3u;
		if(offset > bmp.size() || size_t(stride) * height > bmp.size() - offset) return std::nullopt;
		const size_t palette_start = 14ull + pdx_binary::word(bmp, 14);
		if(palette_start > offset || offset - palette_start < 256 * 4) return std::nullopt;
		preview_height_bitmap result{bmp, width, height, stride, offset, signed_height < 0, {}};
		for(size_t i = 0; i < result.palette.size(); ++i) {
			const auto at = palette_start + i * 4;
			if(bmp[at] != bmp[at + 1] || bmp[at] != bmp[at + 2]) return std::nullopt;
			result.palette[i] = static_cast<uint8_t>(bmp[at]);
		}
		return result;
	}

	unsigned at(unsigned x, unsigned y) const {
		const auto row = size_t(top_down ? y : height - 1 - y) * stride;
		return palette[static_cast<uint8_t>(bytes[offset + row + x])];
	}
};

class preview_relief {
	std::vector<float> elevations;
	float highest = 0.f;
	unsigned sections = 0, shore_level = 0;
	GLuint texture = 0, bathymetry = 0, sea_height = 0;

public:
	bool available() const { return texture != 0; }
	GLuint handle() const { return texture; }
	unsigned subdivisions() const { return sections; }
	float peak() const { return highest; }
	GLuint depth_texture() const { return bathymetry; }
	GLuint sea_height_texture() const { return sea_height; }
	unsigned coast_height() const { return shore_level; }
	// The raw heightmap (height codes, row-major like the province raster), kept for the sea coast outline.
	std::vector<uint8_t> heights;
	void release() {
		glDeleteTextures(1, &texture);
		glDeleteTextures(1, &bathymetry);
		glDeleteTextures(1, &sea_height);
	}

	bool load(std::string_view bmp, unsigned map_width, unsigned map_height, unsigned vertices,
			std::vector<uint16_t> const& provinces, unsigned first_water, bool keep_sea_height) {
		const auto bitmap = preview_height_bitmap::decode(bmp, map_width, map_height);
		if(!bitmap) return false;
		const auto width = bitmap->width, height = bitmap->height;
		const unsigned side = unsigned(std::sqrt(double(vertices)));
		if(side < 2 || side * side != vertices) return false;
		sections = side - 1;
		elevations.resize(size_t(side) * side);

		const auto pixel = [&](unsigned x, unsigned y) { return bitmap->at(x, y); };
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
				current = preview_height_code_scale * std::max(0.f, raw - datum);
				if(y) current = std::min(current, elevations[size_t(y - 1) * side + x] + maximum_step);
			}
			for(unsigned y = sections; y-- > 0;) {
				auto& current = elevations[size_t(y) * side + x];
				current = std::min(current, elevations[size_t(y + 1) * side + x] + maximum_step);
			}
		}
		highest = *std::max_element(elevations.begin(), elevations.end());
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, GLsizei(side), GLsizei(side), 0, GL_RED, GL_FLOAT, elevations.data());
		ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		if(keep_sea_height) {
			std::vector<uint8_t> full_height(size_t(width) * height);
			for(unsigned y = 0; y < height; ++y)
				for(unsigned x = 0; x < width; ++x)
					full_height[size_t(y) * width + x] = uint8_t(pixel(x, y));
			heights = full_height;
			glGenTextures(1, &sea_height);
			glBindTexture(GL_TEXTURE_2D, sea_height);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, GLsizei(width), GLsizei(height), 0, GL_RED, GL_UNSIGNED_BYTE, full_height.data());
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			ogl::set_gltex_parameters(sea_height, GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);
			glBindTexture(GL_TEXTURE_2D, sea_height);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		}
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

	glm::vec3 surface(float u, float v) const {
		if(!sections) return {};
		const float gx = std::clamp(u, 0.f, 1.f) * sections, gy = std::clamp(v, 0.f, 1.f) * sections;
		const auto x = std::min(unsigned(gx), sections - 1), y = std::min(unsigned(gy), sections - 1);
		const auto side = sections + 1;
		const float fx = gx - x, fy = gy - y;
		const float* row = elevations.data() + size_t(y) * side + x;
		if(fx + fy <= 1.f) {
			const float east = row[1] - row[0], south = row[side] - row[0];
			return {row[0] + east * fx + south * fy, east * sections, south * sections};
		}
		const float east = row[side + 1] - row[side], south = row[side + 1] - row[1];
		return {row[side + 1] - east * (1.f - fx) - south * (1.f - fy), east * sections, south * sections};
	}

	float at(float u, float v) const { return surface(u, v).x; }

	// Traverse the projection of the height slab on the same triangular grid used by the GPU.
	std::optional<glm::vec2> intersect(preview_camera::ray const& r, glm::vec2 map_size, float amount,
			double near_plane, double far_plane) const {
		const auto uv_at = [&](double t) {
			auto p = glm::dvec2(r.origin + t * r.direction) / glm::dvec2(map_size);
			p.x -= std::floor(p.x);
			return glm::vec2(p);
		};
		if(r.direction.z >= 0.) return std::nullopt;
		const double ground = -r.origin.z / r.direction.z;
		if(!sections || amount <= 0.f) {
			const auto p = uv_at(ground);
			if(ground < near_plane || ground > far_plane || p.y < 0.f || p.y >= 1.f) return std::nullopt;
			return p;
		}

		double begin = std::max(near_plane, (highest * amount - r.origin.z) / r.direction.z);
		double end = std::min(far_plane, ground);
		const auto factor = double(sections) / glm::dvec2(map_size);
		const auto origin = glm::dvec2(r.origin) * factor;
		const auto speed = glm::dvec2(r.direction) * factor;
		if(speed.y != 0.) {
			const double enter = -origin.y / speed.y, exit = (sections - origin.y) / speed.y;
			begin = std::max(begin, std::min(enter, exit));
			end = std::min(end, std::max(enter, exit));
		} else if(origin.y < 0. || origin.y >= sections) {
			return std::nullopt;
		}
		if(end < begin) return std::nullopt;

		const glm::ivec2 step{(speed.x > 0.) - (speed.x < 0.), (speed.y > 0.) - (speed.y < 0.)};
		const auto start = origin + speed * begin;
		glm::ivec2 cell{int(step.x < 0 ? std::ceil(start.x) - 1. : std::floor(start.x)),
			int(step.y < 0 ? std::ceil(start.y) - 1. : std::floor(start.y))};
		cell.y = std::clamp(cell.y, 0, int(sections) - 1);
		const auto boundary = [&](int dimension) {
			if(!step[dimension]) return std::numeric_limits<double>::infinity();
			const int next = cell[dimension] + (step[dimension] > 0 ? 1 : 0);
			return (next - origin[dimension]) / speed[dimension];
		};
		const auto side = sections + 1;
		while(begin <= end && cell.y >= 0 && cell.y < int(sections)) {
			const auto edge_x = boundary(0), edge_y = boundary(1);
			const auto through = std::max(begin, std::min({end, edge_x, edge_y}));
			const unsigned col = unsigned((cell.x % int(sections) + int(sections)) % int(sections));
			const auto* row = elevations.data() + size_t(cell.y) * side + col;
			const auto local = origin + speed * begin - glm::dvec2(cell);
			const double ray_height = r.origin.z + r.direction.z * begin;
			const auto hit = [&](double base, glm::dvec2 slope, bool lower) {
				const double denominator = r.direction.z - amount * glm::dot(slope, speed);
				if(std::abs(denominator) < 1e-11) return std::numeric_limits<double>::infinity();
				const double delta = (amount * (base + glm::dot(slope, local)) - ray_height) / denominator;
				if(delta < -1e-8 || begin + delta > through + 1e-8) return std::numeric_limits<double>::infinity();
				const auto at = local + delta * speed;
				const double split = at.x + at.y;
				return (lower ? split <= 1. + 1e-8 : split >= 1. - 1e-8) ? begin + delta :
					std::numeric_limits<double>::infinity();
			};
			const double a = row[0], b = row[1], c = row[side], d = row[side + 1];
			const double front = std::min(hit(a, {b - a, c - a}, true), hit(b + c - d, {d - c, d - b}, false));
			if(std::isfinite(front)) {
				const auto uv = uv_at(front);
				if(uv.y >= 0.f && uv.y < 1.f) return uv;
				return std::nullopt;
			}
			if(through >= end) break;
			if(edge_x <= edge_y) cell.x += step.x;
			if(edge_y <= edge_x) cell.y += step.y;
			begin = through;
		}
		return std::nullopt;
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
out vec3 view_direction;
// Distance in front of the camera (clip w), for EU4's refraction scale (gfx/FX/pdxwater.shader vRefractionScale).
out float view_depth;
#ifdef MERCATOR_WATER_STUDY
uniform float study_overhead_eye;
#endif
uniform vec2 map_center;
uniform vec2 map_size;
void main() {
	tex_coord = vertex_position;
	vec2 uv = vec2(vertex_position.x, 1.0 - vertex_position.y);
	vec2 displacement = uv * map_size - map_center;
	float elevation = relief_at(uv);
	gl_Position = project_map_point(displacement, elevation);
	view_depth = gl_Position.w;
	vec3 towards_eye = camera_eye - vec3(displacement, elevation);
	view_direction = camera_perspective ? towards_eye.xzy * vec3(1.0, 1.0, -1.0) : vec3(0.0, 1.0, 0.0);
#ifdef MERCATOR_WATER_STUDY
	if(!camera_perspective && study_overhead_eye > 0.0)
		view_direction = vec3(-displacement.x, study_overhead_eye - elevation, displacement.y);
#endif
}
)GLSL";
}
}
