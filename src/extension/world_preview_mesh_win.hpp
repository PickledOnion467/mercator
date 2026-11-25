#pragma once

namespace extension {
namespace {
class preview_meshes {
	struct draw_part {
		GLuint vao = 0, vbo = 0, ebo = 0, texture = 0, normal = 0, specular = 0;
		GLsizei index_count = 0;
	};
	struct draw_model {
		std::vector<draw_part> parts;
		std::vector<glm::vec4> placements;
		std::string error;
		bool requested = false, valid = false;
	};
	std::vector<draw_model> meshes;
	std::vector<std::pair<std::filesystem::path, GLuint>> textures;
	GLuint program = 0, instances = 0;
	GLint viewport_loc = -1, diffuse_loc = -1, cutout_loc = -1, normal_map_loc = -1, specular_map_loc = -1;
	GLint has_normal_loc = -1, has_specular_loc = -1, tint_map_loc = -1, has_tint_loc = -1;

	template<class Texture>
	void upload(draw_model& model, preview_model const& info, Texture load_texture) {
		const auto input = read_pdx_asset(info.path);
		if(input.empty()) throw std::runtime_error("Unreadable installed mesh");
		auto parts = read_pdx_static_mesh(input, info.cutout);
		model.parts.reserve(parts.size());
		for(auto const& source : parts) {
			const auto material_texture = [&](std::string_view reference) -> GLuint {
				const auto relative = std::filesystem::path(simple_fs::utf8_to_native(reference));
				if(relative.filename() != relative || relative.extension() != L".dds") return 0;
				const auto path = info.path.parent_path() / relative;
				const auto known = std::find_if(textures.begin(), textures.end(), [&](auto const& texture) { return texture.first == path; });
				if(known != textures.end()) return known->second;
				const auto texture = load_texture(path);
				textures.emplace_back(path, texture);
				return texture;
			};
			auto& part = model.parts.emplace_back();
			part.texture = material_texture(source.diffuse);
			if(!part.texture) throw std::runtime_error("Unresolved PDX diffuse texture: " + source.diffuse);
			part.normal = material_texture(source.normal);
			part.specular = material_texture(source.specular);
			glGenVertexArrays(1, &part.vao);
			glBindVertexArray(part.vao);
			glGenBuffers(1, &part.vbo);
			glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
			glBufferData(GL_ARRAY_BUFFER, source.vertices.size() * sizeof(pdx_vertex), source.vertices.data(), GL_STATIC_DRAW);
			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), nullptr);
			glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, normal)));
			glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, uv)));
			glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, tint_uv)));
			glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, tangent)));
			glBindBuffer(GL_ARRAY_BUFFER, instances);
			glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), nullptr);
			for(GLuint attrib = 0; attrib < 6; ++attrib) glEnableVertexAttribArray(attrib);
			glVertexAttribDivisor(3, 1);
			glGenBuffers(1, &part.ebo);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, source.triangles.size() * sizeof(uint32_t), source.triangles.data(), GL_STATIC_DRAW);
			part.index_count = GLsizei(source.triangles.size());
		}
	}

public:
	static constexpr float minimum_zoom = 19.f;

	void release() {
		for(auto& model : meshes) for(auto& part : model.parts) {
			glDeleteBuffers(1, &part.ebo);
			glDeleteBuffers(1, &part.vbo);
			glDeleteVertexArrays(1, &part.vao);
		}
		for(auto const& item : textures) glDeleteTextures(1, &item.second);
		glDeleteBuffers(1, &instances);
		glDeleteProgram(program);
	}
	bool ready(unsigned model) const { return model < meshes.size() && meshes[model].valid; }
	std::string const& error(unsigned model) const { return meshes.at(model).error; }

	void initialize(size_t count) {
		if(!count) return;
		meshes.resize(count);
		constexpr char vertex[] = R"GLSL(
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 placement;
layout(location=4) in vec2 tint_uv;
layout(location=5) in vec4 tangent;
uniform vec2 viewport;
out vec2 uv_out;
out vec2 tint_out;
out vec3 normal_out;
out vec4 tangent_out;
void main() {
	float c = cos(placement.w), s = sin(placement.w);
	mat2 facing = mat2(c, s, -s, c);
	vec2 plane = facing * vec2(position.x, -position.z);
	vec2 spot = placement.xy + placement.z * vec2(plane.x, .82 * plane.y - .57 * position.y);
	float eye = placement.y + placement.z * (.57 * plane.y + .82 * position.y);
	float depth = clamp(.87 - eye * 1.7 / viewport.y, -.98, .98);
	gl_Position = vec4(spot.x * 2.0 / viewport.x - 1.0, 1.0 - spot.y * 2.0 / viewport.y, depth, 1.0);
	normal_out = vec3(facing * vec2(normal.x, -normal.z), normal.y);
	tangent_out = vec4(facing * vec2(tangent.x, -tangent.z), tangent.y, tangent.w);
	tint_out = vec2(tint_uv.x + placement.w / 6.2831853, tint_uv.y);
	uv_out = uv;
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
uniform sampler2D diffuse;
uniform int alpha_cutout;
uniform sampler2D normal_map;
uniform sampler2D specular_map;
uniform sampler2D foliage_tint;
uniform bool use_normal_map;
uniform bool use_specular_map;
uniform bool use_foliage_tint;
in vec2 uv_out;
in vec2 tint_out;
in vec3 normal_out;
in vec4 tangent_out;
out vec4 frag_color;
void main() {
	vec4 texture_color = texture(diffuse, uv_out);
	if(alpha_cutout != 0 && texture_color.a < .53) discard;
	vec3 normal = normal_out / max(.01, length(normal_out));
	if(use_normal_map && length(tangent_out.xyz) > .01) {
		vec3 tangent = normalize(tangent_out.xyz);
		vec3 bitangent = cross(tangent, normal) * tangent_out.w;
		vec3 encoded = texture(normal_map, uv_out).rgb * 2.0 - 1.0;
		normal = normalize(mat3(tangent, bitangent, normal) * encoded);
	}
	if(alpha_cutout != 0 && use_foliage_tint) {
		vec3 tint = texture(foliage_tint, tint_out).rgb;
		texture_color.rgb = mix(texture_color.rgb, texture_color.rgb * (.44 + tint * 1.55), .84);
	}
	float cosine = max(0.0, dot(normal, vec3(.666667, -.333333, .666667)));
	float gloss = use_specular_map ? texture(specular_map, uv_out).r * pow(max(0.0, dot(normal, vec3(.355, -.178, .918))), 18.0) : 0.0;
	frag_color = vec4(texture_color.rgb * (.70 + .37 * cosine) + gloss * .11, 1.0);
}
)GLSL";
		program = ogl::create_program(vertex, fragment);
		viewport_loc = glGetUniformLocation(program, "viewport");
		diffuse_loc = glGetUniformLocation(program, "diffuse");
		cutout_loc = glGetUniformLocation(program, "alpha_cutout");
		normal_map_loc = glGetUniformLocation(program, "normal_map");
		specular_map_loc = glGetUniformLocation(program, "specular_map");
		tint_map_loc = glGetUniformLocation(program, "foliage_tint");
		has_normal_loc = glGetUniformLocation(program, "use_normal_map");
		has_specular_loc = glGetUniformLocation(program, "use_specular_map");
		has_tint_loc = glGetUniformLocation(program, "use_foliage_tint");
		glGenBuffers(1, &instances);
	}

	template<class Screen, class Texture>
	unsigned draw(preview_catalog const& catalog, Screen screen, Texture load_texture, int width, int height,
			float pixels_per_texel, bool vegetation, GLuint tint) {
		if(!program) return 0;
		unsigned submissions = 0;
		for(auto& model : meshes) model.placements.clear();
		for(auto const& site : catalog.sites) {
			if(site.model >= meshes.size()) continue;
			const auto point = screen(site.position);
			if(point.x < -80 || point.y < -80 || point.x > width + 80 || point.y > height + 80) continue;
			const auto scale = catalog.models[site.model].scale * pixels_per_texel;
			const int offset = site.type == preview_site_type::fort ? -int(4.f * pixels_per_texel) : 0;
			meshes[site.model].placements.emplace_back(float(point.x), float(point.y + offset), scale, site.rotation);
		}
		if(vegetation) {
			for(auto const& tree : catalog.foliage) {
				const auto point = screen(tree.position);
				if(point.x < -60 || point.y < -60 || point.x > width + 60 || point.y > height + 60) continue;
				meshes[tree.model].placements.emplace_back(float(point.x), float(point.y), pixels_per_texel, tree.rotation);
			}
		}
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(GL_LESS);
		glUseProgram(program);
		glUniform2f(viewport_loc, float(width), float(height));
		glUniform1i(diffuse_loc, 0);
		glUniform1i(normal_map_loc, 1);
		glUniform1i(specular_map_loc, 2);
		glUniform1i(tint_map_loc, 3);
		glUniform1i(has_tint_loc, tint != 0);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, tint);
		glActiveTexture(GL_TEXTURE0);
		for(unsigned i = 0; i < meshes.size(); ++i) {
			auto& model = meshes[i];
			if(model.placements.empty()) continue;
			if(!model.requested) {
				model.requested = true;
				try {
					upload(model, catalog.models[i], load_texture);
					model.valid = true;
				} catch(std::runtime_error const& e) {
					model.error = e.what();
				}
			}
			if(!model.valid) continue;
			glUniform1i(cutout_loc, catalog.models[i].cutout);
			glBindBuffer(GL_ARRAY_BUFFER, instances);
			glBufferData(GL_ARRAY_BUFFER, model.placements.size() * sizeof(glm::vec4), model.placements.data(), GL_STREAM_DRAW);
			for(auto const& part : model.parts) {
				glBindVertexArray(part.vao);
				glActiveTexture(GL_TEXTURE1);
				glBindTexture(GL_TEXTURE_2D, part.normal);
				glActiveTexture(GL_TEXTURE2);
				glBindTexture(GL_TEXTURE_2D, part.specular);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, part.texture);
				glUniform1i(has_normal_loc, part.normal != 0);
				glUniform1i(has_specular_loc, part.specular != 0);
				glDrawElementsInstanced(GL_TRIANGLES, part.index_count, GL_UNSIGNED_INT, nullptr, GLsizei(model.placements.size()));
				++submissions;
			}
		}
		glDisable(GL_DEPTH_TEST);
		return submissions;
	}
};
}
}
