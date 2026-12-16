#pragma once

namespace extension {
namespace {
struct preview_mesh_scene {
	std::array<glm::vec2, 2> bounds;
	glm::vec2 center;
	bool sites, ground_objects, foliage, all_foliage, finest_foliage;
	GLuint tint, geographic, seasonal;
	float season_column, season_mix, winter_snow;
	int flag_pass = 0;                        // 0: everything; 1: all but flags and crowns; 2: only flags and crowns
	float time = 0.f;                         // seconds, for animated map items
	bool shadows = true;                      // model shadows: EU4's camera below NGraphics.DRAW_SHADOWS_CUTOFF
	std::vector<int> selected_armies;         // the armies whose selection rings are drawn
	std::span<const glm::vec2> army_at;       // per army: where its model stands now (map uv), walking between provinces
	std::function<bool(uint16_t)> army_hidden; // provinces whose armies are not drawn (EU4's fog of war)
	// The trade boats to draw (preview_trade_boats): map position (0..1), facing, model and the country whose flag they fly;
	// the trade node markers ride along (no flag, country 0).
	struct trade_boat { glm::vec2 uv; float yaw; unsigned model, country; };
	std::vector<trade_boat> trade_boats;
};

class preview_meshes {
	// Units material_unit .. +7 (diffuse, normal, specular, tree tint, geography, season, flag atlas, unit colours). They
	// must not overlap the map's shared units this program also samples (preview_second_season_unit 23, winter 24, snow
	// noise 25): at 17 the flag atlas sat on 23, and trees blended it in as the next season's colours. 40 .. 47 is clear of
	// every unit the map uses (up to the rivers' and coast's 30s) and within GL 3.3's guaranteed 48.
	static constexpr GLint material_unit = 40;
	struct model_instance {
		glm::vec4 pose;
		float height;
		glm::vec4 foliage_site{};
		float blend = 0.f; // animated: how far toward the clip's next baked pose (EU4's player blends keyframes)
	};
	struct draw_part {
		GLuint vao = 0, vbo = 0, ebo = 0, texture = 0, normal = 0, specular = 0;
		GLsizei index_count = 0;
		bool country_colors = false; // PdxMeshColor: the specular texture's rgb masks the owner's three unit colours
	};
	struct draw_model {
		std::array<std::vector<draw_part>, preview_foliage_lod_count> parts;
		std::array<std::vector<model_instance>, preview_foliage_lod_count> placements;
		// Animated map items: the mesh posed at evenly sampled frames of its clip, and the instances showing each frame.
		std::vector<std::vector<draw_part>> frames;
		std::vector<std::vector<model_instance>> frame_placements;
		float fps = 0.f;
		// Named clips (idle, walk, attack, retreat) as ranges of `frames`; the flag has one, "idle".
		struct clip_range { std::string name; size_t first = 0, count = 0; float fps = 0.f; };
		std::vector<clip_range> clip_ranges;
		clip_range const* clip(std::string_view name) const {
			for(auto const& c : clip_ranges) if(c.name == name) return &c;
			return clip_ranges.empty() ? nullptr : &clip_ranges.front();
		}
		std::string error;
		bool requested = false, valid = false;

		unsigned available_lod(unsigned desired) const {
			for(unsigned lod = desired; lod < parts.size(); ++lod) if(!parts[lod].empty()) return lod;
			while(desired && parts[desired].empty()) --desired;
			return desired;
		}
	};
	std::vector<draw_model> meshes;
	std::vector<std::pair<std::filesystem::path, GLuint>> textures;
	GLuint program = 0, instances = 0;
	// Owner flags for the flag map item: one atlas, a cell (u, v, size, 1) per catalog country (w = 0: none).
	GLuint flag_atlas = 0;
	std::vector<glm::vec4> flag_cells;
	GLuint unit_colors = 0; // countries x 3 texels: each country's color1-3
	GLint viewport_loc = -1, diffuse_loc = -1, cutout_loc = -1, normal_map_loc = -1, specular_map_loc = -1;
	GLint has_normal_loc = -1, has_specular_loc = -1, tint_map_loc = -1, has_tint_loc = -1;
	GLint geography_loc = -1, geography_enabled_loc = -1, season_loc = -1, season_enabled_loc = -1, column_loc = -1;
	preview_foliage_draw last_foliage;
	unsigned last_ground_objects = 0;

	template<class Texture>
	void upload(draw_model& model, preview_model const& info, preview_catalog const& catalog, Texture load_texture) {
		const auto input = read_pdx_asset(info.path);
		if(input.empty()) throw std::runtime_error("Unreadable installed mesh");
		auto parts = read_pdx_static_mesh(input);
		if(info.lift != 0.f) for(auto& part : parts) for(auto& vertex : part.vertices) vertex.position.y += info.lift;
		std::vector<std::vector<pdx_part>> poses;
		auto clips = info.clips;
		if(!info.pose_animation.empty()) clips.insert(clips.begin(), {"idle", info.pose_animation});
		// Attached meshes (weapons), scaled by their own binding scale relative to the unit's.
		pdx_attachments attached;
		for(auto const& a : info.attachments) {
			const auto source = read_pdx_asset(a.mesh);
			if(source.empty()) continue;
			auto weapon = read_pdx_static_mesh(source, true);
			const float relative = a.scale / std::max(info.scale, .001f);
			for(auto& part : weapon) for(auto& vertex : part.vertices) vertex.position *= relative;
			attached.emplace_back(a.locator, std::move(weapon));
		}
		for(auto const& [name, path] : clips) {
			const auto data = read_pdx_asset(path);
			if(data.empty()) throw std::runtime_error("Unreadable map item animation");
			const auto motion = read_pdx_motion(data);
			// Baked poses, played back without blending: up to two per keyframe (the in-between ones interpolated, as EU4's
			// animation player blends keyframes), within a vertex budget per clip. A fixed 32 left the flag's 125-frame idle
			// clip (15 fps) at under 4 poses a second.
			size_t vertices = 0;
			for(auto const& part : parts) vertices += part.vertices.size();
			for(auto const& [locator, weapon] : attached) for(auto const& part : weapon) vertices += part.vertices.size();
			constexpr size_t vertex_budget = 200'000;
			const unsigned count = unsigned(std::clamp<size_t>(vertex_budget / std::max<size_t>(vertices, 1), 32u, size_t(motion.frames) * 2));
			model.clip_ranges.push_back({name, poses.size(), count, motion.fps * float(count) / float(motion.frames)});
			for(unsigned k = 0; k < count; ++k) {
				auto posed = parts;
				pose_pdx_parts(posed, input, data, float(k) * float(motion.frames) / float(count), attached.empty() ? nullptr : &attached);
				poses.push_back(std::move(posed));
			}
		}
		if(!poses.empty()) {
			model.fps = model.clip_ranges.front().fps;
			parts = poses.front();
		}
		if(info.cutout) for(auto& part : parts) {
			if(part.has_tint_uv) continue;
			const auto sibling = std::find_if(parts.begin(), parts.end(), [&](auto const& item) {
				return item.lod == 0 && item.has_tint_uv && item.diffuse == part.diffuse;
			});
			if(sibling != parts.end()) for(auto& vertex : part.vertices) vertex.tint_uv = sibling->vertices.front().tint_uv;
		}
		const auto create_parts = [&](std::vector<pdx_part> const& sources, std::vector<draw_part>* target) {
		for(auto const& source : sources) {
			const unsigned lod = info.cutout ? source.lod : 0;
			if(lod >= model.parts.size()) continue;
			const auto material_texture = [&](std::string_view reference) -> GLuint {
				const auto relative = std::filesystem::path(simple_fs::utf8_to_native(reference));
				if(relative.filename() != relative || relative.extension() != L".dds") return 0;
				const auto path = catalog.asset(info.asset_path.parent_path() / relative);
				if(path.empty()) return 0;
				const auto known = std::find_if(textures.begin(), textures.end(), [&](auto const& texture) { return texture.first == path; });
				if(known != textures.end()) return known->second;
				const auto texture = load_texture(path);
				textures.emplace_back(path, texture);
				return texture;
			};
			auto& part = (target ? *target : model.parts[lod]).emplace_back();
			part.texture = material_texture(source.diffuse);
			if(!part.texture) throw std::runtime_error("Unresolved PDX diffuse texture: " + source.diffuse);
			part.normal = material_texture(source.normal);
			part.specular = material_texture(source.specular);
			part.country_colors = source.shader.starts_with("PdxMeshColor");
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
			glVertexAttribPointer(7, 4, GL_FLOAT, GL_FALSE, sizeof(model_instance), reinterpret_cast<void*>(offsetof(model_instance, foliage_site)));
			glVertexAttribPointer(10, 1, GL_FLOAT, GL_FALSE, sizeof(model_instance), reinterpret_cast<void*>(offsetof(model_instance, blend)));
			for(GLuint attrib = 0; attrib < 8; ++attrib) glEnableVertexAttribArray(attrib);
			glEnableVertexAttribArray(10);
			glVertexAttribDivisor(3, 1);
			glVertexAttribDivisor(6, 1);
			glVertexAttribDivisor(7, 1);
			glVertexAttribDivisor(10, 1);
			// The next pose's position and normal (attributes 8, 9): the part's own until a clip links its frames below.
			glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
			glVertexAttribPointer(8, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), nullptr);
			glVertexAttribPointer(9, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, normal)));
			glEnableVertexAttribArray(8);
			glEnableVertexAttribArray(9);
			glGenBuffers(1, &part.ebo);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, source.triangles.size() * sizeof(uint32_t), source.triangles.data(), GL_STATIC_DRAW);
			part.index_count = GLsizei(source.triangles.size());
		}
		};
		create_parts(parts, nullptr);
		model.frames.resize(poses.size());
		for(size_t k = 0; k < poses.size(); ++k) create_parts(poses[k], &model.frames[k]);
		// Each baked pose reads the clip's next one (wrapping at the clip's end) as attributes 8 and 9 to blend toward.
		for(auto const& range : model.clip_ranges)
			for(size_t k = 0; k < range.count; ++k) {
				auto& here = model.frames[range.first + k];
				auto const& next = model.frames[range.first + (k + 1) % range.count];
				if(here.size() != next.size()) continue;
				for(size_t j = 0; j < here.size(); ++j) {
					glBindVertexArray(here[j].vao);
					glBindBuffer(GL_ARRAY_BUFFER, next[j].vbo);
					glVertexAttribPointer(8, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), nullptr);
					glVertexAttribPointer(9, 3, GL_FLOAT, GL_FALSE, sizeof(pdx_vertex), reinterpret_cast<void*>(offsetof(pdx_vertex, normal)));
				}
			}
		glBindVertexArray(0);
		model.frame_placements.resize(model.frames.size());
		if(std::ranges::all_of(model.parts, [](auto const& level) { return level.empty(); }))
			throw std::runtime_error("No preview-compatible mesh levels");
	}

public:
	static constexpr float minimum_zoom = 19.f;

	void release() {
		for(auto& model : meshes) for(auto& level : model.parts) for(auto& part : level) {
			glDeleteBuffers(1, &part.ebo);
			glDeleteBuffers(1, &part.vbo);
			glDeleteVertexArrays(1, &part.vao);
		}
		for(auto const& item : textures) glDeleteTextures(1, &item.second);
		glDeleteBuffers(1, &instances);
		if(flag_atlas) glDeleteTextures(1, &flag_atlas);
		glDeleteProgram(program);
	}
	preview_foliage_draw const& foliage_stats() const { return last_foliage; }
	unsigned ground_object_count() const { return last_ground_objects; }
	void clear_draw_stats() { last_foliage = {}; last_ground_objects = 0; }
	bool ready(unsigned model) const { return model < meshes.size() && meshes[model].valid; }
	void set_unit_colors(std::vector<preview_country> const& countries) {
		std::vector<float> texels(countries.size() * 3 * 4, 1.f);
		for(size_t c = 0; c < countries.size(); ++c)
			for(size_t k = 0; k < 3; ++k) {
				auto* t = &texels[(k * countries.size() + c) * 4];
				t[0] = countries[c].unit_colors[k].r; t[1] = countries[c].unit_colors[k].g; t[2] = countries[c].unit_colors[k].b;
			}
		if(!unit_colors) glGenTextures(1, &unit_colors);
		glBindTexture(GL_TEXTURE_2D, unit_colors);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, GLsizei(countries.size()), 3, 0, GL_RGBA, GL_FLOAT, texels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	}
	void set_flags(GLuint atlas, std::vector<glm::vec4> cells) {
		if(flag_atlas) glDeleteTextures(1, &flag_atlas);
		flag_atlas = atlas;
		flag_cells = std::move(cells);
	}
	std::string const& error(unsigned model) const { return meshes.at(model).error; }

	void initialize(size_t count, preview_lighting const& lighting) {
		if(!count) return;
		meshes.resize(count);
		constexpr char vertex[] = R"GLSL(
layout(location=0) in vec3 pose_position;
layout(location=1) in vec3 pose_normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 placement;
layout(location=4) in vec2 tint_uv;
layout(location=5) in vec4 tangent;
layout(location=6) in float elevation;
layout(location=7) in vec4 foliage_site;
layout(location=8) in vec3 next_position;
layout(location=9) in vec3 next_normal;
layout(location=10) in float pose_blend;
uniform vec2 viewport;
uniform vec2 map_size;
uniform int alpha_cutout;
uniform bool shadow_pass;
uniform vec2 shadow_offset; // ground offset per unit of height (east, south)
uniform vec2 shadow_jitter; // model units, for the soft shadow's samples
out vec2 uv_out;
out float model_x;
out vec2 tint_out;
out vec3 normal_out;
out vec4 tangent_out;
out vec3 light_view;
out vec2 geography_uv;
out vec2 flag_uv;
vec3 position, normal;
void main() {
	position = mix(pose_position, next_position, pose_blend);
	normal = mix(pose_normal, next_normal, pose_blend);
	flag_uv = foliage_site.xy + tint_uv * foliage_site.z;
	float c = cos(placement.w), s = sin(placement.w);
	mat2 facing = mat2(c, s, -s, c);
	vec2 plane = facing * vec2(position.x, -position.z);
	float variation = tint_uv.x + placement.w / 6.2831853;
	float height = position.y;
	if(alpha_cutout != 0) height = position.y * mix(.75, 1.25, fract(variation)) + dot(plane, foliage_site.zw);
	// Ground shadow: each point is projected along the sun direction onto the ground just under the model.
	model_x = position.x;
	if(shadow_pass) {
		plane += height * shadow_offset + shadow_jitter;
		height = .02;
	}
	vec3 world = vec3(placement.xy + placement.z * plane, elevation + placement.z * height);
	geography_uv = foliage_site.xy + plane / map_size;
	if(camera_perspective) {
		gl_Position = project_map_point(world.xy, world.z);
		light_view = camera_eye - world;
	} else {
		vec2 spot = placement.xy + placement.z * vec2(plane.x, .82 * plane.y - .57 * height);
		float depth_hint = placement.y + placement.z * (.57 * plane.y + .82 * height);
		float depth = clamp(.87 - depth_hint * 1.7 / viewport.y, -.98, .98);
		gl_Position = vec4(spot.x * 2.0 / viewport.x - 1.0, 1.0 - spot.y * 2.0 / viewport.y, depth, 1.0);
		light_view = vec3(0.0, .57, .82);
	}
	vec2 rotated_normal = facing * vec2(normal.x, -normal.z);
	vec2 rotated_tangent = facing * vec2(tangent.x, -tangent.z);
	normal_out = vec3(rotated_normal.x, normal.y, -rotated_normal.y);
	tangent_out = vec4(rotated_tangent.x, tangent.y, -rotated_tangent.y, tangent.w);
	tint_out = vec2(variation, tint_uv.y);
	uv_out = uv;
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
uniform sampler2D diffuse;
uniform int alpha_cutout;
uniform bool alpha_test;
uniform sampler2D normal_map;
uniform sampler2D specular_map;
uniform sampler2D foliage_tint;
uniform sampler2D foliage_geography;
uniform sampler2D foliage_season;
uniform float season_column;
uniform bool use_foliage_geography;
uniform bool use_foliage_season;
uniform bool use_normal_map;
uniform bool use_specular_map;
uniform bool use_foliage_tint;
uniform bool use_flag_atlas;
uniform sampler2D flag_atlas;
uniform bool use_unit_colors;
uniform sampler2D unit_colors;
uniform bool shadow_pass;
uniform bool shadow_cloth_only;
uniform float shadow_alpha;
in float model_x;
in vec2 flag_uv;
in vec2 uv_out;
in vec2 tint_out;
in vec3 normal_out;
in vec4 tangent_out;
in vec3 light_view;
in vec2 geography_uv;
out vec4 frag_color;
void main() {
	// EU4 multiplies shadowed ground by 0.3 (border.shader's 0.7 shadow weight; the flag shadows in a live view of
	// Aragon fell to about 0.25-0.3 of the land's luma). Its soft shadow map loses the thin pole, so only the cloth
	// (beyond the pole's 0.35-unit radius) casts one here.
	if(shadow_pass) {
		if(shadow_cloth_only && model_x < .4) discard;
		frag_color = vec4(0.0, 0.0, 0.0, shadow_alpha);
		return;
	}
	bool foliage = alpha_cutout != 0;
	float mip_bias = foliage ? -1.0 : 0.0;
	vec4 texture_color = texture(diffuse, uv_out, mip_bias);
	if((foliage || alpha_test) && texture_color.a < .5) discard;
	// pdxmesh.shader PdxMeshTextureAtlas: colour = lerp(diffuse, flag * diffuse, diffuse.a).
	if(use_flag_atlas) texture_color.rgb = mix(texture_color.rgb, texture(flag_atlas, flag_uv).rgb * texture_color.rgb, texture_color.a);
	// pdxmesh.shader PixelPdxMeshColor: the specular texture's r, g, b mask the owner's primary, secondary and tertiary
	// colours (the country index arrives in flag_uv.x).
	if(use_unit_colors) {
		vec3 mask = texture(specular_map, uv_out).rgb;
		int owner = int(flag_uv.x + .5);
		for(int k = 0; k < 3; ++k) {
			vec3 tint = texelFetch(unit_colors, ivec2(owner, k), 0).rgb;
			texture_color.rgb = mix(texture_color.rgb, texture_color.rgb * (mask[k] * tint), mask[k]);
		}
	}
	vec3 normal = length(normal_out) > .01 ? normalize(normal_out) : vec3(0.0, 1.0, 0.0);
	if(use_normal_map && length(tangent_out.xyz) > .01)
		normal = scene_mesh_normal(normal, tangent_out, texture(normal_map, uv_out, mip_bias).rgb, foliage);
	if(foliage) {
		if(use_foliage_tint)
			texture_color.rgb += .5 * scene_overlay_delta(texture_color.rgb, textureLod(foliage_tint, tint_out, 0.0).rgb);
		if(use_foliage_geography)
			texture_color.rgb += .25 * scene_overlay_delta(texture_color.rgb,
				seasonal_tint(foliage_geography, geography_uv, dFdx(geography_uv), dFdy(geography_uv)));
		if(use_foliage_season) {
			float northern = clamp((.5 - geography_uv.y) * 2.5, 0.0, 1.0);
			vec2 at = vec2((season_column + .5) / 8.0, tint_out.y);
			texture_color.rgb += (textureLod(foliage_season, at, 0.0).rgb - .5) * northern;
		}
		if(winter_snow > 0.0) texture_color.rgb = snow_foliage(texture_color.rgb, normal, geography_uv);
	}
	float gloss = 0.0;
	if(!foliage && use_specular_map) {
		float intensity = mesh_reflectivity(texture(specular_map, uv_out), foliage);
		gloss = min(1.0, 2.0 * scene_highlight(normal, normalize(camera_to_lighting_axes(light_view)), 10.0)) * intensity;
	}
	vec3 lit = texture_color.rgb * scene_diffuse(normal, object_light);
	frag_color = vec4(clamp(lit + gloss, 0.0, 1.0), 1.0);
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + vertex,
			std::string(preview_lighting_glsl) + preview_season_glsl + fragment);
		lighting.bind(program);
		configure_preview_season_samplers(program);
		viewport_loc = glGetUniformLocation(program, "viewport");
		diffuse_loc = glGetUniformLocation(program, "diffuse");
		cutout_loc = glGetUniformLocation(program, "alpha_cutout");
		normal_map_loc = glGetUniformLocation(program, "normal_map");
		specular_map_loc = glGetUniformLocation(program, "specular_map");
		tint_map_loc = glGetUniformLocation(program, "foliage_tint");
		has_normal_loc = glGetUniformLocation(program, "use_normal_map");
		has_specular_loc = glGetUniformLocation(program, "use_specular_map");
		has_tint_loc = glGetUniformLocation(program, "use_foliage_tint");
		geography_loc = glGetUniformLocation(program, "foliage_geography");
		geography_enabled_loc = glGetUniformLocation(program, "use_foliage_geography");
		season_loc = glGetUniformLocation(program, "foliage_season");
		season_enabled_loc = glGetUniformLocation(program, "use_foliage_season");
		column_loc = glGetUniformLocation(program, "season_column");
		glGenBuffers(1, &instances);
	}

	template<class Anchor, class Slope, class Texture>
	unsigned draw(preview_catalog const& catalog, Anchor place, Slope slope, Texture load_texture,
			preview_camera const& view, preview_mesh_scene const& scene) {
		if(!program) return 0;
		unsigned submissions = 0;
		// Keep map material slots live for subsequent renderer diagnostics and passes.
		glActiveTexture(GL_TEXTURE0 + material_unit);
		const float scale_factor = view.perspective ? 1.f : view.pixels_per_texel;
		for(auto& model : meshes) {
			for(auto& level : model.placements) level.clear();
			for(auto& frame : model.frame_placements) frame.clear();
		}
		const auto ensure = [&](unsigned index) -> draw_model& {
			auto& model = meshes[index];
			if(!model.requested) {
				model.requested = true;
				try {
					upload(model, catalog.models[index], catalog, load_texture);
					model.valid = true;
				} catch(std::runtime_error const& error) {
					model.error = error.what();
				}
			}
			return model;
		};
		// An animated model's instance goes to the frame of `clip_name` it shows now, from its own phase.
		const auto place_animated = [&](draw_model& model, std::string_view clip_name, float phase, model_instance const& instance) {
			const auto* c = model.clip(clip_name);
			if(!c || !c->count) return;
			const float at = scene.time * c->fps + phase * float(c->count);
			const auto frame = c->first + unsigned(std::floor(at)) % c->count;
			auto blended = instance;
			blended.blend = at - std::floor(at);
			model.frame_placements[frame].push_back(blended);
		};
		if(scene.sites) for(auto const& site : catalog.sites) {
			if(site.model >= meshes.size()) continue;
			const bool flag_item = site.type == preview_site_type::flag || site.type == preview_site_type::crown;
			if((scene.flag_pass == 1 && flag_item) || (scene.flag_pass == 2 && !flag_item)) continue;
			glm::vec4 cell{};
			if(site.type == preview_site_type::flag) {
				if(!flag_atlas || site.level >= flag_cells.size() || flag_cells[site.level].w == 0.f) continue;
				cell = flag_cells[site.level];
			}
			auto at = site.position;
			if(site.type == preview_site_type::fort) at.y = std::max(0.f, at.y - 4.f / view.size.y);
			const auto point = place(at, 80);
			if(!point) continue;
			const auto scale = catalog.models[site.model].scale * scale_factor;
			auto& model = ensure(site.model);
			if(!model.valid) continue;
			const model_instance instance{{point->x, point->y, scale, site.rotation}, point->z, cell};
			if(!model.frames.empty()) {
				// Each flag waves through the idle clip from its own phase.
				const float phase = float((site.original_id * 2654435761u) >> 8 & 0xffffu) / 65536.f;
				place_animated(model, "idle", phase, instance);
			} else model.placements[0].push_back(instance);
		}
		// Armies: their owner's unit model at the province's army position, or on the way to the next province, playing
		// the clip for what they are doing and facing where they are going.
		const auto army_slots = scene.sites && scene.flag_pass != 2 ? preview_army_slots(catalog) : std::vector<uint8_t>{};
		if(scene.sites && scene.flag_pass != 2) for(size_t a = 0; a < catalog.armies.size(); ++a) {
			auto const& army = catalog.armies[a];
			if(army.units.empty() || army.owner >= catalog.country_army_model.size()) continue;
			if(scene.army_hidden && scene.army_hidden(army.location)) continue;
			// Armies show their owner's infantry; fleets their first (strongest) ship's model.
			const auto index = army.navy ? (army.units.front().type < catalog.unit_type_model.size() ?
				catalog.unit_type_model[army.units.front().type] : UINT_MAX) : catalog.country_army_model[army.owner];
			if(index >= meshes.size() || army.location >= catalog.army_positions.size()) continue;
			const auto home = preview_army_anchor(catalog, army, army.location);
			const size_t ai = size_t(&army - catalog.armies.data());
			glm::vec2 at = ai < scene.army_at.size() && scene.army_at[ai].x >= 0.f ? scene.army_at[ai] : home;
			float yaw = 0.f;
			// Facing: toward its province while the model still walks there, else toward the next one on its path.
			glm::vec2 toward = home - at;
			toward.x = glm::mod(toward.x + .5f, 1.f) - .5f;
			if(glm::dot(toward * view.size, toward * view.size) < 1e-4f && !army.path.empty() && army.path.front() < catalog.army_positions.size())
				toward = preview_army_anchor(catalog, army, army.path.front()) - home;
			if(const auto d = toward * view.size; glm::dot(d, d) > 1e-6f) yaw = std::atan2(d.x, -d.y);
			// In battle the two sides stand apart and face each other: the attacker west of the army position, the
			// defender east (EU4 places them on a battle line; Mercator uses the east-west axis).
			if(army.state == preview_army::activity::fighting && army.battle < catalog.battles.size() && at.x >= 0.f) {
				auto const& attackers = catalog.battles[army.battle].attacker.armies;
				const bool attacker = std::ranges::find(attackers, unsigned(a)) != attackers.end();
				at.x += (attacker ? -1.4f : 1.4f) / view.size.x;
				yaw = attacker ? 1.5707963f : -1.5707963f;
			} else if(a < army_slots.size() && army_slots[a] && at.x >= 0.f) at.x += army_slots[a] * preview_army_slot_texels / view.size.x;
			// The unit meshes, land and naval, face down their -z axis, where the yaw above turns +z along the march: without
			// the half turn armies walked and fleets sailed backwards (both reported in the live game, 2026-12-16). EU4's
			// trade boats take the same half turn (FUN_1413f7ee0: atan2 of the step plus pi).
			yaw += 3.14159265f;
			if(at.x < 0.f) continue;
			const auto point = place(at, 80);
			if(!point) continue;
			auto& model = ensure(index);
			if(!model.valid) continue;
			// Measured against the live game (3440x1440, the Armée royale at Paris): EU4's soldier stands about 3.9 times the
			// height of the province name's letters, Mercator's was 3.3 at the bindings' 0.5 scale, while the selection rings
			// agreed within 6%. Units are drawn 1.2 times larger to match; the cause is not in the installed files.
			const auto scale = catalog.models[index].scale * scale_factor * (army.navy ? 1.f : 1.2f);
			const model_instance instance{{point->x, point->y, scale, yaw}, point->z, {float(army.owner), 0.f, 0.f, 0.f}};
			// The selection ring lies on the ground under the selected army or fleet.
			if(std::ranges::find(scene.selected_armies, int(a)) != scene.selected_armies.end())
				if(const auto ring = catalog.selection_models[army.navy ? 1 : 0]; ring < meshes.size())
					if(auto& ring_model = ensure(ring); ring_model.valid)
						// It turns through its idle clip (selection_idle.anim), as EU4's selection entity plays it.
						place_animated(ring_model, "idle", 0.f, {{point->x, point->y, catalog.models[ring].scale * scale_factor, 0.f}, point->z});
			static constexpr std::array<std::string_view, 4> clips{"idle", "walk", "attack", "retreat"};
			place_animated(model, clips[size_t(army.state)], float((a * 2654435761u) >> 8 & 0xffffu) / 65536.f, instance);
		}
		// Trade boats: their idle clip, each from its own phase; the boat's sail samples its flag (PdxMeshTextureAtlas).
		if(scene.flag_pass != 2) for(size_t b = 0; b < scene.trade_boats.size(); ++b) {
			auto const& boat = scene.trade_boats[b];
			if(boat.model >= meshes.size()) continue;
			const auto point = place(boat.uv, 80);
			if(!point) continue;
			auto& model = ensure(boat.model);
			if(!model.valid) continue;
			glm::vec4 cell{};
			if(boat.model == catalog.trade_boat_models[0]) {
				if(!flag_atlas || boat.country >= flag_cells.size() || flag_cells[boat.country].w == 0.f) continue;
				cell = flag_cells[boat.country];
			}
			const model_instance instance{{point->x, point->y, catalog.models[boat.model].scale * scale_factor, boat.yaw}, point->z, cell};
			if(!model.frames.empty()) place_animated(model, "idle", float((b * 2654435761u) >> 8 & 0xffffu) / 65536.f, instance);
			else model.placements[0].push_back(instance);
		}
		if(scene.ground_objects && scene.flag_pass != 2) for(auto const& item : catalog.ground_objects) {
			const auto point = place(item.position, 120);
			if(!point) continue;
			auto& model = ensure(item.model);
			if(!model.valid) continue;
			const auto scale = item.scale * catalog.models[item.model].scale * scale_factor;
			const auto lift = view.perspective ? item.lift : 0.f;
			model.placements[0].push_back({{point->x, point->y, scale, item.yaw}, point->z + lift});
			++last_ground_objects;
		}
		if(scene.foliage && scene.flag_pass != 2) {
			const auto low = scene.center + scene.bounds[0] / view.size;
			const auto high = scene.center + scene.bounds[1] / view.size;
			last_foliage.candidates = catalog.foliage_tiles.visit(catalog.foliage, low, high, [&](auto const& tree) {
				if(!scene.all_foliage && !tree.unpainted) return;
				const auto point = place(tree.position, 60);
				if(!point) return;
				const float w = view.perspective ? (view.clip * glm::vec4(*point, 1.f)).w : 1.f;
				const float diameter = 8.f * view.pixels_per_texel / std::max(.01f, w);
				if(diameter < .85f) return;
				auto& model = ensure(tree.model);
				if(!model.valid) return;
				const auto lod = model.available_lod(scene.finest_foliage ? 0 : preview_foliage_lod_for(diameter));
				const auto gradient = slope(tree.position);
				model.placements[lod].push_back({{point->x, point->y, scale_factor, tree.rotation}, point->z,
					{tree.position.x, tree.position.y, gradient.x, gradient.y}});
				++last_foliage.instances;
				++last_foliage.lod[lod];
			});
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
		glUniform1i(diffuse_loc, material_unit);
		glUniform1i(normal_map_loc, material_unit + 1);
		glUniform1i(specular_map_loc, material_unit + 2);
		glUniform1i(tint_map_loc, material_unit + 3);
		glUniform1i(geography_loc, material_unit + 4);
		glUniform1i(season_loc, material_unit + 5);
		glUniform1i(has_tint_loc, scene.tint != 0);
		glUniform1i(geography_enabled_loc, scene.geographic != 0);
		glUniform1i(season_enabled_loc, scene.seasonal != 0);
		glUniform1f(column_loc, scene.season_column);
		glUniform1f(glGetUniformLocation(program, "season_mix"), scene.season_mix);
		glUniform1f(glGetUniformLocation(program, "winter_snow"), scene.winter_snow);
		glUniform2fv(glGetUniformLocation(program, "map_size"), 1, &view.size.x);
		// EU4's flag shadows fall north-north-west: in the live Aragon view the cloth's shadow lay about 0.37 of its
		// height west and 0.82 north of it (allowing for the camera's foreshortening), steeper and further north than the
		// lighting sun. This is the shadow camera's direction, measured, not derived.
		glUniform2f(glGetUniformLocation(program, "shadow_offset"), -.37f, -.82f);
		const auto shadow_loc = glGetUniformLocation(program, "shadow_pass");
		glUniform1i(shadow_loc, 0);
		glActiveTexture(GL_TEXTURE0 + material_unit + 3);
		glBindTexture(GL_TEXTURE_2D, scene.tint);
		glActiveTexture(GL_TEXTURE0 + material_unit + 4);
		glBindTexture(GL_TEXTURE_2D, scene.geographic);
		glActiveTexture(GL_TEXTURE0 + material_unit + 5);
		glBindTexture(GL_TEXTURE_2D, scene.seasonal);
		glActiveTexture(GL_TEXTURE0 + material_unit + 6);
		glBindTexture(GL_TEXTURE_2D, flag_atlas);
		glUniform1i(glGetUniformLocation(program, "flag_atlas"), material_unit + 6);
		const auto flag_loc = glGetUniformLocation(program, "use_flag_atlas");
		glActiveTexture(GL_TEXTURE0 + material_unit + 7);
		glBindTexture(GL_TEXTURE_2D, unit_colors);
		glUniform1i(glGetUniformLocation(program, "unit_colors"), material_unit + 7);
		const auto unit_colors_loc = glGetUniformLocation(program, "use_unit_colors");
		for(unsigned i = 0; i < meshes.size(); ++i) {
			auto& model = meshes[i];
			if(!model.valid) continue;
			const auto foliage = catalog.models[i].cutout;
			glUniform1i(cutout_loc, foliage);
			glUniform1i(glGetUniformLocation(program, "alpha_test"), catalog.models[i].alpha_test);
			glUniform1i(flag_loc, flag_atlas && (i == catalog.flag_model || i == catalog.trade_boat_models[0]));
			for(unsigned lod = 0; lod < model.placements.size(); ++lod) {
				const auto& placement = model.placements[lod];
				if(placement.empty()) continue;
				glBindBuffer(GL_ARRAY_BUFFER, instances);
				glBufferData(GL_ARRAY_BUFFER, placement.size() * sizeof(model_instance), placement.data(), GL_STREAM_DRAW);
				for(auto const& part : model.parts[lod]) {
					glBindVertexArray(part.vao);
					glActiveTexture(GL_TEXTURE0 + material_unit + 1);
					glBindTexture(GL_TEXTURE_2D, part.normal);
					glActiveTexture(GL_TEXTURE0 + material_unit + 2);
					glBindTexture(GL_TEXTURE_2D, part.specular);
					glActiveTexture(GL_TEXTURE0 + material_unit);
					glBindTexture(GL_TEXTURE_2D, part.texture);
					glUniform1i(has_normal_loc, part.normal != 0);
					glUniform1i(has_specular_loc, part.specular != 0);
						glUniform1i(unit_colors_loc, unit_colors && part.country_colors);
					glDrawElementsInstanced(GL_TRIANGLES, part.index_count, GL_UNSIGNED_INT, nullptr, GLsizei(placement.size()));
					if(foliage) last_foliage.triangles += uint64_t(part.index_count / 3) * placement.size();
					++submissions;
				}
			}
			if(!model.frames.empty()) {
				// The shadow first (blended, no depth writes), then the model itself.
				// Only the flag cloth (one layer, measured against EU4) casts this shadow: on layered models (soldiers, sails)
				// the blended samples stack into solid black.
				for(const bool shadow : {true, false}) {
					if(shadow && (i != catalog.flag_model || !scene.shadows)) continue;
					glUniform1i(shadow_loc, shadow);
					glUniform1i(glGetUniformLocation(program, "shadow_cloth_only"), i == catalog.flag_model);
					if(shadow) {
						glEnable(GL_BLEND);
						glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
						glDepthMask(GL_FALSE);
						glDisable(GL_DEPTH_TEST); // lies on the ground; relief would otherwise hide it
					}
					// EU4's shadow is soft (its edge spreads over about 0.25 texels): four samples offset half a model unit,
					// each 0.26 opaque, so where all overlap the ground falls to 0.3 (1 - 0.74^4).
					constexpr std::array<glm::vec2, 4> jitter{{{.5f, 0.f}, {-.5f, 0.f}, {0.f, .5f}, {0.f, -.5f}}};
					glUniform1f(glGetUniformLocation(program, "shadow_alpha"), .26f);
					for(unsigned sample = 0; sample < (shadow ? 4u : 1u); ++sample) {
					const auto offset = shadow ? jitter[sample] : glm::vec2(0.f);
					glUniform2f(glGetUniformLocation(program, "shadow_jitter"), offset.x, offset.y);
					for(size_t f = 0; f < model.frames.size(); ++f) {
						const auto& placement = model.frame_placements[f];
						if(placement.empty()) continue;
						glBindBuffer(GL_ARRAY_BUFFER, instances);
						glBufferData(GL_ARRAY_BUFFER, placement.size() * sizeof(model_instance), placement.data(), GL_STREAM_DRAW);
						for(auto const& part : model.frames[f]) {
							glBindVertexArray(part.vao);
							glActiveTexture(GL_TEXTURE0 + material_unit + 1);
							glBindTexture(GL_TEXTURE_2D, part.normal);
							glActiveTexture(GL_TEXTURE0 + material_unit + 2);
							glBindTexture(GL_TEXTURE_2D, part.specular);
							glActiveTexture(GL_TEXTURE0 + material_unit);
							glBindTexture(GL_TEXTURE_2D, part.texture);
							glUniform1i(has_normal_loc, part.normal != 0);
							glUniform1i(has_specular_loc, part.specular != 0);
						glUniform1i(unit_colors_loc, unit_colors && part.country_colors);
							glDrawElementsInstanced(GL_TRIANGLES, part.index_count, GL_UNSIGNED_INT, nullptr, GLsizei(placement.size()));
							++submissions;
						}
					}
					}
					if(shadow) {
						glDisable(GL_BLEND);
						glDepthMask(GL_TRUE);
						glEnable(GL_DEPTH_TEST);
					}
				}
				glUniform1i(shadow_loc, 0);
			}
		}
		glDisable(GL_DEPTH_TEST);
		return submissions;
	}
};
}
}
