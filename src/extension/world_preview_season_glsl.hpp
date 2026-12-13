#pragma once

namespace extension {
namespace {
constexpr int preview_second_season_unit = 23, preview_winter_unit = 24, preview_snow_noise_unit = 25;

void configure_preview_season_samplers(GLuint program) {
	glUniform1i(glGetUniformLocation(program, "season_color_second"), preview_second_season_unit);
	glUniform1i(glGetUniformLocation(program, "winter_field"), preview_winter_unit);
	glUniform1i(glGetUniformLocation(program, "snow_noise"), preview_snow_noise_unit);
}

constexpr char preview_season_glsl[] = R"GLSL(
uniform sampler2D season_color_second;
uniform sampler2D winter_field;
uniform sampler2D snow_noise;
uniform float season_mix;
uniform float winter_snow;
// Snow can show: the snow layer is on and the fog texture's field is loaded (its permanent base needs no winter).
uniform bool snow_field;

vec3 seasonal_tint(sampler2D first, vec2 uv, vec2 dx, vec2 dy) {
	vec3 color = textureGrad(first, uv, dx, dy).rgb;
	if(season_mix > 0.0) color = mix(color, textureGrad(season_color_second, uv, dx, dy).rgb, season_mix);
	return color;
}

float winter_amount(vec2 uv, vec2 dx, vec2 dy) {
	// FUN_1412ef5d0: the larger of the provinces' winter and the permanent-snow base (terrain index 16).
	vec2 field = textureGrad(winter_field, uv, dx, dy).rg;
	return max(field.g, field.r * winter_snow);
}

vec3 snow_surface(vec3 color, inout vec3 normal, vec2 uv, vec2 dx, vec2 dy, vec2 map_size, float altitude) {
	float dose = winter_amount(uv, dx, dy);
	float slope = clamp((normal.y - .7) * 10.0, 0.0, 1.0);
	float gate = clamp(altitude - 18.0, 0.0, 1.0) * slope;
	if(dose <= 0.0 || gate <= 0.0) return color;
	vec2 macro_repeat = max(vec2(1.0), round(map_size / 100.0));
	vec2 fine_repeat = max(vec2(1.0), round(map_size / 10.0));
	float broad = textureGrad(snow_noise, uv * macro_repeat, dx * macro_repeat, dy * macro_repeat).r;
	float fine = textureGrad(snow_noise, uv * fine_repeat, dx * fine_repeat, dy * fine_repeat).r;
	float ridge = clamp(altitude - 22.0, 0.0, 1.0) * smoothstep(.90, .92, normal.y);
	broad = min(1.0, broad + ridge * dose);
	float frost = max(0.0, min(1.0, broad + .5) + dose - 1.0);
	float snow = clamp(5.0 * (broad + dose - 1.0), 0.0, 1.0);
	float cover = gate * min(1.0, frost + snow) * min(1.0, dose * 2.25);
	normal = normalize(normal + vec3(0.0, cover, 0.0));
	return mix(color, vec3(.7 * (.9 + .1 * fine)), cover);
}

vec3 snow_foliage(vec3 color, inout vec3 normal, vec2 uv) {
	float dose = winter_amount(uv, dFdx(uv), dFdy(uv));
	float cover = clamp((normal.y + dose - 1.0) * dose * 5.5, 0.0, 1.0) * smoothstep(.60, .62, normal.y);
	normal = normalize(normal + vec3(0.0, cover, 0.0));
	return mix(color, vec3(.7), cover);
}
)GLSL";
}
}
