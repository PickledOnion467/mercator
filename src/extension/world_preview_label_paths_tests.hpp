#pragma once

namespace extension {
namespace {
void verify_preview_label_paths() {
	// Offset a horizontal baseline inside a continuous land strip. The offshore island must not extend it.
	const auto chord = trace_label_chord({50.f, 10.f}, {1.f, 0.f}, 80.f, [](glm::vec2 p) {
		return (p.x >= 20.f && p.x <= 110.f) || p.x >= 125.f;
	});
	if(std::abs(chord.center.x - 65.f) > 1.f || std::abs(chord.width - 90.f) > 1.f)
		throw std::runtime_error("Territorial label chord crossed water or lost asymmetric clearance");
	constexpr unsigned width = 168, height = 112;
	preview_catalog fixture;
	fixture.countries.resize(3);
	fixture.countries[1].position = {.50f, .32f};
	fixture.countries[1].capital = 1;
	std::vector<uint16_t> pixels(width * height);
	for(unsigned y = 0; y < height; ++y) for(unsigned x = 0; x < width; ++x) {
		const float dx = float(x) - 80.f;
		const float bow = 34.f + dx * dx * .008f;
		if((x >= 14 && x <= 147 && std::abs(float(y) - bow) <= 8.f) ||
				(x >= 146 && x < 166 && y >= 8 && y < 25))
			pixels[y * width + x] = 1;
		if((x < 28 || x >= 142) && y >= 83 && y < 105) pixels[y * width + x] = 2;
	}
	const std::array<uint16_t, 3> owners{0, 1, 2};
	build_preview_label_paths(fixture, width, height, pixels, owners);
	const auto& crescent = fixture.countries[1];
	const auto& wrapped = fixture.countries[2];
	// A component may carry two candidates (its territory arc, then its route); both share its interior point.
	const auto components = [&](preview_country const& country) {
		std::vector<glm::vec2> seen;
		for(auto i = country.first_path; i < country.last_path; ++i)
			if(!fixture.label_paths[i].whole_country &&
					std::ranges::find(seen, fixture.label_paths[i].interior) == seen.end()) seen.push_back(fixture.label_paths[i].interior);
		return seen.size();
	};
	if(components(crescent) != 2 || components(wrapped) != 1)
		throw std::runtime_error("Label component extraction joined disconnected land or broke wrapping");
	// Each country first offers one arc over all its territory; the per-piece candidates follow it.
	const auto piece = [&](preview_country const& country) {
		auto i = country.first_path;
		while(i < country.last_path && fixture.label_paths[i].whole_country) ++i;
		return i;
	};
	if(!fixture.label_paths.at(crescent.first_path).whole_country)
		throw std::runtime_error("A country did not offer one arc over its whole territory first");
	const auto primary = fixture.label_paths.at(piece(crescent));
	const auto curve = std::span<const glm::vec2>(fixture.label_points).subspan(primary.first_point, primary.point_count);
	if(curve.size() < 12 || (curve.front().y + curve.back().y) * .5f - curve[curve.size() / 2].y < .075f)
		throw std::runtime_error("Territorial label path failed to follow the curved inland route");
	const auto seam = fixture.label_paths.at(piece(wrapped));
	auto island = primary;
	for(auto i = crescent.first_path; i < crescent.last_path; ++i)
		if(!fixture.label_paths[i].whole_country && fixture.label_paths[i].interior != primary.interior) island = fixture.label_paths[i];
	if(primary.land_texels <= island.land_texels || !island.land_texels || seam.land_texels != 54 * 22)
		throw std::runtime_error("Label footprints lost component area or counted the map seam twice");
	const auto across = std::span<const glm::vec2>(fixture.label_points).subspan(seam.first_point, seam.point_count);
	if(across.size() < 4 || std::floor(across.front().x) == std::floor(across.back().x) ||
			std::abs(across.front().x - across.back().x) > .3f)
		throw std::runtime_error("Label path took the wrong longitude across the date line");
	const auto original = fixture.label_points;
	build_preview_label_paths(fixture, width, height, pixels, owners);
	if(original != fixture.label_points) throw std::runtime_error("Label paths were not deterministic on rebuild");
}
}
}
