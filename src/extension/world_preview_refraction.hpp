#pragma once

namespace extension {
namespace {
constexpr GLint preview_refraction_unit = 30;
constexpr GLint preview_seabed_tile_unit = 31;
constexpr int preview_water_study_bed_tint = 17;

struct preview_refraction_key {
	glm::vec2 center{};
	glm::ivec2 viewport{};
	float zoom = 0.f, displacement = 0.f;
	bool perspective = false, lit = false, water_tint = false;
	bool operator==(preview_refraction_key const&) const = default;
};

struct preview_water_refraction {
	GLuint program = 0, tile = 0, framebuffer = 0, color = 0, depth = 0;
	glm::ivec2 target_size{};
	std::optional<preview_refraction_key> cached;
	unsigned passes = 0;
	bool source_shading = false;

	void release() {
		glDeleteProgram(program);
		glDeleteTextures(1, &tile);
		glDeleteTextures(1, &color);
		glDeleteRenderbuffers(1, &depth);
		glDeleteFramebuffers(1, &framebuffer);
	}

	void bind_target(glm::ivec2 viewport) {
		const glm::ivec2 size = (viewport + 1) / 2;
		if(!framebuffer) {
			glGenFramebuffers(1, &framebuffer);
			glGenTextures(1, &color);
			glGenRenderbuffers(1, &depth);
		}
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
		if(size != target_size) {
			glBindTexture(GL_TEXTURE_2D, color);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			ogl::set_gltex_parameters(color, GL_TEXTURE_2D, GL_LINEAR, GL_CLAMP_TO_EDGE);
			glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
			glBindRenderbuffer(GL_RENDERBUFFER, depth);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size.x, size.y);
			glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
			glBindRenderbuffer(GL_RENDERBUFFER, 0);
			if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
				throw std::runtime_error("Cannot allocate water refraction framebuffer");
			target_size = size;
		}
		glViewport(0, 0, size.x, size.y);
	}
};

constexpr char preview_seabed_vertex[] = R"GLSL(
layout(location=0) in vec2 vertex_position;
out vec2 tex_coord;
uniform vec2 map_center;
uniform vec2 map_size;
uniform sampler2D bathymetry;
uniform float coast_height;
uniform float depth_scale;

void main() {
	tex_coord = vec2(vertex_position.x, 1.0 - vertex_position.y);
	float height = textureLod(bathymetry, tex_coord, 0.0).r * 255.0;
	float elevation = min(0.0, height - coast_height) * depth_scale;
	gl_Position = project_map_point(tex_coord * map_size - map_center, elevation);
}
)GLSL";

constexpr char preview_seabed_fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform sampler2D bathymetry;
uniform sampler2D terrain_color;
uniform sampler2D water_color;
uniform sampler2D world_normal;
uniform sampler2D seabed_tile;
uniform vec2 map_size;
uniform int first_water;
uniform float coast_height;
uniform bool light_seabed;
#ifdef MERCATOR_UNDERWATER_LIGHT
uniform usampler2D border_owners;
uniform bool use_water_tint;
#endif

void main() {
	vec2 dx = dFdx(tex_coord), dy = dFdy(tex_coord);
	ivec2 size = textureSize(province_raster, 0);
	ivec2 cell = clamp(ivec2(tex_coord * vec2(size)), ivec2(0), size - 1);
	vec2 bytes = round(texelFetch(province_raster, cell, 0).rg * 255.0);
	int id = int(bytes.x + 256.0 * bytes.y);
	if(id < first_water) discard;
	float bed_height = textureGrad(bathymetry, tex_coord, dx, dy).r * 255.0;
	vec3 tint = textureGrad(terrain_color, tex_coord, dx, dy).rgb;
#ifdef MERCATOR_UNDERWATER_LIGHT
	bool lake = texelFetch(border_owners, ivec2(id % 256, id / 256), 0).g != 0u;
	if(!lake) {
		// The installed lake comparator gives 51 world units per normalized height sample.
		float world_height = bed_height * .2;
		if(world_height > 22.0) discard;
		float detail = clamp((world_height - 17.0) / 1.5, 0.0, 1.0);
		vec3 color = use_water_tint ? textureGrad(water_color, tex_coord, dx, dy).rgb : tint;
		if(detail > 0.0) {
			vec2 repeats = max(vec2(1.0), round(map_size / 32.0));
			vec3 tile = textureGrad(seabed_tile, tex_coord * repeats, dx * repeats, dy * repeats).rgb;
			color = mix(color, tile, detail);
		}
		if(light_seabed) {
			vec3 normal = geographic_normal(textureGrad(world_normal, tex_coord, dx, dy).rgb);
			float relative_height = min(world_height / 19.0, 1.0);
			normal *= relative_height * relative_height * relative_height;
			color *= scene_diffuse(normal, map_light);
		}
		frag_color = vec4(clamp(color, 0.0, 1.0), 1.0);
		return;
	}
#endif
	float tile_weight = smoothstep(coast_height - 19.0, coast_height - 1.0, bed_height);
	vec3 geographic = textureGrad(water_color, tex_coord, dx, dy).rgb;
	vec3 background = mix(geographic, tint, .34);
	if(tile_weight <= 0.0) {
		frag_color = vec4(background, 1.0);
		return;
	}
	vec2 repeats = max(vec2(1.0), round(map_size / 32.0));
	vec3 tile = textureGrad(seabed_tile, tex_coord * repeats, dx * repeats, dy * repeats).rgb;
	if(light_seabed) {
		vec3 normal = geographic_normal(textureGrad(world_normal, tex_coord, dx, dy).rgb);
		tile *= scene_diffuse(normal, map_light);
	}
	frag_color = vec4(mix(background, tile, tile_weight), 1.0);
}
)GLSL";
}
}
