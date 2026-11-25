#pragma once

namespace extension {
namespace {
constexpr char preview_terrain_glsl[] = R"GLSL(
uniform usampler2D terrain_index;
uniform sampler2D diffuse_tiles;
uniform sampler2D normal_tiles;
uniform bool terrain_tiles_enabled;
uniform bool terrain_normals_enabled;
uniform int terrain_max_mip;
uniform uint snow_indices[8];
uniform uint water_indices[8];

const vec3 terrain_up = vec3(0.0, 1.0, 0.0);

struct terrain_surface {
	vec4 diffuse;
	vec3 normal;
	float luminance;
};

float terrain_luminance(vec3 color) {
	return dot(color, vec3(.212671, .715160, .072169));
}

vec3 shade_political(vec3 owner, float underlay, float lighting) {
	return clamp((.45 * owner + .40 * underlay) * lighting, 0.0, 1.0);
}

terrain_surface plain_surface(vec4 color) {
	return terrain_surface(color, terrain_up, terrain_luminance(color.rgb));
}

uint terrain_id(ivec2 p, ivec2 size) {
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	return texelFetch(terrain_index, p, 0).r;
}

vec3 decode_terrain_normal(vec3 rgb) {
	// The source stores east, north and up in R, G and B.
	vec3 n = rgb.rbg * 2.0 - 1.0;
	return dot(n, n) > 0.00001 ? normalize(n) : terrain_up;
}

vec3 geographic_overlay_delta(vec3 detail, vec3 tint) {
	vec3 range = mix(detail, 1.0 - detail, greaterThanEqual(tint, vec3(0.5)));
	return (2.0 * tint - 1.0) * range;
}

terrain_surface terrain_tile(uint id, vec2 tile_uv, int mip, vec2 level_size, vec3 tint, bool sample_normal) {
	uint bit = 1u << (id & 31u);
	if((snow_indices[id >> 5u] & bit) != 0u) return plain_surface(vec4(0.7, 0.7, 0.7, 1.0));
	if(id >= 16u || (water_indices[id >> 5u] & bit) != 0u) return plain_surface(vec4(tint, 0.0));

	vec2 span = level_size * 0.25;
	vec2 cell = vec2(id % 4u, id / 4u);
	vec2 uv = (cell * span + 0.5 + tile_uv * (span - 1.0)) / level_size;
	vec4 color = textureLod(diffuse_tiles, uv, float(mip));
	vec3 overlay = geographic_overlay_delta(color.rgb, tint);
	float luminance = terrain_luminance(color.rgb + overlay * .50);
	color.rgb += overlay * .75;
	vec3 normal = sample_normal ? decode_terrain_normal(textureLod(normal_tiles, uv, float(mip)).rgb) : terrain_up;
	return terrain_surface(color, normal, luminance);
}

terrain_surface filter_terrain(ivec2 p, ivec2 size, vec2 f, vec2 tile_uv, int mip, vec2 level_size, vec3 tint,
		bool sample_normal) {
	uint a = terrain_id(p, size), b = terrain_id(p + ivec2(1, 0), size);
	uint c = terrain_id(p + ivec2(0, 1), size), d = terrain_id(p + ivec2(1, 1), size);
	terrain_surface sa = terrain_tile(a, tile_uv, mip, level_size, tint, sample_normal);
	if(a == b && a == c && a == d) return sa;
	terrain_surface sb = b == a ? sa : terrain_tile(b, tile_uv, mip, level_size, tint, sample_normal);
	terrain_surface sc = c == a ? sa : terrain_tile(c, tile_uv, mip, level_size, tint, sample_normal);
	terrain_surface sd = d == a ? sa : terrain_tile(d, tile_uv, mip, level_size, tint, sample_normal);

	// Diffuse alpha encodes the material's priority within the transition, not coverage.
	vec4 bilinear = vec4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
	vec4 weights = bilinear * (1.0 + 10.0 * vec4(sa.diffuse.a, sb.diffuse.a, sc.diffuse.a, sd.diffuse.a));
	weights /= dot(weights, vec4(1.0));
	return terrain_surface(
		sa.diffuse * weights.x + sb.diffuse * weights.y + sc.diffuse * weights.z + sd.diffuse * weights.w,
		normalize(sa.normal * weights.x + sb.normal * weights.y + sc.normal * weights.z + sd.normal * weights.w),
		dot(vec4(sa.luminance, sb.luminance, sc.luminance, sd.luminance), weights));
}

terrain_surface ground_material(vec2 uv, vec2 dx, vec2 dy, ivec2 size, vec3 tint, bool need_terrain_light) {
	if(!terrain_tiles_enabled) return plain_surface(vec4(tint, 1.0));
	// Use the map aspect for roughly square repeats, with an integral horizontal count at the wrap.
	vec2 repeats = vec2(max(1.0, round(128.0 * float(size.x) / float(size.y))), 128.0);
	vec2 texels_per_tile = vec2(textureSize(diffuse_tiles, 0)) * 0.25;
	vec2 footprint = (abs(dx) + abs(dy)) * repeats * texels_per_tile;
	float level = log2(max(0.001, max(footprint.x, footprint.y)));
	float strength = 1.0 - smoothstep(float(terrain_max_mip) + 0.5, float(terrain_max_mip) + 1.5, level);
	if(strength <= 0.0) return plain_surface(vec4(tint, 1.0));
	int mip = int(clamp(floor(level - 0.5), 0.0, float(terrain_max_mip)));
	vec2 at = uv * vec2(size) - 0.5;
	vec2 level_size = vec2(textureSize(diffuse_tiles, mip));
	terrain_surface material = filter_terrain(ivec2(floor(at)), size, fract(at), fract(uv * repeats), mip, level_size, tint,
		terrain_normals_enabled && need_terrain_light);
	material.diffuse.rgb = mix(tint, material.diffuse.rgb, strength);
	material.normal = normalize(mix(terrain_up, material.normal, strength));
	material.luminance = mix(terrain_luminance(tint), material.luminance, strength);
	return material;
}

vec3 reorient_terrain_normal(vec3 macro_normal, vec3 material_normal) {
	vec3 reference = abs(macro_normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : terrain_up;
	vec3 east = normalize(cross(macro_normal, reference));
	vec3 north = cross(east, macro_normal);
	return normalize(mat3(east, macro_normal, north) * material_normal);
}

float terrain_diffuse_light(vec3 normal) {
	const vec3 light = vec3(0.666667, 0.666667, -0.333333);
	float incidence = 0.5 + 0.5 * dot(normal, light);
	return 1.5 * incidence * incidence;
}
)GLSL";
}
}
