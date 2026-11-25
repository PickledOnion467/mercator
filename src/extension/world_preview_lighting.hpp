#pragma once

namespace extension {
namespace {
constexpr int preview_world_normal_unit = 6;

char const* preview_color_attachment() {
	GLint framebuffer = 0, encoding = GL_LINEAR;
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
	glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, framebuffer ? GL_COLOR_ATTACHMENT0 : GL_BACK_LEFT,
		GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING, &encoding);
	return encoding == GL_SRGB ? "sRGB" : "linear";
}

struct preview_lighting {
	struct material {
		glm::vec3 diffuse{1.f};
		float ambient, intensity;
	};
	// Direction toward the sun in source map coordinates (east, up, north).
	glm::vec3 sun{2.f / 3.f, 2.f / 3.f, -1.f / 3.f};
	material map{{1.f, 1.f, 1.f}, 0.f, 1.5f}, objects{{1.f, 1.f, 1.f}, .2f, 1.2f};
	std::array<uint8_t, 4> winter_strength{0, 90, 145, 255};
	float season_equator_y = 0.f;
	glm::vec3 distance_fog_color{.5f, .5f, .6f};
	glm::vec3 distance_fog_range{80.f, 150.f, .7f};

	static preview_lighting from_assets(std::string_view defines, std::string_view constants) {
		preview_lighting result;
		constexpr auto trim = [](std::string_view text) {
			constexpr std::string_view whitespace = " \t\r";
			const auto first = text.find_first_not_of(whitespace);
			if(first == text.npos) return std::string_view{};
			return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
		};
		const auto value = [&](std::string_view source, std::string_view key) {
			for(auto start = source.find(key); start != source.npos; start = source.find(key, start + key.size())) {
				const auto new_line = source.rfind('\n', start);
				const auto prefix_start = new_line == source.npos ? 0 : new_line + 1;
				const auto prefix = trim(source.substr(prefix_start, start - prefix_start));
				if(!prefix.empty() && prefix != "NDefines.NGraphics." && prefix != "static const float" &&
						prefix != "static const float3") continue;
				auto assignment = source.substr(start + key.size());
				assignment = trim(assignment.substr(0, assignment.find('\n')));
				if(!assignment.starts_with('=')) continue;
				assignment.remove_prefix(1);
				const auto end = std::min({assignment.find(';'), assignment.find("//"), assignment.find("--")});
				return trim(assignment.substr(0, end));
			}
			return std::string_view{};
		};
		const auto number = [&](std::string_view token, float minimum, float maximum) -> std::optional<float> {
			if(token.ends_with('f')) token.remove_suffix(1);
			if(token.starts_with('+')) token.remove_prefix(1);
			if(token.empty()) return {};
			float parsed = 0.f;
			const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), parsed);
			if(error != std::errc{} || end != token.data() + token.size() || !std::isfinite(parsed) ||
					parsed < minimum || parsed > maximum) return {};
			return parsed;
		};
		const auto scalar = [&](std::string_view source, std::string_view key, float fallback, float minimum, float maximum) {
			auto term = value(source, key);
			if(term.ends_with(',')) {
				term.remove_suffix(1);
				term = trim(term);
			}
			return number(term, minimum, maximum).value_or(fallback);
		};
		const glm::vec3 incoming{
			scalar(defines, "LIGHT_DIRECTION_X", -1.f, -100.f, 100.f),
			scalar(defines, "LIGHT_DIRECTION_Y", -1.f, -100.f, 100.f),
			scalar(defines, "LIGHT_DIRECTION_Z", .5f, -100.f, 100.f)};
		if(glm::length(incoming) > .0001f) result.sun = -glm::normalize(incoming);
		const auto color = [&](std::string_view key, glm::vec3 fallback = glm::vec3(1.f)) {
			auto term = value(constants, key);
			if(!term.starts_with("float3")) return fallback;
			term = trim(term.substr(6));
			if(!term.starts_with('(') || !term.ends_with(')')) return fallback;
			term = term.substr(1, term.size() - 2);
			glm::vec3 rgb(1.f);
			for(int i = 0; i < 3; ++i) {
				const auto comma = term.find(',');
				if((i < 2) != (comma != term.npos)) return fallback;
				const auto channel = number(trim(term.substr(0, comma)), 0.f, 4.f);
				if(!channel) return fallback;
				rgb[i] = *channel;
				if(i < 2) term.remove_prefix(comma + 1);
			}
			return rgb;
		};
		result.map = {color("MAP_LIGHT_DIFFUSE"), scalar(constants, "MAP_AMBIENT", 0.f, 0.f, 1.f),
			scalar(constants, "MAP_LIGHT_INTENSITY", 1.5f, 0.f, 8.f)};
		result.objects = {color("LIGHT_DIFFUSE"), scalar(constants, "AMBIENT", .2f, 0.f, 1.f),
			scalar(constants, "LIGHT_INTENSITY", 1.2f, 0.f, 8.f)};
		result.season_equator_y = scalar(defines, "EQUATOR_COORDINATE_Y", 0.f, 0.f, 65535.f);
		const auto near_fog = scalar(constants, "FOG_BEGIN", 80.f, 0.f, 65535.f);
		const auto far_fog = scalar(constants, "FOG_END", 150.f, 0.f, 65535.f);
		if(far_fog > near_fog) {
			result.distance_fog_range.x = near_fog;
			result.distance_fog_range.y = far_fog;
		}
		result.distance_fog_range.z = scalar(constants, "FOG_MAX", .7f, 0.f, 1.f);
		result.distance_fog_color = glm::clamp(color("FOG_COLOR", result.distance_fog_color), 0.f, 1.f);
		result.winter_strength = {0,
			uint8_t(scalar(defines, "MILD_WINTER_VALUE", 90.f, 0.f, 255.f)),
			uint8_t(scalar(defines, "NORMAL_WINTER_VALUE", 145.f, 0.f, 255.f)),
			uint8_t(scalar(defines, "SEVERE_WINTER_VALUE", 255.f, 0.f, 255.f))};
		return result;
	}

	void bind(GLuint program) const {
		glUseProgram(program);
		glUniform3fv(glGetUniformLocation(program, "scene_sun"), 1, &sun.x);
		glUniform4f(glGetUniformLocation(program, "map_light"), map.diffuse.r * map.intensity,
			map.diffuse.g * map.intensity, map.diffuse.b * map.intensity, map.ambient);
		glUniform4f(glGetUniformLocation(program, "object_light"), objects.diffuse.r * objects.intensity,
			objects.diffuse.g * objects.intensity, objects.diffuse.b * objects.intensity, objects.ambient);
	}
};

constexpr char preview_lighting_glsl[] = R"GLSL(
uniform vec3 scene_sun;
uniform vec4 map_light;
uniform vec4 object_light;

vec3 camera_to_lighting_axes(vec3 value) {
	return vec3(value.x, value.z, -value.y);
}

vec3 geographic_normal(vec3 encoded) {
	// R/G/B carry east/north/up. Geometry and lighting use different axis order.
	vec3 normal = encoded.rbg * 2.0 - 1.0;
	return dot(normal, normal) > .00001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
}

vec3 scene_diffuse(vec3 normal, vec4 material) {
	float incidence = .5 + .5 * clamp(dot(normal, scene_sun), -1.0, 1.0);
	return material.rgb * mix(material.a, 1.0, incidence * incidence);
}

float scene_highlight(vec3 normal, vec3 towards_eye, float exponent) {
	vec3 axes = scene_sun + towards_eye;
	vec3 half_angle = axes * inversesqrt(max(dot(axes, axes), .00001));
	return pow(clamp(dot(half_angle, normal), 0.0, 1.0), exponent);
}

vec3 scene_overlay_delta(vec3 color, vec3 tint) {
	vec3 extent = mix(color, 1.0 - color, greaterThanEqual(tint, vec3(.5)));
	return (2.0 * tint - 1.0) * extent;
}

vec3 scene_mesh_normal(vec3 base, vec4 tangent, vec3 encoded, bool foliage) {
	vec3 local = 2.0 * encoded - 1.0;
	vec3 u = tangent.xyz - base * dot(tangent.xyz, base);
	if(abs(tangent.w) < .5 || dot(u, u) < .00001 || dot(local, local) < .00001) return base;
	u = normalize(u);
	// Buildings invert the sampled green axis and use the opposite bitangent orientation.
	vec3 v = cross(u, base) * tangent.w * (foliage ? 1.0 : -1.0);
	local.y *= foliage ? 1.0 : -1.0;
	return normalize(mat3(u, v, base) * local);
}

float mesh_reflectivity(vec4 packed_mask, bool foliage) {
	return foliage ? 0.0 : 2.0 * packed_mask.a;
}
)GLSL";
}
}
