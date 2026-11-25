#pragma once

namespace extension {
namespace {
class preview_meshes {
	struct model_instance {
		glm::vec4 pose;
		float height;
	};
	struct draw_part {
		GLuint vao = 0, vbo = 0, ebo = 0, texture = 0, normal = 0, specular = 0;
		GLsizei index_count = 0;
	};
	struct draw_model {
		std::vector<draw_part> parts;
		std::vector<model_instance> placements;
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
			glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(model_instance), nullptr);
			glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, sizeof(model_instance), reinterpret_cast<void*>(offsetof(model_instance, height)));
			for(GLuint attrib = 0; attrib < 7; ++attrib) glEnableVertexAttribArray(attrib);
			glVertexAttribDivisor(3, 1);
			glVertexAttribDivisor(6, 1);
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

	void initialize(size_t count, preview_lighting const& lighting) {
		if(!count) return;
		meshes.resize(count);
		constexpr char vertex[] = R"GLSL(
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 placement;
layout(location=4) in vec2 tint_uv;
layout(location=5) in vec4 tangent;
layout(location=6) in float elevation;
uniform vec2 viewport;
out vec2 uv_out;
out vec2 tint_out;
out vec3 normal_out;
out vec4 tangent_out;
out vec3 light_view;
void main() {
	float c = cos(placement.w), s = sin(placement.w);
	mat2 facing = mat2(c, s, -s, c);
	vec2 plane = facing * vec2(position.x, -position.z);
	vec3 world = vec3(placement.xy + placement.z * plane, elevation + placement.z * position.y);
	if(camera_perspective) {
		gl_Position = project_map_point(world.xy, world.z);
		light_view = camera_eye - world;
	} else {
		vec2 spot = placement.xy + placement.z * vec2(plane.x, .82 * plane.y - .57 * position.y);
		float depth_hint = placement.y + placement.z * (.57 * plane.y + .82 * position.y);
		float depth = clamp(.87 - depth_hint * 1.7 / viewport.y, -.98, .98);
		gl_Position = vec4(spot.x * 2.0 / viewport.x - 1.0, 1.0 - spot.y * 2.0 / viewport.y, depth, 1.0);
		light_view = vec3(0.0, .57, .82);
	}
	vec2 rotated_normal = facing * vec2(normal.x, -normal.z);
	vec2 rotated_tangent = facing * vec2(tangent.x, -tangent.z);
	normal_out = vec3(rotated_normal.x, normal.y, -rotated_normal.y);
	tangent_out = vec4(rotated_tangent.x, tangent.y, -rotated_tangent.y, tangent.w);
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
in vec3 light_view;
out vec4 frag_color;
void main() {
	vec4 texture_color = texture(diffuse, uv_out);
	bool foliage = alpha_cutout != 0;
	if(foliage && texture_color.a < .5) discard;
	vec3 normal = length(normal_out) > .01 ? normalize(normal_out) : vec3(0.0, 1.0, 0.0);
	if(use_normal_map && length(tangent_out.xyz) > .01)
		normal = scene_mesh_normal(normal, tangent_out, texture(normal_map, uv_out).rgb, foliage);
	if(foliage && use_foliage_tint)
		texture_color.rgb += .5 * scene_overlay_delta(texture_color.rgb, texture(foliage_tint, tint_out).rgb);
	float gloss = 0.0;
	if(!foliage && use_specular_map) {
		float intensity = mesh_reflectivity(texture(specular_map, uv_out), foliage);
		gloss = min(1.0, 2.0 * scene_highlight(normal, normalize(camera_to_lighting_axes(light_view)), 10.0)) * intensity;
	}
	vec3 lit = texture_color.rgb * scene_diffuse(normal, object_light);
	frag_color = vec4(clamp(lit + gloss, 0.0, 1.0), 1.0);
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + vertex, std::string(preview_lighting_glsl) + fragment);
		lighting.bind(program);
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

	template<class Anchor, class Texture>
	unsigned draw(preview_catalog const& catalog, Anchor place, Texture load_texture, preview_camera const& view,
			bool vegetation, GLuint tint) {
		if(!program) return 0;
		unsigned submissions = 0;
		const float scale_factor = view.perspective ? 1.f : view.pixels_per_texel;
		for(auto& model : meshes) model.placements.clear();
		for(auto const& site : catalog.sites) {
			if(site.model >= meshes.size()) continue;
			const auto point = place(site.position, 80);
			if(!point) continue;
			const auto scale = catalog.models[site.model].scale * scale_factor;
			const float offset = site.type == preview_site_type::fort ? -4.f * scale_factor : 0.f;
			meshes[site.model].placements.push_back({{point->x, point->y + offset, scale, site.rotation}, point->z});
		}
		if(vegetation) {
			for(auto const& tree : catalog.foliage) {
				const auto point = place(tree.position, 60);
				if(!point) continue;
				meshes[tree.model].placements.push_back({{point->x, point->y, scale_factor, tree.rotation}, point->z});
			}
		}
		if(!view.perspective) glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(GL_LESS);
		glUseProgram(program);
		glUniform2fv(viewport_loc, 1, &view.viewport.x);
		glUniformMatrix4fv(glGetUniformLocation(program, "camera_clip"), 1, GL_FALSE, &view.clip[0].x);
		const auto eye = view.eye();
		glUniform3fv(glGetUniformLocation(program, "camera_eye"), 1, &eye.x);
		glUniform1i(glGetUniformLocation(program, "camera_perspective"), view.perspective);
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
			glBufferData(GL_ARRAY_BUFFER, model.placements.size() * sizeof(model_instance), model.placements.data(), GL_STREAM_DRAW);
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
