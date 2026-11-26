#pragma once
#include "eu4_preview_history.hpp"

namespace extension {
inline void read_preview_sites(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		preview_catalog& catalog) {
	const auto& raster = sdk.map;
	auto const& geo = sdk.geography;
	const auto history = preview_province_history_paths(files, raster.provinces.size());

	const auto coordinates = [&](mercator::eu4::Point const& point, glm::vec2& normalized) -> unsigned {
		const float y = point.image_y(raster.height);
		if(!point.defined() || !(point.x >= 0 && point.x < raster.width && y >= 0 && y < raster.height))
			return 0;
		normalized = {point.x / raster.width, y / raster.height};
		return raster.at(unsigned(point.x), unsigned(y));
	};
	for(unsigned id = 1; id < raster.provinces.size(); ++id) {
		const auto& province = raster.provinces[id];
		if(!sdk.owner[id] || !province.pixel_count || province.sea || province.lake || province.wasteland) continue;

		glm::vec2 city{};
		if(coordinates(geo.city(id), city) == id) {
			catalog.sites.push_back({city, id, preview_site_type::city});
			const auto& unknown = sdk.provinces[id].unhandled_history_keys;
			if(!history[id].empty() && std::any_of(unknown.begin(), unknown.end(),
					[](auto const& field) { return field.starts_with("fort_"); })) {
				const auto path = files.resolve(history[id]);
				std::ifstream stream(path, std::ios::binary);
				if(!stream) throw std::runtime_error("Cannot read historical fort assignments");
				const std::string source(std::istreambuf_iterator<char>{stream}, {});
				const auto level = historical_fort_level(mercator::eu4::script::parse(source,
					mercator::eu4::display_path(path)), sdk.date);
				if(level) catalog.sites.push_back({city, id, preview_site_type::fort, level});
			}
		}
		const auto from = raster.geometry.begin(uint16_t(id)), to = raster.geometry.end(uint16_t(id));
		glm::vec2 port{};
		const auto port_id = coordinates(geo.port(id), port);
		const auto connected = [&](auto condition) {
			return std::any_of(from, to, [&](auto const& edge) { return raster.provinces[edge.to].sea && condition(edge.to); });
		};
		if(port_id && connected([](auto) { return true; }) &&
				(port_id == id || connected([&](auto neighbor) { return neighbor == port_id; })))
			catalog.sites.push_back({port, id, preview_site_type::port});
	}
}
}
