#pragma once

namespace extension {
namespace {
enum class preview_restore_mode { off, levels, seasonal };

constexpr char preview_restore_vertex[] = R"GLSL(
void main() {
	ivec2 corner = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(vec2(corner) * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

constexpr char preview_restore_fragment[] = R"GLSL(
uniform sampler2D scene_color;
uniform int viewport_bottom;
uniform vec4 latitude_projection;
uniform vec3 latitude_range;
uniform bool apply_profiles;
uniform vec3 hue_saturation_value[3];
uniform vec3 rgb_balance[3];
out vec4 frag_color;

vec3 scene_hsv(vec3 rgb) {
	float high = max(max(rgb.r, rgb.g), rgb.b);
	float chroma = high - min(min(rgb.r, rgb.g), rgb.b);
	if(chroma == 0.0) return vec3(0.0, 0.0, high);
	float hue = high == rgb.r ? (rgb.g - rgb.b) / chroma
		: high == rgb.g ? (rgb.b - rgb.r) / chroma + 2.0
		: (rgb.r - rgb.g) / chroma + 4.0;
	return vec3(hue, chroma / high, high);
}

vec3 scene_rgb(vec3 hsv) {
	vec3 ramp = abs(mod(hsv.x + vec3(0.0, 4.0, 2.0), 6.0) - 3.0);
	vec3 hue = clamp(ramp - 1.0, 0.0, 1.0);
	return clamp(hsv.z * (1.0 + hsv.y * (hue - 1.0)), 0.0, 1.0);
}

void main() {
	ivec2 pixel = ivec2(gl_FragCoord.xy) - ivec2(0, viewport_bottom);
	vec3 color = texelFetch(scene_color, pixel, 0).rgb;
	if(apply_profiles) {
		float ndc = (float(pixel.y) + .5) * 2.0 / float(textureSize(scene_color, 0).y) - 1.0;
		// Invert the projected screen row on the map datum. World Y points south.
		float row = (latitude_projection.z - ndc * latitude_projection.w)
			/ (ndc * latitude_projection.y - latitude_projection.x);
		float latitude = latitude_range.x + row * latitude_range.y;
		float equator = latitude_range.z;
		int band = latitude < equator ? 0 : 2;
		float amount = clamp(abs(latitude - equator) / (band == 0 ? equator : 1.0 - equator), 0.0, 1.0);
		vec3 adjust = mix(hue_saturation_value[1], hue_saturation_value[band], amount);
		vec3 hsv = scene_hsv(color);
		hsv.x += adjust.x;
		hsv.yz *= adjust.yz;
		vec3 balance = mix(rgb_balance[1], rgb_balance[band], amount);
		color = min(scene_rgb(hsv) * balance, 1.0);
	}
	frag_color = vec4(clamp((color - .04) / .76, 0.0, 1.0), 1.0);
}
)GLSL";

struct preview_scene_restore {
	GLuint program = 0, texture = 0, vao = 0;
	glm::ivec2 size{};

	void release() {
		glDeleteProgram(program);
		glDeleteTextures(1, &texture);
		glDeleteVertexArrays(1, &vao);
	}

	void draw(preview_camera const& pose, int bottom, float center, float equator,
			preview_seasons const& profiles, preview_season_sample season, bool adjust_profiles) {
		if(!program) {
			program = ogl::create_program(preview_restore_vertex, preview_restore_fragment);
			glGenTextures(1, &texture);
			glGenVertexArrays(1, &vao);
		}
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		const auto viewport = glm::ivec2(pose.viewport);
		if(size != viewport) {
			size = viewport;
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
			glBindTexture(GL_TEXTURE_2D, texture);
		}
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, bottom, size.x, size.y);
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "scene_color"), 0);
		glUniform1i(glGetUniformLocation(program, "viewport_bottom"), bottom);
		glUniform1i(glGetUniformLocation(program, "apply_profiles"), adjust_profiles);
		if(adjust_profiles) {
			glUniform4f(glGetUniformLocation(program, "latitude_projection"), pose.clip[1].y, pose.clip[1].w,
				pose.clip[3].y, pose.clip[3].w);
			glUniform3f(glGetUniformLocation(program, "latitude_range"), center, 1.f / pose.size.y, equator);
			std::array<glm::vec3, 3> hsv, rgb_balance;
			for(unsigned band = 0; band < hsv.size(); ++band) {
				hsv[band] = glm::mix(profiles.hsv[unsigned(season.first)][band],
					profiles.hsv[unsigned(season.second)][band], season.mix);
				rgb_balance[band] = glm::mix(profiles.balance[unsigned(season.first)][band],
					profiles.balance[unsigned(season.second)][band], season.mix);
			}
			glUniform3fv(glGetUniformLocation(program, "hue_saturation_value[0]"), GLsizei(hsv.size()), &hsv[0].x);
			glUniform3fv(glGetUniformLocation(program, "rgb_balance[0]"), GLsizei(rgb_balance.size()), &rgb_balance[0].x);
		}
		glDisable(GL_BLEND);
		glBindVertexArray(vao);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
};
}
}
