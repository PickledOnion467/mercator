#pragma once

namespace extension {
namespace {
constexpr char preview_map_fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform sampler2D political_palette;
uniform sampler2D terrain_color;
uniform sampler2D water_color;
uniform sampler2D rivers;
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
vec3 color_of(int id, vec3 land, vec3 water, float river) {
	vec3 color = texelFetch(political_palette, ivec2(id % 256, id / 256), 0).rgb;
	if(id == 0) return color;
	if(is_water(id)) {
		color *= water_tint / vec3(44.0 / 255.0, 83.0 / 255.0, 113.0 / 255.0);
		color = clamp(color, 0.0, 1.0);
		if(terrain_mix > 0.0) {
			float relief = dot(water, vec3(.22, .64, .14));
			vec3 shaded = mix(color * (.65 + relief), water * .74 + water_tint * .26, water_shade);
			color = mix(color, shaded, terrain_mix);
		}
	} else if(terrain_mix > 0.0) {
		color = mix(color, mix(land, color, .13), terrain_mix * .95);
		color = mix(color, vec3(.29, .60, .73), river * terrain_mix);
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
	vec3 land = vec3(0.0), water = vec3(0.0);
	float river = 0.0;
	if(terrain_mix > 0.0) {
		land = texture(terrain_color, uv).rgb;
		water = texture(water_color, uv).rgb;
		float river_cover = texture(rivers, uv).r;
		river = smoothstep(.14, mix(.55, .73, clamp(zoom * .14, 0.0, 1.0)), river_cover) *
			mix(.34, .76, smoothstep(1.0, 6.0, zoom));
	}
	vec3 fill = color_of(id, land, water, river);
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
		fill = mix(color_of(outside, land, water, river), color_of(inside, land, water, river), coverage);
	}
	frag_color = vec4(fill, 1.0);
}
)GLSL";
}
}
