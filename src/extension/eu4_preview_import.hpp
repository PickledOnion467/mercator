#pragma once
#include <shlobj.h>
#include "mercator/eu4/scenario.hpp"
#include "eu4_preview_management.hpp"
#include <random>
#include <unordered_map>
#include "eu4_preview_localization.hpp"
#include "eu4_preview_sites.hpp"
#include "eu4_preview_definitions.hpp"
#include "eu4_preview_sprites.hpp"
#include "eu4_preview_icons.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_model_definitions.hpp"
#include "eu4_preview_economy.hpp"
#include "eu4_preview_military.hpp"
#include "eu4_preview_trade.hpp"
#include "eu4_preview_alerts.hpp"
#include "eu4_preview_disasters.hpp"
#include "eu4_preview_ambient.hpp"
#include "eu4_preview_seasons.hpp"
#include "eu4_preview_climate.hpp"
#include "eu4_preview_foliage.hpp"
#include "world_preview_static_modes.hpp"
#include "world_preview_label_paths.hpp"

namespace extension {
// The SDK owns historical and geographic attributes indexed by original ID.
// Only the raster is moved to Alice and remapped to compact IDs in place.
struct imported_eu4 {
	mercator::eu4::Scenario snapshot;
	std::vector<uint16_t> source_to_map;
	std::vector<uint16_t> map_to_source{0};
};

// The Holy Roman Emperor at a date: the last `emperor = TAG` in history/diplomacy (through the mod overlay) on or before it.
template<typename Files, typename Date>
inline std::string preview_history_emperor(Files const& files, Date date) {
	std::string emperor;
	uint32_t emperor_date = 0;
	for(auto const& file : files.list("history/diplomacy", ".txt")) {
		const auto path = files.resolve(file);
		const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
		for(auto node = document.nodes.empty() ? 0 : document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
			const auto when = mercator::eu4::script::date_key(document.nodes[node].key);
			if(!document.nodes[node].block || !when || when > date || when < emperor_date) continue;
			for(auto part = document.nodes[node].first_child; part; part = document.nodes[part].next_sibling)
				if(!document.nodes[part].block && document.nodes[part].key == "emperor") { emperor = document.nodes[part].value; emperor_date = when; }
		}
	}
	return emperor;
}
// The trade links EU4 draws arrows along. FUN_1410afa70 makes a "traderoute" object for every outgoing link of a node
// whose control list is not empty; the control list is "x y" pairs in map texels from the bottom. Later files replace
// earlier nodes of the same name, as the mod overlay lists them.
inline void read_preview_trade_route_curves(mercator::eu4::DataFiles const& files, preview_catalog& catalog, float map_height) {
	struct node { uint32_t location = 0; std::vector<std::pair<std::string, std::vector<glm::vec2>>> links; std::vector<uint32_t> members; };
	std::vector<std::pair<std::string, node>> nodes;
	const auto number = [](std::string_view token, float& value) {
		const auto [after, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
		return ec == std::errc{} && after == token.data() + token.size() && std::isfinite(value);
	};
	const auto unquote = [](std::string_view token) {
		if(token.size() >= 2 && token.front() == '"' && token.back() == '"') token = token.substr(1, token.size() - 2);
		return std::string(token);
	};
	for(auto const& entry : files.list("common/tradenodes", ".txt")) {
		const auto path = files.resolve(entry);
		const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
		for(uint32_t id = document.nodes[0].first_child; id; id = document.nodes[id].next_sibling) {
			node result;
			for(uint32_t field = document.nodes[id].first_child; field; field = document.nodes[field].next_sibling) {
				auto const& key = document.nodes[field].key;
				if(key == "location") {
					float value = 0.f;
					if(number(document.nodes[field].value, value) && value >= 0.f) result.location = uint32_t(value);
				} else if(key == "outgoing") {
					std::string name;
					std::vector<glm::vec2> control;
					for(uint32_t item = document.nodes[field].first_child; item; item = document.nodes[item].next_sibling) {
						if(document.nodes[item].key == "name") name = unquote(document.nodes[item].value);
						if(document.nodes[item].key != "control") continue;
						std::vector<float> values;
						for(uint32_t v = document.nodes[item].first_child; v; v = document.nodes[v].next_sibling) {
							float value = 0.f;
							if(number(document.nodes[v].value, value)) values.push_back(value);
						}
						for(size_t i = 0; i + 1 < values.size(); i += 2) control.emplace_back(values[i], map_height - values[i + 1]);
					}
					if(!name.empty()) result.links.emplace_back(std::move(name), std::move(control));
				} else if(key == "members") {
					for(uint32_t v = document.nodes[field].first_child; v; v = document.nodes[v].next_sibling) {
						float value = 0.f;
						if(number(document.nodes[v].value, value) && value > 0.f) result.members.push_back(uint32_t(value));
					}
				}
			}
			const auto& name = document.nodes[id].key;
			const auto existing = std::find_if(nodes.begin(), nodes.end(), [&](auto const& n) { return n.first == name; });
			if(existing != nodes.end()) existing->second = std::move(result);
			else nodes.emplace_back(name, std::move(result));
		}
	}
	// The arrow material: interface/*.gfx objectTypes, tradeRouteType name = "traderoute" (interface/traderoutes.gfx).
	catalog.trade_route_textures = {};
	for(auto const& entry : files.list("interface", ".gfx")) {
		const auto path = files.resolve(entry);
		const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
		for(uint32_t group = document.nodes[0].first_child; group; group = document.nodes[group].next_sibling) {
			if(document.nodes[group].key != "objectTypes") continue;
			for(uint32_t type = document.nodes[group].first_child; type; type = document.nodes[type].next_sibling) {
				if(document.nodes[type].key != "tradeRouteType") continue;
				std::string name;
				std::array<std::string, 3> textures;
				for(uint32_t field = document.nodes[type].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& key = document.nodes[field].key;
					auto value = unquote(document.nodes[field].value);
					for(size_t at; (at = value.find("//")) != std::string::npos;) value.erase(at, 1);
					if(key == "name") name = value;
					else if(key == "textureFile") textures[0] = value;
					else if(key == "textureFile2") textures[1] = value;
					else if(key == "textureFile3") textures[2] = value;
				}
				if(name == "traderoute") catalog.trade_route_textures = textures;
			}
		}
	}
	catalog.trade_route_curves.clear();
	for(auto const& [name, from] : nodes)
		for(auto const& [target, control] : from.links) {
			const auto to = std::find_if(nodes.begin(), nodes.end(), [&](auto const& n) { return n.first == target; });
			if(control.empty() || to == nodes.end() || !from.location || !to->second.location) continue;
			preview_catalog::trade_route_curve curve{from.location, to->second.location, control, unsigned(from.links.size()), {}};
			// FUN_1413f6bf0 weighs the source node's members by own / (own + upstream members) x 100 in integers, which is
			// 0 whenever any node flows in: then only the upstream nodes (node +0x80) give flags, else each own member.
			for(auto const& [other_name, other] : nodes)
				if(std::ranges::any_of(other.links, [&](auto const& link) { return link.first == name; }) && !other.members.empty())
					curve.flag_sources.push_back(other.members);
			if(curve.flag_sources.empty())
				for(const auto member : from.members) curve.flag_sources.push_back({member});
			catalog.trade_route_curves.push_back(std::move(curve));
		}
}

inline std::unique_ptr<imported_eu4> import_eu4(sys::state& state, std::filesystem::path const& directory,
		std::vector<uint32_t>& colors, std::vector<std::wstring>& details, preview_catalog& catalog,
		std::vector<mercator::eu4::Mod> mods, std::ostream* trace = nullptr, bool frontend_ui = false) {
	const auto phase = [trace](std::string_view name) { if(trace) *trace << name << std::endl; };
	auto imported = std::make_unique<imported_eu4>();
	auto& sdk = imported->snapshot;
	const auto overlay = std::make_shared<const mercator::eu4::DataFiles>(directory, std::move(mods));
	const auto& files = *overlay;
	phase("scenario");
	sdk = mercator::eu4::load_scenario(files, 14441111);
	const auto& map = sdk.map;
	const auto count = map.provinces.size();
	if(!map.width || !map.height || uint64_t(map.width) * map.height != map.pixels.size() ||
			count > size_t(UINT16_MAX) + 1 || sdk.owner.size() != count || sdk.provinces.size() != count ||
			sdk.countries.empty() || sdk.countries.size() > UINT16_MAX || !sdk.unresolved_owner_tags.empty())
		throw std::runtime_error("Invalid EU4 snapshot dimensions, IDs or unresolved owners");
	// These are the capacities of the generated Alice province and nation stores.
	constexpr size_t alice_provinces = 17000, alice_nations = 2000;
	const auto visible_provinces = std::ranges::count_if(map.provinces, [](auto const& p) { return p.pixel_count != 0; });
	if(size_t(visible_provinces) > alice_provinces || sdk.countries.size() - 1 > alice_nations)
		throw std::runtime_error("EU4 snapshot exceeds Alice's province or nation storage capacity");

	const auto validate_graph = [&](mercator::eu4::Graph const& graph) {
		if(graph.offsets.size() != count + 1 || graph.offsets.front() != 0 ||
				graph.offsets.back() != graph.edges.size() || !std::is_sorted(graph.offsets.begin(), graph.offsets.end()))
			throw std::runtime_error("Invalid SDK adjacency offsets");
		for(const auto& edge : graph.edges)
			if(!edge.to || edge.to >= count || edge.through >= count)
				throw std::runtime_error("Invalid SDK adjacency province ID");
	};
	validate_graph(map.geometry);
	validate_graph(map.traversable);
	for(auto id : map.pixels)
		if(id >= count || (id && !map.provinces[id].pixel_count))
			throw std::runtime_error("Invalid SDK raster ID");

	const auto& geography = sdk.geography;
	if(geography.terrain_indices.size() != map.pixels.size() || geography.river_indices.size() != map.pixels.size())
		throw std::runtime_error("Invalid SDK terrain or river raster dimensions");

	phase("scenario catalog");
	catalog.root = directory;
	catalog.asset = [overlay](std::filesystem::path const& path) { return overlay->resolve(path); };
	const auto development_sprite = find_preview_sprite(files, "interface/provinceview.gui", "interface/provinceview.gfx", "development_icon");
	if(development_sprite.frames == 1) catalog.development_sprite = development_sprite.path;
	catalog.government_sprite = find_preview_sprite(files, "interface/countryview.gui", "interface/countryview.gfx", "tab_gov");
	if(frontend_ui) read_preview_frontend_sprites(files, catalog);
	catalog.countries.resize(sdk.countries.size());
	catalog.political_colors.reserve(count);
	catalog.political_colors.push_back(colors.front());
	catalog.occupation_colors.reserve(count);
	catalog.occupation_colors.push_back(0);
	std::unordered_map<std::string_view, unsigned> tags;
	tags.reserve(sdk.countries.size());
	const auto names = read_province_names(files, count);
	// Province-window facts outside the SDK scenario: dated history extras and trade-node membership.
	const auto building_keys = frontend_ui ? read_preview_building_keys(files) : std::vector<std::string>{};
	const auto province_records = frontend_ui ? read_preview_province_records(files, sdk, building_keys) :
		std::vector<preview_province_record>{};
	const auto trade_network = frontend_ui ? mercator::eu4::load_trade(files, unsigned(count - 1)) : mercator::eu4::TradeNetwork{};
	const auto province_rules = frontend_ui ? read_preview_province_rules(files) : preview_province_rules{};
	// River presence per province: rivers.bmp palette indices 0..11 are river pixels (sources, joins, widths).
	std::vector<uint32_t> river_pixels(frontend_ui ? map.provinces.size() : 0);
	if(frontend_ui)
		for(size_t i = 0; i < map.pixels.size(); ++i)
			if(geography.river_indices[i] <= 11 && map.pixels[i] < river_pixels.size()) ++river_pixels[map.pixels[i]];
	{
		// FUN_140a40d10 sums x and y over the province's pixel runs (rows from the bottom) and divides by the count, as integers.
		std::vector<int64_t> sum_x(map.provinces.size()), sum_y(map.provinces.size()), pixel_count(map.provinces.size());
		for(size_t i = 0; i < map.pixels.size(); ++i) {
			const auto id = map.pixels[i];
			if(!id || id >= pixel_count.size()) continue;
			sum_x[id] += int64_t(i % map.width);
			sum_y[id] += int64_t(map.height - 1 - i / map.width);
			++pixel_count[id];
		}
		catalog.province_centroids.assign(map.provinces.size(), glm::vec2(-1.f));
		catalog.province_map_width = unsigned(map.width);
		for(size_t id = 1; id < pixel_count.size(); ++id)
			if(pixel_count[id])
				catalog.province_centroids[id] = {float(sum_x[id] / pixel_count[id]), float(map.height) - float(sum_y[id] / pixel_count[id])};
	}
	std::vector<std::string> extra_terms;
	std::unordered_map<std::string, std::string> defined_texts; // customizable_localization name -> localisation key
	for(auto const& key : building_keys) extra_terms.push_back("building_" + key);
	for(auto const& record : province_records)
		for(auto const& key : record.modifiers) extra_terms.push_back(key);
	for(auto const& node : trade_network.nodes) extra_terms.push_back(node.name);
	catalog.trade_outgoing.assign(trade_network.nodes.size(), {});
	catalog.trade_node_names.assign(trade_network.nodes.size(), {});
	catalog.trade_node_location.assign(trade_network.nodes.size(), 0);
	for(size_t n = 1; n < trade_network.nodes.size(); ++n) catalog.trade_node_location[n] = uint16_t(trade_network.nodes[n].location);
	catalog.trade_node_inland.assign(trade_network.nodes.size(), 0);
	for(auto const& entry : files.list("common/tradenodes", ".txt")) {
		const auto path = files.resolve(entry);
		const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
		if(document.nodes.empty()) continue;
		for(auto top = document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
			for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling)
				if(!document.nodes[f].block && document.nodes[f].key == "inland" && document.nodes[f].value == "yes")
					for(size_t n = 1; n < trade_network.nodes.size(); ++n)
						if(trade_network.nodes[n].name == document.nodes[top].key) catalog.trade_node_inland[n] = 1;
	}
	for(size_t n = 1; n < trade_network.nodes.size(); ++n) {
		catalog.trade_node_names[n] = simple_fs::utf8_to_native(trade_network.nodes[n].name);
		if(n + 1 < trade_network.outgoing_offsets.size())
			for(unsigned r = trade_network.outgoing_offsets[n]; r < trade_network.outgoing_offsets[n + 1] && r < trade_network.routes.size(); ++r)
				catalog.trade_outgoing[n].push_back(uint16_t(trade_network.routes[r].destination));
	}
	// Terrain rules (map/terrain.txt categories): movement_cost and supply_limit per terrain key, read as plain text.
	std::unordered_map<std::string, std::pair<float, float>> terrain_rules;
	std::unordered_map<std::string, float> terrain_development_cost; // map/terrain.txt local_development_cost
	std::unordered_map<std::string, int> terrain_defence; // map/terrain.txt defence
	std::unordered_set<unsigned> inland_sea_ids; // sea zones in an `inland_sea = yes` category's terrain_override (galley waters)
	if(frontend_ui)
		if(const auto path = files.resolve("map/terrain.txt"); !path.empty()) {
			const auto text = read_pdx_asset(path);
			const auto categories = text.find("categories");
			if(categories != std::string::npos) {
				size_t at = text.find('{', categories) + 1;
				int depth = 1;
				std::string key;
				size_t block_start = 0;
				for(size_t i = at; i < text.size() && depth > 0; ++i) {
					const char c = text[i];
					if(c == '#') { i = text.find(char(10), i); if(i == std::string::npos) break; continue; }
					if(c == '{') {
						if(depth == 1) {
							size_t e = text.rfind('=', i);
							size_t k1 = text.find_last_not_of(" \t\r\n", e - 1), k0 = text.find_last_of(" \t\r\n{}", k1);
							key = text.substr(k0 + 1, k1 - k0);
							block_start = i;
						}
						++depth;
					} else if(c == '}') {
						--depth;
						if(depth == 1 && !key.empty()) {
							const auto block = std::string_view(text).substr(block_start, i - block_start);
							const auto value = [&](std::string_view name, float fallback) {
								size_t p = 0;
								while((p = block.find(name, p)) != std::string_view::npos) {
									const bool start = p == 0 || std::isspace(static_cast<unsigned char>(block[p - 1]));
									size_t q = p + name.size();
									while(q < block.size() && std::isspace(static_cast<unsigned char>(block[q]))) ++q;
									if(start && q < block.size() && block[q] == '=') {
										++q;
										while(q < block.size() && std::isspace(static_cast<unsigned char>(block[q]))) ++q;
										return std::strtof(std::string(block.substr(q, 16)).c_str(), nullptr);
									}
									p = q;
								}
								return fallback;
							};
							terrain_rules[key] = {value("movement_cost", 1.f), value("supply_limit", 5.f)};
							terrain_development_cost[key] = value("local_development_cost", 0.f);
							terrain_defence[key] = int(value("defence", 0.f));
							if(const auto flag = block.find("inland_sea"); flag != std::string_view::npos &&
									block.substr(flag, 40).find("yes") != std::string_view::npos)
								if(const auto list = block.find("terrain_override"); list != std::string_view::npos) {
									const auto open = block.find('{', list), close = block.find('}', open);
									if(open != std::string_view::npos && close != std::string_view::npos)
										for(size_t q = open + 1; q < close;) {
											while(q < close && !std::isdigit(static_cast<unsigned char>(block[q]))) ++q;
											size_t e = q;
											while(e < close && std::isdigit(static_cast<unsigned char>(block[e]))) ++e;
											if(e > q) inland_sea_ids.insert(unsigned(std::stoul(std::string(block.substr(q, e - q)))));
											q = e;
										}
								}
							key.clear();
						}
					}
				}
			}
		}
	std::vector<preview_age> ages;
	if(frontend_ui)
		for(auto const& entry : files.list("common/ages", ".txt")) {
			const auto path = files.resolve(entry);
			for(auto& age : read_preview_ages(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path))))
				ages.push_back(std::move(age));
		}
	for(auto const& age : ages) extra_terms.push_back(age.key);
	// common/bookmarks: the bookmark at the scenario's date names the start and gives the country selection its
	// description (frontend.gui lobby/bottom scenario_description); a `default = yes` bookmark wins a shared date.
	std::string bookmark_name, bookmark_desc;
	std::vector<std::string> bookmark_tags, bookmark_easy;
	unsigned bookmark_center = 0;
	// Every bookmark for the country selection's list (frontend.gui bookmark_entry): by date, a default first on its date,
	// then in file order, as EU4 lists them (fe_lobby.png).
	struct listed_bookmark { std::string name; uint32_t date = 0; bool is_default = false; size_t order = 0; };
	std::vector<listed_bookmark> listed_bookmarks;
	if(frontend_ui) {
		bool bookmark_default = false;
		for(auto const& entry : files.list("common/bookmarks", ".txt")) {
			const auto path = files.resolve(entry);
			const auto doc = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(doc.nodes.empty()) continue;
			for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
				if(!doc.nodes[top].block || doc.nodes[top].key != "bookmark") continue;
				std::string name, desc;
				std::vector<std::string> tags_of, easy_of;
				unsigned center = 0;
				uint32_t date = 0;
				bool is_default = false;
				for(auto field = doc.nodes[top].first_child; field; field = doc.nodes[field].next_sibling) {
					auto const& f = doc.nodes[field];
					if(f.block) continue;
					if(f.key == "name") name = f.value;
					else if(f.key == "desc") desc = f.value;
					else if(f.key == "date") date = preview_history_date(f.value);
					else if(f.key == "default") is_default = f.value == "yes";
					else if(f.key == "country") tags_of.push_back(f.value);
					else if(f.key == "easy_country") easy_of.push_back(f.value);
					else if(f.key == "center") center = unsigned(std::max(0, std::atoi(f.value.c_str())));
				}
				if(!name.empty() && date) {
					listed_bookmarks.push_back({name, date, is_default, listed_bookmarks.size()});
					extra_terms.push_back(name);
				}
				if(date != uint32_t(sdk.date) || (!bookmark_name.empty() && (bookmark_default || !is_default))) continue;
				bookmark_name = name;
				bookmark_desc = desc;
				bookmark_default = is_default;
				bookmark_tags = std::move(tags_of);
				bookmark_easy = std::move(easy_of);
				bookmark_center = center;
			}
		}
		for(auto month : {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
				"November", "December"}) extra_terms.push_back(month);
		if(!bookmark_name.empty()) extra_terms.push_back(bookmark_name);
		if(!bookmark_desc.empty()) extra_terms.push_back(bookmark_desc);
	}
	// National idea groups (e.g. ENG_ideas -> "English Ideas", its traditions, ideas and ambition) and the
	// three technology trees, with the localisation keys of their names and modifiers.
	std::unordered_map<std::string, preview_idea_group> idea_groups;
	std::array<std::vector<preview_technology>, 3> technologies;
	// common/units: each unit's kind (infantry ... transport) and, for land units, the unit type it belongs to.
	struct preview_unit_definition {
		std::string kind, unit_type;
		// maneuver, offensive/defensive morale, fire and shock pips (land); hull size, cannons, sail speed (ships)
		std::array<float, 7> pips{};
		float hull_size = 0, base_cannons = 0, sail_speed = 0, trade_power = 0, blockade = 0;
	};
	std::unordered_map<std::string, preview_unit_definition> unit_definitions;
	std::unordered_map<std::string, preview_religion> religions;
	std::vector<preview_mission_series> mission_series;
	std::vector<preview_subject_relation> subject_relations;
	std::unordered_map<std::string, std::string> subject_type_sprites; // common/subject_types: type -> sprite
	// common/subject_types: each type's unconditional modifier_subject static modifiers (copy_from and `clear` applied;
	// blocks with a trigger are left out).
	std::unordered_map<std::string, std::vector<std::string>> subject_type_modifiers;
	std::unordered_map<std::string, std::string> culture_groups;
	std::unordered_map<std::string, preview_catalog::name_lists> culture_names, culture_group_names;
	std::unordered_map<std::string, preview_government_reform> government_reforms;
	std::unordered_map<std::string, std::string> basic_reforms; // government -> its basic reform
	std::unordered_map<unsigned, preview_modifier_list> rank_modifiers; // government rank -> its modifiers
	std::unordered_map<std::string, std::pair<std::string, double>> privilege_influence; // privilege -> (estate, influence)
	std::vector<preview_estate> estates;
	std::unordered_map<std::string, std::filesystem::path> country_history_paths; // tag -> history/countries file
	std::vector<std::string> installed_dlcs; // `name` of every dlc/*/*.dlc (has_dlc)
	// The diplomacy view's actions. Scripted ones (common/new_diplomatic_actions) name their category and carry an
	// is_visible condition. The engine places its built-in actions itself; Mercator lists them under the category
	// EU4 shows them in, named by their installed localisation.
	static constexpr std::array<std::string_view, 9> action_categories{"alliance", "influence", "relation", "dynasty", "covert",
		"economy", "access", "favors", "great_powers"};
	struct builtin_action { unsigned category; std::string_view key; };
	static constexpr std::array<builtin_action, 31> builtin_actions{{
		{0, "ALLIANCETITLE"}, {0, "BREAKALLIANCETITLE"}, {0, "CALLTITLE"},
		{1, "WEINFLUENCE_TITLE"}, {1, "GUARANTEETITLE"}, {1, "WARNTITLE"}, {1, "THREATENWARTITLE"}, {1, "VASSALTITLE"},
		{1, "ASKFORMARCHTITLE"}, {1, "ANNEXTITLE"}, {1, "INTEGRATETITLE"}, {1, "ABANDONUNIONTITLE"},
		{2, "HINT_IMPROVERELATIONS_TITLE"}, {2, "WEINSU_1"},
		{3, "ROYALMARRIAGETITLE"}, {3, "BREAKRMTITLE"}, {3, "CLAIMTITLE"},
		{4, "FABRICATE_CLAIM"}, {4, "BUILDSPYNETWORKTITLE"}, {4, "SUPPORTREBELSTITLE"},
		{5, "SENDGIFTTITLE"}, {5, "OFFERLOANTITLE"}, {5, "SELLPROVTITLE"}, {5, "TRANSFER_TRADE_POWER"}, {5, "knowledge_sharing"},
		{6, "MILACCTITLE"}, {6, "OFFERMILACCTITLE"}, {6, "NAVALACCTITLE"}, {6, "OFFERNAVALACCTITLE"},
		{8, "ENFORCEPEACETITLE"}, {8, "BREAKALLIANCE_FAVORTITLE"}}};
	struct scripted_action { std::string key; unsigned category; preview_start_condition visible; };
	// Generic national idea groups (common/ideas, `free = yes` with a trigger that is not one tag, in load order, then
	// default_ideas): a country without its own national ideas takes the first whose trigger holds.
	struct generic_ideas { preview_idea_group group; preview_start_condition trigger; bool always = false; };
	std::vector<generic_ideas> generic_idea_groups;
	std::vector<scripted_action> scripted_actions;
	static constexpr std::array<char const*, 3> technology_trees{"adm", "dip", "mil"};
	if(frontend_ui) {
		for(auto const& entry : files.list("common/ideas", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			read_preview_idea_groups(document, idea_groups);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				auto const& group = document.nodes[top];
				if(!group.block) continue;
				bool free = false;
				uint32_t trigger = 0;
				preview_idea_group parsed{group.key};
				for(auto child = group.first_child; child; child = document.nodes[child].next_sibling) {
					auto const& node = document.nodes[child];
					if(!node.block) { if(node.key == "free" && node.value == "yes") free = true; continue; }
					if(node.key == "trigger") trigger = child;
					else if(node.key == "start") parsed.traditions = preview_modifiers_of(document, child);
					else if(node.key == "bonus") parsed.ambition = preview_modifiers_of(document, child);
					else if(node.key != "ai_will_do") parsed.ideas.emplace_back(node.key, preview_modifiers_of(document, child));
				}
				// Idea groups a country chooses: localisation keys for their names, ideas and modifiers.
				if(!document.scalar(top, "category").empty()) {
					extra_terms.push_back(group.key);
					for(auto const& [idea, modifiers] : parsed.ideas) {
						extra_terms.push_back(idea);
						for(auto const& [key, value] : modifiers) for(auto const& candidate : preview_modifier_name_keys(key)) extra_terms.push_back(candidate);
					}
					for(auto const& [key, value] : parsed.ambition) for(auto const& candidate : preview_modifier_name_keys(key)) extra_terms.push_back(candidate);
				}
				if(!free || (trigger && !preview_national_idea_tag(document, trigger).empty())) continue;
				generic_idea_groups.push_back({std::move(parsed), trigger ? read_preview_start_condition(document, trigger) : preview_start_condition{}, !trigger});
			}
		}
		// default_ideas is loaded last (zzz_default_idea.txt); keep the trigger-less groups at the end.
		std::stable_partition(generic_idea_groups.begin(), generic_idea_groups.end(), [](auto const& g) { return !g.always; });
		const auto add_modifier_terms = [&](preview_modifier_list const& modifiers) {
			for(auto const& [key, value] : modifiers)
				for(auto& name : preview_modifier_name_keys(key)) extra_terms.push_back(std::move(name));
		};
		for(auto const& [tag, group] : idea_groups) {
			for(auto const* suffix : {"", "_start", "_bonus"}) extra_terms.push_back(group.key + suffix);
			add_modifier_terms(group.traditions);
			add_modifier_terms(group.ambition);
			for(auto const& [idea, modifiers] : group.ideas) {
				extra_terms.push_back(idea);
				add_modifier_terms(modifiers);
			}
		}
		for(auto const& entry : files.list("common/religions", ".txt")) {
			const auto path = files.resolve(entry);
			const auto religion_doc = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			read_preview_religions(religion_doc, religions);
			// A religion's papacy block names the country that starts as the Curia controller (papal_tag).
			for(auto const& node : religion_doc.nodes)
				if(!node.block && node.key == "papal_tag" && std::ranges::find(catalog.papal_tags, node.value) == catalog.papal_tags.end())
					catalog.papal_tags.push_back(node.value);
		}
		for(auto const& [key, religion] : religions) extra_terms.push_back(religion.group);
		for(auto const& [key, religion] : religions)
			for(auto const& [modifier, value] : religion.country)
				for(auto& name : preview_modifier_name_keys(modifier)) extra_terms.push_back(std::move(name));
		// Estate privileges (common/estate_privileges): the estate each belongs to and the influence it gives, and the
		// definitions for granting (catalog.privilege_defs).
		for(auto const& entry : files.list("common/estate_privileges", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& doc = *shared;
			if(doc.nodes.empty()) continue;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
				if(!doc.nodes[top].block) continue;
				{
					preview_catalog::privilege_def def;
					def.key = doc.nodes[top].key;
					def.document = document_index;
					for(auto const* prefix : {"estate_church", "estate_nobles", "estate_burghers", "estate_brahmins", "estate_vaisyas", "estate_cossacks",
							"estate_nomadic_tribes", "estate_dhimmi", "estate_jains", "estate_rajput", "estate_maratha", "estate_janissaries",
							"estate_eunuchs", "estate_qizilbash", "estate_ghulams"})
						if(def.key.starts_with(std::string(prefix) + "_") && std::string(prefix).size() > def.estate.size()) def.estate = prefix;
					for(auto field = doc.nodes[top].first_child; field; field = doc.nodes[field].next_sibling) {
						auto const& f = doc.nodes[field];
						if(!f.block) {
							if(f.key == "loyalty") def.loyalty = preview_script_number(f.value);
							else if(f.key == "influence") def.influence = preview_script_number(f.value);
							else if(f.key == "land_share") def.land_share = preview_script_number(f.value);
							else if(f.key == "cooldown_years") def.cooldown_years = preview_script_number(f.value);
							else if(f.key == "icon") def.icon = f.value;
							else if(f.key == "max_absolutism") def.modifiers.emplace_back("max_absolutism", preview_script_number(f.value));
						} else if(f.key == "is_valid") def.is_valid = field;
						else if(f.key == "can_select") def.can_select = field;
						else if(f.key == "ai_will_do") def.ai_will_do = field;
						else if(f.key == "on_granted") def.on_granted = field;
						else if(f.key == "can_revoke") def.can_revoke = field;
						else if(f.key == "on_revoked") def.on_revoked = field;
						else if(f.key == "benefits" || f.key == "penalties")
							for(auto m = f.first_child; m; m = doc.nodes[m].next_sibling)
								if(!doc.nodes[m].block) def.modifiers.emplace_back(doc.nodes[m].key, preview_script_number(doc.nodes[m].value));
					}
					if(!def.estate.empty()) { catalog.event_texts.try_emplace(def.key); catalog.privilege_defs.push_back(std::move(def)); }
				}
				std::string estate;
				double influence = 0;
				for(auto field = doc.nodes[top].first_child; field; field = doc.nodes[field].next_sibling) {
					auto const& f = doc.nodes[field];
					if(f.block) continue;
					if(f.key == "estate") estate = f.value;
					else if(f.key == "influence") influence = preview_script_number(f.value);
				}
				// Privileges carry no estate field: the estate is the key's prefix (estate_nobles_french_strong_duchies).
				(void)estate;
				privilege_influence[doc.nodes[top].key] = {std::string{}, influence};
			}
		}
		// Crown land interactions (common/estate_crown_land: interaction = { key trigger effect ai_will_do cooldown_months }).
		for(auto const& entry : files.list("common/estate_crown_land", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& doc = *shared;
			if(doc.nodes.empty()) continue;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
				if(doc.nodes[top].block && doc.nodes[top].key == "bonus") {
					preview_catalog::crown_land_bonus bonus;
					for(auto f = doc.nodes[top].first_child; f; f = doc.nodes[f].next_sibling) {
						auto const& n = doc.nodes[f];
						if(!n.block && n.key == "range_from") bonus.from = std::atof(n.value.c_str());
						else if(!n.block && n.key == "range_to") bonus.to = std::atof(n.value.c_str());
						else if(n.block && n.key == "modifier") bonus.modifiers = preview_modifiers_of(doc, f);
					}
					catalog.crown_land_bonuses.push_back(std::move(bonus));
					continue;
				}
				if(!doc.nodes[top].block || doc.nodes[top].key != "interaction") continue;
				preview_catalog::crown_land_interaction it;
				it.document = document_index;
				for(auto f = doc.nodes[top].first_child; f; f = doc.nodes[f].next_sibling) {
					auto const& n = doc.nodes[f];
					if(!n.block && n.key == "key") it.key = n.value;
					else if(!n.block && n.key == "cooldown_months") it.cooldown_months = std::atoi(n.value.c_str());
					else if(n.block && n.key == "trigger") it.trigger = f;
					else if(n.block && n.key == "effect") it.effect = f;
					else if(n.block && n.key == "ai_will_do") it.ai_will_do = f;
				}
				if(!it.key.empty()) { catalog.event_texts.try_emplace(it.key); catalog.crown_land_interactions.push_back(std::move(it)); }
			}
		}
		// Estate agendas (common/estate_agendas): each top-level block is an agenda, its estate the key's estate_* prefix
		// (matched against the country's estate keys when one is drawn).
		for(auto const& entry : files.list("common/estate_agendas", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& doc = *shared;
			if(doc.nodes.empty()) continue;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
				if(!doc.nodes[top].block || !doc.nodes[top].key.starts_with("estate_")) continue;
				preview_catalog::estate_agenda a;
				a.key = doc.nodes[top].key;
				a.document = document_index;
				for(auto f = doc.nodes[top].first_child; f; f = doc.nodes[f].next_sibling) {
					auto const& n = doc.nodes[f];
					if(!n.block) continue;
					if(n.key == "can_select") a.can_select = f;
					else if(n.key == "selection_weight") a.selection_weight = f;
					else if(n.key == "pre_effect") a.pre_effect = f;
					else if(n.key == "task_requirements") a.task_requirements = f;
					else if(n.key == "task_completed_effect") a.task_completed_effect = f;
				}
				if(a.task_requirements) catalog.estate_agendas.push_back(std::move(a));
			}
		}
		// Government ranks (common/government_ranks: `2 = { diplomats = 1 ... }`): the modifiers each rank gives.
		for(auto const& entry : files.list("common/government_ranks", ".txt")) {
			const auto path = files.resolve(entry);
			const auto doc = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(doc.nodes.empty()) continue;
			for(auto top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling)
				if(doc.nodes[top].block) {
					unsigned rank = 0;
					std::from_chars(doc.nodes[top].key.data(), doc.nodes[top].key.data() + doc.nodes[top].key.size(), rank);
					if(rank) catalog.rank_modifiers[rank] = rank_modifiers[rank] = preview_modifiers_of(doc, top);
				}
		}
		for(auto const& entry : files.list("common/government_reforms", ".txt")) {
			const auto path = files.resolve(entry);
			read_preview_government_reforms(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)),
				government_reforms);
		}
		for(auto const& [key, reform] : government_reforms) extra_terms.push_back(key);
		// Reform level names (common/governments reform_levels keys: feudalism_vs_autocracy is "Power Structure").
		for(auto const& entry : files.list("common/governments", ".txt")) {
			const auto document = mercator::eu4::script::parse(read_pdx_asset(files.resolve(entry)), mercator::eu4::display_path(files.resolve(entry)));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
				for(auto part = document.nodes[top].block ? document.nodes[top].first_child : 0; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].block && document.nodes[part].key == "reform_levels")
						for(auto level = document.nodes[part].first_child; level; level = document.nodes[level].next_sibling)
							if(document.nodes[level].block) extra_terms.push_back(document.nodes[level].key);
		}
		for(auto const& entry : files.list("common/government_reforms", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::reform_conditions conditions{document_index, 0, 0};
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					if(!document.nodes[field].block) continue;
					if(document.nodes[field].key == "potential") conditions.potential = field;
					else if(document.nodes[field].key == "trigger") conditions.trigger = field;
					else if(document.nodes[field].key == "ai") conditions.ai = field;
				}
				catalog.reform_condition_nodes.insert_or_assign(document.nodes[top].key, conditions);
			}
		}
		// Each government's basic reform (common/governments: `basic_reform = ...`), which every country of that government
		// has without its history listing it (native_basic_reform carries -30% land force limit, for example).
		for(auto const& entry : files.list("common/governments", ".txt")) {
			const auto text = read_pdx_asset(files.resolve(entry));
			std::string current;
			int depth = 0;
			for(size_t i = 0; i < text.size(); ++i) {
				const char c = text[i];
				if(c == '#') { i = text.find(char(10), i); if(i == std::string::npos) break; continue; }
				if(c == '{') {
					if(depth == 0) {
						const size_t e = text.rfind('=', i);
						const size_t k1 = text.find_last_not_of(" \t\r\n", e - 1), k0 = text.find_last_of(" \t\r\n{}", k1);
						current = text.substr(k0 + 1, k1 - k0);
					}
					++depth;
				} else if(c == '}') --depth;
				else if(depth == 1 && text.compare(i, 12, "basic_reform") == 0 && (i == 0 || std::isspace(static_cast<unsigned char>(text[i - 1])))) {
					size_t q = text.find('=', i);
					if(q == std::string::npos) break;
					q = text.find_first_not_of(" \t", q + 1);
					const size_t end = text.find_first_of(" \t\r\n#}", q);
					if(!current.empty() && q != std::string::npos) basic_reforms[current] = text.substr(q, end - q);
					i = end == std::string::npos ? text.size() : end - 1;
				} else if(depth == 1 && text.compare(i, 5, "color") == 0 && (i == 0 || std::isspace(static_cast<unsigned char>(text[i - 1]))) &&
						i + 5 < text.size() && (std::isspace(static_cast<unsigned char>(text[i + 5])) || text[i + 5] == '=')) {
					// The government's map colour (`color = { r g b }`), read by the government map mode.
					const size_t open = text.find('{', i), close = open == std::string::npos ? open : text.find('}', open);
					if(open == std::string::npos || close == std::string::npos) break;
					std::array<int, 3> rgb{};
					std::istringstream in(text.substr(open + 1, close - open - 1));
					if(!current.empty() && in >> rgb[0] >> rgb[1] >> rgb[2]) catalog.government_colors[current] = rgb;
					i = close; // past the colour's braces, which the depth count never saw
				}
			}
		}
		for(auto const& entry : files.list("common/estates", ".txt")) {
			const auto path = files.resolve(entry);
			read_preview_estates(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)), estates);
		}
		for(auto const& estate : estates) { extra_terms.push_back(estate.key); catalog.estate_colors[estate.key] = estate.color; }
		for(auto const& estate : estates) for(auto const& name : estate.custom_names) extra_terms.push_back(name.second);
		for(auto const& entry : files.list("history/countries", ".txt")) {
			const auto stem = entry.stem().string();
			if(stem.size() >= 3) country_history_paths.try_emplace(stem.substr(0, 3), files.resolve(entry));
		}
		for(auto const& entry : files.list("common/cultures", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			read_preview_culture_groups(document, culture_groups);
			read_preview_culture_primaries(document, catalog.culture_primary_tags);
			read_preview_culture_names(document, culture_names, culture_group_names);
		}
		for(auto const& [culture, group] : culture_groups) extra_terms.push_back(culture);
		read_preview_subject_relation_rules(files, catalog.subject_relations_allowed);
		for(auto const& entry : files.list("common/subject_types", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(document.nodes.empty()) continue;
			for(auto top = document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block || !document.nodes[top].first_child) continue;
				catalog.event_texts.try_emplace(document.nodes[top].key); // the type's name (SUBJECT_OF's $SUBJECTTYPE$)
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling)
					if(!document.nodes[field].block && document.nodes[field].key == "sprite")
						subject_type_sprites.insert_or_assign(document.nodes[top].key, document.nodes[field].value);
					else if(!document.nodes[field].block && document.nodes[field].key == "is_colony_subtype" && document.nodes[field].value == "yes" &&
							std::ranges::find(catalog.colonial_subject_types, document.nodes[top].key) == catalog.colonial_subject_types.end())
						catalog.colonial_subject_types.push_back(document.nodes[top].key);
				std::vector<std::string> overlord_modifiers;
				std::vector<std::string> modifiers;
				std::pair<bool, bool> transfer{false, false};
				double forcelimit_share = 0, pays = 0, trust_on_start = 0;
				int max_rank = 0;
				bool joins_wars = false, military_focus = false;
				bool takes_slot = true; // takes_diplo_slot (the default type's "yes"; the march says "no")
				std::pair<std::string, std::string> diplomacy_sprites;
				preview_catalog::subject_liberty_info liberty;
				std::pair<bool, double> annex{false, 8.0}; // can_be_annexed, annex_cost_per_development (default's)
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					if(!f.block && f.key == "forcelimit_to_overlord") forcelimit_share = std::atof(f.value.c_str());
					if(!f.block && f.key == "max_government_rank") max_rank = std::atoi(f.value.c_str());
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_max_rank.find(f.value); base != catalog.subject_max_rank.end()) max_rank = base->second;
					if(!f.block && f.key == "pays_overlord") pays = std::atof(f.value.c_str());
					if(!f.block && f.key == "trust_on_start") trust_on_start = std::atof(f.value.c_str());
					if(!f.block && f.key == "joins_overlords_wars") joins_wars = f.value == "yes";
					if(!f.block && f.key == "takes_diplo_slot") takes_slot = f.value == "yes";
					if(!f.block && f.key == "diplomacy_overlord_sprite") diplomacy_sprites.first = f.value;
					if(!f.block && f.key == "diplomacy_subject_sprite") diplomacy_sprites.second = f.value;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_diplomacy_sprites.find(f.value); base != catalog.subject_diplomacy_sprites.end()) diplomacy_sprites = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_takes_diplo_slot.find(f.value); base != catalog.subject_takes_diplo_slot.end()) takes_slot = base->second;
					if(!f.block && f.key == "uses_military_focus") military_focus = f.value == "yes";
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_military_focus.find(f.value); base != catalog.subject_military_focus.end()) military_focus = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_joins_overlord_wars.find(f.value); base != catalog.subject_joins_overlord_wars.end()) joins_wars = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_trust_on_start.find(f.value); base != catalog.subject_trust_on_start.end()) trust_on_start = base->second;
					if(!f.block && f.key == "base_liberty_desire") liberty.base = std::atof(f.value.c_str());
					if(!f.block && f.key == "liberty_desire_development_ratio") liberty.development_ratio = std::atof(f.value.c_str());
					if(!f.block && f.key == "liberty_desire_same_dynasty") liberty.same_dynasty = std::atof(f.value.c_str());
					if(!f.block && f.key == "liberty_desire_negative_prestige") liberty.negative_prestige = std::atof(f.value.c_str());
					if(!f.block && f.key == "relative_power_class") liberty.power_class = std::atoi(f.value.c_str());
					if(!f.block && f.key == "copy_from") {
						catalog.subject_copy_from.insert_or_assign(document.nodes[top].key, f.value);
						if(const auto base = catalog.subject_liberty.find(f.value); base != catalog.subject_liberty.end()) liberty = base->second;
					}
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_pays_overlord.find(f.value); base != catalog.subject_pays_overlord.end()) pays = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_forcelimit_share.find(f.value); base != catalog.subject_forcelimit_share.end()) forcelimit_share = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_trade_transfer.find(f.value); base != catalog.subject_trade_transfer.end()) transfer = base->second;
					if(!f.block && f.key == "copy_from")
						if(const auto base = catalog.subject_annex.find(f.value); base != catalog.subject_annex.end()) annex = base->second;
					if(!f.block && f.key == "can_be_annexed") annex.first = f.value == "yes";
					if(!f.block && f.key == "annex_cost_per_development") annex.second = std::atof(f.value.c_str());
					if(!f.block && f.key == "transfer_trade_power") transfer.first = f.value == "yes";
					if(!f.block && f.key == "transfer_trade_if_merchant_republic") transfer.second = f.value == "yes";
				}
				catalog.subject_trade_transfer.insert_or_assign(document.nodes[top].key, transfer);
				catalog.subject_forcelimit_share.insert_or_assign(document.nodes[top].key, forcelimit_share);
				catalog.subject_max_rank.insert_or_assign(document.nodes[top].key, max_rank);
				catalog.subject_pays_overlord.insert_or_assign(document.nodes[top].key, pays);
				catalog.subject_trust_on_start.insert_or_assign(document.nodes[top].key, trust_on_start);
				catalog.subject_joins_overlord_wars.insert_or_assign(document.nodes[top].key, joins_wars);
				catalog.subject_takes_diplo_slot.insert_or_assign(document.nodes[top].key, takes_slot);
				catalog.subject_diplomacy_sprites.insert_or_assign(document.nodes[top].key, diplomacy_sprites);
				catalog.subject_military_focus.insert_or_assign(document.nodes[top].key, military_focus);
				catalog.subject_liberty.insert_or_assign(document.nodes[top].key, liberty);
				catalog.subject_annex.insert_or_assign(document.nodes[top].key, annex);
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					if(!f.block && f.key == "copy_from") {
						if(const auto base = subject_type_modifiers.find(f.value); base != subject_type_modifiers.end()) modifiers = base->second;
						if(const auto base = catalog.subject_overlord_modifiers.find(f.value); base != catalog.subject_overlord_modifiers.end()) overlord_modifiers = base->second;
					} else if(!f.block && f.key == "modifier_overlord" && f.value == "clear") overlord_modifiers.clear();
					else if(f.block && f.key == "modifier_overlord") {
						bool conditional = false;
						std::string name;
						for(auto part = f.first_child; part; part = document.nodes[part].next_sibling) {
							if(document.nodes[part].key == "trigger") conditional = true;
							else if(!document.nodes[part].block && document.nodes[part].key == "modifier") name = document.nodes[part].value;
						}
						if(!conditional && !name.empty()) overlord_modifiers.push_back(name);
					} else if(!f.block && f.key == "modifier_subject" && f.value == "clear") modifiers.clear();
					else if(f.block && f.key == "modifier_subject") {
						bool conditional = false;
						std::string name;
						for(auto part = f.first_child; part; part = document.nodes[part].next_sibling) {
							if(document.nodes[part].key == "trigger") conditional = true;
							else if(!document.nodes[part].block && document.nodes[part].key == "modifier") name = document.nodes[part].value;
						}
						if(!conditional && !name.empty()) modifiers.push_back(name);
					}
				}
				subject_type_modifiers.insert_or_assign(document.nodes[top].key, std::move(modifiers));
				catalog.subject_overlord_modifiers.insert_or_assign(document.nodes[top].key, std::move(overlord_modifiers));
			}
		}
		for(auto const& entry : files.list("history/diplomacy", ".txt")) {
			const auto path = files.resolve(entry);
			read_preview_subject_relations(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)),
				uint32_t(sdk.date), subject_relations);
		}
		for(auto const& relation : subject_relations) extra_terms.push_back(relation.type + "_title");
		extra_terms.push_back("personal_union_title");
		extra_terms.push_back("daimyo_vassal_title");
		extra_terms.push_back("vassal_title");
		extra_terms.push_back("march_title");
		for(auto const& entry : files.list("common/institutions", ".txt")) { // institution names (technology page)
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
				if(document.nodes[top].block) extra_terms.push_back(document.nodes[top].key);
		}
		for(auto const& entry : files.list("missions", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			read_preview_mission_series(*document, mission_series, uint32_t(catalog.event_documents.size()));
			catalog.event_documents.push_back(std::move(document));
		}
		for(auto const& series : mission_series)
			for(auto const& mission : series.missions) extra_terms.push_back(mission.key + "_title");
		// Decision titles (<key>_title) for the decisions page; the decisions themselves are read later.
		for(auto const& entry : files.list("decisions", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
				if(document.nodes[top].block && document.nodes[top].key == "country_decisions")
					for(auto d = document.nodes[top].first_child; d; d = document.nodes[d].next_sibling)
						if(document.nodes[d].block) extra_terms.push_back(document.nodes[d].key + "_title");
		}
		// customizable_localization defined_text: EU4 shows the first text whose trigger holds. One with no trigger
		// before any triggered text always wins, so it resolves at import ([Root.GetSelectableMissionTitle] is
		// SELECTABLE_MISSION_TITLE, "Branching Mission"); a text behind a trigger is left to play.
		for(auto const& entry : files.list("customizable_localization", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block || document.nodes[top].key != "defined_text") continue;
				std::string name, key;
				bool settled = false;
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					if(!document.nodes[field].block && document.nodes[field].key == "name") name = document.nodes[field].value;
					if(settled || !document.nodes[field].block || document.nodes[field].key != "text") continue;
					settled = true;
					bool triggered = false;
					std::string localisation;
					for(auto part = document.nodes[field].first_child; part; part = document.nodes[part].next_sibling) {
						if(document.nodes[part].key == "trigger") triggered = true;
						if(!document.nodes[part].block && document.nodes[part].key == "localisation_key") localisation = document.nodes[part].value;
					}
					if(!triggered) key = localisation;
				}
				if(!name.empty() && !key.empty()) { defined_texts[name] = key; extra_terms.push_back(key); }
			}
		}
		std::error_code dlc_error;
		// DataFiles resolves files only; the install root is the folder holding launcher-settings.json.
		const auto install_root = files.resolve("launcher-settings.json").parent_path();
		// In sorted folder and file order, so the list (and the campaign content key it feeds) does not depend on the
		// filesystem's enumeration order (Harbor #416).
		std::vector<std::filesystem::path> dlc_files;
		if(!install_root.empty()) for(auto const& folder : std::filesystem::directory_iterator(install_root / "dlc", dlc_error)) {
			if(!folder.is_directory()) continue;
			for(auto const& file : std::filesystem::directory_iterator(folder.path(), dlc_error))
				if(file.path().extension() == ".dlc") dlc_files.push_back(file.path());
		}
		std::ranges::sort(dlc_files);
		for(auto const& path : dlc_files) {
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(document.nodes.empty()) continue;
			for(auto field = document.nodes[0].first_child; field; field = document.nodes[field].next_sibling)
				if(!document.nodes[field].block && document.nodes[field].key == "name") installed_dlcs.push_back(document.nodes[field].value);
		}
		// EU4 writes the DLCs it set up to <Documents>/Paradox Interactive/Europa Universalis IV/logs/game.log
		// ("Setting up DLC <name> : Enabled"); the names there extend the installed list.
		{
			PWSTR documents = nullptr;
			if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
				const auto log = std::filesystem::path(documents) / L"Paradox Interactive" / L"Europa Universalis IV" / L"logs" / L"game.log";
				CoTaskMemFree(documents);
				std::ifstream stream(log, std::ios::binary);
				std::vector<std::string> logged; // in log order (an unordered map's order varied with the log's contents, #416)
				for(std::string line; std::getline(stream, line);) {
					constexpr std::string_view marker = "Setting up DLC ";
					const auto at = line.find(marker);
					if(at == std::string::npos) continue;
					const auto rest = std::string_view(line).substr(at + marker.size());
					const auto split = rest.rfind(" : ");
					if(split == std::string_view::npos) continue;
					auto dlc_state = rest.substr(split + 3);
					while(!dlc_state.empty() && (dlc_state.back() == '\r' || dlc_state.back() == ' ')) dlc_state.remove_suffix(1);
					if(std::string name(rest.substr(0, split)); std::ranges::find(logged, name) == logged.end()) logged.push_back(std::move(name));
				}
				// Mercator runs with every DLC: a DLC the log names counts whether that launch enabled it or not, and also when
				// no dlc/<folder>/*.dlc names it (Common Sense, Art of War, Rights of Man and others ship without one here).
				// MERCATOR_DLCS below still narrows the list for studies of saves made under other DLCs.
				for(auto const& name : logged)
					if(std::ranges::find(installed_dlcs, name) == installed_dlcs.end()) installed_dlcs.push_back(name);
			}
		}
		// Studies: MERCATOR_DLCS=<a save's meta file> uses that save's dlc_enabled list instead, so Mercator's start can be
		// compared with a save made under other DLCs.
		if(const auto* meta_path = std::getenv("MERCATOR_DLCS"); meta_path && *meta_path) {
			const auto document = mercator::eu4::script::parse(read_pdx_asset(meta_path), meta_path);
			for(auto field = document.nodes.empty() ? 0 : document.nodes[0].first_child; field; field = document.nodes[field].next_sibling)
				if(document.nodes[field].block && document.nodes[field].key == "dlc_enabled") {
					installed_dlcs.clear();
					for(auto item = document.nodes[field].first_child; item; item = document.nodes[item].next_sibling)
						installed_dlcs.push_back(!document.nodes[item].key.empty() ? document.nodes[item].key : document.nodes[item].value);
				}
		}
		for(size_t i = 1; i < sdk.countries.size(); ++i) extra_terms.push_back(sdk.countries[i].tag + "_ADJ");
		for(auto const& entry : files.list("common/units", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(document.nodes.empty()) continue;
			preview_unit_definition unit;
			for(auto field = document.nodes[0].first_child; field; field = document.nodes[field].next_sibling) {
				if(document.nodes[field].block) continue;
				auto const& node = document.nodes[field];
				if(node.key == "type") unit.kind = node.value;
				if(node.key == "unit_type") unit.unit_type = node.value;
				static constexpr std::array<std::string_view, 7> pip_keys{"maneuver", "offensive_morale", "defensive_morale",
					"offensive_fire", "defensive_fire", "offensive_shock", "defensive_shock"};
				if(const auto pip = std::ranges::find(pip_keys, std::string_view(node.key)); pip != pip_keys.end())
					unit.pips[size_t(pip - pip_keys.begin())] = float(preview_script_number(node.value));
				if(node.key == "hull_size") unit.hull_size = float(preview_script_number(node.value));
				if(node.key == "base_cannons") unit.base_cannons = float(preview_script_number(node.value));
				if(node.key == "sail_speed") unit.sail_speed = float(preview_script_number(node.value));
				if(node.key == "trade_power") unit.trade_power = float(preview_script_number(node.value));
				if(node.key == "blockade") unit.blockade = float(preview_script_number(node.value));
			}
			const auto key = path.stem().string();
			extra_terms.push_back(key);
			unit_definitions.insert_or_assign(key, std::move(unit));
		}
		for(size_t tree = 0; tree < technology_trees.size(); ++tree) {
			const auto path = files.resolve(std::string("common/technologies/") + technology_trees[tree] + ".txt");
			technologies[tree] = read_preview_technologies(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			for(size_t level = 0; level < technologies[tree].size(); ++level)
				extra_terms.push_back(std::string(technology_trees[tree]) + "_tech_cs_" + std::to_string(level) + "_name");
		}
	}
	if(frontend_ui) {
		// Advisor type names and their modifiers' names (court page).
		for(auto const& entry : files.list("common/advisortypes", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				extra_terms.push_back(document.nodes[top].key);
				for(auto const& [k, v] : preview_modifiers_of(document, top)) for(auto const& candidate : preview_modifier_name_keys(k)) extra_terms.push_back(candidate);
			}
		}
		// Event modifier names and their modifiers' names, for the event window's option tooltips.
		for(auto const& [name, effects] : province_rules.event_modifiers) {
			extra_terms.push_back(name);
			for(auto const& [key, value] : effects.modifiers)
				for(auto const& candidate : preview_modifier_name_keys(key)) extra_terms.push_back(candidate);
		}
		for(auto const& category : action_categories) extra_terms.push_back("DIPLOMACYACTION_CATEGORY_" + std::string(category));
		for(auto const& action : builtin_actions) extra_terms.emplace_back(action.key);
		for(auto const& entry : files.list("common/new_diplomatic_actions", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(uint32_t node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				auto const& block = document.nodes[node];
				if(!block.block || block.key == "static_actions") continue;
				const auto category = std::ranges::find(action_categories, document.scalar(node, "category"));
				if(category == action_categories.end()) continue;
				scripted_action action{block.key, unsigned(category - action_categories.begin()), {}};
				for(const auto child : document.children(node, "is_visible"))
					action.visible = read_preview_start_condition(document, child);
				extra_terms.push_back(block.key + "_title");
				extra_terms.push_back(block.key);
				scripted_actions.push_back(std::move(action));
			}
		}
	}
	const auto ui_terms = frontend_ui ? read_preview_ui_terms(files, sdk, extra_terms) : std::unordered_map<std::string, std::wstring>{};
	const auto term = [&](std::string const& key, bool government = false) {
		auto found = ui_terms.find(key);
		if(government && (found == ui_terms.end() || found->second.empty()))
			found = ui_terms.find(key + "_name");
		if(found != ui_terms.end() && !found->second.empty()) return found->second;
		auto label = preview_script_text(key);
		if(frontend_ui) {
			std::replace(label.begin(), label.end(), L'_', L' ');
			if(!label.empty() && label.front() >= L'a' && label.front() <= L'z') label.front() -= L'a' - L'A';
		}
		return label;
	};
	read_preview_sites(files, sdk, catalog);
	if(!bookmark_name.empty()) catalog.bookmark_name = term(bookmark_name);
	if(!bookmark_desc.empty()) catalog.bookmark_description = term(bookmark_desc);
	std::ranges::sort(listed_bookmarks, [](auto const& a, auto const& b) {
		return a.date != b.date ? a.date < b.date : a.is_default != b.is_default ? a.is_default : a.order < b.order; });
	for(auto const& mark : listed_bookmarks) {
		// FE_BOOKMARK_DATE's text: the day with two digits, the month's name and the year ("01 January 1492").
		static constexpr std::array<char const*, 12> months{"January", "February", "March", "April", "May", "June", "July",
			"August", "September", "October", "November", "December"};
		const unsigned month = mark.date / 100 % 100, day = mark.date % 100;
		std::wstring date = (day < 10 ? L"0" : L"") + std::to_wstring(day) + L" " +
			(month >= 1 && month <= 12 ? term(months[month - 1]) : std::wstring{}) + L" " + std::to_wstring(mark.date / 10000);
		catalog.bookmarks.push_back({term(mark.name), std::move(date), mark.date == uint32_t(sdk.date)});
	}
	catalog.start_days = preview_calendar_days(uint32_t(sdk.date));
	catalog.start_year = int(sdk.date / 10000);
	catalog.defines = read_preview_defines(files);
	for(auto const& entry : files.list("common/dynasty_colors", ".txt")) {
		const auto path = files.resolve(entry);
		std::ifstream stream(path, std::ios::binary);
		if(!stream) continue;
		const std::string source(std::istreambuf_iterator<char>{stream}, {});
		const auto document = mercator::eu4::script::parse(source, mercator::eu4::display_path(path));
		if(document.nodes.empty()) continue;
		for(auto top = document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
			auto const& n = document.nodes[top];
			if(!n.block || n.key != "color") continue;
			std::array<int, 3> rgb{};
			size_t k = 0;
			for(auto c = n.first_child; c && k < 3; c = document.nodes[c].next_sibling) rgb[k++] = int(preview_script_number(document.nodes[c].value));
			if(k == 3) catalog.dynasty_colors.push_back(rgb);
		}
	}
	catalog.sim_rules = preview_military_sim_rules::from(catalog.defines);
	// MERCATOR_DEFINES_DUMP=<file>: the resolved defines (base game and mods), one "NAMESPACE.NAME value" a line.
	if(const char* dump_path = std::getenv("MERCATOR_DEFINES_DUMP"))
		if(std::FILE* dump = std::fopen(dump_path, "w")) {
			std::vector<std::pair<std::string, double>> sorted(catalog.defines.values.begin(), catalog.defines.values.end());
			std::ranges::sort(sorted);
			for(auto const& [key, value] : sorted) std::fprintf(dump, "%s %.17g\n", key.c_str(), value);
			std::fclose(dump);
		}
	if(frontend_ui) {
		catalog.current_age_index = preview_current_age(ages, int(sdk.date / 10000));
		if(catalog.current_age_index) {
			catalog.current_age = term(ages[catalog.current_age_index - 1].key);
			catalog.current_age_key = ages[catalog.current_age_index - 1].key;
		}
	}
	std::vector<dcon::nation_id> countries(sdk.countries.size());
	for(size_t i = 1; i < countries.size(); ++i) {
		const auto nation = state.world.create_nation();
		countries[i] = nation;
		auto& entry = catalog.countries[i];
		const auto& definition = sdk.countries[i];
		entry.nation = nation;
		// A tribe starts each part at NCountry.TRIBE_STARTING_DEV / 3 (FUN_1404202d0), in thousandths.
		entry.tribe_development.fill(int32_t(std::lround(catalog.defines.get("NCountry.TRIBE_STARTING_DEV", 3.0) / 3.0 * 1000.0)));
		entry.name = preview_script_text(definition.name);
		entry.label = entry.name + L" (" + simple_fs::utf8_to_native(definition.tag) + L")";
		const auto wide = [](std::string_view s) { return preview_script_text(s); };
		entry.profile = L"Government " + term(definition.government, true);
		if(definition.rank) entry.profile += L" | Rank " + std::to_wstring(definition.rank);
		if(!definition.technology_group.empty()) entry.profile += L" | Technology " + term(definition.technology_group);
		entry.profile += L"\r\nCulture " + term(definition.culture) + L" | State religion " + term(definition.religion);
		if(!definition.ruler.name.empty()) entry.profile += L"\r\nRuler " + wide(definition.ruler.name);
		if(!definition.heir.name.empty()) entry.profile += L" | Heir " + wide(definition.heir.name);
		entry.tag = definition.tag;
		entry.start_tag = definition.tag;
		entry.mission_start_tag = definition.tag;
		tags.emplace(definition.tag, unsigned(i));
		entry.flag = definition.flag;
		const auto& color = sdk.countries[i].color;
		entry.color = rgb(color[0], color[1], color[2]);
		state.world.nation_set_color(nation, entry.color);
	}
	if(frontend_ui) read_preview_management(catalog, sdk, tags, term);
	// War goal provinces of the wars in progress (history/wars: `name` and `war_goal = { province = N }`).
	if(frontend_ui && !catalog.wars.empty())
		for(auto const& entry : files.list("history/wars", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(document.nodes.empty()) continue;
			std::wstring name;
			unsigned province = 0;
			for(auto node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				auto const& n = document.nodes[node];
				if(!n.block && n.key == "name") name = preview_script_text(n.value);
				else if(n.block && n.key == "war_goal")
					for(auto part = n.first_child; part; part = document.nodes[part].next_sibling)
						if(!document.nodes[part].block && document.nodes[part].key == "province")
							province = unsigned(std::atoi(document.nodes[part].value.c_str()));
			}
			if(!province || province > 0xffff) continue;
			for(auto& war : catalog.wars) if(war.name == name) war.goal_province = uint16_t(province);
		}
	// last_war_ended (country +0xd0c, read by had_recent_war): from history/wars. In the 1444 save a country in a war at the
	// start has the start date, one that left wars before the start has its last rem_attacker/rem_defender date (102 of 102),
	// and one with none has 1.1.1. Countries whose history only has later wars get dates after the start in the save by a
	// rule not identified (121 of the 164 that exist); theirs stays unknown.
	// The same walk gives the start's truces: a country leaving a history war on or before the start date
	// (rem_attacker / rem_defender) takes a truce with each country then on the other side, dated that day, for
	// NDiplomacy.TRUCE_YEARS; one still running at the start is kept. England1444_11_13 holds 54 such pairs (truce=yes,
	// last_war the leaving date: Varna's at 1444.11.11, Karaman's 1444.8.1, Lombardy's 1441.11.20), all of them this rule's.
	std::vector<std::tuple<std::string, std::string, int>> history_truces;
	if(frontend_ui) {
		std::unordered_map<std::string, int> ended;
		std::unordered_set<std::string> fighting, later;
		for(auto const& entry : files.list("history/wars", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			if(document.nodes.empty()) continue;
			struct step { int days; bool add; bool attacker; std::string tag; };
			std::vector<step> steps;
			std::wstring war_name;
			preview_catalog::history_war info{INT_MAX, {}, {}};
			for(auto node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				auto const& n = document.nodes[node];
				if(!n.block && n.key == "name") war_name = preview_script_text(n.value);
				if(n.block && n.key == "war_goal")
					for(auto part = n.first_child; part; part = document.nodes[part].next_sibling) {
						auto const& q = document.nodes[part];
						if(q.key == "casus_belli") info.casus_belli = q.value;
						else if(q.key == "type") info.war_goal = q.value;
					}
			}
			for(auto node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				auto const& n = document.nodes[node];
				if(!n.block) continue;
				const auto date = preview_history_date(n.key);
				if(!date) continue;
				for(auto part = n.first_child; part; part = document.nodes[part].next_sibling) {
					auto const& q = document.nodes[part];
					if(q.block) continue;
					const bool add = q.key == "add_attacker" || q.key == "add_defender";
					if(add || q.key == "rem_attacker" || q.key == "rem_defender")
						steps.push_back({preview_calendar_days(date), add, q.key == "add_attacker" || q.key == "rem_attacker", q.value});
				}
			}
			std::ranges::stable_sort(steps, {}, &step::days);
			for(auto const& st : steps) if(st.add) { info.start_days = std::min(info.start_days, st.days); break; }
			if(!war_name.empty() && info.start_days != INT_MAX) catalog.history_wars.emplace(war_name, std::move(info));
			std::unordered_set<std::string> in;
			std::unordered_map<std::string, bool> side; // attacker or not
			for(auto const& st : steps) {
				if(st.days > catalog.start_days) { later.insert(st.tag); continue; }
				if(st.add) { in.insert(st.tag); side[st.tag] = st.attacker; }
				else if(in.erase(st.tag)) {
					auto& e = ended[st.tag]; e = std::max(e == 0 ? INT_MIN : e, st.days);
					for(auto const& other : in)
						if(side[other] != st.attacker) history_truces.emplace_back(st.tag, other, st.days);
				}
			}
			fighting.insert(in.begin(), in.end());
		}
		for(auto& entry : catalog.countries) {
			if(fighting.contains(entry.tag)) entry.last_war_ended = catalog.start_days;
			else if(const auto found = ended.find(entry.tag); found != ended.end()) entry.last_war_ended = found->second;
			else if(later.contains(entry.tag)) entry.last_war_known = false;
		}
	}
	auto& old_to_new = imported->source_to_map;
	auto& new_to_old = imported->map_to_source;
	old_to_new.resize(count);
	// Monsoon seasons per region (map/region.txt: monsoon = { 00.06.01 00.09.30 }).
	if(const auto region_path = files.resolve("map/region.txt"); !region_path.empty()) {
		const auto document = mercator::eu4::script::parse(read_pdx_asset(region_path), mercator::eu4::display_path(region_path));
		const auto day_of_year = [](std::string_view text) {
			static constexpr std::array<int, 12> before{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
			int parts[3]{};
			size_t at = 0;
			for(int k = 0; k < 3; ++k) {
				const auto end = text.find('.', at);
				parts[k] = std::atoi(std::string(text.substr(at, end == text.npos ? text.npos : end - at)).c_str());
				if(end == text.npos) break;
				at = end + 1;
			}
			return (parts[1] >= 1 && parts[1] <= 12 ? before[size_t(parts[1] - 1)] : 0) + std::max(0, parts[2] - 1);
		};
		for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
			if(!document.nodes[top].block) continue;
			for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
				if(!document.nodes[part].block || document.nodes[part].key != "monsoon") continue;
				std::vector<std::string> dates;
				for(auto d = document.nodes[part].first_child; d; d = document.nodes[d].next_sibling)
					dates.push_back(document.nodes[d].key.empty() ? document.nodes[d].value : document.nodes[d].key);
				if(dates.size() == 2) catalog.monsoon_seasons[document.nodes[top].key].emplace_back(day_of_year(dates[0]), day_of_year(dates[1]));
			}
		}
	}
	const auto climate_path = files.resolve("map/climate.txt");
	const auto climate_file = mercator::eu4::script::parse(read_pdx_asset(climate_path), mercator::eu4::display_path(climate_path));
	const auto climate = read_preview_climate_group(climate_file, count, climate_groups);
	const auto winter = read_preview_climate_group(climate_file, count, winter_groups);
	const auto monsoon = read_preview_climate_group(climate_file, count, monsoon_groups);
	const auto season_text = read_pdx_asset(files.resolve("map/seasons.txt"));
	if(!season_text.empty()) {
		const auto calendar = mercator::eu4::script::parse(season_text);
		catalog.seasons = read_preview_seasons(calendar);
		catalog.foliage_calendar = read_foliage_seasons(calendar);
	}
	const auto water = [&](size_t id) { return map.provinces[id].sea || map.provinces[id].lake; };
	const auto wide = [](std::string_view text) { return preview_script_text(text); };
	std::unordered_map<std::wstring, uint32_t> province_label_ids;
	const auto intern_province_label = [&](std::wstring text) {
		if(text.empty()) return 0u;
		auto [it, inserted] = province_label_ids.try_emplace(text, uint32_t(catalog.province_labels.size()));
		if(inserted) catalog.province_labels.push_back(std::move(text));
		return it->second;
	};
	const auto named_countries = [&](auto const& records) {
		std::wstring text;
		for(auto const& tag : records) {
			if(!text.empty()) text += L", ";
			const auto match = tags.find(tag);
			if(match == tags.end() || catalog.countries[match->second].name.empty()) text += wide(tag);
			else text += catalog.countries[match->second].name;
		}
		return intern_province_label(std::move(text));
	};
	const auto read_definition = [](std::filesystem::path const& path) { return read_pdx_asset(path); };
	const auto religion_icons = frontend_ui ? read_preview_religion_icons(files, read_definition) : preview_icon_index{};
	const auto goods_order = frontend_ui ? read_preview_trade_goods_order(files, read_definition) : preview_icon_index{};
	const auto append = [&](bool is_water) {
		for(size_t id = 1; id < count; ++id) {
			const auto& geo = map.provinces[id];
			if(!geo.pixel_count || water(id) != is_water) continue;
			const auto owner = sdk.owner.at(id);
			if(owner >= countries.size()) throw std::runtime_error("Invalid SDK province owner");
			const auto p = state.world.create_province();
			const auto map_id = province::to_map_id(p);
			if(!map_id || map_id != new_to_old.size()) throw std::runtime_error("Engine province allocation overflow");
			old_to_new[id] = map_id;
			new_to_old.push_back(uint16_t(id));
			catalog.names.push_back(names[id]);
			catalog.owners.push_back(owner);
			catalog.lakes.push_back(geo.lake);
			catalog.paintable_land.push_back(!is_water && !geo.wasteland);
			catalog.climate_zones.push_back(is_water ? uint8_t(0) : climate[id]);
			catalog.winter_zones.push_back(is_water ? uint8_t(0) : winter[id]);
			catalog.monsoon_zones.push_back(is_water ? uint8_t(0) : monsoon[id]);
			if(!is_water && owner) {
				auto& nation = catalog.countries[owner];
				++nation.owned;
				const auto& history = sdk.provinces[id];
				nation.total_development += int64_t(history.base_tax) + history.base_production + history.base_manpower;
			}
			state.world.province_set_mid_point(p, {float(geo.centroid_x), float(map.height - 1 - geo.centroid_y)});
			if(owner) state.world.force_create_province_ownership(p, countries[owner]);
			const auto& source = sdk.provinces[id];
			catalog.development.push_back(int64_t(source.base_tax) + source.base_production + source.base_manpower);
			const auto& country = sdk.countries[owner];
			const auto& terrain = geography.terrains.at(geography.terrain.at(id));
			const auto& area = geography.areas.at(geography.area.at(id));
			const auto& region = geography.regions.at(geography.region.at(id));
			if(frontend_ui) {
				preview_province_profile profile;
				profile.original_id = uint16_t(id);
				profile.kind = geo.lake ? preview_province_kind::lake : geo.sea ? preview_province_kind::sea :
					geo.wasteland ? preview_province_kind::impassable : preview_province_kind::land;
				profile.development = {source.base_tax, source.base_production, source.base_manpower};
				profile.terrain = intern_province_label(term(terrain));
				profile.terrain_key = intern_province_label(wide(terrain));
				if(const auto rule = terrain_rules.find(terrain); rule != terrain_rules.end()) {
					profile.movement_cost = rule->second.first;
					profile.terrain_supply = rule->second.second;
				}
				if(const auto found = terrain_defence.find(terrain); found != terrain_defence.end()) profile.terrain_defence = found->second;
				profile.area = intern_province_label(term(area));
				profile.inland_sea = inland_sea_ids.contains(unsigned(id)) || terrain == "inland_ocean";
				profile.region = intern_province_label(term(region));
				if(id < geography.continent.size() && geography.continent[id] && geography.continent[id] < geography.continents.size())
					profile.continent = intern_province_label(wide(geography.continents[geography.continent[id]]));
				profile.culture = intern_province_label(term(source.culture));
				profile.culture_key = source.culture;
				profile.area_key = area;
				profile.region_key = region;
				profile.terrain_name = terrain;
				if(id < geography.superregion.size() && geography.superregion[id] && geography.superregion[id] < geography.superregions.size())
					profile.superregion_key = geography.superregions[geography.superregion[id]];
				if(id < geography.continent.size() && geography.continent[id] && geography.continent[id] < geography.continents.size())
					profile.continent_key = geography.continents[geography.continent[id]];
				if(climate[id] >= 1 && climate[id] <= climate_groups.size()) profile.climate_key = std::string(climate_groups[climate[id] - 1]);
				else profile.climate_key = "temperate";
				profile.goods_key = source.trade_goods;
				profile.religion_key = source.religion;
				if(const auto cost = terrain_development_cost.find(terrain); cost != terrain_development_cost.end()) profile.local_development_cost += cost->second;
				if(climate[id] >= 1 && climate[id] <= climate_groups.size())
					if(const auto found = province_rules.static_modifiers.find(std::string(climate_groups[climate[id] - 1])); found != province_rules.static_modifiers.end())
						profile.local_development_cost += found->second.value("local_development_cost");
				profile.religion = intern_province_label(term(source.religion));
				profile.goods = intern_province_label(term(source.trade_goods));
				profile.religion_icon = preview_icon_lookup(religion_icons, source.religion, 0);
				profile.goods_icon = preview_icon_lookup(goods_order, source.trade_goods, 1);
				profile.cores = named_countries(source.cores);
				const auto country_ids = [&](auto const& records) {
					std::vector<unsigned> ids;
					for(auto const& tag : records)
						if(const auto match = tags.find(tag); match != tags.end()) ids.push_back(match->second);
					return ids;
				};
				profile.core_countries = country_ids(source.cores);
				profile.river = id < river_pixels.size() && river_pixels[id] > 0;
				profile.claim_countries = country_ids(source.claims);
				if(const auto price = province_rules.base_prices.find(source.trade_goods); price != province_rules.base_prices.end())
					profile.goods_base_price = price->second;
				if(const auto goods = province_rules.goods_province.find(source.trade_goods); goods != province_rules.goods_province.end()) {
					profile.goods_land_forcelimit = goods->second.value("land_forcelimit");
					profile.goods_naval_forcelimit = goods->second.value("naval_forcelimit");
					profile.goods_trade_power_modifier = goods->second.value("province_trade_power_modifier");
					profile.goods_trade_power_value = goods->second.value("province_trade_power_value");
				}
				profile.claims = named_countries(source.claims);
				if(id < province_records.size()) {
					auto const& record = province_records[id];
					profile.capital_name = intern_province_label(wide(record.capital));
					profile.start_capital_name = profile.capital_name;
					profile.center_of_trade = record.center_of_trade;
					profile.latent_goods = record.latent_goods;
					profile.local_autonomy = record.local_autonomy;
					profile.parliament = record.parliament;
					profile.hre = record.hre;
					profile.discovered_by = record.discovered_by;
					profile.native_size = record.native_size;
					profile.native_ferocity = record.native_ferocity;
					profile.native_hostileness = record.native_hostileness;
					profile.city = record.city;
					profile.modifiers = record.modifiers;
					profile.triggered_modifiers = record.triggered_modifiers;
					for(auto const& key : record.modifiers) {
						profile.modifier_names.push_back(intern_province_label(term(key)));
						const auto rule = province_rules.event_modifiers.find(key);
						profile.modifier_pictures.push_back(rule == province_rules.event_modifiers.end() || rule->second.picture.empty() ?
							std::string{} : "gfx/interface/ideas_EU4/" + rule->second.picture + ".dds");
					}
					profile.buildings = record.buildings;
					for(auto const& key : record.buildings)
						profile.building_names.push_back(intern_province_label(term("building_" + key)));
				}
				if(id < trade_network.province_node.size() && trade_network.province_node[id] < trade_network.nodes.size())
					profile.trade_node = intern_province_label(term(trade_network.nodes[trade_network.province_node[id]].name));
					profile.trade_node_index = uint16_t(trade_network.province_node[id]);
				profile.coastal = !is_water && std::any_of(map.geometry.begin(uint16_t(id)), map.geometry.end(uint16_t(id)),
					[&](auto const& edge) { return map.provinces[edge.to].sea; });
				catalog.province_profiles.push_back(std::move(profile));
			}
			const auto color = geo.lake ? rgb(105,153,180) : geo.sea ? ocean :
				geo.wasteland ? rgb(105,104,100) : owner ? state.world.nation_get_color(countries[owner]) : rgb(190,184,167);
			colors.push_back(color);
			// Alpha controls where a political layer covers the original ground material. EU4's water shader blends the sea
			// toward the province colour by its alpha (pdxwater.shader: lerp(waterColor, vSample.rgb, saturate(vSample.a))),
			// and its political captures show the sea in colormap_water's own blue, so sea and lakes carry no alpha here.
			// The colour stays for Mercator's older water path, which reads only the RGB. Map modes that do colour the sea
			// (trade nodes) set their own entries.
			const bool painted = owner && !is_water && !geo.wasteland;
			catalog.political_colors.push_back(painted ? color : color & 0x00ffffffu);
			uint32_t occupation = 0;
			unsigned controller_id = owner;
			if(painted && !source.controller.empty() && source.controller != "---" && source.controller != country.tag) {
				if(auto controller = tags.find(source.controller); controller != tags.end()) {
					controller_id = controller->second;
					occupation = catalog.countries[controller_id].color;
					++catalog.occupations;
				} else {
					++catalog.unresolved_controllers;
				}
			}
			catalog.occupation_colors.push_back(occupation);
			catalog.controllers.push_back(controller_id);
			auto prefix = (names[id].empty() ? L"" : names[id] + L" | ") + L"Province " + std::to_wstring(id) + L" | ";
			catalog.owner_text_offsets.push_back(prefix.size());
			details.push_back(std::move(prefix) +
				L" | " + (is_water ? (geo.lake ? L"lake" : L"sea") : geo.wasteland ? L"impassable land" : L"land") +
				L" | " + wide(terrain) + L" | " + wide(area) + L" / " + wide(region) +
				L"\r\nCulture " + wide(source.culture) + L" | Religion " + wide(source.religion) +
				L" | Development " + std::to_wstring(source.base_tax) + L"/" +
				std::to_wstring(source.base_production) + L"/" + std::to_wstring(source.base_manpower) +
				L" | Trade good " + wide(source.trade_goods));
		}
	};
	append(false);
	const auto sea_boundary = new_to_old.size();
	append(true);
	if(sea_boundary < new_to_old.size())
		state.province_definitions.first_sea_province = province::from_map_id(uint16_t(sea_boundary));
	{
		// EU4 names a province after its owner: common/province_names/<TAG>.txt, then the owner's primary culture's
		// file, then its culture group's, then the localized name.
		phase("owner province names");
		auto groups = culture_groups;
		if(groups.empty())
			for(auto const& entry : files.list("common/cultures", ".txt")) {
				const auto path = files.resolve(entry);
				read_preview_culture_groups(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)), groups);
			}
		std::unordered_map<std::string, uint32_t> set_of;
		// Some entries name a localisation key instead (PROVINCE132CATALAN -> "Estíria"); those are resolved below.
		struct keyed { uint32_t set; uint16_t province; std::string key; };
		std::vector<keyed> keyed_names;
		const auto is_key = [](std::string const& value) {
			return value.size() >= 6 && std::all_of(value.begin(), value.end(),
				[](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; });
		};
		for(auto const& entry : files.list("common/province_names", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			std::unordered_map<uint16_t, std::wstring> set;
			for(uint32_t node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				const auto& item = document.nodes[node];
				unsigned original = 0;
				const auto [last, error] = std::from_chars(item.key.data(), item.key.data() + item.key.size(), original);
				if(error != std::errc{} || last != item.key.data() + item.key.size() || !original || original > UINT16_MAX) continue;
				// An entry is a name, or a block of the province's name and then its capital's
				// (hungarian.txt: 4240 = { "Székesfehérvár" "Székesfehérvár" }); the map label uses the first.
				std::string const* value = item.block ? nullptr : &item.value;
				if(item.block && item.first_child && document.nodes[item.first_child].key.empty() && !document.nodes[item.first_child].block)
					value = &document.nodes[item.first_child].value;
				if(!value || value->empty()) continue;
				set[uint16_t(original)] = preview_script_text(*value);
				if(is_key(*value)) keyed_names.push_back({uint32_t(catalog.province_name_sets.size()), uint16_t(original), *value});
			}
			if(set.empty()) continue;
			set_of[entry.stem().string()] = uint32_t(catalog.province_name_sets.size());
			catalog.province_name_sets.push_back(std::move(set));
		}
		if(!keyed_names.empty()) {
			std::vector<std::string> keys;
			for(auto const& item : keyed_names) keys.push_back(item.key);
			const auto localized = read_preview_ui_terms(files, sdk, keys);
			for(auto const& item : keyed_names)
				if(const auto found = localized.find(item.key); found != localized.end() && !found->second.empty())
					catalog.province_name_sets[item.set][item.province] = found->second;
		}
		const auto set_for = [&](std::string const& key) {
			const auto found = key.empty() ? set_of.end() : set_of.find(key);
			return found == set_of.end() ? UINT32_MAX : found->second;
		};
		for(size_t i = 1; i < countries.size() && i < catalog.countries.size(); ++i) {
			const auto& definition = sdk.countries[i];
			const auto group = groups.find(definition.culture);
			catalog.countries[i].province_name_sets = {set_for(definition.tag), set_for(definition.culture),
				set_for(group == groups.end() ? std::string{} : group->second)};
		}
		catalog.source_ids = new_to_old;
	}

	if(bookmark_center && bookmark_center < count) {
		const auto place = geography.city(bookmark_center);
		const float y = place.image_y(map.height);
		if(place.defined() && place.x >= 0.f && place.x < map.width && y >= 0.f && y < map.height)
			catalog.bookmark_center = glm::vec2{place.x / map.width, y / map.height};
	}
	for(size_t i = 1; i < countries.size(); ++i) {
		auto capital = sdk.countries[i].capital;
		// A history capital the country does not own (WAI's 1106, TTT's) is replaced by a province it owns, as EU4's start
		// save has WAI at 2738, its only province (Harbor #340). Which province EU4 picks among several is not traced:
		// the first owned land province by id.
		if(capital && capital < count && sdk.owner[capital] != i)
			for(size_t p = 1; p < count; ++p)
				if(sdk.owner[p] == i && old_to_new[p] && !water(p)) { capital = decltype(capital)(p); break; }
		if(!capital || capital >= count || !old_to_new[capital]) continue;
		state.world.nation_set_capital(countries[i], province::from_map_id(old_to_new[capital]));
		// Place locators only on land actually owned by the country.
		if(water(capital) || sdk.owner[capital] != i) continue;
		auto& entry = catalog.countries[i];
		const auto place = geography.city(capital);
		const float y = place.image_y(map.height);
		if(place.defined() && place.x >= 0.f && place.x < map.width && y >= 0.f && y < map.height &&
				map.at(unsigned(place.x), unsigned(y)) == capital) {
			entry.position = {place.x / map.width, y / map.height};
		} else {
			const auto& bounds = map.provinces[capital];
			bool found = false;
			for(unsigned py = bounds.min_y; py <= bounds.max_y && !found; ++py)
				for(unsigned px = bounds.min_x; px <= bounds.max_x; ++px) if(map.at(px, py) == capital) {
					entry.position = {(px + .5f) / map.width, (py + .5f) / map.height};
					found = true;
					break;
				}
			if(!found) continue;
		}
		entry.capital = old_to_new[capital];
	}
	if(frontend_ui) {
		// Values that depend on capitals resolve once every country's capital is known.
		for(size_t map_id = 1; map_id < catalog.province_profiles.size(); ++map_id) {
			auto& profile = catalog.province_profiles[map_id];
			if(profile.kind != preview_province_kind::land) continue;
			const auto owner = catalog.owners.at(map_id);
			const bool capital = owner && catalog.countries.at(owner).capital == map_id;
			const auto fort = preview_fort_level(province_rules, profile.buildings, profile.modifiers, capital);
			profile.fort_buildings = fort.buildings;
			profile.fort_capital = fort.capital;
			profile.fort_modifiers = fort.modifiers;
			profile.fort_level = fort.total();
			profile.garrison = profile.fort_level * province_rules.garrison_size;
			const auto slots = preview_building_slot_count(province_rules,
				profile.development[0] + profile.development[1] + profile.development[2], profile.city, profile.buildings, profile.modifiers);
			profile.building_slots = slots.allowed;
			profile.next_slot_development = slots.next_development;
			if(owner && profile.fort_level > 0) {
				++catalog.countries.at(owner).forts;
				catalog.countries.at(owner).fort_level_total += profile.fort_level;
			}
		}
		// Selected-nation facts for the country selection screen.
		const auto technology_path = files.resolve("common/technology.txt");
		const auto technology_doc = mercator::eu4::script::parse(read_pdx_asset(technology_path), mercator::eu4::display_path(technology_path));
		const auto tech_levels = read_preview_tech_start_levels(technology_doc);
		// Technology groups with is_primitive = yes (the `primitives` trigger).
		for(auto top = technology_doc.nodes.empty() ? 0 : technology_doc.nodes[0].first_child; top; top = technology_doc.nodes[top].next_sibling) {
			if(!technology_doc.nodes[top].block || technology_doc.nodes[top].key != "groups") continue;
			for(auto group = technology_doc.nodes[top].first_child; group; group = technology_doc.nodes[group].next_sibling) {
				if(technology_doc.nodes[group].block) catalog.tech_group_order.push_back(technology_doc.nodes[group].key);
				for(auto child = technology_doc.nodes[group].first_child; child; child = technology_doc.nodes[child].next_sibling)
					if(!technology_doc.nodes[child].block && technology_doc.nodes[child].key == "is_primitive" && technology_doc.nodes[child].value == "yes")
						catalog.primitive_tech_groups.insert(technology_doc.nodes[group].key);
			}
		}
		// "Production Efficiency +10%" lines, one per modifier, under EU4's own modifier names.
		const auto effect_text = [&](preview_modifier_list const& modifiers) {
			std::wstring text;
			for(auto const& [key, value] : modifiers) {
				std::wstring name;
				for(auto const& candidate : preview_modifier_name_keys(key))
					if(const auto found = ui_terms.find(candidate); found != ui_terms.end() && !found->second.empty()) { name = found->second; break; }
				if(name.empty()) name = term(key);
				if(!text.empty()) text += L"\r\n";
				text += name + L" " + simple_fs::utf8_to_native(preview_modifier_value_text(key, value));
			}
			return text;
		};
		// The religion view's religion_modifiers_listbox (religion_modifier_item): per religion its country modifiers, each
		// as ideas_EU4/<modifier>.dds and "<name>: <value>" in EU4's signed colours.
		for(auto const& [faith, info] : religions) {
			auto& rows = catalog.religion_modifier_rows[faith];
			for(auto const& [key, value] : info.country) {
				std::wstring name;
				for(auto const& candidate : preview_modifier_name_keys(key))
					if(const auto found = ui_terms.find(candidate); found != ui_terms.end() && !found->second.empty()) { name = found->second; break; }
				if(name.empty()) name = term(key);
				const auto shown = simple_fs::utf8_to_native(preview_tradition_value_text(key, value));
				rows.push_back({simple_fs::utf8_to_native("gfx/interface/ideas_EU4/" + key + ".dds"),
					name + L": " + (value < 0 ? L"\u00a7R" : L"\u00a7G") + shown + L"\u00a7!"});
			}
		}
		// Government flags inside a DLC conditional (celestial_empire's conditional = { allow = { has_dlc = "Mandate of Heaven" }
		// has_meritocracy = yes }): with the DLC active they are the reform's own flags, as if written outside it. Ming had
		// no meritocracy before (its monthly update zeroed it; EU4 starts 1444 at 99.7, Harbor #560).
		{
			static constexpr std::string_view flag_keys[] = {"heir", "monarchy", "is_elective", "has_harem", "religion", "republic", "dictatorship",
				"has_meritocracy", "papacy", "maintain_dynasty", "has_term_election", "foreign_slave_rulers", "royal_marriage", "native_mechanic",
				"allow_migration", "has_devotion", "lock_level_when_selected", "nomad"};
			const auto active = [&](std::string const& dlc) { return std::ranges::find(installed_dlcs, dlc) != installed_dlcs.end(); };
			for(auto& [key, reform] : government_reforms)
				for(auto const& conditional : reform.dlc_attributes)
					if(std::ranges::find(flag_keys, std::string_view(conditional.attribute)) != std::end(flag_keys) &&
							std::ranges::all_of(conditional.required, active) && std::ranges::none_of(conditional.forbidden, active))
						reform.flags.emplace_back(conditional.attribute, true);
		}
		// Government reforms for changes during play.
		for(auto const& [key, reform] : government_reforms) {
			auto& d = catalog.reform_data_by_key[key];
			d.modifiers.assign(reform.modifiers.begin(), reform.modifiers.end());
			d.flags = reform.flags;
			d.duration = reform.duration;
			d.fixed_rank = reform.fixed_rank;
			d.attributes = reform.attributes;
			for(auto const& conditional : reform.dlc_attributes) {
				const auto active = [&](std::string const& dlc) { return std::ranges::find(installed_dlcs, dlc) != installed_dlcs.end(); };
				if(std::ranges::all_of(conditional.required, active) && std::ranges::none_of(conditional.forbidden, active)) d.attributes.push_back(conditional.attribute);
			}
			d.name = term(key);
			d.effect = effect_text(reform.modifiers);
			if(!reform.icon.empty()) d.icon = simple_fs::utf8_to_native("government_reform_" + reform.icon);
		}
		catalog.basic_reform_of = basic_reforms;
		for(auto const& entry : files.list("common/governments", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					if(!document.nodes[part].block || document.nodes[part].key != "reform_levels") continue;
					auto& levels = catalog.reform_levels[document.nodes[top].key];
					auto& level_names = catalog.reform_level_names[document.nodes[top].key];
					for(auto level = document.nodes[part].first_child; level; level = document.nodes[level].next_sibling) {
						if(!document.nodes[level].block) continue;
						std::vector<std::string> reforms;
						for(auto r = document.nodes[level].first_child; r; r = document.nodes[r].next_sibling)
							if(document.nodes[r].block && document.nodes[r].key == "reforms")
								for(auto k = document.nodes[r].first_child; k; k = document.nodes[k].next_sibling)
									reforms.push_back(document.nodes[k].key.empty() ? document.nodes[k].value : document.nodes[k].key);
						levels.push_back(std::move(reforms));
						level_names.push_back(term(document.nodes[level].key));
					}
				}
			}
		}

		catalog.country_base_values = province_rules.country_base_values;
		for(auto const& [name, effects] : province_rules.event_modifiers) {
			catalog.named_modifiers.insert_or_assign(name, effects.modifiers);
			const auto label = ui_terms.find(name);
			catalog.modifier_texts.insert_or_assign(name, std::pair{label != ui_terms.end() && !label->second.empty() ? label->second : simple_fs::utf8_to_native(name),
				effect_text(effects.modifiers)});
		}
		for(auto dlc : installed_dlcs) { std::erase(dlc, '"'); catalog.active_dlcs.push_back(std::move(dlc)); }
		// on_actions pulses (common/on_actions): on_yearly_pulse*, on_bi_yearly_pulse*, on_thri_yearly_pulse*,
		// on_four_year_pulse*, on_five_year_pulse*.
		for(auto const& entry : files.list("common/on_actions", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				auto const& node = document.nodes[top];
				if(!node.block) continue;
				catalog.on_actions[node.key].emplace_back(document_index, top);
				unsigned months = 0;
				if(node.key.starts_with("on_yearly_pulse")) months = 12;
				else if(node.key.starts_with("on_bi_yearly_pulse")) months = 24;
				else if(node.key.starts_with("on_thri_yearly_pulse")) months = 36;
				else if(node.key.starts_with("on_four_year_pulse")) months = 48;
				else if(node.key.starts_with("on_five_year_pulse")) months = 60;
				if(!months) continue;
				preview_catalog::pulse pulse{months};
				for(auto part = node.first_child; part; part = document.nodes[part].next_sibling) {
					auto const& p = document.nodes[part];
					if(!p.block) continue;
					for(auto item = p.first_child; item; item = document.nodes[item].next_sibling) {
						auto const& i = document.nodes[item];
						if(p.key == "events") pulse.events.push_back(i.key.empty() ? i.value : i.key);
						else if(p.key == "random_events" && !i.block) pulse.random_events.emplace_back(std::atof(i.key.c_str()), i.value);
					}
				}
				catalog.pulses.push_back(std::move(pulse));
			}
		}
		// Ruler, heir and consort titles (common/government_names), for [Root.Monarch.GetTitle] and the court view.
		{
			auto paths = files.list("common/government_names", ".txt");
			std::ranges::sort(paths);
			for(auto const& entry : paths) {
				const auto path = files.resolve(entry);
				auto document = std::make_shared<mercator::eu4::script::Document>(
					mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
				if(document->nodes.empty()) continue;
				const auto index = uint32_t(catalog.event_documents.size());
				for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
					if(!document->nodes[top].block) continue;
					preview_catalog::government_name name{index};
					for(auto part = document->nodes[top].first_child; part; part = document->nodes[part].next_sibling) {
						auto const& p = document->nodes[part];
						if(p.key == "trigger" && p.block) name.trigger = part;
						auto* titles = p.key == "rank" ? &name.rank : p.key == "ruler_male" ? &name.ruler_male : p.key == "ruler_female" ? &name.ruler_female :
							p.key == "heir_male" ? &name.heir_male : p.key == "heir_female" ? &name.heir_female :
							p.key == "consort_male" ? &name.consort_male : p.key == "consort_female" ? &name.consort_female : nullptr;
						if(!titles || !p.block) continue;
						for(auto rank = p.first_child; rank; rank = document->nodes[rank].next_sibling) {
							const auto level = std::atoi(document->nodes[rank].key.c_str());
							if(level >= 1 && level <= 3) {
								(*titles)[size_t(level)] = document->nodes[rank].value;
								catalog.event_texts.try_emplace(document->nodes[rank].value);
							}
						}
					}
					catalog.government_names.push_back(std::move(name));
				}
				catalog.event_documents.push_back(std::move(document));
			}
		}
		// Buildings a country can build (common/buildings), with the technology level that allows each.
		{
			for(auto const& entry : files.list("common/buildings", ".txt")) {
				const auto path = files.resolve(entry);
				auto shared = std::make_shared<mercator::eu4::script::Document>(
					mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
				auto const& document = *shared;
				const auto index = uint32_t(catalog.event_documents.size());
				catalog.event_documents.push_back(shared);
				std::vector<uint32_t> tops;
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
					if(document.nodes[top].block) tops.push_back(top);
				for(const auto top : tops) {
					auto const& node = document.nodes[top];
					preview_catalog::building_def def{node.key};
					def.cost = std::atof(std::string(document.scalar(top, "cost")).c_str());
					def.months = std::atof(std::string(document.scalar(top, "time")).c_str());
					def.make_obsolete = std::string(document.scalar(top, "make_obsolete"));
					def.influencing_fort = document.scalar(top, "influencing_fort") == "yes";
					for(auto child = node.first_child; child; child = document.nodes[child].next_sibling) {
						auto const& c = document.nodes[child];
						if(!c.block) continue;
						if(c.key == "modifier") { auto m = preview_modifiers_of(document, child); def.modifiers.insert(def.modifiers.end(), m.begin(), m.end()); }
						else if(c.key == "manufactory")
							for(auto good = c.first_child; good; good = document.nodes[good].next_sibling)
								def.manufactory_goods.push_back(document.nodes[good].key.empty() ? document.nodes[good].value : document.nodes[good].key);
						else if(c.key == "on_built") { def.document = index; def.on_built = child; }
						else if(c.key == "on_obsolete") { def.document = index; def.on_obsolete = child; }
						else if(c.key == "on_destroyed") { def.document = index; def.on_destroyed = child; }
						else if(c.key == "ai_will_do") { def.document = index; def.ai_will_do = child; } // the AI building spender's scripted factor
						else if(c.key == "build_trigger") {
							def.document = index;
							def.build_trigger = child;
							for(auto test = c.first_child; test; test = document.nodes[test].next_sibling)
								if(document.nodes[test].key == "has_port" && document.nodes[test].value == "yes") def.needs_port = true;
						}
					}
					for(size_t tree = 0; tree < technologies.size() && def.unlock_tree < 0; ++tree)
						for(size_t level = 0; level < technologies[tree].size(); ++level)
							if(std::ranges::find(technologies[tree][level].unlocks, def.key) != technologies[tree][level].unlocks.end()) {
								def.unlock_tree = int(tree);
								def.unlock_level = unsigned(level);
								break;
							}
					catalog.building_defs.push_back(std::move(def));
				}
			}
			// Manufactories take the `manufactory` building's cost, time and modifiers.
			const auto base = std::ranges::find(catalog.building_defs, std::string("manufactory"), &preview_catalog::building_def::key);
			for(auto& def : catalog.building_defs) {
				if(def.manufactory_goods.empty() || base == catalog.building_defs.end()) continue;
				if(def.cost <= 0) def.cost = base->cost;
				if(def.months <= 0) def.months = base->months;
				def.modifiers.insert(def.modifiers.end(), base->modifiers.begin(), base->modifiers.end());
			}
			for(auto& def : catalog.building_defs) {
				def.name = term("building_" + def.key);
				def.effect = effect_text(def.modifiers);
			}
		}
		// Advisor types (common/advisortypes): category and modifiers.
		for(auto const& entry : files.list("common/advisortypes", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::advisor_type t{document.nodes[top].key};
				t.document = document_index;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].block && document.nodes[part].key == "chance") t.chance = part;
					else if(document.nodes[part].block && document.nodes[part].key == "ai_will_do") t.ai_will_do = part;
				const auto power = document.scalar(top, "monarch_power");
				t.category = power == "DIP" ? 1u : power == "MIL" ? 2u : 0u;
				for(auto const& [k, v] : preview_modifiers_of(document, top)) t.modifiers.emplace_back(k, v);
				t.name = term(t.key);
				t.effect = effect_text(t.modifiers);
				catalog.advisor_types.push_back(std::move(t));
			}
		}
		// Fetishist cults and dreamtime stories (common/fetishist_cults): their country modifiers (sprite is not one).
		for(auto const& entry : files.list("common/fetishist_cults", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				auto& cult_modifiers = catalog.cults[std::string(document.nodes[top].key)];
				for(auto const& [k, v] : preview_modifiers_of(document, top)) if(k != "sprite") cult_modifiers.emplace_back(k, v);
			}
		}
		// Historical advisors (history/advisors), placed into pools by preview_place_historical_advisors.
		{
			std::unordered_map<unsigned, uint16_t> compact_of;
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
			const int start_days = preview_calendar_days(uint32_t(sdk.date));
			for(auto const& entry : files.list("history/advisors", ".txt")) {
				const auto path = files.resolve(entry);
				const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
					if(!document.nodes[top].block || document.nodes[top].key != "advisor") continue;
					preview_catalog::historical_advisor h;
					for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
						auto const& p = document.nodes[part];
						if(p.key == "name") h.advisor.name = preview_script_text(p.value);
						else if(p.key == "type") h.advisor.type = p.value;
						else if(p.key == "skill") h.advisor.skill = std::clamp(std::atoi(p.value.c_str()), 1, 5);
						else if(p.key == "discount") h.advisor.discount = p.value == "yes";
						else if(p.key == "female") h.advisor.female = p.value == "yes";
						else if(p.key == "culture") h.advisor.culture = p.value;
						else if(p.key == "religion") h.advisor.religion = p.value;
						else if(p.key == "location") { const auto f = compact_of.find(unsigned(std::atoi(p.value.c_str()))); if(f != compact_of.end()) h.province = f->second; }
						else if(p.key == "date") { if(const auto d = preview_history_date(p.value)) h.from = preview_calendar_days(d) - start_days; }
						else if(p.key == "death_date") { if(const auto d = preview_history_date(p.value)) h.until = preview_calendar_days(d) - start_days; }
					}
					bool known = false;
					for(auto const& t : catalog.advisor_types) if(t.key == h.advisor.type) { h.advisor.category = t.category; known = true; }
					if(known && h.province) catalog.historical_advisors.push_back(std::move(h));
				}
			}
		}
		// Idea groups with a category (common/ideas), for choosing and buying ideas (eu4_preview_ideas.hpp).
		for(auto const& entry : files.list("common/ideas", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			bool used = false;
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				const auto category = document->scalar(top, "category");
				if(!document->nodes[top].block || category.empty()) continue;
				preview_catalog::idea_group_def def{document->nodes[top].key};
				def.category = category == "DIP" ? 1u : category == "MIL" ? 2u : 0u;
				def.name = term(def.key);
				def.document = index;
				for(auto child = document->nodes[top].first_child; child; child = document->nodes[child].next_sibling) {
					auto const& node = document->nodes[child];
					if(!node.block) continue;
					if(node.key == "trigger") def.trigger = child;
					else if(node.key == "ai_will_do") def.ai_will_do = child;
					else if(node.key == "bonus") { def.bonus = preview_modifiers_of(*document, child); def.bonus_effect = effect_text(def.bonus); }
					else if(node.key != "ai_will_do" && node.key != "start") {
						auto modifiers = preview_modifiers_of(*document, child);
						def.idea_names.push_back(term(node.key));
						def.idea_keys.push_back(node.key);
						def.idea_effects.push_back(effect_text(modifiers));
						def.idea_modifiers.push_back(std::move(modifiers));
					}
				}
				catalog.idea_groups.push_back(std::move(def));
				used = true;
			}
			if(used) catalog.event_documents.push_back(std::move(document));
		}
		// Scripted triggers (common/scripted_triggers) and effects (common/scripted_effects), used by name.
		for(auto const& entry : files.list("common/scripted_triggers", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling)
				if(document->nodes[top].block) catalog.scripted_triggers.insert_or_assign(document->nodes[top].key, std::pair{index, top});
			catalog.event_documents.push_back(std::move(document));
		}
		for(auto const& entry : files.list("common/scripted_effects", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling)
				if(document->nodes[top].block) catalog.scripted_effects.insert_or_assign(document->nodes[top].key, std::pair{index, top});
			catalog.event_documents.push_back(std::move(document));
		}
		// Policies (common/policies/*.txt, key = { monarch_power potential allow <modifiers> effect removed_effect ai_will_do }).
		for(auto const& entry : files.list("common/policies", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				if(!document->nodes[top].block) continue;
				preview_catalog::policy_entry policy;
				policy.key = document->nodes[top].key;
				policy.document = index;
				policy.title = term(policy.key);
				for(auto f = document->nodes[top].first_child; f; f = document->nodes[f].next_sibling) {
					auto const& n = document->nodes[f];
					if(n.block) {
						if(n.key == "potential") policy.potential = f;
						else if(n.key == "allow") policy.allow = f;
						else if(n.key == "effect") policy.effect = f;
						else if(n.key == "removed_effect") policy.removed_effect = f;
						else if(n.key == "ai_will_do") policy.ai_will_do = f;
					} else if(n.key == "monarch_power") policy.category = n.value == "DIP" ? 1 : n.value == "MIL" ? 2 : 0;
					else policy.modifiers.emplace_back(n.key, preview_script_number(n.value));
				}
				policy.effect_text = effect_text(policy.modifiers);
				catalog.policies.push_back(std::move(policy));
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Decisions (decisions/*.txt, country_decisions = { key = { potential allow effect ai_will_do } }), for the AI's
		// monthly pass (preview_ai_decisions).
		for(auto const& entry : files.list("decisions", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				if(!document->nodes[top].block || document->nodes[top].key != "country_decisions") continue;
				for(auto d = document->nodes[top].first_child; d; d = document->nodes[d].next_sibling) {
					if(!document->nodes[d].block) continue;
					preview_catalog::decision_entry decision{document->nodes[d].key, index};
					decision.title = term(decision.key + "_title");
					for(auto f = document->nodes[d].first_child; f; f = document->nodes[f].next_sibling) {
						auto const& n = document->nodes[f];
						if(!n.block && n.key == "major") decision.major = n.value == "yes"; // countrydecisionsview_major_decision_entry
						if(n.block && n.key == "color") { // the banner's colour, over DECISION_COLOR / MAJOR_DECISION_COLOR
							std::array<int, 3> rgb{};
							size_t k = 0;
							for(auto c = n.first_child; c && k < 3; c = document->nodes[c].next_sibling) rgb[k++] = int(preview_script_number(document->nodes[c].value));
							if(k == 3) decision.color = rgb;
						}
						if(!n.block) continue;
						if(n.key == "potential") decision.potential = f;
						else if(n.key == "allow") decision.allow = f;
						else if(n.key == "effect") decision.effect = f;
						else if(n.key == "ai_will_do") decision.ai_will_do = f;
					}
					catalog.decisions.push_back(std::move(decision));
				}
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Scripted functions (common/scripted_functions; preview_scripted_function in eu4_preview_events.hpp).
		for(auto const& entry : files.list("common/scripted_functions", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				auto const& node = document->nodes[top];
				if(!node.block) continue;
				preview_catalog::scripted_function function{index, {}};
				for(auto c = node.first_child; c; c = document->nodes[c].next_sibling) {
					if(!document->nodes[c].block || document->nodes[c].key != "condition") continue;
					preview_catalog::scripted_function_condition condition;
					for(auto f = document->nodes[c].first_child; f; f = document->nodes[f].next_sibling) {
						auto const& n = document->nodes[f];
						if(n.key == "potential" && n.block) condition.potential = f;
						else if(n.key == "allow" && n.block) condition.allow = f;
						else if(n.key == "tooltip" && !n.block) condition.tooltip = n.value;
					}
					function.conditions.push_back(std::move(condition));
				}
				catalog.scripted_functions[node.key] = std::move(function);
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Parliament bribes (common/parliament_bribes; eu4_preview_parliament.hpp). A later file's bribe of the same key
		// replaces the earlier one.
		for(auto const& entry : files.list("common/parliament_bribes", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				auto const& node = document->nodes[top];
				if(!node.block) continue;
				preview_catalog::parliament_bribe bribe{node.key, index};
				bribe.name = term(bribe.key);
				for(auto f = node.first_child; f; f = document->nodes[f].next_sibling) {
					auto const& n = document->nodes[f];
					if(n.key == "trigger") bribe.trigger = f;
					else if(n.key == "effect") bribe.effect = f;
					else if(n.key == "chance") bribe.chance = f;
					else if(n.key == "ai_will_do") bribe.ai_will_do = f;
				}
				const auto same = std::ranges::find(catalog.parliament_bribes, bribe.key, &preview_catalog::parliament_bribe::key);
				if(same != catalog.parliament_bribes.end()) *same = std::move(bribe);
				else catalog.parliament_bribes.push_back(std::move(bribe));
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Parliament issues (common/parliament_issues; eu4_preview_parliament.hpp). A later file's issue of the same key
		// replaces the earlier one (mods).
		for(auto const& entry : files.list("common/parliament_issues", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				auto const& node = document->nodes[top];
				if(!node.block) continue;
				preview_catalog::parliament_issue issue{node.key, index};
				issue.title = term(issue.key);
				std::vector<std::pair<std::string, double>> modifier;
				for(auto f = node.first_child; f; f = document->nodes[f].next_sibling) {
					auto const& n = document->nodes[f];
					if(!n.block) {
						if(n.key == "category") issue.category = int(preview_script_number(n.value));
						else if(n.key == "backing_percentage") issue.backing_percentage = int(preview_script_number(n.value));
						else if(n.key == "effect_duration") issue.effect_duration = int(preview_script_number(n.value));
						else if(n.key == "debate_duration") issue.debate_duration = int(preview_script_number(n.value));
						continue;
					}
					if(n.key == "allow") issue.allow = f;
					else if(n.key == "chance") issue.chance = f;
					else if(n.key == "ai_will_do") issue.ai_will_do = f;
					else if(n.key == "effect") issue.effect = f;
					else if(n.key == "modifier")
						for(auto m = n.first_child; m; m = document->nodes[m].next_sibling)
							if(!document->nodes[m].block) modifier.emplace_back(document->nodes[m].key, preview_script_number(document->nodes[m].value));
				}
				catalog.modifier_texts.insert_or_assign("parliament_issue_" + issue.key, std::pair{issue.title, effect_text(modifier)});
				catalog.named_modifiers["parliament_issue_" + issue.key] = std::move(modifier);
				const auto existing = std::ranges::find(catalog.parliament_issues, issue.key, &preview_catalog::parliament_issue::key);
				if(existing != catalog.parliament_issues.end()) *existing = std::move(issue);
				else catalog.parliament_issues.push_back(std::move(issue));
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Defender of the faith tiers (common/defender_of_faith: level, [range_from, range_to[ countries of the faith).
		for(auto const& entry : files.list("common/defender_of_faith", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				int level = 0;
				double from = 0;
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					if(document.nodes[f].block) continue;
					if(document.nodes[f].key == "level") level = int(preview_script_number(document.nodes[f].value));
					else if(document.nodes[f].key == "range_from") from = preview_script_number(document.nodes[f].value);
				}
				if(level > 0) catalog.defender_tiers.emplace_back(level, from);
			}
		}
		// Army professionalism levels (common/professionalism: army_professionalism, marker_sprite, hidden).
		for(auto const& entry : files.list("common/professionalism", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				bool hidden = false;
				double level = 0;
				std::string sprite;
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					if(document.nodes[f].block) continue;
					if(document.nodes[f].key == "hidden") hidden = document.nodes[f].value == "yes";
					else if(document.nodes[f].key == "army_professionalism") level = preview_script_number(document.nodes[f].value);
					else if(document.nodes[f].key == "marker_sprite") sprite = document.nodes[f].value;
				}
				if(!hidden) catalog.professionalism_markers.emplace_back(level, sprite);
			}
		}
		// Disasters (common/disasters/*.txt, key = { potential can_start ... }).
		for(auto const& entry : files.list("common/disasters", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto d = document->nodes[0].first_child; d; d = document->nodes[d].next_sibling) {
				if(!document->nodes[d].block) continue;
				preview_catalog::disaster_entry disaster{document->nodes[d].key, index};
				preview_read_disaster(*document, d, disaster);
				catalog.disasters.push_back(std::move(disaster));
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Rebel types (common/rebel_types/*.txt; eu4_preview_rebels.hpp), and their army names for the units.
		for(auto const& entry : files.list("common/rebel_types", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto t = document->nodes[0].first_child; t; t = document->nodes[t].next_sibling) {
				if(!document->nodes[t].block) continue;
				preview_catalog::rebel_type_entry type{document->nodes[t].key, index};
				preview_read_rebel_type(*document, t, type);
				catalog.event_texts.try_emplace(type.key + "_army");
				catalog.event_texts.try_emplace(type.key + "_title");
				catalog.event_texts.try_emplace(type.key + "_name");
				catalog.rebel_types.push_back(std::move(type));
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// Message types (interface/messagetypes.txt): which go to the log, and their category and icon type.
		try {
			const auto path = files.resolve(std::filesystem::path("interface") / "messagetypes.txt");
			if(!path.empty() && std::filesystem::exists(path)) {
				const auto doc = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
				if(!doc.nodes.empty())
					for(auto t = doc.nodes[0].first_child; t; t = doc.nodes[t].next_sibling) {
						if(!doc.nodes[t].block) continue;
						preview_catalog::message_type type;
						for(auto f = doc.nodes[t].first_child; f; f = doc.nodes[f].next_sibling) {
							auto const& n = doc.nodes[f];
							std::string v = n.value;
							std::erase(v, '"');
							if(!n.block && n.key == "category") type.category = v;
							else if(!n.block && n.key == "msg_icontype") type.icon = v;
							else if(n.block)
								for(auto g = n.first_child; g; g = doc.nodes[g].next_sibling)
									if(!doc.nodes[g].block && doc.nodes[g].value == "yes") {
										if(doc.nodes[g].key == "log") type.log = true;
										else if(doc.nodes[g].key == "popup") type.popup = true;
										else if(doc.nodes[g].key == "onmap") type.onmap = true;
										else if(doc.nodes[g].key == "pausepopup") type.pause = true;
										else if(doc.nodes[g].key == "icon") type.map_icon = true;
									}
						}
						catalog.message_types.insert_or_assign(doc.nodes[t].key, std::move(type));
					}
			}
		} catch(std::exception const&) {
		}
		// Revolt triggers (common/revolt_triggers; FUN_140285220 reports "Duplicate revolt trigger" and keeps the first).
		for(auto const& entry : files.list("common/revolt_triggers", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto t = document->nodes[0].first_child; t; t = document->nodes[t].next_sibling)
				if(document->nodes[t].block) catalog.revolt_triggers.try_emplace(document->nodes[t].key, index, t);
			catalog.event_documents.push_back(std::move(document));
		}
		// Country events (events/*.txt) for the event engine (eu4_preview_events.hpp).
		for(auto const& entry : files.list("events", ".txt")) {
			const auto path = files.resolve(entry);
			auto document = std::make_shared<mercator::eu4::script::Document>(
				mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			if(document->nodes.empty()) continue;
			const auto index = uint32_t(catalog.event_documents.size());
			for(auto top = document->nodes[0].first_child; top; top = document->nodes[top].next_sibling) {
				auto const& node = document->nodes[top];
				if(!node.block || (node.key != "country_event" && node.key != "province_event")) continue;
				preview_catalog::event_entry event{{}, index, top};
				event.province = node.key == "province_event";
				for(auto field = node.first_child; field; field = document->nodes[field].next_sibling) {
					auto const& f = document->nodes[field];
					if(!f.block && f.key == "id") event.id = f.value;
					else if(!f.block && f.key == "is_triggered_only") event.triggered_only = f.value == "yes";
					else if(!f.block && f.key == "fire_only_once") event.once = f.value == "yes";
					else if(!f.block && f.key == "hidden") event.hidden = f.value == "yes";
					else if(f.block && f.key == "trigger") event.trigger = field;
					else if(f.block && f.key == "mean_time_to_happen")
						for(auto part = f.first_child; part; part = document->nodes[part].next_sibling) {
							auto const& p = document->nodes[part];
							if(p.key == "months") event.mtth_months += std::atof(p.value.c_str());
							else if(p.key == "years") event.mtth_months += 12.0 * std::atof(p.value.c_str());
							else if(p.key == "days") event.mtth_months += std::atof(p.value.c_str()) / 30.0;
						}
				}
				// An event with neither mean_time_to_happen nor is_triggered_only (15 in vanilla: polynesian.25's Makahiki,
				// flavor_swi.3 ...) fires soon after its trigger holds: the saves show Hawaii's makahiki_mod (120 days) taken on
				// 1444.11.12 and up to 1444.12.1 (inferred; the engine's polling is not traced). Mercator rolls it with a mean
				// of one month, so it fires at the first monthly roll.
				if(!event.triggered_only && event.mtth_months <= 0 && event.trigger) {
					bool has_mtth = false;
					for(auto field = node.first_child; field; field = document->nodes[field].next_sibling)
						if(document->nodes[field].block && document->nodes[field].key == "mean_time_to_happen") has_mtth = true;
					if(!has_mtth) event.mtth_months = 1.0;
				}
				if(event.once) catalog.once_only_events.insert(event.id);
				catalog.country_event_index.try_emplace(event.id, uint32_t(catalog.country_events.size()));
				catalog.country_events.push_back(std::move(event));
				// custom_tooltip keys anywhere in the event, for the option tooltips.
				for(uint32_t at = top, end = node.next_sibling ? node.next_sibling : uint32_t(document->nodes.size()); at < end; ++at)
					if(!document->nodes[at].block && document->nodes[at].key == "custom_tooltip") catalog.event_texts.try_emplace(document->nodes[at].value);
				// Localisation keys: title, desc (or desc = { trigger desc }), each option's name.
				for(auto field = node.first_child; field; field = document->nodes[field].next_sibling) {
					auto const& f = document->nodes[field];
					if(!f.block && (f.key == "title" || f.key == "desc")) catalog.event_texts.try_emplace(f.value);
					else if(f.block && (f.key == "desc" || f.key == "option" || f.key == "title"))
						for(auto part = f.first_child; part; part = document->nodes[part].next_sibling) {
							auto const& p = document->nodes[part];
							if(!p.block && (p.key == "desc" || p.key == "name" || p.key == "title")) catalog.event_texts.try_emplace(p.value);
						}
				}
			}
			catalog.event_documents.push_back(std::move(document));
		}
		// The troop panel's disband button: its title, description and preview_disband_refusal's reasons.
		for(const char* key : {"DISBAND_UNIT", "DISBAND_UNIT_DRO", "DISBAND_NAVY_DRO", "DISBAND_UNIT_CANT", "IN_ENEMY_TERRITORY", "EStopMissionReason_InCombat", "UNIT_SPLIT_HALF", "NO_REORGANISE_UNIT_IN_COMBAT",
			"NO_REORGANISE_UNIT_RETREATING", "NO_REORGANISE_UNIT_EMBARKED", "UNIT_DETACH_SIEGE", "DETSIEG_EXPL", "FORCE_MARCH_IRO", "DISABLE_FORCE_MARCH", "CONSOLIDATE_BUTTON", "CONSOLIDATE_BUTTON2", "DIPLO_STABILITY", "SCORCH_EARTH_TITLE", "MERGE_UNITS", "MERGE_UNITS_DRO", "PROMOTE_MERCANTILISM", "PROMOTE_MERC_IRO", "ALREADY_MAX_MERC", "SEND_COLONIST", "COLONIZE_PROVINCE", "NOCOLONISTS", "UPGRADE_GOV_RANK", "CANNOT_UPGRADE_RANK_SUBJECT", "CANNOT_UPGRADE_RANK_MAX_RANK", "CANNOT_UPGRADE_RANK_FIXED_RANK_GENERIC", "CANNOT_UPGRADE_RANK_NEED_DEVELOPMENT", "CANNOT_UPGRADE_RANK_NEED_PRESTIGE", "CANNOT_UPGRADE_RANK_HRE", "CANNOT_UPGRADE_RANK_HRE_ELECTOR", "CANNOT_UPGRADE_RANK_JUNIOR_PARTNER", "STRENGTHEN_GOVERNMENT", "STR_GOV_DO_IT", "STR_GOV_NO_POINTS", "STR_HORDE_UNITY", "STR_LEGITIMACY", "STR_REPUBLIC", "STR_DEVOITION", "STR_MERITOCRACY", "STR_GOV_ALREADY_MAX_HORDE_UNIT", "STR_GOV_ALREADY_MAX_LEGITIMACY", "STR_GOV_ALREADY_MAX_REP_TRAD", "STR_GOV_ALREADY_MAX_DEVOTION", "STR_GOV_ALREADY_MAX_MERITOCRACY", "NO_PROMOTE_MERC_NO_POINTS", "MOTHBALL_ALL", "ACTIVATE_ALL", "ALL_MOTHBALLED", "ALL_ACTIVATED", "NO_FORTS", "OPEN_SIEGE_VIEW_UNIT", "DOMESTIC_GO_BANKRUPT", "VOLUNTEER_BANKRUPT", "VOLUNTEER_BANKRUPT_NO_LOANS", "VOLUNTEER_BANKRUPT_IN_BANKRUPT", "DOMESTIC_DEBASE_CURRENCY", "CAN_DEBASE_EARLIEST", "NO_MORE_DEBASING", "DEBASE_CURRENCY", "DEBASE_CURRENCY_MORE", "DEBASE_CURRENCY_EXPLAIN", "DOMESTIC_WAR_TAXES", "WAR_TAXES_TOOLTIP_START", "WAR_TAXES_TOOLTIP_COST", "CONVERT_RULER_IRO", "CONVERT_RULER_DRO", "CONVERT_RULER_NOT_POSSIBLE_IRO", "CONVERT_RULER_NOT_POSSIBLE_DRO", "CONVERT_RULER_NOT_POSSIBLE_2_IRO", "CONVERT_RULER_NOT_POSSIBLE_2_DRO", "CONVERT_RULER_NOT_POSSIBLE_3_IRO", "CONVERT_RULER_NOT_POSSIBLE_3_DRO", "CONVHEIR_IRO", "CONVERT_HEIR_DRO", "CONVHEIR_NO_HEIR", "CONVHEIR_ELECTIVE", "CONVHEIR_ALREADY", "CONVHEIR_FEMALE", "CONVHEIR_FEMALE_DESC", "CONVHEIR_AGE", "CONVHEIR_AGE_DESC", "NO_MIL_COST_MAINT", "CONVERT_RULER_TO_GENERAL_EFFECT", "CONVERT_HEIR_TO_GENERAL_EFFECT", "GENERAL", "HINT_LEADERFIRE_TITLE", "HINT_LEADERFIRE_TEXT", "HINT_LEADERSHOCK_TITLE", "HINT_LEADERSHOCK_TEXT", "HINT_LEADERMANEUVER_TITLE", "HINT_LEADERMANEUVER_TEXT", "HINT_LEADERSIEGE_TITLE", "HINT_LEADERSIEGE_TEXT", "UNIT_DETACH_DAMAGED", "CANT_DETACH_IN_COMBAT", "REORGANIZE_UNITS", "REORGANISE_UNITS", "REORGANISE_UNITS_DRO", "REORGANIZE_WRONG_NUMBER_OF_UNITS", "NO_REORGANISE_SINGLE_UNIT", "NO_MERGE_UNITS_OF_DIFFERENT_COUNTRIES", "NO_REORGANISE_UNITS_DIFFERENT_LOCATION", "NO_REORGANISE_UNIT_IN_COMBAT", "NO_REORGANISE_UNIT_RETREATING", "UNIT_ATTACH", "UNIT_ATTACH_DESC", "UW_ATTACH_TO", "NO_TARGETS_TO_ATTACH_TO", "ALLOWATTACH", "TOOLTIP_TOGGLE_ALLOW_ATTACH_ARMY", "TOOLTIP_TOGGLE_ALLOW_ATTACH_NAVY", "SET_PRIMARY_CULTURE_COST", "SET_PRIMARY_CULTURE_WRONG_TYPE", "SET_PRIMARY_CULTURE_TOO_WEAK", "SET_PRIMARY_CULTURE_NO_POINTS", "PROMOTE_CULTURE", "DEMOTE_CULTURE", "ADD_ACCEPTED_CULTURE_COST", "REM_ACCEPTED_CULTURE_COST", "REM_ACC_CUL_UNREST_HIT", "REM_ACC_CULT_UNREST_DECAY_TIME", "ADD_ACC_CULTURE_TOO_WEAK", "ADD_ACC_CULTURE_TOO_MANY", "ADD_ACCEPTED_CULTURE_NO_POINTS", "REM_ACCEPTED_CULTURE_NO_POINTS", "GENERAL", "ADMIRAL", "CONQUISTADOR", "EXPLORER", "RECRUIT_ADMIRAL_IRO", "RECRUIT_ADMIRAL_DRO", "RECRUIT_CONQUISTADOR_IRO", "RECRUIT_CONQUISTADOR_DRO", "RECRUIT_EXPLORER_IRO", "RECRUIT_EXPLORER_DRO", "UNIT_SCORCH_PROVINCE_IRO", "NO_SCORCH_COLONY", "NO_SCORCH_HI_DEVASTATION", "NO_SCORCH_ALREADY", "NO_SCORCH_OTHER", "NO_SCORCH_AT_WAR", "NO_SCORCH_RETREATING", "NOSE_NO_POINTS", "scorched_earth", "MODIFIER_LOCAL_MONTHLY_DEVASTATION", "MODIFIER_LOCAL_HOSTILE_MOVEMENT_SPEED", "MODIFIER_LOCAL_FRIENDLY_MOVEMENT_SPEED", "CANNOT_CONSOLIDATE_FULL_STRENGTH", "EStopMissionReason_InCombat", "FORCED_MARCH_STATIONARY", "NOT_TECH_FOR_FORCE_MARCH", "NOT_AN_ARMY_FM", "ALREADY_ON_FM", "IS_MOVING_FM", "NOFM_NO_POINTS", "DETSIEG_NOSIEGE",
			"DETSIEG_NOTENOUGH", "EStopMissionReason_Retreating", "RECRUIT_GENERAL_IRO", "RECRUIT_GENERAL_DRO", "LEADER", "LEADER_ASSIGNED_TO_UNIT", "SELECT_LEADER", "SELECT_LEADER_IN_COMBAT", "NO_SELECT_LEADER_SHIP", "SELECT_LEADER_IN_HOSTILE_TERRITORY", "NO_LEADER", "BACK", "DISMISS", "CV_MILITARY_DISMISS_LEADER_NOTCOMM", "CV_MILITARY_DETACH", "CV_MILITARY_DETACH_LEADER_NOATTACHED"})
			catalog.event_texts.try_emplace(key);
		catalog.event_texts.try_emplace("HEADER_DECISIONS"); // the decisions page title ("Decisions and Policies")
		// The province window's great project entries (eu4_preview_great_projects.hpp, FUN_141399a20 / FUN_14139ac40 / FUN_14139a460).
		for(const char* key : {"LEDGER_GREAT_PROJECTS", "MONUMENT_TYPE_NAME", "CANAL_TYPE_NAME", "TIER_0_DESCRIPTION", "TIER_1_DESCRIPTION",
				"TIER_2_DESCRIPTION", "TIER_3_DESCRIPTION", "WORSE_TIER_DESCRIPTION", "MATCHING_TIER_DESCRIPTION", "BETTER_TIER_DESCRIPTION",
				"DOESNT_EXIST_TIER_DESCRIPTION", "UPGRADE_GREAT_PROJECT_COST", "CANNOT_UPGRADE_GREAT_PROJECT_ALREADY_AT_MAX", "SPEND_MONEY_TO_BOOST_PROGRESS",
				"SPEND_MANPOWER_TO_BOOST_PROGRESS", "SHIFT_SPEND_MONEY_TO_BOOST_PROGRESS", "SHIFT_SPEND_MANPOWER_TO_BOOST_PROGRESS",
				"CANNOT_SPEND_MONEY_TO_BOOST_PROGRESS_NOT_ENOUGH_CASH", "CANNOT_SPEND_MANPOWER_TO_BOOST_PROGRESS_NOT_ENOUGH_MANPOWER",
				"CANNOT_BOOST_PROGRESS_NO_CONSTRUCTION", "CANNOT_BOOST_PROGRESS_FINISHED", "MOVE_GREAT_PROJECT", "GREAT_PROJECT_UPGRADE_CONSTRUCTION_DESC",
				"CANCEL_GREAT_PROJECT_UPGRADE", "CANCEL_GREAT_PROJECT_UPGRADE_PROGRESS", "WARTITLE", "PEACETITLE", "WAR_PROGRESS_ICON_D",
				"STARTED", "WAR_GOAL", "nowargoal", "CLOSE", "NAME", "NO_BATTLES_YET", "WAR_ENTHUSIASM_HIGH", "WAR_ENTHUSIASM_MEDIUM",
				"WAR_ENTHUSIASM_LOW", "CASUS_BELLIS", "nocasusbelli", "nocasusbelli_desc", "CALL_ALLIES", "ENEMY_ALLIES", "CANCEL_OFFER"})
			catalog.event_texts.try_emplace(key);
		// The war overview's war goal (its type's name, common/wargoal_types) and the declare war dialog's casus bellis (each
		// common/cb_types type's name and its _desc).
		for(const auto folder : {"common/wargoal_types", "common/cb_types"})
			for(auto const& entry : files.list(folder, ".txt")) {
				const auto path = files.resolve(entry);
				const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
					if(document.nodes[top].block) {
						catalog.event_texts.try_emplace(document.nodes[top].key);
						catalog.event_texts.try_emplace(document.nodes[top].key + "_desc");
					}
			}
		// The parliament window (eu4_preview_parliament.hpp; parliament.gui filled by FUN_1412c1520 / FUN_1412bfa40) and its
		// name (FUN_140961e20): <TAG>_parliament_name, else <culture group>_parliament_name, else default_parliament_name.
		for(const char* key : {"PARL_TITLE_TEXT", "PARL_NUM_SEATS", "START_DEBATE", "PW_RESET", "PAPACY_CLOSE", "PARLIAMENT_CHANCE_TO_WIN",
				"PARLIAMENT_CHANCE_DEBATE_ENDS", "PARL_ISSUE_TITLE", "SELECT", "BACK", "PARLIAMENT_CURRENT_ISSUE_TITLE", "PARLIAMENT_ENACTED_ISSUE_TITLE",
				"PARLIAMENT_BACKING_PROG", "PARLIAMENT_DEBATE_UNTIL", "START_DEBATE_TOOLTIP", "START_DEBATE_TOOLTIP_DELAYED", "RESET_DEBATE",
				"PARLIAMENT_SEATS_TOOLTIP", "default_parliament_name", "N_REFORM_UPGRADES_AVAILABLE", "NEXT_UPGRADE_AVAILABLE", "NO_MORE_UPGRADES",
				"ALREADY_REACHED_TOOLTIP", "REFORM_ENACT_FOR_FREE", "REFORM_LEVEL_TITLE", "REFORM_LEVEL_LOCKED", "REFORM_LEVEL_NEEDS_PREVIOUS_DESC",
				"REFORM_UPGRADES_AVAILABLE", "REFORM_UPGRADES_AVAILABLE_DESC", "NEXT_DEBATE_ALLOWED", "RESET_DEBATE_DELAYED", "NO_ACTIVE_DEBATE",
				"RESET_PARLIAMENT_DEBATE_COOLDOWN", "SEAT_BRIBE2"})
			catalog.event_texts.try_emplace(key);
		for(auto const& c : catalog.countries) {
			if(!c.tag.empty()) catalog.event_texts.try_emplace(c.tag + "_parliament_name");
		}
		for(auto const& entry : files.list("common/cultures", ".txt")) { // culture groups, for <group>_parliament_name
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
				if(document.nodes[top].block) catalog.event_texts.try_emplace(document.nodes[top].key + "_parliament_name");
		}
		catalog.event_texts.try_emplace("ARMY_LEADER_LABEL"); // the military view's "Army: $CURR$/$FREE$$MISSION$"
		catalog.event_texts.try_emplace("NAVY_LEADER_LABEL");
		catalog.event_texts.try_emplace("UNIT_TECH"); // the military view's "<group> Unit Tech"
		catalog.event_texts.try_emplace("HEADER_STABILITY_EXPANSION"); // the stability page title ("Stability and Expansion")
		for(auto const& entry : files.list("common/estates", ".txt")) { // estate names for tooltips
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
				if(document.nodes[top].block) catalog.event_texts.try_emplace(document.nodes[top].key);
		}
		// Province triggered modifiers (common/province_triggered_modifiers): potential and trigger.
		for(auto const& entry : files.list("common/province_triggered_modifiers", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::triggered_modifier_def def{document_index};
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					if(document.nodes[f].block && document.nodes[f].key == "potential") def.potential = f;
					if(document.nodes[f].block && document.nodes[f].key == "trigger") def.trigger = f;
					if(document.nodes[f].block && document.nodes[f].key == "on_activation") def.on_activation = f;
					if(document.nodes[f].block && document.nodes[f].key == "on_deactivation") def.on_deactivation = f;
					auto const& n = document.nodes[f];
					if(!n.block && !n.value.empty() && (std::isdigit(static_cast<unsigned char>(n.value[0])) || n.value[0] == '-' || n.value[0] == '.'))
						def.modifiers.emplace_back(n.key, std::atof(n.value.c_str()));
				}
				catalog.province_triggered_modifiers.insert_or_assign(document.nodes[top].key, def);
			}
		}
		// Music: the files (music/*.asset) and the songs' chances (music/*.txt), through the mod overlay. A song whose name
		// has no file is left out. DLC music packs (inside the dlc folders' archives) are not read.
		{
			std::unordered_map<std::string, std::filesystem::path> music_files;
			const auto unquoted = [](std::string text) { std::erase(text, '"'); return text; };
			for(auto const& entry : files.list("music", ".asset")) {
				const auto path = files.resolve(entry);
				const auto asset = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
				for(auto top = asset.nodes.empty() ? 0 : asset.nodes[0].first_child; top; top = asset.nodes[top].next_sibling) {
					if(!asset.nodes[top].block || asset.nodes[top].key != "music") continue;
					std::string name, file;
					for(auto f = asset.nodes[top].first_child; f; f = asset.nodes[f].next_sibling) {
						if(asset.nodes[f].key == "name") name = unquoted(asset.nodes[f].value);
						else if(asset.nodes[f].key == "file") file = unquoted(asset.nodes[f].value);
					}
					const auto relative = std::filesystem::path(std::u8string(file.begin(), file.end())).lexically_normal();
					if(name.empty() || file.empty() || relative.has_root_path() ||
							std::find(relative.begin(), relative.end(), std::filesystem::path(L"..")) != relative.end()) continue;
					music_files.insert_or_assign(name, files.resolve(std::filesystem::path(L"music") / relative));
				}
			}
			for(auto const& entry : files.list("music", ".txt")) {
				const auto path = files.resolve(entry);
				auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
				auto const& doc = *shared;
				const auto document_index = uint32_t(catalog.event_documents.size());
				catalog.event_documents.push_back(shared);
				for(auto top = doc.nodes.empty() ? 0 : doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
					if(!doc.nodes[top].block || doc.nodes[top].key != "song") continue;
					preview_catalog::song s;
					for(auto f = doc.nodes[top].first_child; f; f = doc.nodes[f].next_sibling) {
						if(!doc.nodes[f].block && doc.nodes[f].key == "name") s.name = unquoted(doc.nodes[f].value);
						else if(doc.nodes[f].block && doc.nodes[f].key == "chance") { s.document = document_index; s.chance = f; }
					}
					const auto found = music_files.find(s.name);
					if(found == music_files.end()) continue;
					s.file = found->second;
					std::erase_if(catalog.songs, [&](auto const& other) { return other.name == s.name; }); // a later file redefines it
					catalog.songs.push_back(std::move(s));
				}
			}
		}
		// Great projects (common/great_projects): each stands from the start in its `start` province at `starting_tier` when
		// its `date` is on or before the start date (the files' own comment: "anything built during game time will be there
		// if you start a game after that date"). A key defined again in a later file replaces the earlier one (a choice: EU4's
		// handling of duplicate keys here is not traced).
		for(auto const& entry : files.list("common/great_projects", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				{
					// The definition (preview_read_great_project; its modifiers apply in preview_great_project_modifiers).
					preview_catalog::great_project_def def;
					def.document = document_index;
					preview_read_great_project(document, top, def);
					catalog.event_texts.try_emplace(document.nodes[top].key); // its name, for the province window
					catalog.great_project_defs.insert_or_assign(document.nodes[top].key, std::move(def));
				}
				unsigned start = 0;
				uint32_t date = 0;
				int tier = 0;
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					auto const& n = document.nodes[f];
					if(n.block) continue;
					if(n.key == "start") start = unsigned(std::atoi(n.value.c_str()));
					else if(n.key == "date") date = preview_history_date(n.value);
					else if(n.key == "starting_tier") tier = std::atoi(n.value.c_str());
				}
				for(auto& profile : catalog.province_profiles)
					std::erase_if(profile.great_projects, [&](auto const& g) { return g.first == document.nodes[top].key; }); // a later file redefines it
				if(!start || start >= old_to_new.size() || !old_to_new[start] || !date || date > uint32_t(sdk.date)) continue;
				const auto p = old_to_new[start];
				if(p < catalog.province_profiles.size()) catalog.province_profiles[p].great_projects.emplace_back(document.nodes[top].key, tier);
			}
		}
		// Government mechanics' powers (common/government_mechanics).
		for(auto const& entry : files.list("common/government_mechanics", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				uint32_t available = 0, powers = 0;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					if(!document.nodes[part].block) continue;
					if(document.nodes[part].key == "available") available = part;
					else if(document.nodes[part].key == "powers") powers = part;
				}
				for(auto pw = powers ? document.nodes[powers].first_child : 0; pw; pw = document.nodes[pw].next_sibling) {
					if(!document.nodes[pw].block) continue;
					preview_catalog::gov_power_def def;
					def.mechanic = document.nodes[top].key;
					def.power = document.nodes[pw].key;
					def.document = document_index;
					def.available = available;
					for(auto f = document.nodes[pw].first_child; f; f = document.nodes[f].next_sibling) {
						auto const& n = document.nodes[f];
						const double v = std::atof(n.value.c_str());
						if(!n.block) {
							if(n.key == "min") def.min = v;
							else if(n.key == "max") def.max = v;
							else if(n.key == "default") def.start = v;
							else if(n.key == "base_monthly_growth") def.growth = v;
							else if(n.key == "reset_on_new_ruler") def.reset_on_new_ruler = n.value == "yes";
							continue;
						}
						if(n.key != "scaled_modifier" && n.key != "reverse_scaled_modifier") continue;
						preview_catalog::gov_power_def::scaled sc;
						sc.reverse = n.key == "reverse_scaled_modifier";
						for(auto g = n.first_child; g; g = document.nodes[g].next_sibling) {
							auto const& m = document.nodes[g];
							if(m.block && m.key == "modifier") {
								for(auto h = m.first_child; h; h = document.nodes[h].next_sibling)
									if(!document.nodes[h].block) sc.modifiers.emplace_back(document.nodes[h].key, std::atof(document.nodes[h].value.c_str()));
							}
							else if(m.key == "start_value") sc.from = std::atof(m.value.c_str());
							else if(m.key == "end_value") sc.to = std::atof(m.value.c_str());
							else if(m.key == "extend_beyond_value") sc.extend = m.value != "no";
						}
						def.scaled_modifiers.push_back(std::move(sc));
					}
					catalog.gov_power_index[def.mechanic + "|" + def.power] = catalog.gov_power_defs.size();
					catalog.gov_power_defs.push_back(std::move(def));
				}
			}
		}
		// Estates' country modifiers (common/estates: country_modifier_happy / _neutral / _angry) and loyalty_modifier blocks.
		const auto loyalty_term = [&](uint32_t doc, mercator::eu4::script::Document const& d, uint32_t block, std::string modifier) {
			preview_catalog::estate_loyalty_term term{doc, 0, std::move(modifier), 0};
			for(auto f = d.nodes[block].first_child; f; f = d.nodes[f].next_sibling) {
				if(d.nodes[f].key == "trigger" && d.nodes[f].block) term.trigger = f;
				else if(d.nodes[f].key == "loyalty" && !d.nodes[f].block) term.loyalty = std::atof(d.nodes[f].value.c_str());
			}
			return term;
		};
		for(auto const& entry : files.list("common/estates", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				auto& slots = catalog.estate_country_modifiers[document.nodes[top].key];
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					auto const& n = document.nodes[part];
					if(n.key == "loyalty_modifier" && n.block)
						catalog.estate_loyalty_terms[document.nodes[top].key].push_back(loyalty_term(document_index, document, part, {}));
					const int slot = n.key == "country_modifier_happy" ? 0 : n.key == "country_modifier_neutral" ? 1 : n.key == "country_modifier_angry" ? 2 : -1;
					if(slot < 0 || !n.block) continue;
					for(auto f = n.first_child; f; f = document.nodes[f].next_sibling)
						if(!document.nodes[f].block) slots[size_t(slot)].emplace_back(document.nodes[f].key, std::atof(document.nodes[f].value.c_str()));
				}
			}
		}
		// common/factions: the monarch power each faction gains from and its modifier (applied while it is in power).
		for(auto const& entry : files.list("common/factions", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::faction_def def;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					auto const& n = document.nodes[part];
					if(n.key == "monarch_power" && !n.block) def.power = n.value == "ADM" ? 0 : n.value == "DIP" ? 1 : 2;
					else if(n.key == "modifier" && n.block)
						for(auto f = n.first_child; f; f = document.nodes[f].next_sibling)
							if(!document.nodes[f].block) def.modifiers.emplace_back(document.nodes[f].key, std::atof(document.nodes[f].value.c_str()));
				}
				catalog.faction_defs[document.nodes[top].key] = std::move(def);
			}
		}
		// common/ai_personalities: each personality's chance block (evaluated when the personalities are drawn).
		for(auto const& entry : files.list("common/ai_personalities", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::ai_personality_def def{document.nodes[top].key, document_index, 0};
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].key == "chance" && document.nodes[part].block) def.chance = part;
					else if(document.nodes[part].key == "icon" && !document.nodes[part].block) def.icon = std::atoi(document.nodes[part].value.c_str());
				catalog.ai_personality_defs.push_back(std::move(def));
			}
		}
		// common/estates_preload: modifier_definition type = loyalty (the estate's loyalty equilibrium modifiers).
		for(auto const& entry : files.list("common/estates_preload", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					if(document.nodes[part].key != "modifier_definition" || !document.nodes[part].block) continue;
					std::string type, key;
					for(auto f = document.nodes[part].first_child; f; f = document.nodes[f].next_sibling)
						if(document.nodes[f].key == "type") type = document.nodes[f].value;
						else if(document.nodes[f].key == "key") key = document.nodes[f].value;
					if(type == "loyalty" && !key.empty())
						catalog.estate_loyalty_terms[document.nodes[top].key].push_back(loyalty_term(document_index, document, part, key));
				}
			}
		}
		// Trade goods' start chances (common/tradegoods `chance`), for provinces with unknown goods.
		for(auto const& entry : files.list("common/tradegoods", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				uint32_t chance = 0;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].block && document.nodes[part].key == "chance") chance = part;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].block && document.nodes[part].key == "modifier") {
						auto& bonus = catalog.goods_trading_bonus[std::string(document.nodes[top].key)];
						for(auto const& [k, v] : preview_modifiers_of(document, part)) bonus.emplace_back(k, v);
					}
				preview_catalog::goods_chance g{document.nodes[top].key, document_index, chance};
				if(const auto price = province_rules.base_prices.find(g.key); price != province_rules.base_prices.end()) g.price = price->second;
				if(const auto goods = province_rules.goods_province.find(g.key); goods != province_rules.goods_province.end()) {
					g.land_forcelimit = goods->second.value("land_forcelimit");
					g.naval_forcelimit = goods->second.value("naval_forcelimit");
				}
				catalog.goods_defs.insert_or_assign(g.key, g); // every good, for change_trade_goods
				catalog.goods_labels.insert_or_assign(g.key, term(g.key));
				if(!chance) continue;
				catalog.goods_chances.push_back(std::move(g));
			}
		}
		// Ruler personalities (common/ruler_personalities).
		for(auto const& entry : files.list("common/ruler_personalities", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::personality_def def{document.nodes[top].key, document_index};
				catalog.event_texts.try_emplace(document.nodes[top].key); // its name, for the court view's tooltips
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					if(!document.nodes[f].block) {
						// Top-level numbers are the ruler's country modifiers, except the AI's weights (acceptances, war and budget
						// multipliers, desires, gift_chance, nation_designer_cost, other_ai_*) and immortal.
						auto const& k = document.nodes[f].key;
						auto const& v = document.nodes[f].value;
						if(k == "wants_debase" && v == "yes") def.wants_debase = true;
						if(k == "wants_avoid_debase" && v == "yes") def.wants_avoid_debase = true;
						if(k == "royal_marriage_acceptance") def.royal_marriage_acceptance = std::atoi(v.c_str());
						if(k == "building_budget_multiplier") def.building_budget = std::atof(v.c_str());
						const bool number = !v.empty() && (std::isdigit(static_cast<unsigned char>(v[0])) || v[0] == '-' || v[0] == '.');
						if(number && !k.ends_with("_acceptance") && !k.ends_with("_multiplier") && !k.ends_with("_desire") && k != "gift_chance" &&
								k != "nation_designer_cost" && !k.starts_with("other_ai_"))
							def.modifiers.emplace_back(k, std::atof(v.c_str()));
						continue;
					}
					if(document.nodes[f].key == "chance") def.chance = f;
					if(document.nodes[f].key == "allow") def.allow = f; // checked for every role (FUN_140a4f9f0's +0x188)
					auto const& role = document.nodes[f].key;
					if(role == "ruler_allow" || role == "heir_allow" || role == "consort_allow")
						for(auto g = document.nodes[f].first_child; g; g = document.nodes[g].next_sibling) {
							if(!document.nodes[g].block) continue;
							const bool allow = document.nodes[g].key == "allow", chance = document.nodes[g].key == "chance";
							if(role == "ruler_allow") { if(allow) def.ruler_allow = g; if(chance) def.ruler_chance = g; }
							if(role == "heir_allow") { if(allow) def.heir_allow = g; if(chance) def.heir_chance = g; }
							if(role == "consort_allow") { if(allow) def.consort_allow = g; if(chance) def.consort_chance = g; }
						}
				}
				catalog.personality_defs.push_back(std::move(def));
			}
		}
		// Ages (common/ages), in file order, with can_start and whether they enable absolutism.
		for(auto const& entry : files.list("common/ages", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::age_def age{document.nodes[top].key, term(document.nodes[top].key), document_index};
				for(auto f = document.nodes[top].first_child; f; f = document.nodes[f].next_sibling) {
					if(document.nodes[f].block && document.nodes[f].key == "can_start") age.can_start = f;
					if(document.nodes[f].block && document.nodes[f].key == "absolutism") {
						age.absolutism = true;
						for(auto a = document.nodes[f].first_child; a; a = document.nodes[a].next_sibling)
							if(!document.nodes[a].block)
								age.absolutism_actions.emplace_back(document.nodes[a].key, std::llround(std::strtod(document.nodes[a].value.c_str(), nullptr) * 1000.0));
					}
				}
				catalog.age_defs.push_back(std::move(age));
			}
		}
		// War goal types (common/wargoal_types): the attacker's factors, allowed_provinces and whether it may demand
		// provinces.
		for(auto const& entry : files.list("common/wargoal_types", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::wargoal_type goal;
				goal.document = document_index;
				for(auto side = document.nodes[top].first_child; side; side = document.nodes[side].next_sibling) {
					if(!document.nodes[side].block && document.nodes[side].key == "type") goal.type = document.nodes[side].value;
					if(!document.nodes[side].block || document.nodes[side].key != "attacker") continue;
					for(auto f = document.nodes[side].first_child; f; f = document.nodes[f].next_sibling) {
						auto const& n = document.nodes[f];
						if(!n.block && n.key == "badboy_factor") goal.badboy_factor = std::atof(n.value.c_str());
						else if(!n.block && n.key == "prestige_factor") goal.prestige_factor = std::atof(n.value.c_str());
						else if(!n.block && n.key == "peace_cost_factor") goal.peace_cost_factor = std::atof(n.value.c_str());
						else if(n.block && n.key == "allowed_provinces") goal.allowed_provinces = f;
						else if(n.block && n.key == "peace_options")
							for(auto o = n.first_child; o; o = document.nodes[o].next_sibling) {
								auto const& opt = document.nodes[o].key.empty() ? document.nodes[o].value : document.nodes[o].key;
								if(opt == "po_demand_provinces") goal.demand_provinces = true;
								else if(opt == "po_become_vassal") goal.become_vassal = true;
								else if(opt == "po_gold") goal.gold = true;
							}
					}
				}
				catalog.wargoal_types.insert_or_assign(document.nodes[top].key, goal);
			}
		}
		// Casus belli types (common/cb_types).
		for(auto const& entry : files.list("common/cb_types", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::cb_type type;
				type.document = document_index;
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					if(f.block) {
						if(f.key == "prerequisites_self") type.prerequisites_self = field;
						else if(f.key == "prerequisites") type.prerequisites = field;
						continue;
					}
					if(f.key == "months") type.months = std::atoi(f.value.c_str());
					else if(f.key == "is_triggered_only") type.triggered_only = f.value == "yes";
					else if(f.key == "valid_for_subject") type.valid_for_subject = f.value != "no";
					else if(f.key == "coalition") type.coalition = f.value == "yes";
					else if(f.key == "war_goal") type.war_goal = f.value;
					else if(f.key == "ai_peace_desire") type.ai_peace_desire = std::atoi(f.value.c_str());
				}
				if(!catalog.cb_types.contains(document.nodes[top].key)) catalog.cb_order.push_back(document.nodes[top].key);
				catalog.cb_types.insert_or_assign(document.nodes[top].key, type);
			}
		}
		// Power projection types (common/powerprojection).
		for(auto const& entry : files.list("common/powerprojection", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::power_projection_def def;
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					const double v = std::atof(f.value.c_str());
					if(f.key == "power") def.power = v;
					else if(f.key == "min") def.min = v;
					else if(f.key == "max") def.max = v;
					else if(f.key == "yearly_decay") def.decay = v;
				}
				catalog.power_projection_defs.insert_or_assign(document.nodes[top].key, def);
			}
		}
		// Core order (catalog.core_order): history/provinces read again for when each core was added; the final cores are the
		// scenario's (profile.core_countries), this only orders them.
		{
			std::unordered_map<unsigned, uint16_t> compact_of;
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
			struct core_event { uint32_t date; unsigned original; std::string tag; bool add; };
			std::vector<core_event> events;
			for(auto const& entry : files.list("history/provinces", ".txt")) {
				const auto name = std::filesystem::path(entry).filename().string();
				unsigned original = 0;
				if(std::from_chars(name.data(), name.data() + name.size(), original).ec != std::errc{} || !compact_of.contains(original)) continue;
				const auto path = files.resolve(entry);
				const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
				const auto take = [&](uint32_t date, uint32_t parent) {
					for(auto part = document.nodes[parent].first_child; part; part = document.nodes[part].next_sibling)
						if(!document.nodes[part].block && (document.nodes[part].key == "add_core" || document.nodes[part].key == "remove_core"))
							events.push_back({date, original, document.nodes[part].value, document.nodes[part].key == "add_core"});
				};
				if(document.nodes.empty()) continue;
				take(0, 0);
				for(auto node = document.nodes[0].first_child; node; node = document.nodes[node].next_sibling)
					if(document.nodes[node].block)
						if(const auto when = mercator::eu4::script::date_key(document.nodes[node].key); when && when <= uint32_t(sdk.date)) take(when, node);
			}
			std::ranges::stable_sort(events, [](auto const& a, auto const& b) { return std::tie(a.date, a.original) < std::tie(b.date, b.original); });
			catalog.core_order.assign(catalog.countries.size(), {});
			for(auto const& event : events) {
				const auto country = tags.find(event.tag);
				if(country == tags.end() || country->second >= catalog.core_order.size()) continue;
				auto& order = catalog.core_order[country->second];
				const uint16_t province = compact_of.at(event.original);
				std::erase(order, province);
				if(event.add) order.push_back(province);
			}
			for(size_t country = 0; country < catalog.core_order.size(); ++country)
				std::erase_if(catalog.core_order[country], [&](uint16_t p) {
					return std::ranges::find(catalog.province_profiles[p].core_countries, unsigned(country)) == catalog.province_profiles[p].core_countries.end();
				});
		}
		// Trade company regions (common/trade_companies): each listed province's region.
		{
			std::unordered_map<unsigned, uint16_t> compact_of;
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p) compact_of.emplace(catalog.province_profiles[p].original_id, uint16_t(p));
			catalog.trade_company_region.assign(catalog.province_profiles.size(), {});
			// Colonial regions (common/colonial_regions): a province in one cannot join a trade company (FUN_1409f8620).
			catalog.in_colonial_region.assign(catalog.province_profiles.size(), false);
			catalog.colonial_region_key.assign(catalog.province_profiles.size(), {});
			for(auto const& entry : files.list("common/colonial_regions", ".txt")) {
				auto shared = std::make_shared<mercator::eu4::script::Document>(
					mercator::eu4::script::parse(read_pdx_asset(files.resolve(entry)), mercator::eu4::display_path(files.resolve(entry))));
				auto const& document = *shared;
				const auto document_index = uint32_t(catalog.event_documents.size());
				bool named = false;
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
					if(document.nodes[top].block) {
						catalog.event_texts.try_emplace(document.nodes[top].key); // the region's name ($REGION$)
						catalog.colonial_region_names.erase(document.nodes[top].key); // a later file's region replaces it
					}
					for(auto part = document.nodes[top].block ? document.nodes[top].first_child : 0; part; part = document.nodes[part].next_sibling)
						if(document.nodes[part].block && document.nodes[part].key == "names") {
							preview_catalog::colonial_name entry_name;
							entry_name.document = document_index;
							for(auto field = document.nodes[part].first_child; field; field = document.nodes[field].next_sibling) {
								if(document.nodes[field].block && document.nodes[field].key == "trigger") entry_name.trigger = field;
								else if(!document.nodes[field].block && document.nodes[field].key == "name") entry_name.key = document.nodes[field].value;
							}
							std::erase(entry_name.key, '"');
							if(entry_name.key.empty()) continue;
							catalog.event_texts.try_emplace(entry_name.key);
							catalog.colonial_region_names[document.nodes[top].key].push_back(std::move(entry_name));
							named = true;
						}
				}
				if(named) catalog.event_documents.push_back(shared);
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling)
					for(auto part = document.nodes[top].block ? document.nodes[top].first_child : 0; part; part = document.nodes[part].next_sibling)
						if(document.nodes[part].block && document.nodes[part].key == "provinces")
							for(auto id = document.nodes[part].first_child; id; id = document.nodes[id].next_sibling) {
								auto const& text = document.nodes[id].key.empty() ? document.nodes[id].value : document.nodes[id].key;
								if(const auto found = compact_of.find(unsigned(std::atoi(text.c_str()))); found != compact_of.end()) { catalog.in_colonial_region[found->second] = true; catalog.colonial_region_key[found->second] = document.nodes[top].key; }
							}
			}
			for(auto const& entry : files.list("common/trade_companies", ".txt")) {
				const auto document = mercator::eu4::script::parse(read_pdx_asset(files.resolve(entry)), mercator::eu4::display_path(files.resolve(entry)));
				for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
					if(!document.nodes[top].block) continue;
					for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
						if(!document.nodes[part].block || document.nodes[part].key != "provinces") continue;
						for(auto id = document.nodes[part].first_child; id; id = document.nodes[id].next_sibling) {
							auto const& text = document.nodes[id].key.empty() ? document.nodes[id].value : document.nodes[id].key;
							if(const auto found = compact_of.find(unsigned(std::atoi(text.c_str()))); found != compact_of.end())
								catalog.trade_company_region[found->second] = document.nodes[top].key;
						}
					}
				}
			}
		}
		// Personal deities (common/personal_deities): their country modifiers.
		for(auto const& entry : files.list("common/personal_deities", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				catalog.deity_defs.push_back({document.nodes[top].key, document_index, top});
				auto& modifiers = catalog.deity_modifiers[document.nodes[top].key];
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					if(f.block || f.key == "sprite" || f.value.empty()) continue;
					char* end = nullptr;
					const double value = std::strtod(f.value.c_str(), &end);
					if(end && *end == 0) modifiers.emplace_back(f.key, value);
				}
			}
		}
		// Opinion modifiers (common/opinion_modifiers).
		for(auto const& entry : files.list("common/opinion_modifiers", ".txt")) {
			const auto path = files.resolve(entry);
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::opinion_modifier definition;
				for(auto field = document.nodes[top].first_child; field; field = document.nodes[field].next_sibling) {
					auto const& f = document.nodes[field];
					if(f.block) continue;
					const auto number = std::atof(f.value.c_str());
					if(f.key == "opinion") definition.opinion = int(number);
					else if(f.key == "months") definition.months = int(number);
					else if(f.key == "years") definition.months = int(number) * 12;
					else if(f.key == "yearly_decay") definition.decay = number;
					else if(f.key == "min") definition.min = int(number);
					else if(f.key == "max") definition.max = int(number);
					else if(f.key == "max_vassal") definition.max_vassal = int(number);
					else if(f.key == "max_in_other_direction") definition.max_in_other_direction = int(number);
				}
				catalog.opinion_modifiers.insert_or_assign(document.nodes[top].key, definition);
				catalog.event_texts.try_emplace(document.nodes[top].key); // the localised name
			}
		}
		// Localisation keys the authored interface names as its text or buttonText (EU4 localises them when the gui loads):
		// the state window's (interface/provinceview.gui: CULTURE, VIEW_STATE_EDICTS) and the texts its update sets
		// (FUN_141350e10: NO_CURRRENT_EDICT, as spelled in eu4.exe; FUN_141351fd0: NO_EDICT_PLAIN).
		for(auto key : {"CULTURE", "VIEW_STATE_EDICTS", "NO_CURRRENT_EDICT", "NO_EDICT_PLAIN"}) catalog.event_texts.try_emplace(key);
		// The court view's (FUN_140ed2be0, FUN_140ecd760, FUN_140a524e0; countrycourtview.gui SELECT_ADVISOR, DOMESTIC_BACK).
		for(auto key : {"HEIR_AGE", "HEIR_CLAIM", "HEIR_INFO", "HEIR", "CLAIM_WEAK", "CLAIM_AVERAGE", "CLAIM_STRONG", "NO_HEIR", "NO_QUEEN", "NO_ADVISOR",
				"COUVIEW_MCOST", "CV_COURT_POWER", "SELECT_ADVISOR", "DOMESTIC_BACK"})
			catalog.event_texts.try_emplace(key);
		// The government view's promoted-culture count (FUN_140f35910: accepted_culture_slots).
		catalog.event_texts.try_emplace("ACCEPTED_CULTURES_COUNT");
		catalog.event_texts.try_emplace("CROWN_LAND_NO_EFFECT");
		// The outliner's row texts (FUN_1406ffcf0, FUN_1412bea50, FUN_1407170d0).
		for(auto key : {"ENVOY_FREE", "INCOME_IN_TRADE2", "TRANSFER_IN_TRADE2", "OUTLINER_NUM_DAYS", "ESTATE_OL_ENTRY"}) catalog.event_texts.try_emplace(key);
		// The treasury tooltip (FUN_140333750) and the ledger slot names (FUN_140af28a0 income, FUN_140af29f0 expenses).
		for(auto key : {"NAT_FOCUS_DESC", "NAT_FOCUS_NOT_SET_DESC", "NAT_FOCUS_NOT_DESC", "NAT_FOCUS_CHANGE_DESC", "NAT_FOCUS_UNSET_DESC",
				"NAT_FOCUS_COOLDOWN", "CV_IDEAS_UNLOCK_ADM_LEVEL", "CV_IDEAS_GROUP_UNLOCK", "BUTTON_TRUST", "BUTTON_FAVORS", "MANAGE_MANUAL", "WANTS_NEUTRAL", "WANTS_ALLY", "WANTS_ENEMY", "IS_THREAT", "VITAL_PROVINCES", "VITAL_PROVINCES_DESC", "ADM", "DIP", "MIL", "January", "February", "March", "April", "May", "June", "July",
				"August", "September", "October", "November", "December", "CASH_IRO", "CASH_DRO", "YOU_HAVE_CASH", "THEY_HAVE_CASH", "INCOMETAX", "INCOMEPROD", "INCOMETRADE", "INCOMEGOLD",
				"INCOMETARRIFFS", "INCOMEVASSAL", "INCOMEHARBORFEES", "INCOMESUBS", "INCOME_WAR_REPARATION", "INCOMELOAN", "INCOMEGIFT",
				"INCOMEEVENT", "SPOILS_OF_WAR_ECOVIEW", "INCOME_TREASURE_FLEET", "SIPHON_INCOME", "CONDOTTIERI", "KNOWLEDGE_SHARING",
				"INC_BLOCKADES", "INC_LOOTING", "EXPENSECOURTMAINTENANCE", "EXPENSEINTEREST", "EXPENSE_STATE_MAINTENANCE",
				"EXPENSEHARBORFEES", "EXPENSESUBS", "EXPENSE_WAR_REPARATIONS", "EXPENSEAM", "EXPENSEFM", "EXPENSEFORTM",
				"COLONIAL_MAINTENANCE", "EXPENSEMISSIONARY", "EXPENSEARMY", "EXPENSEFLEET", "EXPENSEFORT", "EXPENSEMAN",
				"EXPENSESUPPORTREBELS", "EXPENSELOAN", "EXPENSEGIFT", "EXPENSECOURT", "EXPENSEEVENTS", "EXPENSEPEACE", "EXPENSEVASSAL",
				"EXPENSETARIFFS", "SUPPORT_LOYALISTS", "SEND_OFFICERS", "EXPENSE_SIPHON_INCOME", "EXPENSE_CORRUPTION", "EXPENSE_TECHNOLOGY",
				"EXPENSE_GREAT_POWER", "TRADE_COMPANY_INVESTMENTS", "EXP_BLOCKADES", "EXP_LOOTING", "EXPENSEGREATPROJECTS",
				"CENTRE_OF_TRADE_UPGRADE", "COLONY_CHANGES"}) catalog.event_texts.try_emplace(key);
		// The main menu's and country selection's labels (interface/frontend.gui mainmenu_panel_bottom and lobby/left).
		for(auto key : {"FE_SINGLE_PLAYER", "FE_MULTI_PLAYER", "FE_TUTORIAL", "FE_CREDITS", "FE_OPTIONS", "SM_SHADOWS", "NEWCOLONIALCOUNTRY_1", "NEWCOLONIALCOUNTRY_3", "NEWCOLONIALCOUNTRY_4", "NEWCOLONIALCOUNTRY_5", "NEWCOLONIALCOUNTRY_HEADER", "OK", "PP_TIME", "PP_NATIVES", "PP_AGGRESSIVE", "PP_FEROCITY", "NO_COLONY_PRESENT", "LEDGER_POPULATION", "CULTURE", "SEND", "TRADE_MISSION_OFFICE", "TRADE_MISSION_TRANSIT", "RECALL", "CANCEL", "FE_EXIT", "FE_BACK", "FE_SELECT_NATION", "WORLD_YEAR",
				"REVOLT_LOG", "DECLWAR_LOG", "WEDECLWAR_LOG", "ENDOFWARPOPUP_LOG", "STABINCREASE_LOG", "STABDROP_LOG", "LANDBATTLEOVER_LOG", "NAVALBATTLEOVER_LOG", "SIEGEOVER_LOG", "RESULT_WON", "RESULT_LOSS", "MILALLACCEPT_LOG", "MILALLREJECT_LOG", "MILALLWEBAN_LOG",
				"IMPROVERELATIONS_LOG", "ROYMARACCEPT_LOG", "ROYMARREJECT_LOG", "ROYMARWEBREAK_LOG", "WEMILALLHONOUR_LOG", "MILALLHONOUR_LOG", "SIEGEUS_LOG", "SIEGETHEM_LOG", "SIEGE_ASSAULT", "SIEGE_DEFEAT", "SIEGE_REASON_DESC_KILL", "SIEGE_REASON_DESC_LIVE", "FE_NO_COUNTRY_SELECTED", "PLAY", "RANDOM_WORLD_START", "CUSTOM_NATION", "RANDOM_COUNTRY", "FE_STARTING_DATE", "MENU_BAR_GAME_OPTIONS", "FIND", "Options", "INDEPENDANT", "SUBJECT_OF", "HEADER_DIPLOMACY",
			"FRONTEND_COUNTRY_PROVINCES", "FRONTEND_COUNTRY_PROVINCES_DESC", "FRONTEND_COUNTRY_ECONOMY", "FRONTEND_COUNTRY_ECONOMY_DESC",
			"FRONTEND_COUNTRY_FORTS", "FRONTEND_COUNTRY_FORTS_DESC"})
			catalog.event_texts.try_emplace(key);
		// The popups' texts (eu3dialog.gui DefaultPopup): <TYPE>_HEADER, _1 .. _6 and _BTN1, and "MY" for $MONARCHTITLE$.
		catalog.event_texts.try_emplace("MY");
		for(auto key : {"LOG_SETTING_LOG", "LOG_SETTING_POPUP", "LOG_SETTING_MAP", "LOG_SETTING_PAUSE", "LOG_SETTING_ICON", "CANCEL"}) catalog.event_texts.try_emplace(key);
		// The great powers window: its title, headers, close text and the rank ordinals (FUN_14171f690).
		for(auto key : {"GREATPOWERWIN_TITLE", "GREATPOWERWIN_NAME", "HEGEMONS_TITLE_WIN", "PAPACY_CLOSE", "ST", "ND", "RD", "TH"}) catalog.event_texts.try_emplace(key);
		for(auto const& [type, settings] : catalog.message_types)
			if(settings.popup)
				for(auto suffix : {"_HEADER", "_1", "_2", "_3", "_4", "_5", "_6", "_BTN1", "_BTN2", "_BTN3", "_TITLE"}) catalog.event_texts.try_emplace(type + suffix);
		for(auto const& [type, settings] : catalog.message_types)
			if(settings.onmap) catalog.event_texts.try_emplace(type + "_MAP");
		fill_preview_localisation(files, catalog.event_texts);
		for(auto const& [name, effects] : province_rules.static_modifiers) catalog.named_modifiers.try_emplace(name, effects.modifiers);
		for(size_t tree = 0; tree < technologies.size(); ++tree)
			for(size_t level = 0; level < technologies[tree].size(); ++level)
				catalog.technologies[tree].push_back({term(std::string(technology_trees[tree]) + "_tech_cs_" + std::to_string(level) + "_name"),
					technologies[tree][level].year, technologies[tree][level].modifiers, technologies[tree][level].expects_institution,
					technologies[tree][level].enables, technologies[tree][level].unlocks});
		for(size_t c = 0; c < action_categories.size(); ++c)
			catalog.diplomatic_categories[c] = term("DIPLOMACYACTION_CATEGORY_" + std::string(action_categories[c]));
		for(auto const& action : builtin_actions) catalog.diplomatic_actions.push_back({action.category, term(std::string(action.key)), {}, std::string(action.key)});
		for(auto const& action : scripted_actions) {
			const auto titled = ui_terms.find(action.key + "_title");
			catalog.diplomatic_actions.push_back({action.category,
				titled != ui_terms.end() && !titled->second.empty() ? titled->second : term(action.key), {}, action.key});
		}
		bool modifier_order_read = false;
		std::unordered_map<std::string, size_t> modifier_order;
		// Institutions present at the start: each common/institutions entry's `history` trigger, tested on the country's
		// capital (in the 1444 save a country has embraced feudalism exactly when its capital has it: 665 of 665).
		struct institution_rule { std::string key; preview_start_condition history; };
		std::vector<institution_rule> institution_rules;
		for(auto const& entry : files.list("common/tradecompany_investments", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				preview_catalog::trade_investment_def def;
				def.key = document.nodes[top].key;
				def.document = document_index;
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
					auto const& p = document.nodes[part];
					if(!p.block && p.key == "category") def.category = p.value;
					else if(!p.block && p.key == "sprite") def.sprite = p.value;
					else if(!p.block && p.key == "upgrades_to") def.upgrades_to = p.value;
					else if(!p.block && p.key == "cost") def.cost = std::atof(p.value.c_str());
					else if(p.block && p.key == "allow") def.allow = part;
					else if(p.block && p.key == "company_province_area_modifier") def.company_area = preview_modifiers_of(document, part);
					else if(p.block && p.key == "area_modifier") def.area = preview_modifiers_of(document, part);
					else if(p.block && p.key == "company_region_modifier") def.company_region = preview_modifiers_of(document, part);
					else if(p.block && p.key == "owner_company_region_modifier") def.owner_company_region = preview_modifiers_of(document, part);
					else if(p.block && p.key == "owner_modifier") def.owner = preview_modifiers_of(document, part);
				}
				def.name = term(def.key);
				def.category_name = term(def.category);
				// The bonuses grouped as EU4's confirmation text groups them (INVESTMENT_*_MODIFIER).
				for(auto const& [heading, block] : {std::pair{L"For the investor:", &def.owner}, std::pair{L"Investor's trade company provinces in the area:", &def.company_area},
						std::pair{L"Entire area:", &def.area}, std::pair{L"Entire trade company region:", &def.company_region},
						std::pair{L"For the investor in the region:", &def.owner_company_region}}) {
					if(block->empty()) continue;
					auto lines = effect_text(*block);
					std::erase(lines, L'\r');
					def.effects += std::wstring(def.effects.empty() ? L"" : L"\n") + heading + L"\n" + lines;
				}
				// The owner modifier as a named country modifier, added and removed with the investment.
				catalog.named_modifiers["trade_investment_" + def.key] = def.owner;
				catalog.trade_investments.push_back(std::move(def));
			}
		}
		for(auto const& entry : files.list("common/institutions", ".txt")) {
			const auto path = files.resolve(entry);
			auto shared = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)));
			auto const& document = *shared;
			const auto document_index = uint32_t(catalog.event_documents.size());
			catalog.event_documents.push_back(shared);
			for(auto top = document.nodes.empty() ? 0 : document.nodes[0].first_child; top; top = document.nodes[top].next_sibling) {
				if(!document.nodes[top].block) continue;
				catalog.institution_keys.push_back(document.nodes[top].key);
				catalog.institution_names.push_back(term(document.nodes[top].key));
				{
					preview_catalog::institution_def def;
					def.document = document_index;
					for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling) {
						auto const& p = document.nodes[part];
						if(p.block && p.key == "history") def.history = part;
						else if(p.block && p.key == "can_start") def.can_start = part;
						else if(p.block && p.key == "can_embrace") def.can_embrace = part;
						else if(!p.block && p.key == "start_chance") def.start_chance = std::atoi(p.value.c_str());
						else if(!p.block && p.key == "trade_company_efficiency") def.trade_company_efficiency = std::atof(p.value.c_str());
						else if(!p.block && p.key == "on_start") def.on_start = p.value;
						else if(p.block && p.key == "bonus") def.bonus = preview_modifiers_of(document, part);
						else if(p.block && p.key == "effect") def.effect = part;
						else if(p.block && p.key == "ai_will_do") def.ai_will_do = part;
						else if(!p.block && p.key == "historical_start_date") { if(const auto d = preview_history_date(p.value)) def.historical_start_days = preview_calendar_days(d); }
						else if(!p.block && p.key == "historical_start_province") def.historical_start_province = std::atoi(p.value.c_str());
						else if(p.block && p.key == "embracement_speed")
							for(auto m = p.first_child; m; m = document.nodes[m].next_sibling) {
								if(!document.nodes[m].block || document.nodes[m].key != "modifier") continue;
								preview_catalog::institution_def::speed_modifier sm;
								sm.block = m;
								for(auto f = document.nodes[m].first_child; f; f = document.nodes[f].next_sibling) {
									auto const& fn = document.nodes[f];
									if(!fn.block && fn.key == "factor") sm.factor = std::atof(fn.value.c_str());
									else if(!fn.block && fn.key == "scale") sm.scale = fn.value == "yes";
									else if(fn.block && fn.key == "potential") sm.potential = f;
								}
								def.speed.push_back(sm);
							}
					}
					catalog.institutions.push_back(std::move(def));
				}
				for(auto part = document.nodes[top].first_child; part; part = document.nodes[part].next_sibling)
					if(document.nodes[part].block && document.nodes[part].key == "history") {
						auto history = read_preview_start_condition(document, part, preview_start_condition::kind::all, true);
						history.type = preview_start_condition::kind::capital;
						institution_rules.push_back({document.nodes[top].key, std::move(history)});
					}
			}
		}
		// The Emperor of China at the start: history/diplomacy/celestial_empire.txt's last `celestial_emperor` on or before it.
		std::string celestial_emperor;
		if(const auto path = files.resolve("history/diplomacy/celestial_empire.txt"); std::filesystem::exists(path)) {
			const auto document = mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path));
			uint32_t latest = 0;
			for(auto node = document.nodes.empty() ? 0 : document.nodes[0].first_child; node; node = document.nodes[node].next_sibling) {
				const auto when = mercator::eu4::script::date_key(document.nodes[node].key);
				if(!document.nodes[node].block || !when || when > sdk.date || when < latest) continue;
				for(auto part = document.nodes[node].first_child; part; part = document.nodes[part].next_sibling)
					if(!document.nodes[part].block && document.nodes[part].key == "celestial_emperor") { celestial_emperor = document.nodes[part].value; latest = when; }
			}
		}
		catalog.celestial_emperor = 0;
		catalog.celestial_decree.clear();
		catalog.celestial_mandate = catalog.defines.get("NDiplomacy.CELESTIAL_EMPIRE_DEFAULT_INFLUENCE", 80.0);
		if(!celestial_emperor.empty())
			for(size_t i = 1; i < catalog.countries.size() && i < sdk.countries.size(); ++i)
				if(sdk.countries[i].tag == celestial_emperor) catalog.celestial_emperor = unsigned(i);
		// The Holy Roman Emperor at the start (mission potentials' is_emperor).
		const std::string hre_emperor = preview_history_emperor(files, sdk.date);
		for(size_t i = 1; i < catalog.countries.size() && i < sdk.countries.size(); ++i) {
			auto& entry = catalog.countries[i];
			auto const& definition = sdk.countries[i];
			entry.government = term(definition.government, true);
			entry.monarchy = definition.government == "monarchy";
			entry.legitimacy = entry.monarchy || definition.government == "tribal" ? 100.0 : 0.0; // tribes use legitimacy too (1444 save: 157 of 173; hordes have horde unity)
			// The country constructor (FUN_1402e1a30) starts devotion (+0x1430) and meritocracy (+0x1434) at 100 as well; the
			// monthly update (preview_government_values_month) sets them to 0 for governments without them.
			entry.devotion = 100.0;
			entry.meritocracy = 100.0;
			entry.religion = term(definition.religion);
			entry.culture = term(definition.culture);
			entry.technology_group = term(definition.technology_group);
			entry.religion_key = definition.religion;
			entry.culture_key = definition.culture;
			entry.government_key = definition.government;
			entry.technology_group_key = definition.technology_group;
			if(const auto adjective = ui_terms.find(definition.tag + "_ADJ"); adjective != ui_terms.end() && !adjective->second.empty())
				entry.adjective = adjective->second;
			entry.ruler = preview_script_text(definition.ruler.name);
			entry.heir = preview_script_text(definition.heir.name);
			entry.ruler_skills = definition.ruler.skills;
			entry.heir_skills = definition.heir.skills;
			entry.ruler_dynasty = preview_script_text(definition.ruler.dynasty);
			entry.heir_dynasty = preview_script_text(definition.heir.dynasty);
			entry.ruler_age = preview_age_at(definition.ruler.birth_date, uint32_t(sdk.date));
			entry.heir_age = preview_age_at(definition.heir.birth_date, uint32_t(sdk.date));
			{
				const int start_days = preview_calendar_days(uint32_t(sdk.date));
				const auto birth = [&](std::string_view text) {
					const auto date = preview_history_date(text);
					return date ? preview_calendar_days(date) - start_days : INT_MIN;
				};
				if(!entry.ruler.empty()) entry.ruler_birth = birth(definition.ruler.birth_date);
				if(!entry.heir.empty()) entry.heir_birth = birth(definition.heir.birth_date);
			}
			entry.rank = definition.rank;
			entry.religion_icon = preview_icon_lookup(religion_icons, definition.religion, 0);
			if(const auto level = tech_levels.find(definition.technology_group); level != tech_levels.end())
				entry.technology_level = level->second;
			entry.tech = {entry.technology_level, entry.technology_level, entry.technology_level};
			// Start-date country modifiers for the economy model: base_values, then each technology tree's levels up to
			// the group's start level (traditions and reforms are added below where they are read).
			for(auto const& [key, value] : province_rules.country_base_values) entry.start_modifiers[key] += value;
			for(auto const& tree : technologies)
				for(size_t lvl = 0; lvl <= entry.technology_level && lvl < tree.size(); ++lvl)
					for(auto const& [key, value] : tree[lvl].modifiers) entry.start_modifiers[key] += value;
			{
				// EU4 takes the unit type from the country history, else from the technology group of the same
				// name (western, eastern, ottoman, ...). Ships belong to no unit type. Each kind shows the newest
				// unit unlocked by the military (land) or diplomatic (naval) levels reached.
				const auto& unit_type = definition.unit_type.empty() ? definition.technology_group : definition.unit_type;
				static constexpr std::array<std::string_view, 7> kinds{
					"infantry", "cavalry", "artillery", "heavy_ship", "light_ship", "galley", "transport"};
				const auto known = tech_levels.find(definition.technology_group) != tech_levels.end();
				// The country definition's historical_units are the ones it fields when they are available (France:
				// western_medieval_infantry and chevauchee, though halberd_infantry and western_medieval_knights unlock
				// at the same level); otherwise the newest unit of the kind.
				std::vector<std::string> historical;
				if(known && entry.owned && !definition.definition.empty()) {
					const auto local = files.resolve(std::filesystem::path("common") / std::filesystem::path(definition.definition));
					if(!local.empty()) {
						const auto document = mercator::eu4::script::parse(read_pdx_asset(local));
						if(!document.nodes.empty())
							for(auto field = document.nodes[0].first_child; field; field = document.nodes[field].next_sibling) {
								auto const& node = document.nodes[field];
								if(node.block && node.key == "historical_units")
									for(auto item = node.first_child; item; item = document.nodes[item].next_sibling)
										historical.emplace_back(document.nodes[item].value);
								if(node.block && node.key == "historical_idea_groups")
									for(auto item = node.first_child; item; item = document.nodes[item].next_sibling)
										entry.historical_idea_groups.emplace_back(document.nodes[item].value);
								// monarch_names: "Name #N" = weight (negative: a female name).
								if(node.block && node.key == "monarch_names")
									for(auto item = node.first_child; item; item = document.nodes[item].next_sibling) {
										std::string name = document.nodes[item].key;
										std::erase(name, '"');
										if(const auto hash = name.find(" #"); hash != std::string::npos) name.resize(hash);
										if(!name.empty()) entry.monarch_names.emplace_back(preview_script_text(name), std::atoi(document.nodes[item].value.c_str()));
									}
								// The country's own army and fleet names (common/countries: army_names, fleet_names).
								if(node.block && (node.key == "army_names" || node.key == "fleet_names" || node.key == "leader_names"))
									for(auto item = node.first_child; item; item = document.nodes[item].next_sibling) {
										std::string_view name = document.nodes[item].value;
										if(name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
										if(name.empty()) continue;
										auto& list = node.key == "army_names" ? entry.army_names : node.key == "fleet_names" ? entry.fleet_names : entry.leader_names;
										list.push_back(preview_script_text(std::string(name)));
									}
							}
					}
				}
				std::array<std::pair<std::string, bool>, 7> chosen{};
				for(size_t tree : {size_t(1), size_t(2)})
					for(size_t level = 0; known && level <= entry.technology_level && level < technologies[tree].size(); ++level)
						for(auto const& unit : technologies[tree][level].enables) {
							const auto found = unit_definitions.find(unit);
							if(found == unit_definitions.end()) continue;
							const auto kind = std::ranges::find(kinds, std::string_view(found->second.kind));
							if(kind == kinds.end()) continue;
							if(!found->second.unit_type.empty() && found->second.unit_type != unit_type) continue;
							const bool listed = std::ranges::find(historical, unit) != historical.end();
							auto& slot = chosen[size_t(kind - kinds.begin())];
							if(listed || !slot.second) slot = {unit, listed};
						}
				entry.unit_type_key = unit_type;
				entry.historical_units = historical;
				for(size_t k = 0; k < chosen.size(); ++k)
					if(!chosen[k].first.empty()) {
						entry.units[k] = term(chosen[k].first);
						entry.unit_keys[k] = chosen[k].first;
					}
			}
			if(const auto religion = religions.find(definition.religion); religion != religions.end()) {
				entry.religion_known = true;
				entry.religion_group = term(religion->second.group);
				const auto* traditions = [&]() -> preview_modifier_list const* {
					const auto found = idea_groups.find(definition.tag);
					return found == idea_groups.end() ? nullptr : &found->second.traditions;
				}();
				const auto total = [&](std::string_view key) {
					const auto base = province_rules.country_base_values.find(std::string(key));
					return (base == province_rules.country_base_values.end() ? 0 : base->second) +
						preview_modifier_sum(religion->second.country, key) + (traditions ? preview_modifier_sum(*traditions, key) : 0);
				};
				entry.tolerance = {total("tolerance_own"), total("tolerance_heretic"), total("tolerance_heathen")};
				entry.missionary_strength = total("global_missionary_strength");
				// Merchants like the other envoys: the religion's part here, base values, reforms and traditions from start_modifiers
				// below (reform merchants were missing: plutocratic_reform's Burmese states have 3 in the 1445 save, not 2).
				entry.merchants = preview_modifier_sum(religion->second.country, "merchants");
				// Envoys besides merchants: the religion's part here; base values, reforms and traditions are added from
				// start_modifiers once those are all read (below).
				entry.diplomats = preview_modifier_sum(religion->second.country, "diplomats");
				entry.missionaries = preview_modifier_sum(religion->second.country, "missionaries");
				entry.colonists = preview_modifier_sum(religion->second.country, "colonists");
				entry.trade_efficiency_bonus = total("trade_efficiency");
				entry.trade_range_bonus = total("trade_range_modifier");
			}
			std::unordered_map<std::string_view, std::pair<unsigned, unsigned>> mission_places; // key -> (row, slot)
			std::vector<std::pair<preview_mission const*, unsigned>> placed_missions;
			// Starting reforms and accepted cultures from the dated country history.
			std::vector<std::string> start_reforms, start_attributes, start_privileges, start_ruler_modifiers, start_accepted_cultures, start_dlc_dropped,
				start_country_flags, start_country_modifiers;
			bool history_read = false;
			bool reforms_known = false, nomad = false;
			if(const auto history = country_history_paths.find(definition.tag); history != country_history_paths.end()) {
				auto history_document = std::make_shared<mercator::eu4::script::Document>(
					mercator::eu4::script::parse(read_pdx_asset(history->second), mercator::eu4::display_path(history->second)));
				const auto record = historical_country_record(*history_document, uint32_t(sdk.date));
				// The ruler's skills from the history, case-insensitively (the SDK's record reads only adm / dip / mil).
				if(!entry.ruler.empty())
					for(size_t s = 0; s < 3; ++s)
						if(record.ruler_skills_any_case[s] >= 0) entry.ruler_skills[s] = record.ruler_skills_any_case[s];
				// Ruler skills the scenario leaves at 0/0/0 (93 countries, e.g. Jaunpur's 1436 Mahmud Shah, ADM 5 DIP 2 MIL 2):
				// the history's last monarch, its keys read in any case; a ruler the scenario leaves out entirely likewise.
				if(record.ruler_present && (record.ruler_skills[0] || record.ruler_skills[1] || record.ruler_skills[2]) &&
						!entry.ruler_skills[0] && !entry.ruler_skills[1] && !entry.ruler_skills[2]) {
					if(entry.ruler.empty() && !record.ruler_name.empty()) {
						entry.ruler = preview_script_text(record.ruler_name);
						entry.ruler_dynasty = preview_script_text(record.ruler_dynasty);
					}
					entry.ruler_skills = record.ruler_skills;
				}
				if(!record.effects.empty()) {
					entry.history_effects_document = uint32_t(catalog.event_documents.size());
					entry.history_effects = record.effects;
					catalog.event_documents.push_back(std::move(history_document));
				}
				start_reforms = record.reforms;
				entry.reform_keys = record.reforms;
				entry.historical_friends = record.historical_friends;
				entry.historical_rivals = record.historical_rivals;
				entry.secondary_religion_key = record.secondary_religion;
				// The history's national focus (the Court tab checks it: France starts on DIP, 6/7/6 a month).
				if(record.national_focus == "ADM") entry.military.focus = 0;
				else if(record.national_focus == "DIP") entry.military.focus = 1;
				else if(record.national_focus == "MIL") entry.military.focus = 2;
				// A history privilege whose is_valid needs a DLC that is not active is not held (inferred: England's
				// estate_nobles_english_villeinage, is_valid has_dlc Domination, is absent from the 1445 save, 6 DLCs, and its
				// +20 nobles influence would take the land split to 51% nobles against the save's 18%).
				// Its land_share still moves at the start split (Norway's estate_nobles_danish_nobility and
				// _nobles_instead_of_royal_court, Lions of the North: held in the 1444 save, which has the DLC; absent from the
				// 1445 save, which has not, but its nobles hold 50 x 15/16 = 46.875% land, crown 25%, where the split without
				// them gives 37.1% and 35%). The privilege is granted at the start and dropped by is_valid without returning
				// its land (inferred).
				start_privileges.clear();
				start_dlc_dropped.clear();
				for(auto const& privilege : record.privileges) {
					bool valid = true;
					if(const auto def = std::ranges::find(catalog.privilege_defs, privilege, &preview_catalog::privilege_def::key);
							def != catalog.privilege_defs.end() && def->is_valid && def->document < catalog.event_documents.size()) {
						auto const& doc = *catalog.event_documents[def->document];
						for(auto t = doc.nodes[def->is_valid].first_child; t; t = doc.nodes[t].next_sibling)
							if(!doc.nodes[t].block && doc.nodes[t].key == "has_dlc") {
								std::string dlc = doc.nodes[t].value;
								std::erase(dlc, '"');
								if(std::ranges::find(catalog.active_dlcs, dlc) == catalog.active_dlcs.end()) valid = false;
							}
					}
					if(valid) start_privileges.push_back(privilege);
					else start_dlc_dropped.push_back(privilege);
				}
				entry.privilege_keys = start_privileges;
				start_ruler_modifiers = record.ruler_modifiers;
				start_country_flags = record.country_flags;
				start_country_modifiers = record.country_modifiers;
				entry.ruler_female = record.ruler_female;
				entry.ruler_culture_key = record.ruler_culture;
				entry.ruler_religion_key = record.ruler_religion;
				entry.heir_culture_key = record.heir_culture;
				entry.heir_religion_key = record.heir_religion;
				entry.ruler_personalities = record.ruler_personalities;
				entry.ruler_flags = record.ruler_flags;
				entry.ruler_flag_days.clear();
				for(const auto d : record.ruler_flag_dates) entry.ruler_flag_days.push_back(d ? preview_calendar_days(d) - catalog.start_days : INT_MIN);
				entry.is_elector = record.elector;
				entry.regency = record.ruler_regent;
				entry.heir_female = record.heir_female;
				entry.heir_claim = record.heir_claim;
				if(record.heir_dead && !entry.heir.empty()) {
					entry.heir.clear();
					entry.heir_dynasty.clear();
					entry.heir_skills = {};
					entry.heir_age = -1;
					entry.heir_birth = INT_MIN;
				}
				// The SDK reads only birth_date; the history's birth_Date (126 heirs) comes from the record.
				if(!entry.heir.empty() && entry.heir_birth == INT_MIN && !record.heir_birth.empty()) {
					if(const auto date = preview_history_date(record.heir_birth)) entry.heir_birth = preview_calendar_days(date) - catalog.start_days;
				}
				if(!entry.heir.empty() && !record.heir_flags.empty()) {
					for(auto const& f : record.heir_flags) {
						entry.heir_flags.push_back(f.first);
						entry.heir_flag_days.push_back(f.second ? preview_calendar_days(f.second) - catalog.start_days : INT_MIN);
					}
					entry.heir_flags_of = entry.heir;
					entry.heir_flags_birth = entry.heir_birth;
				}
				entry.ruler_leader = record.ruler_leader && !entry.ruler.empty();
				if(record.consort.present) {
					entry.has_consort = true;
					entry.consort_female = record.consort.female;
					entry.consort_name = preview_script_text(record.consort.name);
					entry.consort_dynasty = preview_script_text(record.consort.dynasty);
					entry.consort_skills = record.consort.skills;
					entry.consort_country = record.consort.country;
					if(const auto date = preview_history_date(record.consort.birth); date)
						entry.consort_birth = preview_calendar_days(date) - preview_calendar_days(uint32_t(sdk.date));
				}
				entry.mercantilism = record.mercantilism;
				entry.piety = std::clamp(record.piety, -1.0, 1.0);
				// Army professionalism needs Cradle of Civilization (the game's events gate it behind that DLC 31 times; the 1444 save,
				// with it, has Castile and the Ottomans at 0.1 from history, the 1445 save, without it, at 0).
				entry.army_professionalism = std::ranges::find(catalog.active_dlcs, std::string("Cradle of Civilization")) != catalog.active_dlcs.end() ?
					std::clamp(record.army_professionalism, 0.0, 1.0) : 0.0;
				if(definition.government == "republic") entry.republican_tradition = 100;
				if(std::ranges::find(record.reforms, std::string("steppe_horde")) != record.reforms.end() && std::ranges::find(catalog.active_dlcs, std::string("The Cossacks")) != catalog.active_dlcs.end()) { entry.horde_unity = 100; entry.legitimacy = 0; } // hordes: horde unity, no legitimacy
				entry.ruler_modifiers = record.ruler_modifiers;
				// A history without government_rank leaves the game's default: kingdom (2), except where the basic reform fixes
				// the rank (native_basic_reform: fixed_rank = 1). In the 1444 save 195 such countries are rank 2.
				// (France's history sets government_rank only after 1444, which also leaves the rank unset at the start.)
				if(!entry.rank) {
					entry.rank = definition.government == "native" ? 1u : 2u;
					entry.rank_defaulted = true;
				}
				if(const auto basic = basic_reforms.find(definition.government); basic != basic_reforms.end() &&
						std::ranges::find(record.reforms, basic->second) == record.reforms.end())
					if(const auto reform = government_reforms.find(basic->second); reform != government_reforms.end())
						for(auto const& [name, value] : reform->second.modifiers) entry.start_modifiers[name] += value;
				reforms_known = true;
				history_read = true;
				for(auto const& key : record.reforms)
					if(const auto reform = government_reforms.find(key); reform != government_reforms.end())
						for(auto const& [name, value] : reform->second.modifiers) entry.start_modifiers[name] += value;
				for(auto const& key : record.reforms)
					if(const auto reform = government_reforms.find(key); reform != government_reforms.end()) {
						start_attributes.insert(start_attributes.end(), reform->second.attributes.begin(), reform->second.attributes.end());
						nomad = nomad || reform->second.nomad;
						entry.free_city = entry.free_city || reform->second.free_city;
						for(auto const& conditional : reform->second.dlc_attributes) {
							const auto active = [&](std::string const& dlc) { return std::ranges::find(installed_dlcs, dlc) != installed_dlcs.end(); };
							if(std::ranges::all_of(conditional.required, active) && std::ranges::none_of(conditional.forbidden, active))
								start_attributes.push_back(conditional.attribute);
						}
					}
				entry.trade_posts = std::ranges::find(start_attributes, std::string("can_use_trade_post")) != start_attributes.end();
				{
					// Succession attributes: defaults_reform leaves them all off; the basic reform, then the reforms in order.
					const auto apply_flags = [&](preview_government_reform const& reform) {
						for(auto const& [flag, on] : reform.flags) {
							if(flag == "heir") entry.gov_heir = on;
							else if(flag == "monarchy") entry.gov_monarchy = on;
							else if(flag == "is_elective") entry.gov_elective = on;
							else if(flag == "has_harem") entry.gov_harem = on;
							else if(flag == "religion") entry.gov_religion = on;
							else if(flag == "republic") entry.gov_republic = on;
							else if(flag == "dictatorship") entry.gov_dictatorship = on;
							else if(flag == "has_meritocracy") entry.gov_meritocracy = on;
							else if(flag == "has_devotion") entry.gov_devotion = on;
							else if(flag == "papacy") entry.gov_papacy = on;
							else if(flag == "maintain_dynasty") entry.gov_maintain_dynasty = on;
							else if(flag == "has_term_election") entry.gov_term_election = on;
							else if(flag == "foreign_slave_rulers") entry.gov_foreign_slave_rulers = on;
							else if(flag == "nomad") entry.gov_nomad = on;
							else if(flag == "native_mechanic") entry.gov_native = on;
							else if(flag == "tribal") entry.gov_tribal = on;
							else if(flag == "allow_migration") entry.gov_migratory = on;
							else if(flag == "royal_marriage") entry.gov_royal_marriage = on;
							else if(flag == "has_devotion") entry.gov_devotion = on;
						}
						if(reform.duration >= 0) entry.gov_term_years = reform.duration;
					};
					if(const auto basic = basic_reforms.find(definition.government); basic != basic_reforms.end())
						if(const auto reform = government_reforms.find(basic->second); reform != government_reforms.end()) apply_flags(reform->second);
					for(auto const& key : record.reforms)
						if(const auto reform = government_reforms.find(key); reform != government_reforms.end()) apply_flags(reform->second);
					const auto has = [&](char const* a) { return std::ranges::find(start_attributes, std::string(a)) != start_attributes.end(); };
					entry.gov_elective = entry.gov_elective || has("is_elective");
					entry.gov_harem = entry.gov_harem || has("has_harem");
					entry.gov_known = true;
					if(record.ruler_inauguration)
						entry.ruler_inauguration = preview_calendar_days(record.ruler_inauguration) - preview_calendar_days(uint32_t(sdk.date));
					// A history monarch without birth_date gets one from the game's rule (preview_monarch_age_years), counted
					// back from the inauguration. The game's own draw is not reproducible; the tag seeds this one.
					// Without an inauguration date the count starts from today, the scenario start (FUN_140a48750's rule).
					if(!entry.ruler.empty() && entry.ruler_birth == INT_MIN && !entry.regency) {
						std::mt19937 roll(uint32_t(std::hash<std::string>{}(definition.tag)));
						const int from = entry.ruler_inauguration != INT_MIN ? entry.ruler_inauguration : 0;
						entry.ruler_birth = from - preview_monarch_age_years(entry, int(roll() >> 1)) * 365;
						entry.ruler_age = (-entry.ruler_birth) / 365;
					}
					// A live country with no history monarch (Harbor #340: BLM, BNJ, MAA, TAN, TAK, TNK, TEA, TTT, WAI) gets
					// one at the start, as EU4's start saves show (inauguration on the start date). EU4's draw is not
					// reproducible; the tag seeds this one, through the same name, dynasty, skill and age rules as a new
					// monarch (preview_new_monarch).
					if(entry.ruler.empty() && !entry.regency) {
						std::mt19937 roll(uint32_t(std::hash<std::string>{}(definition.tag)) ^ 0x6d6f6e61u);
						std::wstring name = L"-";
						bool female = false;
						preview_draw_monarch_name(entry, roll, true, name, female);
						entry.ruler = name;
						entry.ruler_female = false;
						if(entry.gov_monarchy && entry.ruler_dynasty.empty()) entry.ruler_dynasty = preview_draw_dynasty(catalog, entry, roll);
						entry.ruler_skills = preview_generate_skills(catalog, entry, roll);
						const int years = preview_monarch_age_years(entry, int(roll() >> 1));
						entry.ruler_birth = -years * 365;
						entry.ruler_age = years;
						entry.ruler_inauguration = 0;
					}
				}
				for(auto const& key : record.reforms) {
					const auto reform = government_reforms.find(key);
					entry.reforms.push_back({term(key), reform == government_reforms.end() ? std::wstring{} : effect_text(reform->second.modifiers),
						reform == government_reforms.end() || reform->second.icon.empty() ? std::wstring{} :
							simple_fs::utf8_to_native("government_reform_" + reform->second.icon)}); // governmentreformicons.gfx sprite;
				}
				entry.accepted_cultures.push_back({term(definition.culture), 0, 0, definition.culture});
				for(auto const& key : record.accepted_cultures)
					if(key != definition.culture) entry.accepted_cultures.push_back({term(key), 0, 0, key});
				start_accepted_cultures = record.accepted_cultures;
				entry.accepted_culture_keys = record.accepted_cultures;
				entry.history_accepted_cultures = unsigned(record.accepted_cultures.size());
			}
			// What the start date settles about this country, for mission potentials.
			preview_start_context start{definition.tag, &installed_dlcs};
			static std::unordered_map<std::string, preview_start_condition> scripted_conditions;
			if(scripted_conditions.empty())
				for(auto const& [name, at] : catalog.scripted_triggers)
					scripted_conditions.emplace(name, read_preview_start_condition(*catalog.event_documents[at.first], at.second));
			start.scripted = &scripted_conditions;
			std::vector<std::pair<int, int>> owned_provinces;
			for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
				if(catalog.owners[p] == i) {
					auto const& d = catalog.province_profiles[p].development;
					owned_provinces.emplace_back(d[0] + d[1] + d[2], int(catalog.province_profiles[p].center_of_trade));
				}
			start.owned_provinces = &owned_provinces;
			std::vector<std::unordered_map<std::string, std::string>> owned_facts;
			for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
				const auto original = catalog.province_profiles[p].original_id;
				if(catalog.owners[p] != i || original >= sdk.provinces.size()) continue;
				auto const& province = sdk.provinces[original];
				std::unordered_map<std::string, std::string> facts{{"religion", province.religion}, {"culture", province.culture}};
				if(const auto faith = religions.find(province.religion); faith != religions.end()) facts["religion_group"] = faith->second.group;
				if(const auto group = culture_groups.find(province.culture); group != culture_groups.end()) facts["culture_group"] = group->second;
				owned_facts.push_back(std::move(facts));
			}
			start.owned_facts = &owned_facts;
			if(history_read) start.accepted_cultures = &start_accepted_cultures;
			std::vector<unsigned> owned_ids;
			for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p)
				if(catalog.owners[p] == i) owned_ids.push_back(catalog.province_profiles[p].original_id);
			start.owned_ids = &owned_ids;
			std::vector<std::string> owned_terrains;
			for(const auto original : owned_ids)
				if(original < geography.terrain.size() && geography.terrain[original] < geography.terrains.size())
					owned_terrains.push_back(geography.terrains[geography.terrain[original]]);
			start.owned_terrains = &owned_terrains;
			if(history_read) {
				start.ruler_modifiers = &start_ruler_modifiers;
				start.country_flags = &start_country_flags;
				start.country_modifiers = &start_country_modifiers;
			}
			start.capital_id = definition.capital;
			if(!entry.ruler.empty()) start.ruler_skills = entry.ruler_skills;
			if(reforms_known) {
				start.reforms = &start_reforms;
				start.attributes = &start_attributes;
				start.nomad = nomad;
			}
			start.facts = {{"primary_culture", definition.culture}, {"religion", definition.religion},
				{"technology_group", definition.technology_group}, {"government", definition.government}, // unit_type: the history's, else the technology group's name (the 1444 save: 1,003 of 1,003 countries)
				{"unit_type", definition.unit_type.empty() ? definition.technology_group : definition.unit_type},
				{"is_emperor_of_china", celestial_emperor.empty() ? std::string{} : definition.tag == celestial_emperor ? "yes" : "no"},
				{"is_emperor", hre_emperor.empty() ? std::string{} : definition.tag == hre_emperor ? "yes" : "no"}};
			// dominant_religion: the religion of the most development among owned provinces. is_part_of_hre: the capital
			// is in the Empire (province history `hre = yes`).
			{
				std::unordered_map<std::string, int> faith_development;
				for(size_t p = 1; p < catalog.province_profiles.size() && p < catalog.owners.size(); ++p) {
					const auto original = catalog.province_profiles[p].original_id;
					if(catalog.owners[p] != i || original >= sdk.provinces.size() || sdk.provinces[original].religion.empty()) continue;
					auto const& d = catalog.province_profiles[p].development;
					faith_development[sdk.provinces[original].religion] += d[0] + d[1] + d[2];
				}
				std::string dominant;
				int most = -1;
				for(auto const& [faith, development] : faith_development)
					if(development > most || (development == most && faith < dominant)) { dominant = faith; most = development; }
				if(!dominant.empty()) start.facts["dominant_religion"] = dominant;
				if(frontend_ui && definition.capital && definition.capital < province_records.size())
					start.facts["is_part_of_hre"] = province_records[definition.capital].hre ? "yes" : "no";
			}
			if(const auto group = culture_groups.find(definition.culture); group != culture_groups.end()) {
				start.facts["culture_group"] = group->second;
				entry.culture_group_key = group->second;
				entry.culture_group = term(group->second);
			}
			if(const auto faith = religions.find(definition.religion); faith != religions.end()) {
				start.facts["religion_group"] = faith->second.group;
				entry.religion_group_key = faith->second.group;
			}
			if(const auto capital = definition.capital; capital && capital < geography.area.size()) {
				const auto location = [&](std::vector<unsigned> const& index, std::vector<std::string> const& names) {
					return capital < index.size() && index[capital] && index[capital] < names.size() ? names[index[capital]] : std::string{};
				};
				start.capital = {{"area", location(geography.area, geography.areas)},
					{"region", location(geography.region, geography.regions)},
					{"superregion", location(geography.superregion, geography.superregions)},
					{"continent", location(geography.continent, geography.continents)}};
			}
			entry.start_facts = start.facts;
			entry.start_capital = start.capital;
			{
				// The capital province's culture and religion for province tests, then the institutions it starts with.
				start.year = int(sdk.date / 10000);
				if(definition.capital < sdk.provinces.size()) {
					auto const& province = sdk.provinces[definition.capital];
					start.capital["culture"] = province.culture;
					start.capital["religion"] = province.religion;
					if(const auto group = culture_groups.find(province.culture); group != culture_groups.end()) start.capital["culture_group"] = group->second;
					if(const auto faith = religions.find(province.religion); faith != religions.end()) start.capital["religion_group"] = faith->second.group;
				}
				for(auto const& rule : institution_rules) {
					const auto holds = preview_evaluate_start_condition(rule.history, start);
					if(holds == true) entry.institutions.push_back(rule.key);
					else if(!holds) ++catalog.institutions_undecided;
				}
			}
			if(reforms_known) { entry.government_attributes = start_attributes; entry.government_attributes_known = true; }
			// National ideas: the country's own group, else the first generic group whose trigger holds at the start (an
			// undecided trigger skips the group), else default_ideas.
			preview_idea_group const* chosen_ideas = nullptr;
			if(const auto own = idea_groups.find(definition.tag); own != idea_groups.end()) chosen_ideas = &own->second;
			else
				for(auto const& generic : generic_idea_groups)
					if(generic.always || preview_evaluate_start_condition(generic.trigger, start) == true) { chosen_ideas = &generic.group; break; }
			// Estates: triggers may test other estates (has_estate), so decide them together until nothing changes.
			// `estates_known` stays false if any estate remains undecidable.
			if(reforms_known) {
				std::vector<std::string> present, absent;
				start.estates_present = &present;
				start.estates_absent = &absent;
				for(bool changed = true; changed;) {
					changed = false;
					for(auto const& estate : estates) {
						if(std::ranges::find(present, estate.key) != present.end() || std::ranges::find(absent, estate.key) != absent.end()) continue;
						if(const auto has = preview_evaluate_start_condition(estate.trigger, start)) {
							(*has ? present : absent).push_back(estate.key);
							changed = true;
						}
					}
				}
				// Triggers that test has_estate on an estate still undecided (Cossacks test themselves): no estate is held
				// before the start, so those references count as absent for one more pass.
				{
					std::vector<std::string> assumed = absent;
					for(auto const& estate : estates)
						if(std::ranges::find(present, estate.key) == present.end() && std::ranges::find(absent, estate.key) == absent.end())
							assumed.push_back(estate.key);
					start.estates_absent = &assumed;
					std::vector<std::pair<std::string, bool>> decided;
					for(auto const& estate : estates)
						if(std::ranges::find(present, estate.key) == present.end() && std::ranges::find(absent, estate.key) == absent.end())
							if(const auto has = preview_evaluate_start_condition(estate.trigger, start)) decided.emplace_back(estate.key, *has);
					start.estates_absent = &absent;
					for(auto const& [key, has] : decided) (has ? present : absent).push_back(key);
				}
				entry.estates_known = present.size() + absent.size() == estates.size();
				// MERCATOR_WHY=<TAG>:<estate> writes how that estate's trigger evaluates, node by node, to MERCATOR_UNDECIDED_LOG.why.
				if(const auto* why_spec = std::getenv("MERCATOR_WHY"), *log = std::getenv("MERCATOR_UNDECIDED_LOG"); why_spec && log &&
						std::string_view(why_spec).starts_with(definition.tag + ":")) {
					static std::ofstream why(std::string(log) + ".why", std::ios::binary);
					const auto path = [&](auto&& self, preview_start_condition const& c, int depth) -> void {
						for(auto const& child : c.children) {
							const auto v = preview_evaluate_start_condition(child, start);
							why << std::string(size_t(depth), ' ') << int(child.type) << ' ' << child.key << '=' << child.value << " -> " << (v ? (*v ? "T" : "F") : "?") << '\n';
							if(depth < 10) self(self, child, depth + 1);
						}
					};
					const auto wanted = std::string_view(why_spec).substr(definition.tag.size() + 1);
					for(auto const& estate : estates) if(estate.key == wanted) path(path, estate.trigger, 0);
				}
				if(const auto* log = std::getenv("MERCATOR_UNDECIDED_LOG"); log && !entry.estates_known) {
					static std::ofstream undecided_estates(std::string(log) + ".estates", std::ios::binary);
					const auto leaf = [&](auto&& self, preview_start_condition const& c) -> std::string {
						if(preview_evaluate_start_condition(c, start)) return {};
						if(c.children.empty()) return std::string(c.key.empty() ? c.value : c.key) + "=" + c.value;
						for(auto const& child : c.children) if(auto k = self(self, child); !k.empty()) return k;
						return "?";
					};
					for(auto const& estate : estates)
						if(std::ranges::find(present, estate.key) == present.end() && std::ranges::find(absent, estate.key) == absent.end())
							undecided_estates << definition.tag << '\t' << estate.key << '\t' << leaf(leaf, estate.trigger) << '\n';
				}
				for(auto const& estate : estates)
					if(std::ranges::find(present, estate.key) != present.end()) {
						// The shown name: the first custom_name whose trigger holds (France's burghers are estate_bourgeoisie);
						// an undecided trigger before any match keeps the estate's own name.
						std::string name_key = estate.key;
						for(auto const& [condition, desc] : estate.custom_names) {
							const auto holds = preview_evaluate_start_condition(condition, start);
							if(!holds) break;
							if(*holds) { name_key = desc; break; }
						}
						entry.estates.emplace_back(term(name_key), estate.icon);
						entry.estate_keys.push_back(estate.key);
					}
				// The centre-of-trade influence terms (EST_VAL_COT) are left out of the land split and added after: centres of
				// trade are not set yet when eu4.exe distributes the land (1445 save: 23 of 24 countries whose land no privilege
				// or seizure changed match, 11 with them counted; e.g. Alsace church 35 / nobles 23.33 / burghers 11.67).
				// Start-date influence and land (eu4.exe DistributeDevelopmentToEstates, FUN_14040e450): each estate's land is
				// its influence over ESTATE_START_CROWNLAND_INFLUENCE (10) + every estate's influence; crown land is then raised
				// to ESTATE_MIN_DISTRIBUTED_CROWNLAND (30), the estates keeping their ratio. Influence then gains
				// ESTATE_INFLUENCE_PER_DEV (0.5) per percent of land.
				bool influence_known = entry.estates_known;
				std::vector<double> influence, influence_later; // influence_later: the centre-of-trade terms, counted after the land split
				for(auto const& estate : estates) {
					if(std::ranges::find(present, estate.key) == present.end()) continue;
					double value = estate.base_influence;
					// Country modifiers <estate>_influence_modifier and all_estate_influence_modifier (reforms, base values and
					// national traditions; the traditions are added to start_modifiers further down): free_city's
					// burghers_influence_modifier 0.1 is +10 influence.
					{
						const std::string own = (estate.key.starts_with("estate_") ? estate.key.substr(7) : estate.key) + "_influence_modifier";
						double share = 0;
						for(auto const& key : {own, std::string("all_estate_influence_modifier")}) {
							if(const auto found = entry.start_modifiers.find(key); found != entry.start_modifiers.end()) share += found->second;
							if(chosen_ideas)
								for(auto const& [name, amount] : chosen_ideas->traditions) if(name == key) share += amount;
						}
						value += 100.0 * share;
					}
					// The history's privileges are granted after the land split (the 1445 save dates Dai Viet's history
					// estate_nobles_command_of_the_military 1444.11.11: church 23.33 / nobles 35 / burghers 11.67 before it,
					// then its land_share 10 to the nobles), so their influence is added after it, below.
					double privilege_after = 0;
					for(auto const& privilege : start_privileges)
						if(const auto found = privilege_influence.find(privilege); found != privilege_influence.end() && privilege.starts_with(estate.key + "_"))
							privilege_after += 100.0 * found->second.second;
					double after_distribution = 0;
					for(size_t mi = 0; mi < estate.influence_modifiers.size(); ++mi) {
						auto const& [condition, amount] = estate.influence_modifiers[mi];
						const bool center_of_trade = mi < estate.needs_center_of_trade.size() && estate.needs_center_of_trade[mi];
						const auto holds = preview_evaluate_start_condition(condition, start);
						if(!holds) {
							influence_known = false;
							// MERCATOR_UNDECIDED_LOG=<file>: which leaf conditions leave estate influence undecided.
							if(const auto* log = std::getenv("MERCATOR_UNDECIDED_LOG")) {
								static std::ofstream undecided(log, std::ios::binary);
								const auto leaf = [&](auto&& self, preview_start_condition const& c) -> std::string {
									if(preview_evaluate_start_condition(c, start)) return {};
									if(c.children.empty()) return std::string(c.key.empty() ? c.value : c.key) + "=" + c.value;
									for(auto const& child : c.children) if(auto k = self(self, child); !k.empty()) return k;
									return "?";
								};
								undecided << definition.tag << '\t' << estate.key << '\t' << leaf(leaf, condition) << '\n';
							}
						}
						else if(*holds) { if(center_of_trade) after_distribution += amount; else value += amount; }
					}
					influence.push_back(std::clamp(value, 0.0, 100.0));
					influence_later.push_back(after_distribution + privilege_after);
				}
				double total = 10.0;
				for(const auto v : influence) total += v;
				std::vector<double> land;
				for(const auto v : influence) land.push_back(100.0 * v / total);
				double crown = 100.0 * 10.0 / total;
				if(crown < 30.0 && crown < 100.0) {
					for(auto& l : land) l *= (100.0 - 30.0) / (100.0 - crown);
					crown = 30.0;
				}
				// The history privileges' benefits, penalties and max_absolutism (preview_grant_privilege's modifiers): Poland's
				// estate_nobles_golden_liberty global_manpower_modifier +0.33 (1445 save: max manpower 26.5k, 19.7k without it).
				for(auto const& privilege : start_privileges)
					if(const auto def = std::ranges::find(catalog.privilege_defs, privilege, &preview_catalog::privilege_def::key); def != catalog.privilege_defs.end())
						for(auto const& [key, value] : def->modifiers) entry.start_modifiers[key] += value;
				// The history privileges' land_share, taken from the crown (preview_grant_privilege's terms).
				std::vector<std::string> land_privileges = start_privileges;
				land_privileges.insert(land_privileges.end(), start_dlc_dropped.begin(), start_dlc_dropped.end());
				for(auto const& privilege : land_privileges)
					if(const auto def = std::ranges::find(catalog.privilege_defs, privilege, &preview_catalog::privilege_def::key); def != catalog.privilege_defs.end() && def->land_share != 0)
						if(const auto at = std::ranges::find(entry.estate_keys, def->estate); at != entry.estate_keys.end()) {
							const auto e = size_t(at - entry.estate_keys.begin());
							if(e < land.size()) {
								const double before = land[e];
								land[e] = std::clamp(land[e] + def->land_share, 0.0, 100.0);
								crown = std::clamp(crown - (land[e] - before), 0.0, 100.0);
							}
						}
				entry.estate_land = land;
				entry.crown_land = crown;
				entry.estate_influence.clear();
				for(size_t e = 0; e < influence.size(); ++e) entry.estate_influence.push_back(std::min(100.0, std::clamp(influence[e] + influence_later[e], 0.0, 100.0) + .5 * land[e]));
				// 50 at the start (inferred): in both saves the countries that did not seize land hold about 50 (1444: 18 of 20,
				// 1445: 17 of 25 at 50, the rest above), the seizers about 30, after seize_land's -20 to every estate.
				// ESTATE_DEFAULT_LOYALTY (30) is the drift's base, not the start value.
				entry.estate_loyalty.assign(entry.estate_keys.size(), 50.0);
				entry.estate_influence_known = influence_known;
				start.estates_present = start.estates_absent = nullptr;
			}
			// Scripted diplomatic actions this country cannot see at the start date (is_visible definitely false).
			for(size_t a = 0; a < scripted_actions.size(); ++a)
				if(preview_evaluate_start_condition(scripted_actions[a].visible, start) == false) {
					auto& hidden = catalog.diplomatic_actions.at(builtin_actions.size() + a).hidden;
					if(hidden.size() <= i) hidden.resize(catalog.countries.size());
					hidden[i] = 1;
				}
			if(static std::FILE* mission_dump = [] { const char* p = std::getenv("MERCATOR_MISSION_DUMP"); return p ? std::fopen(p, "w") : nullptr; }(); mission_dump) {
				std::fprintf(mission_dump, "%s", entry.tag.c_str());
				for(auto const& slot : preview_select_missions(mission_series, start)) {
					std::fprintf(mission_dump, " |");
					for(auto const* series : slot) std::fprintf(mission_dump, " %s", series->key.c_str());
				}
				std::fprintf(mission_dump, "\n");
				std::fflush(mission_dump);
			}
			// countrymissionsview.cpp (FUN_140fc3c90): each column keeps its next free row; a mission goes to its
			// position or, when that row is taken, the next free one (two at position 3 fill rows 3 and 4).
			std::unordered_map<unsigned, unsigned> next_free_row;
			for(auto const& slot : preview_select_missions(mission_series, start))
			for(auto const* series : slot) {
				for(auto const& mission : series->missions) {
					auto& next = next_free_row[unsigned(series->slot)];
					const unsigned row = std::max(unsigned(mission.position), next);
					next = row + 1;
					mission_places.emplace(mission.key, std::pair{row, unsigned(series->slot)});
					placed_missions.emplace_back(&mission, unsigned(series->slot));
				}
				for(auto const& mission : series->missions) {
					std::wstring required;
					for(auto const& key : mission.required) {
						if(!required.empty()) required += L", ";
						required += term(key + "_title");
					}
					// Scripted names: the country's own name and adjective resolve at the start date ("Expand
					// [Root.GetName]" is "Expand France"); EU4's preview colour wrappers are dropped. Others
					// ([Root.GetSelectableMissionTitle], ...) depend on choices made in play.
					auto title = term(mission.key + "_title");
					const auto replace_all = [&](std::wstring_view from, std::wstring const& to) {
						for(size_t at = title.find(from); at != std::wstring::npos; at = title.find(from, at + to.size()))
							title.replace(at, from.size(), to);
					};
					replace_all(L"[Root.GetName]", entry.name);
					if(!entry.adjective.empty()) replace_all(L"[Root.GetAdjective]", entry.adjective);
					for(size_t open = title.find(L"[Root.GetPreviewColor"); open != std::wstring::npos; open = title.find(L"[Root.GetPreviewColor")) {
						const auto close = title.find(L']', open);
						if(close == std::wstring::npos) break;
						title.erase(open, close - open + 1);
					}
					for(auto const& [name, key] : defined_texts)
						replace_all(L"[Root." + simple_fs::utf8_to_native(name) + L"]", term(key));
					if(title.find(L'[') != std::wstring::npos) title = L"Branch chosen in play";
					const unsigned row = mission_places.at(mission.key).first;
					entry.missions.push_back({unsigned(series->slot), row, std::move(title),
						std::move(required), mission.icon, series->country_shield, mission.key, mission.required, mission.document,
						mission.trigger, mission.effect, mission.ai_weight});
					entry.mission_rows = std::max(entry.mission_rows, row);
				}
			}
			// Prerequisite arrows between the placed missions (requirements outside the tree are left out).
			for(auto const& [mission, slot] : placed_missions)
				for(auto const& key : mission->required)
					if(const auto parent = mission_places.find(key); parent != mission_places.end())
						preview_add_mission_arrow(entry.mission_arrows, parent->second.first, parent->second.second,
							mission_places.at(mission->key).first, slot);
			if(chosen_ideas) {
				if(!modifier_order_read) {
					modifier_order_read = true;
					std::unordered_set<std::string> keys;
					for(auto const& [tag, any] : idea_groups) {
						for(auto const& m : any.traditions) keys.insert(m.first);
						for(auto const& m : any.ambition) keys.insert(m.first);
						for(auto const& idea : any.ideas) for(auto const& m : idea.second) keys.insert(m.first);
					}
					const auto root = files.resolve("launcher-settings.json").parent_path();
					if(!root.empty()) modifier_order = preview_engine_modifier_order(root / "eu4.exe", keys);
				}
				auto group = *chosen_ideas;
				for(auto const& [key, value] : group.traditions) entry.start_modifiers[key] += value; // no ideas unlocked at the start
				entry.national_traditions = group.traditions;
				preview_sort_modifiers(group.traditions, modifier_order);
				for(auto& idea : group.ideas) preview_sort_modifiers(idea.second, modifier_order);
				entry.national_ideas = term(group.key);
				entry.national_ideas_key = group.key;
				entry.traditions = effect_text(group.traditions);
				entry.ambition = effect_text(group.ambition);
				const auto summarize = [&](size_t slot, preview_modifier_list const& modifiers, size_t index) {
					if(index >= modifiers.size()) return;
					auto const& [key, value] = modifiers[index];
					entry.idea_summary_pictures[slot] = simple_fs::utf8_to_native("gfx/interface/ideas_EU4/" + key + ".dds");
					entry.idea_summary_values[slot] = simple_fs::utf8_to_native(preview_tradition_value_text(key, value));
				};
				summarize(0, group.traditions, 0);
				summarize(1, group.traditions, 1);
				summarize(2, group.ambition, 0);
				for(auto const& [idea, modifiers] : group.ideas) {
					entry.ideas.push_back({term(idea), effect_text(modifiers), modifiers.empty() ? std::wstring{} :
						simple_fs::utf8_to_native("gfx/interface/ideas_EU4/" + modifiers.front().first + ".dds")});
					entry.national_idea_modifiers.push_back(modifiers);
				}
				entry.national_ambition = group.ambition;
			}
			if(const auto ranked = rank_modifiers.find(entry.rank); ranked != rank_modifiers.end())
				for(auto const& [key, value] : ranked->second) entry.start_modifiers[key] += value;
			for(auto [field, key] : {std::pair{&entry.diplomats, "diplomats"}, std::pair{&entry.missionaries, "missionaries"},
					std::pair{&entry.colonists, "colonists"}, std::pair{&entry.merchants, "merchants"}})
				if(const auto found = entry.start_modifiers.find(key); found != entry.start_modifiers.end()) *field += found->second;
		}
	}
	if(frontend_ui) {
		// Development by culture: accepted (primary first) and the other cultures of the nation's provinces.
		for(size_t id = 1; id < catalog.owners.size() && id < catalog.province_profiles.size(); ++id) {
			auto const& profile = catalog.province_profiles[id];
			if(!catalog.owners[id] || profile.kind != preview_province_kind::land || !profile.culture) continue;
			auto& country = catalog.countries[catalog.owners[id]];
			auto const& culture = catalog.province_labels.at(profile.culture);
			auto accepted = std::ranges::find(country.accepted_cultures, culture, &preview_country::culture_share::name);
			auto* share = accepted != country.accepted_cultures.end() ? &*accepted : nullptr;
			if(!share) {
				auto other = std::ranges::find(country.other_cultures, culture, &preview_country::culture_share::name);
				share = other != country.other_cultures.end() ? &*other : &country.other_cultures.emplace_back(preview_country::culture_share{culture, 0, 0, profile.culture_key});
			}
			share->development += profile.development[0] + profile.development[1] + profile.development[2];
			++share->provinces;
		}
		for(auto& country : catalog.countries)
			std::ranges::stable_sort(country.other_cultures, std::greater{}, &preview_country::culture_share::development);
		// Subjects by overlord, as history/diplomacy records them for the start date.
		std::unordered_map<std::string, unsigned> by_tag;
		for(unsigned i = 1; i < catalog.countries.size(); ++i) by_tag.emplace(catalog.countries[i].tag, i);
		catalog.tag_index = by_tag;
		{
			const int truce_days = int(catalog.defines.get("NDiplomacy.TRUCE_YEARS", 5.0) * 365.0);
			for(auto const& [a, b, day] : history_truces) {
				const auto first = by_tag.find(a), second = by_tag.find(b);
				const int until = day + truce_days - catalog.start_days;
				if(first == by_tag.end() || second == by_tag.end() || until <= 0) continue;
				if(std::ranges::any_of(catalog.truces, [&](auto const& t) {
					return (t.first == first->second && t.second == second->second) || (t.first == second->second && t.second == first->second); }))
					continue;
				catalog.truces.push_back({first->second, second->second, preview_day(until)});
			}
		}
		for(auto const& tag : bookmark_tags)
			if(const auto match = by_tag.find(tag); match != by_tag.end() && catalog.countries[match->second].owned)
				catalog.bookmark_countries.push_back({match->second, std::ranges::find(bookmark_easy, tag) != bookmark_easy.end()});
		catalog.culture_groups = culture_groups;
		for(auto const& [culture, group] : culture_groups) catalog.culture_labels.insert_or_assign(culture, term(culture));
		// The groups' names too (the government view's culture heading after a primary culture change).
		for(auto const& [culture, group] : culture_groups) catalog.culture_labels.try_emplace(group, term(group));
		catalog.culture_names = std::move(culture_names);
		catalog.culture_group_names = std::move(culture_group_names);
		catalog.religion_order.resize(religions.size());
		for(auto const& [faith, info] : religions)
			if(info.order < catalog.religion_order.size()) catalog.religion_order[info.order] = {faith, info.group, info.icon, info.schools};
		for(auto const& [faith, info] : religions) {
			catalog.religion_groups.emplace(faith, info.group);
			if(info.personal_unions) catalog.personal_union_groups[info.group] = true;
			catalog.religion_names.insert_or_assign(faith, term(faith));
			catalog.religion_enabled.insert_or_assign(faith, !info.dated);
			if(info.papacy) catalog.papacy_active.insert_or_assign(faith, true);
			if(info.misguided_heretic) catalog.religion_misguided.insert(faith);
			for(auto const& flag : info.uses) catalog.religion_uses.insert(faith + ":" + flag);
			catalog.religion_names.insert_or_assign(info.group, term(info.group));
			auto& modifiers = catalog.religion_country_modifiers[faith];
			for(auto const& [key, value] : info.country) modifiers.emplace_back(key, value);
		}
		// A history `vassal` whose subject has the daimyo reform starts as a daimyo_vassal (the 1444 save lists all 29 of
		// Ashikaga's history vassals as daimyo_vassal dependencies; inferred from that save, the engine code is not traced).
		for(auto& relation : subject_relations)
			if(relation.type == "vassal")
				if(const auto subject = by_tag.find(relation.subject); subject != by_tag.end()
						&& std::ranges::find(catalog.countries[subject->second].reform_keys, std::string("daimyo")) != catalog.countries[subject->second].reform_keys.end())
					relation.type = "daimyo_vassal";
		// tributary_state's is_potential_overlord needs Mandate of Heaven (common/subject_types, short of the Ottomans'
		// forced_tributary_state flag): without it the history's tributaries do not hold. The 1445 save (no Mandate of
		// Heaven) has none of the 29 tributary_state dependencies the 1444 save (with it) lists, and 18 of those countries
		// hold the independent start prestige (+4.9) where the 1444 save has them at the subjects' -5 (inferred).
		if(std::ranges::find(catalog.active_dlcs, std::string("Mandate of Heaven")) == catalog.active_dlcs.end())
			std::erase_if(subject_relations, [](auto const& relation) { return relation.type == "tributary_state"; });
		if(const auto found = province_rules.static_modifiers.find("peace"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) {
				if(key == "war_exhaustion") catalog.peace_war_exhaustion = value;
				if(key == "global_autonomy") catalog.peace_global_autonomy = value;
			}
		if(const auto found = province_rules.static_modifiers.find("uncontested_cores"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "prestige") catalog.uncontested_cores_prestige = value;
		if(const auto found = province_rules.static_modifiers.find("call_for_peace"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "war_exhaustion") catalog.call_for_peace_war_exhaustion = value;
		if(const auto found = province_rules.static_modifiers.find("total_occupation"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "war_exhaustion") catalog.total_occupation_war_exhaustion = value;
		if(const auto found = province_rules.static_modifiers.find("total_blockaded"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "war_exhaustion") catalog.total_blockaded_war_exhaustion = value;
		if(const auto found = province_rules.static_modifiers.find("merchant_republic_mechanics_modifier"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "state_governing_cost") catalog.merchant_republic_state_cost = value;
		if(const auto found = province_rules.static_modifiers.find("in_trade_company"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.in_trade_company_modifiers.emplace_back(key, value);
		catalog.trade_company_strong_limit = province_rules.trade_company_strong_limit;
		// The historical lucky nations (the default game rule): candidates and triggers from common/historial_lucky.txt through
		// the mod overlay; chosen at the start (preview_choose_lucky_nations), when the player is known.
		if(const auto found = province_rules.static_modifiers.find("luck"); found != province_rules.static_modifiers.end())
			catalog.luck_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto lucky_path = files.resolve("common/historial_lucky.txt"); !lucky_path.empty() && std::filesystem::exists(lucky_path)) {
			catalog.lucky_doc = mercator::eu4::script::parse(read_pdx_asset(lucky_path), mercator::eu4::display_path(lucky_path));
			auto const& nodes = catalog.lucky_doc.nodes;
			for(auto n = nodes.empty() ? 0 : nodes[0].first_child; n; n = nodes[n].next_sibling)
				if(nodes[n].block) catalog.lucky_candidates.emplace_back(nodes[n].key, n);
		}
		if(const auto found = province_rules.static_modifiers.find("recovery_motivation"); found != province_rules.static_modifiers.end())
			catalog.recovery_motivation_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("root_out_corruption"); found != province_rules.static_modifiers.end())
			catalog.root_out_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("corruption"); found != province_rules.static_modifiers.end())
			catalog.corruption_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("prosperity"); found != province_rules.static_modifiers.end())
			catalog.prosperity_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("devastation"); found != province_rules.static_modifiers.end())
			catalog.devastation_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		for(auto [name, slot] : {std::pair{"occupied", &catalog.occupied_devastation}, std::pair{"under_siege", &catalog.siege_devastation}, std::pair{"blockaded", &catalog.blockade_devastation}})
			if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end())
				for(auto const& [key, value] : found->second.modifiers) if(key == "local_monthly_devastation") *slot = value;
		// The autonomy change modifiers (static) as named province modifiers, timed like event modifiers.
		for(auto const* name : {"autonomy_increased", "autonomy_decreased"})
			if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end() && !catalog.named_modifiers.contains(name))
				catalog.named_modifiers[name] = std::vector<std::pair<std::string, double>>(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("nationalism"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "local_unrest") catalog.nationalism_unrest = value;
		if(const auto found = province_rules.static_modifiers.find("trade_company_strong"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.trade_company_strong_modifiers.emplace_back(key, value);
		if(const auto found = province_rules.static_modifiers.find("trade_company_bonus"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.trade_company_bonus_modifiers.emplace_back(key, value);
		if(const auto found = province_rules.static_modifiers.find("territory_core"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) {
				if(key == "local_governing_cost") catalog.territory_governing = value;
				else if(key == "min_local_autonomy") catalog.territory_core_min_autonomy = value;
			}
		if(const auto found = province_rules.static_modifiers.find("occupied"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "province_trade_power_modifier") catalog.occupied_trade_power = value;
		if(const auto found = province_rules.static_modifiers.find("under_siege"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "province_trade_power_modifier") catalog.under_siege_trade_power = value;
		if(const auto found = province_rules.static_modifiers.find("blockaded"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "province_trade_power_modifier") catalog.blockaded_trade_power = value;
		if(const auto found = province_rules.static_modifiers.find("territory_non_core"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "min_local_autonomy") catalog.territory_non_core_min_autonomy = value;
		if(const auto found = province_rules.static_modifiers.find("in_capital_state"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) if(key == "local_governing_cost") catalog.in_capital_state_governing = value;
		if(const auto found = province_rules.static_modifiers.find("over_governing_capacity_modifier"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.over_governing_capacity_modifiers.emplace_back(key, value);
		if(const auto found = province_rules.static_modifiers.find("republican_tradition"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.republican_tradition_modifiers.emplace_back(key, value);
		if(const auto found = province_rules.static_modifiers.find("war_exhaustion"); found != province_rules.static_modifiers.end())
			for(auto const& [key, value] : found->second.modifiers) catalog.war_exhaustion_modifiers.emplace_back(key, value);
		for(char const* name : {"legitimacy", "horde_unity", "devotion", "meritocracy", "low_meritocracy", "army_tradition", "navy_tradition", "maintained_forts", "positive_piety", "inverse_religious_unity", "power_projection", "positive_mandate", "negative_mandate"})
			if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end())
				catalog.level_static_modifiers[name].assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("prestige"); found != province_rules.static_modifiers.end())
			catalog.prestige_static_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		if(const auto found = province_rules.static_modifiers.find("num_of_marriages"); found != province_rules.static_modifiers.end())
			catalog.marriages_static_modifiers.assign(found->second.modifiers.begin(), found->second.modifiers.end());
		// Subject types for subjects made during play: the title, sprite and the static modifiers the subject gets.
		{
			std::vector<std::string> types{"personal_union", "vassal", "march"};
			for(auto const& relation : subject_relations) types.push_back(relation.type);
			for(auto const& type : catalog.colonial_subject_types) types.push_back(type);
			for(auto const& type : types) {
				auto& info = catalog.subject_types[type];
				info.title = term(type + "_title");
				if(const auto sprite = subject_type_sprites.find(type); sprite != subject_type_sprites.end()) info.sprite = sprite->second;
				info.modifiers.clear();
				if(const auto listed = subject_type_modifiers.find(type); listed != subject_type_modifiers.end())
					for(auto const& name : listed->second)
						if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end())
							for(auto const& [key, value] : found->second.modifiers) info.modifiers.emplace_back(key, value);
			}
		}
		for(auto const& relation : subject_relations) {
			const auto overlord = by_tag.find(relation.overlord), subject = by_tag.find(relation.subject);
			if(overlord == by_tag.end() || subject == by_tag.end()) continue;
			catalog.countries[overlord->second].subjects.emplace_back(subject->second, term(relation.type + "_title"));
			const auto sprite = subject_type_sprites.find(relation.type);
			catalog.countries[overlord->second].subject_sprites.push_back(sprite == subject_type_sprites.end() ? std::string{} : sprite->second);
		}
		// Each subject's overlord and subject type; alliances, royal marriages and guarantees at the start.
		for(auto const& relation : subject_relations) {
			const auto overlord = by_tag.find(relation.overlord), subject = by_tag.find(relation.subject);
			if(overlord == by_tag.end() || subject == by_tag.end()) continue;
			catalog.countries[subject->second].overlord = overlord->second;
			catalog.countries[subject->second].subject_type = relation.type;
			catalog.countries[subject->second].subject_since = preview_calendar_days(relation.start);
		}
		// Trade leagues from history (alliance = { trade_league = 1 }, the Hanseatic League), with Mare Nostrum. The 1444 save's
		// league is HSA with OLD, HAM, RIG and BRE: the history's landlocked members (LUN, MAG) are left out, so a member needs a
		// coastal province (inferred). The leader gets scaled_trade_league_leader x the league's size with itself (1445 save:
		// HSA's sailors 6020 = 1020 + 5 x 1000 with four members; its manpower, 14.175 thousand, does not fit as well).
		if(std::ranges::find(catalog.active_dlcs, std::string("Mare Nostrum")) != catalog.active_dlcs.end()) {
			std::vector<std::pair<std::string, std::string>> leagues;
			for(auto const& entry : files.list("history/diplomacy", ".txt")) {
				const auto path = files.resolve(entry);
				read_preview_diplomatic_pairs(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)), uint32_t(sdk.date), "trade_league", leagues);
			}
			std::vector<unsigned> members(catalog.countries.size(), 0);
			for(auto const& [first, second] : leagues) {
				const auto a = by_tag.find(first), b = by_tag.find(second);
				if(a == by_tag.end() || b == by_tag.end() || !catalog.countries[a->second].owned || !catalog.countries[b->second].owned) continue;
				bool coastal = false;
				for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size() && !coastal; ++p)
					coastal = catalog.owners[p] == b->second && catalog.province_profiles[p].coastal;
				if(!coastal) continue;
				catalog.countries[b->second].trade_league_leader = a->second;
				++members[a->second];
			}
			if(const auto found = province_rules.static_modifiers.find("scaled_trade_league_leader"); found != province_rules.static_modifiers.end())
				for(size_t id = 1; id < members.size(); ++id)
					if(members[id])
						for(auto const& [key, value] : found->second.modifiers) catalog.countries[id].start_modifiers[key] += value * (members[id] + 1);
		}
		for(auto const* kind : {"alliance", "royal_marriage", "guarantee"}) {
			std::vector<std::pair<std::string, std::string>> pairs;
			for(auto const& entry : files.list("history/diplomacy", ".txt")) {
				const auto path = files.resolve(entry);
				read_preview_diplomatic_pairs(mercator::eu4::script::parse(read_pdx_asset(path), mercator::eu4::display_path(path)), uint32_t(sdk.date), kind, pairs);
			}
			for(auto const& [first, second] : pairs) {
				const auto a = by_tag.find(first), b = by_tag.find(second);
				if(a == by_tag.end() || b == by_tag.end()) continue;
				auto& x = catalog.countries[a->second];
				auto& y = catalog.countries[b->second];
				if(std::string_view(kind) == "alliance") { x.allies.push_back(b->second); y.allies.push_back(a->second); }
				else if(std::string_view(kind) == "royal_marriage") { x.royal_marriages.push_back(b->second); y.royal_marriages.push_back(a->second); }
				else y.guaranteed_by.push_back(a->second);
			}
		}
		// Vassals and marches each add the overlord's land force limit (vassal_subject / march_subject).
		{
			std::vector<unsigned> vassals(catalog.countries.size());
			std::vector<bool> subjects(catalog.countries.size());
			for(auto const& relation : subject_relations) {
				const auto overlord = by_tag.find(relation.overlord), subject = by_tag.find(relation.subject);
				if(overlord != by_tag.end() && (relation.type == "vassal" || relation.type == "march")) ++vassals[overlord->second];
				if(subject != by_tag.end()) subjects[subject->second] = true;
			}
			// Each subject's type adds its modifier_subject static modifiers (vassal, march, personal union, daimyo:
			// subject_nation; appanage: appanage_subject and subject_tax_modifier; tributaries: conditional ones only).
			for(auto const& relation : subject_relations) {
				const auto subject = by_tag.find(relation.subject);
				const auto type = subject_type_modifiers.find(relation.type);
				if(subject == by_tag.end() || type == subject_type_modifiers.end()) continue;
				for(auto const& name : type->second)
					if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end())
						for(auto const& [key, value] : found->second.modifiers) catalog.countries[subject->second].start_modifiers[key] += value;
			}
			// The Holy Roman Empire at the start: members are countries whose capital has history `hre = yes`; free cities
			// (a free_city reform) among them get free_city_in_hre (global_tax_income +3: the free cities' tax now matches
			// the 1444 save). The emperor is history/diplomacy/hre.txt's last `emperor = TAG` on or before the start date.
			if(frontend_ui) {
				const std::string emperor = preview_history_emperor(files, sdk.date);
				const auto add_static = [&](unsigned country, char const* name, double times) {
					if(const auto found = province_rules.static_modifiers.find(name); found != province_rules.static_modifiers.end())
						for(auto const& [key, value] : found->second.modifiers) catalog.countries[country].start_modifiers[key] += value * times;
				};
				const auto emperor_id = by_tag.contains(emperor) ? by_tag.at(emperor) : 0u;
				if(emperor_id) catalog.countries[emperor_id].is_emperor = true;
				// Event targets saved in province history (the province itself; country history's run with its effects).
				for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
					const auto original = catalog.province_profiles[p].original_id;
					if(original < province_records.size())
						for(auto const& name : province_records[original].event_targets) catalog.event_targets[name] = {0u, uint16_t(p)};
				}
				double states = 0, free_cities = 0;
				for(unsigned c = 1; c < catalog.countries.size(); ++c) {
					auto const& country = catalog.countries[c];
					if(!country.owned || !country.capital || country.capital >= catalog.province_profiles.size()) continue;
					const auto original = catalog.province_profiles[country.capital].original_id;
					if(original >= province_records.size() || !province_records[original].hre) continue;
					if(country.free_city) { add_static(c, "free_city_in_hre", 1.0); ++free_cities; }
					else if(c != emperor_id) ++states;
				}
				// The emperor's states_in_hre / free_cities_in_hre are not applied: with them Austria's force limit (63) gives
				// 47 starting regiments against the save's 18, so the game does not count them when it raises the start
				// armies. Whether they apply afterwards is not traced.
				(void)emperor_id;
				(void)states;
			}
			// A vassal or appanage whose history sets no government_rank starts as a duchy (rank 1); tributaries and personal
			// unions keep the kingdom default. Inferred from the 1444 save, where it holds for all 36 such subjects (14 vassals
			// and appanages at rank 1: TRS, AFG, KHO, KAS, SYR, FOI, AMG ...; 22 tributaries and unions at rank 2); the 1445
			// save agrees. Their start autonomy then uses the duchy multiplier (TRS 13.7, as the save).
			for(auto& country : catalog.countries) {
				if(!country.owned || !country.rank_defaulted || !country.overlord || country.rank != 2 ||
						country.subject_type == "tributary_state" || country.subject_type == "personal_union") continue;
				// Take back the kingdom rank's modifiers applied with the history (common/government_ranks 2; rank 1 has none).
				if(const auto ranked = rank_modifiers.find(2u); ranked != rank_modifiers.end())
					for(auto const& [key, value] : ranked->second) {
						country.start_modifiers[key] -= value;
						if(key == "diplomats") country.diplomats -= value;
						else if(key == "missionaries") country.missionaries -= value;
						else if(key == "colonists") country.colonists -= value;
						else if(key == "merchants") country.merchants -= value;
					}
				if(const auto ranked = rank_modifiers.find(1u); ranked != rank_modifiers.end())
					for(auto const& [key, value] : ranked->second) country.start_modifiers[key] += value;
				country.rank = 1;
			}
			// An empire (government rank 3) accepts every culture of its primary culture's group (inferred from the 1445 save,
			// 6 DLCs: the same-group provinces of the three empires, Ming (80), Ethiopia and Austria, have the start autonomy
			// of accepted cultures (2.5, not 5), while every rank 1-2 country's same-group provinces have 5; Ming's tax was
			// 12% under the save's). The 1444 save (21 DLCs) does not show it. Set at the start only.
			for(auto& country : catalog.countries) {
				if(!country.owned || country.rank < 3 || country.culture_key.empty()) continue;
				const auto group = catalog.culture_group_of(country.culture_key);
				if(group.empty()) continue;
				for(auto const& [culture, g] : catalog.culture_groups)
					if(g == group && culture != country.culture_key && std::ranges::find(country.accepted_culture_keys, culture) == country.accepted_culture_keys.end())
						country.accepted_culture_keys.push_back(culture);
			}
			compute_preview_economy(catalog, {&province_rules}, vassals, subjects);
			// Unit types, the countries' military values and their starting armies and fleets.
			catalog.unit_types.clear();
			for(auto const& [key, unit] : unit_definitions)
				catalog.unit_types.push_back({key, unit.kind, unit.unit_type, term(key), unit.pips, unit.hull_size, unit.base_cannons, unit.sail_speed, unit.trade_power, unit.blockade});
			std::ranges::sort(catalog.unit_types, {}, &preview_unit_type::key);
			compute_preview_military(catalog, technologies);
			preview_sync_emperor_bonuses(catalog); // after the start armies (states_in_hre / free_cities_in_hre)
			preview_aggregate_economy(catalog);
			// Ports on inland seas (galley waters): a province with a map edge to an inland sea zone.
			std::unordered_set<unsigned> inland_waters;
			for(auto const& profile : catalog.province_profiles) if(profile.inland_sea) inland_waters.insert(profile.original_id);
			for(auto& profile : catalog.province_profiles) {
				const auto id = profile.original_id;
				if(!id || id >= map.provinces.size()) continue;
				for(auto edge = map.geometry.begin(id); edge != map.geometry.end(id); ++edge)
					if(inland_waters.contains(unsigned(edge->to))) { profile.inland_port = true; break; }
			}
			generate_preview_armies(catalog);
			// MERCATOR_ARMY_DUMP=<file>: each starting army and fleet (owner, location, units) and the owner's land morale.
			if(wchar_t* dump = nullptr; _wdupenv_s(&dump, nullptr, L"MERCATOR_ARMY_DUMP") == 0 && dump) {
				const std::unique_ptr<wchar_t, decltype(&std::free)> path(dump, std::free);
				std::ofstream out{std::filesystem::path(path.get())};
				for(auto const& army : catalog.armies) {
					auto const& owner = catalog.countries[army.owner];
					out << owner.tag << '\t' << (army.navy ? "fleet" : "army") << '\t' << catalog.province_profiles[army.location].original_id << '\t' <<
						army.units.size() << '\t' << owner.military.land_morale << '\t' << owner.military.discipline << '\t' << owner.military.combat_width;
					std::map<std::string, int> counts;
					for(auto const& unit : army.units) ++counts[catalog.unit_types[unit.type].key];
					for(auto const& [key, n] : counts) out << '\t' << key << '=' << n;
					out << '\n';
				}
			}
			// MERCATOR_ECONOMY_DUMP=<file> writes each owning country's start economy (tab-separated) for calibration.
			if(wchar_t* dump = nullptr; _wdupenv_s(&dump, nullptr, L"MERCATOR_ECONOMY_DUMP") == 0 && dump) {
				const std::unique_ptr<wchar_t, decltype(&std::free)> path(dump, std::free);
				std::ofstream out{std::filesystem::path(path.get())};
				out << "tag\ttax\tproduction\tmax_manpower\tmonthly_manpower\tland_force_limit\tnaval_force_limit\tmax_sailors\n";
				for(auto const& country : catalog.countries)
					if(country.economy.known)
						out << country.tag << '\t' << country.economy.monthly_tax << '\t' << country.economy.monthly_production << '\t' <<
							country.economy.max_manpower << '\t' << country.economy.monthly_manpower << '\t' <<
							country.economy.land_force_limit << '\t' << country.economy.naval_force_limit << '\t' << country.economy.max_sailors << '\n';
			}
		}
		// EU4's subjects view lists them in reverse country-tag order (France: Orleans, Foix, Bourbonnais,
		// Auvergne, Armagnac in the live view; history and tag order run the other way).
		for(auto& country : catalog.countries) {
			std::vector<size_t> order(country.subjects.size());
			for(size_t k = 0; k < order.size(); ++k) order[k] = k;
			std::ranges::stable_sort(order, std::greater{}, [&](size_t k) { return country.subjects[k].first; });
			decltype(country.subjects) subjects;
			std::vector<std::string> sprites;
			for(const auto k : order) { subjects.push_back(country.subjects[k]); sprites.push_back(country.subject_sprites[k]); }
			country.subjects = std::move(subjects);
			country.subject_sprites = std::move(sprites);
		}
	}
	phase("map-mode palettes");
	build_preview_palettes(files, sdk, new_to_old, colors, catalog);
	{
		phase("mesh and entity definitions");
		const preview_model_definitions entities(files, "gfx/entities", ".asset", "entity");
		const preview_model_definitions bindings(files, "interface/assets", ".gfx", "pdxmesh");
		phase("site models");
		collect_preview_models(files, sdk, entities, bindings, catalog, new_to_old, float(map.height));
		read_preview_trade_route_curves(files, catalog, float(map.height));
		if(const auto alerts = files.resolve("common/alerts.txt"); !alerts.empty())
			preview_read_alerts(mercator::eu4::script::parse(read_pdx_asset(alerts), mercator::eu4::display_path(alerts)), catalog);
		phase("ground decorations");
		collect_preview_ground_objects(files, map, entities, bindings, catalog);
	}
	phase("vegetation");
	collect_preview_foliage(files, map, sdk.owner, catalog);
	phase("country label paths");
	// Find a real owned land pixel near the area-weighted, wrap-aware territory center.
	struct territory_center {
		glm::dvec2 longitude{};
		double latitude = 0.0, area = 0.0, best = std::numeric_limits<double>::infinity();
		glm::dvec2 target{};
	};
	std::vector<territory_center> centers(catalog.countries.size());
	std::vector<bool> in_capital_component(count);
	std::vector<uint16_t> frontier;
	for(unsigned country = 1; country < catalog.countries.size(); ++country) {
		if(!catalog.countries[country].capital) continue;
		const auto id = new_to_old[catalog.countries[country].capital];
		frontier.clear();
		frontier.push_back(id);
		in_capital_component[id] = true;
		for(size_t cursor = 0; cursor < frontier.size(); ++cursor) {
			for(auto edge = map.geometry.begin(frontier[cursor]); edge != map.geometry.end(frontier[cursor]); ++edge) {
				const auto other = edge->to;
				if(in_capital_component[other] || sdk.owner[other] != country || water(other) || map.provinces[other].wasteland)
					continue;
				in_capital_component[other] = true;
				frontier.push_back(other);
			}
		}
	}
	const auto placement_land = [&](size_t id, unsigned owner) {
		return owner && map.provinces[id].pixel_count && !map.provinces[id].wasteland && !water(id) &&
			(!catalog.countries[owner].capital || in_capital_component[id]);
	};
	constexpr double turn = 6.283185307179586;
	for(size_t id = 1; id < count; ++id) {
		const auto owner = sdk.owner[id];
		const auto& geo = map.provinces[id];
		if(!placement_land(id, owner)) continue;
		auto& center = centers[owner];
		const auto angle = turn * (geo.centroid_x / double(map.width));
		center.longitude += glm::dvec2(std::cos(angle), std::sin(angle)) * double(geo.pixel_count);
		center.latitude += (geo.centroid_y / double(map.height)) * double(geo.pixel_count);
		center.area += double(geo.pixel_count);
	}
	for(auto& center : centers) if(center.area > 0.0) {
		center.target.x = glm::mod(std::atan2(center.longitude.y, center.longitude.x) / turn, 1.0);
		center.target.y = center.latitude / center.area;
	}
	for(size_t id = 1; id < count; ++id) {
		const auto owner = sdk.owner[id];
		const auto& geo = map.provinces[id];
		if(!placement_land(id, owner)) continue;
		const auto x = unsigned(geo.centroid_x), y = unsigned(geo.centroid_y);
		if(x >= map.width || y >= map.height || map.at(x, y) != id) continue;
		const glm::dvec2 point{(x + .5) / map.width, (y + .5) / map.height};
		auto& center = centers[owner];
		const double dx = (glm::mod(point.x - center.target.x + .5, 1.0) - .5) * map.width / map.height;
		const double dy = point.y - center.target.y;
		const double score = dx * dx + dy * dy;
		if(score >= center.best) continue;
		center.best = score;
		catalog.countries[owner].label_anchor = glm::vec2(point);
		catalog.countries[owner].has_label_anchor = true;
	}
	std::vector<uint16_t> label_land(count);
	for(size_t id = 1; id < count; ++id)
		if(!map.provinces[id].wasteland && !water(id)) label_land[id] = uint16_t(sdk.owner[id]);
	std::vector<uint8_t> label_water(count);
	for(size_t id = 1; id < count; ++id) label_water[id] = water(id);
	build_preview_label_paths(catalog, map.width, map.height, map.pixels, label_land, label_water);

	phase("province geometry");
	// The renderer derives boundaries from the raster. Keep the complete SDK graph
	// for all worlds, and mirror it into the legacy table when its fixed capacity permits.
	constexpr size_t alice_geometry_capacity = 28000;
	const bool mirror_geometry = map.geometry.edges.size() / 2 <= alice_geometry_capacity;
	// The movement graph: every geometry edge between two non-wasteland provinces, in compact ids.
	catalog.neighbors.assign(new_to_old.size(), {});
	catalog.sight_neighbors.assign(new_to_old.size(), {});
	catalog.water_province.assign(new_to_old.size(), 0);
	catalog.impassable.assign(new_to_old.size(), 0);
	for(size_t id = 1; id < count; ++id) if(old_to_new[id]) {
		catalog.water_province[old_to_new[id]] = uint8_t(water(id));
		catalog.impassable[old_to_new[id]] = uint8_t(map.provinces[id].wasteland);
		for(auto edge = map.geometry.begin(uint16_t(id)); edge != map.geometry.end(uint16_t(id)); ++edge) {
			const auto other = edge->to;
			if(other != id && old_to_new[other]) {
				auto& sight = catalog.sight_neighbors[old_to_new[id]];
				if(std::ranges::find(sight, old_to_new[other]) == sight.end()) sight.push_back(old_to_new[other]);
			}
			if(other == id || !old_to_new[other] || map.provinces[id].wasteland || map.provinces[other].wasteland) continue;
			auto& list = catalog.neighbors[old_to_new[id]];
			if(std::ranges::find(list, old_to_new[other]) == list.end()) list.push_back(old_to_new[other]);
		}
	}
	for(size_t id = 1; id < count; ++id) if(old_to_new[id]) {
		const auto p = province::from_map_id(old_to_new[id]);
		for(auto edge = map.geometry.begin(uint16_t(id)); edge != map.geometry.end(uint16_t(id)); ++edge) {
			const auto other = edge->to;
			if(other <= id || !old_to_new[other]) continue;
			const auto q = province::from_map_id(old_to_new[other]);
			uint8_t flags = 0;
			if(water(id) != water(other)) {
				flags |= province::border::coastal_bit;
				state.world.province_set_is_coast(water(id) ? q : p, true);
			}
			if(!mirror_geometry) continue;
			if(map.provinces[id].wasteland || map.provinces[other].wasteland)
				flags |= province::border::impassible_bit;
			if(sdk.owner[id] != sdk.owner[other]) flags |= province::border::national_bit;
			const auto adjacency = state.world.try_create_province_adjacency(p, q);
			state.world.province_adjacency_set_type(adjacency, flags);
		}
	}

	auto& raster = state.map_state.map_data;
	raster.size_x = map.width;
	raster.size_y = map.height;
	raster.province_id_map = std::move(sdk.map.pixels);
	for(auto& id : raster.province_id_map) id = old_to_new[id];
	const auto date = sdk.date;
	sys::year_month_day first{int32_t(date / 10000), uint16_t(date / 100 % 100), uint16_t(date % 100)};
	state.start_date = sys::absolute_time_point(first);
	state.end_date = state.start_date + max_module_days;
	state.current_date = sys::date(first, state.start_date);
	if(frontend_ui) {
		// Colonial nations (eu4_preview_colonies.hpp): dormant countries C00.. (NGame MAX_COLONIAL_NATIONS), woken when
		// a colonial nation forms (FUN_140483c70 takes the first free dynamic tag). What a new one starts with
		// (FUN_140481050, type 1): a republic, colonial_government, which a crown colony swaps for
		// crown_colony_government (the reform's effect); rank 1; the colonial_ideas national ideas (trigger
		// is_colonial_nation).
		if(const auto basic = basic_reforms.find("republic"); basic != basic_reforms.end())
			if(const auto reform = government_reforms.find(basic->second); reform != government_reforms.end())
				catalog.colonial_nation_start.insert(catalog.colonial_nation_start.end(), reform->second.modifiers.begin(), reform->second.modifiers.end());
		if(const auto reform = government_reforms.find("crown_colony_government"); reform != government_reforms.end())
			catalog.colonial_nation_start.insert(catalog.colonial_nation_start.end(), reform->second.modifiers.begin(), reform->second.modifiers.end());
		if(const auto ranked = rank_modifiers.find(1u); ranked != rank_modifiers.end())
			catalog.colonial_nation_start.insert(catalog.colonial_nation_start.end(), ranked->second.begin(), ranked->second.end());
		for(auto const& generic : generic_idea_groups)
			if(generic.group.key == "colonial_ideas") {
				catalog.colonial_nation_traditions = generic.group.traditions;
				for(auto const& [idea, modifiers] : generic.group.ideas) {
					catalog.colonial_nation_idea_names.push_back(term(idea));
					catalog.colonial_nation_ideas.push_back(modifiers);
				}
			}
		const int max_colonial_nations = catalog.defines.get_int("NGame.MAX_COLONIAL_NATIONS", 75);
		for(int i = 0; i < max_colonial_nations; ++i) {
			char tag[4];
			std::snprintf(tag, sizeof tag, "C%02d", i);
			preview_country slot;
			slot.tag = tag;
			slot.start_tag = tag;
			slot.mission_start_tag = tag;
			catalog.tag_index.emplace(tag, unsigned(catalog.countries.size())); // reachable by tag, as EU4's C00.. are
			slot.label = slot.name = simple_fs::utf8_to_native(tag);
			catalog.colonial_nation_slots.push_back(unsigned(catalog.countries.size()));
			catalog.countries.push_back(std::move(slot));
		}
		preview_refresh_trade(catalog);
	}
	return imported;
}
}
