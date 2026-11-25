#pragma once

namespace extension {
namespace {
constexpr char preview_visibility_fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform usampler2D visibility;

void main() {
	vec2 uv = vec2(tex_coord.x, 1.0 - tex_coord.y);
	ivec2 size = textureSize(province_raster, 0);
	ivec2 p = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
	ivec2 bytes = ivec2(round(texelFetch(province_raster, p, 0).rg * 255.0));
	uint state = texelFetch(visibility, bytes, 0).r;
	if(state == 0u) discard;
	frag_color = state == 1u ? vec4(.083, .100, .132, .53) : vec4(.129, .149, .169, 1.0);
}
)GLSL";

constexpr char preview_map_fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform sampler2D political_palette;
uniform sampler2D terrain_color;
uniform sampler2D water_color;
uniform sampler2D bathymetry;
uniform sampler2D waves;
uniform sampler2D wave_noise;
uniform samplerCube water_reflections;
uniform bool reflect_water;
uniform bool water_surface;
uniform float coast_height;
uniform float wave_time;
uniform sampler2D world_normal;
uniform usampler2D terrain_index;
uniform sampler2D diffuse_tiles;
uniform sampler2D normal_tiles;
uniform bool world_light;
uniform bool terrain_tiles_enabled;
uniform vec3 water_tint;
uniform float water_shade;
uniform float terrain_mix;
uniform float texels_per_pixel;
uniform int selected;
uniform int first_water;
uniform float zoom;

int read_id(ivec2 p, ivec2 size) {
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	ivec2 bytes = ivec2(round(texelFetch(province_raster, p, 0).rg * 255.0));
	return bytes.x + 256 * bytes.y;
}
bool is_water(int id) {
	return first_water > 0 && id >= first_water;
}
uint tile_at(ivec2 p, ivec2 size) {
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	return texelFetch(terrain_index, p, 0).r;
}
void tile_material(uint tile, vec2 repeat_uv, float lod, vec3 tint, out vec3 color, out vec2 slope) {
	color = tint;
	slope = vec2(0.0);
	if(tile == 16u) color = mix(tint, vec3(.88, .87, .83), .77);
	if(tile >= 15u) return;
	vec2 cell = vec2(tile % 4u, tile / 4u);
	float margin = max(2.0, exp2(lod)) / 512.0;
	vec2 uv = (cell + mix(vec2(margin), vec2(1.0 - margin), fract(repeat_uv))) * .25;
	vec3 detail = textureLod(diffuse_tiles, uv, lod).rgb;
	color = mix(detail, tint * (.48 + dot(detail, vec3(.28, .57, .15))), .58);
	slope = textureLod(normal_tiles, uv, lod).rg * 2.0 - 1.0;
}
void ground_material(vec2 uv, ivec2 size, vec3 tint, out vec3 color, out vec2 slope) {
	color = tint;
	slope = vec2(0.0);
	if(!terrain_tiles_enabled || zoom <= 2.5) return;
	vec2 at = uv * vec2(size) - .5;
	ivec2 p = ivec2(floor(at));
	vec2 f = smoothstep(vec2(0.0), vec2(1.0), fract(at));
	vec2 repeat_uv = uv * vec2(float(size.x) / float(size.y), 1.0) * 128.0;
	float rate = max(length(dFdx(repeat_uv)), length(dFdy(repeat_uv)));
	float lod = clamp(log2(max(.002, rate) * 512.0), 0.0, 6.0);
	uint a = tile_at(p, size), b = tile_at(p + ivec2(1, 0), size);
	uint c = tile_at(p + ivec2(0, 1), size), d = tile_at(p + ivec2(1, 1), size);
	vec3 a_color;
	vec2 a_slope;
	tile_material(a, repeat_uv, lod, tint, a_color, a_slope);
	if(a != b || a != c || a != d) {
		vec3 b_color, c_color, d_color;
		vec2 b_slope, c_slope, d_slope;
		tile_material(b, repeat_uv, lod, tint, b_color, b_slope);
		tile_material(c, repeat_uv, lod, tint, c_color, c_slope);
		tile_material(d, repeat_uv, lod, tint, d_color, d_slope);
		a_color = mix(mix(a_color, b_color, f.x), mix(c_color, d_color, f.x), f.y);
		a_slope = mix(mix(a_slope, b_slope, f.x), mix(c_slope, d_slope, f.x), f.y);
	}
	float strength = smoothstep(2.5, 11.0, zoom);
	color = mix(tint, a_color, strength);
	slope = a_slope * strength;
}
vec3 water_material(vec2 uv, vec2 dx, vec2 dy, ivec2 size) {
	// The stock effect uses two RGB noise normals with different scales and scroll directions.
	vec2 tile = uv * 300.0;
	vec2 dx_tile = dx * 300.0, dy_tile = dy * 300.0;
	vec3 first = textureGrad(wave_noise, tile + wave_time * vec2(.084, .196), dx_tile, dy_tile).rgb;
	vec3 second = textureGrad(wave_noise, tile * 1.3 - wave_time * vec2(.168, .042),
		dx_tile * 1.3, dy_tile * 1.3).rgb;
	vec2 base = textureGrad(waves, tile, dx_tile, dy_tile).rg * 2.0 - 1.0;
	vec3 wave = first + second - vec3(1.0);
	vec3 normal = normalize(vec3(wave.x + base.x * .12, 1.5 + wave.z, wave.y + base.y * .12));

	// Blend original color fields at the shoreline. The height field supplies coverage,
	// so shore pixels reveal the bed color without adding a separate blue glow.
	float bed_height = textureGrad(bathymetry, uv, dx, dy).r * 255.0;
	float shallows = smoothstep(coast_height - 19.0, coast_height - 1.0, bed_height);
	vec2 offset = normal.xz * (1.6 * shallows) / vec2(size);
	vec3 seabed = textureGrad(terrain_color, uv - offset, dx, dy).rgb;
	vec3 geographic = textureGrad(water_color, uv, dx, dy).rgb;
	vec3 refraction = mix(geographic, seabed, mix(.34, .76, shallows));

	// Orthographic preview looks down at the surface. The stock cubemap's vertical
	// direction is reversed relative to this normal basis.
	const vec3 eye = vec3(0.0, 1.0, 0.0);
	const vec3 light = vec3(.666667, .666667, -.333333);
	float incidence = clamp(dot(eye, normal), 0.0, 1.0);
	float fresnel = .24 + .52 * pow(1.0 - incidence, 4.0);
	vec3 mirror = reflect(-eye, normal);
	mirror.y = -mirror.y;
	vec3 reflected = reflect_water ? texture(water_reflections, mirror).rgb : refraction;
	vec3 surface = mix(refraction, reflected, fresnel);
	float diffuse = dot(normal, light) - light.y;
	float sun = pow(max(0.0, dot(normalize(light + eye), normal)), 12.0);
	float detail = mix(.62, 1.0, smoothstep(1.0, 12.0, zoom));
	return surface * (1.0 + diffuse * .32 * detail) + sun * .058 * detail;
}

vec3 color_of(int id, vec3 land, vec3 water, float lighting) {
	vec3 color = texelFetch(political_palette, ivec2(id % 256, id / 256), 0).rgb;
	if(id == 0) return color;
	if(is_water(id)) {
		vec3 tint = water_tint / vec3(44.0 / 255.0, 83.0 / 255.0, 113.0 / 255.0);
		float weight = water_surface ? mix(.89, 1.0, terrain_mix) : terrain_mix;
		color = clamp(mix(color, water, weight * water_shade) * tint, 0.0, 1.0);
	} else {
		color = clamp(mix(color, land, terrain_mix) * lighting, 0.0, 1.0);
	}
	if(id == selected) color = mix(color, vec3(1.0), .36);
	return color;
}

void main() {
	ivec2 size = textureSize(province_raster, 0);
	vec2 uv = vec2(tex_coord.x, 1.0 - tex_coord.y);
	vec2 image = uv * vec2(size);
	ivec2 p = ivec2(floor(image - .5));
	vec2 f = fract(image - .5);
	int ids[4] = int[4](read_id(p, size), read_id(p + ivec2(1, 0), size),
		read_id(p + ivec2(1, 1), size), read_id(p + ivec2(0, 1), size));
	int near_corner = f.y < .5 ? (f.x < .5 ? 0 : 1) : (f.x < .5 ? 3 : 2);
	int id = ids[near_corner];
	vec2 dx = dFdx(uv), dy = dFdy(uv);
	vec3 land = vec3(0.0), water = vec3(0.0);
	vec2 slope = vec2(0.0);
	if(terrain_mix > 0.0) {
		vec3 tint = texture(terrain_color, uv).rgb;
		ground_material(uv, size, tint, land, slope);
	}
	if(is_water(ids[0]) || is_water(ids[1]) || is_water(ids[2]) || is_water(ids[3])) {
		if(water_surface) water = water_material(uv, dx, dy, size);
		else if(terrain_mix > 0.0) water = textureGrad(water_color, uv, dx, dy).rgb;
	}
	float lighting = 1.0;
	if(world_light) {
		vec3 normal = texture(world_normal, uv).rgb * 2.0 - 1.0;
		normal.xy += slope * .25 * terrain_mix;
		normal = normalize(normal);
		float cosine = dot(normal, vec3(.666667, -.333333, .666667));
		lighting = clamp(1.0 + (cosine - .666667) * mix(.84, 1.05, terrain_mix), .51, 1.29);
	}
	vec3 fill = color_of(id, land, water, lighting);
	if(ids[0] == ids[1] && ids[0] == ids[2] && ids[0] == ids[3]) {
		frag_color = vec4(fill, 1.0);
		return;
	}

	// Match the CPU contour within cells containing two regions. Junctions with more
	// regions retain their original quadrants, which meet the contour at the cell centre.
	const vec2 mid[4] = vec2[4](vec2(.5, 0.0), vec2(1.0, .5), vec2(.5, 1.0), vec2(0.0, .5));
	const vec2 corners[4] = vec2[4](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));
	int count = 0, first = 0, second = 0;
	for(int edge = 0; edge < 4; ++edge) {
		if(ids[edge] == ids[(edge + 1) % 4]) continue;
		if(count == 0) first = edge;
		if(count == 1) second = edge;
		++count;
	}
	float signed_distance = 0.0;
	int inside = 0, outside = 0;
	if(count == 2) {
		vec2 direction = normalize(mid[second] - mid[first]);
		vec2 normal = vec2(-direction.y, direction.x);
		signed_distance = dot(f - mid[first], normal);
		bool positive = dot(corners[first] - mid[first], normal) > 0.0;
		inside = ids[positive ? first : (first + 1) % 4];
		outside = ids[positive ? (first + 1) % 4 : first];
	} else if(count == 4 && ids[0] == ids[2] && ids[1] == ids[3]) {
		bool cut_first = is_water(ids[0]) != is_water(ids[1]) ? !is_water(ids[0]) : ids[0] < ids[1];
		vec2 corner = corners[cut_first ? 0 : 1];
		vec2 a = abs(f - corner), b = abs(f - (vec2(1.0) - corner));
		signed_distance = (.5 - min(a.x + a.y, b.x + b.y)) * .70710678;
		inside = ids[cut_first ? 0 : 1];
		outside = ids[cut_first ? 1 : 0];
	}
	if(inside != outside) {
		float aa = min(.24, .68 * texels_per_pixel);
		float coverage = smoothstep(-aa, aa, signed_distance);
		fill = mix(color_of(outside, land, water, lighting), color_of(inside, land, water, lighting), coverage);
	}
	frag_color = vec4(fill, 1.0);
}
)GLSL";
}
}
