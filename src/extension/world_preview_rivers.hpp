#pragma once

namespace extension {
namespace {
constexpr uint16_t preview_unvisited_river = UINT16_MAX;

template<class Visit>
void visit_river_neighbors(std::vector<uint8_t> const& raster, unsigned width, unsigned height,
		unsigned x, unsigned y, Visit&& visit) {
	const auto index = [&](int dx, int dy) {
		const auto wrapped = unsigned(int(x) + dx + int(width)) % width;
		return unsigned(int(y) + dy) * width + wrapped;
	};
	for(int dy : {-1, 0, 1}) {
		const int row = int(y) + dy;
		if(row < 0 || row >= int(height)) continue;
		for(int dx : {-1, 0, 1}) {
			if(!dx && !dy) continue;
			const auto next = index(dx, dy);
			if(raster[next] > 11 || (dx && dy && (raster[index(dx, 0)] <= 11 || raster[index(0, dy)] <= 11))) continue;
			visit(dx, dy, next);
		}
	}
}

// Store longitudinal UV distance in quarter-texel units. Source markers seed the channels.
// Source-less components use their first raster cell so the result is deterministic.
std::vector<uint16_t> trace_river_distances(std::vector<uint8_t> const& raster, unsigned width, unsigned height) {
	std::vector<uint16_t> distances(size_t(width) * height, preview_unvisited_river);
	std::vector<unsigned> pending;
	const auto drain = [&] {
		for(size_t cursor = 0; cursor < pending.size(); ++cursor) {
			const auto cell = pending[cursor];
			visit_river_neighbors(raster, width, height, cell % width, cell / width, [&](int dx, int dy, unsigned next) {
				if(distances[next] != preview_unvisited_river) return;
				const auto length = dx && dy ? 6u : 4u;
				distances[next] = uint16_t(std::min(unsigned(distances[cell]) + length, unsigned(preview_unvisited_river) - 1u));
				pending.push_back(next);
			});
		}
		pending.clear();
	};
	for(unsigned i = 0; i < distances.size(); ++i) if(raster[i] == 0) {
		distances[i] = 0;
		pending.push_back(i);
	}
	drain();
	for(unsigned i = 0; i < distances.size(); ++i) if(raster[i] <= 11 && distances[i] == preview_unvisited_river) {
		distances[i] = 0;
		pending.push_back(i);
		drain();
	}
	return distances;
}

struct preview_river_material {
	enum texture : unsigned { bottom, surface, bottom_normal, surface_normal, count };
	static constexpr GLint first_unit = 32;
	static constexpr std::array names{"river_bottom", "river_surface", "river_bottom_normal", "river_surface_normal"};
	std::array<GLuint, count> textures{};
	bool visible = true;
	// In the registered live Baltic view EU4's textured rivers were about 1.4x brighter than its river shader
	// predicts from the installed textures and lighting constants. The cause is unidentified; one gain is used at
	// every zoom because EU4 draws rivers with one shader. MERCATOR_RIVER_GAIN overrides it for studies.
	float gain = 1.4f;

	bool ready() const {
		return std::all_of(textures.begin(), textures.end(), [](GLuint id) { return id != 0; });
	}
	void release() { glDeleteTextures(GLsizei(textures.size()), textures.data()); }
};

constexpr char preview_river_glsl[] = R"GLSL(
uniform sampler2D river_ground_normal;
uniform sampler2D river_bottom;
uniform sampler2D river_surface;
uniform sampler2D river_bottom_normal;
uniform sampler2D river_surface_normal;
uniform sampler2D river_geographic_tint;
uniform sampler2D river_geographic_tint_second;
uniform float river_tint_mix;
uniform float river_time;
uniform float river_gain;
uniform vec3 river_look;
uniform vec3 river_eye;
uniform bool river_perspective;
uniform vec2 map_center;
uniform vec2 map_size;
flat in vec4 river_endpoints;
flat in vec2 river_distance;
flat in float river_height;
flat in vec4 river_flow_tangents;

vec3 river_normal(vec3 encoded) {
	vec3 normal = 2.0 * encoded - 1.0;
	return dot(normal, normal) > .00001 ? normalize(normal) : vec3(0.0, 0.0, 1.0);
}

vec4 shade_river_material(vec2 line_pos, float line_length, float line_width) {
	// Past a segment's end (where it overlaps the next) the coordinates extrapolate rather than clamp, so the
	// texture continues instead of smearing into a streak at every joint.
	float reach = line_pos.x / max(line_length, .001);
	float along = clamp(reach, 0.0, 1.0);
	vec2 map_point = mix(river_endpoints.xy, river_endpoints.zw, reach);
	float flow_sign = river_distance.y >= river_distance.x ? 1.0 : -1.0;
	vec2 direction = flow_sign * normalize(river_endpoints.zw - river_endpoints.xy);
	vec2 blended = mix(river_flow_tangents.xy, river_flow_tangents.zw, along);
	if(dot(blended, blended) > .01) direction = normalize(blended);
	direction *= vec2(1.0, -1.0);
	float across = clamp(.5 - flow_sign * line_pos.y / (2.0 * max(line_width, .1)), 0.0, 1.0);
	vec2 bed_uv = vec2(.05 * mix(river_distance.x, river_distance.y, reach), across);
	float travel = -.05 * river_time;
	vec4 surface = texture(river_surface, bed_uv + vec2(travel, 0.0));
	vec3 ripple_a = river_normal(texture(river_surface_normal, bed_uv + vec2(travel, .2 * river_time)).rgb);
	vec3 ripple_b = river_normal(texture(river_surface_normal, bed_uv + vec2(.9 * travel, -.1 * river_time)).rgb);
	vec3 geographic = geographic_normal(texture(river_ground_normal, map_point / map_size).rgb);
	vec3 tangent = vec3(direction.x, 0.0, direction.y);
	vec3 transverse = cross(tangent, geographic);
	if(dot(transverse, transverse) < .00001) transverse = vec3(-direction.y, 0.0, direction.x);
	transverse = normalize(transverse);
	mat3 river_axes = mat3(cross(geographic, transverse), transverse, geographic);
	vec3 ripple = river_axes * normalize(ripple_a + ripple_b + vec3(0.0, 0.0, .00001));
	vec3 ray = refract(river_look, ripple, .66);
	vec2 refract_uv = vec2(dot(ray, tangent), dot(ray, transverse));
	vec3 bed = texture(river_bottom, bed_uv + .05 * refract_uv).rgb;
	float alpha = texture(river_bottom, bed_uv).a;
	vec2 map_uv = map_point / map_size;
	vec3 tint = mix(texture(river_geographic_tint, map_uv).rgb,
		texture(river_geographic_tint_second, map_uv).rgb, river_tint_mix);
	bed += .5 * scene_overlay_delta(bed, tint);
	vec3 bed_normal = river_axes * river_normal(texture(river_bottom_normal, bed_uv).rgb);
	vec3 color = river_gain * mix(bed, surface.rgb, .8 * surface.a) * scene_diffuse(bed_normal, object_light);
	vec3 point = camera_to_lighting_axes(vec3(map_point - map_center, river_height));
	vec3 eye = river_perspective ? normalize(river_eye - point) : -river_look;
	float glint = .25 * scene_highlight(ripple, eye, 70.0) * surface.a * (1.0 - abs(2.0 * across - 1.0));
	return vec4(clamp(color + glint, 0.0, 1.0), alpha);
}
)GLSL";
}
}
