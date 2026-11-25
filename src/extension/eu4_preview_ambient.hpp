#pragma once
#include <map>

namespace extension {
inline std::optional<glm::vec3> preview_asset_vector(mercator::eu4::script::Document const& doc, uint32_t parent,
		std::string_view name) {
	const auto blocks = doc.children(parent, name);
	if(blocks.empty()) return std::nullopt;
	const auto& block = doc.nodes[blocks.back()];
	if(!block.block) return std::nullopt;
	glm::vec3 result(0.f);
	auto node = block.first_child;
	for(unsigned i = 0; i < 3; ++i) {
		if(!node || doc.nodes[node].block || !doc.nodes[node].key.empty()) return std::nullopt;
		const auto value = preview_asset_number(doc.nodes[node].value);
		if(!value) return std::nullopt;
		result[i] = *value;
		node = doc.nodes[node].next_sibling;
	}
	if(node) return std::nullopt;
	return result;
}

struct preview_ambient_source {
	std::string_view entity;
	glm::vec3 at;
	float scale, yaw;
};

template<class Accept>
void for_preview_ground_objects(mercator::eu4::script::Document const& doc, Accept accept) {
	constexpr float radians_per_degree = .01745329251994329577f;
	for(const auto group : doc.children(0, "type")) {
		const auto entity = doc.scalar(group, "type");
		const auto scale_text = doc.scalar(group, "scale");
		const auto scale = scale_text.empty() ? std::optional(1.f) : preview_asset_number(scale_text);
		if(entity.empty() || doc.scalar(group, "use_animation") != "no" || doc.scalar(group, "always_visible") == "yes" ||
				!scale || *scale <= 0.f || *scale > 25.f) continue;
		for(const auto object : doc.children(group, "object")) {
			const auto hidden = doc.scalar(object, "hidden_on_start");
			if(!hidden.empty() && hidden != "no") continue;
			const auto at = preview_asset_vector(doc, object, "position");
			const auto rotation = preview_asset_vector(doc, object, "rotation");
			if(!at || !rotation || rotation->x != 0.f || rotation->z != 0.f) continue;
			accept(preview_ambient_source{entity, *at, *scale, std::remainder(rotation->y, 360.f) * radians_per_degree});
		}
	}
}

class preview_ambient_definitions {
	using document = mercator::eu4::script::Document;
	std::vector<document> documents;
	std::map<std::string_view, std::pair<size_t, uint32_t>> names;

public:
	preview_ambient_definitions(mercator::eu4::DataFiles const& files, std::filesystem::path const& folder,
			std::filesystem::path const& extension, std::string_view kind) {
		const auto list = files.list(folder, extension);
		documents.reserve(list.size());
		for(auto const& relative : list) {
			const auto path = files.resolve(relative);
			auto source = read_pdx_asset(path);
			if(kind == "pdxmesh") source = normalize_preview_graphics_paths(std::move(source));
			auto& doc = documents.emplace_back(mercator::eu4::script::parse(source, mercator::eu4::display_path(path)));
			for(uint32_t i = 1; i < doc.nodes.size(); ++i) {
				if(!doc.nodes[i].block || doc.nodes[i].key != kind) continue;
				const auto name = doc.scalar(i, "name");
				if(!name.empty()) names.insert_or_assign(name, std::pair(documents.size() - 1, i));
			}
		}
	}

	preview_model_definition operator()(std::string_view name) const {
		const auto entry = names.find(name);
		if(entry == names.end()) return {};
		const auto [doc, node] = entry->second;
		return {&documents[doc], node};
	}
};

inline void collect_preview_ground_objects(mercator::eu4::DataFiles const& files, mercator::eu4::Map const& map,
		preview_catalog& catalog) {
	using mercator::eu4::script::parse;
	const auto read = [](std::filesystem::path const& path) {
		return parse(read_pdx_asset(path), mercator::eu4::display_path(path));
	};
	const auto config = read(files.resolve("map/default.map"));
	const auto name = config.scalar(0, "ambient_object");
	const auto relative = name.empty() ? std::filesystem::path(L"ambient_object.txt") :
		std::filesystem::path(simple_fs::utf8_to_native(name)).lexically_normal();
	if(relative.empty() || relative.has_root_path() ||
			std::find(relative.begin(), relative.end(), std::filesystem::path(L"..")) != relative.end()) return;
	const auto ambient_relative = std::filesystem::path(L"map") / relative;
	const auto path = files.resolve(ambient_relative);
	if(path.empty() || !map.width || !map.height) return;
	// A stock placement map is only meaningful with the stock geography.
	const auto bitmap = files.resolve("map/provinces.bmp");
	if(path.lexically_normal() == (catalog.root / ambient_relative).lexically_normal() &&
			bitmap.lexically_normal() != (catalog.root / "map/provinces.bmp").lexically_normal()) return;

	const auto placements = read(path);
	const preview_ambient_definitions entities(files, "gfx/entities", ".asset", "entity");
	const preview_ambient_definitions bindings(files, "interface/assets", ".gfx", "pdxmesh");
	for_preview_ground_objects(placements, [&](preview_ambient_source const& source) {
		const auto y = float(map.height) - source.at.z;
		if(source.at.x < 0.f || source.at.x >= float(map.width) || y < 0.f || y >= float(map.height) ||
				std::abs(source.at.y) > float(map.height)) return;
		const auto id = map.at(unsigned(source.at.x), unsigned(y));
		if(!id || map.provinces[id].sea || map.provinces[id].lake) return;
		const auto model = resolve_preview_model(files, std::cref(entities), std::cref(bindings), source.entity, catalog);
		if(model >= catalog.models.size()) return;
		const auto position = glm::vec2(source.at.x / float(map.width), y / float(map.height));
		const auto item = preview_ground_object{position, model, id, source.scale, source.at.y, source.yaw};
		if(std::ranges::find(catalog.ground_objects, item) == catalog.ground_objects.end())
			catalog.ground_objects.push_back(item);
	});
}
}
