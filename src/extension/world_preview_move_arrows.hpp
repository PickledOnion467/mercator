#pragma once
// EU4's movement arrows (interface/arrows.gfx arrowType moveArrow / retreatArrow, drawn with gfx/FX/arrow.shader): a
// ribbon from the army along its path, its texture's first 12.5% tiled as the body and the rest stretched over the last
// 12 units as the head. arrow.shader samples (along, across x 0.5): the upper half of the texture for the path still to
// go, the lower half ("passed") for what is behind. It fades in over the first 2 units (vFadeLength = start + 2) and lit
// by CalculateLighting from the normal map. The part already walked (vProgress_MoveArmy.y) shows the passed half, and a band
// of +-0.2 at the next province (.w) shows filled in and grey.
// The ribbon's width is not traced: arrow.shader's head covers 224 of the 256-texel texture's length for 12 units, so
// square texels make the full width (128 texels across) about 6.9 units, which is used here.
#include <vector>
#include <span>
#include <glm/glm.hpp>

namespace extension {
namespace {
class preview_move_arrows {
public:
	struct vertex { float x, y, along, across, side_x, side_y, length, next, passed; };
	static constexpr float half_width = 3.43f;  // see above: 6.86 units across
	static constexpr float head_length = 12.f;  // arrow.shader vArrowPart
	static constexpr int samples_per_segment = 6;

	GLuint program = 0, vao = 0, vbo = 0;
	GLsizei vertices = 0;
	std::array<GLuint, 2> diffuse{}; // move, retreat
	GLuint normal = 0;

	~preview_move_arrows() {
		if(vbo) glDeleteBuffers(1, &vbo);
		if(vao) glDeleteVertexArrays(1, &vao);
		if(program) glDeleteProgram(program);
		for(auto t : diffuse) if(t) glDeleteTextures(1, &t);
		if(normal) glDeleteTextures(1, &normal);
	}

	// One path: map texel points (y from the top), from the army to its destination. `next` is the distance along the
	// path to the first province ahead (the shader's divider).
	static void append(std::vector<vertex>& mesh, std::span<const glm::vec2> points, float next, float passed, unsigned map_width) {
		if(points.size() < 2) return;
		std::vector<glm::vec2> p(points.begin(), points.end());
		const float half = float(map_width / 2);
		for(size_t i = 1; i < p.size() && map_width; ++i)
			while(std::abs(p[i].x - p[i - 1].x) > half) p[i].x += p[i - 1].x > p[i].x ? float(map_width) : -float(map_width);
		// A Catmull-Rom curve through the points, as the trade routes are smoothed.
		std::vector<glm::vec2> curve;
		for(size_t i = 0; i + 1 < p.size(); ++i) {
			const auto a = i ? p[i - 1] : p[i] * 2.f - p[i + 1], b = p[i], c = p[i + 1], d = i + 2 < p.size() ? p[i + 2] : p[i + 1] * 2.f - p[i];
			for(int k = 0; k < samples_per_segment; ++k) {
				const float t = float(k) / samples_per_segment, t2 = t * t, t3 = t2 * t;
				curve.push_back(.5f * ((-t + 2.f * t2 - t3) * a + (2.f - 5.f * t2 + 3.f * t3) * b + (t + 4.f * t2 - 3.f * t3) * c + (t3 - t2) * d));
			}
		}
		curve.push_back(p.back());
		std::vector<vertex> strip;
		float travelled = 0.f;
		for(size_t i = 0; i < curve.size(); ++i) {
			const auto ahead = curve[std::min(i + 1, curve.size() - 1)], behind = curve[i ? i - 1 : 0];
			glm::vec2 direction = ahead - behind;
			if(glm::dot(direction, direction) < 1e-8f) direction = {1.f, 0.f};
			direction = glm::normalize(direction);
			const glm::vec2 side{-direction.y, direction.x};
			if(i) travelled += glm::length(curve[i] - curve[i - 1]);
			strip.push_back({curve[i].x, curve[i].y, travelled, 0.f, side.x, side.y, 0.f, next, passed});
			strip.push_back({curve[i].x, curve[i].y, travelled, 1.f, -side.x, -side.y, 0.f, next, passed});
		}
		const size_t first = mesh.size();
		for(size_t s = 0; s + 3 < strip.size(); s += 2)
			for(auto index : {0, 1, 2, 2, 1, 3}) mesh.push_back(strip[s + index]);
		for(size_t v = first; v < mesh.size(); ++v) mesh[v].length = travelled;
	}

	void initialize(GLuint move_texture, GLuint retreat_texture, GLuint normal_texture) {
		diffuse = {move_texture, retreat_texture};
		normal = normal_texture;
		if(!move_texture) return;
		constexpr char vertex_glsl[] = R"GLSL(
layout(location=0) in vec4 point_along;
layout(location=1) in vec4 side_length;
layout(location=2) in float walked;
out float arrow_passed;
uniform vec2 map_center;
uniform vec2 map_size;
uniform float arrow_half_width;
out vec2 arrow_uv;
out float arrow_length;
out float arrow_next;
void main() {
	vec2 at = point_along.xy + side_length.xy * arrow_half_width;
	vec4 clip = project_map_point(at - map_center, relief_at(point_along.xy / map_size));
	clip.z -= .0008 * clip.w; // arrow.shader lifts the ribbon 2 units off the ground
	gl_Position = clip;
	arrow_uv = point_along.zw;
	arrow_length = side_length.z;
	arrow_next = side_length.w;
	arrow_passed = walked;
}
)GLSL";
		constexpr char fragment_glsl[] = R"GLSL(
in vec2 arrow_uv;
in float arrow_length;
in float arrow_next;
in float arrow_passed;
uniform sampler2D arrow_diffuse;
uniform sampler2D arrow_normal;
uniform vec2 map_vertical_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	float along = arrow_uv.x, across = arrow_uv.y;
	if(along > arrow_length) discard;
	// arrow.shader: vPassed below the walked distance; the divider band at the next province shows filled and grey.
	float passed = along < arrow_passed ? 1.0 : 0.0;
	bool grey = abs(along - arrow_next) < .2;
	if(grey) passed = 1.0;
	float arrow_diff = along - (arrow_length - 12.0);
	float head = clamp(arrow_diff * 10000.0, 0.0, 1.0);
	const float BODY = .125;
	float body_v = fract(along * .00001) * BODY;
	float head_v = BODY + (arrow_diff / 12.0) * (1.0 - BODY);
	float row = passed * .5 + across * .5;
	vec4 color = mix(texture(arrow_diffuse, vec2(body_v, row)), texture(arrow_diffuse, vec2(head_v, row)), head);
	vec3 n = mix(texture(arrow_normal, vec2(body_v, row)).rbg, texture(arrow_normal, vec2(head_v, row)).rbg, head) - .5;
	if(grey) color.rgb = vec3(dot(color.rgb, vec3(0.212671, 0.715160, 0.072169)));
	color.rgb = clamp(color.rgb * scene_diffuse(geographic_normal(normalize(n) * .5 + .5), object_light), 0.0, 1.0);
	float fade = along - 2.0;
	fade = fade * clamp(1.0 - fade / -2.0, 0.0, 1.0);
	frag_color = vec4(color.rgb, color.a * clamp(fade, 0.0, 1.0));
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + vertex_glsl,
			std::string(preview_lighting_glsl) + fragment_glsl);
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "arrow_diffuse"), 16);
		glUniform1i(glGetUniformLocation(program, "arrow_normal"), 17);
		glGenVertexArrays(1, &vao);
		glGenBuffers(1, &vbo);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), nullptr);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), reinterpret_cast<void const*>(offsetof(vertex, side_x)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(vertex), reinterpret_cast<void const*>(offsetof(vertex, passed)));
		glEnableVertexAttribArray(2);
		glBindVertexArray(0);
	}

	// Draws the arrows (move and retreat meshes) built for this frame.
	unsigned draw(preview_camera const& pose, glm::vec2 pos, float displacement, unsigned sections, glm::vec2 map_vertical_clip,
			std::array<std::vector<vertex>, 2> const& meshes) {
		if(!program) return 0;
		glUseProgram(program);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		if(pose.perspective) glDepthMask(GL_FALSE);
		glUniform2fv(glGetUniformLocation(program, "viewport"), 1, &pose.viewport.x);
		glUniform2fv(glGetUniformLocation(program, "map_vertical_clip"), 1, &map_vertical_clip.x);
		glUniform2fv(glGetUniformLocation(program, "map_size"), 1, &pose.size.x);
		glUniformMatrix4fv(glGetUniformLocation(program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
		glUniform1i(glGetUniformLocation(program, "height_grid"), 5);
		glUniform1i(glGetUniformLocation(program, "height_sections"), GLint(sections));
		glUniform1f(glGetUniformLocation(program, "relief_amount"), displacement);
		glUniform1f(glGetUniformLocation(program, "arrow_half_width"), half_width);
		GLint active_unit = 0, bound[2]{};
		glGetIntegerv(GL_ACTIVE_TEXTURE, &active_unit);
		glActiveTexture(GL_TEXTURE17);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[1]);
		glBindTexture(GL_TEXTURE_2D, normal);
		glActiveTexture(GL_TEXTURE16);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[0]);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		unsigned submissions = 0;
		for(size_t kind = 0; kind < meshes.size(); ++kind) {
			auto const& mesh = meshes[kind];
			const GLuint texture = diffuse[kind] ? diffuse[kind] : diffuse[0];
			if(mesh.empty() || !texture) continue;
			glBindTexture(GL_TEXTURE_2D, texture);
			glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(vertex), mesh.data(), GL_STREAM_DRAW);
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				glUniform2fv(glGetUniformLocation(program, "map_center"), 1, &center.x);
				glDrawArrays(GL_TRIANGLES, 0, GLsizei(mesh.size()));
				++submissions;
			}
		}
		glBindVertexArray(0);
		glBindTexture(GL_TEXTURE_2D, GLuint(bound[0]));
		glActiveTexture(GL_TEXTURE17);
		glBindTexture(GL_TEXTURE_2D, GLuint(bound[1]));
		glActiveTexture(GLenum(active_unit));
		if(pose.perspective) glDepthMask(GL_TRUE);
		return submissions;
	}
};
}
}
