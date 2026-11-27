#pragma once
#include <map>

namespace extension {
inline std::string normalize_preview_graphics_paths(std::string source) {
	for(size_t i = 0; i < source.size(); ++i) {
		if(source[i] == '#') {
			i = source.find('\n', i);
			if(i == source.npos) break;
			continue;
		}
		if(source[i] != '"') continue;
		++i;
		const auto start = std::string_view(source).substr(i);
		const bool path = start.starts_with("gfx/") || start.starts_with("gfx\\");
		for(; i < source.size() && source[i] != '"'; ++i) {
			if(source[i] != '\\' || i + 1 == source.size()) continue;
			if(!path || source[i + 1] == '"') {
				++i;
			} else {
				source[i] = '/';
				if(source[i + 1] == '\\') source[++i] = '/';
			}
		}
	}
	return source;
}

inline std::optional<float> preview_asset_number(std::string_view token) {
	if(token.ends_with('f')) token.remove_suffix(1);
	if(token.starts_with('+')) token.remove_prefix(1);
	if(token.empty()) return std::nullopt;
	float value = 0.f;
	const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
	if(error != std::errc{} || end != token.data() + token.size() || !std::isfinite(value)) return std::nullopt;
	return value;
}

using preview_model_definition = std::pair<mercator::eu4::script::Document const*, uint32_t>;

class preview_model_definitions {
	using document = mercator::eu4::script::Document;
	std::vector<document> documents;
	std::map<std::string_view, std::pair<size_t, uint32_t>> names;

public:
	preview_model_definitions(mercator::eu4::DataFiles const& files, std::filesystem::path const& folder,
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

template<class FindEntity, class FindBinding>
unsigned resolve_preview_model(mercator::eu4::DataFiles const& files, FindEntity find_entity, FindBinding find_binding,
		std::string_view entity, preview_catalog& catalog) {
	std::string_view mesh;
	for(unsigned depth = 0; depth < 8 && !entity.empty() && mesh.empty(); ++depth) {
		const auto [doc, node] = find_entity(entity);
		if(!doc) return UINT_MAX;
		mesh = doc->scalar(node, "pdxmesh");
		entity = doc->scalar(node, "clone");
	}
	if(mesh.empty()) return UINT_MAX;
	const auto [doc, node] = find_binding(mesh);
	if(!doc) return UINT_MAX;
	const auto relative = std::filesystem::path(simple_fs::utf8_to_native(doc->scalar(node, "file"))).lexically_normal();
	const auto token = doc->scalar(node, "scale");
	const auto scale = token.empty() ? std::optional(1.f) : preview_asset_number(token);
	if(relative.empty() || relative.has_root_path() || *relative.begin() != L"gfx" || relative.extension() != L".mesh" ||
			std::find(relative.begin(), relative.end(), std::filesystem::path(L"..")) != relative.end() ||
			!scale || *scale <= 0.f || *scale > 25.f)
		return UINT_MAX;
	const auto path = files.resolve(relative);
	if(path.empty()) return UINT_MAX;
	const auto found = std::ranges::find_if(catalog.models, [&](auto const& model) {
		return model.path == path && model.asset_path == relative && model.scale == *scale && !model.cutout;
	});
	const auto index = unsigned(found - catalog.models.begin());
	if(found == catalog.models.end()) catalog.models.push_back({path, relative, *scale});
	return index;
}
inline void collect_preview_models(mercator::eu4::DataFiles const& files, mercator::eu4::Scenario const& sdk,
		preview_model_definitions const& entities, preview_model_definitions const& bindings, preview_catalog& catalog,
		std::span<const uint16_t> compact_to_source = {}, float map_height = 0.f) {
	const auto parse = [&](std::filesystem::path const& path) {
		const auto local = files.resolve(path);
		const auto text = local.empty() ? std::string{} : read_pdx_asset(local);
		return mercator::eu4::script::parse(text);
	};
	const auto positions = parse("map/positions.txt");
	std::vector<std::string> cultures(catalog.countries.size());
	for(size_t i = 1; i < cultures.size(); ++i) {
		if(!catalog.countries[i].owned) continue;
		const auto path = std::filesystem::path(sdk.countries[i].definition);
		cultures[i] = parse("common" / path).scalar(0, "graphical_culture");
	}
	struct rotations { float city = 0.f, port = 0.f; };
	std::vector<rotations> angles(sdk.owner.size());
	std::vector<preview_province_text> texts(sdk.owner.size());
	const auto numbers = [&](uint32_t list) {
		std::vector<float> values;
		for(uint32_t item = positions.nodes[list].first_child; item; item = positions.nodes[item].next_sibling) {
			const auto& token = positions.nodes[item].value;
			float value = 0.f;
			const auto [after, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
			values.push_back(ec == std::errc{} && after == token.data() + token.size() && std::isfinite(value) ? value : NAN);
		}
		return values;
	};
	for(uint32_t id = positions.nodes[0].first_child; id; id = positions.nodes[id].next_sibling) {
		const auto& key = positions.nodes[id].key;
		unsigned original = 0;
		const auto [last, error] = std::from_chars(key.data(), key.data() + key.size(), original);
		if(error != std::errc{} || last != key.data() + key.size() || original >= angles.size()) continue;
		// The third slot of position, rotation and height places the province's name.
		for(uint32_t child = positions.nodes[id].first_child; child; child = positions.nodes[child].next_sibling) {
			const auto& field = positions.nodes[child].key;
			const auto values = field == "position" || field == "rotation" || field == "height" ? numbers(child) : std::vector<float>{};
			auto& text = texts[original];
			if(field == "position" && values.size() >= 6 && std::isfinite(values[4]) && std::isfinite(values[5])) {
				text.position = {values[4], map_height - values[5]};
				text.authored = map_height > 0.f;
			} else if(field == "rotation" && values.size() >= 3 && std::isfinite(values[2])) {
				text.rotation = values[2];
			} else if(field == "height" && values.size() >= 3 && std::isfinite(values[2]) && values[2] > 0.f) {
				text.height = values[2];
			}
		}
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

	catalog.province_texts.assign(compact_to_source.size(), {});
	for(size_t id = 1; id < compact_to_source.size(); ++id)
		if(compact_to_source[id] < texts.size()) catalog.province_texts[id] = texts[compact_to_source[id]];

	std::vector<std::pair<std::string, unsigned>> lookups;
	const auto model_for = [&](std::string const& entity) {
		for(auto const& [name, model] : lookups) if(name == entity) return model;
		const auto model = resolve_preview_model(files, std::cref(entities), std::cref(bindings), entity, catalog);
		lookups.emplace_back(entity, model);
		return model;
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
