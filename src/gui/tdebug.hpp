#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "unordered_dense.h"
#include "nations.hpp"
#include "parsers.hpp"
#include "province.hpp"
#include "system_state.hpp"
#include "text.hpp"
#include "opengl_wrapper.hpp"

namespace ui {

// Tooltip debug information for modders, toggled by the console command `tdebug`.
namespace tdebug {

// The ids used by the map, history and script files. Only Alice's own numbering is stored in scenarios, and renaming a province or
// region replaces its text key, so the ids are recovered by comparing the loaded map with the files it was made from.
struct file_ids {
	std::vector<int32_t> province;            // by province index, 0 if unknown
	std::vector<std::string> state_key;       // by province index, the first region.txt entry that contains the province
};

inline std::string_view strip(std::string_view s) {
	while(!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '"' || s.front() == '\r'))
		s.remove_prefix(1);
	while(!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '"' || s.back() == '\r'))
		s.remove_suffix(1);
	return s;
}
inline int32_t to_int(std::string_view s) {
	s = strip(s);
	int32_t value = 0;
	for(auto c : s) {
		if(c < '0' || c > '9')
			break;
		value = value * 10 + (c - '0');
	}
	return value;
}

// color (0xRRGGBB) -> id
inline ankerl::unordered_dense::map<uint32_t, int32_t> read_definition(std::string_view content) {
	ankerl::unordered_dense::map<uint32_t, int32_t> result;
	bool first = true;
	while(!content.empty()) {
		auto const end = content.find('\n');
		auto line = content.substr(0, end);
		content = end == std::string_view::npos ? std::string_view{} : content.substr(end + 1);
		if(first) { // heading
			first = false;
			continue;
		}
		int32_t values[4] = { 0, 0, 0, 0 };
		for(auto& v : values) {
			auto const sep = line.find(';');
			v = to_int(line.substr(0, sep));
			line = sep == std::string_view::npos ? std::string_view{} : line.substr(sep + 1);
		}
		if(values[0] > 0)
			result.insert_or_assign(uint32_t((values[1] & 255) << 16 | (values[2] & 255) << 8 | (values[3] & 255)), values[0]);
	}
	return result;
}

// province id -> region key
inline ankerl::unordered_dense::map<int32_t, std::string> read_regions(std::string_view content) {
	ankerl::unordered_dense::map<int32_t, std::string> result;
	std::string key;
	std::string previous;
	bool inside = false;
	size_t pos = 0;
	while(pos < content.size()) {
		auto const c = content[pos];
		if(c == '#') {
			while(pos < content.size() && content[pos] != '\n')
				++pos;
		} else if(c == '{') {
			inside = true;
			key = previous;
			++pos;
		} else if(c == '}') {
			inside = false;
			++pos;
		} else if(c == '=' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
			++pos;
		} else {
			auto const start = pos;
			while(pos < content.size() && std::string_view(" \t\r\n={}#").find(content[pos]) == std::string_view::npos)
				++pos;
			auto const token = content.substr(start, pos - start);
			if(inside) {
				if(auto const id = to_int(token); id > 0)
					result.try_emplace(id, key);
			} else {
				previous = std::string(token);
			}
		}
	}
	return result;
}

inline file_ids load_file_ids(sys::state& state) {
	file_ids result;
	auto const province_count = size_t(state.world.province_size());
	result.province.resize(province_count, 0);
	result.state_key.resize(province_count);

	auto const map_dir = simple_fs::open_directory(simple_fs::get_root(state.common_fs), NATIVE("map"));
	auto definition = simple_fs::open_file(map_dir, NATIVE("definition.csv"));
	if(!definition)
		return result;
	auto const definition_text = simple_fs::view_contents(*definition);
	auto const id_of_color = read_definition(std::string_view(definition_text.data, definition_text.file_size));

	bool flipped = true;
	auto picture = simple_fs::open_file(map_dir, NATIVE("alice_provinces.png"));
	if(!picture) {
		flipped = false;
		picture = simple_fs::open_file(map_dir, NATIVE("provinces.bmp"));
	}
	auto const& map_data = state.map_state.map_data;
	if(picture) {
		auto const image = ogl::load_stb_image(*picture);
		auto const size_x = size_t(map_data.size_x);
		auto const size_y = size_t(map_data.size_y);
		if(image.data && size_t(image.size_x) == size_x && size_t(image.size_y) <= size_y && map_data.province_id_map.size() >= size_x * size_y) {
			auto const padding = ((size_y - size_t(image.size_y)) * 3) / 5; // see display_data::load_province_data
			for(size_t y = 0; y < size_t(image.size_y); ++y) {
				auto const map_row = flipped ? size_y - y - 1 : y + padding;
				for(size_t x = 0; x < size_x; ++x) {
					auto const p = province::from_map_id(map_data.province_id_map[map_row * size_x + x]);
					if(!p || size_t(p.index()) >= province_count || result.province[size_t(p.index())] != 0)
						continue;
					auto const* px = image.data + (y * size_x + x) * 4;
					if(auto const it = id_of_color.find(uint32_t(px[0] << 16 | px[1] << 8 | px[2])); it != id_of_color.end())
						result.province[size_t(p.index())] = it->second;
				}
			}
		}
	}
	if(auto regions = simple_fs::open_file(map_dir, NATIVE("region.txt")); regions) {
		auto const text = simple_fs::view_contents(*regions);
		auto const region_of = read_regions(std::string_view(text.data, text.file_size));
		for(size_t i = 0; i < province_count; ++i) {
			if(auto const it = region_of.find(result.province[i]); it != region_of.end())
				result.state_key[i] = it->second;
		}
	}
	return result;
}

inline file_ids const& get_file_ids(sys::state& state) {
	static file_ids const ids = load_file_ids(state);
	return ids;
}

inline std::string province_label(sys::state& state, dcon::province_id p) {
	if(!p)
		return "---";
	auto const id = get_file_ids(state).province[size_t(p.index())];
	return id != 0 ? std::to_string(id) : std::string("?");
}
inline std::string tag_of(sys::state& state, dcon::nation_id n) {
	if(!n)
		return "---";
	return nations::int_to_tag(state.world.national_identity_get_identifying_int(state.world.nation_get_identity_from_identity_holder(n)));
}
inline std::string key_of(sys::state& state, dcon::text_key k) {
	return k ? std::string(state.to_string_view(k)) : std::string("---");
}

inline void line(sys::state& state, text::columnar_layout& contents, std::string_view label, std::string_view value) {
	auto box = text::open_layout_box(contents);
	text::add_to_layout_box(state, contents, box, label, text::text_color::yellow);
	text::add_space_to_layout_box(state, contents, box);
	text::add_to_layout_box(state, contents, box, value);
	text::close_layout_box(contents, box);
}

inline void append(std::string& list, std::string_view item) {
	if(!list.empty())
		list += ", ";
	list += item;
}

inline void nation_lines(sys::state& state, text::columnar_layout& contents, dcon::nation_id n) {
	auto const fat = dcon::fatten(state.world, n);
	line(state, contents, "Country:", tag_of(state, n) + " (internal " + std::to_string(n.index()) + ")");
	line(state, contents, "Government:", key_of(state, fat.get_government_type().get_name()));
	line(state, contents, "Ruling party:", key_of(state, fat.get_ruling_party().get_name()));
	line(state, contents, "Culture / religion:", key_of(state, fat.get_primary_culture().get_name()) + " / " + key_of(state, fat.get_religion().get_name()));
	std::string accepted;
	for(auto c : state.world.in_culture) {
		if(state.world.nation_get_accepted_cultures(n, c))
			append(accepted, key_of(state, c.get_name()));
	}
	if(!accepted.empty())
		line(state, contents, "Accepted:", accepted);
	line(state, contents, "Capital:", province_label(state, fat.get_capital()));
	if(auto const overlord = fat.get_overlord_as_subject().get_ruler(); overlord)
		line(state, contents, "Overlord:", tag_of(state, overlord));
	if(auto const sphere = fat.get_in_sphere_of(); sphere)
		line(state, contents, "Sphere of:", tag_of(state, sphere));
	std::string modifiers;
	for(auto const m : state.world.nation_get_current_modifiers(n))
		append(modifiers, key_of(state, state.world.modifier_get_name(m.mod_id)));
	if(!modifiers.empty())
		line(state, contents, "Country modifiers:", modifiers);
}

inline void province_lines(sys::state& state, text::columnar_layout& contents, dcon::province_id p) {
	auto const fat = dcon::fatten(state.world, p);
	auto const& ids = get_file_ids(state);

	line(state, contents, "Province:", province_label(state, p) + " (internal " + std::to_string(p.index()) + ")");
	line(state, contents, "Name key:", key_of(state, fat.get_name()));
	auto const definition = fat.get_state_from_abstract_state_membership();
	if(!ids.state_key[size_t(p.index())].empty() || definition) {
		auto const& key = ids.state_key[size_t(p.index())];
		auto text = key.empty() ? key_of(state, definition.get_name()) : key;
		if(definition)
			text += " (internal " + std::to_string(definition.id.index()) + ")";
		line(state, contents, "State:", text);
	}
	if(p.index() >= state.province_definitions.first_sea_province.index())
		return; // nothing more applies to the sea

	auto const owner = fat.get_nation_from_province_ownership().id;
	auto const controller = fat.get_nation_from_province_control().id;
	line(state, contents, "Owner:", tag_of(state, owner));
	if(auto const rebels = fat.get_rebel_faction_from_province_rebel_control(); rebels)
		line(state, contents, "Controller:", "REB (" + key_of(state, rebels.get_type().get_name()) + ")");
	else if(controller != owner)
		line(state, contents, "Controller:", tag_of(state, controller));
	std::string cores;
	for(auto const core : fat.get_core())
		append(cores, nations::int_to_tag(core.get_identity().get_identifying_int()));
	if(!cores.empty())
		line(state, contents, "Cores:", cores);
	line(state, contents, "Continent / climate:", key_of(state, fat.get_continent().get_name()) + " / " + key_of(state, fat.get_climate().get_name()));
	line(state, contents, "Terrain / goods:", key_of(state, fat.get_terrain().get_name()) + " / " + key_of(state, fat.get_rgo().get_name()));
	line(state, contents, "Culture / religion:", key_of(state, fat.get_dominant_culture().get_name()) + " / " + key_of(state, fat.get_dominant_religion().get_name()));
	{
		int32_t pops = 0;
		for(auto const pop : fat.get_pop_location()) {
			(void)pop;
			++pops;
		}
		line(state, contents, "Pops / life rating:", std::to_string(pops) + " / " + std::to_string(int32_t(fat.get_life_rating())));
	}
	std::string buildings;
	append(buildings, "fort " + std::to_string(int32_t(fat.get_building_level(uint8_t(economy::province_building_type::fort)))));
	append(buildings, "naval base " + std::to_string(int32_t(fat.get_building_level(uint8_t(economy::province_building_type::naval_base)))));
	append(buildings, "railroad " + std::to_string(int32_t(fat.get_building_level(uint8_t(economy::province_building_type::railroad)))));
	line(state, contents, "Buildings:", buildings);
	if(auto const sea = fat.get_port_to(); sea)
		line(state, contents, "Port to sea zone:", province_label(state, sea));
	std::string status;
	if(fat.get_is_colonial())
		append(status, "colonial");
	if(fat.get_is_slave())
		append(status, "slave state");
	if(fat.get_is_coast())
		append(status, "coastal");
	if(!status.empty())
		line(state, contents, "Flags:", status);
	std::string modifiers;
	for(auto const m : state.world.province_get_current_modifiers(p))
		append(modifiers, key_of(state, state.world.modifier_get_name(m.mod_id)));
	if(!modifiers.empty())
		line(state, contents, "Province modifiers:", modifiers);
	if(auto const selected = state.map_state.selected_province; selected && selected != p && selected.index() < state.province_definitions.first_sea_province.index())
		line(state, contents, "Distance from selected:", std::to_string(province::sorting_distance(state, selected, p)));
	if(owner) {
		text::add_line_break_to_layout(state, contents);
		nation_lines(state, contents, owner);
	}
}

} // namespace tdebug
} // namespace ui
