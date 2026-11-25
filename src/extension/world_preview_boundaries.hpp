#pragma once

namespace extension {
namespace {
class preview_boundaries {
	enum : unsigned { river_small, river_large, sea, province_line, nation_line, coast, lake, kinds };
	static constexpr unsigned tile_size = 128;
	struct point { uint16_t x, y; };
	struct segment { point a, b; std::array<uint16_t, 2> ids{}; };
	struct range { GLuint first, count; };
	struct tile {
		unsigned x, y;
		std::array<range, kinds> lines{};
	};
	struct draw_call { GLuint count, instances, first, base; };
	std::vector<tile> tiles;
	std::vector<draw_call> draw_calls;
	std::array<GLuint, kinds> vaos{}, vbos{};
	GLuint program = 0, indirect = 0;
	GLint transform_loc = -1, viewport_loc = -1, color_loc = -1, width_loc = -1;
	GLint active_loc = -1, highlight_loc = -1, highlight_radius_loc = -1;
	GLint height_grid_loc = -1, height_sections_loc = -1, relief_amount_loc = -1, map_size_loc = -1;
	GLint shade_river_loc = -1;

public:
	void release() {
		glDeleteProgram(program);
		glDeleteBuffers(1, &indirect);
		glDeleteBuffers(GLsizei(vbos.size()), vbos.data());
		glDeleteVertexArrays(GLsizei(vaos.size()), vaos.data());
	}

	void initialize(std::vector<uint16_t> const& raster, unsigned width, unsigned height,
			std::vector<unsigned> const& owners, std::vector<uint8_t> const& lakes,
			unsigned first_water, std::vector<unsigned char> const* rivers, preview_lighting const& lighting) {
		if(width >= UINT16_MAX / 2 || height >= UINT16_MAX / 2)
			throw std::runtime_error("Preview boundary coordinates exceed the supported raster size");
		using batches = std::array<std::vector<segment>, kinds>;
		batches lines;
		const auto water = [&](unsigned id) { return id && first_water && id >= first_water; };
		const auto kind = [&](unsigned a, unsigned b) {
			if(water(a) != water(b)) {
				const auto id = water(a) ? a : b;
				return id < lakes.size() && lakes[id] ? lake : coast;
			}
			if(water(a)) return sea;
			return owners[a] && owners[b] && owners[a] != owners[b] ? nation_line : province_line;
		};
		for(unsigned ty = 0; ty + 1 < height; ty += tile_size) {
			for(unsigned tx = 0; tx < width; tx += tile_size) {
				tile batch{tx, ty};
				for(unsigned i = 0; i < kinds; ++i) batch.lines[i].first = GLuint(lines[i].size());
				const unsigned end_x = std::min(tx + tile_size, width), end_y = std::min(ty + tile_size, height - 1);
				for(unsigned y = ty; y < end_y; ++y) {
					const auto* top = raster.data() + size_t(y) * width;
					const auto* bottom = top + width;
					for(unsigned x = tx; x < end_x; ++x) {
						const unsigned next = x + 1 == width ? 0 : x + 1;
						if(rivers && (*rivers)[size_t(y) * width + x] <= 11) {
							const auto code = (*rivers)[size_t(y) * width + x];
							const int rx = 2 * int(x) + 1, ry = 2 * int(y) + 1;
							const point center{uint16_t(rx), uint16_t(ry)};
							struct link { point at; unsigned type; };
							std::array<link, 8> links{};
							unsigned neighbors = 0;
							const auto sample = [&](int dx, int dy) -> unsigned {
								const int v = int(y) + dy;
								if(v < 0 || v >= int(height) - 1) return 255;
								const auto u = (int(x) + dx + int(width)) % int(width);
								return (*rivers)[size_t(v) * width + u];
							};
							for(int dy = -1; dy <= 1; ++dy) for(int dx = -1; dx <= 1; ++dx) {
								if(!dx && !dy) continue;
								const auto other = sample(dx, dy);
								if(other > 11 || (dx && dy && (sample(dx, 0) <= 11 || sample(0, dy) <= 11))) continue;
								links[neighbors++] = {{uint16_t(rx + dx), uint16_t(ry + dy)},
									std::max(unsigned(code), other) >= 6 ? river_large : river_small};
							}
							// Join edge midpoints through ordinary channels. Sources and confluences meet at the cell center.
							if(neighbors == 2 && code > 2 && links[0].type == links[1].type) {
								lines[links[0].type].push_back({links[0].at, links[1].at});
							} else {
								for(unsigned n = 0; n < neighbors; ++n)
									lines[links[n].type].push_back({center, links[n].at});
							}
						}
						const std::array ids{top[x], top[next], bottom[next], bottom[x]};
						if(ids[0] == ids[1] && ids[0] == ids[2] && ids[0] == ids[3]) continue;
						const auto hx = uint16_t(x * 2 + 2), hy = uint16_t(y * 2 + 2);
						const point center{hx, hy};
						const std::array<point, 4> midpoint{{
							{hx, uint16_t(hy - 1)}, {uint16_t(hx + 1), hy}, {hx, uint16_t(hy + 1)}, {uint16_t(hx - 1), hy}}};
						std::array<unsigned, 4> changed{};
						unsigned count = 0;
						for(unsigned edge = 0; edge < 4; ++edge)
							if(ids[edge] != ids[(edge + 1) % 4]) changed[count++] = edge;
						const auto emit = [&](unsigned edge, point end) {
							const auto a = ids[edge], b = ids[(edge + 1) % 4];
							lines[kind(a, b)].push_back({midpoint[edge], end, {a, b}});
						};
						if(count == 2) {
							emit(changed[0], midpoint[changed[1]]);
						} else if(count == 4 && ids[0] == ids[2] && ids[1] == ids[3]) {
							// Keep diagonally touching land islands separate. Equal classes use the lower province ID.
							const bool cut_first = water(ids[0]) != water(ids[1]) ? !water(ids[0]) : ids[0] < ids[1];
							emit(cut_first ? 3u : 0u, midpoint[cut_first ? 0u : 1u]);
							emit(cut_first ? 1u : 2u, midpoint[cut_first ? 2u : 3u]);
						} else {
							for(unsigned i = 0; i < count; ++i) emit(changed[i], center);
						}
					}
				}
				for(unsigned i = 0; i < kinds; ++i) batch.lines[i].count = GLuint(lines[i].size()) - batch.lines[i].first;
				tiles.push_back(batch);
			}
		}
		draw_calls.reserve(tiles.size());
		constexpr char vertex[] = R"GLSL(
layout(location=0) in uvec4 segment;
layout(location=1) in uvec2 province_pair;
uniform vec2 map_center;
uniform vec2 viewport;
uniform vec2 map_size;
uniform float half_width;
uniform vec4 stroke;
uniform ivec2 active_outline;
uniform vec4 highlight[2];
uniform vec2 highlight_radius;
uniform usampler2D border_owners;
out vec2 line_pos;
flat out float line_length;
flat out float line_width;
flat out vec4 line_ink;
flat out vec2 line_map_uv;

uint owner(uint id) {
	return texelFetch(border_owners, ivec2(id & 255u, id >> 8u), 0).r;
}

void main() {
	line_width = half_width;
	line_ink = stroke;
	if(active_outline.x > 0 && any(equal(province_pair, uvec2(active_outline.x)))) {
		line_width = highlight_radius.x;
		line_ink = highlight[0];
	} else if(active_outline.y > 0 && (owner(province_pair.x) == uint(active_outline.y)) !=
			(owner(province_pair.y) == uint(active_outline.y))) {
		line_width = highlight_radius.y;
		line_ink = highlight[1];
	}
	vec2 map_a = vec2(segment.xy) * .5;
	vec2 map_b = vec2(segment.zw) * .5;
	line_map_uv = (map_a + map_b) * .5 / map_size;
	vec4 clip_a = project_map_point(map_a - map_center, relief_at(map_a / map_size));
	vec4 clip_b = project_map_point(map_b - map_center, relief_at(map_b / map_size));
	if(clip_a.w <= .001 || clip_b.w <= .001) {
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
		return;
	}
	vec3 pa = clip_a.xyz / clip_a.w;
	vec3 pb = clip_b.xyz / clip_b.w;
	vec2 a = (vec2(.5) + pa.xy * vec2(.5, -.5)) * viewport;
	vec2 b = (vec2(.5) + pb.xy * vec2(.5, -.5)) * viewport;
	vec2 delta = b - a;
	float len = length(delta);
	vec2 direction = len > .00001 ? delta / len : vec2(1.0, 0.0);
	vec2 normal = vec2(-direction.y, direction.x);
	float margin = line_width + 1.0;
	float along = gl_VertexID % 2 == 0 ? -margin : len + margin;
	float across = gl_VertexID / 2 == 0 ? -margin : margin;
	vec2 p = a + along * direction + across * normal;
	float depth = mix(pa.z, pb.z, float(gl_VertexID % 2)) - .0004;
	gl_Position = vec4(2.0 * p.x / viewport.x - 1.0, 1.0 - 2.0 * p.y / viewport.y, depth, 1.0);
	line_pos = vec2(along, across);
	line_length = len;
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
in vec2 line_pos;
flat in float line_length;
flat in float line_width;
flat in vec4 line_ink;
flat in vec2 line_map_uv;
uniform bool shade_river;
uniform sampler2D river_ground_normal;
out vec4 frag_color;
void main() {
	float distance_to_line = length(vec2(line_pos.x - clamp(line_pos.x, 0.0, line_length), line_pos.y));
	float coverage = 1.0 - smoothstep(max(0.0, line_width - 0.55), line_width + 0.55, distance_to_line);
	vec3 color = line_ink.rgb;
	if(shade_river) {
		vec3 bed = geographic_normal(textureLod(river_ground_normal, line_map_uv, 0.0).rgb);
		color *= scene_diffuse(bed, object_light);
	}
	frag_color = vec4(color, line_ink.a * coverage);
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + vertex,
			std::string(preview_lighting_glsl) + fragment);
		lighting.bind(program);
		shade_river_loc = glGetUniformLocation(program, "shade_river");
		glUniform1i(glGetUniformLocation(program, "river_ground_normal"), preview_world_normal_unit);
		height_grid_loc = glGetUniformLocation(program, "height_grid");
		height_sections_loc = glGetUniformLocation(program, "height_sections");
		relief_amount_loc = glGetUniformLocation(program, "relief_amount");
		map_size_loc = glGetUniformLocation(program, "map_size");
		transform_loc = glGetUniformLocation(program, "map_center");
		viewport_loc = glGetUniformLocation(program, "viewport");
		width_loc = glGetUniformLocation(program, "half_width");
		color_loc = glGetUniformLocation(program, "stroke");
		active_loc = glGetUniformLocation(program, "active_outline");
		highlight_loc = glGetUniformLocation(program, "highlight[0]");
		highlight_radius_loc = glGetUniformLocation(program, "highlight_radius");
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "border_owners"), preview_border_texture_unit);
		glGenVertexArrays(GLsizei(vaos.size()), vaos.data());
		glGenBuffers(GLsizei(vbos.size()), vbos.data());
		glGenBuffers(1, &indirect);
		for(unsigned i = 0; i < kinds; ++i) {
			glBindVertexArray(vaos[i]);
			glBindBuffer(GL_ARRAY_BUFFER, vbos[i]);
			glBufferData(GL_ARRAY_BUFFER, lines[i].size() * sizeof(segment), lines[i].data(), GL_STATIC_DRAW);
			glVertexAttribIPointer(0, 4, GL_UNSIGNED_SHORT, sizeof(segment), nullptr);
			glEnableVertexAttribArray(0);
			glVertexAttribDivisor(0, 1);
			glVertexAttribIPointer(1, 2, GL_UNSIGNED_SHORT, sizeof(segment), reinterpret_cast<void const*>(offsetof(segment, ids)));
			glEnableVertexAttribArray(1);
			glVertexAttribDivisor(1, 1);
		}
	}

	unsigned draw(preview_camera const& pose, std::array<glm::vec2, 2> const& limits, glm::vec2 pos, float zoom,
			float terrain, float displacement, unsigned sections, bool borders, bool river_lines, bool river_lighting,
			preview_border_style const& style,
			float vector_strength, uint16_t selected, unsigned country) {
		if(!program) return 0;
		unsigned submissions = 0;
		const float thickness = std::clamp(0.84f + 0.16f * std::log2(std::max(zoom, 1.f)), .84f, 1.65f);
		const std::array river_radii{(.32f + .021f * zoom) * thickness, (.46f + .026f * zoom) * thickness};
		const float river_alpha = std::clamp((zoom - 1.25f) / 5.f, 0.f, 1.f) * (.45f + .22f * terrain);
		const std::array river_ink{glm::vec4(.10f, .20f, .21f, river_alpha), glm::vec4(.11f, .25f, .27f, river_alpha)};
		std::array highlight{style.ink[selected_province_border], style.ink[selected_country_border]};
		for(auto& ink : highlight) ink.a *= vector_strength;
		glUseProgram(program);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glUniform2fv(viewport_loc, 1, &pose.viewport.x);
		glUniform2fv(map_size_loc, 1, &pose.size.x);
		glUniformMatrix4fv(glGetUniformLocation(program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
		if(pose.perspective) glDepthMask(GL_FALSE);
		glUniform1i(height_grid_loc, 5);
		glUniform1i(height_sections_loc, GLint(sections));
		glUniform1f(relief_amount_loc, displacement);
		glUniform2i(active_loc, selected, GLint(country));
		glUniform4fv(highlight_loc, GLsizei(highlight.size()), &highlight.front().x);
		glUniform2f(highlight_radius_loc, style.radius[selected_province_border], style.radius[selected_country_border]);
		glBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirect);
		// The flat map is isotropic in source texels, so the same scale applies on both axes.
		for(unsigned i = 0; i < kinds; ++i) {
			const bool river = i < sea;
			if(river ? !river_lines : !borders || vector_strength < .01f) continue;
			auto ink = river ? river_ink[i] : style.ink[i - sea];
			if(!river) ink.a *= vector_strength;
			if(ink.a < .01f && (river || (!selected && !country))) continue;
			glUniform1i(shade_river_loc, river && river_lighting);
			glUniform1f(width_loc, river ? river_radii[i] : style.radius[i - sea]);
			glUniform4fv(color_loc, 1, &ink.x);
			glBindVertexArray(vaos[i]);
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				const auto lower = center + limits[0] - glm::vec2(1.f);
				const auto upper = center + limits[1] + glm::vec2(1.f);
				draw_calls.clear();
				for(auto const& batch : tiles) {
					const auto section = batch.lines[i];
					if(section.count && batch.x + tile_size + 1.f >= lower.x && batch.x <= upper.x &&
							batch.y + tile_size + 1.f >= lower.y && batch.y <= upper.y)
						draw_calls.push_back({4, section.count, 0, section.first});
				}
				if(draw_calls.empty()) continue;
				glUniform2fv(transform_loc, 1, &center.x);
				glBufferData(GL_DRAW_INDIRECT_BUFFER, draw_calls.size() * sizeof(draw_call), draw_calls.data(), GL_STREAM_DRAW);
				glMultiDrawArraysIndirect(GL_TRIANGLE_STRIP, nullptr, GLsizei(draw_calls.size()), 0);
				++submissions;
			}
		}
		glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
		if(pose.perspective) glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
		return submissions;
	}
};
}
}
