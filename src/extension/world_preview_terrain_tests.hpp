#pragma once

namespace extension {
namespace {
void verify_preview_terrain_materials() {
	constexpr char vertex[] = R"GLSL(
void main() {
	vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
	constexpr char fragment[] = R"GLSL(
out vec4 color;
int read_id(ivec2 p, ivec2 size) {
	if(all(equal(p, ivec2(5, 5)))) return 3;
	p.x = (p.x + size.x) % size.x;
	return p.x >= (p.y < 2 ? 2 : 3) ? 2 : 1;
}
void main() {
	vec2 last = vec2(1.0);
	vec3 plain = vec3(0.5);
	vec3 tint = vec3(0.3, 0.6, 0.8);
	vec3 data;
	switch(int(gl_FragCoord.x)) {
		case 0: data = terrain_tile(0u, last, 0, vec2(32.0), plain, false).diffuse.rgb; break;
		case 1: data = terrain_tile(4u, vec2(0.0), 0, vec2(32.0), plain, false).diffuse.rgb; break;
		case 2: data = filter_terrain(ivec2(0), ivec2(2), vec2(0.5, 0.0), last, 0, vec2(32), plain, false).diffuse.rgb; break;
		case 3: data = reorient_terrain_normal(geographic_normal(vec3(0.5, 0.5, 1.0)),
			geographic_normal(vec3(0.75, 0.25, 1.0))); break;
		case 4: data = terrain_tile(35u, last, 0, vec2(32.0), plain, false).diffuse.rgb; break;
		case 5: data = terrain_tile(0u, last, 1, vec2(16.0), plain, false).diffuse.rgb; break;
		case 6: data = terrain_tile(16u, last, 0, vec2(32.0), plain, false).diffuse.rgb; break;
		case 7: data = terrain_tile(7u, last, 0, vec2(32.0), tint, false).diffuse.rgb; break;
		case 8: data = vec3(float(terrain_id(ivec2(-1, 0), ivec2(2))), 0.0, 0.0); break;
		case 9:
			data = shade_political(vec3(.8, .2, .4), terrain_tile(4u, last, 0, vec2(32), tint, false).luminance, vec3(.75));
			break;
		case 10:
			data = vec3(filter_terrain(ivec2(0), ivec2(2), vec2(0.5, 0.0), last, 0, vec2(32), plain, false).luminance);
			break;
		case 11: {
			vec2 axis;
			int corner_ids[4] = int[4](1, 2, 1, 1);
			float curved = contour_distance(ivec2(1), ivec2(8), vec2(.6, .1), 0, 1, corner_ids, 1.0, axis);
			float straight = contour_distance(ivec2(1), ivec2(8), vec2(.6, .1), 0, 1, corner_ids, 0.0, axis);
			data = vec3(curved, straight, 0.0);
			break;
		}
		case 12: {
			vec2 axis;
			int upper[4] = int[4](1, 2, 2, 1);
			int lower[4] = int[4](1, 2, 1, 1);
			float a = contour_distance(ivec2(1, 0), ivec2(8), vec2(.51, 1.0), 0, 2, upper, 1.0, axis);
			float b = contour_distance(ivec2(1, 1), ivec2(8), vec2(.51, 0.0), 0, 1, lower, 1.0, axis);
			float crossing = contour_distance(ivec2(1), ivec2(8), vec2(.5, 0.0), 0, 1, lower, 1.0, axis);
			data = vec3(a, b, crossing);
			break;
		}
		case 14:
			data = junction_coverage(vec2(.5), .1).rgb;
			break;
		case 15:
			data = junction_coverage(vec2(.5, .1), .1).rgb;
			break;
		case 16: {
			vec2 other = vec2(1.0, .5);
			vec2 arm = preceding_midpoint(ivec2(4, 3), ivec2(8), 2, 2, 1, other);
			data = vec3(normalize(other - arm), 0.0);
			break;
		}
		case 17:
			data = vec3(combined_shore_opacity(.6, 0.0), combined_shore_opacity(.6, .5), combined_shore_opacity(.6, 1.0));
			break;
		default:
			data = ground_material(vec2(.25), vec2(.5, 0.0), vec2(0.0, .5), ivec2(2), plain, false).diffuse.rgb;
			break;
	}
	color = vec4(data, 1.0);
}
)GLSL";
	const auto program = ogl::create_program(vertex, std::string("#define MERCATOR_TERRAIN_SOURCE_LOD\n") +
		preview_lighting_glsl + preview_terrain_glsl +
		preview_contour_raster_glsl + preview_contours_glsl + fragment);
	std::array<GLuint, 3> textures{};
	glGenTextures(GLsizei(textures.size()), textures.data());
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, textures[0]);
	constexpr std::array<uint8_t, 4> ids{0, 1, 4, 1};
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, 2, 2, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, ids.data());
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, textures[1]);
	glTexStorage2D(GL_TEXTURE_2D, 2, GL_RGBA8, 32, 32);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
	for(int mip = 0; mip < 2; ++mip) {
		const int width = 32 >> mip, span = width / 4;
		std::vector<std::array<uint8_t, 4>> texels(size_t(width * width));
		for(int y = 0; y < width; ++y) for(int x = 0; x < width; ++x) {
			const int tile = y / span * 4 + x / span;
			auto& pixel = texels[size_t(y * width + x)];
			pixel = {0, 255, 255, 255};
			if(tile == 0) pixel = {255, uint8_t(mip ? 255 : 0), 0, 0};
			if(tile == 1) pixel = {0, 0, 255, 255};
			if(tile == 4) pixel = {0, 255, 0, 255};
			if(tile == 6) pixel = {255, 0, 255, 255};
		}
		glTexSubImage2D(GL_TEXTURE_2D, mip, 0, 0, width, width, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
	}

	constexpr float political_green_luminance = .715160f + .072169f * .30f;
	constexpr float political_blended_luminance = (.212671f + .072169f * 11.f) / 12.f;
	constexpr std::array<glm::vec3, 18> expected{{
		{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {1.f / 12.f, 0.f, 11.f / 12.f},
		{.408248f, .816497f, -.408248f}, {0.f, 1.f, 1.f}, {1.f, 1.f, 0.f},
		{1.f, 0.f, 1.f}, {.3f, .6f, .8f}, {1.f, 0.f, 0.f},
		(glm::vec3(.8f, .2f, .4f) * .45f + glm::vec3(political_green_luminance * .40f)) * .75f,
		glm::vec3(political_blended_luminance),
		{-.04146f, 0.f, 0.f}, {-.00949f, -.00950f, 0.f}, {1.f, 1.f, 0.f},
		{.25f, .25f, .25f}, {.5f, .5f, 0.f}, {0.f, -1.f, 0.f}, {.6f, .51f, .6f}
	}};
	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D, textures[2]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, GLsizei(expected.size()), 1);

	GLuint framebuffer = 0, vao = 0;
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[2], 0);
	const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "terrain_index"), 0);
	glUniform1i(glGetUniformLocation(program, "province_raster"), 4);
	glUniform1i(glGetUniformLocation(program, "refine_border_junctions"), 1);
	glUniform1i(glGetUniformLocation(program, "diffuse_tiles"), 1);
	glUniform1i(glGetUniformLocation(program, "normal_tiles"), 2);
	glUniform1i(glGetUniformLocation(program, "terrain_tiles_enabled"), 1);
	glUniform1i(glGetUniformLocation(program, "terrain_max_mip"), 1);
	glUniform1ui(glGetUniformLocation(program, "snow_indices[0]"), 1u << 21);
	glUniform1ui(glGetUniformLocation(program, "water_indices[0]"), 1u << 7);
	glViewport(0, 0, GLsizei(expected.size()), 1);
	std::array<std::array<float, 3>, expected.size()> observed{};
	if(complete) {
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glReadPixels(0, 0, GLsizei(expected.size()), 1, GL_RGB, GL_FLOAT, observed.data());
	}

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glUseProgram(0);
	glDeleteFramebuffers(1, &framebuffer);
	glDeleteVertexArrays(1, &vao);
	glDeleteTextures(GLsizei(textures.size()), textures.data());
	glDeleteProgram(program);
	if(!complete || glGetError() != GL_NO_ERROR) throw std::runtime_error("Terrain material fixture failed to render");
	for(size_t i = 0; i < expected.size(); ++i) {
		const glm::vec3 value{observed[i][0], observed[i][1], observed[i][2]};
		if(glm::length(value - expected[i]) > .002f)
			throw std::runtime_error("Terrain material fixture mismatch at sample " + std::to_string(i));
	}
}
}
}
