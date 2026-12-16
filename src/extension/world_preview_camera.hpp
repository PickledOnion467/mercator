#pragma once

namespace extension {
namespace {
struct preview_camera_profile {
	float minimum_height = 50.f, maximum_height = 3000.f, rotate_height = 800.f;
	// NGraphics cutoffs FUN_1410a59a0 compares with the camera height (+0x680) each frame: below DRAW_DETAILED_CUTOFF
	// the detailed-map alpha (+0x640, passed to the map renderer FUN_1412db0c0's terrain and borders, and the name layer
	// FUN_140fd7880) rises to 1, above it falls to 0; the trade routes' alpha (+0x100, traderoute.shader's vInfo.z) does the same
	// against DRAW_TRADEROUTES_CUTOFF, or DRAW_TRADEROUTES_CUTOFF_TRADE_MAPMODE in the trade map mode. Each changes
	// by the frame time, so a crossing fades over one second.
	float routes_cutoff = 400.f, trade_routes_cutoff = 3000.f;
	float trade_goods_speed = .02f, trade_goods_rotate_speed = .2f; // the trade boats' pace (FUN_14048c940 binds both)

	static preview_camera_profile from_defines(std::string_view source) {
		const auto value = [&](std::string_view key, float fallback) {
			const auto where = source.find(key);
			if(where == source.npos) return fallback;
			auto term = source.substr(where + key.size());
			const auto equals = term.find_first_not_of(" \t");
			if(equals == term.npos || term[equals] != '=') return fallback;
			term.remove_prefix(equals + 1);
			const auto start = term.find_first_not_of(" \t");
			if(start == term.npos) return fallback;
			float parsed = 0.f;
			const auto result = std::from_chars(term.data() + start, term.data() + term.size(), parsed);
			return result.ec == std::errc{} && std::isfinite(parsed) && parsed > 0.f ? parsed : fallback;
		};
		preview_camera_profile profile{value("CAMERA_MIN_HEIGHT", 50.f), value("CAMERA_MAX_HEIGHT", 3000.f),
			value("CAMERA_MIN_DIST_FOR_ROTATE", 800.f)};
		if(!(profile.minimum_height < profile.rotate_height && profile.rotate_height < profile.maximum_height &&
				profile.minimum_height >= 1.f && profile.maximum_height <= 100000.f)) profile = preview_camera_profile{};
		profile.routes_cutoff = value("DRAW_TRADEROUTES_CUTOFF", 400.f);
		profile.trade_routes_cutoff = value("DRAW_TRADEROUTES_CUTOFF_TRADE_MAPMODE", 3000.f);
		profile.trade_goods_speed = value("TRADE_GOODS_SPEED", .02f);
		profile.trade_goods_rotate_speed = value("TRADE_GOODS_ROTATE_SPEED", .2f);
		return profile;
	}
};

struct preview_camera {
	struct ray { glm::dvec3 origin, direction; };

	static constexpr float closest_zoom = 45.f;
	static constexpr float tan_half_fov = .26794919f;
	glm::vec2 size, viewport;
	glm::mat4 clip{0.f};
	bool perspective = false;
	float distance = 0.f, sine = 0.f, cosine = 1.f, focus_height = 0.f, pixels_per_texel = 1.f;
	float near_plane = 0.f, far_plane = 0.f;

	preview_camera(preview_camera_profile const& profile, glm::vec2 map_size, glm::vec2 window, float zoom,
			float peak, bool allow_tilt) : size(map_size), viewport(window) {
		constexpr float maximum_pitch = .75049158f; // 43 degrees from overhead.
		const auto nominal_distance = overhead_eye_height(zoom);
		const auto reference_scale = size.y / 2048.f;
		const auto start = profile.rotate_height * reference_scale;
		const auto last = size.y / (2.f * tan_half_fov * closest_zoom);
		float weight = 0.f;
		if(allow_tilt && start > last && nominal_distance < start) {
			weight = std::clamp(std::log(start / nominal_distance) / std::log(start / last), 0.f, 1.f);
			weight = weight * weight * (3.f - 2.f * weight);
		}
		perspective = allow_tilt;
		if(perspective) {
			sine = std::sin(maximum_pitch * weight);
			cosine = std::cos(maximum_pitch * weight);
			const auto last_distance = profile.minimum_height * reference_scale / std::cos(maximum_pitch);
			distance = nominal_distance * glm::mix(1.f, last_distance / last, weight);
			near_plane = std::max(.03f, distance * .01f);
			far_plane = std::max(distance * 4.f, profile.maximum_height * reference_scale * .2f);
			focus_height = std::max(0.f, peak + near_plane * 3.f - distance * cosine);
			pixels_per_texel = viewport.y / (2.f * tan_half_fov * distance);
			set_perspective_clip();
		} else {
			pixels_per_texel = viewport.y * zoom / size.y;
			clip[0].x = 2.f * pixels_per_texel / viewport.x;
			clip[1].y = -2.f * pixels_per_texel / viewport.y;
			clip[2].y = -clip[1].y;
			clip[3].w = 1.f;
		}
	}

	// EU4's in-game camera (FUN_14109b830 builds it with FUN_141581880: vertical field of view 0.785 rad, near 5, far 4000).
	// Its eye stands `back` map units south of the point it looks at on the ground (FUN_14109d140 / FUN_14109ec30:
	// camera_tilt x 0.3, the setting defaulting to 100 in FUN_140ad2380) at `height` above it, so the pitch from overhead
	// is atan(back / height). Heights are EU4's: the target is at 0 and the sea surface, Mercator's map plane, at 19
	// (gfx/FX/pdxmap.fxh WATER_HEIGHT; the zoom target height 19.0 in FUN_14109ec30), so the map plane sits 19 above the
	// target. Checked against the five start-fra landmarks of mm_2_political: RMS 6.3 px with nothing fitted.
	static constexpr float eu4_tan_half_fov = .41421356f; // tan(0.785 / 2)
	static constexpr float eu4_sea_level = 19.f;
	float eu4_ground = 0.f; // EU4 height of Mercator's map plane (eu4_sea_level for EU4's camera)
	static preview_camera eu4(glm::vec2 map_size, glm::vec2 window, float height, float back) {
		preview_camera pose(map_size, window);
		pose.perspective = true;
		pose.distance = std::sqrt(height * height + back * back);
		pose.sine = back / pose.distance;
		pose.cosine = height / pose.distance;
		pose.focus_height = -eu4_sea_level;
		pose.eu4_ground = eu4_sea_level;
		pose.pixels_per_texel = window.y / (2.f * eu4_tan_half_fov * pose.distance);
		pose.near_plane = 5.f;
		pose.far_plane = 4000.f;
		pose.set_perspective_clip();
		return pose;
	}

	// Calibrated from the inverse projection of a horizontal map plane through the viewport center.
	preview_camera(glm::vec2 map_size, glm::vec2 window, glm::vec2 units_per_pixel, float perspective_per_pixel)
		: size(map_size), viewport(window), perspective(true) {
		cosine = units_per_pixel.x / units_per_pixel.y;
		sine = std::sqrt(1.f - cosine * cosine);
		distance = units_per_pixel.x * sine / (cosine * perspective_per_pixel);
		pixels_per_texel = 1.f / units_per_pixel.x;
		near_plane = std::max(.03f, distance * .01f);
		far_plane = std::max(distance * 4.f, 600.f * size.y / 2048.f);
		set_perspective_clip();
	}

	float overhead_eye_height(float zoom) const { return size.y / (2.f * tan_half_fov * zoom); }

	preview_camera(glm::vec2 map_size, glm::vec2 window) : size(map_size), viewport(window) {}

	glm::vec3 eye() const { return {0.f, distance * sine, focus_height + distance * cosine}; }

	ray screen_ray(glm::vec2 pixel) const {
		const double scale = double(pixels_per_texel) * distance;
		const auto q = (glm::dvec2(pixel) - glm::dvec2(viewport) * .5) / scale;
		return {glm::dvec3(eye()), {q.x, -sine + q.y * cosine, -cosine - q.y * sine}};
	}

	glm::dvec2 at_height(glm::vec2 pixel, double height) const {
		if(!perspective) return (glm::dvec2(pixel) - glm::dvec2(viewport) * .5) / double(pixels_per_texel) + glm::dvec2(0., height);
		const auto r = screen_ray(pixel);
		const double depth = (height - r.origin.z) / r.direction.z;
		return glm::dvec2(r.origin + depth * r.direction);
	}

	// The point's distance along the view axis in map units (clip w is that distance over `distance`).
	float view_depth(glm::vec3 point) const { return (clip * glm::vec4(point, 1.f)).w * distance; }

	glm::vec2 screen(glm::vec3 point) const {
		const auto p = clip * glm::vec4(point, 1.f);
		if(p.w <= 0.f || (perspective && p.z < -p.w)) return {-100000.f, -100000.f};
		return (glm::vec2(.5f) + glm::vec2(p.x, -p.y) * (.5f / p.w)) * viewport;
	}

	std::array<glm::vec2, 2> visible_bounds(float peak, float margin = 4.f) const {
		std::array bounds{glm::vec2(std::numeric_limits<float>::max()), glm::vec2(std::numeric_limits<float>::lowest())};
		for(float x : {-margin, viewport.x + margin}) for(float y : {-margin, viewport.y + margin}) {
			for(float z : {0.f, peak}) {
				const auto point = glm::vec2(at_height({x, y}, z));
				bounds[0] = glm::min(bounds[0], point);
				bounds[1] = glm::max(bounds[1], point);
			}
		}
		return bounds;
	}

private:
	void set_perspective_clip() {
		const float z_scale = (far_plane + near_plane) / (far_plane - near_plane);
		const float z_offset = -(2.f * far_plane * near_plane) / ((far_plane - near_plane) * distance);
		clip[0].x = 2.f * pixels_per_texel / viewport.x;
		clip[1] = {0.f, -cosine * 2.f * pixels_per_texel / viewport.y, -sine * z_scale / distance, -sine / distance};
		clip[2] = {0.f, sine * 2.f * pixels_per_texel / viewport.y, -cosine * z_scale / distance, -cosine / distance};
		clip[3] = glm::vec4(0.f, 0.f, z_scale + z_offset, 1.f) - clip[2] * focus_height;
	}
};

constexpr char preview_camera_glsl[] = R"GLSL(
uniform mat4 camera_clip;
uniform vec3 camera_eye;
uniform bool camera_perspective;
vec4 project_map_point(vec2 displacement, float elevation) {
	return camera_clip * vec4(displacement, elevation, 1.0);
}
)GLSL";
}
}
