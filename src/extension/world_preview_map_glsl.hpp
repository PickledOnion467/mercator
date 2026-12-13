#pragma once

namespace extension {
namespace {
constexpr float preview_legacy_wave_clock_rate = 14.f / 3.f;

constexpr char preview_visibility_fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform sampler2D visibility;
uniform sampler2D visibility_scene;
uniform sampler2D visibility_noise;
uniform bool has_visibility_noise;
uniform float visibility_weight;
uniform float visibility_time;
uniform float visibility_opacity;
uniform int dock_pixels;

ivec2 visibility_id(ivec2 p, ivec2 size) {
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	return ivec2(round(texelFetch(province_raster, p, 0).rg * 255.0));
}

vec2 visibility_at(ivec2 id) {
	vec4 states = texelFetch(visibility, id, 0);
	return mix(states.rg, states.ba, visibility_weight);
}

void main() {
	vec2 uv = vec2(tex_coord.x, 1.0 - tex_coord.y);
	ivec2 size = textureSize(province_raster, 0);
	// EU4's fog texture holds one texel per 8 x 8 map pixels (FUN_14088a710: map size x 0.125, DAT_141dc152c) and is
	// sampled bilinearly (GetFoWColor), so the fog fades over about 8 map pixels. Each texel takes the province at its centre.
	const float fow_cell = 8.0;
	vec2 texel = uv * vec2(size) / fow_cell - .5;
	ivec2 at = ivec2(floor(texel));
	vec2 f = fract(texel);
	ivec2 a = visibility_id(ivec2((vec2(at) + .5) * fow_cell), size);
	ivec2 b = visibility_id(ivec2((vec2(at + ivec2(1, 0)) + .5) * fow_cell), size);
	ivec2 c = visibility_id(ivec2((vec2(at + ivec2(0, 1)) + .5) * fow_cell), size);
	ivec2 d = visibility_id(ivec2((vec2(at + ivec2(1, 1)) + .5) * fow_cell), size);
	vec2 mask = mix(mix(visibility_at(a), visibility_at(b), f.x), mix(visibility_at(c), visibility_at(d), f.x), f.y);
	vec3 scene = texelFetch(visibility_scene, ivec2(gl_FragCoord.xy) - ivec2(0, dock_pixels), 0).rgb;
	// EU4's GetFoW (gfx/FX/standardfuncsgfx.fxh), applied to the finished colour in ApplyDistanceFog: the noise is
	// Fogofwar.dds red at (map position + .5) / 256 drifting by time * .02, turned into a +-0.1 wave, and the colour is
	// multiplied by saturate(FoW alpha + .5 + wave), the alpha being 1 where the player sees (so fogged land is about half
	// as bright). That factor is lerped from 1 by vFoWOpacity_Time.x (visibility_opacity), the province-name fade: 1 below
	// NGraphics.DRAW_DETAILED_CUTOFF, as at the day-zero captures, fading to 0 above it.
	float shade = .5;
	float grain = 0.0;
	vec2 tile = uv * vec2(size) / 256.0;
	vec2 dx = dFdx(tile), dy = dFdy(tile);
	if(has_visibility_noise && (mask.x > 0.0 || mask.y > 0.0)) {
		float noise = textureGrad(visibility_noise, tile + visibility_time * .02, dx, dy).r;
		shade += sin((noise + fract(visibility_time * .1)) * 6.28318531) * .1;
		grain = textureGrad(visibility_noise, tile * 2.0, dx * 2.0, dy * 2.0).r - .5;
	}
	// The FoW alpha is the bilinear visible share (1 - mask.y), added before saturating, so the factor reaches 1 about
	// halfway across a fog edge instead of blending linearly across it.
	float fow = clamp(1.0 - mask.y + shade, 0.0, 1.0);
	vec3 fog = scene * mix(1.0, fow, clamp(visibility_opacity, 0.0, 1.0));
	vec3 incognita = vec3(.129, .149, .169) + grain * .10;
	frag_color = vec4(mix(fog, incognita, mask.x), 1.0);
}
)GLSL";

constexpr char preview_sea_opacity_glsl[] = R"GLSL(
float sea_surface_opacity(float height_code) {
	return 1.0 - clamp(50.0 * (height_code / 93.7 - .995), 0.0, 1.0);
}
)GLSL";

constexpr char preview_map_fragment[] = R"GLSL(
in vec2 tex_coord;
in vec3 view_direction;
in float view_depth;
out vec4 frag_color;
uniform sampler2D political_palette;
uniform sampler2D occupation_palette;
uniform sampler2D occupation_mask;
uniform bool show_occupation;
uniform sampler2D terrain_color;
uniform sampler2D water_color;
uniform sampler2D bathymetry;
uniform sampler2D waves;
uniform sampler2D wave_noise;
uniform samplerCube water_reflections;
#if defined(MERCATOR_WATER_REFRACTION) || defined(MERCATOR_SURFACE_PROBE)
uniform sampler2D refraction_scene;
uniform bool refract_water;
uniform vec2 inv_water_viewport;
uniform float water_viewport_bottom;
#endif
#if defined(MERCATOR_SEA_COVERAGE) || defined(MERCATOR_SURFACE_PROBE)
uniform sampler2D sea_height;
uniform bool sea_coverage_available;
uniform bool use_source_water_specular;

float sampled_sea_opacity(vec2 uv, vec2 dx, vec2 dy) {
	return sea_surface_opacity(textureGrad(sea_height, uv, dx, dy).r * 255.0);
}
#endif
uniform bool reflect_water;
uniform bool water_surface;
uniform float coast_height;
uniform float snow_height_scale;
uniform float wave_time;
uniform float wave_clock_rate;
#ifdef MERCATOR_WATER_STUDY
// Individual substitutions for a fixed-camera capture of the real material.
uniform int water_study;
uniform vec3 study_fog_color;
uniform vec3 study_fog_range;
#endif
uniform sampler2D world_normal;
uniform bool world_light;
uniform bool political_surface;
uniform vec3 water_tint;
uniform float water_weight;
#ifdef MERCATOR_WATER_STUDY
uniform float study_legacy_water_weight;
#endif
uniform float terrain_mix;
uniform float texels_per_pixel;
// EU4's sea coast: its terrain is clipped where the heightmap lies below the water plane (height code 95), so the
// coast it shows is that contour, inside the province map's land edge; its coast line runs just outside it.
uniform sampler2D coast_heightmap;
uniform bool height_coast;
uniform float height_coast_level;
uniform float height_coast_offset;
uniform float height_coast_strength;
uniform float height_coast_spread;
uniform float shore_inset;
uniform float shore_inset_width;
uniform float contour_mix;
uniform bool contour_strokes;
uniform float shore_contour_strength;
uniform usampler2D border_owners;
uniform sampler2D border_diffuse, border_tint_mask;
uniform bool border_material_enabled, border_mip_filtering;
uniform vec4 border_ink[7];
uniform float border_radius[7];
uniform int selected;
uniform int selected_country;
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
uniform float season_equator;
uniform vec3 season_light[3];

vec3 seasonal_light(float y) {
	if(season_equator <= 0.0) return vec3(1.0);
	if(y < season_equator)
		return mix(season_light[0], season_light[1], smoothstep(0.0, season_equator, y));
	return mix(season_light[1], season_light[2], smoothstep(season_equator, 1.0, y));
}

vec3 water_wave_normal(vec2 uv, vec2 dx, vec2 dy) {
	// The stock effect uses two RGB noise normals with different scales and scroll directions.
	vec2 tile = uv * 300.0;
	vec2 dx_tile = dx * 300.0, dy_tile = dy * 300.0;
	float phase = wave_time * wave_clock_rate;
	vec3 first = textureGrad(wave_noise, tile + phase * vec2(.018, .042), dx_tile, dy_tile).rgb;
	vec3 second = textureGrad(wave_noise, tile * 1.3 - phase * vec2(.036, .009),
		dx_tile * 1.3, dy_tile * 1.3).rgb;
	vec2 base = vec2(0.0);
#if !defined(MERCATOR_SOURCE_WAVE_NORMAL)
	base = textureGrad(waves, tile, dx_tile, dy_tile).rg * 2.0 - 1.0;
#elif defined(MERCATOR_WATER_STUDY)
	if(water_study == 18) base = textureGrad(waves, tile, dx_tile, dy_tile).rg * 2.0 - 1.0;
#endif
#ifdef MERCATOR_WATER_STUDY
	if(water_study == 1 || water_study == 12) first = vec3(.5);
	if(water_study == 2 || water_study == 12) second = vec3(.5);
	if(water_study == 3 || water_study == 12) base = vec2(0.0);
#endif
	vec3 wave = first + second - vec3(1.0);
	return normalize(vec3(wave.x + base.x * .12, 1.5 + wave.z, wave.y + base.y * .12));
}

float water_shallows(float bed_height) {
	return smoothstep(coast_height - 19.0, coast_height - 1.0, bed_height);
}

float water_detail() {
	return mix(.62, 1.0, smoothstep(1.0, 12.0, zoom));
}

float source_water_specular(vec3 normal, vec3 eye, int map_width) {
	return min(1.0, 3.0 * scene_highlight(normal, eye, float(map_width) * .9));
}

float water_specular(vec3 normal, vec3 eye, int map_width) {
#ifdef MERCATOR_WATER_STUDY
	if(water_study == 8) return 0.0;
	if(water_study == 10 || water_study == 14 || water_study == 15)
		return source_water_specular(normal, eye, map_width);
#endif
#if defined(MERCATOR_SEA_COVERAGE) || defined(MERCATOR_SURFACE_PROBE)
#ifdef MERCATOR_WATER_STUDY
	if(water_study != 16 && use_source_water_specular) return source_water_specular(normal, eye, map_width);
#else
	if(use_source_water_specular) return source_water_specular(normal, eye, map_width);
#endif
#endif
	return scene_highlight(normal, eye, 12.0) * .058 * water_detail();
}

#if defined(MERCATOR_WATER_REFRACTION) || defined(MERCATOR_SURFACE_PROBE)
vec2 water_screen_uv() {
	return (gl_FragCoord.xy - vec2(0.0, water_viewport_bottom)) * inv_water_viewport;
}
#endif

vec3 water_reflection_ray(vec3 eye, vec3 normal) {
	return reflect(-eye, normal);
}

vec3 water_reflection(vec3 eye, vec3 normal) {
	// The uploaded DDS +Y face is the sky in our Y-up water lighting basis.
	vec3 ray = water_reflection_ray(eye, normal);
#ifdef MERCATOR_WATER_STUDY
	if(water_study == 13) ray.y = -ray.y;
	if(water_study == 19) return textureLod(water_reflections, ray, 0.0).rgb;
	if(water_study == 20) return texture(water_reflections, ray, -1.0).rgb;
	if(water_study == 21) return texture(water_reflections, ray, 1.0).rgb;
	if(water_study == 22) ray.x = -ray.x;
	if(water_study == 23) ray.z = -ray.z;
#endif
	return texture(water_reflections, ray).rgb;
}

#ifdef MERCATOR_SEA_COVERAGE
vec3 water_material(vec2 uv, vec2 dx, vec2 dy, ivec2 size, vec3 normal, vec3 cube) {
#else
vec3 water_material(vec2 uv, vec2 dx, vec2 dy, ivec2 size) {
	vec3 normal = water_wave_normal(uv, dx, dy);
#endif
	// Blend original color fields at the shoreline. The height field supplies coverage,
	// so shore pixels reveal the bed color without adding a separate blue glow.
	float bed_height = textureGrad(bathymetry, uv, dx, dy).r * 255.0;
	float shallows = water_shallows(bed_height);
	vec2 offset = normal.xz * (1.6 * shallows) / vec2(size);
	vec3 seabed = seasonal_tint(terrain_color, uv - offset, dx, dy);
	vec3 geographic = textureGrad(water_color, uv, dx, dy).rgb;
	// Land colour reaches the water only in the shallows, as EU4's underwater pass fades its seabed to the water
	// tint below height 17. In the registered Baltic/Black Sea view this removed a red-green cast from deep
	// water (Black Sea error 24 -> 7 RGB levels after grading).
	vec3 refraction = mix(geographic, seabed, .76 * shallows);
#ifdef MERCATOR_WATER_REFRACTION
	if(refract_water) {
		vec2 screen = water_screen_uv();
		// Keep displacements bounded in screen pixels as the camera moves.
		vec2 shift = normal.xz * mix(1.0, 4.0, shallows) * inv_water_viewport;
		vec4 donor = texture(refraction_scene, screen - shift);
		if(donor.a < .5) donor = texture(refraction_scene, screen);
		// The bed target is premultiplied at its coverage edges after filtering.
		vec3 bed = donor.rgb / max(donor.a, .001);
		refraction = mix(refraction, mix(bed, geographic, .30), donor.a);
	}
#endif

	vec3 eye = normalize(view_direction);
	float incidence = clamp(dot(eye, normal), 0.0, 1.0);
	float fresnel = .24 + .52 * pow(1.0 - incidence, 4.0);
#ifdef MERCATOR_SEA_COVERAGE
	vec3 reflected = reflect_water ? cube : refraction;
#else
	vec3 reflected = reflect_water ? water_reflection(eye, normal) : refraction;
#endif
#ifdef MERCATOR_WATER_STUDY
	if(water_study == 4) {
		refraction = geographic;
		if(!reflect_water) reflected = refraction;
	}
	if(water_study == 5) reflected = refraction;
	if(water_study == 6) fresnel = .24;
	if(water_study == 11 || water_study == 14 || water_study == 15)
		fresnel = .25 + .75 * pow(1.0 - .5 * incidence, 10.0);
#endif
	vec3 surface = mix(refraction, reflected, fresnel);
	float diffuse = dot(normal, scene_sun) - scene_sun.y;
	float specular = water_specular(normal, eye, size.x);
	float detail = water_detail();
#ifdef MERCATOR_WATER_STUDY
	if(water_study == 7) diffuse = 0.0;
	if(water_study == 14 || water_study == 15) {
		if(water_study == 15) {
			vec2 squared_bounds = study_fog_range.xy * study_fog_range.xy;
			float falloff = (dot(view_direction, view_direction) - squared_bounds.x) / (squared_bounds.y - squared_bounds.x);
			float fog = clamp(falloff, 0.0, study_fog_range.z) * (1.0 - abs(eye.y));
			surface = mix(surface, study_fog_color, fog);
		}
		return min(vec3(1.0), surface * seasonal_light(uv.y) + specular);
	}
#endif
	return surface * seasonal_light(uv.y) * (1.0 + diffuse * .32 * detail) + specular;
}

// EU4's sea surface, gfx/FX/pdxwater.shader PixelShader, with the textures FUN_1412e6fc0 binds: WaterNoise is
// map/terrain/fractal_noise.tga (loader slot 0xc, FUN_141301b40), WaterColor colormap_water.dds, the reflection cube
// reflection.dds; WaterNormal (waternormal.bmp) is bound but never sampled. WaterRefraction is the underwater pass
// (pdxmap.shader PixelShaderUnderwater, drawn by FUN_1412e6890 with TerrainDiffuse = underwater_terrain.dds,
// HeightNormal = world_normal.bmp and TerrainColorTint = colormap_water.dds), evaluated here at the map point the
// refracted screen sample shows. Heights are heightmap code x 0.2 (vBorderLookup_HeightScale.y, DAT_141dc1540 written
// by FUN_1412e6890). The province colour, distance fog and specular are composed in eu4_water_color.
uniform bool eu4_water;
uniform sampler2D underwater_tile;
uniform vec2 viewport_pixels;
uniform vec3 water_fog_color;
uniform vec3 water_fog_range;
const float eu4_height_scale = .2;

struct eu4_water_parts {
	vec3 base;        // refraction x 0.7 x (1 - fresnel) + reflection x fresnel
	float tint;       // weight of the (province-tinted) water colour: 0.3 x (1 - fresnel)
	vec3 water_color; // colormap_water at the pixel
	float fog;        // ApplyDistanceFog's blend toward FOG_COLOR
	float specular;
};

vec3 eu4_wave_normal(vec2 uv, vec2 dx, vec2 dy) {
	// CalcWaterNormal(uv x WATER_TILE 1, vTimeScale 0.5/300 x WATER_TIME_SCALE 12): two WaterNoise taps at uv x 25 x 12
	// and x 1.3 of that, scrolled by time x 0.02 x 3 x (0.3, 0.7) and -time x 0.02 x 0.75 x 3 x (0.8, 0.2).
	vec2 tile = uv * 300.0;
	vec2 dx_tile = dx * 300.0, dy_tile = dy * 300.0;
	float phase = wave_time * wave_clock_rate;
	vec3 first = textureGrad(wave_noise, tile + phase * vec2(.018, .042), dx_tile, dy_tile).rgb - .5;
	vec3 second = textureGrad(wave_noise, tile * 1.3 - phase * vec2(.036, .009), dx_tile * 1.3, dy_tile * 1.3).rgb - .5;
	vec3 sum = first + second + vec3(0.0, 0.0, 1.5);
	return normalize(sum).xzy;
}

vec3 eu4_underwater(vec2 uv, vec2 dx, vec2 dy, ivec2 size) {
	float height = textureGrad(bathymetry, uv, dx, dy).r * 255.0 * eu4_height_scale;
	vec3 normal = geographic_normal(textureGrad(world_normal, uv, dx, dy).rgb);
	vec2 repeat = vec2(size) / 32.0;
	vec3 diffuse = textureGrad(underwater_tile, uv * repeat, dx * repeat, dy * repeat).rgb;
	vec3 tint = textureGrad(water_color, uv, dx, dy).rgb;
	// vWaterFog between heights 17 and 18.5; the normal fades by (height / WATER_HEIGHT 19)^3.
	diffuse = mix(diffuse, tint, clamp(1.0 - (height - 17.0) / 1.5, 0.0, 1.0));
	float fade = clamp(height * height * height / (19.0 * 19.0 * 19.0), 0.0, 1.0);
	// CalculateMapLighting: half Lambert squared, MAP_AMBIENT 0, MAP_LIGHT_INTENSITY 1.5, saturated.
	return min(scene_diffuse(normal * fade, map_light) * diffuse, vec3(1.0));
}

eu4_water_parts eu4_water_surface(vec2 uv, vec2 dx, vec2 dy, ivec2 size) {
	vec3 normal = eu4_wave_normal(uv, dx, dy);
	vec3 eye = normalize(view_direction);
	// vRefractionScale = saturate(5 - 5 z/w) with EU4's near 5 and far 4000 (FUN_14109b830); the refracted sample is
	// offset by -normal.xz x scale x 0.15 of the screen.
	float depth = max(view_depth, 5.0);
	float scale = clamp(5.0 - 5.0 * (4000.0 / 3995.0) * (1.0 - 5.0 / depth), 0.0, 1.0);
	vec2 shift_screen = -normal.xz * scale * .15;
	vec2 shift_pixels = vec2(shift_screen.x, -shift_screen.y) * viewport_pixels;
	vec2 refracted = uv + dx * shift_pixels.x + dy * shift_pixels.y;
	vec3 refraction = eu4_underwater(refracted, dx, dy, size);
	vec3 reflection = reflect_water ? water_reflection(eye, normal) : refraction;
	float facing = clamp(dot(eye, normal), 0.0, 1.0) * .5;
	float fresnel = clamp(.25 + .75 * pow(1.0 - facing, 10.0), 0.0, 1.0);
	eu4_water_parts parts;
	parts.base = refraction * .7 * (1.0 - fresnel) + reflection * fresnel;
	parts.tint = .3 * (1.0 - fresnel);
	parts.water_color = textureGrad(water_color, uv, dx, dy).rgb;
	// ApplyDistanceFog: min((d^2 - begin^2) / (end^2 - begin^2), FOG_MAX), times 1 - |direction.y|.
	vec2 bounds = water_fog_range.xy * water_fog_range.xy;
	float reach = min((dot(view_direction, view_direction) - bounds.x) / (bounds.y - bounds.x), water_fog_range.z);
	parts.fog = clamp(reach, 0.0, 1.0) * (1.0 - abs(eye.y));
	// Specular: saturate(pow(saturate(H.N), MAP_SIZE_X x 0.9) x 3).
	parts.specular = min(1.0, 3.0 * scene_highlight(normal, eye, float(size.x) * .9));
	return parts;
}

// The final sea colour: WaterColor lerped toward the province colour by its alpha, then fog and specular
// (ComposeSpecular saturates the sum). Fog of war is Mercator's later full-screen pass, as GetFoW multiplies here.
vec3 eu4_water_color(eu4_water_parts parts, vec4 province) {
	vec3 water = mix(parts.water_color, province.rgb, clamp(province.a, 0.0, 1.0));
	vec3 color = parts.base + parts.tint * water;
	color = mix(color, water_fog_color, parts.fog);
	return clamp(color + parts.specular, 0.0, 1.0);
}

ivec2 palette_index(int id) {
	return ivec2(id % 256, id / 256);
}

vec4 province_color(int id) {
	return texelFetch(political_palette, palette_index(id), 0);
}

vec4 country_ribbon(int a, int b, float distance, float u, vec2 normal, mat2 footprint, vec2 along) {
	const float half_width = .31;
	float coverage = 1.0 - smoothstep(half_width - .55 * texels_per_pixel, half_width, abs(distance));
	if(coverage <= 0.0) return vec4(0.0);
	vec2 texel = vec2(u, .5 + distance / (2.0 * half_width));
	vec2 across = normal / (2.0 * half_width);
	vec2 dx = vec2(dot(along, footprint[0]), dot(across, footprint[0]));
	vec2 dy = vec2(dot(along, footprint[1]), dot(across, footprint[1]));
	vec4 diffuse = border_mip_filtering ? textureGrad(border_diffuse, texel, dx, dy) : textureLod(border_diffuse, texel, 0.0);
	vec4 mask = border_mip_filtering ? textureGrad(border_tint_mask, texel, dx, dy) : textureLod(border_tint_mask, texel, 0.0);
	vec3 tint = mix(province_color(a).rgb, province_color(b).rgb, mask.a);
	vec3 band = clamp(diffuse.rgb + tint * min(1.0, dot(mask.rgb, vec3(1.0))), 0.0, 1.0);
	return vec4(band, diffuse.a * coverage * contour_mix);
}

vec4 contour_ink(int a, int b, float distance, float u, vec2 normal, mat2 footprint, vec2 along) {
	uvec2 first = texelFetch(border_owners, palette_index(a), 0).rg;
	uvec2 second = texelFetch(border_owners, palette_index(b), 0).rg;
	bool shore = is_water(a) != is_water(b);
	float strength = shore ? shore_contour_strength : contour_mix;
	if(strength <= 0.0) return vec4(0.0);
	int kind;
	// EU4 marks neither the selected province nor its country by recolouring borders; the province glows instead
	// (the boundary pass's selection strip).
	if(shore) kind = (first.g | second.g) != 0u ? 4 : 3;
	else if(is_water(a)) kind = 0;
	else kind = first.r != 0u && second.r != 0u && first.r != second.r ? 2 : 1;

	float radius = border_radius[kind];
	float pixels = abs(distance) / texels_per_pixel;
	float coverage = 1.0 - smoothstep(max(0.0, radius - .55), radius + .55, pixels);
	vec4 ink = border_ink[kind];
	float alpha = ink.a * coverage;
	ink.a = shore && strength > contour_mix ? combined_shore_opacity(alpha, contour_mix) : alpha * strength;
	// Close in, the tiled vector pass draws EU4's country ribbon at its full width; this stroke hands over to it.
	if(kind == 2 && border_material_enabled) ink.a = 0.0; // the ribbon draws country borders at every zoom
	return ink;
}

vec3 show_controller(vec3 color, int id, mat3x2 stripe) {
	if(!show_occupation) return color;
	vec4 controller = texelFetch(occupation_palette, palette_index(id), 0);
	if(controller.a == 0.0) return color;
	// pdxmap.shader calculate_secondary: lerp(colour, secondary.rgb, saturate(secondary.a * mask.a)).
	float coverage = textureGrad(occupation_mask, stripe[0], stripe[1], stripe[2]).a;
	return mix(color, controller.rgb, clamp(controller.a * coverage, 0.0, 1.0));
}

struct painted_water {
	vec3 material;
	eu4_water_parts eu4;
#ifdef MERCATOR_SEA_COVERAGE
	vec4 covered_sea;
#endif
};

#ifdef MERCATOR_SEA_COVERAGE
uniform bool use_sea_coverage;

vec3 cover_seabed(vec3 surface, vec2 uv, vec2 dx, vec2 dy) {
	float opacity = sampled_sea_opacity(uv, dx, dy);
	if(opacity >= 1.0) return surface;
	vec4 underneath = texture(refraction_scene, water_screen_uv());
	// The cache is premultiplied at its mask edge. Fill uncovered space from the geographic water field.
	vec3 bed = underneath.rgb + (1.0 - underneath.a) * textureGrad(water_color, uv, dx, dy).rgb;
	return mix(bed, surface, opacity);
}
#endif

vec3 color_of(int id, vec4 palette_color, terrain_surface land, painted_water water, mat2x3 lighting, mat3x2 stripe) {
	vec3 color = palette_color.rgb;
	if(id == 0) return color;
	if(is_water(id) && eu4_water && water_surface) return eu4_water_color(water.eu4, palette_color);
	if(is_water(id)) {
		vec3 tint = water_tint / vec3(44.0 / 255.0, 83.0 / 255.0, 113.0 / 255.0);
		float material_weight = water_weight;
#ifdef MERCATOR_WATER_STUDY
		if(water_study == 9 || water_study == 13) material_weight = study_legacy_water_weight;
#endif
		color = mix(color, water.material, material_weight);
#ifdef MERCATOR_SEA_COVERAGE
		if(water.covered_sea.a != 0.0 && texelFetch(border_owners, palette_index(id), 0).g == 0u)
			color = water.covered_sea.rgb;
#endif
		color = clamp(color * tint, 0.0, 1.0);
	} else {
		vec3 lit_terrain = min(land.diffuse.rgb * lighting[1], 1.0);
		if(political_surface)
			color = palette_color.a > .5 ? show_controller(shade_political(color, land.luminance, lighting[0]), id, stripe) : lit_terrain;
		color = mix(color, lit_terrain, terrain_mix);
	}
	return color;
}

// Land pixels under the water plane show the sea. below_px is the distance below the contour in screen pixels.
// Land shows only above the water plane: a crisp, antialiased edge on the smoothed height field, so the strip between
// the coast and its outline (traced on the same field and drawn by the tiled vector pass) is open water.
vec3 height_coast_fill(vec3 fill, vec3 sea, bool coastal, float below_px) {
	if(!height_coast || !coastal) return fill;
	return mix(fill, sea, clamp(below_px + .5, 0.0, 1.0));
}

// The coast line: the coast ink at the coast radius, centred height_coast_offset texels out on the water.
vec3 height_coast_line(vec3 fill, float below_px, bool near_land) {
	// Every sea texel lies below the water plane, so the contour only exists in cells that touch land; elsewhere
	// the distance estimate would draw phantom lines over shallows.
	if(!height_coast || height_coast_strength <= 0.0 || !near_land) return fill;
	float centre = height_coast_offset / texels_per_pixel;
	float radius = border_radius[3];
	float coverage = 1.0 - smoothstep(max(0.0, radius - .55), radius + .55, abs(below_px - centre));
	vec4 ink = border_ink[3];
	return mix(fill, ink.rgb, ink.a * coverage * height_coast_strength);
}

#ifndef MERCATOR_SURFACE_PROBE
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
	vec4 palette_color = province_color(id);
	bool one_province = ids[0] == ids[1] && ids[0] == ids[2] && ids[0] == ids[3];
	bool terrain_lighting = terrain_mix > 0.0 || (political_surface && (palette_color.a < .5 || !one_province));
	vec2 dx = dFdx(uv), dy = dFdy(uv);
	bvec4 water_corners = bvec4(is_water(ids[0]), is_water(ids[1]), is_water(ids[2]), is_water(ids[3]));
	terrain_surface land = plain_surface(vec4(0.0));
	painted_water water;
	water.material = vec3(0.0);
	water.eu4 = eu4_water_parts(vec3(0.0), 0.0, vec3(0.0), 0.0, 0.0);
#ifdef MERCATOR_SEA_COVERAGE
	water.covered_sea = vec4(0.0);
#endif
	if((terrain_mix > 0.0 || political_surface) && !all(water_corners)) {
		vec3 tint = seasonal_tint(terrain_color, uv, dx, dy);
		land = ground_material(uv, dx, dy, size, tint, terrain_lighting);
	}
#ifdef MERCATOR_SEA_COVERAGE
	// Refraction coverage can diverge inside a shoreline quad. Sample the cube while its implicit
	// derivatives have defined inputs in all lanes, then consume it only for the water material.
	vec3 normal = water_surface ? water_wave_normal(uv, dx, dy) : vec3(0.0, 1.0, 0.0);
	vec3 cube = water_surface && reflect_water ? water_reflection(normalize(view_direction), normal) : vec3(0.0);
#endif
	// The heightmap is sampled in every lane so its screen derivatives are defined. A tent of four bilinear taps half
	// a texel apart rounds the contour: the raw 8-bit field makes angular coasts and thin tongues at shore corners.
	float coast_h = 255.0;
	if(height_coast) {
		// Smoothed in floating point: a 3x3 grid of bilinear taps, weighted 1-2-1, height_coast_spread texels apart.
		vec2 step = height_coast_spread / vec2(textureSize(coast_heightmap, 0));
		float sum = 0.0;
		for(int oy = -1; oy <= 1; ++oy)
			for(int ox = -1; ox <= 1; ++ox)
				sum += textureGrad(coast_heightmap, uv + step * vec2(ox, oy), dx, dy).r * float((2 - abs(ox)) * (2 - abs(oy)));
		coast_h = sum * (255.0 / 16.0);
	}
	float coast_slope = max(length(vec2(dFdx(coast_h), dFdy(coast_h))), .0001);
	float below_px = (height_coast_level - coast_h) / coast_slope;
	if(any(water_corners) || (height_coast && below_px > -1.0)) {
		if(water_surface && eu4_water) water.eu4 = eu4_water_surface(uv, dx, dy, size);
		if(water_surface) {
#ifdef MERCATOR_SEA_COVERAGE
			water.material = water_material(uv, dx, dy, size, normal, cube);
#else
			water.material = water_material(uv, dx, dy, size);
#endif
#ifdef MERCATOR_SEA_COVERAGE
			if(sea_coverage_available && use_sea_coverage)
				water.covered_sea = vec4(cover_seabed(water.material, uv, dx, dy), 1.0);
#endif
		} else if(terrain_mix > 0.0) water.material = textureGrad(water_color, uv, dx, dy).rgb;
	}
	mat2x3 lighting = mat2x3(vec3(1.0), vec3(1.0));
	if(world_light && !all(water_corners)) {
		vec3 macro_normal = geographic_normal(textureGrad(world_normal, uv, dx, dy).rgb);
		vec3 seasonal = seasonal_light(uv.y);
		lighting[0] = scene_diffuse(macro_normal, map_light) * seasonal;
		if(terrain_lighting) {
			vec3 normal = reorient_terrain_normal(macro_normal, land.normal);
			if(snow_field) {
				float altitude = textureGrad(bathymetry, uv, dx, dy).r * (255.0 * snow_height_scale);
				land.diffuse.rgb = snow_surface(land.diffuse.rgb, normal, uv, dx, dy, vec2(size), altitude);
			}
			lighting[1] = scene_diffuse(normal, map_light) * seasonal;
		}
	}
	vec2 repeat = vec2(max(1.0, round(float(size.x) / 8.0)), -float(size.y) / 8.0);
	mat3x2 stripe = mat3x2(uv * repeat + vec2(-.0625, -repeat.y - .0625), dx * repeat, dy * repeat);
	vec3 fill = color_of(id, palette_color, land, water, lighting, stripe);
	// The sea colour a submerged land pixel shows: its cell's own sea province where it has one.
	bool coastal = height_coast && below_px > -1.0;
	bool crosses = false;
	vec3 sea_fill = fill;
	if(coastal) {
		int sea_id = 0;
		for(int corner = 0; corner < 4; ++corner) if(sea_id == 0 && water_corners[corner]) sea_id = ids[corner];
		if(sea_id != 0) sea_fill = color_of(sea_id, province_color(sea_id), land, water, lighting, stripe);
		else if(eu4_water && water_surface) sea_fill = eu4_water_color(water.eu4, vec4(0.0));
		else {
			vec3 base = vec3(44.0, 83.0, 113.0) / 255.0;
			sea_fill = clamp(mix(base, water.material, water_weight) * (water_tint / base), 0.0, 1.0);
		}
		// The coast line belongs only near heights that really reach the water plane: a texel at or above it within
		// the surrounding 6x6 (the line, out on the water, can lie two cells over).
		float highest = 0.0;
		for(int oy = -2; oy <= 3; ++oy)
			for(int ox = -2; ox <= 3; ++ox)
				highest = max(highest, texelFetch(coast_heightmap, ivec2((p.x + ox + size.x) % size.x, clamp(p.y + oy, 0, size.y - 1)), 0).r);
		crosses = highest * 255.0 >= height_coast_level;
	}
	if(one_province) {
		fill = height_coast_line(height_coast_fill(fill, sea_fill, coastal, below_px), below_px, crosses);
		frag_color = vec4(fill, 1.0);
		return;
	}

	// Regular cells and radial junction arms share the tangent at their common face.
	// The checkerboard keeps its two disconnected cuts.
	int count = 0, first = 0, second = 0;
	for(int edge = 0; edge < 4; ++edge) {
		if(ids[edge] == ids[(edge + 1) % 4]) continue;
		if(count == 0) first = edge;
		if(count == 1) second = edge;
		++count;
	}
	float signed_distance = 0.0;
	vec2 ribbon_normal;
	int inside = 0, outside = 0;
	if(count == 2) {
		signed_distance = contour_distance(p, size, f, first, second, ids, contour_mix, ribbon_normal);
		vec2 direction = edge_mid[second] - edge_mid[first];
		vec2 normal = vec2(-direction.y, direction.x);
		bool positive = dot(vec2(cell_corner[first]) - edge_mid[first], normal) > 0.0;
		inside = ids[positive ? first : (first + 1) % 4];
		outside = ids[positive ? (first + 1) % 4 : first];
	} else if(count == 4 && ids[0] == ids[2] && ids[1] == ids[3]) {
		bool cut_first = is_water(ids[0]) != is_water(ids[1]) ? !is_water(ids[0]) : ids[0] < ids[1];
		vec2 corner = vec2(cell_corner[cut_first ? 0 : 1]);
		vec2 a = abs(f - corner), b = abs(f - (vec2(1.0) - corner));
		bool closer_a = a.x + a.y < b.x + b.y;
		signed_distance = (.5 - min(a.x + a.y, b.x + b.y)) * .70710678;
		ribbon_normal = -.70710678 * sign(f - (closer_a ? corner : vec2(1.0) - corner));
		inside = ids[cut_first ? 0 : 1];
		outside = ids[cut_first ? 1 : 0];
	}
	float aa = min(.24, .68 * texels_per_pixel);
	bool junction = inside == outside && refine_border_junctions && contour_mix > 0.0;
	if(inside != outside) {
		float coverage = smoothstep(-aa, aa, signed_distance);
		// EU4 stops the land colour short of the sea: the province map's coast keeps its shape, but the colour
		// fades in from shore_inset - shore_inset_width to shore_inset + shore_inset_width texels inside it, so
		// open water shows between the land and its outline (live Denmark view, about 20 px per texel).
		if(is_water(inside) != is_water(outside) && shore_inset > 0.0) {
			float into_land = is_water(inside) ? -signed_distance : signed_distance;
			float half_width = max(shore_inset_width, aa);
			float land_weight = smoothstep(shore_inset - half_width, shore_inset + half_width, into_land);
			coverage = is_water(inside) ? 1.0 - land_weight : land_weight;
		}
		vec4 outside_color = outside == id ? palette_color : province_color(outside);
		vec4 inside_color = inside == id ? palette_color : province_color(inside);
		fill = mix(color_of(outside, outside_color, land, water, lighting, stripe),
			color_of(inside, inside_color, land, water, lighting, stripe), coverage);
	} else if(junction) {
		vec4 coverage = junction_coverage(f, aa * contour_mix);
		// Start with the nearest corner's color and add only the other covered sectors.
		vec3 nearest = fill;
		for(int corner = 0; corner < 4; ++corner) {
			if(ids[corner] == id || coverage[corner] <= 0.0) continue;
			fill += coverage[corner] * (color_of(ids[corner], province_color(ids[corner]), land, water, lighting, stripe) - nearest);
		}
	}
	if(contour_strokes && (contour_mix > 0.0 || shore_contour_strength > 0.0)) {
		vec4 ink = vec4(0.0);
		float periods = round(float(size.x) * .4);
		float ribbon_u = uv.x * periods + image.y * .247;
		mat2 footprint = mat2(dx * vec2(size), dy * vec2(size));
		vec2 along = vec2(periods / float(size.x), .247);
		if(inside != outside) {
			ink = contour_ink(inside, outside, signed_distance, ribbon_u, ribbon_normal, footprint, along);
		} else {
			vec4 merged = vec4(0.0);
			for(int edge = 0; edge < 4; ++edge) {
				int next = (edge + 1) & 3;
				if(ids[edge] == ids[next]) continue;
				vec2 from_center = f - vec2(.5);
				vec2 axis = edge_mid[edge] - vec2(.5);
				float t = clamp(dot(from_center, axis) * 4.0, 0.0, 1.0);
				vec2 side = vec2(cell_corner[edge]) - edge_mid[edge];
				float distance = length(from_center - t * axis);
				if(dot(from_center, side) < 0.0) distance = -distance;
				vec4 candidate = contour_ink(ids[edge], ids[next], distance, ribbon_u, normalize(side), footprint, along);
				if(candidate.a > ink.a) ink = candidate;
				if(junction) merged += vec4(candidate.rgb, 1.0) * (candidate.a * candidate.a);
			}
			// Keep the peak opacity and feather the color where adjoining arms overlap.
			if(merged.a > 0.0) ink.rgb = merged.rgb / merged.a;
		}
		fill = mix(fill, ink.rgb, ink.a);
	}
	fill = height_coast_line(height_coast_fill(fill, sea_fill, coastal, below_px), below_px, crosses);
	frag_color = vec4(fill, 1.0);
}
#endif
)GLSL";
}
}
