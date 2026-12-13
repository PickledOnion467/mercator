#pragma once

namespace extension {
enum class preview_season : unsigned { winter, spring, summer, autumn };

struct preview_season_window {
	int first = 0, last = 0;
};

inline int preview_day_of_year(unsigned month, unsigned day) {
	constexpr std::array<int, 13> starts{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
	if(month < 1 || month > 12 || day < 1 || day > unsigned(starts[month] - starts[month - 1]) + (month == 2 ? 1u : 0u))
		return -1;
	return starts[month - 1] + std::min(int(day), starts[month] - starts[month - 1]) - 1;
}

struct preview_season_sample {
	preview_season first = preview_season::summer, second = preview_season::summer;
	float mix = 0.f, snow = 0.f;
};

struct preview_seasons {
	std::array<preview_season_window, 4> windows{};
	std::array<std::array<glm::vec3, 3>, 4> balance{}, hsv{};
	bool loaded = false;

	preview_season_sample sample(sys::year_month_day date) const {
		if(!loaded) return {};
		const auto day = preview_day_of_year(date.month, date.day);
		if(day < 0) return {};
		const auto forward = [](int a, int b) { return (b - a + 365) % 365; };
		unsigned selected = 0;
		for(unsigned i = 1; i < windows.size(); ++i)
			if(forward(windows[i].first, day) < forward(windows[selected].first, day)) selected = i;

		const auto& current = windows[selected];
		const auto start = forward(current.first, day);
		const auto duration = forward(current.first, current.last);
		auto result = preview_season_sample{preview_season(selected), preview_season(selected)};
		if(start > duration) {
			unsigned following = selected;
			int nearest = 365;
			for(unsigned i = 0; i < windows.size(); ++i) {
				const auto distance = forward(current.first, windows[i].first);
				if(distance && distance < nearest) {
					following = i;
					nearest = distance;
				}
			}
			if(following == selected) return result;
			const auto gap = forward(current.last, windows[following].first);
			const auto progress = gap ? std::clamp(float(start - duration) / gap, 0.f, 1.f) : 0.f;
			result.second = preview_season(following);
			result.mix = progress * progress * (3.f - 2.f * progress);
		} else if(result.first == preview_season::winter) {
			// Reproduce a stable weather preview from the authored winter window.
			const auto ramp = std::max(1.f, duration * .25f);
			result.snow = std::clamp(float(std::min(start, duration - start)) / ramp, 0.f, 1.f);
		}
		return result;
	}
};

struct preview_winter_field {
	unsigned width = 0, height = 0;
	std::vector<uint8_t> pixels;
};

// EU4's snow lives in its fog-of-war texture, one texel per 8 x 8 map pixels (FUN_1412ef5d0). Each texel's snow is the
// larger of its provinces' winter value (NGraphics MILD/NORMAL/SEVERE_WINTER_VALUE by winter level) and a fixed
// permanent-snow base, which FUN_1412eebf0 sets to 2 x the number of the cell's terrain.bmp pixels with index 16
// (at most 128). Two channels per texel: red the province winter strength (scaled by the season's snow in the shader),
// green the permanent base.
inline preview_winter_field build_preview_winter_field(unsigned width, unsigned height, std::span<const uint16_t> raster,
		std::span<const uint8_t> provinces, std::array<uint8_t, 4> const& strength, std::span<const uint8_t> terrain = {}) {
	constexpr uint8_t permanent_snow_index = 16;
	const bool winters = std::any_of(provinces.begin(), provinces.end(), [](auto zone) { return zone != 0; });
	const bool has_terrain = terrain.size() == raster.size();
	const bool permanent = has_terrain && std::ranges::find(terrain, permanent_snow_index) != terrain.end();
	if(!width || !height || size_t(width) * height != raster.size() || (!winters && !permanent))
		return {};
	constexpr unsigned span = 8;
	preview_winter_field field;
	field.width = (width + span - 1) / span;
	field.height = (height + span - 1) / span;
	field.pixels.resize(size_t(field.width) * field.height * 2);
	for(unsigned y = 0; y < field.height; ++y) for(unsigned x = 0; x < field.width; ++x) {
		const unsigned x0 = x * span, x1 = std::min(width, x0 + span);
		const unsigned y0 = y * span, y1 = std::min(height, y0 + span);
		unsigned total = 0, snow_pixels = 0;
		for(unsigned py = y0; py < y1; ++py) for(unsigned px = x0; px < x1; ++px) {
			const auto at = size_t(py) * width + px;
			const auto id = raster[at];
			if(id < provinces.size() && provinces[id] < strength.size()) total += strength[provinces[id]];
			if(has_terrain && terrain[at] == permanent_snow_index) ++snow_pixels;
		}
		const auto count = (x1 - x0) * (y1 - y0);
		const auto cell = (size_t(y) * field.width + x) * 2;
		field.pixels[cell] = uint8_t((total + count / 2) / count);
		field.pixels[cell + 1] = uint8_t(std::min(255u, 2 * snow_pixels));
	}
	return field;
}
}
