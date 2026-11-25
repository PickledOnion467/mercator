#pragma once

namespace extension {
namespace {
enum class preview_surface_probe {
	none, province, terrain_raster, terrain_atlas, heightmap, terrain_normal, water_normal,
	water_depth, shallows, coastline, river_raster, river_classes, coordinates, ambient,
	diffuse, specular, political_coverage, water_colormap, water_reflection, water_refraction, sea_opacity, water_reflection_lod
};

constexpr std::array preview_surface_probe_names{
	L"province-raster", L"terrain-raster", L"terrain-atlas-index", L"heightmap", L"terrain-normal",
	L"water-normal", L"water-depth", L"shallow-water-weight", L"coastline-mask", L"river-raster",
	L"river-classes", L"texture-coordinates", L"ambient-contribution", L"diffuse-contribution",
	L"water-specular-contribution", L"political-coverage", L"water-colormap", L"water-reflection", L"water-refraction", L"sea-opacity", L"water-reflection-lod"
};
static_assert(preview_surface_probe_names.size() == unsigned(preview_surface_probe::water_reflection_lod));

constexpr char preview_surface_probe_main[] = R"GLSL(
uniform int surface_probe;
uniform usampler2D probe_height;
uniform usampler2D probe_river;
uniform bool probe_has_terrain;
uniform bool probe_has_depth;
uniform bool probe_has_water_color;
uniform bool probe_has_height;
uniform bool probe_has_river;

vec3 surface_probe_color(vec2 uv, vec2 dx, vec2 dy, ivec2 size) {
	ivec2 p = ivec2(floor(uv * vec2(size)));
	ivec2 cell = ivec2((p.x + size.x) % size.x, clamp(p.y, 0, size.y - 1));
	int id = read_id(p, size);
	bool sea = is_water(id);
	const vec3 unavailable = vec3(.48, .0, .48);
	switch(surface_probe) {
	case 1:
		return vec3(vec2(palette_index(id)) / 255.0, 0.0);
	case 2:
		return probe_has_terrain ? vec3(float(terrain_id(p, size)) / 255.0) : unavailable;
	case 3: {
		if(!probe_has_terrain) return unavailable;
		uint index = terrain_id(p, size);
		uint bit = 1u << (index & 31u);
		if((snow_indices[index >> 5u] & bit) != 0u) return vec3(1.0);
		if((water_indices[index >> 5u] & bit) != 0u) return vec3(.14, .26, .48);
		if(index >= 16u || !terrain_tiles_enabled) return unavailable;
		return vec3(.18 + .24 * vec2(index % 4u, index / 4u), .78 - .041 * float(index));
	}
	case 4:
		return probe_has_height ? vec3(float(texelFetch(probe_height, cell, 0).r) / 255.0) : unavailable;
	case 5: case 13: case 14: {
		if(sea) return vec3(0.0);
		if(!world_light) return unavailable;
		vec3 macro_normal = geographic_normal(textureGrad(world_normal, uv, dx, dy).rgb);
		vec3 tint = seasonal_tint(terrain_color, uv, dx, dy);
		vec3 normal = reorient_terrain_normal(macro_normal, ground_material(uv, dx, dy, size, tint, true).normal);
		if(surface_probe == 5) return .5 + .5 * normal;
		vec3 ambient = map_light.rgb * map_light.a;
		vec3 season = seasonal_light(uv.y);
		return season * (surface_probe == 13 ? ambient : scene_diffuse(normal, map_light) - ambient);
	}
	case 6: case 15: case 18: case 21: {
		if(!sea) return vec3(0.0);
		if(!water_surface) return unavailable;
		vec3 normal = water_wave_normal(uv, dx, dy);
		if(surface_probe == 6) return .5 + .5 * normal;
		vec3 eye = normalize(view_direction);
		if(surface_probe == 15) return vec3(water_specular(normal, eye, size.x));
		if(!reflect_water) return unavailable;
		if(surface_probe == 21) {
			vec3 ray = water_reflection_ray(eye, normal);
			vec2 lod = textureQueryLod(water_reflections, ray);
			return vec3(clamp((lod + 4.0) / 16.0, 0.0, 1.0), ray.y > max(abs(ray.x), abs(ray.z)) ? 1.0 : 0.0);
		}
		return water_reflection(eye, normal);
	}
	case 7: case 8: {
		if(!sea) return vec3(0.0);
		if(!probe_has_depth) return unavailable;
		float height = textureGrad(bathymetry, uv, dx, dy).r * 255.0;
		return vec3(surface_probe == 7 ? clamp((coast_height - height) / 255.0, 0.0, 1.0) : water_shallows(height));
	}
	case 9: {
		if(id == 0) return vec3(0.0);
		bool edge = is_water(read_id(p + ivec2(1,0), size)) != sea || is_water(read_id(p - ivec2(1,0), size)) != sea ||
			is_water(read_id(p + ivec2(0,1), size)) != sea || is_water(read_id(p - ivec2(0,1), size)) != sea;
		bool lake = sea && texelFetch(border_owners, palette_index(id), 0).g != 0u;
		return edge ? (lake ? vec3(.11,.87,.94) : vec3(1.0,.76,.25)) :
			lake ? vec3(.09,.38,.52) : sea ? vec3(.08,.18,.32) : vec3(.54,.49,.38);
	}
	case 10: case 11: {
		if(!probe_has_river) return unavailable;
		uint code = texelFetch(probe_river, cell, 0).r;
		if(surface_probe == 10) return vec3(float(code) / 255.0);
		if(code > 11u) return vec3(.13);
		if(code <= 2u) return code == 0u ? vec3(1.0,.82,.22) : code == 1u ? vec3(.95,.29,.39) : vec3(.80,.36,.96);
		return code >= 6u ? vec3(.13,.88,1.0) : vec3(.06,.43,.8);
	}
	case 12:
		return vec3(fract(uv.x), clamp(uv.y, 0.0, 1.0), 0.0);
	case 16:
		return id != 0 && !sea ? vec3(province_color(id).a) : vec3(0.0);
	case 17:
		return probe_has_water_color ? textureGrad(water_color, uv, dx, dy).rgb : unavailable;
	case 19:
		if(!sea) return vec3(0.0);
		if(!refract_water) return unavailable;
		return texture(refraction_scene, water_screen_uv()).rgb;
	case 20:
		if(!sea || texelFetch(border_owners, palette_index(id), 0).g != 0u) return vec3(0.0);
		return sea_coverage_available ? vec3(sampled_sea_opacity(uv, dx, dy)) : unavailable;
	default:
		return unavailable;
	}
}

void main() {
	ivec2 size = textureSize(province_raster, 0);
	vec2 uv = vec2(tex_coord.x, 1.0 - tex_coord.y);
	vec2 dx = dFdx(uv), dy = dFdy(uv);
	frag_color = vec4(surface_probe_color(uv, dx, dy, size), 1.0);
}
)GLSL";
}
}
