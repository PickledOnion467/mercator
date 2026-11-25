#pragma once

namespace extension {
inline int preview_season_day(std::string_view token) {
	const auto year_end = token.find('.');
	if(year_end == token.npos) return -1;
	token.remove_prefix(year_end + 1);
	const auto month_end = token.find('.');
	if(month_end == token.npos) return -1;
	unsigned month = 0, day = 0;
	const auto a = std::from_chars(token.data(), token.data() + month_end, month);
	const auto b = std::from_chars(token.data() + month_end + 1, token.data() + token.size(), day);
	if(a.ec != std::errc{} || a.ptr != token.data() + month_end || b.ec != std::errc{} || b.ptr != token.data() + token.size())
		return -1;
	return preview_day_of_year(month, day);
}

template<size_t N>
bool read_preview_season_windows(mercator::eu4::script::Document const& document,
		std::array<std::string_view, N> const& names, std::array<preview_season_window, N>& windows) {
	for(unsigned i = 0; i < names.size(); ++i) {
		const auto sources = document.children(0, names[i]);
		if(sources.empty()) return false;
		const auto node = sources.back();
		const auto first = preview_season_day(document.scalar(node, "start_date"));
		const auto last = preview_season_day(document.scalar(node, "end_date"));
		if(first < 0 || last < 0) return false;
		windows[i] = {first, last};
	}
	return true;
}

inline preview_seasons read_preview_seasons(mercator::eu4::script::Document const& doc) {
	constexpr std::array<std::string_view, 4> seasons{"winter", "spring", "summer", "autumn"};
	constexpr std::array<std::string_view, 3> balances{"colorbalance_north", "colorbalance_center", "colorbalance_south"};
	constexpr std::array<std::string_view, 3> shifts{"hsv_north", "hsv_center", "hsv_south"};
	preview_seasons calendar;
	calendar.loaded = read_preview_season_windows(doc, seasons, calendar.windows);
	for(auto& colors : calendar.balance) colors.fill(glm::vec3(1.f));
	for(auto& colors : calendar.hsv) colors.fill(glm::vec3(0.f, 1.f, 1.f));
	if(!calendar.loaded) return calendar;

	for(unsigned i = 0; i < seasons.size(); ++i) {
		const auto blocks = doc.children(0, seasons[i]);
		const auto read_bands = [&](auto const& bands, auto& output, bool hue_shift) {
			for(unsigned band = 0; band < bands.size(); ++band) {
				const auto matches = doc.children(blocks.back(), bands[band]);
				if(matches.empty()) continue;
				const auto channels = doc.children(matches.back());
				if(channels.size() != 3) continue;
				glm::vec3 color(0.f);
				bool valid = true;
				for(unsigned channel = 0; channel < channels.size(); ++channel) {
					const auto& token = doc.nodes[channels[channel]].value;
					const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), color[channel]);
					const bool hue = hue_shift && channel == 0;
					valid = valid && error == std::errc{} && end == token.data() + token.size() &&
						color[channel] >= (hue ? -6.f : 0.f) && color[channel] <= (hue ? 6.f : 4.f);
				}
				if(valid) output[band] = color;
			}
		};
		read_bands(balances, calendar.balance[i], false);
		read_bands(shifts, calendar.hsv[i], true);
	}
	return calendar;
}

}
