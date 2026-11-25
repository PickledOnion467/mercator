#pragma once

namespace extension {
inline void collect_preview_models(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		preview_catalog& catalog) {
	const auto parse = [&](std::filesystem::path const& path) {
		const auto local = files.resolve(path);
		const auto text = local.empty() ? std::string{} : read_pdx_asset(local);
		return mercator::eu4::script::parse(text);
	};
	const auto entities = parse("gfx/entities/buildings.asset");
	const auto bindings = parse("interface/assets/buildings.gfx");
	const auto positions = parse("map/positions.txt");
	std::vector<std::string> cultures(catalog.countries.size());
	for(size_t i = 1; i < cultures.size(); ++i) {
		if(!catalog.countries[i].owned) continue;
		const auto path = std::filesystem::path(sdk.countries[i].definition);
		cultures[i] = parse("common" / path).scalar(0, "graphical_culture");
	}
	struct rotations { float city = 0.f, port = 0.f; };
	std::vector<rotations> angles(sdk.owner.size());
	for(uint32_t id = positions.nodes[0].first_child; id; id = positions.nodes[id].next_sibling) {
		const auto& key = positions.nodes[id].key;
		unsigned original = 0;
		const auto [last, error] = std::from_chars(key.data(), key.data() + key.size(), original);
		if(error != std::errc{} || last != key.data() + key.size() || original >= angles.size()) continue;
		for(uint32_t child = positions.nodes[id].first_child; child; child = positions.nodes[child].next_sibling) {
			if(positions.nodes[child].key != "rotation") continue;
			unsigned slot = 0;
			for(uint32_t item = positions.nodes[child].first_child; item; item = positions.nodes[item].next_sibling, ++slot) {
				if(slot > 3) break;
				if(slot != 0 && slot != 3) continue;
				const auto& token = positions.nodes[item].value;
				float angle = 0.f;
				const auto [after, ec] = std::from_chars(token.data(), token.data() + token.size(), angle);
				if(ec != std::errc{} || after != token.data() + token.size() || !std::isfinite(angle)) continue;
				if(slot == 0) angles[original].city = angle;
				else angles[original].port = angle;
			}
			break;
		}
	}

	struct resolved { std::string entity; unsigned model; };
	std::vector<resolved> lookups;
	const auto model_for = [&](std::string const& entity) -> unsigned {
		for(auto const& lookup : lookups) if(lookup.entity == entity) return lookup.model;
		unsigned result = UINT_MAX;
		std::string_view mesh, entity_name = entity;
		for(unsigned depth = 0; depth < 8 && !entity_name.empty() && mesh.empty(); ++depth) {
			const auto previous = entity_name;
			entity_name = {};
			for(uint32_t node = 1; node < entities.nodes.size(); ++node) {
				if(entities.nodes[node].key != "entity" || entities.scalar(node, "name") != previous) continue;
				mesh = entities.scalar(node, "pdxmesh");
				entity_name = entities.scalar(node, "clone");
				break;
			}
		}
		for(uint32_t node = 1; !mesh.empty() && node < bindings.nodes.size(); ++node) {
			if(bindings.nodes[node].key != "pdxmesh" || bindings.scalar(node, "name") != mesh) continue;
			const auto relative = std::filesystem::path(simple_fs::utf8_to_native(bindings.scalar(node, "file"))).lexically_normal();
			const auto scale_token = bindings.scalar(node, "scale");
			float scale = 1.f;
			if(!scale_token.empty()) {
				const auto [after, ec] = std::from_chars(scale_token.data(), scale_token.data() + scale_token.size(), scale);
				if(ec != std::errc{} || after != scale_token.data() + scale_token.size()) break;
			}
			if(relative.empty() || relative.has_root_path() || *relative.begin() != L"gfx" || relative.extension() != L".mesh" ||
					std::find(relative.begin(), relative.end(), std::filesystem::path(L"..")) != relative.end() ||
					!std::isfinite(scale) || scale <= 0.f || scale > 25.f)
				break;
			const auto path = files.resolve(relative);
			if(path.empty()) break;
			const auto same = std::find_if(catalog.models.begin(), catalog.models.end(), [&](auto const& descriptor) {
				return descriptor.path == path && descriptor.scale == scale;
			});
			result = unsigned(same - catalog.models.begin());
			if(same == catalog.models.end()) catalog.models.push_back({path, scale});
			break;
		}
		lookups.push_back({entity, result});
		return result;
	};
	constexpr std::array<std::string_view, 4> forts{"_fort_15th", "_fort_16th", "_fort_17th", "_fort_18th"};
	for(auto& site : catalog.sites) {
		const auto& culture = cultures.at(sdk.owner[site.original_id]);
		if(culture.empty()) continue;
		std::string entity = culture;
		switch(site.type) {
		case preview_site_type::city: entity += "_city_0"; break;
		case preview_site_type::port: entity += "_port"; break;
		case preview_site_type::fort: entity += forts.at(site.level - 1); break;
		}
		site.model = model_for(entity);
		const auto rot = angles[site.original_id];
		site.rotation = site.type == preview_site_type::port ? rot.port : rot.city;
	}
}
}
