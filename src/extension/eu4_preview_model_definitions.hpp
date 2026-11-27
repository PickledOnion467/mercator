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
// City sprawl, first version. EU4 builds each city from a culture's city centre (<culture>_city_0-3), sixteen
// houses (<culture>_house_<tier>_<variant>, tiers 1-4) and the development buildings (tax_, production_ and
// manpower_building_01-04), but its rules for choosing and placing them are compiled into eu4.exe. Every number
// below is an estimate from one live 1445 view of Aragon (about 22 px per texel), where cities of development 7,
// 9, 10, 14 and 15 showed about 12, 15, 20, 30 and 35 houses within about 1-2 texels of the centre, and a single
// large building only at Valencia, Barcelona and Zaragoza. See docs/MODEL_COMPATIBILITY.md.
struct preview_sprawl_rules {
	float houses_per_development = 2.f;
	unsigned max_houses = 60;
	unsigned centre_tier_2 = 10, centre_tier_3 = 20; // total development for city_2 and city_3 (city_1 below)
	unsigned development_per_house_tier = 10;          // house tier 1 + total / this, up to 4
	unsigned building_threshold = 5;                    // largest component for one development building
	float inner_radius = .4f, radius_per_root_house = .26f, outer_margin = .3f; // texels
};

template<class ModelFor>
void add_preview_city_sprawl(mercator::eu4::Scenario const& sdk, std::vector<std::string> const& cultures,
		ModelFor&& model_for, preview_catalog& catalog, preview_sprawl_rules const& rules = {}) {
	auto const& map = sdk.map;
	std::vector<preview_site> sprawl;
	for(auto& site : catalog.sites) {
		if(site.type != preview_site_type::city || site.original_id >= sdk.provinces.size()) continue;
		const auto& culture = cultures.at(sdk.owner[site.original_id]);
		if(culture.empty()) continue;
		const auto& history = sdk.provinces[site.original_id];
		const unsigned tax = unsigned(std::max(0, int(history.base_tax))), production = unsigned(std::max(0, int(history.base_production))),
			manpower = unsigned(std::max(0, int(history.base_manpower)));
		const unsigned total = tax + production + manpower;
		// City centre by total development; city_1 and city_0 share a mesh in the stock bindings.
		const unsigned tier = total >= rules.centre_tier_3 ? 3 : total >= rules.centre_tier_2 ? 2 : 1;
		if(const auto centre = model_for(culture + "_city_" + std::to_string(tier)); centre != UINT_MAX) site.model = centre;

		// Deterministic scatter per province (xorshift seeded by the original id).
		uint32_t state = 2463534242u ^ (site.original_id * 2654435761u);
		const auto random = [&] {
			state ^= state << 13; state ^= state >> 17; state ^= state << 5;
			return float(state & 0xffffffu) / float(0x1000000);
		};
		const glm::vec2 size(float(map.width), float(map.height));
		const glm::vec2 centre = site.position * size; // texels, top-origin
		const auto inside = [&](glm::vec2 p) {
			return p.x >= 0.f && p.y >= 0.f && p.x < size.x && p.y < size.y &&
				map.at(unsigned(p.x), unsigned(p.y)) == site.original_id;
		};
		const auto houses = std::min(rules.max_houses, unsigned(std::lround(rules.houses_per_development * float(total))));
		const float outer = rules.inner_radius + rules.outer_margin + rules.radius_per_root_house * std::sqrt(float(houses));
		const auto scatter = [&](unsigned model, float from, float to) {
			if(model == UINT_MAX) return;
			for(unsigned attempt = 0; attempt < 12; ++attempt) {
				const float angle = random() * 6.2831853f;
				const float r = std::sqrt(from * from + (to * to - from * from) * random());
				const auto p = centre + r * glm::vec2(std::cos(angle), std::sin(angle));
				const float yaw = random() * 6.2831853f;
				if(!inside(p)) continue;
				sprawl.push_back({p / size, site.original_id, preview_site_type::sprawl, 0, model, yaw});
				return;
			}
		};
		const unsigned house_tier = std::min(4u, 1u + total / std::max(1u, rules.development_per_house_tier));
		for(unsigned i = 0; i < houses; ++i) {
			const unsigned variant = 1 + unsigned(random() * 4.f) % 4;
			scatter(model_for(culture + "_house_" + std::to_string(house_tier) + "_" + std::to_string(variant)),
				rules.inner_radius, outer);
		}
		// One development building for the largest component, levelled by it.
		const std::array<std::pair<unsigned, char const*>, 3> components{{{tax, "tax"}, {production, "production"},
			{manpower, "manpower"}}};
		const auto largest = *std::max_element(components.begin(), components.end(),
			[](auto const& a, auto const& b) { return a.first < b.first; });
		if(largest.first >= rules.building_threshold) {
			const unsigned level = std::min(4u, largest.first / rules.building_threshold);
			scatter(model_for(std::string(largest.second) + "_building_0" + std::to_string(level)), rules.inner_radius + .2f,
				rules.inner_radius + .6f);
		}
	}
	catalog.sites.insert(catalog.sites.end(), sprawl.begin(), sprawl.end());
}

inline constexpr float preview_flag_enlargement = 1.25f;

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
	add_preview_city_sprawl(sdk, cultures, model_for, catalog);
	// EU4 stands its animated `flag` map item (gfx/models/Mapitems/flag.mesh) at each owned province's city; the
	// cloth's second UV set samples the owner's flag (pdxmesh.shader PdxMeshTextureAtlas).
	if(const auto flag = model_for("flag"); flag != UINT_MAX) {
		catalog.flag_model = flag;
		// The binding's idle animation (interface/assets/mapitems.gfx: type flag_idle) is flag_idle.anim beside the mesh
		// (gfx/models/Mapitems/mapitemes_animation.asset). The flag is posed at the clip's first frame.
		auto& model = catalog.models[flag];
		model.pose_animation = files.resolve(model.asset_path.parent_path() / "flag_idle.anim");
		// The flags looked short against EU4's in the live game, so they are drawn a quarter larger than the binding's
		// 0.35 (user-directed; EU4's own on-map flag scale has not been measured at more than one zoom).
		model.scale *= preview_flag_enlargement;
		std::vector<preview_site> flags;
		for(auto const& site : catalog.sites)
			if(site.type == preview_site_type::city && site.original_id < sdk.owner.size() && sdk.owner[site.original_id])
				flags.push_back({site.position, site.original_id, preview_site_type::flag, unsigned(sdk.owner[site.original_id]), flag, 0.f});
		// The capital indicator (a crown, interface/assets/mapitems.gfx: scale 1.5) sits on top of each capital's
		// flagpole: the flag mesh's top is 18.57 units at the flag's scale.
		if(const auto crown = model_for("capital_indicator"); crown != UINT_MAX) {
			auto& crown_model = catalog.models[crown];
			crown_model.lift = 18.57f * catalog.models[flag].scale / crown_model.scale;
			std::vector<preview_site> crowns;
			for(size_t country = 1; country < catalog.countries.size(); ++country) {
				const auto capital = catalog.countries[country].capital;
				if(!capital || capital >= compact_to_source.size()) continue;
				const auto original = compact_to_source[capital];
				for(auto const& site : flags)
					if(site.original_id == original && site.level == country)
						crowns.push_back({site.position, original, preview_site_type::crown, unsigned(country), crown, 0.f});
			}
			flags.insert(flags.end(), crowns.begin(), crowns.end());
		}
		catalog.sites.insert(catalog.sites.end(), flags.begin(), flags.end());
	}
}
}
