#pragma once

namespace extension {
namespace {
void verify_preview_lighting() {
	const auto lighting = preview_lighting::from_assets(R"(
-- LIGHT_DIRECTION_Y = 1.0,
NOT_LIGHT_DIRECTION_X = -5,
LIGHT_DIRECTION_X = 0,
NDefines.NGraphics.LIGHT_DIRECTION_Y = -2 -- incoming direction
LIGHT_DIRECTION_Z = +0.0,
)", R"(
static const float3 MAP_LIGHT_DIFFUSE = float3(.5f, 1.f, .75f);
static const float MAP_LIGHT_INTENSITY = 1.4f;
static const float MAP_AMBIENT = nan;
static const float3 LIGHT_DIFFUSE = float3(.8f, .9f, 1.f);
static const float AMBIENT = .2f;
)");
	if(lighting.sun != glm::vec3(0.f, 1.f, 0.f) || lighting.map.ambient != 0.f ||
			lighting.map.diffuse != glm::vec3(.5f, 1.f, .75f) || lighting.map.intensity != 1.4f)
		throw std::runtime_error("Lighting settings failed to resolve finite numeric assignments");
	const auto fallback = preview_lighting::from_assets("LIGHT_DIRECTION_X = 0,\nLIGHT_DIRECTION_Y = 0,\nLIGHT_DIRECTION_Z = 0,", "");
	if(fallback.sun != preview_lighting{}.sun)
		throw std::runtime_error("Zero-length light direction did not use the default");

	constexpr char vertex[] = R"GLSL(
void main() {
	vec2 point = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(point * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
	constexpr char fragment[] = R"GLSL(
out vec4 color;
void main() {
	const vec3 up = vec3(0.0, 1.0, 0.0);
	const vec3 east = vec3(1.0, 0.0, 0.0);
	const vec3 north = vec3(0.0, 0.0, 1.0);
	vec3 rgb = vec3(0.0);
	switch(int(gl_FragCoord.x)) {
	case 0: rgb = .5 * scene_diffuse(up, map_light); break;
	case 1: rgb = .5 * scene_diffuse(east, map_light); break;
	case 2: rgb = .5 * scene_diffuse(-up, object_light); break;
	case 3: rgb = vec3(.5, .25, .75); break;
	case 4:
		rgb = vec3(mesh_reflectivity(vec4(1.0, 0.0, 0.0, 0.0), false),
			mesh_reflectivity(vec4(0.0, 0.0, 0.0, .25), false),
			mesh_reflectivity(vec4(1.0), true));
		break;
	case 5: rgb = vec3(scene_highlight(up, up, 10.0), scene_highlight(up, east, 10.0),
		scene_highlight(up, -up, 10.0)); break;
	case 6:
		rgb = scene_mesh_normal(up, vec4(east, 1.0), vec3(.5, .75, 1.0), false) * .5 + .5;
		break;
	case 7: rgb = geographic_normal(vec3(.5, .25, 1.0)) * .5 + .5; break;
	case 8:
		rgb = vec3(dot(camera_to_lighting_axes(vec3(0.0, -1.0, 0.0)), north), 0.0, 0.0);
		break;
	case 9: case 10: case 11: case 12:
		rgb = vec3(sea_surface_opacity(84.0 + floor(gl_FragCoord.x)));
		break;
	default: break;
	}
	color = vec4(rgb, 1.0);
}
)GLSL";
	const auto program = ogl::create_program(vertex, std::string(preview_lighting_glsl) + preview_sea_opacity_glsl + fragment);
	constexpr std::array<std::array<uint8_t, 4>, 13> expected{{
		{89, 179, 134, 255}, {22, 45, 33, 255}, {24, 28, 31, 255}, {128, 64, 191, 255},
		{0, 128, 0, 255}, {255, 8, 0, 255}, {128, 242, 185, 255}, {128, 242, 70, 255}, {255, 0, 0, 255},
		{255, 255, 255, 255}, {150, 150, 150, 255}, {14, 14, 14, 255}, {0, 0, 0, 255}
	}};
	GLuint vao = 0, framebuffer = 0, attachment = 0;
	glGenVertexArrays(1, &vao);
	glGenFramebuffers(1, &framebuffer);
	glGenRenderbuffers(1, &attachment);
	glBindRenderbuffer(GL_RENDERBUFFER, attachment);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_SRGB8_ALPHA8, GLsizei(expected.size()), 1);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, attachment);
	const auto complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	const auto old_conversion = glIsEnabled(GL_FRAMEBUFFER_SRGB);
	std::array<std::array<uint8_t, 4>, expected.size()> raw{};
	std::array<uint8_t, 4> converted{};
	if(complete) {
		lighting.bind(program);
		glBindVertexArray(vao);
		glViewport(0, 0, GLsizei(expected.size()), 1);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glReadPixels(0, 0, GLsizei(expected.size()), 1, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
		glEnable(GL_FRAMEBUFFER_SRGB);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glReadPixels(3, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, converted.data());
	}
	if(!old_conversion) glDisable(GL_FRAMEBUFFER_SRGB);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glBindRenderbuffer(GL_RENDERBUFFER, 0);
	glUseProgram(0);
	glDeleteVertexArrays(1, &vao);
	glDeleteFramebuffers(1, &framebuffer);
	glDeleteRenderbuffers(1, &attachment);
	glDeleteProgram(program);

	if(!complete || glGetError() != GL_NO_ERROR)
		throw std::runtime_error("Lighting fixture could not read the sRGB attachment");
	const auto equal = [](auto const& a, auto const& b) {
		for(unsigned i = 0; i < 4; ++i) if(std::abs(int(a[i]) - int(b[i])) > 1) return false;
		return true;
	};
	for(size_t i = 0; i < expected.size(); ++i)
		if(!equal(raw[i], expected[i])) throw std::runtime_error("Lighting or color transfer mismatch at sample " + std::to_string(i));
	if(!equal(converted, std::array<uint8_t, 4>{188, 137, 225, 255}))
		throw std::runtime_error("OpenGL sRGB conversion did not produce the reference transfer");
}
}
}
