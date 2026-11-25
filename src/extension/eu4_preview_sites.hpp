#pragma once

namespace extension {
inline unsigned historical_fort_level(mercator::eu4::script::Document const& document, uint32_t date) {
	constexpr std::array<std::string_view, 4> names{"fort_15th", "fort_16th", "fort_17th", "fort_18th"};
	std::array<bool, names.size()> active{};
	const auto apply = [&](uint32_t parent) {
		for(auto key = document.nodes[parent].first_child; key; key = document.nodes[key].next_sibling) {
			const auto& node = document.nodes[key];
			const auto match = std::find(names.begin(), names.end(), node.key);
			if(match != names.end() && !node.block && (node.value == "yes" || node.value == "no"))
				active[size_t(match - names.begin())] = node.value == "yes";
		}
	};
	apply(0);
	std::vector<std::pair<uint32_t, uint32_t>> dated;
	for(auto child = document.nodes[0].first_child; child; child = document.nodes[child].next_sibling) {
		const auto& node = document.nodes[child];
		const auto when = mercator::eu4::script::date_key(node.key);
		if(node.block && when && when <= date) dated.emplace_back(when, child);
	}
	std::stable_sort(dated.begin(), dated.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
	for(const auto& event : dated) apply(event.second);
	for(auto level = unsigned(active.size()); level; --level)
		if(active[level - 1]) return level;
	return 0;
}

inline void read_preview_sites(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		preview_catalog& catalog) {
	const auto& raster = sdk.map;
	auto const& geo = sdk.geography;
	std::vector<std::filesystem::path> history(raster.provinces.size());
	for(auto const& path : files.list("history/provinces", ".txt")) {
		const auto filename = path.filename().native();
		const auto prefix_end = filename.find_first_not_of(L"0123456789");
		if(prefix_end == 0 || prefix_end == filename.npos || (filename[prefix_end] != L' ' && filename[prefix_end] != L'-'))
			continue;
		unsigned id = 0;
		for(size_t i = 0; i < prefix_end && id < history.size(); ++i)
			id = id * 10 + unsigned(filename[i] - L'0');
		if(id < history.size()) history[id] = path;
	}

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
