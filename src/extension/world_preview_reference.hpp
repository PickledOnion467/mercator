#pragma once
#include <sstream>

namespace extension {
namespace {
struct preview_reference_landmark {
	std::string name;
	glm::dvec2 map, pixel;
};
struct preview_reference_view {
	std::string name;
	std::vector<preview_reference_landmark> landmarks;
};

std::vector<preview_reference_view> read_preview_reference(std::istream& in, glm::vec2 size, glm::vec2 viewport) {
	constexpr std::string_view header = "view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y";
	std::string row;
	if(!std::getline(in, row) || row != header) throw std::runtime_error("Invalid reference landmark header");
	const auto valid_name = [](std::string_view name) {
		return !name.empty() && name.size() <= 64 && name.find_first_not_of(
			"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == name.npos;
	};
	std::vector<preview_reference_view> views;
	for(unsigned line = 2; std::getline(in, row); ++line) {
		if(row.empty() || row.front() == '#') continue;
		const auto invalid = [line] { throw std::runtime_error("Invalid reference landmark at line " + std::to_string(line)); };
		std::istringstream cells(row);
		std::array<std::string, 6> fields;
		for(auto& field : fields) if(!std::getline(cells, field, '\t')) invalid();
		if(row.back() == '\t' || cells.peek() != std::char_traits<char>::eof() ||
				!valid_name(fields[0]) || !valid_name(fields[1])) invalid();
		std::array<double, 4> coordinates{};
		for(size_t i = 0; i < coordinates.size(); ++i) {
			auto const& field = fields[i + 2];
			const auto [last, error] = std::from_chars(field.data(), field.data() + field.size(), coordinates[i]);
			if(error != std::errc{} || last != field.data() + field.size() || !std::isfinite(coordinates[i])) invalid();
		}
		preview_reference_landmark point{fields[1], {coordinates[0], coordinates[1]}, {coordinates[2], coordinates[3]}};
		const auto outside = [](glm::dvec2 at, glm::dvec2 limit) {
			return at.x < 0. || at.y < 0. || at.x >= limit.x || at.y >= limit.y;
		};
		if(outside(point.map, size) || outside(point.pixel, viewport)) invalid();
		auto target = std::ranges::find(views, fields[0], &preview_reference_view::name);
		if(target == views.end()) {
			if(views.size() == 128) invalid();
			target = views.insert(views.end(), {fields[0], {}});
		}
		if(target->landmarks.size() == 64 ||
				std::ranges::any_of(target->landmarks, [&](auto const& known) {
					return known.name == point.name || known.map == point.map || known.pixel == point.pixel;
				})) invalid();
		target->landmarks.push_back(std::move(point));
	}
	if(in.bad() || views.empty()) throw std::runtime_error("Reference landmark file has no readable views");
	for(auto const& view : views) {
		if(view.landmarks.size() < 3) throw std::runtime_error("Reference view needs at least three landmarks: " + view.name);
		const auto a = view.landmarks[0].pixel, b = view.landmarks[1].pixel - a;
		if(std::ranges::none_of(view.landmarks, [&](auto const& point) {
			const auto c = point.pixel - a;
			return std::abs(b.x * c.y - b.y * c.x) >= 4.;
		})) throw std::runtime_error("Reference view landmarks are collinear: " + view.name);
	}
	return views;
}

struct preview_reference_camera {
	glm::vec2 center, units_per_pixel;
	float perspective_per_pixel;
};

preview_reference_camera read_preview_camera(std::istream& input, glm::vec2 size, glm::vec2 viewport) {
	constexpr std::string_view header = "width\theight\tcenter_x\tcenter_y\tunits_per_pixel_x\tunits_per_pixel_y\tperspective_per_pixel";
	std::string line;
	if(!std::getline(input, line) || line != header || !std::getline(input, line))
		throw std::runtime_error("Invalid calibrated camera header or row");
	std::array<float, 7> values{};
	std::istringstream row(line);
	if(line.empty() || line.back() == '\t') throw std::runtime_error("Invalid calibrated camera row");
	for(auto& value : values) {
		std::string field;
		if(!std::getline(row, field, '\t')) throw std::runtime_error("Missing calibrated camera value");
		const auto [end, error] = std::from_chars(field.data(), field.data() + field.size(), value);
		if(error != std::errc{} || end != field.data() + field.size() || !std::isfinite(value))
			throw std::runtime_error("Invalid calibrated camera value");
	}
	if(row.peek() != std::char_traits<char>::eof() || std::getline(input, line) || input.bad())
		throw std::runtime_error("Unexpected calibrated camera data");
	const auto [width, height, x, y, a, b, k] = values;
	if(glm::vec2(width, height) != viewport || x < 0.f || x >= size.x || y < 0.f || y >= size.y ||
			!(a > 0.f && a < b && k > 0.f) || k * (height * .5f + 4.f) >= 1.f)
		throw std::runtime_error("Calibrated camera does not fit the map and viewport");
	const preview_camera pose(size, viewport, {a, b}, k);
	if(!std::isfinite(pose.distance) || pose.distance < .1f || pose.near_plane >= pose.far_plane || !std::isfinite(pose.pixels_per_texel))
		throw std::runtime_error("Invalid calibrated camera projection");
	return {{x, y}, {a, b}, k};
}

struct preview_reference_fit {
	glm::vec2 center{}; // Normalized preview camera position.
	float zoom = 1.f;
	bool perspective = false;
	double squared_error = std::numeric_limits<double>::infinity();
};

glm::dvec2 reference_wrapped_delta(glm::dvec2 from, glm::dvec2 to, double width) {
	auto delta = to - from;
	delta.x -= width * std::floor(delta.x / width + .5);
	return delta;
}

template<class Height>
glm::vec2 project_preview_reference(preview_camera const& camera, preview_reference_fit const& fit,
		glm::dvec2 point, Height height) {
	const auto offset = reference_wrapped_delta(glm::dvec2(fit.center) * glm::dvec2(camera.size), point, camera.size.x);
	return camera.screen({glm::vec2(offset), height(fit.zoom, point)});
}

template<class Height, class Peak>
preview_reference_fit fit_preview_reference(preview_camera_profile const& profile, glm::vec2 size, glm::vec2 viewport,
		float minimum_zoom, std::span<const preview_reference_landmark> points, Height height, Peak peak) {
	preview_reference_fit best;
	for(bool perspective : {false, true}) {
		preview_reference_fit chosen;
		const auto try_zoom = [&](float zoom) {
			const preview_camera camera(profile, size, viewport, zoom, peak(zoom), perspective);
			glm::dvec2 center{}, first{};
			for(size_t i = 0; i < points.size(); ++i) {
				auto const& point = points[i];
				const auto implied = point.map - camera.at_height(glm::vec2(point.pixel), height(zoom, point.map));
				if(i == 0) first = implied;
				center += reference_wrapped_delta(first, implied, size.x);
			}
			center = (first + center / double(points.size())) / glm::dvec2(size);
			center.x -= std::floor(center.x);
			center.y = std::clamp(center.y, 0., 1.);
			preview_reference_fit candidate{glm::vec2(center), zoom, perspective, 0.};
			for(auto const& point : points) {
				const auto residual = glm::dvec2(project_preview_reference(camera, candidate, point.map, height)) - point.pixel;
				candidate.squared_error += glm::dot(residual, residual);
			}
			if(candidate.squared_error < chosen.squared_error) chosen = candidate;
		};

		const float min_zoom = std::log(minimum_zoom), max_zoom = std::log(preview_camera::closest_zoom);
		float step = (max_zoom - min_zoom) / 64.f;
		for(unsigned i = 0; i <= 64; ++i) try_zoom(std::exp(min_zoom + float(i) * step));
		for(unsigned pass = 0; pass < 6; ++pass) {
			const float center = std::log(chosen.zoom);
			step *= .25f;
			for(int offset = -4; offset <= 4; ++offset)
				try_zoom(std::exp(std::clamp(center + float(offset) * step, min_zoom, max_zoom)));
		}
		if(chosen.squared_error < best.squared_error) best = chosen;
	}
	return best;
}

void verify_preview_reference() {
	constexpr glm::vec2 size{1000.f, 420.f}, viewport{1440.f, 800.f};
	const auto camera_header = "width\theight\tcenter_x\tcenter_y\tunits_per_pixel_x\tunits_per_pixel_y\tperspective_per_pixel\n";
	std::istringstream calibration(std::string(camera_header) + "1440\t800\t990\t203\t0.04\t0.06\t0.00045\n");
	const auto plane = read_preview_camera(calibration, size, viewport);
	const preview_camera registered(size, viewport, plane.units_per_pixel, plane.perspective_per_pixel);
	for(const auto pixel : {glm::vec2(50.5f, 60.5f), viewport * .5f, glm::vec2(1380.5f, 750.5f)}) {
		const auto screen_delta = pixel - viewport * .5f;
		const auto expected = screen_delta * plane.units_per_pixel /
			(1.f + plane.perspective_per_pixel * screen_delta.y);
		const auto point = registered.at_height(pixel, 0.);
		if(glm::distance(point, glm::dvec2(expected)) > .00003 || glm::distance(registered.screen({glm::vec2(point), 0.f}), pixel) > .0003f)
			throw std::runtime_error("Calibrated camera changed the reference plane coordinates");
	}
	for(auto invalid : {
		"1439\t800\t990\t203\t0.04\t0.06\t0.00045\n",
		"1440\t800\t990\t203\t0.04\t0.06\t0.0045\n",
		"1440\t800\t990\t203\t0.04\t0.06\t0.00045\textra\n"
	}) {
		bool rejected = false;
		try {
			std::istringstream malformed(std::string(camera_header) + invalid);
			read_preview_camera(malformed, size, viewport);
		} catch(std::runtime_error const&) { rejected = true; }
		if(!rejected) throw std::runtime_error("Invalid calibrated camera accepted");
	}
	std::istringstream input("view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y\n"
		"test\ta\t12\t198\t10\t20\n"
		"test\tb\t977\t190\t100\t30\n"
		"test\tc\t995\t217\t50\t120\n"
		"test\td\t26\t207\t81\t130\n");
	auto views = read_preview_reference(input, size, viewport);
	auto& points = views.front().landmarks;
	const auto height = [](float, glm::dvec2 p) { return p.y < 203. ? 2.f : 5.f; };
	const auto peak = [](float) { return 5.f; };
	const preview_camera_profile profile{};
	for(bool perspective : {false, true}) {
		const preview_reference_fit expected{{.995f, .48f}, 21.5f, perspective, 0.};
		const preview_camera generated(profile, size, viewport, expected.zoom, peak(expected.zoom), perspective);
		for(auto& point : points) point.pixel = project_preview_reference(generated, expected, point.map, height);
		const auto fit = fit_preview_reference(profile, size, viewport, .7f, points, height, peak);
		if(fit.perspective != perspective || std::abs(fit.zoom - expected.zoom) > .01f || fit.squared_error > .02)
			throw std::runtime_error("Reference fit failed to recover a wrapped synthetic camera");
	}
	for(auto bad : {
			"view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y\n../x\ta\t0\t0\t1\t2\n",
			"view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y\nview\ta\t0\t0\tnan\t2\n",
			"view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y\nview\ta\t0\t0\t1\t2\textra\n",
			"view\tlandmark\tmap_x\tmap_y\tscreen_x\tscreen_y\nview\ta\t0\t0\t1\t2\n"
	}) {
		bool rejected = false;
		try {
			std::istringstream malformed(bad);
			read_preview_reference(malformed, size, viewport);
		} catch(std::runtime_error const&) { rejected = true; }
		if(!rejected) throw std::runtime_error("Malformed reference landmark file accepted");
	}
}
}
}
