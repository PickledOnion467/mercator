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
		if(!province.pixel_count || province.sea || province.lake || province.wasteland) continue;
		if(!sdk.owner[id]) {
			glm::vec2 port{-1.f};
			const auto from = raster.geometry.begin(uint16_t(id)), to = raster.geometry.end(uint16_t(id));
			if(coordinates(geo.port(id), port) && std::any_of(from, to, [&](auto const& edge) { return raster.provinces[edge.to].sea; }))
				catalog.unowned_ports.emplace_back(id, port);
			continue;
		}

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
		// Every province with a sea neighbour has its port at positions.txt's port point, whatever pixel lies under it:
		// London's (2813, 1547) falls on Kent by a pixel's rounding, yet EU4 docks London's fleets there.
		glm::vec2 port{-1.f};
		const auto port_point = geo.port(id);
		const bool in_map = port_point.defined() && port_point.x >= 0 && port_point.x < raster.width &&
			port_point.image_y(raster.height) >= 0 && port_point.image_y(raster.height) < raster.height;
		if(in_map) coordinates(port_point, port);
		if(in_map && std::any_of(from, to, [&](auto const& edge) { return raster.provinces[edge.to].sea; }))
			catalog.sites.push_back({port, id, preview_site_type::port});
	}
}
}
