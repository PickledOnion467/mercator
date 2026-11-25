#pragma once

namespace extension {
namespace {
void verify_preview_font_sampler() {
	constexpr char vertex[] = R"GLSL(
void main() {
	vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
	constexpr char fragment[] = R"GLSL(
uniform sampler2D atlas;
out vec4 color;
void main() {
	// Each screen pixel spans 2^1.25 atlas texels at level zero.
	color = texture(atlas, vec2(.2) + gl_FragCoord.xy * (exp2(1.25) / 16.0));
}
)GLSL";
	const auto program = ogl::create_program(vertex, fragment);
	std::array<GLuint, 2> textures{};
	glGenTextures(GLsizei(textures.size()), textures.data());
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, textures[0]);
	constexpr std::array<uint8_t, 5> levels{20, 80, 160, 220, 255};
	for(unsigned level = 0; level < levels.size(); ++level) {
		const int width = 16 >> level;
		const std::vector<std::array<uint8_t, 4>> pixels(size_t(width * width), {levels[level], 0, 0, 255});
		glTexImage2D(GL_TEXTURE_2D, GLint(level), GL_RGBA8, width, width, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	}
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, textures[1]);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

	GLuint framebuffer = 0, vao = 0;
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[1], 0);
	const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "atlas"), 0);
	glViewport(0, 0, 4, 4);
	glBindTexture(GL_TEXTURE_2D, textures[0]);
	struct sample { GLint last_mip; preview_font_sampler sampler; int expected; };
	constexpr std::array samples{
		sample{4, {}, 80},
		sample{4, {GL_LINEAR_MIPMAP_LINEAR, 0.f}, 100},
		sample{4, {GL_LINEAR_MIPMAP_NEAREST, -1.f}, 20},
		sample{4, preview_stock_font_sampler, 35},
		sample{1, {GL_LINEAR_MIPMAP_LINEAR, 0.f}, 80},
		sample{0, preview_stock_font_sampler, 20}
	};
	std::array<int, samples.size()> observed{};
	if(complete) for(size_t i = 0; i < samples.size(); ++i) {
		set_preview_font_sampler(samples[i].last_mip, samples[i].sampler);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		std::array<uint8_t, 4> color{};
		glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
		observed[i] = color[0];
	}

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glUseProgram(0);
	glDeleteFramebuffers(1, &framebuffer);
	glDeleteVertexArrays(1, &vao);
	glDeleteTextures(GLsizei(textures.size()), textures.data());
	glDeleteProgram(program);
	if(!complete || glGetError() != GL_NO_ERROR) throw std::runtime_error("Map font sampling fixture failed to render");
	for(size_t i = 0; i < samples.size(); ++i) {
		if(std::abs(observed[i] - samples[i].expected) > 2)
			throw std::runtime_error("Map font sampler mismatch at sample " + std::to_string(i) + ": " + std::to_string(observed[i]));
	}
}
}
}
